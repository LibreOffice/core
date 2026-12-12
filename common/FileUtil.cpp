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
 * Cross-platform file and directory utilities.
 * Functions: copy(), removeFile(), stat(), updateTimestamps()
 */

#include <config.h>

#include "FileUtil.hpp"

#include <common/Anonymizer.hpp>
#include <common/Log.hpp>
#include <common/NumUtil.hpp>
#include <common/Unit.hpp>
#include <common/Util.hpp>

#include <Poco/File.h>
#include <Poco/Path.h>
#include <Poco/SHA2Engine.h>

#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>

#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace FileUtil
{
    DownloadJailPath createDownloadJailPath(const std::string& jailDocRoot,
                                            const std::string& filename)
    {
        DownloadJailPath result;
        result.tmpDir = Util::rng::getFilename(64);
        createDirectory(jailDocRoot + '/' + result.tmpDir);
        result.urlInJail = result.tmpDir + '/' + filename;
        result.absolutePath = jailDocRoot + result.urlInJail;
        return result;
    }

    namespace
    {
    // Handle short writes and EINTR
    ssize_t writeBuffer(int to, const char* buffer, size_t size, const std::string& toPath)
    {
        size_t count = size;
        const char* ptr = buffer;
        while (count)
        {
            ssize_t written;
            while ((written = writeToFD(to, ptr, count)) < 0 && errno == EINTR)
                LOG_TRC("EINTR writing to " << Anonymizer::anonymizeUrl(toPath));
            if (written < 0)
                return -1;
            count -= written;
            ptr += written;
        }
        return size;
    }

    /// Reads fromFd to its end and writes what it reads to toFd. Returns the number of bytes
    /// copied, and throws on failure. The paths are only for messages.
    off_t copyContents(int fromFd, int toFd, const std::string& fromPath,
                       const std::string& toPath)
    {
        char buffer[64 * 1024];

        off_t bytesIn = 0;
        do
        {
            ssize_t n;
            while ((n = readFromFD(fromFd, buffer, sizeof(buffer))) < 0 && errno == EINTR)
                LOG_TRC("EINTR reading from " << Anonymizer::anonymizeUrl(fromPath));
            if (n < 0)
                throw std::runtime_error("Failed to read from " +
                                         Anonymizer::anonymizeUrl(fromPath) + " at " +
                                         std::to_string(bytesIn) + " bytes in");

            bytesIn += n;
            if (n == 0) // EOF
                break;
            assert (off_t(sizeof (buffer)) >= n);

            if (writeBuffer(toFd, buffer, n, toPath) < 0)
            {
                throw std::runtime_error("Failed to write " + std::to_string(n) + " bytes to " +
                                         Anonymizer::anonymizeUrl(toPath) + " at " +
                                         std::to_string(bytesIn) + " bytes into " +
                                         Anonymizer::anonymizeUrl(fromPath));
            }
        } while (true);
        return bytesIn;
    }
    } // namespace

    bool copy(const std::string& fromPath, const std::string& toPath, bool log, bool throw_on_error,
              LOG_CAPTURE_CALLER)
    {
        int from = -1, to = -1;
        try
        {
            from = openFileAsFD(fromPath, O_RDONLY);
            if (from < 0)
                throw std::runtime_error("Failed to open src " +
                                         Anonymizer::anonymizeUrl(fromPath));

            struct stat st;
            if (fstat(from, &st) != 0)
                throw std::runtime_error("Failed to fstat src " +
                                         Anonymizer::anonymizeUrl(fromPath));

            to = openFileAsFD(toPath, O_CREAT | O_TRUNC | O_WRONLY, st.st_mode);
            if (to < 0)
                throw std::runtime_error("Failed to open dest " + Anonymizer::anonymizeUrl(toPath));

            // Logging may be redundant and/or noisy.
            if (log)
                LOG_INF("Copying " << st.st_size << " bytes from "
                                   << Anonymizer::anonymizeUrl(fromPath) << " to "
                                   << Anonymizer::anonymizeUrl(toPath));

            const off_t bytesIn = copyContents(from, to, fromPath, toPath);
            if (bytesIn != st.st_size)
            {
                LOG_WRN("Unusual: file " << Anonymizer::anonymizeUrl(fromPath)
                                         << " changed size "
                                            "during copy from "
                                         << st.st_size << " to " << bytesIn);
            }
            closeFD(from);
            closeFD(to);
            return true;
        }
        catch (const std::exception& ex)
        {
            std::ostringstream oss;
            oss << "Error while copying from " << Anonymizer::anonymizeUrl(fromPath) << " to "
                << Anonymizer::anonymizeUrl(toPath) << ": " << ex.what();
            const std::string err = oss.str();
            LOG_ERR(err);
            closeFD(from);
            closeFD(to);
            unlinkFile(toPath);
            if (throw_on_error)
                throw std::runtime_error(err);
        }

        return false;
    }

    std::string hostPath(const std::string& path)
    {
        if (std::optional<std::string> host = portalHostPath(path))
            return *host;
        return realpath(path);
    }

    std::string hostPathOfTarget(const std::string& path)
    {
        if (Stat(path).exists())
            return hostPath(path);
        if (std::optional<std::string> host = portalHostPath(path))
            return *host;

        const std::size_t slash = path.find_last_of('/');
        if (slash == std::string::npos || slash == 0)
            return path;
        const std::string folder = path.substr(0, slash);
        if (!Stat(folder).exists())
            return path;
        return hostPath(folder) + path.substr(slash);
    }

    std::string createRandomTmpDir(std::string root)
    {
        return createTmpDir("cool-" + Util::rng::getFilename(16), std::move(root));
    }

    std::string createTmpDir(const std::string& dirName, std::string root)
    {
        if (root.empty())
            root = getSysTempDirectoryPath();

        Poco::File(root).createDirectories();

        // Don't const to allow for automatic move on return.
        std::string newTmp = root + '/' + dirName;
        if (makeDirectory(newTmp) < 0)
        {
            LOG_SYS("Failed to create temp directory [" << newTmp << ']');
            return root;
        }
        return newTmp;
    }

    bool copyAtomic(const std::string& fromPath, const std::string& toPath, bool preserveTimestamps,
                    LOG_CAPTURE_CALLER)
    {
        const std::string randFilename = toPath + Util::rng::getFilename(12);
        if (copy(fromPath, randFilename, /*log=*/false, /*throw_on_error=*/false))
        {
            if (preserveTimestamps)
            {
                const Stat st(fromPath);
#ifndef _WIN32
                updateTimestamps(randFilename,
#if defined(IOS) || defined(MACOS)
                                 st.sb().st_atimespec, st.sb().st_mtimespec
#else
                                 st.sb().st_atim, st.sb().st_mtim
#endif
                                 );
#endif
            }

            // Now rename atomically, replacing any existing files with the same name.
            if (rename(randFilename.c_str(), toPath.c_str()) == 0)
                return true;

            LOG_SYS("Failed to copy [" << fromPath << "] -> [" << toPath
                                       << "] while atomically renaming:");
            removeFile(randFilename, false); // Cleanup.
        }

        return false;
    }

    void removeFileAndEmptyParent(const std::string& path)
    {
        removeFile(path);
        const std::string parent = Poco::Path(path).parent().toString();
        if (isEmptyDirectory(parent))
            removeFile(parent);
    }

    bool compareFileContents(const std::string& rhsPath, const std::string& lhsPath)
    {
        std::ifstream rhs;
        openFileToIFStream(rhsPath, rhs, std::ifstream::binary | std::ifstream::ate);
        if (rhs.fail())
            return false;

        std::ifstream lhs;
        openFileToIFStream(lhsPath, lhs, std::ifstream::binary | std::ifstream::ate);
        if (lhs.fail())
            return false;

        if (rhs.tellg() != lhs.tellg())
            return false;

        rhs.seekg(0, std::ifstream::beg);
        lhs.seekg(0, std::ifstream::beg);
        return std::equal(std::istreambuf_iterator<char>(rhs.rdbuf()),
                          std::istreambuf_iterator<char>(),
                          std::istreambuf_iterator<char>(lhs.rdbuf()));
    }

    void copyDirectoryRecursive(std::string_view srcDir, std::string_view destDir, bool log)
    {
        namespace fs = std::filesystem;
        try
        {
            for (const auto& entry : fs::recursive_directory_iterator(srcDir))
            {
                // Calculate relative path from source
                const auto relativePath = fs::relative(entry.path(), srcDir);
                const auto targetPath = fs::path(destDir) / relativePath;

                // Create directory with writable permissions (default)
                if (entry.is_directory())
                    fs::create_directories(targetPath);
                else if (entry.is_regular_file())
                    FileUtil::copy(entry.path().string<char>(), targetPath.string<char>(),
                                   log, false);
            }
        }
        catch (const std::exception& ex)
        {
            LOG_ERR("Failed to copy srcDir[" << srcDir << "to destDir[" << destDir
                                             << "] with error[" << ex.what() << ']');
        }
    }

    std::unique_ptr<std::vector<char>> readFile(const std::string& path, std::size_t maxSize)
    {
        auto data = std::make_unique<std::vector<char>>();
        return (readFile(path, *data, maxSize) >= 0) ? std::move(data) : nullptr;
    }

#ifndef _WIN32
    std::optional<std::string> readSymlinkTarget(const char *fpath, decltype(stat::st_size) stat_size)
    {
        // For a symlink st_size is the length of the target path,
        // but fall back to PATH_MAX if it is not a sane value.
        const std::size_t size =
            (stat_size > 0 && stat_size < PATH_MAX) ? stat_size : PATH_MAX;
        std::string target(size, '\0');
        char* target_data = target.data();
        const ssize_t written = ::readlink(fpath, target_data, size);
        if (written <= 0 || NumUtil::makeUnsigned(written) > size)
        {
            return {};
        }
        target.resize(written);

        return target;
    }
#endif

    namespace
    {
    // The path with each "." dropped and each ".." removing the name before it, as text and without
    // following links, or nothing when a ".." would go above the root.
    std::optional<std::string> resolveFromJailRoot(const std::string& path)
    {
        std::vector<std::string> components;
        for (const std::string& component : Util::splitStringToVector(path, '/'))
        {
            if (component == "..")
            {
                if (components.empty())
                    return std::nullopt;
                components.pop_back();
            }
            else if (component != ".")
                components.push_back(component);
        }

        std::string resolved = path.starts_with('/') ? "/" : "";
        for (std::size_t i = 0; i < components.size(); ++i)
        {
            if (i > 0)
                resolved += '/';
            resolved += components[i];
        }
        if (!components.empty() &&
            (path.ends_with('/') || path.ends_with("/.") || path.ends_with("/..")))
            resolved += '/';
        return resolved;
    }

    // The local directory that the jail's root, or its /tmp, maps to, and the local path to
    // localPath under it. Both are empty when a ".." in localPath goes above the root.
    std::pair<std::string, std::string> localPathToJail(bool usingMountNamespaces,
                                                        std::string localStorePath,
                                                        std::string localPath)
    {
        std::optional<std::string> resolved = resolveFromJailRoot(localPath);
        if (!resolved)
        {
            LOG_WRN("Path [" << Anonymizer::anonymizeUrl(localPath) << "] goes above the jail root");
            return {};
        }
        localPath = std::move(*resolved);

        // Use where mountJail of kit/Kit.cpp mounts /tmp for this path *from* rather than
        // where it is mounted *to*, so this process doesn't need the mount visible to it
        if (usingMountNamespaces && !localPath.empty())
        {
            Poco::Path jailPath(localPath);
            const std::string jailPathDir = jailPath[0];
            if (jailPathDir == "tmp")
            {
                // A bare "tmp" is the directory itself.
                if (jailPath.depth() > 0)
                    jailPath.popFrontDirectory();
                else
                    jailPath.setFileName(std::string());

                Poco::Path localStorageDir(localStorePath);
                localStorageDir.makeDirectory();
                const std::string jailId = localStorageDir[localStorageDir.depth() - 1];
                localStorageDir.popDirectory();

                localStorageDir.pushDirectory(jailPathDir);

                std::string tmpMapping("cool-");
                tmpMapping.append(jailId);

                localStorageDir.pushDirectory(tmpMapping);

                localStorePath = localStorageDir.toString();

                localPath = jailPath.toString();
            }
        }

        // /chroot/jailId/user/doc/childId
        const Poco::Path rootPath(localStorePath, localPath);

        return { localStorePath, rootPath.toString() };
    }
    } // namespace

    std::string buildLocalPathToJail(bool usingMountNamespaces, std::string localStorePath, std::string localPath)
    {
        const std::string path =
            localPathToJail(usingMountNamespaces, std::move(localStorePath), std::move(localPath))
                .second;
        if (!path.empty())
            Poco::File(path).createDirectories();

        return path;
    }

    std::string findFileInJail(bool usingMountNamespaces, std::string localJailRoot,
                               std::string jailPath)
    {
        auto [localDir, localPath] =
            localPathToJail(usingMountNamespaces, std::move(localJailRoot), std::move(jailPath));
        if (localPath.empty() || !Poco::File(localPath).exists())
            return std::string();

        // realpath follows every link, so the file is inside the jail only when its real path is
        // under the real path of the directory the jail maps to.
        const std::optional<std::string> realPath = resolveRealpath(localPath.c_str());
        if (!realPath)
        {
            LOG_WRN_SYS("File [" << Anonymizer::anonymizeUrl(localPath) << "] does not resolve");
            return std::string();
        }

        std::optional<std::string> realDir = resolveRealpath(localDir.c_str());
        if (!realDir)
        {
            LOG_WRN_SYS("Jail directory [" << localDir << "] does not resolve");
            return std::string();
        }

        if (!realDir->ends_with('/'))
            *realDir += '/';
        if (!realPath->starts_with(*realDir))
        {
            LOG_WRN("File [" << Anonymizer::anonymizeUrl(localPath) << "] is outside the jail");
            return std::string();
        }

        return localPath;
    }

#ifndef _WIN32
    namespace
    {
    /// Opens the directory localDir. With mount namespaces and no bind mounts, localDir is a link
    /// to the jail's /tmp, and that /tmp is opened from the jail root through no further link.
    int openJailDirectory(std::string localDir)
    {
        while (localDir.size() > 1 && localDir.ends_with('/'))
            localDir.pop_back();
        const int fd = ::open(localDir.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        if (fd >= 0)
            return fd;

        // With O_DIRECTORY a link fails with ENOTDIR rather than ELOOP, so ask readlink instead.
        const int openErrno = errno;
        char buffer[PATH_MAX];
        const ssize_t length = ::readlink(localDir.c_str(), buffer, sizeof(buffer));
        if (length <= 0 || length == static_cast<ssize_t>(sizeof(buffer)))
        {
            errno = openErrno;
            return -1;
        }
        std::string target(buffer, length);
        if (!target.starts_with('/'))
            target = localDir.substr(0, localDir.find_last_of('/') + 1) + target;
        while (target.size() > 1 && target.ends_with('/'))
            target.pop_back();
        const std::string::size_type slash = target.find_last_of('/');
        if (slash == 0 || slash == std::string::npos)
        {
            errno = openErrno;
            return -1;
        }

        const int rootFd =
            ::open(target.substr(0, slash).c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (rootFd < 0)
            return -1;
        const int tmpFd = ::openat(rootFd, target.substr(slash + 1).c_str(),
                                   O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        const int tmpOpenErrno = errno;
        ::close(rootFd);
        errno = tmpOpenErrno;
        return tmpFd;
    }

    /// Opens each directory the components name below localDir in turn, making the missing
    /// ones when makeMissing is true. Returns the last one, or -1.
    int openDirectoriesBelow(const std::string& localDir,
                             const std::vector<std::string>& components, bool makeMissing)
    {
        int dirFd = openJailDirectory(localDir);
        if (dirFd < 0)
        {
            LOG_SYS("Failed to open directory [" << Anonymizer::anonymizeUrl(localDir) << ']');
            return -1;
        }

        for (const std::string& component : components)
        {
            if (makeMissing && ::mkdirat(dirFd, component.c_str(), 0777) < 0 && errno != EEXIST)
            {
                LOG_SYS("Failed to make directory [" << Anonymizer::anonymizeUrl(component)
                                                     << "] below ["
                                                     << Anonymizer::anonymizeUrl(localDir) << ']');
                ::close(dirFd);
                return -1;
            }
            const int nextFd = ::openat(dirFd, component.c_str(),
                                        O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
            if (nextFd < 0 && errno == ENOENT)
                LOG_DBG("No directory [" << Anonymizer::anonymizeUrl(component) << "] below ["
                                         << Anonymizer::anonymizeUrl(localDir) << ']');
            else if (nextFd < 0)
                LOG_SYS("Directory [" << Anonymizer::anonymizeUrl(component) << "] below ["
                                      << Anonymizer::anonymizeUrl(localDir)
                                      << "] is not a real directory");
            ::close(dirFd);
            if (nextFd < 0)
                return -1;
            dirFd = nextFd;
        }

        return dirFd;
    }

    /// Copies fromFd to its end into toFd, and closes both. Returns true when all of it was
    /// written. The paths are only for messages.
    bool copyAndClose(int fromFd, int toFd, const std::string& fromPath, const std::string& toPath)
    {
        bool copied = true;
        try
        {
            copyContents(fromFd, toFd, fromPath, toPath);
        }
        catch (const std::exception& exception)
        {
            LOG_ERR(exception.what());
            copied = false;
        }

        ::close(fromFd);
        // A write error can be reported only when the file is closed.
        if (::close(toFd) != 0 && copied)
        {
            LOG_SYS("Failed to write [" << Anonymizer::anonymizeUrl(toPath) << ']');
            copied = false;
        }
        return copied;
    }

    /// Copies the file at localPath to a new file fileName in the directory dirFd.
    bool copyIntoDirectory(const std::string& localPath, int dirFd, const std::string& fileName)
    {
        const int from = ::open(localPath.c_str(), O_RDONLY | O_CLOEXEC);
        if (from < 0)
        {
            LOG_SYS("Failed to open [" << Anonymizer::anonymizeUrl(localPath) << ']');
            return false;
        }

        // A link at the name is removed itself, not what it points to.
        ::unlinkat(dirFd, fileName.c_str(), 0);
        const int to = ::openat(dirFd, fileName.c_str(),
                                O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0666);
        if (to < 0)
        {
            LOG_SYS("Failed to create [" << Anonymizer::anonymizeUrl(fileName) << ']');
            ::close(from);
            return false;
        }

        const bool copied = copyAndClose(from, to, localPath, fileName);
        if (!copied)
            ::unlinkat(dirFd, fileName.c_str(), 0);
        return copied;
    }

    /// The names of the directories below localDir on the way to localPath, ending with the file
    /// name, or nothing when localPath does not name a file under localDir or has a "." or "..".
    std::vector<std::string> componentsBelow(const std::string& localDir,
                                             const std::string& localPath)
    {
        if (localPath.size() <= localDir.size() || !localPath.starts_with(localDir) ||
            localPath.ends_with('/') ||
            (!localDir.ends_with('/') && localPath[localDir.size()] != '/'))
        {
            return {};
        }

        std::vector<std::string> components =
            Util::splitStringToVector(localPath.substr(localDir.size()), '/');
        for (const std::string& component : components)
        {
            if (component == "." || component == "..")
                return {};
        }
        return components;
    }

    /// The flags to open a file for reading with, so that a FIFO at the name returns at once and a
    /// terminal at the name does not become the controlling terminal.
    constexpr int ReadFlags = O_RDONLY | O_NONBLOCK | O_NOCTTY | O_NOFOLLOW | O_CLOEXEC;

    void logOpenFailure(const std::string& path)
    {
        if (errno == ENOENT)
            LOG_DBG("No file [" << Anonymizer::anonymizeUrl(path) << ']');
        else
            LOG_SYS("Failed to open [" << Anonymizer::anonymizeUrl(path) << ']');
    }

    /// Returns fd, in blocking mode, when it is open on a regular file. Otherwise closes it and
    /// returns -1.
    int keepIfRegularFile(int fd, const std::string& path)
    {
        if (fd < 0)
            return -1;

        struct stat st;
        if (::fstat(fd, &st) != 0)
            LOG_SYS("Failed to stat [" << Anonymizer::anonymizeUrl(path) << ']');
        else if (!S_ISREG(st.st_mode))
            LOG_WRN("[" << Anonymizer::anonymizeUrl(path) << "] is not a regular file");
        else
        {
            const int flags = ::fcntl(fd, F_GETFL);
            if (flags >= 0 && ::fcntl(fd, F_SETFL, flags & ~O_NONBLOCK) == 0)
                return fd;
            LOG_SYS("Failed to make [" << Anonymizer::anonymizeUrl(path) << "] blocking");
        }

        ::close(fd);
        return -1;
    }
    } // namespace

    namespace
    {
    /// Opens the directory that holds localPath, reached from localDir through no link, and sets
    /// fileName to the name of localPath in it. Returns the directory, or -1.
    int openParentBelow(const std::string& localDir, const std::string& localPath,
                        std::string& fileName)
    {
        std::vector<std::string> components = componentsBelow(localDir, localPath);
        if (components.empty())
        {
            LOG_WRN("[" << Anonymizer::anonymizeUrl(localPath) << "] is not a file below ["
                        << Anonymizer::anonymizeUrl(localDir) << ']');
            return -1;
        }

        fileName = std::move(components.back());
        components.pop_back();
        return openDirectoriesBelow(localDir, components, /*makeMissing=*/false);
    }

    /// Opens for reading the regular file at localPath, reached from localDir through no link.
    int openFileBelow(const std::string& localDir, const std::string& localPath)
    {
        std::string fileName;
        const int dirFd = openParentBelow(localDir, localPath, fileName);
        if (dirFd < 0)
            return -1;

        const int fd = ::openat(dirFd, fileName.c_str(), ReadFlags);
        if (fd < 0)
            logOpenFailure(localPath);
        ::close(dirFd);
        return keepIfRegularFile(fd, localPath);
    }

    /// The local directory to reach localPath from. This is the jail root, or, with mount
    /// namespaces, the directory the jail's /tmp is mounted from when localPath is below it.
    std::string localRootOfJailFile(bool usingMountNamespaces, const std::string& localJailRoot,
                                    const std::string& localPath)
    {
        if (usingMountNamespaces)
        {
            std::string tmpDir = localPathToJail(true, localJailRoot, "/tmp/").first;
            if (!componentsBelow(tmpDir, localPath).empty())
                return tmpDir;
        }
        return localJailRoot;
    }
    } // namespace

    int openFileInJail(bool usingMountNamespaces, std::string localJailRoot, std::string jailPath)
    {
        const auto [localDir, localPath] =
            localPathToJail(usingMountNamespaces, std::move(localJailRoot), std::move(jailPath));
        return openFileBelow(localDir, localPath);
    }

    int openLocalFileInJail(bool usingMountNamespaces, const std::string& localJailRoot,
                            const std::string& localPath)
    {
        return openFileBelow(localRootOfJailFile(usingMountNamespaces, localJailRoot, localPath),
                             localPath);
    }

    bool copyLocalFileFromJail(bool usingMountNamespaces, const std::string& localJailRoot,
                               const std::string& localPath, const std::string& toPath)
    {
        const int from = openLocalFileInJail(usingMountNamespaces, localJailRoot, localPath);
        if (from < 0)
            return false;

        const int to = ::open(toPath.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
        if (to < 0)
        {
            LOG_SYS("Failed to create [" << Anonymizer::anonymizeUrl(toPath) << ']');
            ::close(from);
            return false;
        }

        const bool copied = copyAndClose(from, to, localPath, toPath);
        if (!copied)
            ::unlink(toPath.c_str());
        return copied;
    }

    bool removeLocalFileInJail(bool usingMountNamespaces, const std::string& localJailRoot,
                               const std::string& localPath)
    {
        const std::string localRoot =
            localRootOfJailFile(usingMountNamespaces, localJailRoot, localPath);
        std::string fileName;
        const int dirFd = openParentBelow(localRoot, localPath, fileName);
        if (dirFd < 0)
            return false;

        const bool removed = ::unlinkat(dirFd, fileName.c_str(), 0) == 0;
        if (!removed && errno != ENOENT)
            LOG_SYS("Failed to remove [" << Anonymizer::anonymizeUrl(localPath) << ']');
        ::close(dirFd);
        return removed;
    }

    bool renameLocalFileInJail(bool usingMountNamespaces, const std::string& localJailRoot,
                               const std::string& localPath, const std::string& toLocalPath)
    {
        const std::size_t nameAt = toLocalPath.rfind('/') + 1;
        const std::string toFileName = toLocalPath.substr(nameAt);
        const bool sameDirectory = nameAt != 0 && localPath.rfind('/') + 1 == nameAt &&
                                   localPath.compare(0, nameAt, toLocalPath, 0, nameAt) == 0;
        if (!sameDirectory)
        {
            LOG_WRN("[" << Anonymizer::anonymizeUrl(toLocalPath) << "] is not a name beside ["
                        << Anonymizer::anonymizeUrl(localPath) << ']');
            return false;
        }

        const std::string localRoot =
            localRootOfJailFile(usingMountNamespaces, localJailRoot, localPath);
        std::string fileName;
        const int dirFd = openParentBelow(localRoot, localPath, fileName);
        if (dirFd < 0)
            return false;

        const bool renamed = ::renameat(dirFd, fileName.c_str(), dirFd, toFileName.c_str()) == 0;
        if (!renamed && errno != ENOENT)
        {
            LOG_SYS("Failed to rename [" << Anonymizer::anonymizeUrl(localPath) << "] to ["
                                         << Anonymizer::anonymizeUrl(toLocalPath) << ']');
        }
        ::close(dirFd);
        return renamed;
    }

    std::string moveFileIntoJail(bool usingMountNamespaces, std::string localJailRoot,
                                 std::string jailPath, const std::string& localPath)
    {
        std::string localDir, destination;
        std::tie(localDir, destination) =
            localPathToJail(usingMountNamespaces, std::move(localJailRoot), std::move(jailPath));

        bool moved = false;
        std::vector<std::string> components = componentsBelow(localDir, destination);
        if (!components.empty())
        {
            const std::string fileName = std::move(components.back());
            components.pop_back();
            const int dirFd = openDirectoriesBelow(localDir, components, /*makeMissing=*/true);
            if (dirFd >= 0)
            {
                moved = ::renameat(AT_FDCWD, localPath.c_str(), dirFd, fileName.c_str()) == 0;
                // A staged file on another file system, such as a tmpfs /tmp, is copied instead.
                if (!moved && errno == EXDEV)
                {
                    moved = copyIntoDirectory(localPath, dirFd, fileName);
                    if (moved)
                        removeFile(localPath);
                }
                else if (!moved)
                    LOG_SYS("Failed to rename [" << Anonymizer::anonymizeUrl(localPath) << ']');
                ::close(dirFd);
            }
        }

        if (!moved)
        {
            LOG_ERR("Failed to move [" << Anonymizer::anonymizeUrl(localPath) << "] to ["
                                       << Anonymizer::anonymizeUrl(destination) << ']');
            return std::string();
        }
        return destination;
    }
#endif

    std::pair<std::string, std::string> buildPathsToJail(bool usingMountNamespaces, bool noCapsForKit,
                                                         std::string localJailRoot, std::string jailDir)
    {
        std::string localDir = FileUtil::buildLocalPathToJail(
            usingMountNamespaces, std::move(localJailRoot), jailDir);

        // This is the location of the file as seen by the kit, the location as
        // seen inside the jail. Ideally (and typically) noCaps is false, and
        // the path inside the jail is simply 'jailDir'. But if noCaps is true,
        // then chroot isn't possible and the jail is forced to work with the
        // same paths as used outside the jail.
        if (noCapsForKit)
            jailDir = localDir;

        return std::make_pair(localDir, jailDir);
    }

    ssize_t read(int fd, void* buf, size_t nbytes)
    {
        char* p = static_cast<char*>(buf);

        while (nbytes)
        {
            ssize_t n = readFromFD(fd, p, nbytes);
            if (n < 0)
            {
                if (errno == EINTR)
                    continue;

                return -1; // Error.
            }

            if (n == 0) // EOF.
                break;

            assert(n >= 0 && "Expected a positive read byte-count");
            assert(NumUtil::makeUnsigned(n) <= nbytes && "Unexpectedly read more than requested");

            nbytes -= n;
            p += n;
        }

        return p - static_cast<char*>(buf);
    }

} // namespace FileUtil

namespace
{

    struct fs
    {
        fs(const std::string& path, dev_t dev)
            : _path(path), _dev(dev)
        {
        }

        const std::string& getPath() const { return _path; }

        dev_t getDev() const { return _dev; }

    private:
        std::string _path;
        dev_t _dev;
    };

    struct fsComparator
    {
        bool operator() (const fs& lhs, const fs& rhs) const
        {
            return (lhs.getDev() < rhs.getDev());
        }
    };

    std::mutex fsmutex;
    std::set<fs, fsComparator> filesystems;

} // anonymous namespace

namespace FileUtil
{
    void registerFileSystemForDiskSpaceChecks(const std::string& path)
    {
        const std::string::size_type lastSlash = path.rfind('/');
        assert(path.empty() || lastSlash != std::string::npos);
        if (lastSlash != std::string::npos)
        {
            const std::string dirPath = path.substr(0, lastSlash + 1) + '.';
            LOG_INF("Registering filesystem for space checks: [" << dirPath << ']');

            std::lock_guard<std::mutex> lock(fsmutex);

            struct stat s;
            if (getStatOfFile(dirPath, s) == 0)
            {
                filesystems.insert(fs(dirPath, s.st_dev));
            }
        }
    }

    std::string checkDiskSpaceOnRegisteredFileSystems(const bool cacheLastCheck)
    {
        static std::chrono::steady_clock::time_point lastCheck;
        static std::string lastResult;
        std::chrono::steady_clock::time_point now(std::chrono::steady_clock::now());

        std::lock_guard<std::mutex> lock(fsmutex);

        if (cacheLastCheck)
        {
            // Don't check more often than once a minute
            if ((now - lastCheck) < std::chrono::minutes(1))
                return lastResult;

            lastCheck = now;
        }

        for (const auto& i: filesystems)
        {
            if (!checkDiskSpace(i.getPath()))
            {
                if (cacheLastCheck)
                    lastResult = i.getPath();
                return i.getPath();
            }
        }

        if (cacheLastCheck)
            lastResult = std::string();
        return std::string();
    }

    bool checkDiskSpace(const std::string& path)
    {
        assert(!path.empty());

        if (!Util::isMobileApp())
        {
            bool hookResult = true;
            if (UnitBase::get().filterCheckDiskSpace(path, hookResult))
                return hookResult;
        }

        // we should be able to run just OK with 5GB for production or 1GB for development
        constexpr int64_t gb = Util::isDebugEnabled() ? 1 : 5;

        constexpr int64_t ENOUGH_SPACE = gb*1024*1024*1024;

        return platformDependentCheckDiskSpace(path, ENOUGH_SPACE);

        return true;
    }

    std::string extractFileExtension(const std::string& path)
    {
        return Util::splitLast(path, '.', true).second;
    }

    bool isPlainFileName(std::string_view name)
    {
        if (name.empty() || name == "." || name == "..")
            return false;
        return std::none_of(name.begin(), name.end(),
                            [](unsigned char c)
                            { return c == '/' || c == '\\' || c < 0x20 || c == 0x7f; });
    }

    bool isPlainExtension(std::string_view extension)
    {
        if (extension.empty())
            return false;
        return std::all_of(extension.begin(), extension.end(),
                           [](unsigned char c) { return c < 0x80 && std::isalnum(c); });
    }

    std::string sha256Base64(const std::string& path)
    {
        std::ifstream file(path, std::ios::binary);
        if (!file.is_open())
        {
            LOG_WRN("Cannot open [" << path << "] to hash it");
            return std::string();
        }

        Poco::SHA2Engine engine(Poco::SHA2Engine::SHA_256);

        std::vector<char> buffer(64 * 1024);
        while (file.read(buffer.data(), buffer.size()) || file.gcount() > 0)
        {
            engine.update(buffer.data(), file.gcount());
        }

        if (file.bad())
        {
            LOG_WRN("Failed to read [" << path << "] to hash it");
            return std::string();
        }

        return Util::base64Encode(engine.digest());
    }

} // namespace FileUtil

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
