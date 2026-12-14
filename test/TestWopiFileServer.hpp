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

#pragma once

#include <common/JsonUtil.hpp>
#include <wsd/Exceptions.hpp>
#include <wsd/FileServer.hpp>
#include <wsd/RequestDetails.hpp>

#include <Poco/File.h>
#include <Poco/JSON/Array.h>
#include <Poco/JSON/Object.h>
#include <Poco/Util/Application.h>
#include <Poco/Net/HTMLForm.h>
#include <Poco/Net/HTTPRequest.h>
#include <Poco/Path.h>
#include <Poco/URI.h>

#include <filesystem>
#include <sys/stat.h>

#if !defined(ENABLE_DEBUG) || ENABLE_DEBUG == 0
#error This file should be excluded from non-debug builds
#endif

namespace
{

// Represents basic file's attributes.
// Used for localFile
class LocalFileInfo
{
public:
    // Path and name identify the file. The size and the modified time are
    // read live from the filesystem on each request, so a file that changes
    // on disk while a session is open reports its real current state.
    std::string localPath;
    std::string fileName;

    enum class COOLStatusCode : std::uint16_t
    {
        DocChanged = 1010 // Document changed externally in storage
    };

    std::string getSize() const { return std::to_string(FileUtil::Stat(localPath).size()); }

    std::chrono::system_clock::time_point getLastModifiedTimepoint() const
    {
        return FileUtil::Stat(localPath).modifiedTimepoint();
    }

    std::string getLastModifiedTime() const
    {
        return Util::getIso8601FracformatTime(getLastModifiedTimepoint());
    }

    LocalFileInfo() = delete;
    LocalFileInfo(std::string lPath, std::string fName)
        : localPath(std::move(lPath))
        , fileName(std::move(fName))
    {
    }

private:
    // A handle to each known file, so repeated requests for the same path
    // share one object. It holds only the path and name. The size and the
    // modified time are always read live from the filesystem.
    static std::vector<std::shared_ptr<LocalFileInfo>> fileInfoVec;

public:
    // Lookup a file in our file-list
    static const std::shared_ptr<LocalFileInfo>& getOrCreateFile(const std::string& lpath,
                                                                 const std::string& fname)
    {
        const auto it = std::find_if(fileInfoVec.begin(), fileInfoVec.end(),
                                     [&lpath](const std::shared_ptr<LocalFileInfo>& obj)
                                     { return obj->localPath == lpath; });

        if (it != fileInfoVec.end())
            return *it;

        return fileInfoVec.emplace_back(std::make_shared<LocalFileInfo>(lpath, fname));
    }
};

std::atomic<unsigned> lastLocalId;
std::vector<std::shared_ptr<LocalFileInfo>> LocalFileInfo::fileInfoVec;

/// Reads the content of `path`, returns an empty string on failure.
std::string readFileToString(const std::string& path)
{
    if (!FileUtil::Stat(path).exists())
    {
        return {};
    }

    std::ifstream stream(path);
    std::stringstream buffer;
    buffer << stream.rdbuf();
    return buffer.str();
}

// The debug users that share the historical fixtures: the default user of debug.html and the two
// users of the multiuser page. They keep no settings store of their own, so every cypress run
// starts from the same state. Any other id is a user with its own store.
bool isSharedDebugUser(const std::string& userId)
{
    return userId.empty() || userId == "test" || userId == "test2";
}

// Maps a user id to its on-disk preset directory (relative to FileServerRoot).
// A real WOPI host keeps each user's settings (browser/view settings,
// dictionaries, ...) separate, so mirror that here: two debug users with
// different &userid values get different stores and a theme/view change by one
// cannot leak into another's. The shared debug users keep the historical location, which the
// cypress fixtures seed and read directly, so existing tests are unaffected.
std::string userPresetDir(const std::string& userId)
{
    if (isSharedDebugUser(userId))
        return "test/data/presets/user";

    // Keep the directory name filesystem-safe; debug user ids are simple
    // tokens, so reduce anything else to '_'.
    std::string safe;
    safe.reserve(userId.size());
    for (const char c : userId)
    {
        const bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
                        (c >= 'A' && c <= 'Z') || c == '-' || c == '_';
        safe.push_back(ok ? c : '_');
    }
    return "test/data/presets/user/u-" + safe;
}

// Settings requests name the user either in a userid parameter or in a
// "test-<userid>" access token. The bare "test" token yields an empty string.
std::string settingsUserId(const Poco::URI::QueryParameters& params)
{
    std::string userId;
    std::string accessToken;
    for (const auto& param : params)
    {
        if (param.first == "userid")
            userId = param.second;
        else if (param.first == "access_token")
            accessToken = param.second;
    }

    if (!userId.empty())
        return userId;

    static constexpr std::string_view tokenPrefix = "test-";
    if (accessToken.starts_with(tokenPrefix))
        return accessToken.substr(tokenPrefix.size());

    return std::string();
}

// The example documents the build generates. The copies carry "-edit" in the name.
constexpr std::string_view SampleDocumentDirectory = DEBUG_ABSSRCDIR "/test/samples";

// Where a document picked from the user's own machine is saved.
const std::string& uploadedDocumentDirectory()
{
    static const std::string directory = []
    {
        const std::string path = FileUtil::getSysTempDirectoryPath() + "/coolwsd-documents";
        Poco::File(path).createDirectories();
        return path;
    }();

    return directory;
}

// The path of the document the documents page lists under the given name.
std::string listedDocumentPath(const std::string& name)
{
    if (name.empty() || name.find('/') != std::string::npos || name == "." || name == "..")
        return std::string();

    const std::string uploaded = uploadedDocumentDirectory() + '/' + name;
    const FileUtil::Stat uploadedStat(uploaded);
    if (uploadedStat.exists() && uploadedStat.isFile())
        return uploaded;

    if (name.find("-edit") == std::string::npos)
        return std::string();

    const std::string sample = std::string(SampleDocumentDirectory) + '/' + name;
    const FileUtil::Stat sampleStat(sample);
    if (sampleStat.exists() && sampleStat.isFile())
        return sample;

    return std::string();
}

// A reference to a document of this server that stays the same when the file is renamed: its
// inode number, as a storage gives a persistent link of its own for a file.
std::string persistentLinkOf(const std::string& path)
{
    struct stat fileStat;
    if (::stat(path.c_str(), &fileStat) != 0)
        return std::string();
    return "inode:" + std::to_string(fileStat.st_ino);
}

// The document a persistent link names: a document the documents page lists, by its name or by
// the reference persistentLinkOf gives for it.
std::string persistentLinkPath(const std::string& persistentLink)
{
    if (!persistentLink.starts_with("inode:"))
        return listedDocumentPath(persistentLink);

    for (const std::string& directory :
         { uploadedDocumentDirectory(), std::string(SampleDocumentDirectory) })
    {
        std::error_code error;
        for (const std::filesystem::directory_entry& entry :
             std::filesystem::directory_iterator(directory, error))
        {
            if (entry.is_regular_file(error) &&
                persistentLinkOf(entry.path().string<char>()) == persistentLink)
                return entry.path().string<char>();
        }
    }
    return std::string();
}

// The path of the document whose linkaccess request this is.
std::string linkAccessDocumentPath(const Poco::Net::HTTPRequest& request)
{
    static constexpr std::string_view prefix = "/wopi/files";
    static constexpr std::string_view suffix = "/linkaccess";
    const std::string uriPath = Poco::URI(request.getURI()).getPath();
    if (uriPath.size() < prefix.size() + suffix.size())
        return std::string();
    return uriPath.substr(prefix.size(), uriPath.size() - prefix.size() - suffix.size());
}

// The path of a file relative to the folder of a document, with / between its folders.
std::string relativePathOf(const std::string& documentPath, const std::string& filePath)
{
    return std::filesystem::path(filePath)
        .lexically_relative(std::filesystem::path(documentPath).parent_path())
        .generic_string<char>();
}

// The WOPISrc where this server serves a local document.
std::string localWopiSrc(const RequestDetails& requestDetails, const std::string& path)
{
    std::string wopiSrc = ConfigUtil::isSslEnabled() ? "https://" : "http://";
    wopiSrc += requestDetails.getHostUntrusted();
    wopiSrc += "/wopi/files/";
    wopiSrc += Uri::encode(path.substr(1));
    return wopiSrc;
}

// The URL of this server under the host name the client used in the request, so a document
// opened through any address of this machine gets settings URLs on that same address.
std::string requestServerUrl(const RequestDetails& requestDetails)
{
    std::string url = (ConfigUtil::isSslEnabled() || ConfigUtil::isSSLTermination()) ? "https://"
                                                                                     : "http://";
    url += requestDetails.getHostUntrusted();
    url += COOLWSD::ServiceRoot;
    return url;
}

// Names the document behind a persistent link for Slide Import feature.
void handleLinkAccessRequest(const Poco::Net::HTTPRequest& request,
                             const RequestDetails& requestDetails, std::istream& message,
                             const std::shared_ptr<StreamSocket>& socket)
{
    // An answer without a body says so, or the asking side waits for one.
    const auto answerWithStatus = [&socket](http::StatusCode statusCode)
    {
        http::Response httpResponse(statusCode);
        httpResponse.setContentLength(0);
        socket->send(httpResponse);
    };

    if (request.getMethod() != "POST")
    {
        answerWithStatus(http::StatusCode::MethodNotAllowed);
        return;
    }

    const std::string body(std::istreambuf_iterator<char>(message), {});
    std::string persistentLink;
    Poco::JSON::Object::Ptr object;
    if (JsonUtil::parseJSON(body, object))
        JsonUtil::findJSONValue(object, "PersistentLink", persistentLink);

    // The files that sections of a text document link to are named by their path relative to
    // the document, and are files next to it here.
    std::string kind;
    if (object)
        JsonUtil::findJSONValue(object, "Kind", kind);
    const std::string documentPath = linkAccessDocumentPath(request);
    if (kind == "relative")
    {
        std::string accessToken = requestDetails.getParam("access_token");
        if (accessToken.empty())
            accessToken = "test";

        Poco::JSON::Array::Ptr links = new Poco::JSON::Array();
        const Poco::JSON::Array::Ptr paths = object->getArray("RelativePaths");
        for (std::size_t i = 0; paths && i < paths->size(); ++i)
        {
            const std::string relativePath = JsonUtil::getElement<std::string>(paths, i);
            Poco::Path path(Poco::Path(documentPath).parent());
            path.resolve(Poco::Path(relativePath));
            const std::string filePath = path.toString();

            Poco::JSON::Object::Ptr link = new Poco::JSON::Object();
            link->set("RelativePath", relativePath);
            if (FileUtil::Stat(filePath).isFile())
            {
                link->set("Status", 200);
                link->set("WOPISrc", localWopiSrc(requestDetails, filePath));
                link->set("AccessToken", accessToken);
                link->set("BaseFileName", path.getFileName());
                link->set("PersistentLink", persistentLinkOf(filePath));
                link->set("LastModifiedTime", Util::getIso8601FracformatTime(
                                                  FileUtil::Stat(filePath).modifiedTimepoint()));
            }
            else
                link->set("Status", 404);
            links->add(link);
        }

        Poco::JSON::Object::Ptr answer = new Poco::JSON::Object();
        answer->set("Links", links);
        std::ostringstream jsonStream;
        answer->stringify(jsonStream);

        http::Response httpResponse(http::StatusCode::OK);
        FileServerRequestHandler::hstsHeaders(httpResponse);
        httpResponse.setBody(jsonStream.str(), "application/json; charset=utf-8");
        socket->send(httpResponse);
        return;
    }

    std::string accessToken = requestDetails.getParam("access_token");
    if (accessToken.empty())
        accessToken = "test";

    // A request of persistent links names them all in PersistentLinks and is answered with one
    // entry for each, with the path of the document relative to the one that asks too.
    const Poco::JSON::Array::Ptr persistentLinks =
        object ? object->getArray("PersistentLinks") : nullptr;
    if (persistentLinks)
    {
        Poco::JSON::Array::Ptr links = new Poco::JSON::Array();
        for (std::size_t i = 0; i < persistentLinks->size(); ++i)
        {
            const std::string askedLink = JsonUtil::getElement<std::string>(persistentLinks, i);
            if (askedLink == "DEFAULTS")
                continue;

            Poco::JSON::Object::Ptr link = new Poco::JSON::Object();
            link->set("PersistentLink", askedLink);
            const std::string filePath = persistentLinkPath(askedLink);
            if (filePath.empty())
            {
                link->set("Status", 404);
                links->add(link);
                continue;
            }
            link->set("Status", 200);
            link->set("WOPISrc", localWopiSrc(requestDetails, filePath));
            link->set("BaseFileName", Poco::Path(filePath).getFileName());
            link->set("LastModifiedTime",
                      Util::getIso8601FracformatTime(FileUtil::Stat(filePath).modifiedTimepoint()));
            link->set("AccessToken", accessToken);
            if (!documentPath.empty())
                link->set("RelativePath", relativePathOf(documentPath, filePath));
            links->add(link);
        }

        Poco::JSON::Object::Ptr answer = new Poco::JSON::Object();
        answer->set("Links", links);
        std::ostringstream jsonStream;
        answer->stringify(jsonStream);

        http::Response httpResponse(http::StatusCode::OK);
        FileServerRequestHandler::hstsHeaders(httpResponse);
        httpResponse.setBody(jsonStream.str(), "application/json; charset=utf-8");
        socket->send(httpResponse);
        return;
    }

    if (persistentLink.empty())
    {
        LOG_ERR("Link access request that names no persistent link");
        answerWithStatus(http::StatusCode::BadRequest);
        return;
    }

    const std::string path = persistentLinkPath(persistentLink);
    if (path.empty())
    {
        LOG_INF("No listed document for the persistent link [" << persistentLink << ']');
        answerWithStatus(http::StatusCode::NotFound);
        return;
    }

    Poco::JSON::Object::Ptr link = new Poco::JSON::Object();
    link->set("WOPISrc", localWopiSrc(requestDetails, path));
    link->set("BaseFileName", persistentLink);
    link->set("LastModifiedTime",
              Util::getIso8601FracformatTime(FileUtil::Stat(path).modifiedTimepoint()));
    link->set("AccessToken", accessToken);
    link->set("PersistentLink", persistentLink);

    std::ostringstream jsonStream;
    link->stringify(jsonStream);

    LOG_INF("The persistent link [" << persistentLink << "] names [" << path << ']');
    http::Response httpResponse(http::StatusCode::OK);
    FileServerRequestHandler::hstsHeaders(httpResponse);
    httpResponse.setBody(jsonStream.str(), "application/json; charset=utf-8");
    socket->send(httpResponse);
}

//handles request starts with /wopi/files
void handleWopiRequest(const Poco::Net::HTTPRequest& request, const RequestDetails& requestDetails,
                       std::istream& message, const std::shared_ptr<StreamSocket>& socket)
{
    Poco::URI requestUri(request.getURI());
    const Poco::Path path = requestUri.getPath();
    static constexpr std::string_view prefix = "/wopi/files";
    static constexpr std::string_view suffix = "/contents";
    static constexpr std::string_view linkAccessSuffix = "/linkaccess";
    if (requestUri.getPath().ends_with(linkAccessSuffix))
    {
        handleLinkAccessRequest(request, requestDetails, message, socket);
        return;
    }

    std::string localPath;
    if (path.toString().ends_with(suffix))
    {
        localPath = path.toString().substr(prefix.length(), path.toString().length() -
                                                                prefix.length() - suffix.length());
    }
    else
    {
        localPath = path.toString().substr(prefix.length());
    }

    if (!FileUtil::Stat(localPath).exists())
    {
        LOG_ERR("Local file URI [" << localPath << "] invalid or doesn't exist.");
        throw BadRequestException("Invalid URI: " + localPath);
    }

    if (request.getMethod() == "GET" && !path.toString().ends_with(suffix))
    {
        const std::shared_ptr<LocalFileInfo>& localFile =
            LocalFileInfo::getOrCreateFile(localPath, path.getFileName());

        // Identity used for settings/owner comes from the request (see UserId
        // below); the per-connection counter only keeps friendly names distinct
        // for multiple views, which some multi-view tests rely on.
        std::string userNameString = "LocalUser#" + std::to_string(lastLocalId++);
        Poco::JSON::Object::Ptr fileInfo = new Poco::JSON::Object();

        Poco::JSON::Object::Ptr wopi = new Poco::JSON::Object();
        // If there is matching WOPI data next to the file to be loaded, use it.
        std::string wopiString = readFileToString(localPath + ".wopi.json");
        if (!wopiString.empty())
        {
            if (JsonUtil::parseJSON(wopiString, wopi))
            {
                fileInfo = std::move(wopi);
            }
        }

        std::string postMessageOrigin;
        ConfigUtil::isSslEnabled() ? postMessageOrigin = "https://" : postMessageOrigin = "http://";
        postMessageOrigin += requestDetails.getHostUntrusted();

        fileInfo->set("BaseFileName", localFile->fileName);
        fileInfo->set("Size", localFile->getSize());
        fileInfo->set("Version", "1.0");
        // The WOPI host identifies the user; mirror that here by taking the user
        // id from the request (debug.html sends &userid on the WOPISrc; a real
        // host resolves it from the access token). Same userid across tabs/reloads
        // is the same user, different userid is a different user. Falling back to
        // "test" keeps the default debug user matching OwnerId so it stays the
        // owner (owner-only actions such as the document-properties password
        // option require UserId == OwnerId).
        std::string userId = requestDetails.getParam("userid");
        if (userId.empty())
            userId = "test";
        // The owner is "test", so in the multiuser tests the second user is not
        // the owner. An explicit &ownerid (documents.html sends one) names
        // another owner.
        std::string ownerId = requestDetails.getParam("ownerid");
        if (ownerId.empty())
            ownerId = "test";
        fileInfo->set("OwnerId", ownerId);
        fileInfo->set("UserId", userId);
        fileInfo->set("UserFriendlyName", userNameString);

        //allow &configid to override etag to force another subforkit
        std::string configId = requestDetails.getParam("configid");
        if (configId.empty())
            configId = "default";

        std::string etagString = "\"" COOLWSD_VERSION_HASH +
                                 ConfigUtil::getString("ver_suffix", "") + '-' + configId + "\"";

        // authentication token to get these settings??
        {
            Poco::JSON::Object::Ptr sharedSettings = new Poco::JSON::Object();
            std::string uri = requestServerUrl(requestDetails) + "/wopi/settings/sharedconfig.json";
            sharedSettings->set("uri", uri);
            sharedSettings->set("stamp", etagString);
            fileInfo->set("SharedSettings", sharedSettings);
        }

#if defined(BUILDING_TESTS)
        // Cypress tests both assume that tests start in the default config, e.g.
        // spell checking and sidebar enabled, and some tests assume they can override
        // features by changing localStorage before loading a document.
        //
        // A test that needs real per-user settings persistence (e.g. the theme
        // isolation/reload tests) opts in by passing an explicit &userid: that
        // routes it to the full userconfig with its own per-user store (see
        // userPresetDir), so its browser settings are saved and served back on
        // reload. The shared debug users keep the historical cypressuserconfig.json, so the many
        // tests that don't ask for persistence are unaffected.
        const bool persistingTestUser = !isSharedDebugUser(userId);
        const bool cypressUserConfig =
            localPath.find("cypress_test") != std::string::npos && !persistingTestUser;
#else
        const bool cypressUserConfig(false);
#endif

        {
            Poco::JSON::Object::Ptr userSettings = new Poco::JSON::Object();
            std::string userConfig = !cypressUserConfig ? "/wopi/settings/userconfig.json"
                                                        : "/wopi/settings/cypressuserconfig.json";
            std::string uri = requestServerUrl(requestDetails) + userConfig;
            // Carry the user id so the settings handler can serve this user's
            // own preset store (see userPresetDir). It survives the round trip:
            // DocumentBroker fetches UserSettings.uri via getPathAndQuery().
            uri += "?userid=" + userId;
            userSettings->set("uri", uri);
            userSettings->set("stamp", etagString);
            fileInfo->set("UserSettings", userSettings);
        }

        fileInfo->set("UserCanWrite",
                      (requestDetails.getParam("permission") != "readonly") ? true : false);
        fileInfo->set("PostMessageOrigin", postMessageOrigin);
        fileInfo->set("LastModifiedTime", localFile->getLastModifiedTime());
        fileInfo->set("EnableOwnerTermination", true);
        // A POST to <WOPISrc>/linkaccess names the document behind the persistent link the pages
        // of a presentation record for their source, and the files a document links to by their
        // path relative to it.
        fileInfo->set("SupportsLinkAccess", true);

        std::ostringstream jsonStream;
        fileInfo->stringify(jsonStream);

        http::Response httpResponse(http::StatusCode::OK);
        FileServerRequestHandler::hstsHeaders(httpResponse);
        httpResponse.set("Last-Modified", Util::getHttpTime(localFile->getLastModifiedTimepoint()));
        httpResponse.setBody(jsonStream.str(), "application/json; charset=utf-8");
        socket->send(httpResponse);

        return;
    }

    if (request.getMethod() == "GET" && path.toString().ends_with(suffix))
    {
        const std::shared_ptr<LocalFileInfo>& localFile =
            LocalFileInfo::getOrCreateFile(localPath, path.getFileName());
        std::ostringstream ss;
        std::ifstream inputFile(localFile->localPath);
        ss << inputFile.rdbuf();

        http::Response httpResponse(http::StatusCode::OK);
        FileServerRequestHandler::hstsHeaders(httpResponse);
        httpResponse.set("Last-Modified", Util::getHttpTime(localFile->getLastModifiedTimepoint()));
        httpResponse.setBody(ss.str(), "text/plain; charset=utf-8");
        socket->send(httpResponse);
        return;
    }

    if (request.getMethod() == "POST" && path.toString().ends_with(suffix))
    {
        const std::shared_ptr<LocalFileInfo>& localFile =
            LocalFileInfo::getOrCreateFile(localPath, path.getFileName());
        std::string wopiTimestamp = request.get("X-COOL-WOPI-Timestamp", std::string());
        if (wopiTimestamp.empty())
            wopiTimestamp = request.get("X-LOOL-WOPI-Timestamp", std::string());

        if (!wopiTimestamp.empty())
        {
            if (wopiTimestamp != localFile->getLastModifiedTime())
            {
                http::Response httpResponse(http::StatusCode::Conflict);
                httpResponse.setBody("{\"COOLStatusCode\":" +
                                         std::to_string(static_cast<int>(
                                             LocalFileInfo::COOLStatusCode::DocChanged)) +
                                     ",\"stamp\": \"" + localFile->getLastModifiedTime() + "\"" +
                                     '}',
                                     "application/json; charset=utf-8");
                socket->send(httpResponse);
                return;
            }
        }

        std::ofstream outfile(localFile->localPath, std::ofstream::binary);
        std::copy_n(std::istreambuf_iterator<char>(message), request.getContentLength(),
                    std::ostreambuf_iterator<char>(outfile));
        outfile.close();

        // Report the modified time the file now has on disk, so the next
        // upload sends it back and matches.
        std::string body = R"({"LastModifiedTime": ")" + localFile->getLastModifiedTime() + "\" }";
        http::Response httpResponse(http::StatusCode::OK);
        FileServerRequestHandler::hstsHeaders(httpResponse);
        httpResponse.setBody(std::move(body), "application/json; charset=utf-8");
        socket->send(httpResponse);
        return;
    }
}

// Describes each file in a directory as {name, path, size, lastModifiedTime}, the time in the
// ISO8601 form a WOPI host reports. Skipping the names without "-edit" leaves only the editable
// copies.
Poco::JSON::Array listDocumentsIn(const std::string& directory, bool onlyEditCopies)
{
    std::vector<std::string> names = FileUtil::getDirEntries(directory);
    std::sort(names.begin(), names.end());

    Poco::JSON::Array documents;
    for (const std::string& name : names)
    {
        if (onlyEditCopies && name.find("-edit") == std::string::npos)
            continue;

        const std::string path = directory + '/' + name;
        const FileUtil::Stat stat(path);
        if (!stat.exists() || !stat.isFile())
            continue;

        Poco::JSON::Object::Ptr document = new Poco::JSON::Object();
        document->set("name", name);
        document->set("path", path);
        document->set("size", stat.size());
        document->set("lastModifiedTime",
                      Util::getIso8601FracformatTime(stat.modifiedTimepoint()));
        documents.add(document);
    }

    return documents;
}

// GET answers with the documents this server can open, as {"samples": [...], "uploaded": [...]}.
// POST takes an upload and answers with its {name, path}. Every path is a local path that this
// server serves as a document.
void handleDocumentsRequest(const Poco::Net::HTTPRequest& request, std::istream& message,
                            const std::shared_ptr<StreamSocket>& socket)
{
    if (request.getMethod() == "GET")
    {
        Poco::JSON::Object documents;
        documents.set("samples", listDocumentsIn(std::string(SampleDocumentDirectory),
                                                 /*onlyEditCopies=*/true));
        documents.set("uploaded", listDocumentsIn(uploadedDocumentDirectory(),
                                                  /*onlyEditCopies=*/false));

        std::ostringstream jsonStream;
        documents.stringify(jsonStream);

        http::Response httpResponse(http::StatusCode::OK);
        FileServerRequestHandler::hstsHeaders(httpResponse);
        // The list changes as documents are uploaded and built, so each request reaches
        // the server.
        httpResponse.set("Cache-Control", "no-store");
        httpResponse.setBody(jsonStream.str(), "application/json; charset=utf-8");
        socket->send(httpResponse);
        return;
    }

    if (request.getMethod() == "POST")
    {
        FilePartHandler partHandler;
        Poco::Net::HTMLForm form(request, message, partHandler);

        // Keep the last component of the name the browser sent, so it names a file
        // in the upload directory and nowhere else.
        const std::string name = Poco::Path(partHandler.getFileName()).getFileName();
        if (name.empty() || partHandler.getFilePath().empty())
        {
            LOG_ERR("No document to open was uploaded");
            http::Response httpResponse(http::StatusCode::BadRequest);
            socket->send(httpResponse);
            return;
        }

        const std::string path = uploadedDocumentDirectory() + '/' + name;
        FileUtil::copyFileTo(partHandler.getFilePath(), path);
        LOG_INF("Saved uploaded document [" << name << "] as [" << path << ']');

        Poco::JSON::Object::Ptr document = new Poco::JSON::Object();
        document->set("name", name);
        document->set("path", path);

        std::ostringstream jsonStream;
        document->stringify(jsonStream);

        http::Response httpResponse(http::StatusCode::OK);
        FileServerRequestHandler::hstsHeaders(httpResponse);
        httpResponse.setBody(jsonStream.str(), "application/json; charset=utf-8");
        socket->send(httpResponse);
        return;
    }

    http::Response httpResponse(http::StatusCode::MethodNotAllowed);
    socket->send(httpResponse);
}

// pair consist of type and path of the item which usually resides test/data folder
using asset = std::pair<std::string, std::string>;

//handle requests for settings.json contents
void handlePresetRequest(const std::string& kind, const std::string& etagString,
                         const std::string& serverUrl, const std::string& prefix,
                         const std::shared_ptr<StreamSocket>& socket,
                         const std::vector<asset>& items, bool serveBrowserSetttings,
                         const std::string& unittest, const std::string& userId)
{
    Poco::JSON::Object::Ptr configInfo = new Poco::JSON::Object();
    configInfo->set("kind", kind);

    std::string fwd = COOLWSD::FileServerRoot;

    Poco::JSON::Array::Ptr configAutoTexts = new Poco::JSON::Array();
    Poco::JSON::Array::Ptr configDictionaries = new Poco::JSON::Array();
    Poco::JSON::Array::Ptr configXcu = new Poco::JSON::Array();
    Poco::JSON::Array::Ptr configTemplate = new Poco::JSON::Array();
    Poco::JSON::Array::Ptr configAutocorr = new Poco::JSON::Array();

    UnitWSD* const unitWsd = UnitWSD::isUnitTesting() ? &UnitWSD::get() : nullptr;
    for (const auto& item : items)
    {
        char queryDelim = '?';
        Poco::JSON::Object::Ptr configEntry = new Poco::JSON::Object();
        // There are two ways in practice that real integrations provide resources:
        // Most typical is some url like: settings/path/to/something.dic
        // Less typically is like: settings/path/to?file_name=something.dic
        // For testing, use the first for 'shared' and the second for 'user'
        std::string uri = serverUrl + prefix + fwd;
        if (kind == "shared")
            uri += item.second;
        else
        {
            Poco::Path filePath(item.second);
            uri += filePath.parent().toString();
            const std::string& fileName = filePath.getFileName();
            uri += "?file_name=" + fileName;
            queryDelim = '&';
        }
        if (!unittest.empty())
            uri.append(1, queryDelim).append("testname=").append(unittest);
        if (unitWsd)
            unitWsd->filterRegisterPresetAsset(uri);
        configEntry->set("uri", uri);
        // A preset file the client can re-upload needs a stamp that changes
        // with it, or the settings cache goes on serving the copy it already
        // has: the Options dialog writes the xcu, and adding a word writes
        // the wordbook. Carry the modification time for every preset, the
        // way the browser and view settings below do.
        const FileUtil::Stat itemStat(fwd + item.second);
        configEntry->set("stamp",
                         itemStat.exists()
                             ? etagString + '-' + std::to_string(itemStat.modifiedTimeUs())
                             : etagString);
        if (item.first == "autotext")
            configAutoTexts->add(configEntry);
        else if (item.first == "wordbook")
            configDictionaries->add(configEntry);
        else if (item.first == "xcu")
            configXcu->add(configEntry);
        else if (item.first == "template")
            configTemplate->add(configEntry);
        else if (item.first == "autocorr")
            configAutocorr->add(configEntry);
    }
    configInfo->set("autotext", configAutoTexts);
    configInfo->set("wordbook", configDictionaries);
    configInfo->set("xcu", configXcu);
    configInfo->set("template", configTemplate);
    configInfo->set("autocorr", configAutocorr);

    if (serveBrowserSetttings)
    {
        assert(kind == "user");
        // browsersetting.json and viewsetting.json are mutable: the client
        // re-uploads them at runtime (e.g. a changed view mode). Their stamp
        // must therefore change with the file content.
        const std::string browserSettingPath =
            COOLWSD::FileServerRoot + userPresetDir(userId) + "/browsersetting.json";
        const FileUtil::Stat browserSettingStat(browserSettingPath);
        if (browserSettingStat.exists())
        {
            Poco::JSON::Array::Ptr browsersettingArray = new Poco::JSON::Array();
            Poco::JSON::Object::Ptr configEntry = new Poco::JSON::Object();
            std::string uri = serverUrl + prefix + browserSettingPath;
            configEntry->set("uri", uri);
            configEntry->set("stamp", etagString + '-' +
                                         std::to_string(browserSettingStat.modifiedTimeUs()));
            browsersettingArray->add(configEntry);
            configInfo->set("browsersetting", browsersettingArray);
        }
        else
        {
            LOG_WRN("preset file [" << browserSettingPath << "] doesn't exist");
        }

        const std::string viewSettingPath =
            COOLWSD::FileServerRoot + userPresetDir(userId) + "/viewsetting.json";
        const FileUtil::Stat viewSettingStat(viewSettingPath);
        if (viewSettingStat.exists())
        {
            Poco::JSON::Array::Ptr viewsettingArray = new Poco::JSON::Array();
            Poco::JSON::Object::Ptr configEntry = new Poco::JSON::Object();
            std::string uri = serverUrl + prefix + viewSettingPath;
            configEntry->set("uri", uri);
            configEntry->set("stamp", etagString + '-' +
                                          std::to_string(viewSettingStat.modifiedTimeUs()));
            viewsettingArray->add(configEntry);
            configInfo->set("viewsetting", viewsettingArray);
        }
        else
        {
            LOG_WRN("preset file [" << viewSettingPath << "] doesn't exist");
        }
    }

    std::ostringstream jsonStream;
    configInfo->stringify(jsonStream);

    http::Response httpResponse(http::StatusCode::OK);
    FileServerRequestHandler::hstsHeaders(httpResponse);
    httpResponse.set("Last-Modified", Util::getHttpTime(std::chrono::system_clock::now()));
    httpResponse.setBody(jsonStream.str(), "application/json; charset=utf-8");
    socket->send(httpResponse);
}

enum class PresetType : std::uint8_t
{
    Shared,
    User,
};

// search for presets file in test/data/presets directory
std::vector<asset> getAssetVec(PresetType type, const std::string& userId)
{
    std::string searchDir = "test/data/presets";
    std::vector<asset> assetVec;
    if (!FileUtil::Stat(Poco::Path(COOLWSD::FileServerRoot, searchDir).toString()).exists())
    {
        LOG_ERR("preset directory[" << searchDir << "] doesn't exist");
        return assetVec;
    }

    // Static presets (xcu config, autotext, dictionary, templates) are common
    // defaults served to every user. A user with a store of their own is also
    // served what they have uploaded into it, which is how the Options dialog
    // saves a setting and the next document load reads it back. Their own copy
    // of a file wins over the common default of the same name.
    std::string userDir;
    if (type == PresetType::Shared)
        searchDir.append("/shared");
    else if (type == PresetType::User)
    {
        searchDir.append("/user");
        if (userPresetDir(userId) != searchDir)
            userDir = userPresetDir(userId);
    }

    auto searchInDir = [&assetVec](const std::string& directory)
    {
        const auto fileNames =
            FileUtil::getDirEntries(Poco::Path(COOLWSD::FileServerRoot, directory).toString());
        for (const auto& fileName : fileNames)
        {
            const std::string ext = FileUtil::extractFileExtension(fileName);
            if (ext.empty())
                continue;
            std::string filePath = '/' + directory + '/';
            filePath.append(fileName);
            // One name appears once in a directory, so this can only drop the
            // common default that the user's own store replaces.
            std::erase_if(assetVec,
                          [&fileName](const asset& rOther)
                          { return Poco::Path(rOther.second).getFileName() == fileName; });
            if (ext == "bau")
                assetVec.push_back(asset("autotext", filePath));
            else if (ext == "dic")
                assetVec.push_back(asset("wordbook", filePath));
            else if (ext == "xcu")
                assetVec.push_back(asset("xcu", filePath));
            else if (ext == "otp")
                assetVec.push_back(asset("template", filePath));
            else if (ext == "dat")
                assetVec.push_back(asset("autocorr", filePath));
            LOG_TRC("Found preset file[" << filePath << ']');
        }
    };

    LOG_DBG("Looking for preset files in directory[" << searchDir << ']');
    searchInDir(searchDir);
    if (!userDir.empty())
    {
        LOG_DBG("Looking for preset files in directory[" << userDir << ']');
        searchInDir(userDir);
    }
    return assetVec;
}

//handles request starts with /wopi/settings
void handleSettingsRequest(const Poco::Net::HTTPRequest& request,
                           const RequestDetails& requestDetails, const std::string& etagString,
                           std::istream& message, const std::shared_ptr<StreamSocket>& socket)
{
    Poco::URI requestUri(request.getURI());
    const Poco::Path path = requestUri.getPath();
    const std::string prefix = "/wopi/settings";
    std::string configPath = path.toString().substr(prefix.length());

    // When called via fetch-settings-config, the type is passed as a query
    // parameter and the path has no config filename suffix.  Map the type
    // parameter to the corresponding config path so the existing handler
    // logic works for both the direct and proxied request styles.
    if (configPath.empty() || configPath == "/")
    {
        const auto params = requestUri.getQueryParameters();
        for (const auto& param : params)
        {
            if (param.first == "type")
            {
                if (param.second == "userconfig")
                    configPath = "/userconfig.json";
                else if (param.second == "systemconfig")
                    configPath = "/sharedconfig.json";
                break;
            }
        }
    }

    if (request.getMethod() == "GET" && configPath.ends_with("config.json"))
    {
        // For unittests ensure there is a testname="whatever" on these responses
        std::string unittest;
        const auto params = requestUri.getQueryParameters();
        const auto testnameIt = std::find_if(params.begin(), params.end(),
                                             [](const std::pair<std::string, std::string>& pair)
                                             { return pair.first == "testname"; });
        if (testnameIt != params.end())
            unittest = testnameIt->second;

        if (configPath == "/userconfig.json" || configPath == "/cypressuserconfig.json")
        {
            const bool serveBrowerSettings = configPath != "/cypressuserconfig.json";
            // Route to the requesting user's own preset store, except for the
            // cypress config, which must keep using the shared fixture dir its
            // tests seed and read directly.
            std::string presetUser;
            if (serveBrowerSettings)
                presetUser = settingsUserId(params);
            auto items = getAssetVec(PresetType::User, presetUser);
            handlePresetRequest("user", etagString, requestServerUrl(requestDetails), prefix,
                                socket, items, serveBrowerSettings, unittest, presetUser);
        }
        else if (configPath == "/sharedconfig.json")
        {
            auto items = getAssetVec(PresetType::Shared, std::string());
            handlePresetRequest("shared", etagString, requestServerUrl(requestDetails), prefix,
                                socket, items, false, unittest, std::string());
        }
        else
            throw BadRequestException("Invalid Config Request: " + configPath);
    }
    else if (request.getMethod() == "GET")
    {
        // See handlePresetRequest, for testing purposes this debug mode settings
        // code supports the two typical ways settings files tend to be supplied
        const Poco::URI::QueryParameters params = requestUri.getQueryParameters();
        std::string fileName;
        for (const auto& param : params)
        {
            if (param.first == "file_name")
                fileName = param.second;
        }

        if (!fileName.empty())
            configPath += fileName;

        if (!FileUtil::Stat(configPath).exists())
        {
            LOG_ERR("Local file URI [" << configPath << "] invalid or doesn't exist.");
            throw BadRequestException("Invalid URI: " + configPath);
        }

        const std::shared_ptr<LocalFileInfo>& localFile =
            LocalFileInfo::getOrCreateFile(configPath, path.getFileName());
        std::ostringstream ss;
        std::ifstream inputFile(localFile->localPath);
        ss << inputFile.rdbuf();

        http::Response httpResponse(http::StatusCode::OK);
        FileServerRequestHandler::hstsHeaders(httpResponse);
        httpResponse.set("Last-Modified", Util::getHttpTime(localFile->getLastModifiedTimepoint()));
        httpResponse.setBody(ss.str(), "text/plain; charset=utf-8");
        socket->send(httpResponse);
    }
    else if (request.getMethod() == "POST")
    {
        const Poco::URI::QueryParameters params = requestUri.getQueryParameters();
        std::string filePath;
        for (const auto& param : params)
        {
            if (param.first == "fileId")
                filePath = param.second;
        }

        // executed when file uploaded from ClientSession
        if (!filePath.empty())
        {
            std::streamsize size = request.getContentLength();
            if (size == 0)
            {
                http::Response httpResponse(http::StatusCode::BadRequest);
                socket->send(httpResponse);
                LOG_ERR("Failed to save the file, file content doesn't exist");
                return;
            }

            std::vector<std::string> splitStr = Util::splitStringToVector(filePath, '/');
            if (splitStr.size() != 4)
            {
                http::Response httpResponse(http::StatusCode::BadRequest);
                socket->send(httpResponse);
                LOG_ERR("Failed to save the file, invalid filPath[" << filePath << ']');
                return;
            }
            // ignoring category for local wopiserver
            const std::string& type = splitStr[1];
            const std::string& fileName = splitStr[3];

            // The user id selects this user's own store, so the GET listing
            // reads back what this user uploaded (see userPresetDir).
            const std::string userId = settingsUserId(params);

            // Write under FileServerRoot so the location matches where the
            // GET/index handlers read presets from (they use
            // COOLWSD::FileServerRoot + "test/data/presets/..."). A relative
            // path would resolve against coolwsd's CWD, which differs from
            // FileServerRoot under cypress (CWD is cypress_test/), so uploaded
            // settings would be written somewhere they are never read back.
            std::string dirPath = COOLWSD::FileServerRoot;
            if (type == "userconfig")
                dirPath += userPresetDir(userId);
            else if (type == "systemconfig")
                dirPath += "test/data/presets/shared";

            // The shared cypress users must not persist their browser settings: tests rely on a
            // clean starting config, and a persisted file (e.g. a recent color picked by one
            // test) would leak into later tests and runs. Only a test that opted in with an
            // explicit &userid (any value outside the shared ones, including 1) gets its own
            // persisted store. Skip the write for the shared users but still respond OK so the
            // client's upload does not error. Shared/systemconfig is unaffected.
            const bool skipPersist = (type == "userconfig" && isSharedDebugUser(userId));
            if (!skipPersist)
            {
                Poco::File(dirPath).createDirectories();

                LOG_DBG("Saving uploaded file [" << fileName << "] to directory [" << dirPath << ']');
                dirPath.push_back('/');
                dirPath.append(fileName);

                std::ofstream outfile(dirPath, std::ofstream::binary);
                std::copy_n(std::istreambuf_iterator<char>(message), size,
                            std::ostreambuf_iterator<char>(outfile));
                outfile.close();
            }

            std::string timestamp =
                Util::getIso8601FracformatTime(std::chrono::system_clock::now());
            std::string body = R"({"LastModifiedTime": ")" + timestamp + "\" }";
            http::Response httpResponse(http::StatusCode::OK);
            FileServerRequestHandler::hstsHeaders(httpResponse);
            httpResponse.setBody(std::move(body), "application/json; charset=utf-8");
            socket->send(httpResponse);
            return;
        }

        // executed when file uploaded from admin panel
        // TODO: we don't need the following code once we fix the requesting to own server stuck problem
        FilePartHandler partHandler;
        Poco::Net::HTMLForm form(request, message, partHandler);
        const std::string& fileName = partHandler.getFileName();
        const std::string& uploadedFilePath = partHandler.getFilePath();

        if (fileName.empty() || uploadedFilePath.empty())
        {
            http::Response httpResponse(http::StatusCode::BadRequest);
            socket->send(httpResponse);
            LOG_ERR("No valid file uploaded.");
        }

        LOG_INF("File uploaded: " << fileName << " from [" << uploadedFilePath << ']');

        // TODO: hardcoded save to shared directory, add support for user directory
        // when adminIntegratorSettings allow it
        const std::string testSharedDir = COOLWSD::FileServerRoot + "test/data/presets/shared";
        Poco::File(testSharedDir).createDirectories();
        LOG_DBG("Saving uploaded file[" << fileName << "] to directory[" << testSharedDir << ']');

        FileUtil::copyFileTo(uploadedFilePath, testSharedDir + '/' + fileName);

        std::string timestamp = Util::getIso8601FracformatTime(std::chrono::system_clock::now());
        std::string body = R"({"LastModifiedTime": ")" + timestamp + "\" }";
        http::Response httpResponse(http::StatusCode::OK);
        FileServerRequestHandler::hstsHeaders(httpResponse);
        httpResponse.setBody(std::move(body), "application/json; charset=utf-8");
        socket->send(httpResponse);
    }
    else if (request.getMethod() == "DELETE")
    {
        const Poco::URI::QueryParameters params = requestUri.getQueryParameters();
        std::string fileId;
        for (const auto& param : params)
        {
            if (param.first == "fileId")
                fileId = param.second;
        }

        if (fileId.empty())
        {
            http::Response httpResponse(http::StatusCode::BadRequest);
            socket->send(httpResponse);
            LOG_ERR("Failed to delete the file, missing fileId parameter");
            return;
        }

        std::vector<std::string> splitStr = Util::splitStringToVector(fileId, '/');
        if (splitStr.size() != 4)
        {
            http::Response httpResponse(http::StatusCode::BadRequest);
            socket->send(httpResponse);
            LOG_ERR("Failed to delete the file, invalid fileId[" << fileId << ']');
            return;
        }

        const std::string& type = splitStr[1];
        const std::string& fileName = splitStr[3];

        const std::string userId = settingsUserId(params);

        // Match the read/upload path (COOLWSD::FileServerRoot-based, keyed by
        // user id); see the upload handler above for why a relative path is
        // wrong under cypress.
        std::string dirPath = COOLWSD::FileServerRoot;
        if (type == "userconfig")
            dirPath += userPresetDir(userId);
        else if (type == "systemconfig")
            dirPath += "test/data/presets/shared";

        dirPath.push_back('/');
        dirPath.append(fileName);

        Poco::File file(dirPath);
        if (file.exists())
        {
            file.remove();
            LOG_DBG("Deleted preset file [" << dirPath << ']');
        }
        else
        {
            LOG_WRN("Preset file [" << dirPath << "] doesn't exist, nothing to delete");
        }

        http::Response httpResponse(http::StatusCode::OK);
        FileServerRequestHandler::hstsHeaders(httpResponse);
        // The reply has no body, and says so, as the client reads a body up to its length.
        httpResponse.setContentLength(0);
        socket->send(httpResponse);
    }
}

} // namespace

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
