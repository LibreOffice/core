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
 * Static file serving for browser UI resources.
 * Classes: FileServerRequestHandler
 */

#pragma once

#include <common/ConfigUtil.hpp>
#include <common/ContainerUtil.hpp>
#include <common/FileUtil.hpp>
#include <net/HttpRequest.hpp>
#include <net/Socket.hpp>
#include <wsd/COOLWSD.hpp>

#include <Poco/Net/PartHandler.h>

#include <span>
#include <string>
#include <string_view>

class RequestDetails;

namespace Poco
{
namespace Net
{
class HTTPRequest;
class HTTPResponse;
class HTTPBasicCredentials;
} // namespace Net

} // namespace Poco

/// Represents a file that is preprocessed for variable
/// expansion/replacement before serving.
class PreProcessedFile
{
    friend class FileServeTests;

public:
    enum class SegmentType : char
    {
        Data,
        Variable,
        CommentedVariable
    };

    PreProcessedFile(std::string filename, const std::string& data);

    const std::string& filename() const { return _filename; }
    std::size_t size() const { return _size; }

    /// Substitute variables per the given map.
    std::string substitute(const Util::UnorderedStringMap<std::string>& values);

private:
    const std::string _filename; ///< Filename on disk, with extension.
    const std::size_t _size; ///< Number of bytes in original file.
    /// The segments of the file in <IsVariable, Data> pairs.
    std::vector<std::pair<SegmentType, std::string>> _segments;
};

inline std::ostream& operator<<(std::ostream& os, const PreProcessedFile::SegmentType type)
{
    switch (type)
    {
        case PreProcessedFile::SegmentType::Data:
            os << "Data";
            break;
        case PreProcessedFile::SegmentType::Variable:
            os << "Variable";
            break;
        case PreProcessedFile::SegmentType::CommentedVariable:
            os << "CommentedVariable";
            break;
    }

    return os;
}

/// Handles file requests over HTTP(S).
class FileServerRequestHandler
{
public:
    /// The WOPI URL and authentication details,
    /// as extracted from the cool.html file-serving request.
    class ResourceAccessDetails
    {
    public:
        ResourceAccessDetails() = default;

        ResourceAccessDetails(std::string wopiSrc, std::string accessToken,
                              std::string noAuthHeader,
                              std::string permission, std::string wopiConfigId,
                              std::string userId = std::string(),
                              std::string ownerId = std::string())
            : _wopiSrc(std::move(wopiSrc))
            , _accessToken(std::move(accessToken))
            , _noAuthHeader(std::move(noAuthHeader))
            , _permission(std::move(permission))
            , _wopiConfigId(std::move(wopiConfigId))
            , _userId(std::move(userId))
            , _ownerId(std::move(ownerId))
        {
        }

        bool isValid() const { return !_wopiSrc.empty() && !_accessToken.empty(); }

        const std::string& wopiSrc() const { return _wopiSrc; }
        const std::string& accessToken() const { return _accessToken; }
        const std::string& noAuthHeader() const { return _noAuthHeader; }
        const std::string& permission() const { return _permission; }
        // only exists in debugging mode, so built-in wopi debugging server
        // can support multiple 'shared' configs depending on configid=something
        const std::string& wopiConfigId() const { return _wopiConfigId; }
        // only used in debugging mode: the access token identifies the user to a
        // real host, but the built-in wopi debugging server uses a fixed token,
        // so an explicit userid is carried through to distinguish users.
        const std::string& userId() const { return _userId; }
        // only used in debugging mode: the built-in wopi debugging server makes
        // this user the owner of the document instead of its default owner.
        const std::string& ownerId() const { return _ownerId; }

    private:
        std::string _wopiSrc;
        std::string _accessToken;
        std::string _noAuthHeader;
        std::string _permission;
        std::string _wopiConfigId;
        std::string _userId;
        std::string _ownerId;
    };

private:
    friend class FileServeTests; // for unit testing

    static std::string getRequestPathname(const Poco::Net::HTTPRequest& request,
                                          const RequestDetails& requestDetails);

    ResourceAccessDetails preprocessFile(const Poco::Net::HTTPRequest& request,
                                         http::Response& httpResponse,
                                         const RequestDetails& requestDetails,
                                         std::istream& message,
                                         bool noCache,
                                         const std::shared_ptr<StreamSocket>& socket);
    void preprocessWelcomeFile(const Poco::Net::HTTPRequest& request,
                               http::Response& httpResponse,
                               const RequestDetails& requestDetails,
                               std::istream& message,
                               const std::shared_ptr<StreamSocket>& socket);

    static void uploadFileToIntegrator(const Poco::Net::HTTPRequest& request,
                                       std::istream& message,
                                       const std::shared_ptr<StreamSocket>& socket);

    /// Validate the target filePath of a settings-upload forward and, when valid, build the
    /// fileId (filePath + fileName) posted on to the host. Rejects a path that is not absolute,
    /// tries to traverse ("/./" or "/../", or a trailing "/." or "/.."), or targets the disabled
    /// per-user extensions directory (duplicate slashes are collapsed first). Returns false and
    /// leaves fileId untouched when the path is rejected.
    static bool buildSettingsUploadFileId(const std::string& filePath, const std::string& fileName,
                                          std::string& fileId);

    /// Persist an upload of a settings file that carries a secret in one of
    /// secretFields. Secrets the browser asked to keep are restored from the
    /// currently stored file (fetched from currentFileUrl) before the merged
    /// body is written back, so the browser never has to hold them. Reports the
    /// outcome on the socket.
    static void handleSettingsUploadWithSecrets(
        const std::string& wopiSettingBaseUrl, const std::string& fileId,
        const std::string& accessToken, const std::string& currentFileUrl,
        const std::string& uploadedFilePath,
        std::shared_ptr<FileUtil::OwnedFile> uploadedFileOwnership,
        std::span<const std::string_view> secretFields, const std::string& requestPath,
        const std::shared_ptr<StreamSocket>& socket);

    static void fetchWopiSettingConfigs(const Poco::Net::HTTPRequest& request,
                                        std::istream& message,
                                        const std::shared_ptr<StreamSocket>& socket);

    static void fetchSettingFile(const Poco::Net::HTTPRequest& request,
                                   std::istream& message,
                                   const std::shared_ptr<StreamSocket>& socket);
    static void fetchModels(const Poco::Net::HTTPRequest& request, std::istream& message,
                            const std::shared_ptr<StreamSocket>& socket);

    static void deleteWopiSettingConfigs(const Poco::Net::HTTPRequest& request,
                                         std::istream& message,
                                         const std::shared_ptr<StreamSocket>& socket);

    void preprocessAdminFile(const Poco::Net::HTTPRequest& request,
                             http::Response& httpResponse,
                             const RequestDetails& requestDetails,
                             const std::shared_ptr<StreamSocket>& socket);

    static void updateThemeResources(std::string& fileContent,
                                    const std::string& responseRoot,
                                    const std::string& theme,
                                    const Poco::Util::AbstractConfiguration& config);

    void preprocessIntegratorAdminFile(const Poco::Net::HTTPRequest& request,
                                       http::Response& httpResponse,
                                       const RequestDetails& requestDetails,
                                       std::istream& message,
                                       const std::shared_ptr<StreamSocket>& socket);

    // Serve "/browser/dist/preset/<encodedConfigId>/extensions/..." out of
    // <ChildRoot>/tmp/sharedpresets/<configId>/extensions/:  "index.json" synthesises a JSON array
    // of the per-id directories present; a file of an extension is read from disk when
    // Extensions::servableFile allows it.  Returns true when the
    // request has been handled and a response has been sent:
    static bool serveBrowserPresetExtensionFile(Poco::Net::HTTPRequest const & request,
                                                std::string const & relPath,
                                                http::Response & response, bool noCache,
                                                std::shared_ptr<StreamSocket> const & socket);

    /// Construct a JSON to be accepted by the cool.html from a list like
    /// UIMode=classic;TextRuler=true;PresentationStatusbar=false
    /// that is passed as "ui_defaults" hidden input during the iframe setup.
    /// Also returns the UIMode from uiDefaults in uiMode output param
    /// and SavedUIState as a stringified boolean (default "true").
    /// viewModeSwitching carries the ViewModeSwitching key as a stringified boolean. It is both
    /// an input and an output: the caller passes the value configured for the server, and the
    /// key replaces it when the list holds one.
    static std::string uiDefaultsToJSON(const std::string& uiDefaults, std::string& uiMode,
                                        std::string& uiTheme, std::string& savedUIState,
                                        std::string& viewModeSwitching);

    static std::string checkFileInfoToJSON(const std::string& checkfileFileInfo);

    /// The origin of the relay page that sits between the document page and the WOPI host.
    /// value is the "relay_origin" field of the document page request, and
    /// configuredFrameAncestors is the space-separated list of sources the administrator wrote in
    /// the configuration. Returns value when that list holds it exactly, and an empty string
    /// otherwise.
    static std::string relayOriginFromForm(const std::string& value,
                                           const std::string& configuredFrameAncestors);

    static std::string cssVarsToStyle(const std::string& cssVars);

public:
    FileServerRequestHandler(const std::string& root);
    ~FileServerRequestHandler();

    /// Evaluate if the cookie exists and returns it when it does.
    static bool isAdminLoggedIn(const Poco::Net::HTTPRequest& request, std::string& jwtToken);

    /// Evaluate if the cookie exists, and if not, ask for the credentials.
    static bool isAdminLoggedIn(const Poco::Net::HTTPRequest& request, http::Response& response);

    /// Authenticate the admin.
    static bool authenticateAdmin(const Poco::Net::HTTPBasicCredentials& credentials,
                                  http::Response& response, std::string& jwtToken);

    bool handleRequest(const Poco::Net::HTTPRequest& request,
                       const RequestDetails& requestDetails,
                       std::istream& message,
                       const std::shared_ptr<StreamSocket>& socket,
                       ResourceAccessDetails& accessDetails);

    void readDirToHash(const std::string& basePath, const std::string& path);

    void readAdminTemplates(const std::string& basePath);

    const std::string& getAdminTemplate(const std::string& name);

    /// The gzip copy of the cached file at path, or nullptr when there is none. An empty file
    /// and a file that failed to compress have no gzip copy.
    const std::string *getCompressedFile(const std::string &path);

    const std::string *getUncompressedFile(const std::string &path);

    /// If configured and necessary, sets the HSTS headers.
    static void hstsHeaders([[maybe_unused]] http::Response& response)
    {
        // HSTS hardening. Disabled in debug builds.
        if constexpr (!Util::isDebugEnabled())
        {
            if (ConfigUtil::isSslEnabled() || ConfigUtil::isSSLTermination())
            {
                if (ConfigUtil::getBool("ssl.sts.enabled", false))
                {
                    static const auto maxAge =
                        ConfigUtil::getInt("ssl.sts.max_age", 31536000); // Default 1 year.
                    response.add("Strict-Transport-Security",
                                 "max-age=" + std::to_string(maxAge) + "; includeSubDomains");
                }
            }
        }
    }

    /// A Content-Disposition value that offers the file for download under fileName.
    static std::string attachmentDisposition(const std::string& fileName);

    void dumpState(std::ostream& os);

private:
    using FileHashMap_t = Util::UnorderedStringMap<std::pair<std::string, std::string>>;
    FileHashMap_t FileHash;
    /// The admin page templates, keyed by file name, each holding the text with its placeholders
    /// still in place.
    Util::UnorderedStringMap<std::string> AdminTemplates;
    static void sendError(http::StatusCode errorCode, const std::string& requestPath,
                          const std::shared_ptr<StreamSocket>& socket,
                          const std::string& shortMessage, const std::string& longMessage,
                          const std::string& extraHeader = std::string());
};

class FilePartHandler : public Poco::Net::PartHandler
{
public:
    void handlePart(const Poco::Net::MessageHeader& header, std::istream& stream) override;
    const std::string& getFileName() const { return _fileName; }
    const std::string& getFilePath() const { return _filePath; }
    /// Take shared ownership of the temp dir (and file within it).
    /// Caller keeps this alive until the file is no longer needed.
    std::shared_ptr<FileUtil::OwnedFile> getFileOwnership() const { return _fileDir; }

private:
    std::string _fileName;
    /// Path to temp file containing the uploaded content.
    std::string _filePath;
    /// Temp directory holding the file, removed recursively on destruction.
    std::shared_ptr<FileUtil::OwnedFile> _fileDir;
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
