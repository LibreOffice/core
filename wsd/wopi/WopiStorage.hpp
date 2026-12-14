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

#include <common/Authorization.hpp>
#include <common/CharacterConverter.hpp>
#include <common/FileUtil.hpp>
#include <common/Log.hpp>
#include <net/HttpRequest.hpp>
#include <wsd/COOLWSD.hpp>
#include <wsd/FilePlugin.hpp>
#include <wsd/Storage.hpp>

#include <Poco/JSON/Array.h>
#include <Poco/JSON/Object.h>
#include <Poco/URI.h>

#include <chrono>
#include <memory>
#include <utility>
#include <vector>
#include <optional>
#include <string>

/// Reads the ThumbnailSizes array of CheckFileInfo: the sizes of the thumbnails the host wants
/// with each upload, each written as "<W>x<H>" in pixels. Returns the valid entries as the host
/// wrote them, without duplicates and at most Thumbnail::MaxCount of them. An entry that is not
/// a size, or one past that count, is logged and left out. A null array gives an empty list.
std::vector<std::string> parseThumbnailSizes(const Poco::JSON::Array::Ptr& sizes);

/// The file information that a WOPI host returns from CheckFileInfo.
class WOPIFileInfo final : public StorageBase::FileInfo
{
    void init();

public:
    enum class TriState
    {
        False,
        True,
        Unset
    };

    /// warning - removes items from object.
    WOPIFileInfo(const FileInfo& fileInfo, Poco::JSON::Object::Ptr& object,
                 const Poco::URI& uriObject);

    const std::string& getUserId() const { return _userId; }
    const std::string& getUsername() const { return _username; }
    const std::string& getUserExtraInfo() const { return _userExtraInfo; }
    const std::string& getUserPrivateInfo() const { return _userPrivateInfo; }
    const std::string& getServerPrivateInfo() const { return _serverPrivateInfo; }
    const std::string& getUserSettingsUri() const { return _userSettingsUri; }
    const std::string& getWatermarkText() const { return _watermarkText; }
    const std::string& getTemplateSaveAs() const { return _templateSaveAs; }
    const std::string& getTemplateSource() const { return _templateSource; }
    const std::string& getBreadcrumbDocName() const { return _breadcrumbDocName; }
    const std::string& getFileUrl() const { return _fileUrl; }
    const std::string& getPostMessageOrigin() const { return _postMessageOrigin; }
    const std::string& getHideUserList() const { return _hideUserList; }
    const std::string& getPresentationLeader() const { return _presentationLeader; }

    /// The sizes of the thumbnails the host wants with each upload, each as "<W>x<H>" in
    /// pixels, as the host wrote them. Empty when the host wants none.
    const std::vector<std::string>& getThumbnailSizes() const { return _thumbnailSizes; }

    bool getUserCanWrite() const { return _userCanWrite; }
    bool getIsAnonymousUser() const { return _isAnonymousUser; }
    void setHidePrintOption(bool hidePrintOption) { _hidePrintOption = hidePrintOption; }
    bool getHidePrintOption() const { return _hidePrintOption; }
    bool getHideSaveOption() const { return _hideSaveOption; }
    void setHideExportOption(bool hideExportOption) { _hideExportOption = hideExportOption; }
    bool getHideExportOption() const { return _hideExportOption; }
    void setHideRepairOption(bool hideRepairOption) { _hideRepairOption = hideRepairOption; }
    bool getHideRepairOption() const { return _hideRepairOption; }
    bool getEnableOwnerTermination() const { return _enableOwnerTermination; }
    bool getDisablePrint() const { return _disablePrint; }
    bool getDisableExport() const { return _disableExport; }
    bool getDisableCopy() const { return _disableCopy; }
    bool allowsCleanExport() const
    {
        return !_disableExport && !_disableCopy && _watermarkText.empty();
    }
    bool getDisableInactiveMessages() const { return _disableInactiveMessages; }
    bool getDownloadAsPostMessage() const { return _downloadAsPostMessage; }
    bool getUserCanNotWriteRelative() const { return _userCanNotWriteRelative; }
    bool getEnableInsertRemoteImage() const { return _enableInsertRemoteImage; }
    bool getEnableInsertRemoteFile() const { return _enableInsertRemoteFile; }
    bool getDisableInsertLocalImage() const { return _disableInsertLocalImage; }
    bool getEnableRemoteLinkPicker() const { return _enableRemoteLinkPicker; }
    bool getEnableRemoteAIContent() const { return _enableRemoteAIContent; }
    bool getDisableAISettings() const { return _disableAISettings; }
    bool getEnableShare() const { return _enableShare; }
    bool getSupportsRename() const { return _supportsRename; }
    bool getSupportsLocks() const { return _supportsLocks; }
    bool getSupportsLinkAccess() const { return _supportsLinkAccess; }
    bool getUserCanRename() const { return _userCanRename; }
    bool getUserCanOnlyComment() const { return _userCanOnlyComment; }
    bool getUserCanOnlyManageRedlines() const { return _userCanOnlyManageRedlines; }
    bool getUserCanChangeSecurityLabel() const { return _userCanChangeSecurityLabel; }
    bool getIsUserRestricted() const { return _isUserRestricted; }
    const std::string& getRestrictedCommands() const { return _restrictedCommands; }

    std::optional<bool> getIsAdminUser() const { return _isAdminUser; }
    const std::string& getIsAdminUserError() const { return _isAdminUserError; }

    TriState getDisableChangeTrackingShow() const { return _disableChangeTrackingShow; }
    TriState getDisableChangeTrackingRecord() const { return _disableChangeTrackingRecord; }
    TriState getHideChangeTrackingControls() const { return _hideChangeTrackingControls; }

    // This is the field returned in WOPI. The name of the software.
    const std::string& getWopiHostName() const { return _hostName; }

private:
    /// User id of the user accessing the file
    std::string _userId;
    /// Obfuscated User id used for logging the UserId.
    std::string _obfuscatedUserId;
    /// Display Name of user accessing the file
    std::string _username;
    /// Extra public info per user, typically mail and other links, as json, shared with everyone.
    std::string _userExtraInfo;
    /// Private info per user, for API keys and other non-public information.
    std::string _userPrivateInfo;
    /// Private info per server, for API keys and other non-public information.
    std::string _serverPrivateInfo;
    /// Uri to get settings json for this user, for autotext location, etc.
    std::string _userSettingsUri;
    /// In case a watermark has to be rendered on each tile.
    std::string _watermarkText;
    /// In case we want to use this file as a template, it should be first re-saved under this name (using PutRelativeFile).
    std::string _templateSaveAs;
    /// In case we want to use this file as a template.
    std::string _templateSource;
    /// User readable string of document name to show in UI, if present.
    std::string _breadcrumbDocName;
    /// The optional FileUrl, used to download the document if provided.
    std::string _fileUrl;
    /// WOPI Post message property
    std::string _postMessageOrigin;
    /// If set to "true", user list on the status bar will be hidden
    /// If set to "mobile" | "tablet" | "desktop", will be hidden on a specified device
    /// (may be joint, delimited by commas eg. "mobile,tablet")
    std::string _hideUserList;
    /// error code if integration does not use isAdminUser field properly
    std::string _isAdminUserError;
    /// If we should disable change-tracking visibility by default (meaningful at loading).
    TriState _disableChangeTrackingShow = WOPIFileInfo::TriState::Unset;
    /// If we should disable change-tracking ability by default (meaningful at loading).
    TriState _disableChangeTrackingRecord = WOPIFileInfo::TriState::Unset;
    /// If we should hide change-tracking commands for this user.
    TriState _hideChangeTrackingControls = WOPIFileInfo::TriState::Unset;
    /// If user is considered as admin on the integrator side
    std::optional<bool> _isAdminUser = std::nullopt;
    /// If user accessing the file has write permission
    bool _userCanWrite = false;
    /// True when the host reports the user as anonymous (for example a
    /// public share-link visitor with no account).
    bool _isAnonymousUser = false;
    /// Hide print button from UI
    bool _hidePrintOption = false;
    /// Hide save button from UI
    bool _hideSaveOption = false;
    /// Hide 'Download as' button/menubar item from UI
    bool _hideExportOption = false;
    /// Hide the 'Repair' button/item from the UI
    bool _hideRepairOption = false;
    /// If WOPI host has enabled owner termination feature on
    bool _enableOwnerTermination = false;
    /// If WOPI host has allowed the user to print the document
    bool _disablePrint = false;
    /// If WOPI host has allowed the user to export the document
    bool _disableExport = false;
    /// If WOPI host has allowed the user to copy to/from the document
    bool _disableCopy = false;
    /// If WOPI host has allowed the cool to show texts on the overlay informing about
    /// inactivity, or if the integration is handling that.
    bool _disableInactiveMessages = false;
    /// For the (mobile) integrations, to indicate that the downloading for printing, exporting,
    /// or slideshows should be intercepted and sent as a postMessage instead of handling directly.
    bool _downloadAsPostMessage = false;
    /// If set to false, users can access the save-as functionality
    bool _userCanNotWriteRelative = true;
    /// If set to true, users can access the insert remote image functionality
    bool _enableInsertRemoteImage = false;
    /// If set to true, users can access the insert remote multimedia functionality
    bool _enableInsertRemoteFile = false;
    /// If set to true, users can't insert an image from the local machine
    bool _disableInsertLocalImage = false;
    /// If set to true, users can access the remote link picker functionality
    bool _enableRemoteLinkPicker = false;
    /// If set to true, users can insert remote AI-generated content
    bool _enableRemoteAIContent = false;
    /// If set to true, AI settings UI and AI features are disabled for the user
    bool _disableAISettings = false;
    /// If set to true, users can access the file share functionality
    bool _enableShare = false;
    /// If WOPI host supports locking
    bool _supportsLocks = false;
    /// If WOPI host supports rename
    bool _supportsRename = false;
    /// Whether the storage answers a POST to <WOPISrc>/linkaccess, of either kind: for the sources
    /// of slides by their persistent links, and for the files of sections by their paths
    bool _supportsLinkAccess = false;
    /// If user is allowed to rename the document
    bool _userCanRename = false;
    /// If user is limited to only writing/modifying comments
    bool _userCanOnlyComment = false;
    /// If user is limited to only managing redlines (accept/reject)
    bool _userCanOnlyManageRedlines = false;
    /// If user may apply/change/remove the document's security label. Defaults to
    /// true (absent host setting keeps today's behaviour); false locks the marking
    /// while still allowing document editing.
    bool _userCanChangeSecurityLabel = true;
    /// True when the host reports this user as one whose commands are restricted
    bool _isUserRestricted = false;
    /// Space separated UNO commands the host restricts for this user. A release build leaves
    /// it empty and the restricted commands come from the deployment configuration instead.
    std::string _restrictedCommands;
    /// Used for directly starting follow me presentation
    std::string _presentationLeader;
    /// Sent by SharePoint, and maybe others. It is the name of the software.
    std::string _hostName;

    /// The sizes of the thumbnails the host wants with each upload, each as "<W>x<H>" in
    /// pixels, as the host wrote them. Empty when the host wants none.
    std::vector<std::string> _thumbnailSizes;
};

class ProfileZone;

/// WOPI protocol backed storage.
class WopiStorage : public StorageBase
{
public:
    using WOPIFileInfo = ::WOPIFileInfo;

    WopiStorage(const Poco::URI& uri, const std::string& localStorePath,
                const std::string& jailPath)
        : StorageBase(uri, localStorePath, jailPath)
        , _wopiSaveDuration(std::chrono::milliseconds::zero())
        , _utf7Converter("UTF-8", "UTF-7")
        , _legacyServer(ConfigUtil::getConfigValue<bool>("storage.wopi.is_legacy_server", false))
    {
        LOG_INF("WopiStorage ctor with localStorePath: ["
                << localStorePath << "], jailPath: [" << jailPath << "], uri: ["
                << Anonymizer::anonymizeUrl(uri.toString())
                << "], legacy server: " << _legacyServer);
    }

    /// Signifies if the server is legacy or not, based on the headers
    /// it sent us on first contact.
    bool isLegacyServer() const { return _legacyServer; }

    /// Handles the response from CheckFileInfo, as converted into WOPIFileInfo.
    /// Also extracts the basic file information from the response
    /// which can then be obtained using getFileInfo()
    /// Also sets up the locking context for future operations.
    void handleWOPIFileInfo(const WOPIFileInfo& wopiFileInfo, LockContext& lockCtx);

    /// Update the locking state (check-in/out) of the associated file
    LockUpdateResult updateLockState(const Authorization& auth, LockContext& lockCtx,
                                     StorageBase::LockState lock, const Attributes& attribs,
                                     std::chrono::seconds timeout, SocketPoll* poller) override;

    void updateLockStateAsync(const Authorization& auth, LockContext& lockCtx, LockState lock,
                              const Attributes& attribs, const std::shared_ptr<SocketPoll>& socketPoll,
                              const AsyncLockStateCallback& asyncLockStateCallback) override;

    /// uri format: http://server/<...>/wopi*/files/<id>/content
    std::string downloadStorageFileToLocal(const Authorization& auth, LockContext& lockCtx,
                                           const std::string& templateUri,
                                           AdditionalFilePaths& additionalFileLocalPaths) override;

    std::size_t
    uploadLocalFileToStorageAsync(const Authorization& auth, LockContext& lockCtx,
                                  const std::string& saveAsPath, const std::string& saveAsFilename,
                                  bool isRename, const Attributes&,
                                  const std::shared_ptr<SocketPoll>& socketPoll,
                                  const AsyncUploadCallback& asyncUploadCallback) override;

    /// Total time taken for making WOPI calls during uploading.
    std::chrono::milliseconds getWopiSaveDuration() const { return _wopiSaveDuration; }

    virtual AsyncUpload queryLocalFileToStorageAsyncUploadState() override
    {
        const AsyncUpload::State state = _uploadHttpSession || _uploadQuestion
                                             ? AsyncUpload::State::Running
                                             : AsyncUpload::State::None;
        return AsyncUpload(state, UploadResult(UploadResult::Result::OK));
    }

    /// Asks the file plugin whether the user with auth may join the document, as storage has it.
    /// It does not wait: onAnswer gets the answer in the thread of poll, as long as the returned
    /// question lives. Returns nothing when coolwsd has no document as storage has it to ask about.
    [[nodiscard]] std::unique_ptr<FilePlugin::Question>
    askCanJoin(const Authorization& auth, const std::shared_ptr<SocketPoll>& poll,
               std::function<void(FilePlugin::Access)> onAnswer) const;

    /// The file name of the document in storage, the BaseFileName of CheckFileInfo.
    const std::string& getStorageFilename() const { return _storageFilename; }

    /// Tells the file plugin that the user with auth changed the security label inside the
    /// document. It does not wait: onAnswer gets the answer in the thread of poll, as long as the
    /// returned question lives. Returns nothing when the plugin does not take the change.
    [[nodiscard]] std::unique_ptr<FilePlugin::Question>
    tellLabelChanged(const Authorization& auth, const FilePlugin::SecurityLabelChange& change,
                     const std::shared_ptr<SocketPoll>& poll,
                     std::function<void(FilePlugin::Access)> onAnswer) const;

protected:
    struct WopiUploadDetails
    {
        const std::string filePathAnonym;
        const std::string uriAnonym;
        const std::string httpResponseReason;
        const std::size_t size;
        const http::StatusCode httpResponseCode;
        const bool isSaveAs;
        const bool isRename;
        /// Whether the response carried an X-WOPI-Lock header, which on a 409
        /// identifies the rejection as a lock mismatch rather than a change in
        /// storage. The lock token itself is of no use to us: we only ever hold
        /// one lock per document and we don't take over somebody else's.
        const bool hasWopiLockHeader;
        /// The host's Retry-After, when it asked us to come back later.
        const std::optional<std::chrono::seconds> retryAfter;
    };

    /// Handles the response from the server when uploading the document.
    UploadResult handleUploadToStorageResponse(const WopiUploadDetails& details,
                                               std::string responseString);

private:
    /// Download the document from the given URI, connecting only to the addresses the WOPI host
    /// list allows. Does not add authorization tokens or any other logic.
    std::string downloadDocument(const Poco::URI& uriObject, const std::string& uriAnonym,
                                 const Authorization& auth, unsigned redirectLimit);

    /// The document as storage has it, which the file plugin gets on the way out: the download
    /// before the plugin passed it, and later what the plugin made for the last upload. Empty
    /// before there is one.
    std::string getOriginalFilePath() const
    {
        return _pluginDir ? _pluginDir->_file + "/original" : std::string();
    }

    /// Moves path to getOriginalFilePath(), outside the kit's jail: the original decides how the
    /// plugin makes the upload, e.g. with which classification, so the kit must not change it.
    /// Returns false when it cannot.
    bool keepOriginal(const std::string& path);

    /// A directory of the file plugin's own, outside the kit's jail, removed with the storage.
    /// Empty when it cannot be made.
    std::string getPluginDirectory();

    /// Passes file through the file plugin, and sends what it makes to storage.
    std::size_t uploadThroughFilePlugin(const Authorization& auth, LockContext& lockCtx,
                                        const std::string& filePath,
                                        const std::shared_ptr<http::InputFile>& file,
                                        const std::string& saveAsFilename, bool isSaveAs,
                                        bool isRename, const Attributes& attribs,
                                        const std::shared_ptr<SocketPoll>& socketPoll,
                                        const AsyncUploadCallback& asyncUploadCallback,
                                        std::shared_ptr<ProfileZone> profileZone);

    /// Sends file to storage: the document at filePath, as opened in the jail, or what the file
    /// plugin made of it, which is then at pluginOutput, outside the jail.
    std::size_t sendUpload(const Authorization& auth, LockContext& lockCtx,
                           const std::string& filePath,
                           const std::shared_ptr<http::InputFile>& file,
                           const std::string& pluginOutput,
                           const std::string& saveAsFilename, bool isSaveAs, bool isRename,
                           const Attributes& attribs,
                           const std::shared_ptr<SocketPoll>& socketPoll,
                           const AsyncUploadCallback& asyncUploadCallback,
                           std::shared_ptr<ProfileZone> profileZone);

    /// Passes the document at getRootFilePath(), downloaded from uriAnonym, through the file
    /// plugin, and keeps the certificate of the host it came from, for the kit.
    /// Returns the jailed path of the document.
    std::string finishDownload(const std::string& uriAnonym, const Authorization& auth,
                               const std::string& wopiCert, const std::string& subjectHash);

    /// Create the HTTP request for a WOPI Lock/Unlock operation.
    http::Request createLockRequest(const Poco::URI& uriObject, const Authorization& auth,
                                    LockContext& lockCtx, LockState lock,
                                    const Attributes& attribs);

    /// Set a WOPI header with both COOL and legacy LOOL prefixes.
    void setWopiHeader(http::Request& httpRequest, const std::string& suffix,
                       const std::string& value);

    /// Returns the URI with the path and the authorization anonymized, optionally appending a
    /// suffix to the path.
    std::string getAnonymizedUri(const std::string& pathSuffix = std::string()) const
    {
        Poco::URI uriAnonym(getUri());
        uriAnonym.setPath(Anonymizer::anonymizeUrl(uriAnonym.getPath()) + pathSuffix);
        uriAnonym.setRawQuery(Anonymizer::hideAuthorization(uriAnonym.getRawQuery()));
        return uriAnonym.toString();
    }

private:
    /// Opens for reading the file to upload, saveAsPath for a save-as or else the jailed file
    /// being uploaded, or with a thumbnailSize the thumbnail of that size beside it. Returns the
    /// file descriptor, or -1.
    int openFileToUpload(const std::string& saveAsPath, bool isSaveAs,
                         const std::string& thumbnailSize) const;

    /// A URL provided by the WOPI host to use for GetFile.
    std::string _fileUrl;

    /// The file name of the document in storage, the BaseFileName of CheckFileInfo. The file
    /// plugin may give the document another name, which is the one in getFileInfo().
    std::string _storageFilename;

    // Time spend in saving the file from storage
    std::chrono::milliseconds _wopiSaveDuration;

    /// The http::Session used for uploading asynchronously.
    std::shared_ptr<http::Session> _uploadHttpSession;

    /// The file plugin while it makes what an upload sends.
    std::unique_ptr<FilePlugin::Question> _uploadQuestion;

    /// The directory of getPluginDirectory().
    std::shared_ptr<FileUtil::OwnedFile> _pluginDir;

    /// The http::Session used for locking asynchronously.
    std::shared_ptr<http::Session> _lockHttpSession;

    /// Filename converter to UTF-7.
    Util::CharacterConverter _utf7Converter;

    /// Whether or not this is a legacy server.
    const bool _legacyServer;
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
