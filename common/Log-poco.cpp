/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

/*
 * Logging infrastructure and buffering implementation.
 * Classes: StreamLogger - Functions: initialize(), getLevel(), prefix()
 */

#include <config.h>

#include "Log.hpp"

#include <common/ProcUtil.hpp>
#include <common/StaticLogHelper.hpp>
#include <common/Util.hpp>

#include <Poco/ArchiveStrategy.h>
#include <Poco/AutoPtr.h>
#include <Poco/DateTime.h>
#include <Poco/DateTimeFormatter.h>
#include <Poco/File.h>
#include <Poco/FileChannel.h>
#include <Poco/LocalDateTime.h>
#include <Poco/LogFile.h>
#include <Poco/Logger.h>
#include <Poco/Version.h>

#include <atomic>
#include <cassert>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <fcntl.h>
#include <poll.h>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <sys/stat.h>
#include <unistd.h>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace
{
/// Tracks the number of thread-local buffers (for debugging purposes).
std::atomic_int32_t ThreadLocalBufferCount(0);

#ifndef NDEBUG
// In debug builds, we track the thread-ids to list the ones still running at exit.
struct RunningThreadIds {
    std::mutex mutex;
    std::unordered_set<ProcUtil::ThreadId> ids;
};
RunningThreadIds & runningThreadIds()
{
    // Leak the RunningThreadIds instance, so it is guaranteed to be still around when any
    // non-joined thread's ~ThreadLocalBuffer runs late during exit:
    static RunningThreadIds * ids = new RunningThreadIds;
    return *ids;
}
#endif // !NDEBUG

/// Which log areas should be disabled
bool AreasDisabled[Log::AreaMax] = { false, };

} // namespace

/// Wrapper to expose protected 'log' and genericise
class GenericLogger : public Poco::Logger
{
    GenericLogger(const std::string& name,
                  Poco::AutoPtr<Poco::Channel> chan, int lvl)
        : Poco::Logger(name, std::move(chan), lvl)
    {
    }

public:
    static GenericLogger& create(const std::string& name,
                                 Poco::AutoPtr<Poco::Channel> chan, int lvl)
    {
        // Expect no thread contention creating
        // loggers and we can't access the internal mutex.
        if (find(name))
            throw Poco::ExistsException();
        auto* log = new GenericLogger(name, std::move(chan), lvl);
        add(log);
        return *log;
    }

    void doLog(Log::Level l, const std::string& text)
    {
        Poco::Message::Priority prio = Poco::Message::Priority::PRIO_TRACE;
#define MAP(l,p) case Log::Level::l: prio = Poco::Message::Priority::p;break
        switch (l) {
            MAP(FTL, PRIO_FATAL);
            MAP(CTL, PRIO_CRITICAL);
            MAP(ERR, PRIO_ERROR);
            MAP(WRN, PRIO_WARNING);
            MAP(NTC, PRIO_NOTICE);
            MAP(INF, PRIO_INFORMATION);
            MAP(DBG, PRIO_DEBUG);
            MAP(TRC, PRIO_TRACE);
        default:
            break;
#undef MAP
        }

        if (getLevel() < prio)
            return;
#if POCO_VERSION >= 0x010C0501
        Poco::Channel* channel = getChannel().get();
#else
        auto channel = getChannel();
#endif
        if (!channel)
            return;
        channel->log(Poco::Message(name(), text, prio));
    }

    static Log::Level mapToLevel(Poco::Message::Priority prio)
    {
#define MAP(l,p) case Poco::Message::Priority::p: return Log::Level::l;
        switch (prio) {
            MAP(FTL, PRIO_FATAL);
            MAP(CTL, PRIO_CRITICAL);
            MAP(ERR, PRIO_ERROR);
            MAP(WRN, PRIO_WARNING);
            MAP(NTC, PRIO_NOTICE);
            MAP(INF, PRIO_INFORMATION);
            MAP(DBG, PRIO_DEBUG);
            MAP(TRC, PRIO_TRACE);
        default:
            return Log::Level::TRC;
        }
#undef MAP
    }
};

namespace Log
{
    extern StaticHelper Static;
    extern StaticUIHelper StaticUILog;

    using namespace Poco;

    namespace {

    class ConsoleChannel : public Poco::Channel
    {
    public:
        // Bring in the base Channel::log overloads (incl. log(Message&&) added
        // in POCO 1.15) so the log() overloads below don't hide them
        // (-Werror=overloaded-virtual).
        using Poco::Channel::log;

        static constexpr std::size_t BufferSize = 64 * 1024;

        void close() override { flush(); }

        /// Write the given buffer to stderr directly.
        static std::size_t writeRaw(const char* data, std::size_t count)
        {
#if WASMAPP
            // In WASM, stdout works best.
            constexpr int LOG_FILE_FD = STDOUT_FILENO;
#else
            // By default, write to stderr.
            constexpr int LOG_FILE_FD = STDERR_FILENO;
#endif

            // We do not own this descriptor: it is inherited from whatever
            // started us, and so may be non-blocking without our say. Wait for
            // it to drain rather than truncating the message, but bound the
            // wait, so that a wedged reader cannot stall us for ever.
            constexpr int StallWaitMs = 100;
            constexpr int MaxStalls = 300; // Give up after roughly 30 seconds.

            const char *ptr = data;
            int stalls = 0;
            while (count > 0)
            {
                const ssize_t wrote = ::write(LOG_FILE_FD, ptr, count);
                if (wrote > 0)
                {
                    ptr += wrote;
                    count -= wrote;
                    stalls = 0;
                    continue;
                }

                if (wrote < 0 && errno == EINTR)
                    continue;

                // EAGAIN and EWOULDBLOCK are the same value on Linux, where
                // testing both is a -Wlogical-op warning.
#if EAGAIN == EWOULDBLOCK
                const bool wouldBlock = errno == EAGAIN;
#else
                const bool wouldBlock = errno == EAGAIN || errno == EWOULDBLOCK;
#endif
                if (wrote < 0 && wouldBlock && stalls++ < MaxStalls)
                {
                    struct pollfd pfd;
                    pfd.fd = LOG_FILE_FD;
                    pfd.events = POLLOUT;
                    pfd.revents = 0;
                    (void)::poll(&pfd, 1, StallWaitMs);
                    continue;
                }

                // A real error, no progress at all, or we have waited long enough.
                break;
            }
            return ptr - data;
        }

        template <std::size_t N> void writeRaw(const char (&data)[N])
        {
            writeRaw(data, N - 1); // Minus the null.
        }

        static void writeRaw(const std::string& string) { writeRaw(string.data(), string.size()); }

        /// Flush the stderr file data.
        static bool flush() { return ::fflush(stderr) == 0; }

        /// Overloaded log function that takes a naked data pointer to log.
        /// Appends new-line to the given data.
        static void log(const char* data, std::size_t size)
        {
            char buffer[BufferSize];
            if (size < sizeof(buffer) - 1)
            {
                memcpy(buffer, data, size);
                buffer[size] = '\n';
                writeRaw(buffer, size + 1);
            }
            else
            {
                // The buffer is too small, we must split the write.
                writeRaw(data, size);
                writeRaw("\n", 1);
            }
        }

        /// Implement the Channel log virtual.
        void log(const Poco::Message& msg) override
        {
            const std::string& s = msg.getText();
            log(s.data(), s.size());
        }
    };

    }

    void preFork() { flush(); }

    void postFork()
    {
        /// after forking we can end up with threads that
        /// logged in the parent confusing our counting.
        ThreadLocalBufferCount = 0;
#ifndef NDEBUG
        // The parent process should have been single-threaded at fork, so the only ID on record (if
        // any) should be the one of that single parent-process thread (but which is a stale ID in
        // the child process, so clear the set):
        assert(runningThreadIds().ids.size() <= 1);
        runningThreadIds().ids.clear();
#endif // !NDEBUG

        // The PID has changed after the fork.
        std::ostringstream oss;
        oss << Static.getName();
        if (!Util::isMobileApp())
            oss << '-' << std::setw(5) << std::setfill('0') << ProcUtil::getProcessId();
        Static.setId(oss.str());
    }

    namespace {

    class BufferedConsoleChannel : public ConsoleChannel
    {
        class ThreadLocalBuffer
        {
            static constexpr std::size_t BufferSize = ConsoleChannel::BufferSize;
            static constexpr std::size_t FlushBufferSize =
                std::min<std::size_t>(512UL, ConsoleChannel::BufferSize / 4); // ~4-5 entries.
            static constexpr std::int64_t MaxDelayMicroseconds = 5 * 1000 * 1000; // 5 seconds.

        public:
            ThreadLocalBuffer()
                : _size(0)
                , _oldest_time_us(0)
            {
                ++ThreadLocalBufferCount;
#ifndef NDEBUG
                {
                    std::scoped_lock const guard(runningThreadIds().mutex);
                    runningThreadIds().ids.insert(ProcUtil::getThreadId());
                }
#endif // !NDEBUG
            }

            ~ThreadLocalBuffer()
            {
                flush();
                --ThreadLocalBufferCount;
#ifndef NDEBUG
                {
                    std::scoped_lock const guard(runningThreadIds().mutex);
                    runningThreadIds().ids.erase(ProcUtil::getThreadId());
                }
#endif // !NDEBUG
            }

            std::size_t size() const { return _size; }
            std::size_t available() const { return BufferSize - _size; }

            /// Flush internal buffers, if any.
            void flush()
            {
                if (_size)
                {
                    ConsoleChannel::writeRaw(_buffer, _size);
                    _size = 0;
                    ConsoleChannel::flush();
                }
            }

            void log(const char* data, std::size_t size, bool force, std::int64_t ts)
            {
                if (_size + size > BufferSize - 1)
                {
                    flush();
                    if (size > BufferSize - 1)
                    {
                        // The buffer is too small, we must split the write.
                        ConsoleChannel::writeRaw(data, size);
                        ConsoleChannel::writeRaw("\n", 1);
                        return;
                    }
                }

                // Fits.
                if (_size == 0)
                    _oldest_time_us = ts;
                buffer(data, size);
                _buffer[_size] = '\n';
                ++_size;

                // Flush important messages and large caches immediately.
                if (force || _size >= FlushBufferSize ||
                    (ts - _oldest_time_us) > MaxDelayMicroseconds)
                {
                    flush();
                }
            }

            void buffer(const char* data, std::size_t size)
            {
                assert(_size + size <= BufferSize && "Buffer overflow");

                memcpy(_buffer + _size, data, size);
                _size += size;

                assert(_size <= BufferSize && "Buffer overflow");
            }

        private:
            char _buffer[BufferSize];
            std::size_t _size;
            std::int64_t _oldest_time_us; ///< The timestamp of the oldest buffered entry.
        };

    protected:
        static std::size_t size() { return _tlb.size(); }
        static std::size_t available() { return _tlb.available(); }

        static void buffer(const char* data, std::size_t size) { _tlb.buffer(data, size); }

        static void buffer(const std::string_view string) { buffer(string.data(), string.size()); }

    public:
        ~BufferedConsoleChannel() { flush(); }

        void close() override { flush(); }

        /// Flush buffers, if any.
        static void flush() { _tlb.flush(); }

        using ConsoleChannel::log;

        void log(const Poco::Message& msg) override
        {
            const std::string& s = msg.getText();
            _tlb.log(s.data(), s.size(), msg.getPriority() <= Message::PRIO_WARNING,
                     msg.getTime().raw());
        }

    private:
        static thread_local ThreadLocalBuffer _tlb;
    };

    }

    thread_local BufferedConsoleChannel::ThreadLocalBuffer BufferedConsoleChannel::_tlb;

    namespace {

    /// Colored Console channel (needs to be buffered).
    class ColorConsoleChannel : public BufferedConsoleChannel
    {
    public:
        ColorConsoleChannel()
        {
            _colorByPriority.emplace(Message::PRIO_FATAL, "\033[1;31m"); // Bold Red
            _colorByPriority.emplace(Message::PRIO_CRITICAL, "\033[1;31m"); // Bold Red
            _colorByPriority.emplace(Message::PRIO_ERROR, "\033[1;35m"); // Bold Magenta
            _colorByPriority.emplace(Message::PRIO_WARNING, "\033[1;33m"); // Bold Yellow
            _colorByPriority.emplace(Message::PRIO_NOTICE, "\033[0;34m"); // Blue
            _colorByPriority.emplace(Message::PRIO_INFORMATION, "\033[0;34m"); // Blue
            _colorByPriority.emplace(Message::PRIO_DEBUG, "\033[0;36m"); // Teal
            _colorByPriority.emplace(Message::PRIO_TRACE, "\033[0;37m"); // Grey
        }

        using BufferedConsoleChannel::log;

        void log(const Poco::Message& msg) override
        {
            const auto it = _colorByPriority.find(msg.getPriority());

            const std::string& s = msg.getText();
            const std::size_t need = s.size() + 12; // + Colors.

            if (available() < need)
            {
                flush();
                if (BufferSize < need)
                {
                    // Write directly, it will not fit.
                    if (it != _colorByPriority.end())
                    {
                        writeRaw(it->second);
                    }

                    writeRaw(s);
                    writeRaw("\033[0m\n"); // Restore default color.
                    return;
                }
            }

            // Fits.
            if (it != _colorByPriority.end())
            {
                buffer(it->second);
            }

            buffer(s);
            buffer("\033[0m\n"); // Restore default color.

            // Flush important messages and large caches immediately.
            if (msg.getPriority() <= Message::PRIO_WARNING || size() >= BufferSize / 2)
            {
                flush();
            }
        }

    private:
        std::unordered_map<Poco::Message::Priority, std::string> _colorByPriority;
    };

    }

    namespace
    {
    /// What a rotation did with the log
    enum class LogCopy
    {
        // copyPath holds it, and the file is truncated
        Archived,
        // It could not be copied, and stays in the file
        Kept,
        // The disk had no room for the copy, and the file is truncated to make some
        Dropped,
    };

    /// Copies the log file to copyPath and truncates it right after the last read, so that only
    /// the lines appended in between are lost, of which the last line archived may be a part. The
    /// copy is plain reads and writes, without the fsync of Poco::File::copyTo, to keep that window
    /// short. When the disk has no room for the copy, the file is truncated all the same, so that
    /// it stays within its rotation limit; otherwise a failed copy leaves the log as it is. The
    /// reason of a failure goes to @problem.
    LogCopy copyAndTruncate(const std::string& path, const std::string& copyPath,
                            std::string& problem)
    {
        const int in = ::open(path.c_str(), O_RDWR | O_CLOEXEC);
        if (in < 0)
        {
            problem = std::strerror(errno);
            return LogCopy::Kept;
        }

        struct stat st;
        const mode_t mode = ::fstat(in, &st) == 0 ? (st.st_mode & 0777) : 0640;
        // A file or link that someone else put at this name is never written through
        const int out = ::open(copyPath.c_str(),
                               O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, mode);
        if (out < 0)
        {
            problem = std::strerror(errno);
            ::close(in);
            return LogCopy::Kept;
        }

        int error = 0;
        char buffer[65536];
        while (error == 0)
        {
            const ssize_t got = ::read(in, buffer, sizeof(buffer));
            if (got == 0)
                break;
            if (got < 0)
            {
                if (errno != EINTR)
                    error = errno;
                continue;
            }
            for (ssize_t written = 0; error == 0 && written < got;)
            {
                const ssize_t put = ::write(out, buffer + written, got - written);
                if (put > 0)
                    written += put;
                else if (put == 0)
                    error = EIO;
                else if (errno != EINTR)
                    error = errno;
            }
        }

        const bool noRoom = error == ENOSPC || error == EDQUOT || error == EFBIG;
        bool truncated = false;
        if (error == 0 || noRoom)
        {
            truncated = ::ftruncate(in, 0) == 0;
            if (!truncated)
                error = errno;
        }
        ::close(in);
        ::close(out);

        if (error == 0)
            return LogCopy::Archived;

        problem = std::strerror(error);
        // A copy of a log that is still there would be archived twice
        ::unlink(copyPath.c_str());
        return noRoom && truncated ? LogCopy::Dropped : LogCopy::Kept;
    }

    /// Archives a rotated log file by copying it and truncating it in place, instead of renaming
    /// it. The Kit processes keep writing to the file they opened before their chroot, and cannot
    /// open it again from inside their jail; they append, so after the truncation their lines go to
    /// the start of the same file. The lines they write between the end of the copy and the
    /// truncation are lost. The archives are named by number, as Poco's ArchiveByNumberStrategy
    /// names them, or by timestamp, as its ArchiveByTimestampStrategy does.
    template <class DT> class CopyTruncateArchiveStrategy final : public Poco::ArchiveStrategy
    {
        const bool _byNumber;
        /// The last notice about a rotation that did not archive the log
        std::string _lastNotice;

        /// Notes in the log when a rotation did not archive it, once for each reason in a row, as
        /// one that kept the log is tried again with the next line
        void notice(Poco::LogFile& file, LogCopy result, const std::string& problem)
        {
            if (result == LogCopy::Archived)
            {
                _lastNotice.clear();
                return;
            }

            const std::string text =
                (result == LogCopy::Dropped
                     ? "Log rotation: no room to archive the log, so it was dropped: "
                     : "Log rotation: the log could not be archived, so it goes on growing: ") +
                problem;
            if (text == _lastNotice)
                return;

            _lastNotice = text;
            try
            {
                file.write(text);
            }
            catch (const std::exception&)
            {
                // Nothing can be logged then
            }
        }

        /// Archives the copy of the log, when there is one. A coolwsd that stopped while it
        /// archived may have left one behind, which the next open or rotation archives.
        void archiveCopy(const std::string& path)
        {
            const std::string copyPath = path + ".copy";
            if (!Poco::File(copyPath).exists())
                return;

            if (_byNumber)
            {
                int count = 0;
                while (exists(path + '.' + std::to_string(count)))
                    ++count;
                for (int n = count; n > 0; --n)
                    moveFile(path + '.' + std::to_string(n - 1), path + '.' + std::to_string(n));
                moveFile(copyPath, path + ".0");
            }
            else
            {
                std::string timestampPath = path + '.';
                Poco::DateTimeFormatter::append(timestampPath, DT().timestamp(),
                                                "%Y%m%d%H%M%S%i");
                // Two rotations within a millisecond get archives of their own
                std::string archivePath = timestampPath;
                for (int n = 1; exists(archivePath); ++n)
                    archivePath = timestampPath + '.' + std::to_string(n);
                moveFile(copyPath, archivePath);
            }
        }

    public:
        explicit CopyTruncateArchiveStrategy(bool byNumber)
            : _byNumber(byNumber)
        {
        }

        Poco::LogFile* open(Poco::LogFile* file) override
        {
            Poco::FastMutex::ScopedLock lock(_rotateMutex);

            while (_compressingCount > 0)
                _compressingComplete.tryWait(_rotateMutex, 1000);

            try
            {
                archiveCopy(file->path());
            }
            catch (const std::exception&)
            {
                // The copy stays, and the next rotation archives it
            }
            return file;
        }

        Poco::LogFile* archive(Poco::LogFile* file) override
        {
            Poco::FastMutex::ScopedLock lock(_rotateMutex);

            while (_compressingCount > 0)
                _compressingComplete.tryWait(_rotateMutex, 1000);

            const std::string path = file->path();
            delete file;

            LogCopy result = LogCopy::Kept;
            std::string problem;
            try
            {
                archiveCopy(path);
                // The copy left behind is compressed before the numbers move on
                while (_compressingCount > 0)
                    _compressingComplete.tryWait(_rotateMutex, 1000);
                result = copyAndTruncate(path, path + ".copy", problem);
            }
            catch (const std::exception& exc)
            {
                problem = exc.what();
            }

            // Opened at once, so that a rotation by time finds it still empty
            Poco::LogFile* const newFile = new Poco::LogFile(path);
            notice(*newFile, result, problem);
            if (result == LogCopy::Archived)
            {
                try
                {
                    archiveCopy(path);
                }
                catch (const std::exception&)
                {
                    // The copy stays, and the next rotation archives it
                }
            }

            // Otherwise the end of the compression purges the old archives
            if (_compressingCount == 0 && _purgeCallback)
                _purgeCallback();

            return newFile;
        }
    };

    /// Makes the channel archive its rotated files by copying them, when it rotates them at all.
    /// The archives are named by timestamp when the archive property says so, and by number
    /// otherwise, as by FileChannel itself.
    void archiveByCopying(Poco::FileChannel& channel,
                          const std::map<std::string, std::string>& config)
    {
        const std::map<std::string, std::string>::const_iterator rotation = config.find("rotation");
        if (rotation == config.end() || rotation->second == "never")
            return;

        const std::map<std::string, std::string>::const_iterator archive = config.find("archive");
        const bool byNumber = archive == config.end() || archive->second != "timestamp";

        const std::map<std::string, std::string>::const_iterator times = config.find("times");
        Poco::ArchiveStrategy* strategy;
        if (times != config.end() && times->second == "local")
            strategy = new CopyTruncateArchiveStrategy<Poco::LocalDateTime>(byNumber);
        else
            strategy = new CopyTruncateArchiveStrategy<Poco::DateTime>(byNumber);

        const std::map<std::string, std::string>::const_iterator compress = config.find("compress");
        strategy->compress(compress != config.end() && Util::toLower(compress->second) == "true");
        channel.setArchiveStrategy(strategy);
    }

    /// Opens the channel and waits until the earlier log it archives is compressed, so that the
    /// process can fork with no other thread running. The compression runs in a thread of the
    /// archive strategy, which FileChannel does not expose, so this closes the channel, which waits
    /// for that thread and ends it, and opens the channel again. The file is empty by then, so the
    /// second open archives nothing.
    void openAndFinishArchiving(Poco::Channel& channel)
    {
        channel.open();
        channel.close();
        channel.open();
    }

    /// Creates and opens the file channel with the given properties, or returns null, with the
    /// reason in @error, when the file cannot be opened.
    /// Open it now, instead of waiting for the first log message: the Kit would otherwise
    /// create the file after its chroot, inside the jail.
    AutoPtr<Channel> openFileChannel(const std::string& path,
                                     const std::map<std::string, std::string>& config,
                                     std::string& error)
    {
        try
        {
            Poco::FileChannel* fileChannel = new Poco::FileChannel(path);
            AutoPtr<Channel> channel = static_cast<Poco::Channel*>(fileChannel);
            for (const auto& pair : config)
                channel->setProperty(pair.first, pair.second);
            archiveByCopying(*fileChannel, config);

            openAndFinishArchiving(*channel);
            return channel;
        }
        catch (const Poco::Exception& exc)
        {
            error = exc.displayText();
        }
        catch (const std::exception& exc)
        {
            error = exc.what();
        }

        return nullptr;
    }
    } // namespace

    void initialize(const std::string& name,
                    const std::string& logLevel,
                    const bool withColor,
                    const bool logToFile,
                    const std::map<std::string, std::string>& config,
                    const bool logToFileUICmd,
                    const std::map<std::string, std::string>& configUICmd)
    {
        Static.setName(name);
        std::ostringstream oss;
        oss << Static.getName();
        if (!Util::isMobileApp())
            oss << '-' << std::setw(5) << std::setfill('0') << ProcUtil::getProcessId();
        Static.setId(oss.str());

        // Configure the logger.
        AutoPtr<Channel> channel;

        // Why the log file could not be opened, to log once we can.
        std::string logFileError;
        if (logToFile)
            channel = openFileChannel("coolwsd.log", config, logFileError);

        if (!channel)
        {
            if (withColor)
            {
                channel = static_cast<Poco::Channel*>(new Log::ColorConsoleChannel());
            }
            else
            {
                const auto it = config.find("flush");
                if (it == config.end() || Util::toLower(it->second) != "false")
                {
                    // Unbuffered (flushed) logging, directly writes each entry (to stderr).
                    channel = static_cast<Poco::Channel*>(new Log::ConsoleChannel);
                }
                else
                {
                    // Buffered logging, reduces number of write(2) syscalls.
                    channel = static_cast<Poco::Channel*>(new Log::BufferedConsoleChannel);
                }
            }

            channel->open();
        }

        try
        {
            auto& logger = GenericLogger::create(Static.getName(), std::move(channel), Poco::Message::PRIO_TRACE);
            Static.setLogger(&logger);
        }
        catch (ExistsException&)
        {
            auto* logger = static_cast<GenericLogger*>(&Poco::Logger::get(Static.getName()));
            Static.setLogger(logger);
        }

        auto* logger = Static.getLogger();

        const std::string level = logLevel.empty() ? std::string("trace") : logLevel;
        logger->setLevel(level);
        Static.setLevel(level);

        const std::time_t t = std::time(nullptr);
        struct tm tm;
        LOG_INF("Initializing " << name << ". Log timestamps are in GMT time. Now: "
                                << std::put_time(Util::time_t_to_gmtime(t, tm), "%a %F %T %z")
                                << ". Log level is [" << logger->getLevel() << ']');

        if (!logFileError.empty())
            LOG_ERR("Cannot open the log file, logging to stderr instead: " << logFileError);

        StaticUILog.setName(name+"_ui");
        AutoPtr<Channel> channelUILog;
        std::string logFileUICmdError;
        if (logToFileUICmd)
            channelUILog = openFileChannel("coolwsd-ui-cmd.log", configUICmd, logFileUICmdError);

        if (!logFileUICmdError.empty())
        {
            LOG_ERR("Cannot open the UI command log file, not logging UI commands: "
                    << logFileUICmdError);
        }
        else if (channelUILog)
        {
            try
            {
                auto& loggerUILog = GenericLogger::create(StaticUILog.getName(), std::move(channelUILog), Poco::Message::PRIO_TRACE);
                StaticUILog.setLogger(&loggerUILog);
            }
            catch (ExistsException&)
            {
                auto* loggerUILog =
                    static_cast<GenericLogger*>(&Poco::Logger::get(StaticUILog.getName()));
                StaticUILog.setLogger(loggerUILog);
            }
        }
    }

    namespace
    {
    bool IsShutdown = false;

    GenericLogger& logger()
    {
        GenericLogger* logger = StaticHelper::getThreadLocalLogger();
        if (logger != nullptr)
            return *logger;

        logger = Static.getLogger();
        return logger ? *logger
            : *static_cast<GenericLogger *>(
                &GenericLogger::get(Static.getInited() ? Static.getName() : std::string()));
    }

    GenericLogger& loggerUI()
    {
        GenericLogger* logger = StaticHelper::getThreadLocalLogger();
        if (logger != nullptr)
            return *logger;

        logger = StaticUILog.getLogger();
        return logger ? *logger
            : *static_cast<GenericLogger *>(
                &GenericLogger::get(StaticUILog.getInited() ? StaticUILog.getName() : std::string()));
    }

    } // namespace

    bool isLogUIEnabled()
    {
        return (StaticHelper::getThreadLocalLogger() != nullptr) ||
               (StaticUILog.getLogger() != nullptr);
    }

    void logUI(Level l, const std::string &text)
    {
        if (isLogUIEnabled())
            Log::loggerUI().doLog(l, text);
    }

    bool isLogUIMerged()
    {
        return StaticUILog.getMergeCmd();
    }

    bool isLogUITimeEnd()
    {
        return StaticUILog.getLogTimeEndOfMergedCmd();
    }

    void setUILogMergeInfo(bool mergeCmd, bool logTimeEndOfMergedCmd)
    {
        StaticUILog.setLogMergeInfo(mergeCmd, logTimeEndOfMergedCmd);
    }

    bool isEnabled(Level l, Area a)
    {
        if (IsShutdown)
            return false;

        // Check if logger is properly initialized before calling logger()
        // to avoid invalid downcast from Poco::Logger to GenericLogger.
        if (!StaticHelper::getThreadLocalLogger() && !Static.getLogger())
            return false;

        Log::Level logLevel = GenericLogger::mapToLevel(
            static_cast<Poco::Message::Priority>(logger().getLevel()));

        if (logLevel < static_cast<int>(l))
            return false;

        bool disabled = AreasDisabled[static_cast<size_t>(a)];

        // Areas shouldn't disable warnings & errors
        assert(!disabled || logLevel > static_cast<int>(Level::WRN));

        return !disabled;
    }

    void shutdown()
    {
        if (Util::isMobileApp())
            return;

        if (!Util::isKitInProcess())
        {
            // Allow other threads time to exit.
            for (int i = 0; i < 10 && ThreadLocalBufferCount > 1; ++i)
            {
                std::this_thread::yield();
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }

#ifndef NDEBUG
            const auto currentThreadId = ProcUtil::getThreadId();
            std::vector<ProcUtil::ThreadId> stillRunning;
            {
                std::scoped_lock const guard(runningThreadIds().mutex);
                for (auto const & threadId: runningThreadIds().ids) {
                    if (threadId != currentThreadId)
                    {
                        stillRunning.push_back(threadId);
                    }
                }
            }
            for (const auto & threadId: stillRunning)
            {
                LOG_ERR(">>> Thread " << threadId
                                      << " is still running while shutting down logging");
            }

            // Flush before we assert (no assertion in non-debug builds).
            flush();
            ::fflush(nullptr); // Flush all open output streams.
#endif // !NDEBUG

            assert(ThreadLocalBufferCount <= 1 &&
                   "Unstopped threads may have unflushed buffered log entries. "
                   "This is common if there has been an earlier fatal error. Check previous log entries");
        }

        // continue logging shutdown on mobile
        IsShutdown = !Util::isMobileApp();

        Poco::Logger::shutdown();

        flush();

        ::fflush(nullptr); // Flush all open output streams.
    }

    void flush() { BufferedConsoleChannel::flush(); }

    void setThreadLocalLogLevel(const std::string& logLevel)
    {
        if (!Static.getLogger())
        {
            return;
        }

        if constexpr (Util::isFuzzing())
        {
            // loggingleveloverride tries to increase log level, ignore.
            return;
        }

        // Use the same channel for all Poco loggers.
        auto channel = Static.getLogger()->getChannel();

        // The Poco loggers have to have names that are unique, but those aren't displayed anywhere.
        // So just use the name of the default logger for this process plus a counter.
        static int counter = 1;
        auto& logger = GenericLogger::create(Static.getName() + "." + std::to_string(counter++),
                                             std::move(channel),
                                             Poco::Logger::parseLevel(logLevel));

        StaticHelper::setThreadLocalLogger(&logger);
    }

    const std::string& getLevelName()
    {
        return Static.getLevel();
    }

    Level getLevel()
    {
        return GenericLogger::mapToLevel(
            static_cast<Poco::Message::Priority>(
                Log::logger().getLevel()));
    }

    void setLevel(const std::string &l)
    {
        Log::logger().setLevel(l);
        // Update our public flags in the array now ...
    }

    /// Set disabled areas
    void setDisabledAreas(const std::string &areaStr)
    {
        if (areaStr != "")
            LOG_INF("Setting disabled log areas to [" << areaStr << "]");
        StringVector areas = StringVector::tokenize(areaStr, ',');
        std::vector<bool> enabled(Log::AreaMax, true);
        for (size_t t = 0; t < areas.size(); ++t)
        {
            for (size_t i = 0; i < Log::AreaMax; ++i)
            {
                if (areas.equals(t, nameShort(static_cast<Log::Area>(i))))
                {
                    enabled[i] = false;
                    break;
                }
            }
        }
        for (size_t i = 0; i < Log::AreaMax; ++i)
            AreasDisabled[i] = !enabled[i];
    }

    void log(Level l, const std::string &text)
    {
        Log::logger().doLog(l, text);
    }

    const std::string levelList[] = { "none",        "fatal",   "critical",
                                             "error",       "warning", "notice",
                                             "information", "debug",   "trace" };

    const std::string& getLogLevelName(const std::string& channel)
    {
        const int wsdLogLevel = GenericLogger::get(channel).getLevel();
        return levelList[wsdLogLevel];
    }

    void setLogLevelByName(const std::string &channel,
                           const std::string &level)
    {
        if constexpr (Util::isFuzzing())
        {
            // update-log-levels tries to increase log level, ignore.
            return;
        }

        // FIXME: seems redundant do we need that ?
        std::string lvl = level;

        // Get the list of channels..
        std::vector<std::string> nameList;
        GenericLogger::names(nameList);

        if (std::find(std::begin(levelList), std::end(levelList), level) == std::end(levelList))
            lvl = "debug";

        GenericLogger::get(channel).setLevel(lvl);
    }

} // namespace Log

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
