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
 * Unit tests for the file plugin program, as wsd/file-plugin-protocol.txt describes it, run
 * through the FilePlugin functions without a document.
 */

#include <config.h>

#include <common/Authorization.hpp>
#include <common/Common.hpp>
#include <common/FileUtil.hpp>
#include <common/Unit.hpp>
#include <lokassert.hpp>
#include <net/Socket.hpp>
#include <wsd/FilePlugin.hpp>

#include <Poco/Path.h>
#include <Poco/Util/Application.h>

#include <atomic>
#include <chrono>
#include <fstream>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>

#include <sys/stat.h>

class UnitFilePlugin : public UnitWSD
{
public:
    UnitFilePlugin()
        : UnitWSD("UnitFilePlugin")
    {
    }

    void invokeWSDTest() override;

private:
    /// Writes a plugin called name into _dir, which answers "version" with versionAnswer and
    /// runs commands for the other commands, and makes it the plugin.
    void usePlugin(const std::string& name, const std::string& versionAnswer,
                   const std::string& commands);

    /// Writes contents to a file called name in _dir, and returns its path.
    std::string writeFile(const std::string& name, const std::string& contents);

    /// The contents of the file at path, or "missing".
    static std::string contentsOf(const std::string& path);

    /// The value of answered once it is ready, or nothing when it is not within 30 seconds.
    template <typename T> static std::optional<T> answerOf(std::future<T>& answered)
    {
        if (answered.wait_for(std::chrono::seconds(30)) != std::future_status::ready)
            return std::nullopt;
        return answered.get();
    }

    void testExperimentalOnly();
    void testInAndName();
    void testNameOptional();
    void testUnusableVersion();
    void testVersionAnswer();
    void testExtensions();
    void testBadName();
    void testInRefusedOrFailed();
    void testOut();
    void testOutRefusedOrFailed();
    void testOutWithdrawn();
    void testJoin();
    void testPassthrough();
    void testSignIn();
    void testCredential();

    /// Asks the plugin whether the user with token may join source, and returns the answer, or
    /// nothing when none came.
    std::optional<FilePlugin::Access> join(const std::string& token, const std::string& source);

    /// Asks the plugin whether the user of auth may join source, and returns the answer, or
    /// nothing when none came.
    std::optional<FilePlugin::Access> join(const Authorization& auth, const std::string& source);

    /// Starts a sign-in for the user with token, and returns the answer and the sign-in window,
    /// or nothing when no answer came.
    std::optional<std::pair<FilePlugin::Access, FilePlugin::SignInWindow>>
    startSignIn(const std::string& token, const std::string& name);

    /// Finishes a sign-in for the user of auth, and returns the answer, or nothing when none came.
    std::optional<FilePlugin::Access>
    finishSignIn(const Authorization& auth, const std::string& pending, const std::string& userId);

    /// Saves source to target through the plugin for the user with token, and returns the
    /// answer, or nothing when none came.
    std::optional<FilePlugin::Access> save(const std::string& token, const std::string& source,
                                           const std::string& target,
                                           const std::string& original);

    std::unique_ptr<FileUtil::OwnedFile> _dir;
    std::shared_ptr<SocketPoll> _poll;
};

void UnitFilePlugin::usePlugin(const std::string& name, const std::string& versionAnswer,
                               const std::string& commands)
{
    const std::string path = writeFile(name, "#!/bin/sh\n"
                                             "case \"$1\" in\n"
                                             "version)\n" +
                                                 versionAnswer + "\n;;\n" + commands +
                                                 "\nesac\n");
    ::chmod(path.c_str(), S_IRWXU);
    Poco::Util::Application::instance().config().setString("storage.wopi.file_plugin.path", path);
}

std::string UnitFilePlugin::writeFile(const std::string& name, const std::string& contents)
{
    const std::string path = Poco::Path(_dir->_file, name).toString();
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file << contents;
    return path;
}

std::string UnitFilePlugin::contentsOf(const std::string& path)
{
    std::string contents;
    if (FileUtil::readFile(path, contents) < 0)
        return "missing";
    return contents;
}

void UnitFilePlugin::testExperimentalOnly()
{
    usePlugin("experimental", "echo protocol=1; echo commands=join in out",
              "in) cp -- \"$2\" \"$3\" ;;");

    EnableExperimental = false;
    LOK_ASSERT_MESSAGE("Expected no plugin without experimental features",
                       !FilePlugin::isEnabled());

    EnableExperimental = true;
    LOK_ASSERT_MESSAGE("Expected the plugin with experimental features", FilePlugin::isEnabled());
}

void UnitFilePlugin::testInAndName()
{
    usePlugin("good", "printf 'protocol=1\\r\\ncommands=join name in out\\r\\nunknown=key\\r\\n'",
              "in) [ \"$WOPI_ACCESS_TOKEN\" = alice ] || exit 3; tail -n +2 -- \"$2\" > \"$3\" "
              ";;\n"
              "name) case \"$2\" in *.tdf) printf 'filename=%s\\n' \"${2%.tdf}\" ;; esac ;;");

    LOK_ASSERT_EQUAL(std::string("report.odt"),
                     FilePlugin::documentName("report.odt.tdf").value_or("failed"));
    LOK_ASSERT_EQUAL(std::string("plain.odt"),
                     FilePlugin::documentName("plain.odt").value_or("failed"));

    const std::string source = writeFile("good-source", "MARKER\nHello\n");
    const std::string target = Poco::Path(_dir->_file, "good-target").toString();
    const Authorization alice(Authorization::Type::Token, "alice", false);
    LOK_ASSERT_EQUAL(FilePlugin::Access::Allowed, FilePlugin::openFile(alice, source, target));
    LOK_ASSERT_EQUAL(std::string("Hello\n"), contentsOf(target));
}

void UnitFilePlugin::testNameOptional()
{
    usePlugin("no-name", "echo protocol=1; echo commands=join in out",
              "in) cp -- \"$2\" \"$3\" ;;\n"
              "name) echo filename=wrong ;;");

    LOK_ASSERT_EQUAL(std::string("report.odt.tdf"),
                     FilePlugin::documentName("report.odt.tdf").value_or("failed"));
}

void UnitFilePlugin::testUnusableVersion()
{
    const std::string source = writeFile("version-source", "Hello\n");
    const std::string target = Poco::Path(_dir->_file, "version-target").toString();
    const Authorization auth(Authorization::Type::Token, "alice", false);

    for (const auto& [name, versionAnswer] :
         { std::pair<std::string, std::string>("protocol-2",
                                               "echo protocol=2; echo commands=join in out"),
           std::pair<std::string, std::string>("no-version", "exit 2"),
           std::pair<std::string, std::string>("no-in", "echo protocol=1; echo commands=join out"),
           std::pair<std::string, std::string>("no-out", "echo protocol=1; echo commands=join in"),
           std::pair<std::string, std::string>("no-join",
                                               "echo protocol=1; echo commands=in out") })
    {
        usePlugin(name, versionAnswer,
                  "in) cp -- \"$2\" \"$3\" ;;\n"
                  "name) ;;");
        LOK_ASSERT_MESSAGE("Expected no name from " + name, !FilePlugin::documentName("a.odt"));
        LOK_ASSERT_EQUAL_MESSAGE("Expected no document from " + name, FilePlugin::Access::Failed,
                                 FilePlugin::openFile(auth, source, target));
        LOK_ASSERT_EQUAL(std::string("missing"), contentsOf(target));
    }
}

void UnitFilePlugin::testVersionAnswer()
{
    usePlugin("several-protocols", "echo protocol=2; echo protocol=1; echo commands=join in out",
              "in) cp -- \"$2\" \"$3\" ;;");
    LOK_ASSERT_EQUAL_MESSAGE("Expected a program that speaks protocol 1 among others",
                             std::string("a.odt"),
                             FilePlugin::documentName("a.odt").value_or("failed"));

    usePlugin("upgraded", "echo protocol=2; echo commands=join in out",
              "in) cp -- \"$2\" \"$3\" ;;");
    LOK_ASSERT_MESSAGE("Expected no program that speaks only protocol 2",
                       !FilePlugin::documentName("a.odt"));

    // A program file changes its size and its modification time when it is replaced.
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    usePlugin("upgraded", "echo protocol=1; echo commands=join in out name",
              "in) cp -- \"$2\" \"$3\" ;;");
    LOK_ASSERT_EQUAL_MESSAGE("Expected the program to be asked again once it changed",
                             std::string("a.odt"),
                             FilePlugin::documentName("a.odt").value_or("failed"));
}

void UnitFilePlugin::testExtensions()
{
    usePlugin("no-extensions", "echo protocol=1; echo commands=join in out",
              "in) cp -- \"$2\" \"$3\" ;;");
    LOK_ASSERT_MESSAGE("Expected no extensions when the program lists none",
                       FilePlugin::documentExtensions().empty());

    usePlugin("extensions",
              "echo protocol=1; echo commands=join in out; echo 'extensions=tdf ../x TDF p7m'",
              "in) cp -- \"$2\" \"$3\" ;;");
    std::string extensions;
    for (const std::string& extension : FilePlugin::documentExtensions())
        extensions += extension + ' ';
    LOK_ASSERT_EQUAL_MESSAGE("Expected the extensions of lower-case letters and digits only",
                             std::string("tdf p7m "), extensions);
}

void UnitFilePlugin::testBadName()
{
    usePlugin("bad-name", "echo protocol=1; echo commands=join in out name",
              "in) cp -- \"$2\" \"$3\" ;;\n"
              "name) echo filename=../escaped ;;");

    LOK_ASSERT_MESSAGE("Expected no name outside the directory of the document",
                       !FilePlugin::documentName("report.odt"));

    usePlugin("two-names", "echo protocol=1; echo commands=join in out name",
              "in) cp -- \"$2\" \"$3\" ;;\n"
              "name) echo filename=one.odt; echo filename=two.odt ;;");

    LOK_ASSERT_MESSAGE("Expected no name from a program that gives two",
                       !FilePlugin::documentName("report.odt"));
}

void UnitFilePlugin::testInRefusedOrFailed()
{
    usePlugin("in-answers", "echo protocol=1; echo commands=join in out",
              "in) case \"$WOPI_ACCESS_TOKEN\" in\n"
              "    bob) exit 77 ;;\n"
              "    failing) exit 1 ;;\n"
              "    silent) ;;\n"
              "    hang) sleep 600 & wait ;;\n"
              "    *) cp -- \"$2\" \"$3\" ;;\n"
              "    esac ;;");
    Poco::Util::Application::instance().config().setUInt("storage.wopi.file_plugin.timeout_secs",
                                                         1);

    const std::string source = writeFile("in-source", "Hello\n");
    const std::string target = Poco::Path(_dir->_file, "in-target").toString();
    for (const auto& [token, access] : { std::pair("bob", FilePlugin::Access::Refused),
                                         std::pair("failing", FilePlugin::Access::Failed),
                                         std::pair("silent", FilePlugin::Access::Failed),
                                         std::pair("hang", FilePlugin::Access::Failed) })
    {
        const Authorization auth(Authorization::Type::Token, token, false);
        LOK_ASSERT_EQUAL_MESSAGE(std::string("Unexpected answer for ") + token, access,
                                 FilePlugin::openFile(auth, source, target));
        LOK_ASSERT_EQUAL(std::string("missing"), contentsOf(target));
    }

    Poco::Util::Application::instance().config().setUInt("storage.wopi.file_plugin.timeout_secs",
                                                         60);
}

std::optional<FilePlugin::Access> UnitFilePlugin::save(const std::string& token,
                                                       const std::string& source,
                                                       const std::string& target,
                                                       const std::string& original)
{
    std::promise<FilePlugin::Access> answer;
    std::future<FilePlugin::Access> answered = answer.get_future();
    const Authorization auth(Authorization::Type::Token, token, false);
    const std::unique_ptr<FilePlugin::Question> question =
        FilePlugin::saveFile(auth, source, target, original, "report.odt", _poll,
                             [&answer](FilePlugin::Access access) { answer.set_value(access); });
    return answerOf(answered);
}

void UnitFilePlugin::testOut()
{
    usePlugin("out-args", "echo protocol=1; echo commands=join in out",
              "in) cp -- \"$2\" \"$3\" ;;\n"
              "out) { echo \"$4\"; cat -- \"${5:-/dev/null}\"; cat -- \"$2\"; } > \"$3\" ;;");

    const std::string source = writeFile("out-source", "saved\n");
    const std::string original = writeFile("out-original", "original\n");
    const std::string target = Poco::Path(_dir->_file, "out-target").toString();

    LOK_ASSERT_EQUAL(FilePlugin::Access::Allowed,
                     save("alice", source, target, original).value_or(FilePlugin::Access::Failed));
    LOK_ASSERT_EQUAL(std::string("report.odt\noriginal\nsaved\n"), contentsOf(target));

    LOK_ASSERT_EQUAL(FilePlugin::Access::Allowed,
                     save("alice", source, target, std::string())
                         .value_or(FilePlugin::Access::Failed));
    LOK_ASSERT_EQUAL(std::string("report.odt\nsaved\n"), contentsOf(target));
}

void UnitFilePlugin::testOutRefusedOrFailed()
{
    usePlugin("out-answers", "echo protocol=1; echo commands=join in out",
              "in) cp -- \"$2\" \"$3\" ;;\n"
              "out) case \"$WOPI_ACCESS_TOKEN\" in\n"
              "    bob) exit 77 ;;\n"
              "    failing) exit 1 ;;\n"
              "    silent) ;;\n"
              "    hang) sleep 600 & wait ;;\n"
              "    *) cp -- \"$2\" \"$3\" ;;\n"
              "    esac ;;");
    Poco::Util::Application::instance().config().setUInt("storage.wopi.file_plugin.timeout_secs",
                                                         1);

    const std::string source = writeFile("out-answers-source", "saved\n");
    const std::string target = Poco::Path(_dir->_file, "out-answers-target").toString();
    for (const auto& [token, access] : { std::pair("bob", FilePlugin::Access::Refused),
                                         std::pair("failing", FilePlugin::Access::Failed),
                                         std::pair("silent", FilePlugin::Access::Failed),
                                         std::pair("hang", FilePlugin::Access::Failed) })
    {
        const std::optional<FilePlugin::Access> answer =
            save(token, source, target, std::string());
        LOK_ASSERT_MESSAGE(std::string("Expected an answer for ") + token, answer.has_value());
        LOK_ASSERT_EQUAL_MESSAGE(std::string("Unexpected answer for ") + token, access, *answer);
    }

    Poco::Util::Application::instance().config().setUInt("storage.wopi.file_plugin.timeout_secs",
                                                         60);
}

void UnitFilePlugin::testOutWithdrawn()
{
    usePlugin("out-withdrawn", "echo protocol=1; echo commands=join in out",
              "in) cp -- \"$2\" \"$3\" ;;\n"
              "out) sleep 1; cp -- \"$2\" \"$3\" ;;");

    const std::string source = writeFile("withdrawn-source", "saved\n");
    const std::string target = Poco::Path(_dir->_file, "withdrawn-target").toString();
    std::atomic<bool> answered = false;
    {
        const Authorization auth(Authorization::Type::Token, "alice", false);
        const std::unique_ptr<FilePlugin::Question> question =
            FilePlugin::saveFile(auth, source, target, std::string(), "report.odt", _poll,
                                 [&answered](FilePlugin::Access) { answered = true; });
    }

    std::this_thread::sleep_for(std::chrono::seconds(2));
    LOK_ASSERT_MESSAGE("Expected no answer to a withdrawn question", !answered);
    LOK_ASSERT_EQUAL_MESSAGE("Expected the program to stop with its question",
                             std::string("missing"), contentsOf(target));
}

std::optional<FilePlugin::Access> UnitFilePlugin::join(const std::string& token,
                                                       const std::string& source)
{
    return join(Authorization(Authorization::Type::Token, token, false), source);
}

std::optional<FilePlugin::Access> UnitFilePlugin::join(const Authorization& auth,
                                                       const std::string& source)
{
    std::promise<FilePlugin::Access> answer;
    std::future<FilePlugin::Access> answered = answer.get_future();
    const std::unique_ptr<FilePlugin::Question> question = FilePlugin::checkAccess(
        auth, source, _poll, [&answer](FilePlugin::Access access) { answer.set_value(access); });
    return answerOf(answered);
}

void UnitFilePlugin::testJoin()
{
    usePlugin("join-answers", "echo protocol=1; echo commands=join in out",
              "in|out) cp -- \"$2\" \"$3\" ;;\n"
              "join) [ -f \"$2\" ] || exit 3\n"
              "    case \"$WOPI_ACCESS_TOKEN\" in\n"
              "    bob) exit 77 ;;\n"
              "    carol) echo readonly=true ;;\n"
              "    dave) echo readonly=false ;;\n"
              "    erin) echo readonly=yes ;;\n"
              "    failing) exit 1 ;;\n"
              "    hang) sleep 600 & wait ;;\n"
              "    esac ;;");
    Poco::Util::Application::instance().config().setUInt("storage.wopi.file_plugin.timeout_secs",
                                                         1);

    const std::string source = writeFile("join-source", "Hello\n");
    for (const auto& [token, access] : { std::pair("alice", FilePlugin::Access::Allowed),
                                         std::pair("bob", FilePlugin::Access::Refused),
                                         std::pair("carol", FilePlugin::Access::ReadOnly),
                                         std::pair("dave", FilePlugin::Access::Allowed),
                                         std::pair("erin", FilePlugin::Access::Failed),
                                         std::pair("failing", FilePlugin::Access::Failed),
                                         std::pair("hang", FilePlugin::Access::Failed) })
    {
        const std::optional<FilePlugin::Access> answer = join(token, source);
        LOK_ASSERT_MESSAGE(std::string("Expected an answer for ") + token, answer.has_value());
        LOK_ASSERT_EQUAL_MESSAGE(std::string("Unexpected answer for ") + token, access, *answer);
    }

    Poco::Util::Application::instance().config().setUInt("storage.wopi.file_plugin.timeout_secs",
                                                         60);
}

void UnitFilePlugin::testPassthrough()
{
    Poco::Util::Application::instance().config().setString(
        "storage.wopi.file_plugin.path", TDOC "/../../scripts/coolwsd-file-plugin-passthrough");

    const std::string source = writeFile("passthrough-source", "Hello\n");
    const std::string target = Poco::Path(_dir->_file, "passthrough-target").toString();
    const Authorization auth(Authorization::Type::Token, "alice", false);
    LOK_ASSERT_EQUAL(FilePlugin::Access::Allowed,
                     join("alice", source).value_or(FilePlugin::Access::Failed));
    LOK_ASSERT_EQUAL(std::string("report.odt"),
                     FilePlugin::documentName("report.odt").value_or("failed"));
    LOK_ASSERT_EQUAL(FilePlugin::Access::Allowed, FilePlugin::openFile(auth, source, target));
    LOK_ASSERT_EQUAL(std::string("Hello\n"), contentsOf(target));
    LOK_ASSERT_EQUAL(FilePlugin::Access::Allowed,
                     save("alice", source, target, std::string())
                         .value_or(FilePlugin::Access::Failed));
    LOK_ASSERT_EQUAL(std::string("Hello\n"), contentsOf(target));
}

std::optional<std::pair<FilePlugin::Access, FilePlugin::SignInWindow>>
UnitFilePlugin::startSignIn(const std::string& token, const std::string& name)
{
    using Started = std::pair<FilePlugin::Access, FilePlugin::SignInWindow>;
    std::promise<Started> answer;
    std::future<Started> answered = answer.get_future();
    const Authorization auth(Authorization::Type::Token, token, false);
    const std::unique_ptr<FilePlugin::Question> question = FilePlugin::startSignIn(
        auth, "https://cool.example/cool/signin/callback", "state1", "alice", name, _poll,
        [&answer](FilePlugin::Access access, const FilePlugin::SignInWindow& window)
        { answer.set_value(Started(access, window)); });
    return answerOf(answered);
}

std::optional<FilePlugin::Access> UnitFilePlugin::finishSignIn(const Authorization& auth,
                                                               const std::string& pending,
                                                               const std::string& userId)
{
    std::promise<FilePlugin::Access> answer;
    std::future<FilePlugin::Access> answered = answer.get_future();
    const std::unique_ptr<FilePlugin::Question> question = FilePlugin::finishSignIn(
        auth, pending, "code=c1&state=state1", userId, _poll,
        [&answer](FilePlugin::Access access) { answer.set_value(access); });
    return answerOf(answered);
}

void UnitFilePlugin::testSignIn()
{
    usePlugin(
        "signin", "echo protocol=1; echo commands=join in out signin",
        "in|out) cp -- \"$2\" \"$3\" ;;\n"
        "signin) case \"$2\" in\n"
        "    start) [ \"$3\" = https://cool.example/cool/signin/callback ] || exit 3\n"
        "        [ \"$WOPI_USER_ID\" = alice ] || exit 3\n"
        "        case \"$WOPI_BASE_FILE_NAME\" in *.tdf) ;; *) echo signin=none; exit ;; esac\n"
        "        case \"$WOPI_ACCESS_TOKEN\" in\n"
        "        script) echo url=javascript:alert ;;\n"
        "        *) echo \"url=https://idp.example/auth?state=$SIGNIN_STATE\" ;;\n"
        "        esac\n"
        "        echo \"pending=verifier-$SIGNIN_STATE\" ;;\n"
        "    finish) [ \"$SIGNIN_PENDING\" = verifier-state1 ] || exit 3\n"
        "        [ \"$WOPI_USER_ID\" = alice ] || exit 77\n"
        "        echo \"credential=key-for-$WOPI_ACCESS_TOKEN:$SIGNIN_CALLBACK\" ;;\n"
        "    esac ;;");
    LOK_ASSERT_MESSAGE("Expected every session to sign in", FilePlugin::needsSignIn());

    const auto started = startSignIn("alice", "secret.docx.tdf");
    LOK_ASSERT_MESSAGE("Expected an answer to the start of the sign-in", started.has_value());
    LOK_ASSERT_EQUAL(FilePlugin::Access::Allowed, started->first);
    LOK_ASSERT_EQUAL(std::string("https://idp.example/auth?state=state1"), started->second.url);
    LOK_ASSERT_EQUAL(std::string("verifier-state1"), started->second.pending);

    const auto plain = startSignIn("alice", "plain.docx");
    LOK_ASSERT_MESSAGE("Expected an answer to the start of the sign-in", plain.has_value());
    LOK_ASSERT_EQUAL(FilePlugin::Access::Allowed, plain->first);
    LOK_ASSERT_MESSAGE("Expected a document that needs no sign-in", !plain->second.needed);

    const auto script = startSignIn("script", "secret.docx.tdf");
    LOK_ASSERT_MESSAGE("Expected an answer to the start of the sign-in", script.has_value());
    LOK_ASSERT_EQUAL_MESSAGE("Expected no sign-in window that is not a web address",
                             FilePlugin::Access::Failed, script->first);

    const Authorization alice(Authorization::Type::Token, "alice", false);
    LOK_ASSERT_EQUAL(
        FilePlugin::Access::Allowed,
        finishSignIn(alice, started->second.pending, "alice").value_or(FilePlugin::Access::Failed));
    LOK_ASSERT_EQUAL(std::string("key-for-alice:code=c1&state=state1"),
                     alice.getFilePluginCredential()->value);

    const Authorization mallory(Authorization::Type::Token, "mallory", false);
    LOK_ASSERT_EQUAL_MESSAGE(
        "Expected a refusal of a sign-in as someone else than the user",
        FilePlugin::Access::Refused,
        finishSignIn(mallory, started->second.pending, "bob").value_or(FilePlugin::Access::Failed));
    LOK_ASSERT_EQUAL(std::string(), mallory.getFilePluginCredential()->value);

    usePlugin("no-signin", "echo protocol=1; echo commands=join in out",
              "in|out) cp -- \"$2\" \"$3\" ;;");
    LOK_ASSERT_MESSAGE("Expected no sign-in without the command", !FilePlugin::needsSignIn());
}

void UnitFilePlugin::testCredential()
{
    usePlugin("credential", "echo protocol=1; echo commands=join in out",
              "in) [ \"$FILE_PLUGIN_CREDENTIAL\" = first ] || exit 3\n"
              "    echo credential=second; cp -- \"$2\" \"$3\" ;;\n"
              "out) cp -- \"$2\" \"$3\" ;;\n"
              "join) [ \"$FILE_PLUGIN_CREDENTIAL\" = second ] || exit 3\n"
              "    echo signin=again; exit 77 ;;");

    const Authorization auth(Authorization::Type::Token, "alice", false);
    auth.getFilePluginCredential()->value = "first";

    // A copy of the Authorization shares the credential.
    const Authorization copy(auth);
    const std::string source = writeFile("credential-source", "Hello\n");
    const std::string target = Poco::Path(_dir->_file, "credential-target").toString();
    LOK_ASSERT_EQUAL(FilePlugin::Access::Allowed, FilePlugin::openFile(copy, source, target));
    LOK_ASSERT_EQUAL_MESSAGE("Expected the credential that the plugin printed",
                             std::string("second"), auth.getFilePluginCredential()->value);

    LOK_ASSERT_EQUAL(FilePlugin::Access::Refused,
                     join(auth, source).value_or(FilePlugin::Access::Failed));
    LOK_ASSERT_EQUAL_MESSAGE("Expected no credential after signin=again", std::string(),
                             auth.getFilePluginCredential()->value);
}

void UnitFilePlugin::invokeWSDTest()
{
    if (_dir)
        return;

    const std::string root = FileUtil::getSysTempDirectoryPath();
    const std::string dir = FileUtil::createRandomTmpDir(root);
    LOK_ASSERT_MESSAGE("Expected a directory for the plugins", dir != root);
    _dir = std::make_unique<FileUtil::OwnedFile>(dir, /*recursive=*/true);
    _poll = std::make_shared<SocketPoll>("file_plugin_test");
    _poll->startThread();

    testExperimentalOnly();
    testInAndName();
    testNameOptional();
    testUnusableVersion();
    testVersionAnswer();
    testExtensions();
    testBadName();
    testInRefusedOrFailed();
    testOut();
    testOutRefusedOrFailed();
    testOutWithdrawn();
    testJoin();
    testPassthrough();
    testSignIn();
    testCredential();

    _poll->joinThread();
    passTest("The file plugin program is run as its protocol says");
}

UnitBase* unit_create_wsd(void) { return new UnitFilePlugin(); }

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
