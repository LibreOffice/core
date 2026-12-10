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

// Storage abstraction.

#pragma once

#include <common/Authorization.hpp>
#include <common/Common.hpp>
#include <common/ConfigUtil.hpp>
#include <common/Log.hpp>
#include <common/Util.hpp>
#include <common/Uri.hpp>
#include <wsd/COOLWSD.hpp>

#include <Poco/Path.h>
#include <Poco/URI.h>

#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

class LockContext;

/// The name of the person using an app, set by the app's shell. Null in the server.
extern const char* user_name;

/// Base class of all Storage abstractions.
class StorageBase
{
public:
    /// Represents basic file's attributes.
    /// Used for local and network files.
    class FileInfo
    {
    public:
        FileInfo(std::size_t size, std::string filename, std::string ownerId,
                 std::string modifiedTime)
            : _size(size)
            , _filename(std::move(filename))
            , _ownerId(std::move(ownerId))
            , _modifiedTime(std::move(modifiedTime))
        {
        }

        FileInfo(const FileInfo& fileInfo)
            : _size(fileInfo._size)
            , _filename(fileInfo._filename)
            , _ownerId(fileInfo._ownerId)
            , _modifiedTime(fileInfo._modifiedTime)
        {
        }

        FileInfo& operator=(const FileInfo& rhs)
        {
            if (this != &rhs)
            {
                _filename = rhs._filename;
                _ownerId = rhs._ownerId;
                _modifiedTime = rhs._modifiedTime;
            }

            return *this;
        }

        bool isValid() const
        {
            // 0-byte files are valid; LO will open them as new docs.
            return !_filename.empty();
        }

        std::size_t getSize() const { return _size; }

        const std::string& getFilename() const { return _filename; }

        const std::string& getOwnerId() const { return _ownerId; }

        /// Set the last modified time as reported to the WOPI host.
        void setLastModifiedServerTimeString(const std::string& modifiedTime)
        {
            _modifiedTime = modifiedTime;
        }

        /// Get the last modified time as reported by the WOPI host, empty if unsafe to rely on
        const std::string& getLastModifiedServerTimeString() const { return _modifiedTime; }

        /// Sometimes an up-load fails, leaving our timestamp in an unknown state
        bool isLastModifiedTimeSafe() const { return !_modifiedTime.empty(); }

        /// Set last modified time as unsafe
        void setLastModifiedTimeUnSafe() { _modifiedTime.clear(); }

        virtual void dumpState(std::ostream& os, const std::string& indent = "\n  ") const
        {
            os << indent << "filename: [" << _filename << ']';
            os << indent << "size: " << _size;
            os << indent << "ownerId: [" << _ownerId << ']';
            os << indent << "modifiedTime: [" << _modifiedTime << ']';
        }

    private:
        std::size_t _size;
        std::string _filename;
        std::string _ownerId;
        std::string _modifiedTime; ///< Opaque modified timestamp as received from the server.
    };

    /// Represents attributes of interest to the storage.
    /// These are typically set in the PUT headers.
    /// They include flags to indicate auto-save, exit-save,
    /// forced-uploading, and whether or not the document
    /// had been modified, amongst others.
    /// The reason for this class is to avoid clobbering
    /// these attributes when uploading fails--or indeed
    /// racing with uploading.
    class Attributes
    {
    public:
        Attributes()
            : _forced(false)
            , _isUserModified(false)
            , _isAutosave(false)
            , _isExitSave(false)
        {}

        /// Reset the attributes to clear them after using them.
        void reset()
        {
            _forced = false;
            _isUserModified = false;
            _isAutosave = false;
            _isExitSave = false;
            _extendedData.clear();
        }

        void merge(const Attributes& lhs)
        {
            // Whichever is true.
            _forced = lhs._forced ? true : _forced;
            _isUserModified = lhs._isUserModified ? true : _isUserModified;
            _isAutosave = lhs._isAutosave ? true : _isAutosave;
            _isExitSave = lhs._isExitSave ? true : _isExitSave;

            // Clobber with the lhs, assuming it's newer.
            if (!lhs._extendedData.empty())
                _extendedData = lhs._extendedData;
        }

        /// Asks the storage object to force overwrite
        /// even if document turned out to be changed in storage.
        /// Used to resolve storage conflicts by clobbering.
        void setForced(bool forced = true) { _forced = forced; }
        bool isForced() const { return _forced; }

        /// To be able to set the WOPI extension header appropriately.
        void setUserModified(bool userModified) { _isUserModified = userModified; }
        bool isUserModified() const { return _isUserModified; }

        /// To be able to set the WOPI 'is autosave/is exitsave?' headers appropriately.
        void setIsAutosave(bool newIsAutosave) { _isAutosave = newIsAutosave; }
        bool isAutosave() const { return _isAutosave; }

        /// Set only when saving on exit.
        void setIsExitSave(bool exitSave) { _isExitSave = exitSave; }
        bool isExitSave() const { return _isExitSave; }

        /// Misc extended data.
        void setExtendedData(const std::string& extendedData) { _extendedData = extendedData; }
        const std::string& getExtendedData() const { return _extendedData; }

        /// Dump the internals of this instance.
        void dumpState(std::ostream& os, const std::string& indent = "\n  ") const
        {
            os << indent << "StorageBase::Attributes:";
            os << indent << "forced: " << isForced();
            os << indent << "user-modified: " << isUserModified();
            os << indent << "auto-save: " << isAutosave();
            os << indent << "exit-save: " << isExitSave();
            os << indent << "extended-data: " << getExtendedData();
        }

    private:
        /// The client-provided saving extended data to send to the WOPI host.
        std::string _extendedData;
        /// Whether or not we want to force uploading.
        bool _forced;
        /// The document has been modified by the user.
        bool _isUserModified;
        /// This save operation is an autosave.
        bool _isAutosave;
        /// Saving on exit (when the document is cleaned up from memory)
        bool _isExitSave;
    };

    /// Represents the upload request result, with a Result code
    /// and a reason message (typically for errors).
    /// Note: the reason message may be displayed to the clients.
    class UploadResult final
    {
    public:
        STATE_ENUM(Result,
                   OK = 0, ///< Uploaded successfully
                   DISKFULL, ///< Unused.
                   TOO_LARGE, ///< 413
                   UNAUTHORIZED, ///< 401, 403, 404
                   DOC_CHANGED, /**< Document changed in storage */
                   CONFLICT, ///< 409
                   PRECONDITION, ///< 428, the host refused the file; the reason is its message
                   FILE_PLUGIN_REFUSED, ///< The file plugin refused the user, so nothing was sent
                   FAILED);

        explicit UploadResult(Result result)
            : _result(result)
        {
        }

        UploadResult(Result result, std::string reason)
            : _reason(std::move(reason))
            , _result(result)
        {
        }

        void setResult(Result result) { _result = result; }

        Result getResult() const { return _result; }

        void setSaveAsResult(const std::string& name, const std::string& url)
        {
            _saveAsName = name;
            _saveAsUrl = url;
        }

        const std::string& getSaveAsName() const { return _saveAsName; }

        const std::string& getSaveAsUrl() const { return _saveAsUrl; }

        void setReason(const std::string& msg) { _reason = msg; }

        const std::string& getReason() const { return _reason; }

        /// Records that we know the host did not write the file: it answered
        /// with an error, or we never managed to send the request. Left false
        /// when we cannot tell, as when the request times out in flight and the
        /// host may have written the file before we gave up on it.
        void setDefiniteFailure(bool definite) { _definiteFailure = definite; }

        bool isDefiniteFailure() const { return _definiteFailure; }

        /// The HTTP status that the host answered the upload with, 0 when there was no answer.
        void setHttpStatus(int status) { _httpStatus = status; }

        int getHttpStatus() const { return _httpStatus; }

        /// Records how long the host asked us to wait before coming back, when
        /// it said so in Retry-After. Empty when it didn't, leaving the caller
        /// to fall back on its own pacing.
        void setRetryAfter(std::optional<std::chrono::seconds> retryAfter)
        {
            _retryAfter = retryAfter;
        }

        std::optional<std::chrono::seconds> getRetryAfter() const { return _retryAfter; }

        /// The SHA-256, in base64, of what a file plugin made of the document, which the upload
        /// sent instead. Empty without a file plugin.
        void setFilePluginOutputHash(std::string hash) { _filePluginOutputHash = std::move(hash); }

        const std::string& getFilePluginOutputHash() const { return _filePluginOutputHash; }

        /// The size of what a file plugin made of the document, which the upload sent instead.
        /// Unset without a file plugin.
        void setFilePluginOutputSize(std::size_t size) { _filePluginOutputSize = size; }

        std::optional<std::size_t> getFilePluginOutputSize() const { return _filePluginOutputSize; }

    private:
        std::string _saveAsName;
        std::string _saveAsUrl;
        std::string _reason;
        Result _result;
        /// How long the host asked us to wait, if it asked at all.
        std::optional<std::chrono::seconds> _retryAfter;
        /// Whether we know for certain that the upload did not reach storage.
        bool _definiteFailure = false;
        int _httpStatus = 0;
        std::string _filePluginOutputHash;
        std::optional<std::size_t> _filePluginOutputSize;
    };

    /// The state of an asynchronous request.
    template <typename TResult> class AsyncRequest final
    {
    public:
        STATE_ENUM(
            State,
            None, ///< No async upload in progress or isn't supported.
            Running, ///< An async upload request is in progress.
            Error, ///< Failed to make an async upload request or timed out, no TResult.
            Complete ///< The last async upload request completed (regardless of the server's response).
        );

        AsyncRequest(State state, TResult result)
            : _result(std::move(result))
            , _state(state)
        {
        }

        /// Returns the state of the async upload.
        State state() const { return _state; }

        /// Returns the result of the async upload.
        const TResult& result() const { return _result; }

    private:
        TResult _result;
        State _state;
    };

    /// The state of an asynchronous Upload request.
    using AsyncUpload = AsyncRequest<UploadResult>;

    STATE_ENUM(LockState,
               LOCK, ///< Lock the document.
               UNLOCK, ///< Unlock the document .
    );

    /// Represents the Lock request result, with a Result code
    /// and a reason message (typically for errors).
    /// Note: the reason message may be displayed to the clients.
    class LockUpdateResult final
    {
    public:
        STATE_ENUM(Status,
                   UNSUPPORTED, ///< Locking is not supported on this host.
                   OK, ///< Succeeded to either lock or unlock (see LockContext).
                   UNAUTHORIZED, ///< 401, 403, 404.
                   TRANSIENT, ///< 429, 500, 502, 503, 504: ask again shortly.
                   FAILED ///< Other failures.
        );

        /// Construct a LockUpdateResult without a failure reason.
        LockUpdateResult(Status status, LockState requestedLockState)
            : LockUpdateResult(status, requestedLockState, /*reason=*/std::string())
        {
        }

        /// Construct a LockUpdateResult with a failure reason.
        LockUpdateResult(Status status, LockState requestedLockState, std::string reason)
            : _reason(std::move(reason))
            , _status(status)
            , _requestedLockState(requestedLockState)
        {
        }

        void setState(Status status) { _status = status; }

        Status getStatus() const { return _status; }

        void setReason(const std::string& msg) { _reason = msg; }

        const std::string& getReason() const { return _reason; }

        LockState requestedLockState() const { return _requestedLockState; }

        /// Records how long the host asked us to wait before trying again, when
        /// it said so in Retry-After. Empty when it didn't.
        void setRetryAfter(std::optional<std::chrono::seconds> retryAfter)
        {
            _retryAfter = retryAfter;
        }

        std::optional<std::chrono::seconds> getRetryAfter() const { return _retryAfter; }

    private:
        std::string _reason;
        std::optional<std::chrono::seconds> _retryAfter;
        Status _status;
        LockState _requestedLockState;
    };

    /// The state of an asynchronous lock request.
    using AsyncLockUpdate = AsyncRequest<LockUpdateResult>;

    enum class COOLStatusCode : std::uint16_t
    {
        DOC_CHANGED = 1010 // Document changed externally in storage
    };

    /// localStorePath the absolute root path of the chroot.
    /// jailPath the path within the jail that the child uses for documents.
    StorageBase(const Poco::URI& uri, const std::string& localStorePath,
                const std::string& jailPath,
                const AdditionalFilePocoUris& additionalFileUrisPublic = {})
        : _fileInfo(/*size=*/0, /*filename=*/std::string(), /*ownerId=*/"cool",
                    /*modifiedTime=*/std::string())
        , _localStorePath(localStorePath)
        , _jailPath(jailPath)
        , _isDownloaded(false)
    {
        setUri(uri);
        setAdditionalFileUris(additionalFileUrisPublic);
        LOG_DBG("Storage ctor: " << Anonymizer::anonymizeUrl(_uri.toString()));
    }

    virtual ~StorageBase() { LOG_TRC("~StorageBase " << _uri.toString()); }

    const Poco::URI& getUri() const { return _uri; }

    const AdditionalFilePocoUris& getAdditionalFileUris() const { return _additionalFileUris; }

    const std::string& getJailPath() const { return _jailPath; }

    /// Returns the root path of the jail directory of user presets.
    std::string getJailPresetsPath() const;

    /// Returns the root path to the jailed file.
    const std::string& getRootFilePath() const { return _jailedFilePath; }

    /// Returns the root path to the jailed file to be uploaded.
    std::string getRootFilePathToUpload() const { return _jailedFilePath + TO_UPLOAD_SUFFIX; }

    /// Returns the root path to the jailed file being uploaded.
    std::string getRootFilePathUploading() const
    {
        return _jailedFilePath + TO_UPLOAD_SUFFIX + UPLOADING_SUFFIX;
    }

    /// Set the root path of the jailed file, only for use in cases where we actually have converted
    /// it to another format, in the same directory
    void setRootFilePath(const std::string& newPath)
    {
        // Could assert here that it is in the same directory?
        _jailedFilePath = newPath;
    }

    const std::string& getRootFilePathAnonym() const { return _jailedFilePathAnonym; }

    void setRootFilePathAnonym(const std::string& newPath)
    {
        _jailedFilePathAnonym = newPath;
    }

    void setDownloaded(bool loaded) { _isDownloaded = loaded; }

    bool isDownloaded() const { return _isDownloaded; }

    void setFileInfo(const FileInfo& fileInfo) { _fileInfo = fileInfo; }

    /// Returns the basic information about the file.
    const FileInfo& getFileInfo() const { return _fileInfo; }

    const std::string& getLastModifiedTime() const
    {
        return _fileInfo.getLastModifiedServerTimeString();
    }
    void setLastModifiedTime(const std::string& modifiedTime)
    {
        _fileInfo.setLastModifiedServerTimeString(modifiedTime);
    }
    bool isLastModifiedTimeSafe() const { return _fileInfo.isLastModifiedTimeSafe(); }
    void setLastModifiedTimeUnSafe() { _fileInfo.setLastModifiedTimeUnSafe(); }

    std::string getFileExtension() const { return Poco::Path(_fileInfo.getFilename()).getExtension(); }

    /// Update the locking state (check-in/out) of the associated file synchronously.
    /// @timeout overrides the default connection timeout; zero to use it.
    /// @poller, when given, is what the wait polls on, so that the caller's own
    /// sockets keep being served while the request is outstanding. Must belong
    /// to the calling thread. A private poll is used when it is null, which
    /// leaves every other socket unattended until the request returns.
    virtual LockUpdateResult updateLockState(const Authorization& auth, LockContext& lockCtx,
                                             LockState lock, const Attributes& attribs,
                                             std::chrono::seconds timeout,
                                             SocketPoll* poller) = 0;

    /// The asynchronous upload completion callback function.
    using AsyncLockStateCallback = std::function<void(const AsyncLockUpdate&)>;

    /// Update the locking state (check-in/out) of the associated file asynchronously.
    virtual void updateLockStateAsync(const Authorization& auth, LockContext& lockCtx,
                                      LockState lock, const Attributes& attribs,
                                      const std::shared_ptr<SocketPoll>& socketPoll,
                                      const AsyncLockStateCallback& asyncLockStateCallback) = 0;

    /// Returns a local file path for the given URI.
    /// If necessary copies the file locally first.
    virtual std::string downloadStorageFileToLocal(const Authorization& auth, LockContext& lockCtx,
                                                   const std::string& templateUri,
                                                   AdditionalFilePaths& additionalFileLocalPaths) = 0;

    /// The asynchronous upload completion callback function.
    using AsyncUploadCallback = std::function<void(const AsyncUpload&)>;

    /// Writes the contents of the file back to the source asynchronously, if possible.
    /// @param saveAsPath When the operation was saveAs, this is the path to the file that was saved.
    /// @param asyncUploadCallback Used to communicate the result back to the caller.
    /// @returns The size of the document.
    virtual std::size_t
    uploadLocalFileToStorageAsync(const Authorization& auth, LockContext& lockCtx,
                                  const std::string& saveAsPath, const std::string& saveAsFilename,
                                  bool isRename, const Attributes&,
                                  const std::shared_ptr<SocketPoll>&,
                                  const AsyncUploadCallback& asyncUploadCallback) = 0;

    /// Get the progress state of an asynchronous LocalFileToStorage upload.
    virtual AsyncUpload queryLocalFileToStorageAsyncUploadState()
    {
        // Unsupported.
        return AsyncUpload(AsyncUpload::State::None, UploadResult(UploadResult::Result::OK));
    }

    /// Cancels an active asynchronous LocalFileToStorage upload.
    virtual void cancelLocalFileToStorageAsyncUpload()
    {
        // By default, nothing to do.
    }

    /// Must be called at startup to configure.
    static void initialize();

#if defined __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wembedded-directive"
#endif
    STATE_ENUM(StorageType,
               Unsupported, ///< An unsupported type.
               Unauthorized, ///< The host is not allowed by the admin.
               Conversion, ///< Document conversion works like File-System internally.
#if ENABLE_LOCAL_FILESYSTEM
               FileSystem, ///< File-System storage. Only for testing.
#endif
#if !MOBILEAPP
               Wopi ///< WOPI-like storage.
#endif
    );
#if defined __clang__
#pragma clang diagnostic pop
#endif

    /// Validates the given URI.
    [[nodiscard]] static StorageType validate(const Poco::URI& uri, bool takeOwnership);

    /// Storage object creation factory.
    /// @takeOwnership is for local files that are temporary,
    /// such as convert-to requests.
    static std::unique_ptr<StorageBase> create(const Poco::URI& uri, const std::string& jailRoot,
                                               const std::string& jailPath, bool takeOwnership,
                                               const AdditionalFilePocoUris& additionalFileUrisPublic);

    virtual void dumpState(std::ostream& os, const std::string& indent = "\n  ") const
    {
        const auto now = std::chrono::steady_clock::now();

        os << indent << "StorageBase:";
        os << indent << "uri: " << _uri.toString();
        os << indent << "isDownloaded: " << _isDownloaded;
        os << indent << "localStorePath: " << _localStorePath;
        os << indent << "jailPath: " << _jailPath;
        os << indent << "jailedFilePath: " << _jailedFilePath;
        os << indent << "jailedFilePathAnonym: " << _jailedFilePathAnonym;

        const auto st = FileUtil::Stat(getRootFilePathUploading());
        os << indent << "rootFilePathUploading: [" << getRootFilePathUploading() << "], "
           << (st.exists() ? Util::getTimeForLog(now, st.modifiedTimepoint()) : "<missing>");

        os << indent << "fileInfo: ";
        _fileInfo.dumpState(os, indent + "  ");
    }

protected:

    /// Sanitize a URI by removing authorization tokens.
    static void sanitizeUri(Poco::URI& uri)
    {
        static constexpr std::string_view access_token("access_token");

        Poco::URI::QueryParameters queryParams = uri.getQueryParameters();
        for (auto& param : queryParams)
        {
            // Sanitize more params as needed.
            if (param.first == access_token)
            {
                // If access_token exists, clear it. But don't add it if not provided.
                param.second.clear();
                uri.setQueryParameters(queryParams);
                break;
            }
        }
    }

    /// Saves new URI when resource was moved
    void setUri(const Poco::URI& uri)
    {
        _uri = uri;
        sanitizeUri(_uri);
    }

    void setAdditionalFileUris(const AdditionalFilePocoUris& additionalFileUris)
    {
        _additionalFileUris = additionalFileUris;
        for (auto& uri : _additionalFileUris)
        {
            sanitizeUri(uri.second);
        }
    }

    /// Returns the root path of the jail directory of docs.
    std::string getLocalRootPath() const;

#if !MOBILEAPP
    /// Opens for reading the jailed file being uploaded, or with a thumbnailSize the thumbnail of
    /// that size beside it, reached from the jail's root through no link. Returns the file
    /// descriptor, or -1.
    int openFileUploading(const std::string& thumbnailSize) const;

    /// Opens for reading the regular file at localPath, a local path to a file in the jail,
    /// reached from the jail's root through no link. Returns the file descriptor, or -1.
    int openLocalFileInJail(const std::string& localPath) const;
#endif

private:
    Poco::URI _uri;
    AdditionalFilePocoUris _additionalFileUris;
    FileInfo _fileInfo;
    const std::string _localStorePath;
    const std::string _jailPath;
    std::string _jailedFilePath;
    std::string _jailedFilePathAnonym;
    bool _isDownloaded;

#if ENABLE_LOCAL_FILESYSTEM
    static bool FilesystemEnabled;
#endif
};

/// Trivial implementation of local storage that does not need do anything.
/// Used by both the FileSystem storage and for document conversion.
class LocalStorage final : public StorageBase
{
public:
    LocalStorage(const Poco::URI& uri, const std::string& localStorePath,
                 const std::string& jailPath, bool isTemporaryFile,
                 const AdditionalFilePocoUris& additionalFileUrisPublic = {})
        : StorageBase(uri, localStorePath, jailPath, additionalFileUrisPublic)
        , _isTemporaryFile(isTemporaryFile)
        , _isCopy(false)
    {
        LOG_INF("LocalStorage ctor with localStorePath: ["
                << localStorePath << "], jailPath: [" << jailPath << "], uri: ["
                << Anonymizer::anonymizeUrl(uri.toString()) << "].");
    }

    class LocalFileInfo
    {
    public:
        LocalFileInfo(const std::string& userId,
                      const std::string& username,
                      bool userCanWrite)
            : _userId(userId),
              _username(username),
              _userCanWrite(userCanWrite)
        {
        }

        const std::string& getUserId() const { return _userId; }
        const std::string& getUsername() const { return _username; }
        /// Whether the file can be written, see getLocalFileInfo.
        bool getUserCanWrite() const { return _userCanWrite; }

    private:
        std::string _userId;
        std::string _username;
        bool _userCanWrite;
    };

    /// Returns the URI specific file data
    /// Also stores the basic file information which can then be
    /// obtained using getFileInfo method
    std::unique_ptr<LocalFileInfo> getLocalFileInfo();

    LockUpdateResult updateLockState(const Authorization&, LockContext&,
                                     StorageBase::LockState requestedLockState, const Attributes&,
                                     std::chrono::seconds, SocketPoll*) override
    {
        return LockUpdateResult(LockUpdateResult::Status::OK, requestedLockState);
    }

    void updateLockStateAsync(const Authorization&, LockContext&, LockState requestedLockState,
                              const Attributes&, const std::shared_ptr<SocketPoll>&,
                              const AsyncLockStateCallback& asyncLockStateCallback) override
    {
        if (asyncLockStateCallback)
        {
            asyncLockStateCallback(AsyncLockUpdate(
                AsyncLockUpdate::State::Complete,
                LockUpdateResult(LockUpdateResult::Status::OK, requestedLockState)));
        }
    }

    std::string downloadStorageFileToLocal(const Authorization& auth, LockContext& lockCtx,
                                           const std::string& templateUri,
                                           AdditionalFilePaths& additionalFileLocalPaths) override;

    std::size_t
    uploadLocalFileToStorageAsync(const Authorization& auth, LockContext& lockCtx,
                                  const std::string& saveAsPath, const std::string& saveAsFilename,
                                  bool isRename, const Attributes&,
                                  const std::shared_ptr<SocketPoll>&,
                                  const AsyncUploadCallback& asyncUploadCallback) override;

    void dumpState(std::ostream& os, const std::string& indent = "\n  ") const override
    {
        StorageBase::dumpState(os, indent);
        os << indent << "userCanWrite: "
           << (_userCanWrite.has_value() ? (*_userCanWrite ? "true" : "false") : "not asked yet");
    }

private:
    /// The local path of the file that the URI of this storage names.
    std::string localFilePath() const;

    /// True if we the source file a temporary that we own.
    /// Typically for convert-to requests.
    [[maybe_unused]] const bool _isTemporaryFile;
    /// True if the jailed file is not linked but copied.
    bool _isCopy;
    /// Whether the desktop apps can write the file, as found for the first session. Empty until
    /// then, and always empty in the other builds.
    std::optional<bool> _userCanWrite;
    static std::atomic<unsigned> LastLocalStorageId;
};

/// Represents whether the underlying file is locked
/// and with what token.
class LockContext final
{
    const std::string _docKey;
    /// Name if we need it to use consistently for locking
    std::string _lockToken;
    /// Time of last successful lock (re-)acquisition
    std::chrono::steady_clock::time_point _lastLockTime;
    const std::chrono::seconds _refreshSeconds;
    /// Do we have support for locking for a storage.
    bool _supportsLocks;
    /// Do we own the (leased) lock currently
    StorageBase::LockState _lockState;
    /// Consecutive transient failures to refresh the lock we hold.
    std::size_t _transientFailures;
    /// Earliest time of the next refresh attempt. Set while riding out a
    /// transient failure, when waiting a whole refresh period would be far too
    /// long: the lease we hold expires long before that.
    std::chrono::steady_clock::time_point _retryNotBefore;

public:
    explicit LockContext(const std::string& docKey)
        : _docKey(docKey)
        , _refreshSeconds(ConfigUtil::getConfigValue<int>("storage.wopi.locking.refresh", 900))
        , _supportsLocks(false)
        , _lockState(StorageBase::LockState::UNLOCK)
        , _transientFailures(0)
    {
        LOG_DBG("Lock will refresh every " << _refreshSeconds);
    }

    /// Returns the refresh period.
    std::chrono::seconds refreshPeriod() const { return _refreshSeconds; }

    /// one-time setup for supporting locks & create token
    void initSupportsLocks();

    /// The lock token of a document, the same for every lock this coolwsd process takes on it.
    static std::string lockTokenFor(const std::string& docKey);

    /// Returns true if locks are supported.
    bool supportsLocks() const { return _supportsLocks; }

    /// Returns the lock token used identify our lock on the server.
    /// Meaningful only when supportsLocks is true.
    const std::string& lockToken() const { return _lockToken; }

    /// Returns true if locked.
    bool isLocked() const { return _lockState == StorageBase::LockState::LOCK; }

    /// Sets the new state and bumps the timer.
    void setState(StorageBase::LockState state)
    {
        _lockState = state;
        _transientFailures = 0;
        _retryNotBefore = std::chrono::steady_clock::time_point();
        bumpTimer();
    }

    /// wait another refresh cycle
    void bumpTimer() { _lastLockTime = std::chrono::steady_clock::now(); }

    /// Records a transient failure and asks for another attempt after @delay,
    /// rather than at the end of the refresh period. Returns how many
    /// consecutive transient failures we have now had.
    std::size_t deferRetry(std::chrono::seconds delay)
    {
        _retryNotBefore = std::chrono::steady_clock::now() + delay;
        return ++_transientFailures;
    }

    /// How many consecutive transient failures we have ridden out.
    std::size_t transientFailures() const { return _transientFailures; }

    /// When the next refresh is due, so the poll can wake for it rather than
    /// sleeping out its own timeout and rounding a short retry up to it.
    std::chrono::steady_clock::time_point nextRefresh() const
    {
        if (!_supportsLocks || !isLocked() || _refreshSeconds <= std::chrono::seconds::zero())
            return std::chrono::steady_clock::time_point();

        if (_retryNotBefore != std::chrono::steady_clock::time_point())
            return _retryNotBefore;

        return _lastLockTime + _refreshSeconds;
    }

    /// Forgets a deferred retry, so that refreshing goes back to its period.
    /// Must be called on every outcome that isn't a deferral: while a retry is
    /// pending, needsRefresh() answers from it alone and never consults the
    /// period again, so a deferral left behind by a failure we gave up on asks
    /// for a refresh on every pass of the poll for the life of the document.
    void clearRetry()
    {
        _retryNotBefore = std::chrono::steady_clock::time_point();
        _transientFailures = 0;
    }

    /// do we need to refresh our lock ?
    bool needsRefresh(std::chrono::steady_clock::time_point now) const;

    void dumpState(std::ostream& os) const;
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
