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
 * The optional file plugin that documents pass through between WOPI storage and the kit, run as a
 * program. wsd/file-plugin-protocol.txt describes how coolwsd runs it.
 */

#include <config.h>

#include "FilePlugin.hpp"

#include <common/Anonymizer.hpp>
#include <common/Authorization.hpp>
#include <common/Common.hpp>
#include <common/ConfigUtil.hpp>
#include <common/FileUtil.hpp>
#include <common/Log.hpp>
#include <common/ProcUtil.hpp>
#include <common/Syscall.hpp>
#include <common/StringVector.hpp>
#include <common/Uri.hpp>
#include <common/Util.hpp>
#include <net/Socket.hpp>

#include <Poco/Path.h>

#include <algorithm>
#include <cassert>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <map>
#include <mutex>
#include <set>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include <fcntl.h>
#include <poll.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sysexits.h>
#include <unistd.h>

namespace FilePlugin
{
namespace
{
/// The name of the program when a package installs it next to coolwsd.
constexpr std::string_view InstalledName = "coolwsd-file-plugin";

constexpr std::string_view Version = "version";
constexpr std::string_view Join = "join";
constexpr std::string_view Name = "name";
constexpr std::string_view In = "in";
constexpr std::string_view Out = "out";
constexpr std::string_view Label = "label";
constexpr std::string_view SignIn = "signin";
constexpr std::string_view Start = "start";
constexpr std::string_view Finish = "finish";

/// The version of the protocol that coolwsd speaks with the program.
constexpr std::string_view ProtocolVersion = "1";
constexpr std::string_view ProtocolKey = "protocol";
constexpr std::string_view CommandsKey = "commands";
constexpr std::string_view ExtensionsKey = "extensions";

/// The exit status by which the program refuses the user.
constexpr int RefusedExitStatus = EX_NOPERM;

/// How long to wait between looks whether a killed program has exited.
constexpr std::chrono::milliseconds PollInterval(10);

/// How long to wait for a killed program to exit.
constexpr std::chrono::seconds KillGrace(1);

/// The most of its standard output that is read from the program.
constexpr int MaxOutputSize = 64 * 1024;

/// The name in the "name=value" line the program prints to give the document a name.
constexpr std::string_view FilenameKey = "filename";

constexpr std::string_view UrlKey = "url";
constexpr std::string_view PendingKey = "pending";
constexpr std::string_view CredentialKey = "credential";
constexpr std::string_view ReadOnlyKey = "readonly";

/// The line signin=again, printed with a refusal, says that the user's credential no longer works.
/// The line signin=none from "signin start" says that the document needs no sign-in.
constexpr std::string_view SignInKey = "signin";
constexpr std::string_view SignInAgain = "again";
constexpr std::string_view SignInNone = "none";

/// Takes the answer of a run and what the program printed.
using AnswerFunction = std::function<void(Access, const std::string&)>;

/// What a run that is not waited for does with what the program prints: Kept, up to
/// MaxOutputSize, or Dropped, whatever its size.
enum class Printed
{
    Kept,
    Dropped
};

/// The values of the lines "key=VALUE" that the program printed, which may end in "\r\n".
std::vector<std::string> printedValues(const std::string& output, std::string_view key)
{
    std::vector<std::string> values;
    std::size_t start = 0;
    while (start < output.size())
    {
        std::size_t end = output.find('\n', start);
        if (end == std::string::npos)
            end = output.size();

        std::string_view line(output.data() + start, end - start);
        if (!line.empty() && line.back() == '\r')
            line.remove_suffix(1);
        if (line.size() > key.size() && line.starts_with(key) && line[key.size()] == '=')
            values.emplace_back(line.substr(key.size() + 1));

        start = end + 1;
    }

    return values;
}

/// The value of the one line "key=VALUE" that the program printed, or an empty string when there
/// is none. Returns nothing, and logs it as printed by who, when there are several.
std::optional<std::string> printedValue(const std::string& output, std::string_view key,
                                        const std::string& who)
{
    const std::vector<std::string> values = printedValues(output, key);
    if (values.size() > 1)
    {
        LOG_ERR("File plugin " << who << " printed " << key << "= more than once");
        return std::nullopt;
    }

    return values.empty() ? std::string() : values.front();
}

/// The coolwsd-file-plugin next to coolwsd, or empty when there is none. One that is there but
/// cannot run counts too, as a storage.wopi.file_plugin.path that cannot run does, so that it
/// stops documents instead of letting them pass unchanged.
std::string findInstalled()
{
    const std::string path =
        Poco::Path(Util::getApplicationPath(), std::string(InstalledName)).toString();
    // Any entry of that name counts, also a link to nothing, e.g. while a package is replaced.
    if (!FileUtil::Stat(path, /*link=*/true).exists())
        return std::string();

    if (!FileUtil::Stat(path).isFile() || ::access(path.c_str(), X_OK) != 0)
        LOG_ERR("The file plugin [" << path << "] cannot run, so no document loads or uploads");
    else
        LOG_INF("Documents pass through the file plugin [" << path << ']');

    return path;
}

/// The program documents pass through, or empty when there is none, as without
/// experimental_features. It is storage.wopi.file_plugin.path when that is set, whether or not it
/// can run, otherwise the coolwsd-file-plugin next to coolwsd when it was there the first time
/// coolwsd looked. A plugin that goes away later stops documents, as one that cannot run does.
std::string getPath()
{
    if constexpr (Util::isMobileAppBuild())
        return std::string();

    if (!EnableExperimental)
        return std::string();

    std::string path =
        ConfigUtil::getConfigValue<std::string>("storage.wopi.file_plugin.path", std::string());
    if (!path.empty())
        return path;

    static const std::string installed = findInstalled();
    return installed;
}

std::chrono::seconds getTimeout()
{
    return ConfigUtil::getConfigValue<std::chrono::seconds>(
        "storage.wopi.file_plugin.timeout_secs", 60);
}

/// The environment of a run for the user with auth, with extra "NAME=value" entries. The user's
/// secrets go in the environment, because the arguments of a process are visible to every user of
/// the machine.
std::vector<std::string> environmentOf(const Authorization& auth,
                                       std::vector<std::string> extra = {})
{
    extra.push_back("WOPI_ACCESS_TOKEN=" + auth.getAccessToken());
    extra.push_back("FILE_PLUGIN_CREDENTIAL=" + auth.getFilePluginCredential()->value);
    return extra;
}

/// The environment of a run for no particular user.
std::vector<std::string> environmentOfNobody()
{
    return { "WOPI_ACCESS_TOKEN=", "FILE_PLUGIN_CREDENTIAL=" };
}

/// Starts program with args and environment. Its standard output is a pipe, whose read end,
/// which does not block, goes to outputFd. what names the call in the log.
/// Returns the pid of the program, or -1 when it cannot run.
pid_t startProgram(const std::string& program, const std::vector<std::string>& args,
                   const std::string& what, const std::vector<std::string>& environment,
                   int& outputFd)
{
    int pipeFds[2];
    if (Syscall::pipe2(pipeFds, O_CLOEXEC) != 0 ||
        ::fcntl(pipeFds[0], F_SETFL, ::fcntl(pipeFds[0], F_GETFL) | O_NONBLOCK) != 0)
    {
        LOG_SYS("No pipe for the output of file plugin [" << program << "] " << what);
        return -1;
    }

    LOG_DBG("File plugin [" << program << "] " << what << " starts");
    const pid_t pid = ProcUtil::spawnProgram(program, args, pipeFds[1], environment,
                                             /*ownProcessGroup=*/true);
    ::close(pipeFds[1]);
    if (pid <= 0)
    {
        LOG_ERR("File plugin [" << program << "] cannot run");
        ::close(pipeFds[0]);
        return -1;
    }

    outputFd = pipeFds[0];
    return pid;
}

/// Kills the program started with pid, and the processes it started, e.g. a decryptor that the
/// program runs. The program is not reaped yet, so the id of its process group is still its pid.
void killProgram(pid_t pid)
{
    if (::kill(-pid, SIGKILL) != 0)
        ::kill(pid, SIGKILL);
}

/// Reaps the program with pid that was just killed. One that does not end in KillGrace, e.g.
/// one stuck on a dead network mount, is left behind instead of holding up the thread.
void reapKilled(pid_t pid)
{
    const auto deadline = std::chrono::steady_clock::now() + KillGrace;
    while (::waitpid(pid, nullptr, WNOHANG) == 0)
    {
        if (std::chrono::steady_clock::now() >= deadline)
        {
            LOG_WRN("File plugin process " << pid << " did not end in " << KillGrace
                                           << " after it was killed, leaving it");
            return;
        }

        std::this_thread::sleep_for(PollInterval);
    }
}

/// What the exit status of program, run as what, says, after it ran for elapsed.
Access answerOf(const std::string& program, const std::string& what, int status,
                std::chrono::milliseconds elapsed)
{
    if (WIFEXITED(status) && WEXITSTATUS(status) == RefusedExitStatus)
    {
        LOG_WRN("File plugin [" << program << "] " << what << " refused the user after "
                                << elapsed);
        return Access::Refused;
    }

    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
    {
        LOG_ERR("File plugin [" << program << "] " << what << " failed after " << elapsed << ": "
                                << (WIFEXITED(status)
                                        ? "exit status " + std::to_string(WEXITSTATUS(status))
                                        : std::string("did not exit normally")));
        return Access::Failed;
    }

    LOG_INF("File plugin [" << program << "] " << what << " finished in " << elapsed);
    return Access::Allowed;
}

/// The answer of program with pid, run as what since start, once its output has ended. The run
/// ends there, so whatever still runs in its process group is killed, before the program is
/// reaped and its group id can go to another process. The output ends once the program is
/// exiting, so the kill does not change its exit status.
Access answerOfEnded(pid_t pid, const std::string& program, const std::string& what,
                     std::chrono::steady_clock::time_point start)
{
    killProgram(pid);

    int status = 0;
    pid_t rc;
    do
        rc = ::waitpid(pid, &status, 0);
    while (rc < 0 && errno == EINTR);

    if (rc != pid)
    {
        LOG_SYS("File plugin [" << program << "] " << what << " cannot be waited for");
        return Access::Failed;
    }

    return answerOf(program, what, status,
                    std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now() - start));
}

enum class OutputState
{
    Open, ///< The program may print more.
    Ended, ///< The program closed its standard output.
    TooLong, ///< The program printed more than MaxOutputSize.
    Failed, ///< The output cannot be read.
};

/// Reads what the program printed to fd and is not read yet, onto output, or reads it and
/// drops it when output is null.
OutputState readOutput(int fd, std::string* output)
{
    char buffer[4096];
    for (;;)
    {
        const ssize_t length = ::read(fd, buffer, sizeof(buffer));
        if (length == 0)
            return OutputState::Ended;

        if (length < 0)
        {
            if (errno == EINTR)
                continue;
            return errno == EAGAIN ? OutputState::Open : OutputState::Failed;
        }

        if (output)
        {
            if (output->size() + length > MaxOutputSize)
                return OutputState::TooLong;
            output->append(buffer, length);
        }
    }
}

/// Waits for program with pid, run as what since start, but not longer than getTimeout(); a
/// program still running then is killed. What it prints to outputFd goes to output, or is dropped
/// when output is null.
Access waitForProgram(pid_t pid, int outputFd, const std::string& program,
                      const std::string& what, std::chrono::steady_clock::time_point start,
                      std::string* output)
{
    const std::chrono::seconds timeout = getTimeout();
    for (;;)
    {
        const OutputState state = readOutput(outputFd, output);
        if (state == OutputState::Ended)
            return answerOfEnded(pid, program, what, start);

        if (state != OutputState::Open)
        {
            LOG_ERR("File plugin [" << program << "] " << what << " printed more than "
                                    << MaxOutputSize
                                    << " bytes, or what it printed cannot be read, killing it");
            break;
        }

        const auto now = std::chrono::steady_clock::now();
        if (now - start >= timeout)
        {
            LOG_ERR("File plugin [" << program << "] " << what << " did not finish in "
                                    << timeout << ", killing it");
            break;
        }

        pollfd pollDescriptor{ outputFd, POLLIN, 0 };
        const auto untilTimeout =
            std::chrono::duration_cast<std::chrono::milliseconds>(start + timeout - now);
        if (::poll(&pollDescriptor, 1, static_cast<int>(untilTimeout.count()) + 1) < 0 &&
            errno != EINTR)
        {
            LOG_SYS("File plugin [" << program << "] " << what
                                    << " cannot be waited for, killing it");
            break;
        }
    }

    killProgram(pid);
    reapKilled(pid);
    return Access::Failed;
}

/// Runs program with args and environment, and waits for it. What it prints goes to output, or is
/// dropped when output is null. what names the call in the log.
/// Returns Allowed when the program exited with status 0, and Refused when it exited with
/// RefusedExitStatus.
Access runProgram(const std::string& program, const std::vector<std::string>& args,
                  const std::string& what, const std::vector<std::string>& environment,
                  std::string* output)
{
    const auto start = std::chrono::steady_clock::now();
    int outputFd = -1;
    const pid_t pid = startProgram(program, args, what, environment, outputFd);
    if (pid < 0)
        return Access::Failed;

    const Access access = waitForProgram(pid, outputFd, program, what, start, output);
    ::close(outputFd);
    return access;
}

/// Runs program with args for no particular user and waits for it. what names the call in the
/// log. Returns what the program printed, or nothing unless it exited with status 0.
std::optional<std::string> runAndRead(const std::string& program,
                                      const std::vector<std::string>& args, const std::string& what)
{
    std::string output;
    if (runProgram(program, args, what, environmentOfNobody(), &output) != Access::Allowed)
        return std::nullopt;

    return output;
}

/// A program's answer to "version".
struct VersionAnswer
{
    std::set<std::string> commands;
    std::vector<std::string> extensions;
};

/// The extensions in the line extensions=, leaving out and logging those that are not lower-case
/// letters and digits, as discovery has them.
std::vector<std::string> extensionsOf(const std::string& line, const std::string& program)
{
    std::vector<std::string> extensions;
    const StringVector tokens = StringVector::tokenize(line, ' ');
    for (std::size_t i = 0; i < tokens.size(); ++i)
    {
        const std::string extension = tokens[i];
        if (extension.empty())
            continue;

        if (std::all_of(extension.begin(), extension.end(),
                        [](unsigned char c) { return std::islower(c) || std::isdigit(c); }))
            extensions.push_back(extension);
        else
            LOG_ERR("File plugin [" << program << "] printed the extension [" << extension
                                    << "], which is not lower-case letters and digits");
    }

    return extensions;
}

/// program's answer to "version", or nothing when the answer cannot be used.
std::optional<VersionAnswer> askVersion(const std::string& program)
{
    const std::optional<std::string> output =
        runAndRead(program, { std::string(Version) }, std::string(Version));
    if (!output)
        return std::nullopt;

    const std::vector<std::string> protocols = printedValues(*output, ProtocolKey);
    if (std::find(protocols.begin(), protocols.end(), ProtocolVersion) == protocols.end())
    {
        LOG_ERR("File plugin [" << program << "] does not speak protocol " << ProtocolVersion
                                << ", so no document loads or uploads");
        return std::nullopt;
    }

    const std::optional<std::string> commandsLine =
        printedValue(*output, CommandsKey, '[' + program + "] " + std::string(Version));
    if (!commandsLine)
        return std::nullopt;

    VersionAnswer answer;
    const StringVector tokens = StringVector::tokenize(*commandsLine, ' ');
    for (std::size_t i = 0; i < tokens.size(); ++i)
        answer.commands.insert(tokens[i]);

    for (const std::string_view& required : { Join, In, Out })
    {
        if (!answer.commands.contains(std::string(required)))
        {
            LOG_ERR("File plugin [" << program << "] does not handle " << required
                                    << ", so no document loads or uploads");
            return std::nullopt;
        }
    }

    const std::optional<std::string> extensionsLine =
        printedValue(*output, ExtensionsKey, '[' + program + "] " + std::string(Version));
    if (!extensionsLine)
        return std::nullopt;
    answer.extensions = extensionsOf(*extensionsLine, program);

    LOG_INF("File plugin [" << program << "] speaks protocol " << ProtocolVersion);
    return answer;
}

/// askVersion(program), asked again only once the program file changes, so that a broken
/// program costs one run, and an upgraded one is asked again.
std::optional<VersionAnswer> versionOf(const std::string& program)
{
    struct KnownAnswer
    {
        int64_t modifiedTimeUs;
        std::size_t size;
        std::optional<VersionAnswer> answer;
    };
    static std::mutex mutex;
    static std::map<std::string, KnownAnswer> known;

    const FileUtil::Stat stat(program);
    std::lock_guard<std::mutex> lock(mutex);
    const auto it = known.find(program);
    if (it != known.end() && it->second.modifiedTimeUs == stat.modifiedTimeUs() &&
        it->second.size == stat.size())
        return it->second.answer;

    std::optional<VersionAnswer> answer = askVersion(program);
    known[program] = KnownAnswer{ stat.modifiedTimeUs(), stat.size(), answer };
    return answer;
}

/// Whether there is a plugin, and it lists command among its commands.
bool handles(std::string_view command)
{
    const std::string program = getPath();
    if (program.empty())
        return false;

    const std::optional<VersionAnswer> version = versionOf(program);
    return version && version->commands.contains(std::string(command));
}

/// Watches a running program from a SocketPoll, without waiting for it, by the pipe that is its
/// standard output: gives its answer and what it printed once the output ends, or stops the
/// program once its time is up.
class ProgramWatch final : public Socket
{
public:
    /// Watches the program with pid, which started at start as what. The watch owns outputFd, the
    /// read end of the pipe that is the program's standard output.
    ProgramWatch(int outputFd, pid_t pid, std::string program, std::string what,
                 std::chrono::steady_clock::time_point start, Printed printed,
                 std::weak_ptr<AnswerFunction> onAnswer)
        : Socket(outputFd, Socket::Type::Unix)
        , _pid(pid)
        , _program(std::move(program))
        , _what(std::move(what))
        , _start(start)
        , _deadline(_start + getTimeout())
        , _printed(printed)
        , _onAnswer(std::move(onAnswer))
        , _reaped(false)
        , _killed(false)
        , _answered(false)
    {
    }

    ~ProgramWatch() override
    {
        // The poll let go of the program before it exited, e.g. as coolwsd stops.
        if (!_reaped)
        {
            LOG_WRN("File plugin [" << _program << "] " << _what
                                    << " is no longer watched, stopping it");
            killProgram(_pid);
            reapKilled(_pid);
        }
    }

    int getPollEvents(std::chrono::steady_clock::time_point now,
                      int64_t& timeoutMaxMicroS) override
    {
        // Wake up in time to stop the program. Once it is killed, its output ends as it exits.
        if (!_killed)
        {
            const int64_t untilDeadline =
                std::chrono::duration_cast<std::chrono::microseconds>(_deadline - now).count();
            timeoutMaxMicroS = std::max<int64_t>(0, std::min(timeoutMaxMicroS, untilDeadline));
        }

        return POLLIN;
    }

    void handlePoll(SocketDisposition& disposition, std::chrono::steady_clock::time_point now,
                    int events) override
    {
        if (events & (POLLIN | POLLHUP | POLLERR))
        {
            const OutputState state =
                readOutput(getFD(), _printed == Printed::Kept ? &_output : nullptr);
            if (state != OutputState::Open)
            {
                Access access = Access::Failed;
                if (state == OutputState::Failed)
                    LOG_SYS("File plugin [" << _program << "] " << _what
                                            << " cannot be read, killing it");
                else if (state == OutputState::TooLong)
                    LOG_ERR("File plugin [" << _program << "] " << _what << " printed more than "
                                            << MaxOutputSize << " bytes, killing it");

                if (state == OutputState::Ended && !_killed)
                    access = answerOfEnded(_pid, _program, _what, _start);
                else
                {
                    killProgram(_pid);
                    reapKilled(_pid);
                }

                _reaped = true;
                disposition.setClosed();
                answer(access);
                return;
            }
        }

        // A program that is killed but still runs, e.g. one stuck on a dead network mount, is
        // watched until its output ends instead of being waited for, so that the poll goes on.
        if (_killed)
            return;

        if (_onAnswer.expired())
        {
            withdraw();
        }
        else if (now >= _deadline)
        {
            LOG_ERR("File plugin [" << _program << "] " << _what << " did not finish in "
                                    << getTimeout() << ", killing it");
            killProgram(_pid);
            _killed = true;
            answer(Access::Failed);
        }
    }

    /// Stops the program, as nobody waits for its answer any more.
    void withdraw()
    {
        if (_reaped || _killed)
            return;

        LOG_INF("File plugin [" << _program << "] " << _what
                                << " is no longer needed, stopping it");
        killProgram(_pid);
        _killed = true;
        _answered = true;
    }

private:
    /// Gives the answer, once, if somebody still waits for it.
    void answer(Access access)
    {
        if (_answered)
            return;

        _answered = true;
        if (const std::shared_ptr<AnswerFunction> onAnswer = _onAnswer.lock())
            (*onAnswer)(access, _output);
    }

    const pid_t _pid;
    const std::string _program;
    const std::string _what;
    const std::chrono::steady_clock::time_point _start;
    const std::chrono::steady_clock::time_point _deadline;
    const Printed _printed;
    /// Expires when nobody waits for the answer any more.
    const std::weak_ptr<AnswerFunction> _onAnswer;
    std::string _output; ///< What the program printed so far.
    bool _reaped; ///< Whether the program was reaped or left behind, so its pid is not ours.
    bool _killed; ///< Whether the program was killed, and is watched only until it exits.
    bool _answered; ///< Whether the answer was given, or nobody waits for it any more.
};

/// A question to the program, which owns the function that takes the answer.
class AskedQuestion final : public Question
{
public:
    AskedQuestion(AnswerFunction onAnswer, const std::shared_ptr<SocketPoll>& poll)
        : _onAnswer(std::make_shared<AnswerFunction>(std::move(onAnswer)))
        , _poll(poll)
    {
    }

    ~AskedQuestion() override
    {
        _onAnswer.reset();
        if (const std::shared_ptr<SocketPoll> poll = _poll.lock())
            poll->addCallback(
                [watch = _watch]()
                {
                    if (const std::shared_ptr<ProgramWatch> programWatch = watch.lock())
                        programWatch->withdraw();
                });
    }

    std::weak_ptr<AnswerFunction> answer() const { return _onAnswer; }

    void setWatch(const std::shared_ptr<ProgramWatch>& watch) { _watch = watch; }

private:
    std::shared_ptr<AnswerFunction> _onAnswer;
    const std::weak_ptr<SocketPoll> _poll;
    std::weak_ptr<ProgramWatch> _watch;
};

/// Takes a credential that the program printed for the user of auth after a run that ended with
/// access, or drops the user's credential when the program refused with signin=again. who names
/// the run in the log.
/// Returns access, or Failed when what the program printed cannot be used.
Access takeCredential(const Authorization& auth, Access access, const std::string& output,
                      const std::string& who)
{
    if (access == Access::Allowed)
    {
        const std::optional<std::string> credential = printedValue(output, CredentialKey, who);
        if (!credential)
            return Access::Failed;

        if (!credential->empty())
            auth.getFilePluginCredential()->value = *credential;
        auth.getFilePluginCredential()->withdrawn = false;
    }
    else if (access == Access::Refused)
    {
        const std::optional<std::string> signIn = printedValue(output, SignInKey, who);
        if (!signIn)
            return Access::Failed;

        if (*signIn == SignInAgain)
        {
            LOG_INF("File plugin " << who << " says the user's credential no longer works");
            auth.getFilePluginCredential()->value.clear();
            // Only a program with "signin" can give the user a new one.
            auth.getFilePluginCredential()->withdrawn = handles(SignIn);
        }
    }

    return access;
}

/// Runs program in the given direction from source to target for the user of auth, and waits for
/// it.
/// Returns Allowed when the program exited with status 0 and wrote target.
Access passThrough(std::string_view direction, const std::string& source, const std::string& target,
                   const Authorization& auth)
{
    const std::string program = getPath();
    if (program.empty())
    {
        LOG_ERR("No file plugin to pass the document " << direction);
        return Access::Failed;
    }

    if (!versionOf(program))
        return Access::Failed;

    const std::string sourceAnonym = Anonymizer::anonymizeUrl(source);

    // Whatever is at target now is not the program's output.
    FileUtil::removeFile(target);

    const std::string what = std::string(direction) + " [" + sourceAnonym + ']';
    std::string output;
    const Access access =
        takeCredential(auth,
                       runProgram(program, { std::string(direction), source, target }, what,
                                  environmentOf(auth), &output),
                       output, what);
    if (access != Access::Allowed)
        return access;

    if (!FileUtil::Stat(target).isFile())
    {
        LOG_ERR("File plugin [" << program << "] " << direction << " wrote nothing for ["
                                << sourceAnonym << ']');
        return Access::Failed;
    }

    return Access::Allowed;
}

/// Gives question the answer access from poll, so that the answer always comes after the caller
/// returns, as when the program runs.
void answerLater(const AskedQuestion& question, Access access,
                 const std::shared_ptr<SocketPoll>& poll)
{
    if (!poll->addCallback(
            [answer = question.answer(), access]()
            {
                if (const std::shared_ptr<AnswerFunction> answerFunction = answer.lock())
                    (*answerFunction)(access, std::string());
            }))
        LOG_WRN("The poll to answer a file plugin question in has stopped, so there is no answer");
}

/// Runs the program with args and environment without waiting for it: onAnswer gets its answer,
/// and what it printed if printed is Kept, in the thread of poll, also when it cannot run, as long
/// as the returned Question lives. what names the call in the log.
std::unique_ptr<Question> askProgram(const std::vector<std::string>& args, const std::string& what,
                                     const std::vector<std::string>& environment,
                                     const std::shared_ptr<SocketPoll>& poll, Printed printed,
                                     AnswerFunction onAnswer)
{
    assert(poll && "Expected a poll to answer in");

    auto question = std::make_unique<AskedQuestion>(std::move(onAnswer), poll);

    std::shared_ptr<ProgramWatch> watch;
    const std::string program = getPath();
    if (program.empty())
    {
        LOG_ERR("No file plugin for " << what);
    }
    else if (versionOf(program))
    {
        const auto start = std::chrono::steady_clock::now();
        int outputFd = -1;
        const pid_t pid = startProgram(program, args, what, environment, outputFd);
        if (pid > 0)
            watch = std::make_shared<ProgramWatch>(outputFd, pid, program, what, start, printed,
                                                   question->answer());
    }

    if (watch)
    {
        question->setWatch(watch);
        if (!poll->insertNewSocket(std::move(watch)))
            LOG_WRN("The poll to watch file plugin " << what
                                                     << " in has stopped, so there is no answer");
        return question;
    }

    answerLater(*question, Access::Failed, poll);
    return question;
}

/// Runs a command for the user of auth like askProgram, and gives onAnswer the answer once the
/// credential that the program printed is taken.
std::unique_ptr<Question> askAndTakeCredential(const std::vector<std::string>& args,
                                               const std::string& what, const Authorization& auth,
                                               const std::shared_ptr<SocketPoll>& poll,
                                               std::function<void(Access)> onAnswer)
{
    return askProgram(
        args, what, environmentOf(auth), poll, Printed::Kept,
        [auth, what, onAnswer = std::move(onAnswer)](Access access, const std::string& output)
        { onAnswer(takeCredential(auth, access, output, what)); });
}

/// The answer to "signin start", with access Failed when what the program printed cannot be used.
void answerSignInStart(Access access, const std::string& output, const std::string& what,
                       const std::function<void(Access, const SignInWindow&)>& onStarted)
{
    SignInWindow window;
    if (access == Access::Allowed)
    {
        const std::optional<std::string> signIn = printedValue(output, SignInKey, what);
        const std::optional<std::string> url = printedValue(output, UrlKey, what);
        const std::optional<std::string> pending = printedValue(output, PendingKey, what);
        if (!signIn)
            access = Access::Failed;
        else if (*signIn == SignInNone)
            window.needed = false;
        else if (url && pending && Uri::isWebAddress(*url))
        {
            window.url = *url;
            window.pending = *pending;
        }
        else
        {
            LOG_ERR("File plugin " << what << " gave no web address to sign in at");
            access = Access::Failed;
        }
    }

    onStarted(access, window);
}

/// The answer to "signin finish", once the credential that the program printed is the user's.
void answerSignInFinish(const Authorization& auth, Access access, const std::string& output,
                        const std::string& what, const std::function<void(Access)>& onFinished)
{
    const std::optional<std::string> credential = printedValue(output, CredentialKey, what);
    if (access == Access::Allowed && credential && credential->empty())
    {
        LOG_ERR("File plugin " << what << " gave no credential");
        access = Access::Failed;
    }

    onFinished(takeCredential(auth, access, output, what));
}
} // namespace

bool isEnabled() { return !getPath().empty(); }

bool needsSignIn() { return handles(SignIn); }

bool checksLabels() { return handles(Label); }

std::vector<std::string> documentExtensions()
{
    const std::string program = getPath();
    if (program.empty())
        return {};

    const std::optional<VersionAnswer> version = versionOf(program);
    return version ? version->extensions : std::vector<std::string>();
}

std::optional<std::string> documentName(const std::string& wopiBaseFileName)
{
    const std::string program = getPath();
    if (program.empty())
    {
        LOG_ERR("No file plugin to name the document");
        return std::nullopt;
    }

    const std::optional<VersionAnswer> version = versionOf(program);
    if (!version)
        return std::nullopt;

    if (!version->commands.contains(std::string(Name)))
        return wopiBaseFileName;

    const std::string nameAnonym = Anonymizer::anonymizeUrl(wopiBaseFileName);
    const std::optional<std::string> output =
        runAndRead(program, { std::string(Name), wopiBaseFileName },
                   std::string(Name) + " [" + nameAnonym + ']');
    if (!output)
        return std::nullopt;

    const std::optional<std::string> printedName =
        printedValue(*output, FilenameKey, '[' + program + "] " + std::string(Name));
    if (!printedName)
        return std::nullopt;

    const std::string& name = *printedName;
    if (name.empty())
        return wopiBaseFileName;

    if (!FileUtil::isPlainFileName(name))
    {
        LOG_ERR("File plugin [" << program << "] named [" << nameAnonym << "] as ["
                                << Anonymizer::anonymizeUrl(name)
                                << "], which is not a plain file name");
        return std::nullopt;
    }

    LOG_INF("File plugin [" << program << "] names [" << nameAnonym << "] as ["
                            << Anonymizer::anonymizeUrl(name) << ']');
    return name;
}

std::unique_ptr<Question> startSignIn(const Authorization& auth, const std::string& redirect,
                                      const std::string& state, const std::string& userId,
                                      const std::string& wopiBaseFileName,
                                      const std::shared_ptr<SocketPoll>& poll,
                                      std::function<void(Access, const SignInWindow&)> onStarted)
{
    const std::string what = std::string(SignIn) + ' ' + std::string(Start);
    return askProgram(
        { std::string(SignIn), std::string(Start), redirect }, what,
        environmentOf(auth, { "SIGNIN_STATE=" + state, "WOPI_USER_ID=" + userId,
                              "WOPI_BASE_FILE_NAME=" + wopiBaseFileName }),
        poll, Printed::Kept,
        [what, onStarted = std::move(onStarted)](Access access, const std::string& output)
        { answerSignInStart(access, output, what, onStarted); });
}

std::unique_ptr<Question> finishSignIn(const Authorization& auth, const std::string& pending,
                                       const std::string& callbackQuery, const std::string& userId,
                                       const std::shared_ptr<SocketPoll>& poll,
                                       std::function<void(Access)> onFinished)
{
    const std::string what = std::string(SignIn) + ' ' + std::string(Finish);
    return askProgram(
        { std::string(SignIn), std::string(Finish) }, what,
        environmentOf(auth, { "SIGNIN_PENDING=" + pending, "SIGNIN_CALLBACK=" + callbackQuery,
                              "WOPI_USER_ID=" + userId }),
        poll, Printed::Kept,
        [auth, what, onFinished = std::move(onFinished)](Access access, const std::string& output)
        { answerSignInFinish(auth, access, output, what, onFinished); });
}

std::unique_ptr<Question> checkAccess(const Authorization& auth, const std::string& fileFromWopi,
                                      const std::shared_ptr<SocketPoll>& poll,
                                      std::function<void(Access)> onAnswer)
{
    const std::string what =
        std::string(Join) + " [" + Anonymizer::anonymizeUrl(fileFromWopi) + ']';
    return askProgram(
        { std::string(Join), fileFromWopi }, what, environmentOf(auth), poll, Printed::Kept,
        [auth, what, onAnswer = std::move(onAnswer)](Access access, const std::string& output)
        {
            access = takeCredential(auth, access, output, what);
            if (access == Access::Allowed)
            {
                const std::optional<std::string> readOnly =
                    printedValue(output, ReadOnlyKey, what);
                if (readOnly == "true")
                    access = Access::ReadOnly;
                else if (!readOnly || (!readOnly->empty() && *readOnly != "false"))
                {
                    LOG_ERR("File plugin " << what << " printed a " << ReadOnlyKey
                                           << "= that is neither true nor false");
                    access = Access::Failed;
                }
            }

            onAnswer(access);
        });
}

Access openFile(const Authorization& auth, const std::string& fileFromWopi,
                const std::string& localFile)
{
    return passThrough(In, fileFromWopi, localFile, auth);
}

std::unique_ptr<Question> saveFile(const Authorization& auth, const std::string& localFile,
                                   const std::string& fileToWopi,
                                   const std::string& originalFromWopi,
                                   const std::string& wopiBaseFileName,
                                   const std::shared_ptr<SocketPoll>& poll,
                                   std::function<void(Access)> onSaved)
{
    // Whatever is at fileToWopi now is not the program's output.
    FileUtil::removeFile(fileToWopi);

    std::vector<std::string> args = { std::string(Out), localFile, fileToWopi, wopiBaseFileName };
    if (!originalFromWopi.empty())
        args.push_back(originalFromWopi);

    const std::string what = std::string(Out) + " [" + Anonymizer::anonymizeUrl(localFile) + ']';
    return askAndTakeCredential(args, what, auth, poll,
                                [fileToWopi, what, onSaved = std::move(onSaved)](Access access)
                                {
                                    if (access == Access::Allowed &&
                                        !FileUtil::Stat(fileToWopi).isFile())
                                    {
                                        LOG_ERR("File plugin " << what << " wrote nothing");
                                        access = Access::Failed;
                                    }

                                    onSaved(access);
                                });
}

std::unique_ptr<Question> labelChanged(const Authorization& auth,
                                       const std::string& wopiBaseFileName,
                                       const SecurityLabelChange& change,
                                       const std::shared_ptr<SocketPoll>& poll,
                                       std::function<void(Access)> onAnswer)
{
    if (!handles(Label))
    {
        LOG_DBG("File plugin is not told of security label changes");
        return nullptr;
    }

    const std::string what =
        std::string(Label) + " [" + Anonymizer::anonymizeUrl(wopiBaseFileName) + ']';
    return askProgram(
        { std::string(Label), wopiBaseFileName, change.oldClassification, change.classification },
        what,
        environmentOf(auth, { "COOL_SECURITY_LABEL_ACTION=" + change.action,
                              "COOL_SECURITY_LABEL_MARKING=" + change.marking,
                              "COOL_SECURITY_LABEL_OLD_MARKING=" + change.oldMarking,
                              "COOL_SECURITY_LABEL_OLD=" + change.oldLabel,
                              "COOL_SECURITY_LABEL_NEW=" + change.label }),
        poll, Printed::Dropped,
        [onAnswer = std::move(onAnswer)](Access access, const std::string& /*output*/)
        { onAnswer(access); });
}

} // namespace FilePlugin

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
