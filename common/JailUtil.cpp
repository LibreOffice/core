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
 * Jail filesystem setup and management utilities.
 * Functions: setupJail(), cleanupJails(), loopMountroot()
 */

#include <config.h>

#include "JailUtil.hpp"

#include <common/CoolMount.hpp>
#include <common/FileUtil.hpp>
#include <common/Log.hpp>
#include <common/NumUtil.hpp>
#include <common/SigUtil.hpp>
#include <common/Unit.hpp>
#include <common/Util.hpp>

#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <fcntl.h>
#include <fstream>
#include <string>
#include <string_view>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sysexits.h>
#include <unistd.h>
#include <utility>
#include <vector>

#include <Poco/File.h>
#include <Poco/Path.h>

#ifdef __linux__
#include <sys/sysmacros.h>
#endif

namespace JailUtil
{

namespace
{

const std::string CoolTestMountpoint = "cool_test_mount";

#ifdef __linux__
void setdeny()
{
    std::ofstream of("/proc/self/setgroups");
    of << "deny";
}

void mapuser(uid_t origuid, uid_t newuid, gid_t origgid, gid_t newgid)
{
    {
        std::ofstream of("/proc/self/uid_map");
        of << newuid << " " << origuid << " 1";
    }

    {
        std::ofstream of("/proc/self/gid_map");
        of << newgid << " " << origgid << " 1";
    }
}

/// Contents of a small file, empty when it cannot be read.
std::string readWholeFile(const std::string& path, std::size_t maxSize)
{
    std::vector<char> buffer;
    if (FileUtil::readFile(path, buffer, maxSize) <= 0)
        return std::string();

    return std::string(buffer.data(), buffer.size());
}
#endif // __linux__

} // namespace

#ifdef __linux__
int seccompModeFromStatus(std::string_view procSelfStatus)
{
    static constexpr std::string_view Field = "Seccomp:";

    const std::size_t pos = procSelfStatus.find(Field);
    if (pos == std::string_view::npos)
        return 0;

    return NumUtil::strTo<int>(procSelfStatus.substr(pos + Field.size()), 0);
}

std::string explainNamespaceRefusal(std::string_view maxUserNamespaces,
                                    std::string_view apparmorRestrictUserns, int seccompMode)
{
    // These come straight from the files, so they carry a trailing newline. Parsing the leading
    // number tolerates that.
    if (NumUtil::strTo<int>(maxUserNamespaces, -1) == 0)
    {
        return "This host permits no user namespaces: /proc/sys/user/max_user_namespaces is 0. "
               "Raise it to let a jail be built for each document.";
    }

    if (NumUtil::strTo<int>(apparmorRestrictUserns, -1) == 1)
    {
        return "AppArmor is restricting unprivileged user namespaces on this host. Either set "
               "kernel.apparmor_restrict_unprivileged_userns to 0, or install an AppArmor profile "
               "for coolwsd.";
    }

    if (seccompMode != 0)
    {
        return "A seccomp filter is in force and is the likely cause. A container runtime's "
               "default profile permits unshare and mount only to a container holding "
               "CAP_SYS_ADMIN. Run with the cool-seccomp-profile.json profile that Collabora "
               "Office ships, which permits them with no capability granted.";
    }

    return std::string();
}

bool enterMountingNS(uid_t uid, gid_t gid)
{
    // Put this process into its own user and mount namespace.
    // Note: Having multiple threads at unshare time is a known source of failure.
    if (unshare(CLONE_NEWUSER) != 0)
    {
        LOG_SYS("enterMountingNS, CLONE_NEWUSER unshare failed");
        const std::string reason = explainNamespaceRefusal(
            readWholeFile("/proc/sys/user/max_user_namespaces", 4096),
            readWholeFile("/proc/sys/kernel/apparmor_restrict_unprivileged_userns", 4096),
            seccompModeFromStatus(readWholeFile("/proc/self/status", 8192)));
        if (!reason.empty())
            LOG_ERR(reason);
        return false;
    }

    setdeny();

    // Map this user as the root user of the new namespace
    mapuser(uid, 0, gid, 0);

    if (unshare(CLONE_NEWNS) != 0)
    {
        LOG_SYS("enterMountingNS, CLONE_NEWNS unshare failed");
        return false;
    }

    // Do not propagate any mounts from this new namespace to the system.
    if (mount("none", "/", nullptr, MS_REC | MS_PRIVATE, nullptr) != 0)
    {
        LOG_SYS("enterMountingNS, root mount failed");
        return false;
    }

    return true;
}

bool enterUserNS(uid_t uid, gid_t gid)
{
    if (unshare(CLONE_NEWUSER) != 0)
    {
        // having multiple threads is a source of failure f.e.
        LOG_SYS("enterUserNS, unshare failed");
        return false;
    }

    // undo map of this user to root
    mapuser(0, uid, 0, gid);

    assert(geteuid() == uid);
    assert(getegid() == gid);

    return true;
}
#endif // __linux__

namespace
{

bool coolmount(const std::string& arg, std::string source, std::string target,
                      bool silent = false)
{
    source = Util::rtrim(source, '/');
    target = Util::rtrim(target, '/');

    const std::string mountExe = Poco::Path(Util::getApplicationPath(), "coolmount").toString();

    // Build the argument vector shared by both the in-process (mount namespaces)
    // and the external-binary (capabilities) paths. argv is NULL-terminated for execv.
    const char* argv[6];
    int argc = 0;
    argv[argc++] = isMountNamespacesEnabled() ? "notcoolmount" : mountExe.c_str();
    if (!arg.empty())
        argv[argc++] = arg.c_str();
    if (silent)
        argv[argc++] = "-s";
    if (!source.empty())
        argv[argc++] = source.c_str();
    if (!target.empty())
        argv[argc++] = target.c_str();
    argv[argc] = nullptr;

    if (isMountNamespacesEnabled())
        return domount(argc, argv) == EX_OK;

    // Set once the kernel has refused to exec the helper. The refusal comes from the capabilities
    // of the process, which do not change while it runs, so every later call fails the same way.
    static std::atomic<bool> helperCannotRun = false;
    if (helperCannotRun)
        return false;

    // Capabilities mode: exec the setcap'd coolmount helper directly.
    // Do not route this through system()/a shell: the runtime image may not ship
    // one (distroless), and a shell buys us nothing over a plain exec.
    LOG_TRC("Executing coolmount: " << mountExe << ' ' << arg << (silent ? " -s " : " ") << source
                                    << ' ' << target);

    const pid_t pid = fork();
    if (pid < 0)
    {
        LOG_SYS("Failed to fork to run coolmount [" << mountExe << ']');
        return false;
    }

    if (pid == 0)
    {
        // Child: replace with the mount helper. execv only returns on failure.
        execv(mountExe.c_str(), const_cast<char* const*>(argv));
        _exit(EX_OSERR);
    }

    // Parent: wait for the mount helper to complete.
    int status = 0;
    if (waitpid(pid, &status, 0) < 0)
    {
        LOG_SYS("Failed to wait for coolmount [" << mountExe << ']');
        return false;
    }

    if (!WIFEXITED(status))
    {
        LOG_ERR("coolmount [" << mountExe << "] did not exit normally: " << status);
        return false;
    }

    const int rc = WEXITSTATUS(status);
    if (rc == EX_OSERR)
    {
        // The child could not exec the helper at all. The most common cause is a
        // deployment with capabilities but without CAP_SYS_ADMIN in the bounding
        // set: the kernel refuses to exec coolmount (which needs cap_sys_admin=ep)
        // with EPERM. Point the operator at the fix rather than a bare failure.
        helperCannotRun = true;
        LOG_ERR("Failed to exec coolmount ["
                << mountExe
                << "]. The helper needs CAP_SYS_ADMIN; ensure the runtime grants it, "
                   "or set mount_jail_tree config entry in coolwsd.xml to false. "
                   "Will not try to run it again.");
        return false;
    }

    return rc == EX_OK;
}
} // namespace

bool bind(const std::string& source, const std::string& target)
{
    LOG_DBG("Mounting [" << source << "] -> [" << target << ']');
    try
    {
        Poco::File(target).createDirectory();
        const bool res = coolmount("-b", source, target);
        if (res)
            LOG_TRC("Bind-mounted [" << source << "] -> [" << target << ']');
        else
            LOG_ERR("Failed to bind-mount [" << source << "] -> [" << target << ']');
        return res;
    }
    catch (const std::exception& exc)
    {
        LOG_ERR("Failed to mount [" << source << "] -> [" << target << "]: " << exc.what());
    }

    return false;
}

bool remountReadonly(const std::string& source, const std::string& target)
{
    LOG_DBG("Remounting [" << source << "] -> [" << target << ']');
    try
    {
        Poco::File(target).createDirectory();
        const bool res = coolmount("-r", source, target);
        if (res)
            LOG_TRC("Mounted [" << source << "] -> [" << target << "] readonly");
        else
            LOG_ERR("Failed to mount [" << source << "] -> [" << target << "] readonly");
        return res;
    }
    catch (const std::exception& exc)
    {
        LOG_ERR("Failed to remount [" << source << "] -> [" << target << "]: " << exc.what());
    }

    return false;
}

namespace
{

/// Unmount a bind-mounted jail directory.
bool unmount(const std::string& target, bool silent = false)
{
    LOG_DBG("Unmounting [" << target << ']');
    const bool res = coolmount("-u", "", target, silent);
    if (res)
        LOG_TRC("Unmounted [" << target << "] successfully.");
    else
    {
        // If bind-mounting is enabled, noisily log failures.
        // Otherwise, it's a cleanup attempt of earlier mounts,
        // which may be left-over and now the config has changed.
        // This happens more often in dev labs than in prod.
        if (JailUtil::isBindMountingEnabled() && !silent)
            LOG_WRN("Failed to unmount [" << target << ']');
        else
            LOG_DBG("Failed to unmount [" << target << ']');
    }

    return res;
}
} // namespace

// This file signifies that we copied instead of mounted.
// NOTE: jail cleanup helpers are called from forkit and
// coolwsd, and they may have bind-mounting enabled, but the
// kit could have had it removed when falling back to copying.
// In such cases, we cannot safely know whether the jail was
// copied or not, since the bind envar will be present and
// assuming it was mounted, would leak them.
// Alternatively, if we remove the files when mounted
// we could destroy systemplate if remounting read-only had
// failed (and it wasn't owned by root).
constexpr const char* COPIED_JAIL_MARKER_FILE = "delete.me";

void markJailCopied(const std::string& root)
{
#if ENABLE_CHILDROOTS
    // The reason we should be able to create this file
    // is because the jail must be writable.
    // Failing this will cause an exception, signaling an error.
    Poco::File(root + '/' + COPIED_JAIL_MARKER_FILE).createFile();
#endif
}

#if ENABLE_CHILDROOTS
bool isJailCopied(const std::string& root)
{
    // If the marker file exists, the jail was copied.
    FileUtil::Stat delFileStat(root + '/' + COPIED_JAIL_MARKER_FILE);
    return delFileStat.exists();
}

/// True if the jail holds the engine installation in its lo directory, mounted or copied.
static bool hasJailInstallation(const std::string& root)
{
    return FileUtil::Stat(root + '/' + LO_JAIL_SUBPATH).exists();
}
#endif

namespace
{
#if ENABLE_CHILDROOTS

bool safeRemoveDir(const std::string& path)
{
    // Regardless of the bind flag, check if the jail is marked as copied.
    const bool copied = isJailCopied(path);

    // A copied jail has nothing mounted in it. Anything else may still be mounted.
    if (!copied)
        unmount(path, /*silent=*/true);

    // We must be empty if we had mounted.
    if (!copied && JailUtil::isBindMountingEnabled() && !FileUtil::isEmptyDirectory(path))
    {
        LOG_WRN("Path [" << path << "] is not empty. Will not remove it.");
        return false;
    }

    // Recursively remove if link/copied.
    if (copied)
    {
        //FIXME: do not delete the 'copied' marker until the very end.
        FileUtil::removeFile(path, /*recursive=*/true);
    }
    else
    {
        FileUtil::removeEmptyDirTree(path);
    }

    return true;
}

void removeAuxFolders(const std::string &root)
{
    FileUtil::removeFile(Poco::Path(root, "tmp").toString(), true);
    FileUtil::removeFile(Poco::Path(root, "systmp").toString(), true);
    FileUtil::removeFile(Poco::Path(root, "linkable").toString(), true);
}
#endif

/// For the jail at root, path/<jailid>, returns path/tmp, which holds the cool-<jailid> and
/// systemplate-<jailid> directories of the jail, and the jail id.
std::pair<std::string, std::string> getAssocTmpParentOfJail(const std::string& root)
{
    Poco::Path jailPath(root);
    jailPath.makeDirectory();
    const std::string jailId = jailPath[jailPath.depth() - 1];

    jailPath.popDirectory();
    jailPath.pushDirectory("tmp");
    return { jailPath.toString(), jailId };
}

/*
    The tmp dir of a path/<jailid>/tmp is mounted from (or linked to) a
    path/tmp/cool-<jailid> dir. In a mount namespace case the existence
    of path/<jailid>/tmp is not visible to the parent process so its
    contents cannot be removed via the path/<jailid>/tmp view, and
    in any case the path/<jailid>/tmp should be removed.
*/
#if ENABLE_CHILDROOTS
/// The path/tmp/<prefix><jailid> dir that belongs to the jail path/<jailid>.
std::string assocOfJail(const std::string& root, const std::string& prefix)
{
    const std::pair<std::string, std::string> assoc = getAssocTmpParentOfJail(root);
    return assoc.first + prefix + assoc.second;
}
#endif

void removeAssocTmpOfJail(const std::string &root)
{
#if ENABLE_CHILDROOTS
    FileUtil::removeFile(assocOfJail(root, "cool-"), true);

    // Also remove the per-jail systemplate copy created when
    // sysTemplateIncomplete is true (read-only systemplate).
    FileUtil::removeFile(assocOfJail(root, "systemplate-"), true);
#endif
}

/// The directory core dumps are moved to when a jail is removed, or empty to keep none.
std::string CrashCorePath;

/// Moves the core dumps in the tmp of the jail at root to CrashCorePath. The tmp is reached both
/// as path/tmp/cool-<jailid>, which is what a mounted tmp shows from outside a mount namespace,
/// and as path/<jailid>/tmp, which is where the jail without capabilities keeps it.
void collectCrashCores([[maybe_unused]] const std::string& root)
{
#if ENABLE_CHILDROOTS
    if (CrashCorePath.empty())
        return;
    moveCrashCores(assocOfJail(root, "cool-"), CrashCorePath);
    moveCrashCores(Poco::Path(root, "tmp").toString(), CrashCorePath);
#endif
}

constexpr const char CrashNoteName[] = "kit-crashed";

/// Opens the directory that takes the crash note of the jail at root: the jail's own tmp. In a
/// mount namespace that is mounted only inside, and the jail looks empty from here, so then it is
/// the path/tmp/cool-<jailid> directory that is mounted there. Neither may be a link. Returns -1
/// when there is no such directory.
int openCrashNoteDir(const std::string& root)
{
    const int rootFD = ::open(root.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (rootFD < 0)
    {
        LOG_SYS("Couldn't open jail [" << root << ']');
        return -1;
    }

    const int tmpFD = ::openat(rootFD, "tmp", O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    const int tmpErrno = errno;
    ::close(rootFD);
    if (tmpFD >= 0)
        return tmpFD;

    if (tmpErrno != ENOENT)
    {
        errno = tmpErrno;
        LOG_SYS("Couldn't open the tmp directory of jail [" << root << ']');
        return -1;
    }

    const std::pair<std::string, std::string> assoc = getAssocTmpParentOfJail(root);
    const int parentFD =
        ::open(assoc.first.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (parentFD < 0)
    {
        LOG_SYS("Couldn't open [" << assoc.first << "], which holds the tmp of jail [" << root
                                   << ']');
        return -1;
    }

    const std::string assocName = "cool-" + assoc.second;
    const int assocFD =
        ::openat(parentFD, assocName.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    const int assocErrno = errno;
    ::close(parentFD);
    if (assocFD < 0)
    {
        errno = assocErrno;
        LOG_SYS("Couldn't open [" << assoc.first << assocName << "], the tmp of jail [" << root
                                   << ']');
    }

    return assocFD;
}

} // namespace

void noteCrashedJail(const std::string& root)
{
    const int tmpFD = openCrashNoteDir(root);
    if (tmpFD < 0)
        return;

    // The new file carries the time of this crash as its modification time.
    ::unlinkat(tmpFD, CrashNoteName, 0);
    const int noteFD = ::openat(tmpFD, CrashNoteName,
                                O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC,
                                S_IRUSR | S_IWUSR);
    if (noteFD < 0)
        LOG_SYS("Couldn't create the crash note in jail [" << root << ']');
    else
        ::close(noteFD);

    ::close(tmpFD);
}

bool isCrashedJailKept(const std::string& root)
{
    // The note is where noteCrashedJail() wrote it.
    std::string notePath = root + "/tmp/" + CrashNoteName;
    if (!FileUtil::Stat(root + "/tmp", /*link=*/true).exists())
    {
        const std::pair<std::string, std::string> assoc = getAssocTmpParentOfJail(root);
        notePath = assoc.first + "cool-" + assoc.second + '/' + CrashNoteName;
    }

    const FileUtil::Stat noteStat(notePath, /*link=*/true);
    if (!noteStat.good() || !noteStat.isFile())
        return false;

    const std::time_t now = std::time(nullptr);
    const auto noted = static_cast<std::time_t>(noteStat.modifiedTimeMs() / 1000);
    return noted <= now && now < noted + CrashedJailKeepSeconds;
}

#ifdef __linux__
namespace
{
/// The number in a name core.<number>, or 0 for any other name.
pid_t numberInCoreName(std::string_view name)
{
    static constexpr std::string_view prefix = "core.";
    if (!name.starts_with(prefix) || name.size() == prefix.size())
        return 0;
    name.remove_prefix(prefix.size());
    if (name.find_first_not_of("0123456789") != std::string_view::npos)
        return 0;
    const auto [pid, success] = NumUtil::i32FromString(name);
    return success && pid > 0 ? pid : 0;
}

/// A directory stream on a duplicate of fd, so closedir leaves fd open. Null on failure.
DIR* openDirectoryCopy(int fd)
{
    const int copyFd = dup(fd);
    DIR* dir = copyFd < 0 ? nullptr : fdopendir(copyFd);
    if (!dir && copyFd >= 0)
        close(copyFd);
    return dir;
}

/// The name of the core dump in the directory dirFd: a regular file with a single link, named core,
/// or core.<number> when core_uses_pid is set. Empty when there is none.
std::string findCoreDump(int dirFd)
{
    struct stat st;
    if (fstatat(dirFd, "core", &st, AT_SYMLINK_NOFOLLOW) == 0 && S_ISREG(st.st_mode) &&
        st.st_nlink == 1)
        return "core";

    DIR* dir = openDirectoryCopy(dirFd);
    if (!dir)
        return std::string();

    std::string found;
    while (const dirent* entry = readdir(dir))
    {
        if (numberInCoreName(entry->d_name) &&
            fstatat(dirFd, entry->d_name, &st, AT_SYMLINK_NOFOLLOW) == 0 &&
            S_ISREG(st.st_mode) && st.st_nlink == 1)
        {
            found = entry->d_name;
            break;
        }
    }
    closedir(dir);
    return found;
}
} // namespace
#endif // __linux__

int moveCrashCores([[maybe_unused]] const std::string& tmpDir,
                   [[maybe_unused]] const std::string& corePath)
{
    int moved = 0;
#ifdef __linux__
    const int tmpFd = open(tmpDir.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (tmpFd < 0)
        return 0;

    const int coreFd = open(corePath.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    DIR* dir = coreFd < 0 ? nullptr : openDirectoryCopy(tmpFd);
    if (!dir)
    {
        LOG_SYS("Cannot move the core dumps in [" << tmpDir << "] to [" << corePath << ']');
        if (coreFd >= 0)
            close(coreFd);
        close(tmpFd);
        return 0;
    }

    while (const dirent* entry = readdir(dir))
    {
        const pid_t pid = numberInCoreName(entry->d_name);
        if (!pid)
            continue;

        const int subFd =
            openat(tmpFd, entry->d_name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        if (subFd < 0)
            continue;

        const std::string dump = findCoreDump(subFd);
        if (!dump.empty())
        {
            const std::string target = "core." + std::to_string(pid);
            // linkat fails when the target exists, so an existing file in corePath stays.
            if (linkat(subFd, dump.c_str(), coreFd, target.c_str(), 0) == 0)
            {
                unlinkat(subFd, dump.c_str(), 0);
                LOG_INF("Moved the core dump of pid " << pid << " to [" << corePath << '/'
                                                       << target << ']');
                ++moved;
            }
            else
                LOG_WRN_SYS("Cannot move the core dump of pid " << pid << " to [" << corePath
                                                                 << ']');
        }
        close(subFd);
    }

    closedir(dir);
    close(coreFd);
    close(tmpFd);
#endif
    return moved;
}

void setCrashCorePath(const std::string& path) { CrashCorePath = path; }

const std::string& getCrashCorePath() { return CrashCorePath; }

void enterCrashCoreDirectory(const std::string& tmpDir)
{
    if (CrashCorePath.empty())
        return;

    const std::string directory = tmpDir + "/core." + std::to_string(getpid());
    if (mkdir(directory.c_str(), S_IRWXU) == -1 || chdir(directory.c_str()) == -1)
        LOG_SYS("Cannot make [" << directory << "] the working directory for a core dump");
}
bool tryRemoveJail(const std::string& root)
{
#if ENABLE_CHILDROOTS
    const bool emptyJail = FileUtil::isEmptyDirectory(root);
    const bool isJail = emptyJail || hasJailInstallation(root) || isJailCopied(root);
    if (!isJail)
        return false;

    LOG_TRC("Do remove of jail [" << root << ']');

    collectCrashCores(root);

    // A jail marked as copied has nothing mounted in it.
    if (!emptyJail && !isJailCopied(root))
    {
        // Unmount the tmp directory. Don't care if we fail.
        const std::string tmpPath = Poco::Path(root, "tmp").toString();
#ifdef __FreeBSD__
        unmount(tmpPath + "/dev");
#endif
        FileUtil::removeFile(tmpPath, true); // Delete tmp contents with prejudice.
        unmount(tmpPath);

        // Unmount the loTemplate directory.
        //FIXME: technically, the loTemplate directory may have any name.
        unmount(Poco::Path(root, "lo").toString());

        // Unmount the shared presets of the configuration this jail served.
        const std::string presetsPath = Poco::Path(root, PRESETS_JAIL_SUBPATH).toString();
        if (FileUtil::Stat(presetsPath).exists())
            unmount(presetsPath);

        // Unmount the test-mount directory too.
        const std::string testMountPath = Poco::Path(root, CoolTestMountpoint).toString();
        if (FileUtil::Stat(testMountPath).exists())
            unmount(testMountPath);
    }

    // Unmount/delete the jail (sysTemplate).
    safeRemoveDir(root);

    removeAssocTmpOfJail(root);
#endif

    return true;
}

/// This cleans up the jails directories.
/// Note that we assume the templates are mounted
/// and we unmount first. This is critical, because
/// otherwise when mounting is disabled we may
/// inadvertently delete the contents of the mount-points.
void cleanupJails(const std::string& root)
{
#if ENABLE_CHILDROOTS
    LOG_INF("Cleaning up childroot directory [" << root << "].");

    FileUtil::Stat stRoot(root);
    if (!stRoot.exists() || !stRoot.isDirectory())
    {
        LOG_TRC("Directory [" << root << "] is not a jail directory or doesn't exist.");
        return;
    }

    std::vector<std::string> jails;
    Poco::File(root).list(jails);

    // legacy jails at the top-level
    for (const auto& jail : jails)
    {
        std::string childDir = Poco::Path(root, jail).toString();
        FileUtil::Stat stChild(childDir);
        if (stChild.exists() && !stChild.isLink() && stChild.isDirectory())
        {
            // Modern jails should look like this:
            //   jails/<coolwsd-pid>-<random>/<random>/
            size_t pidSepPos = jail.find('-');
            if (pidSepPos != std::string::npos)
            {
                bool skip = false;
                const std::string_view pidStr = std::string_view(jail).substr(0, pidSepPos);
                const auto [pid, success] = NumUtil::i32FromString(pidStr);
                if (success && pid > 1)
                {
                    LOG_TRC("Checking pid for jail " << pid << " " << root);
                    if (pid != getpid() && ::kill(pid, 0) == 0)
                    {
                        LOG_TRC("Skipping cleaning jails directory for running coolwsd with pid " << pid);
                        skip = true;
                    }
                    else if (UnitWSD::isUnitTesting())
                    {
                        // Keep a failed test's jail for debugging.
                        skip = true;
                    }
                }
                else
                {
                    // Problematic - may delete a jail that is not ours then ...
                    LOG_WRN("Exception parsing pid '" << pidStr << "' from '" << jail << "'");
                }

                if (!skip)
                {
                    std::vector<std::string> newJails;
                    Poco::File(childDir).list(newJails);

                    // legacy jails at the top-level
                    for (const auto& newJail : newJails)
                    {
                        const std::string path = Poco::Path(childDir, newJail).toString();
                        if (newJail == CoolTestMountpoint)
                            safeRemoveDir(path);
                        else
                            tryRemoveJail(path);
                    }

                    // top level linkable and tmp mount point.
                    removeAuxFolders(childDir);

                    // top level per-coolwsd jails directory.
                    safeRemoveDir(childDir);
                }
            }
            // Remove legacy things that look like jails
            else if (tryRemoveJail(childDir))
            {
                LOG_WRN_ONCE("Cleaned legacy jail without pid prefix after upgrade " << childDir);
            }
            // else legacy tmp or linkable
        }
    }

    // Cleanup top-level 'tmp', 'systmp', and 'linkable' directories unconditionally.
    removeAuxFolders(root);

    // Cleanup top-level 'jails' directory if empty
    if (FileUtil::isEmptyDirectory(root))
        safeRemoveDir(root);
    else
        LOG_WRN("Jails root directory [" << root << "] is not empty. Will not remove it.");
#endif
}

void createJailPath(const std::string& path)
{
#if ENABLE_CHILDROOTS
    LOG_INF("Creating jail path (if missing): " << path);
    Poco::File(path).createDirectories();
    if (chmod(path.c_str(), S_IXUSR | S_IWUSR | S_IRUSR) != 0)
        LOG_WRN_SYS("chmod(\"" << path << "\") failed");
#endif
}

void setupChildRoot(bool bindMount, const std::string& childRoot, const std::string& sysTemplate)
{
#if ENABLE_CHILDROOTS
    // Start with a clean slate.
    cleanupJails(childRoot);

    createJailPath(childRoot + CHILDROOT_TMP_INCOMING_PATH + "/fonts");
    createJailPath(childRoot + CHILDROOT_TMP_SHARED_PRESETS_PATH);

    disableBindMounting(); // Clear to avoid surprises.

    // Try to enable bind-mounting if requested (via config).
    if (bindMount)
    {
        // Test mounting to verify it actually works,
        // as it might not function in some systems.
        const std::string target = Poco::Path(childRoot, CoolTestMountpoint).toString();

        // Make sure that we can mount, remount and unmount before enabling bind-mounting.
        const bool bindWorked = bind(sysTemplate, target);
        const bool remountWorked = bindWorked && remountReadonly(sysTemplate, target);
        const bool unmountWorked = bindWorked && unmount(target);
        if (remountWorked && unmountWorked)
        {
            enableBindMounting();
            safeRemoveDir(target);
            LOG_INF("Enabling Bind-Mounting of jail contents for better performance per "
                    "mount_jail_tree config in coolwsd.xml.");
        }
        else
            LOG_ERR("Bind-Mounting fails and will be disabled for this run. To disable permanently "
                    "set mount_jail_tree config entry in coolwsd.xml to false.");
    }
    else
        LOG_INF("Disabling Bind-Mounting of jail contents per "
                "mount_jail_tree config in coolwsd.xml.");
#endif
}

/// The envar name used to control bind-mounting of systemplate/jails.
constexpr const char* BIND_MOUNTING_ENVAR_NAME = "COOL_BIND_MOUNT";
/// The envar name used to signal whether bind-mounting is configured.
constexpr const char* BIND_MOUNTING_CONFIGURED_ENVAR_NAME = "COOL_BIND_MOUNT_CONFIGURED";

void enableBindMounting()
{
    // Set the envar to enable.
    setenv(BIND_MOUNTING_ENVAR_NAME, "1", 1);
}

void disableBindMounting()
{
    // Remove the envar to disable.
    unsetenv(BIND_MOUNTING_ENVAR_NAME);
}

bool isBindMountingEnabled()
{
    // Check if we have a valid envar set.
    return std::getenv(BIND_MOUNTING_ENVAR_NAME) != nullptr;
}

void enableBindMountingConfigured()
{
    // Set the envar to enable.
    setenv(BIND_MOUNTING_CONFIGURED_ENVAR_NAME, "1", 1);
}

void disableBindMountingConfigured()
{
    // Remove the envar to disable.
    unsetenv(BIND_MOUNTING_CONFIGURED_ENVAR_NAME);
}

bool isBindMountingConfigured()
{
    // Check if we have a valid envar set.
    return std::getenv(BIND_MOUNTING_CONFIGURED_ENVAR_NAME) != nullptr;
}

constexpr const char* NAMESPACE_MOUNTING_ENVAR_NAME = "COOL_NAMESPACE_MOUNT";

void enableMountNamespaces()
{
    // Set the envar to enable.
    setenv(NAMESPACE_MOUNTING_ENVAR_NAME, "1", 1);
}

void disableMountNamespaces()
{
    // Remove the envar to enable.
    unsetenv(NAMESPACE_MOUNTING_ENVAR_NAME);
}

bool isMountNamespacesEnabled()
{
    // Check if we have a valid envar set.
    return std::getenv(NAMESPACE_MOUNTING_ENVAR_NAME) != nullptr;
}


#if ENABLE_CHILDROOTS
namespace SysTemplate
{
/// The network and other system files we need to keep up-to-date in jails.
/// These must be up-to-date, as they can change during
/// the long lifetime of our process. Also, it's unlikely
/// that systemplate will get re-generated after installation.
const auto DynamicFilePaths
    = { "/etc/passwd", "/etc/group",
        "/etc/host.conf", "/etc/hosts",
        "/etc/nsswitch.conf", "/etc/resolv.conf" };

namespace
{
/// Copy (false) by default for KIT_IN_PROCESS.
bool LinkDynamicFiles = false;

bool updateDynamicFilesImpl(const std::string& sysTemplate)
{
    LOG_INF("Updating systemplate dynamic files in [" << sysTemplate << ']');

    bool checkWritableSysTemplate = true;
    for (const auto& dynFilename : DynamicFilePaths)
    {
        if (!FileUtil::Stat(dynFilename).exists())
        {
            LOG_INF("Dynamic file [" << dynFilename
                                     << "] does not exist. Some functionality may be affected.");
            continue;
        }

        const std::string srcFilename = FileUtil::realpath(dynFilename);
        if (srcFilename != dynFilename)
        {
            LOG_TRC("Dynamic file [" << dynFilename << "] points to real path [" << srcFilename
                                     << "], which will be used instead.");
        }

        FileUtil::Stat srcStat(srcFilename);
        if (!srcStat.exists())
            continue;

        const std::string dstFilename = Poco::Path(sysTemplate, dynFilename).toString();
        FileUtil::Stat dstStat(dstFilename);

        // Is it outdated?
        if (FileUtil::Stat::isUpToDate(srcStat, srcFilename, dstStat, dstFilename))
        {
            LOG_TRC("File [" << dstFilename << "] is already up-to-date.");
            continue;
        }

        if (checkWritableSysTemplate && !FileUtil::isWritable(sysTemplate))
        {
            LinkDynamicFiles = false;
            // A read-only systemplate is an expected, supported configuration
            // (e.g. a hardened/immutable image): we clone the dynamic /etc files
            // into each jail instead of updating them in place. Informational,
            // not a problem to fix.
            LOG_INF("The systemplate directory ["
                    << sysTemplate << "] is read-only; cloning the dynamic /etc "
                       "files (e.g. [" << dstFilename << "]) into each jail.");
            return false;
        }

        checkWritableSysTemplate = false; // We've checked and is writable.

        LOG_INF("File [" << dstFilename << "] needs to be updated.");
        if (LinkDynamicFiles)
        {
            LOG_INF("Linking [" << srcFilename << "] -> [" << dstFilename << "].");

            // Link or copy.
            if (link(srcFilename.c_str(), dstFilename.c_str()) == 0)
                continue;

            // Hard-linking failed, try symbolic linking.
            if (symlink(srcFilename.c_str(), dstFilename.c_str()) == 0)
                continue;

            const int linkerr = errno;

            // With parallel tests, another test might have linked already.
            FileUtil::Stat dstStat2(dstFilename);
            if (FileUtil::Stat::isUpToDate(dstStat2, dstFilename, srcStat, srcFilename))
            {
                LOG_INF("File [" << dstFilename << "] now seems to be up-to-date.");
                continue;
            }

            // Failed to link a file. Disable linking and copy instead.
            LOG_WRN_ERRNO(
                linkerr,
                "Failed to link ["
                    << srcFilename << "] -> [" << dstFilename
                    << "]. Will copy and disable linking dynamic system files in this run");
            LinkDynamicFiles = false;
        }

        // Linking failed, just copy.
        if (!LinkDynamicFiles)
        {
            LOG_INF("Copying [" << srcFilename << "] -> [" << dstFilename << ']');
            if (!FileUtil::copyAtomic(srcFilename, dstFilename, true))
            {
                FileUtil::Stat dstStat2(dstFilename); // Stat again.
                if (!FileUtil::Stat::isUpToDate(dstStat2, dstFilename, srcStat, srcFilename))
                {
                    return false; // No point in trying the remaining files.
                }
            }

            // Create the 'copied' file so we keep the files up-to-date.
            Poco::File(Poco::Path(sysTemplate, "etc/copied").toString()).createFile();
        }
    }

    return true;
}
} // namespace

void setupDynamicFiles(const std::string& sysTemplate)
{
    LOG_INF("Setting up systemplate dynamic files in [" << sysTemplate << "].");

    LinkDynamicFiles = true; // Prefer linking, unless it fails.

    const bool uptodate = updateDynamicFilesImpl(sysTemplate);
    if (!uptodate)
    {
        LinkDynamicFiles = false;
        // A read-only systemplate is expected and already logged by
        // updateDynamicFilesImpl(); only warn when we could have written the
        // files but still failed (a genuine problem).
        if (FileUtil::isWritable(sysTemplate))
            LOG_WRN("Failed to update the dynamic files in ["
                    << sysTemplate
                    << "]. Will clone dynamic elements of systemplate to the jails.");
    }

    FileUtil::Stat copiedFileStat(Poco::Path(sysTemplate, "etc/copied").toString());
    if (copiedFileStat.exists())
    {
        // At least one file is copied, we must check for changes before each jail setup.
        LinkDynamicFiles = false;
    }

    LOG_INF("Systemplate dynamic files in ["
            << sysTemplate << "] "
            << (LinkDynamicFiles ? "are linked and will remain" : "will be copied to keep them")
            << " up-to-date.");
}

bool updateDynamicFiles(const std::string& sysTemplate)
{
    // If the files are linked, they are always up-to-date.
    return LinkDynamicFiles ? true : updateDynamicFilesImpl(sysTemplate);
}

namespace
{

void setupRandomDeviceLink(const std::string& sysTemplate, const std::string& name)
{
    const std::string path = sysTemplate + "/dev/";
    try
    {
        // Create the path first.
        Poco::File(path).createDirectories();
    }
    catch (const std::exception& ex)
    {
        LOG_ERR("Failed to create [" << path << "]: " << ex.what());
        return;
    }

    const std::string linkpath = path + name;
    const std::string target = "../tmp/dev/" + name;
    LOG_DBG("Linking symbolically [" << linkpath << "] to [" << target << "].");

    const FileUtil::Stat stLink(linkpath, true); // The file is a link.
    if (stLink.exists())
    {
        if (!stLink.isLink())
            LOG_WRN("Random device link [" << linkpath << "] exists but isn't a link.");
        else
            LOG_TRC("Random device link [" << linkpath << "] already exists.");

        return;
    }

    if (symlink(target.c_str(), linkpath.c_str()) == -1)
    {
        LOG_SYS(
            "Failed to create symlink to ["
            << name << "] device at [" << target << "] pointing to source [" << linkpath
            << "]. Some features, such us password-protection and document-signing might not work");
    }
}
} // namespace

// The random devices are setup in two stages.
// This is the first stage, where we create symbolic links
// in sysTemplate/dev/[u]random pointing to ../tmp/dev/[u]random
// when we setup sysTemplate in forkit.
// In the second stage, during jail creation, we create the dev
// nodes in /tmp/dev/[u]random inside the jail chroot.
void setupRandomDeviceLinks(const std::string& sysTemplate)
{
    setupRandomDeviceLink(sysTemplate, "random");
    setupRandomDeviceLink(sysTemplate, "urandom");
}

} // namespace SysTemplate
#endif // ENABLE_CHILDROOTS

} // namespace JailUtil

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
