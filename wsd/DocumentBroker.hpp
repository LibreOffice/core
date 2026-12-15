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
 * Manages document lifecycle and coordinates client/kit communication.
 * Classes: DocumentBroker, ConvertToBroker
 */

#pragma once

#include <common/Authorization.hpp>
#include <common/Common.hpp>
#include <common/Log.hpp>
#include <common/Protocol.hpp>
#include <common/Rectangle.hpp>
#include <common/Session.hpp>
#include <common/SigUtil.hpp>
#include <common/ThreadRole.hpp>
#include <common/Util.hpp>
#include <net/Socket.hpp>
#include <wsd/FilePlugin.hpp>
#include <wsd/QuarantineUtil.hpp>
#include <wsd/RemoteLinks.hpp>
#include <wsd/ServerAuditUtil.hpp>
#include <wsd/SlideCache.hpp>
#include <wsd/Storage.hpp>
#include <wsd/TileDesc.hpp>

#if !MOBILEAPP
#include <wsd/wopi/WopiStorage.hpp>
#else // MOBILEAPP
#include <common/MobileApp.hpp>
#endif // MOBILEAPP

#include <algorithm>
#include <atomic>
#include <chrono>
#include <deque>
#include <cstddef>
#include <map>
#include <set>
#include <memory>
#include <sstream>
#include <string>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

#include <Poco/JSON/Object.h>
#include <Poco/SharedPtr.h>
#include <Poco/URI.h>

// Forwards.
class Admin;
class PrisonerRequestDispatcher;
class CheckFileInfo;
class WebSocketHandler;
class DocumentBroker;
namespace http
{
class Session;
}
class LoadCommand;
struct LocalEditors;
class LockContext;
class PresetsInstallTask;
class TileCache;
class PreviewSession;
class Message;
class SlideLayerCacheMap;
namespace FileUtil
{
struct OwnedFile;
}

namespace Poco {
    namespace JSON {
        class Object;
    };
};


class UrpHandler : public SimpleSocketHandler
{
public:
    UrpHandler(ChildProcess* process) : _childProcess(process)
    {
    }

private:
    void onConnect(const std::shared_ptr<StreamSocket>& socket) override
    {
        _socket = socket;
        setLogContext(socket->getFD());
    }
    void handleIncomingMessage(SocketDisposition& /*disposition*/) override;
    int getPollEvents(std::chrono::steady_clock::time_point /* now */,
                      int64_t & /* timeoutMaxMicroS */) override
    {
        return POLLIN;
    }
    void performWrites(std::size_t /*capacity*/) override {}

    void onDisconnect() override
    {
        LOG_TRC("UrpHandler disconnected");
        std::shared_ptr<StreamSocket> socket = _socket.lock();
        if (socket)
        {
            socket->asyncShutdown(); // Flag for shutdown for housekeeping in SocketPoll.
            socket->shutdownConnection(); // Immediately disconnect.
        }
    }

private:
    // The socket that owns us (we can't own it).
    std::weak_ptr<StreamSocket> _socket;
    ChildProcess* _childProcess;
};

class RequestDetails;
class ClientSession;

/// True if a registrymodifications.xcu <item>'s oor:path is at or below one
/// of the officecfg roots COOL round-trips.
bool isAllowedXcuPath(const std::string& path);

/// Filters a registrymodifications.xcu down to the allowed oor:path subset,
/// writing the kept items to a temp file and returning its path. Returns ""
/// when nothing allowed remains or on parse/write failure.
std::string scrubXcuForUpload(const std::string& rawPath);

/// DocumentBroker is responsible for setting up a document in jail and brokering loading it from
/// Storage and saving it back.

/// Contains URI, physical path, etc.

/// There is one DocumentBroker object in the WSD process for each document that is open (in 1..n sessions).

/// The Document State:
///
/// The Document lifecycle is managed through
/// the DocumentState class, which encapsulates
/// the different stages of the Document's
/// main-sequence events:
///
/// To disambiguate between Storage and Core, we
/// use 'Download' for Reading from the Storage,
/// and 'Load' for Loading a document in Core.
/// Similarly, we 'Upload' to Storage after we
/// 'Save' the document in Core.
///
/// None: the Document doesn't exist, pending downloading.
/// Downloading: the Document is being downloaded from Storage.
/// Loading: the Document is being loaded into Core.
/// Live: Steady-state; the document is available (see below).
/// Destroying: End-of-life, marked to save/upload and destroy.
/// Destroyed: Unloading complete, destruction of class pending.
///

/// The Document Data State:
///
/// There are three locations to track:
/// 1) the Storage (wopi host)
/// 2) the Local file on disk (in jail)
/// 3) in memory (in Core).
///
/// We download the document from Storage to disk, then
/// we load it in memory (Core). From then on, we track the
/// state after modification (in memory), saving (to disk),
/// and uploading (to Storage).
///
/// Download: Storage -> Local
///     Load: Local -> Core
///     Save: Core -> Local
///   Upload: Local -> Storage
///
/// This is the state matrix during the key operations:
/// |-------------------------------------------|
/// | State       | Storage | Local   | Core    |
/// |-------------|---------|---------|---------|
/// | Downloading | Reading | Writing | Idle    |
/// | Loading     | Idle    | Reading | Writing |
/// | Saving      | Idle    | Writing | Reading |
/// | Uploading   | Writing | Reading | Idle    |
/// |-------------------------------------------|
///
/// Downloading is done synchronously, for now, but
/// is provisioned for async in the state machine.
/// Similarly, we could download asynchronously,
/// but there is little to gain by doing that,
/// since nothing much can happen without, or
/// before, loading a document.
///
/// The decision for Saving and Uploading are separate.
/// Without the user's intervention, we auto-save
/// when the user has been idle for some configurable
/// time, or when a certain configurable minimum time
/// has elapsed since the last save (regardless of user
/// activity). Once we get the save result from Core
/// (and ideally with success), we upload the document
/// immediately. Previously, this was a synchronous
/// process, which is now being reworked into an async.
///
/// The user can invoke both Save and Upload operations
/// however, and in more than one way.
/// Saving can of course be done by simply invoking the
/// command, which also uploads.
/// Forced Uploading has a narrower use-case: when the
/// Storage has a newer version of the document,
/// uploading fails with 'document conflict' error, which
/// the user can override by forcing uploading to Storage,
/// thereby overwriting the Storage version with the
/// current one.
/// Then there are the Save-As and Rename commands, which
/// only affect the document in Storage by invoking
/// the upload functionality with special headers.
///
/// When either of these operations fails, the next
/// opportunity to review potential actions is during
/// the next poll cycle.
/// To separate these two operations in code and in time,
/// we need to track the document version in each of
/// Core and Storage. That is, when the document is saved
/// a newer 'version number' is assigned, so that it would
/// be different from the 'version number' of the document
/// in Storage. The easiest way to achieve this is by
/// using the modified time on the file on disk. While
/// this has certain limitations, in practice it's a
/// good solution. We expect each time Core saves the
/// Document to disk, the file's timestamp will change.
/// Each time we Upload a version of the Document to
/// Storage, we track the local file's timestamp that we
/// uploaded. We then need to Upload only when the last
/// Uploaded timestamp is different from that on disk.
/// Although it's technically possible for the system
/// clock to change, it's unlikely for the timestamp to
/// be identical to the last Uploaded one, down to the
/// millisecond.
///
/// This way, if, say, Uploading fails after
/// Saving, if the subsequent Save fails, we don't skip
/// Uploading, since the Storage would still be outdated.
/// Similarly, if after Saving we fail to Upload, a
/// subsequent Save might yield 'unmodified' result and
/// fail to Save a new copy of the document. This should
/// not skip Uploading, since the document on disk is
/// still newer than the one in Storage.
///
/// Notice that we cannot compare the timestamp of the
/// file on disk to the timestamp returned from Storage.
/// For one, the Storage might not even provide a
/// timestamp (or a valid one). But more importantly,
/// the timestamp on disk might not be comparable to
/// that in Storage (due to timezone and/or precision
/// differences).
///
/// Two new managers are provisioned to mind about these
/// two domains: SaveManager and StorageManager.
/// SaveManager is reponsible for tracking the operations
/// between Core and local disk, while StorageManager
/// for those between Storage and local disk.
/// In practice, each represents and tracks the state of
/// the Document in Core and Storage, respectively.
///

class DocumentBroker : public std::enable_shared_from_this<DocumentBroker>
{
    class DocumentBrokerPoll;

    void setupPriorities();

public:
    /// How to prioritize this document.
    enum class ChildType : bool {
        Interactive, Batch
    };

    DocumentBroker(ChildType type, const std::string& uri, const Poco::URI& uriPublic,
                   const std::string& docKey, const std::string& configId,
                   unsigned mobileAppDocId);

    /// CODA can substitute a subclass of DocumentBroker here.
    using BrokerFactory = std::function<std::shared_ptr<DocumentBroker>(
        ChildType type, const std::string& uri, const Poco::URI& uriPublic,
        const std::string& docKey, const std::string& configId, unsigned mobileAppDocId)>;

    /// Install the factory that builds brokers for documents.
    static void setBrokerFactory(BrokerFactory factory);

    /// Can also be used by derived classes through an installed factory
    static std::shared_ptr<DocumentBroker> create(ChildType type, const std::string& uri,
                                                  const Poco::URI& uriPublic,
                                                  const std::string& docKey,
                                                  const std::string& configId,
                                                  unsigned mobileAppDocId);

protected:
    /// Used by derived classes.
    DocumentBroker(ChildType type, const std::string& uri, const Poco::URI& uriPublic,
                   const std::string& docKey, const std::string& configId)
        : DocumentBroker(type, uri, uriPublic, docKey, configId, /*mobileAppDocId=*/0)
    {
    }

public:
    /// The app-side numeric identifier of this document in a mobile-style
    /// build; 0 in the server build.
    unsigned getMobileAppDocId() const { return _mobileAppDocId; }

    /// True while this document has no client sessions on purpose, because the app dropped
    /// its views and means to open one again later. False at all other times.
    bool isDetached() const { return _detached; }

    /// Read and written from the app's own thread as well as the polling thread.
    void setDetached(bool detached) { _detached = detached; }

    /// True once the document has loaded, even if it has been unloaded since. Safe to read from
    /// the app's own thread as well as the polling thread.
    bool isLoaded() const { return _docState.hadLoaded(); }

    /// Notes that the batch request of this broker was answered with its result.
    void setBatchSucceeded() { _batchSucceeded = true; }

    /// Where a view was looking when it went away. An empty part, a zoom of zero and an
    /// empty visible area each mean that value was never recorded.
    struct ViewPosition
    {
        /// The identifier of the part, as the protocol spells it.
        std::string part;
        int zoomPercent = 0;
        /// True when the view was in editing mode rather than viewing mode.
        bool editMode = false;
        /// The area the client had in view, in document twips.
        Util::Rectangle visibleArea;
        /// Where the text cursor was, in document twips.
        Util::Rectangle cursor;
        /// The two ends of the text selection, in document twips.
        Util::Rectangle selectionStart;
        Util::Rectangle selectionEnd;
        /// The cell the cursor was on, such as "D24". Empty in a document with no cells.
        std::string cellAddress;

        bool hasPart() const { return !part.empty(); }
        bool hasZoom() const { return zoomPercent > 0; }
        bool hasVisibleArea() const { return visibleArea.hasSurface(); }
        bool hasCursor() const { return cursor.isValid() && cursor.getHeight() > 0; }
        bool hasSelection() const
        {
            return selectionStart.isValid() && selectionEnd.isValid() &&
                   selectionStart.getHeight() > 0 && selectionEnd.getHeight() > 0;
        }
        bool hasCellAddress() const { return !cellAddress.empty(); }
    };

    /// What the last view of this document was looking at, kept for the view that opens
    /// next. Empty until a view departs from a document that is staying loaded.
    const ViewPosition& getLastViewPosition() const { return _lastViewPosition; }

    /// Keep where this session was looking, so the next view of the document opens there.
    /// A value the session never reported keeps what the session before it reported.
    void rememberViewPosition(const ClientSession& session);

#if APP_HAS_SETTINGS_STORE
    /// Reads the user's own configuration and asks this document's kit to apply it.
    /// Returns whether there was any. Runs on the polling thread.
    bool installUserPresets();
#endif

    virtual ~DocumentBroker();

    /// Called when removed from the DocBrokers list
    virtual void dispose() {}

    /// setup the transfer of a socket into this DocumentBroker poll.
    void setupTransfer(SocketDisposition &disposition,
                       SocketDisposition::MoveFunction transferFn);

    /// setup the transfer of a socket into this DocumentBroker poll.
    void setupTransfer(SocketPoll& from, const std::weak_ptr<StreamSocket>& socket,
                       SocketDisposition::MoveFunction transferFn) const;

    /// Flag for termination. Note that this doesn't save any unsaved changes in the document
    void stop(std::string_view reason);

    /// Hard removes a session, only for ClientSession.
    void finalRemoveSession(const std::shared_ptr<ClientSession>& session);

    /// Create new client session
    std::shared_ptr<ClientSession>
    createNewClientSession(const std::shared_ptr<ProtocolHandlerInterface>& ws,
                           const std::string& id, const Poco::URI& uriPublic, bool isReadOnly,
                           const RequestDetails& requestDetails);

    /// Find or create a new client session for the PHP proxy
    void handleProxyRequest(const std::string& id, const Poco::URI& uriPublic, bool isReadOnly,
                            const RequestDetails& requestDetails,
                            const std::shared_ptr<StreamSocket>& socket);

    void proxyOpenRequest(const std::shared_ptr<StreamSocket>& socket,
                          std::shared_ptr<ClientSession>& clientSession, const std::string& id,
                          const Poco::URI& uriPublic, bool isReadOnly,
                          const RequestDetails& requestDetails);

#if !MOBILEAPP
    /// Answers an HTTP request for the preview index of this document through the preview
    /// session opened for the given public URI, opening one when none is live. The URI
    /// carries the access token the storage accepted, and the file information is the
    /// storage's answer for it.
    void handlePreviewIndex(const std::shared_ptr<StreamSocket>& socket, const std::string& id,
                            const Poco::URI& uriPublic,
                            std::unique_ptr<WOPIFileInfo> wopiFileInfo);

    /// Answers an HTTP request for the picture of one slide through the preview session with
    /// the given tag. A tag no live session holds is answered as gone.
    void handlePreviewContent(const std::shared_ptr<StreamSocket>& socket,
                              const std::string& tag, const std::string& guid);
#endif

    /// Thread safe termination of this broker if it has a lingering thread
    void joinThread();

    /// Notify that the load has completed
    virtual void setLoaded();

    /// Save the loaded document of a Convert-To request in the requested format.
    virtual void saveConvertedDocument() {}

    /// Notify that the document has dialogs before load
    virtual void setInteractive(bool value);

    /// Called when a new view is loaded.
    void onViewLoaded(const std::shared_ptr<ClientSession>& session);

    /// The kit loaded the document from a hybrid PDF, a PDF that carries the ODF document it was
    /// exported from. The document is edited as that ODF document and saved as a hybrid PDF, so
    /// the view-only rule of the PDF extension does not hold for it.
    void onHybridPDFLoaded(const std::shared_ptr<ClientSession>& session);

    /// The kit loaded the document from a PDF that a save cannot write back as it was, such as one
    /// whose permissions deny changes or printing. The view becomes read-only, without comments.
    void onViewOnlyPDFLoaded(const std::shared_ptr<ClientSession>& session);

    /// If not yet locked, try to lock
    bool attemptLock(ClientSession& session, std::string& failReason);

#if !MOBILEAPP || defined QTAPP || defined MACOSAPP || defined _WIN32
    // Have the kit call the onStartup function of each extension of the document that has one:
    void startExtensions(std::shared_ptr<ClientSession> const & session);
#endif

    bool isDocumentChangedInStorage() const { return _documentChangedInStorage; }

    /// Called when document conflict is detected (i.e. it changed in storage).
    /// @param details optional un-translated technical fault analysis (differing
    /// timestamps and the storage response) shown in the conflict dialog.
    void handleDocumentConflict(std::string details = std::string());

    /// Invoked by the client to rename the document filename.
    /// Returns an error message in case of failure, otherwise an empty string.
    std::string handleRenameFileCommand(std::string sessionId, std::string newFilename);

    /// Server-side debug-overlay timing checkpoints; broadcast to all
    /// clients as "serverloadtimings:" once the first tile flows.
    Util::LoadTimings& loadTimings() { return _loadTimings; }
    void recordFirstTileSent();

    /// Get whether the next save operation is an autosave.
    bool isNextSaveAutosave() const;

    /// Returns true for the result of a save that a later save follows, and counts that result
    /// off. Returns false for the result of the last save sent. A replaced result always has a
    /// later save. The session of a skipped result gets the result of the last save.
    bool skipEarlierSaveResult(const std::string& sessionId, bool replaced);

    /// Sends the result of the last save to the sessions whose earlier save results were skipped,
    /// except the session given, which has the result already.
    void sendSaveResultToSkippedSessions(const std::string& message,
                                         const std::string& exceptSessionId);

    /// Handle the save response from Core and upload to storage as necessary.
    /// Also notifies clients of the result.
    void handleSaveResponse(const std::shared_ptr<ClientSession>& session,
                            const Poco::SharedPtr<Poco::JSON::Object>& json);

    /// Check if uploading is needed, and start uploading.
    /// The current state of uploading must be introspected separately.
    void checkAndUploadToStorage(const std::shared_ptr<ClientSession>& session, bool justSaved);

    /// Called when a session receives a fresh access token.
    /// If a save is pending retry after 401, retries the upload.
    void onTokenRefreshed(const std::shared_ptr<ClientSession>& session);

    /// Upload the document to Storage if it needs persisting.
    /// Results are logged and broadcast to users.
    void uploadToStorage(const std::shared_ptr<ClientSession>& session, bool force);

    /// Save the document, then upload the result to Storage whatever Storage holds.
    void saveAndForceUploadToStorage(const std::shared_ptr<ClientSession>& session);

    /// UploadAs the document to Storage, with a new name.
    /// @param uploadAsPath Absolute path to the jailed file.
    void uploadAsToStorage(const std::shared_ptr<ClientSession>& session,
                           const std::string& uploadAsPath, const std::string& uploadAsFilename,
                           bool isRename, bool isExport);

    /// Uploads the document right after loading from a template.
    /// Template-loading requires special handling because the
    /// document changes once loaded into a non-template format.
    void uploadAfterLoadingTemplate(const std::shared_ptr<ClientSession>& session);

    bool isModified() const { return _isModified; }
    void setModified(bool value);

    /// Save the document if the document is modified.
    /// @param force when true, will force saving if there
    /// has been any recent activity after the last save.
    /// @param dontSaveIfUnmodified when true, save will fail if the document is not modified.
    /// @param finalWrite this is our last write before exit, lets make it synchronous
    /// @return true if attempts to save or it also waits
    /// and receives save notification. Otherwise, false.
    bool autoSave(bool force, bool dontSaveIfUnmodified, bool finalWrite = false);

    /// True when a save that is allowed to background would do so.
    bool isBackgroundSaveWorking(bool canBackground) const;

    /// Saves the document and stops if there was nothing to autosave.
    void autoSaveAndStop(std::string_view reason);

    bool isAsyncUploading() const;

    const Poco::URI& getPublicUri() const { return _uriPublic; }
    const AdditionalFilePaths& getAdditionalFileUrisJailed() const { return _additionalFileUrisJailed; }
    const std::string& getJailId() const { return _jailId; }
    const std::string& getDocKey() const { return _docKey; }
    // id of wopi shared config
    const std::string& getConfigId() const { return _configId; }
    // The child root, under which the presets of the configurations are, or empty in the apps
    // (which have no presets):
    static std::string getPresetsChildRoot();
    const std::string& getFilename() const { return _filename; };
    TileCache& tileCache() { return *_tileCache; }
    bool hasTileCache() const { return _tileCache != nullptr; }
    bool isAlive() const;

    /// Are we running in either shutdown, or the polling thread.
    /// Asserts in the debug builds, otherwise just logs.
    void assertCorrectThread(LOG_CAPTURE_CALLER_DECLARATION) const ASSERTS_THREAD(_pollThread);

    /// Pretty print internal state to a stream.
    virtual void dumpState(std::ostream& os) NO_THREAD_CHECK;

    std::string getJailRoot() const;

    /// A new path to write a file at before moveToInsertFile puts it in this document's jail.
    std::string newStagingPath() const;

    /// Moves the file at localPath into the staging area of this document's jail as name.
    /// Returns false when it cannot, and then the file at localPath is left in place.
    bool moveToInsertFile(const std::string& localPath, const std::string& name) const;

    /// The local path of the existing file that the kit names by kitPath, or an empty string
    /// when there is no such file in this document's jail. An unjailed kit names real paths,
    /// which are then under the jail root. The apps have no jail, so there kitPath is the local
    /// path.
    std::string findFileInJail(std::string kitPath) const;

#if !MOBILEAPP
    /// Moves the file at localPath to jailPath in this document's jail, as
    /// FileUtil::moveFileIntoJail moves it. Returns the path the kit names the file by, or an
    /// empty string on failure.
    std::string moveFileIntoJail(const std::string& localPath, const std::string& jailPath) const;

    /// Moves an uploaded file into the staging area of this document's jail for the view whose
    /// access_token or access_header is the given credential. Returns the name it was staged
    /// under, which is empty when no live view that can edit holds that credential, or when the
    /// file could not be staged.
    std::string stageUpload(const std::string& credential, const std::string& uploadedPath);

    /// Stages the uploaded file for the view that holds the credential and answers on the socket
    /// with the staged name, or with 403 when the file was not staged.
    void handleUploadRequest(const std::shared_ptr<Socket>& socket, const std::string& credential,
                             const std::string& uploadedPath);
#endif

    /// Loads and adds a new session. Returns the new number of sessions.
    std::size_t addSession(const std::shared_ptr<ClientSession>& session,
                           std::unique_ptr<WOPIFileInfo> wopiFileInfo = nullptr);

    /// Removes a session by ID. Returns the new number of sessions.
    std::size_t removeSession(const std::shared_ptr<ClientSession>& session);

    /// Keep a session whose connection ended without the client leaving on purpose, for its browser
    /// to reconnect to.
    void parkSession(const std::shared_ptr<ClientSession>& session);

#if !MOBILEAPP
    /// Hand the browser's new connection and its authorization to the session that the reconnect
    /// token belongs to, and tell the kit the view is back. Returns false when no live or parked
    /// session has the token, or when that session has other permissions than the new connection.
    bool unparkSession(std::string_view reconnectToken, const std::shared_ptr<WebSocketHandler>& ws,
                       const Poco::URI& uriPublic, bool isReadOnly,
                       const WOPIFileInfo* wopiFileInfo);

    /// True when a file plugin already passed the document in for another user.
    bool mustAskFilePluginAboutJoin() const;

    /// True when a file plugin decides whether each new security label of the document may be
    /// applied, so that the kit asks before it applies one.
    bool filePluginChecksLabels() const;

    /// Asks the file plugin whether the user of session may open the document as storage has it.
    /// It does not wait: the answer is set on session and given to onAnswer in this broker's
    /// thread. A broker destroyed before the answer gives none.
    void askFilePluginAboutJoin(const std::shared_ptr<ClientSession>& session,
                                std::function<void(FilePlugin::Access)> onAnswer);

    /// Holds session until its user has signed in through the file plugin, and then gives
    /// onSignedIn Allowed in this broker's thread, or Failed when no sign-in can start. userId is
    /// the user that the WOPI host named. redirect is where the identity provider sends the
    /// sign-in window back. postMessageOrigin is the PostMessageOrigin of CheckFileInfo, or empty.
    /// wopiBaseFileName is the name of the document in storage. onSignedIn gets Allowed with no
    /// sign-in when the plugin says that the document needs none. Its second argument is true when
    /// the sign-in ends because the document ends, so that the client can load it again.
    void signInThroughFilePlugin(const std::shared_ptr<ClientSession>& session,
                                 const std::string& userId, const std::string& redirect,
                                 const std::string& postMessageOrigin,
                                 const std::string& wopiBaseFileName,
                                 std::function<void(FilePlugin::Access, bool)> onSignedIn);

    /// Finishes the sign-in that the session with sessionId waits for. callbackQuery is the
    /// query string that the identity provider sent the sign-in window back with.
    void finishFilePluginSignIn(const std::string& sessionId, const std::string& callbackQuery);
#endif

    /// Add a callback to be invoked in our polling thread. Returns false when that
    /// thread has not started or has ended, and the callback will never run.
    bool addCallback(const SocketPoll::CallbackFn& fn);

    /// Whether the WOPI host holds a lock for this document. Read it on our polling thread.
    bool isLockedInStorage() const { return _lockCtx && _lockCtx->isLocked(); }

    /// A security label was applied, changed or removed in the given session's view. The
    /// host decides access from the label it stores, so save and upload now; once that upload
    /// succeeds, ask the host whether each user may still access the document, unless the label
    /// was removed. A file plugin is told of the change too, unless it allowed the same label
    /// for requestId, which is zero when the change answers no request.
    void onSecurityLabelChanged(const std::shared_ptr<ClientSession>& session,
                                const FilePlugin::SecurityLabelChange& change,
                                std::uint32_t requestId);

    /// The kit of session asks for requestId whether its user may apply the new label of change,
    /// which the document does not have yet. The file plugin decides, and the kit gets exactly one
    /// answer, unless the session closes first. A request without an id, which the kit never
    /// sends, gets none.
    void askFilePluginAboutLabel(const std::shared_ptr<ClientSession>& session,
                                 std::uint32_t requestId,
                                 const FilePlugin::SecurityLabelChange& change);

    /// Sends a raw text frame to the kit child process, without a view prefix.
    bool sendTextFrameToKit(const std::string& message);

#if (defined(ENABLE_PYTHON_COMPUTE) && ENABLE_PYTHON_COMPUTE) && !MOBILEAPP
    /// A =PY() request from the kit. Broker thread. POSTs it to the compute service, or
    /// queues it; the result goes back to the kit as a document-level frame.
    void handlePythonComputeRequest(const std::shared_ptr<Message>& payload);
#endif

    /// Returns true when the given access token belongs to a live session of
    /// this document.
    bool isKnownAccessToken(const std::string& accessToken) const;

    /// Returns the session that is not removed and whose view in the Kit has the given id, or null
    /// when there is none.
    std::shared_ptr<ClientSession> findSessionByViewId(int viewId) const;

#if !MOBILEAPP
    /// Records the public part of the given remote links, the same for every view. Each view
    /// that holds no token for a source the document does not name asks its storage for those
    /// sources in one request.
    void setRemoteDocumentSources(const std::vector<RemoteLinkRegistration>& links);

    /// Records the source documents this document's own content names, the whole of what it
    /// names, so that a source the storage listed no remote link for is still reported, with
    /// the name the document records for a source, by persistent link, and the sources it
    /// keeps on its own that none of its links reads from.
    void setRemoteDocumentNamedSources(std::vector<std::string> names,
                                       std::map<std::string, std::string> displayNames = {},
                                       std::set<std::string> keptOnly = {});

    /// Tells the document, through the given view, to keep the source of the given persistent
    /// link on its own, under the name its remote link goes by, or to keep it no more. False
    /// when the source is to be kept and no remote link is bound to the persistent link, or
    /// the view holds no token for it.
    bool keepRemoteDocumentSource(const std::shared_ptr<ClientSession>& session,
                                  const std::string& persistentLink, bool keep);

    /// Records the access token one view holds for a remote link. Private.
    void setRemoteDocumentViewToken(const std::string& tag, const std::string& wopiSrc,
                                    const std::string& accessToken);

    /// Records that one view's storage answers link access requests and asks it for the
    /// sources this document names and the other listed sources that the view holds no token
    /// for. Private to that view.
    void enableRemoteDocumentLinkAccess(const std::string& tag);

    /// Takes the storage's answer to one view's link access request for the given sources.
    void completeRemoteDocumentLinkAccess(const std::string& tag,
                                          const std::vector<std::string>& persistentLinks,
                                          unsigned statusCode, const std::string& body);

    /// Asks one view's storage again for the document behind one source this document names or
    /// a remote link stands for.
    void resolveRemoteDocumentSource(const std::string& tag, const std::string& persistentLink);

    /// Records the given remote links and gives their access tokens to the view that holds the
    /// given one-time token, or to every view that opened the document with the given access
    /// token, coming from POST /cool/links. Only a view that may change the document matches.
    /// The one-time token is consumed once for all of them. False when no view matches.
    bool registerRemoteDocumentLinks(const std::string& oneTimeToken,
                                     const std::string& documentAccessToken,
                                     const std::vector<RemoteLinkRegistration>& links);

    /// Drops the remote link bound to the given persistent link, at the request of a view. The
    /// link is dropped for every view, since the list of remote links is the same for all of
    /// them. A source the document keeps on its own that none of its links reads from is
    /// listed no more either. Reports whether one was bound to it or listed that way.
    bool removeRemoteDocumentSource(const std::string& persistentLink);

    /// Opens or drops one view's subscription to the remote document bound to the given
    /// persistent link. The view is named by its tag.
    void handleRemoteDocumentSubscribe(const std::string& tag,
                                       const std::string& persistentLink, bool subscribe);

    /// Returns the live session with the given id, or null when there is none.
    std::shared_ptr<ClientSession> findSession(const std::string& id) const;

    /// Records that one view's remote document subscription was refused, with
    /// the kind of the refusal. The view is named by its tag.
    void refuseRemoteSubscription(const std::string& tag, const std::string& wopiSrc,
                                  const std::string& kind);

    /// Drops everything one view held for remote links when it leaves.
    void removeRemoteDocumentView(const std::string& tag);

    /// Handles a remote document event addressed to one view, named by its
    /// tag: updates that view's connection state, or passes a content event on
    /// to the kit.
    void sendRemoteDocumentEvent(const std::string& tag, const std::string& encodedWopiSrc,
                                 const std::string& eventArguments);

    /// Routes a read-only client command from one view to the remote document bound to the
    /// given persistent link. The view is named by its tag.
    void sendRemoteDocumentCommand(const std::string& tag, const std::string& persistentLink,
                                   const std::string& command);

    /// Delivers a wrapped remote document reply to the view that asked for it,
    /// named by its tag, if that view is still connected.
    void sendRemoteDocumentCommandResult(const std::string& tag,
                                         const std::string& encodedWopiSrc,
                                         const std::vector<char>& payload);

    /// Records the docKeys from a comma-separated chain as linked to this
    /// document through headless sessions.
    void addToIncomingDocKeyChain(const std::string& docKeyChain);
#endif

    /// The ids of the document's live sessions.
    std::vector<std::string> getSessionIds() const;

    /// Transfer this socket into our polling thread / loop.
    void addSocketToPoll(const std::shared_ptr<StreamSocket>& socket);

    std::weak_ptr<SocketPoll> getPoll() const;

    void alertAllUsers(const std::string& msg);

#if !MOBILEAPP
    void syncBrowserSettings(const std::string& userId, const std::string& json);

    /// Upload the changed files of the user's settings. bPersisted: the kit has
    /// just saved the user's settings from a view of theirs, which is the only
    /// time the dictionaries and the AutoCorrect lists go up (see
    /// getRoundTripPresetGroups).
    void uploadPresetsToWopiHost(bool bPersisted = false);

    /// Upload the user's settings saved by the kit, if they wait to go up.
    void flushUserConfigUpload();
#endif

    void alertAllUsers(const std::string& cmd, const std::string& kind,
                       std::string_view message = {})
    {
        alertAllUsers(COOLProtocol::buildErrorFrame(cmd, kind, message));
    }

    /// Sets the log level of kit.
    void setKitLogLevel(const std::string& level);

    /// Invalidate the cursor position.
    void invalidateCursor(int x, int y, int w, int h)
    {
        _cursorPosX = x;
        _cursorPosY = y;
        _cursorWidth = w;
        _cursorHeight = h;
    }

    void clearCaches();

    void invalidateTiles(const std::string& tiles, CanonicalViewId canonicalViewId);

    void invalidateSlideLayerCache()
    {
        // TODO:
        // Currently can't detect which slide was modified and
        // based on our key choice can't remove just cache for particular slide
        _slideLayerCache.erase_all();

        // A rendering that the kit is working on drew the document as it was before the
        // change, so its layers are out of date as soon as they arrive.
        for (auto& pending : _pendingSlideRenders)
            pending.second.outdated = true;
    }

    void handleTileRequest(const StringVector &tokens, bool forceKeyframe,
                           const std::shared_ptr<ClientSession>& session);
    void handleTileCombinedRequest(TileCombined& tileCombined, bool canForceKeyframe,
                                   const std::shared_ptr<ClientSession>& session);
    void sendRequestedTiles(const std::shared_ptr<ClientSession>& session);
    void sendTileCombine(const TileCombined& tileCombined);

    void handleGetSlideRequest(const StringVector& tokens,
                               const std::shared_ptr<ClientSession>& session);

    enum ClipboardRequest : std::uint8_t {
        CLIP_REQUEST_SET,
        CLIP_REQUEST_GET,
        CLIP_REQUEST_GET_RICH_HTML_ONLY,
        CLIP_REQUEST_GET_HTML_PLAIN_ONLY,
        CLIP_REQUEST_GET_MARKDOWN_ONLY,
    };

    std::shared_ptr<ClientSession> getSessionFromClipboardTag(const std::string& viewId,
                                                              const std::string& tag)
        REQUIRES_THREAD(_pollThread);

    /// stagedClipFile owns clipFile when it was staged outside the jail, and is null otherwise.
    void handleClipboardRequest(ClipboardRequest type,  const std::shared_ptr<StreamSocket> &socket,
                                const std::string &viewId, const std::string &tag,
                                const std::string &clipFile,
                                const std::shared_ptr<FileUtil::OwnedFile>& stagedClipFile);
    static bool handlePersistentClipboardRequest(ClipboardRequest type,
                                                 const std::shared_ptr<StreamSocket> &socket,
                                                 const std::string &tag, bool sendError = false);

    /// The MIME types a clipboard request of the given type asks for, separated by commas. Empty
    /// for a request that asks for every format, and for one that sets the clipboard.
    static std::string getClipboardMimeTypes(ClipboardRequest type);

    void handleMediaRequest(std::string_view range, const std::shared_ptr<Socket>& socket,
                            const std::string& tag, const std::string& mediaKey,
                            const std::string& field);

    /// Answers 404 when the id or its file is unknown.
    void handleDownloadRequest(const std::shared_ptr<Socket>& socket,
                               const std::string& downloadId, bool serveAsAttachment);

    /// True if any flag to close, terminate, or to unload is set.
    bool isUnloading() const { return isUnloadingUnrecoverably() || _docState.isUnloadRequested(); }

    /// True if any flag to close or terminate is set.
    bool isUnloadingUnrecoverably() const
    {
        return isMarkedToDestroy() || _docState.isCloseRequested() || _stop ||
               SigUtil::getShutdownRequestFlag();
    }

    bool isMarkedToDestroy() const { return _docState.isMarkedToDestroy() || _stop; }

    /// A message from the CODA, tokenized from its first line.
    /// Returns true when the message was consumed
    virtual bool handleAppMessage(const std::shared_ptr<ClientSession>& /*session*/,
                                  const StringVector& /*tokens*/,
                                  const std::string& /*firstLine*/)
    {
        return false;
    }

    virtual bool handleInput(const std::shared_ptr<Message>& message);

    /// False while nothing may save the document to its file.
    virtual bool canWriteDocument() const { return true; }

    /// The name that the views show for the document whose file is named fileName.
    virtual std::string shownFileName(const std::string& fileName) const { return fileName; }

    /// Forward a message from client session to its respective child session.
    bool forwardToChild(const std::shared_ptr<ClientSession>& session, const std::string& message,
                        bool binary = false);

    /// Send the load command of a client session to its child session, with the jailed document.
    bool forwardLoadToChild(const std::shared_ptr<ClientSession>& session, LoadCommand command);

    int getRenderedTileCount() const { return _debugRenderedTileCount; }

    /// Ask the document broker to close. Makes sure that the document is saved.
    void closeDocument(const std::string& reason);

    /// Flag that we have been disconnected from the Kit and request unloading.
    void disconnectedFromKit(bool unexpected);

    /// Get the PID of the associated child process.
    pid_t getPid() const;

    /// Update the last activity time to now.
    /// Best to be inlined as it's called frequently.
    void updateLastActivityTime()
    {
        _lastActivityTime = std::chrono::steady_clock::now();
        // posted to admin console in the main polling loop.
    }

    /// Sets the last activity timestamp that is most likely to modify the document.
    void updateLastModifyingActivityTime()
    {
        _lastModifyActivityTime = std::chrono::steady_clock::now();
    }

    /// This updates the editing sessionId which is used for auto-saving.
    void updateEditingSessionId(const std::string& viewId)
    {
        if (_lastEditingSessionId != viewId)
            _lastEditingSessionId = viewId;
    }

    /// User wants to issue a save on the document. While a save runs, the save is sent only when
    /// there was input that may modify the document after the last save request. A save that is
    /// not sent gets the result of the last save.
    bool manualSave(const std::shared_ptr<ClientSession>& session, bool dontTerminateEdit,
                    bool dontSaveIfUnmodified, const std::string& extendedData);

    /// Sends a message to all sessions.
    /// Returns the number of sessions sent the message to.
    std::size_t broadcastMessage(const std::string& message) const;

    /// Sends a message to all sessions except for the session passed as the param.
    void broadcastMessageToOthers(const std::string& message,
                                  const std::shared_ptr<ClientSession>& session) const;

#if !MOBILEAPP
    /// The files the sections of the document link to, which the remote links list reports.
    LinkedFiles& getLinkedFiles() { return _remoteLinks.linkedFiles(); }

    /// What the view tag is told about the linked files changed, or what every view is told
    /// without a tag: the clients are sent the remote links list again, when it changed.
    void linkedFilesChanged(const std::string& tag) { _remoteLinks.refreshFiles(*this, tag); }
    void linkedFilesChanged() { _remoteLinks.refreshFiles(*this); }

    /// The document links to other files now: every view that may change it asks the kit for
    /// them, and is told how they are.
    void askLinkedFilesStatus();

    /// What the document keeps of the linked files changed: the views other than tag are sent
    /// the remote links list again, when it changed.
    void linkedFilesChangedForOthers(const std::string& tag)
    {
        for (const std::string& other : getSessionIds())
        {
            if (other != tag)
                _remoteLinks.refreshFiles(*this, other);
        }
    }
#endif // !MOBILEAPP

    /// Broadcasts 'blockui' command to all users with an optional message.
    void blockUI(const std::string& msg) const { broadcastMessage("blockui: " + msg); }

    /// Broadcasts 'unblockui' command to all users.
    void unblockUI() const { broadcastMessage("unblockui: "); }

    /// Returns true iff an initial setting by the given name is already initialized.
    bool isInitialSettingSet(const std::string& name) const;

    /// Sets the initialization flag of a given initial setting.
    void setInitialSetting(const std::string& name);

    /// For testing only [!]
    std::vector<std::shared_ptr<ClientSession>> getSessionsTestOnlyUnsafe() NO_THREAD_CHECK;

    /// Push the current ClientSessions into the matching /cool/collab
    /// CollabBroker (if any) as external sessions, so a /cool/collab
    /// handler that joined after a plain-COOL editor was already
    /// active sees them in its user_list.  Runs on the DocBroker's
    /// own poll thread; marshals the per-CollabBroker work onto the
    /// WebServerPoll.
    void pushSessionsToCollabBroker();

#if !MOBILEAPP
    // Send the names of the users who edit a local copy of the document to each session that can
    // edit:
    void sendLocalEditors(LocalEditors const & editors);

    // Send them to that session, if it can edit:
    void sendLocalEditors(ClientSession & session);
#endif

    /// Get URL for corresponding download id if registered, or empty string otherwise
    std::string getDownloadURL(const std::string& downloadId) REQUIRES_THREAD(_pollThread);

    bool isConvertedDownload(const std::string& downloadId) const REQUIRES_THREAD(_pollThread);

    /// Remove download id mapping
    void unregisterDownloadId(const std::string& downloadId) REQUIRES_THREAD(_pollThread);

    /// Add embedded media objects. Returns json with external URL.
    void addEmbeddedMedia(const std::string& id, const std::string& json);
    /// Remove embedded media objects.
    void removeEmbeddedMedia(const std::string& json);

    /// The path of a file of an embedded media object: its media file for the "url" field, or
    /// its subtitle file for the "str" field, which only some media objects have.
    std::string getEmbeddedMediaPath(const std::string& id, const std::string& field = "url");
    /// Returns the absolute media path given the local path of the media file.
    std::string getAbsoluteMediaPath(std::string localPath);

    void onUrpMessage(const char* data, size_t len);

    void setMigrationMsgReceived() { _migrateMsgReceived = true; }


    bool getIsFollowmeSlideShowOn() const {return _docState.getIsFollowmeSlideShowOn();}
    void setIsFollowmeSlideShowOn(bool isSlideShowRunning)  { _docState.setIsFollowmeSlideShowOn(isSlideShowRunning);}

    int getLeaderSlide() const {return _docState.getLeaderSlide();}
    void setLeaderSlide(int leaderSlide)  { _docState.setLeaderSlide(leaderSlide);}

    int getLeaderEffect() const {return _docState.getLeaderEffect();}
    void setLeaderEffect(int leaderEffect)  { _docState.setLeaderEffect(leaderEffect);}

    int getLeaderViewId() const { return _docState.getLeaderViewId(); }
    void setLeaderViewId(int leaderViewId) { _docState.setLeaderViewId(leaderViewId); }

#if !MOBILEAPP && !WASMAPP
    /// Get server audit util
    const ServerAuditUtil& getServerAudit() const { return _serverAudit; }

    void setCertAuditWarning()
    {
        _serverAudit.set("certwarning", "sslverifyfail");
    }

    /// Switch between Online and Offline modes.
    void switchMode(const std::shared_ptr<ClientSession>& session, const std::string& mode);
#endif // !MOBILEAPP && !WASMAPP

    StorageBase* getStorage() { return _storage.get(); }

    // mark as dead if poll is not running and no doc loaded after a reasonable
    // time since construction
    void timeoutNotLoaded(std::chrono::steady_clock::time_point now);

    /// Tells every session whether a document settings change it makes now would
    /// be felt in this document. It depends on who else is here, so it is sent
    /// again as people come and go.
    void sendDocumentSettingsLive();

    bool isDocumentSettingsLive(const std::shared_ptr<ClientSession>& session) const;

#if !MOBILEAPP
    /// Reads this user's settings into the jail again and has the kit apply them,
    /// so a change made in the dialog takes hold without reopening the document.
    /// Only while they are the one session: see the body.
    void reinstallUserPresets(const std::shared_ptr<ClientSession>& session);

    /// Fetches this user's configuration from the host into the jail and asks
    /// the kit to read it. With onlyWhileAlone the result is dropped unless the
    /// document still has the one session it had when the fetch began.
    void asyncInstallPresets(const std::shared_ptr<ClientSession>& session,
                             const std::string& configId,
                             const std::string& userSettingsUri,
                             const std::string& presetsPath,
                             bool onlyWhileAlone = false);

    /// Records the presets an install of this user's settings into presetsPath could not
    /// fetch, so their names in the jail are not uploaded over the host's files.
    void notePresetFetchFailures(const std::string& presetsPath,
                                 const std::vector<std::string>& failedPresets);

    static void getBrowserSettingSync(const std::shared_ptr<ClientSession>& session,
                                      const std::string& userSettingsUri);

    static void sendBrowserSetting(const std::shared_ptr<ClientSession>& session);

    // Return true if parsing of browsersetting is successful
    static bool parseBrowserSettings(const std::shared_ptr<ClientSession>& session,
                                     const std::string& responseBody);

    /// Start an asynchronous Installation of the user presets, e.g. autotexts etc, as
    /// described at userSettingsUri for installation into presetsPath
    static std::shared_ptr<PresetsInstallTask> asyncInstallPresets(
                                    const std::shared_ptr<SocketPoll>& poll,
                                    const std::string& configId,
                                    const std::string& userSettingsUri,
                                    const std::string& presetsPath,
                                    bool sharedPresets,
                                    const std::shared_ptr<ClientSession>& session,
                                    const std::function<void(bool success,
                                                             const std::vector<std::string>&
                                                                 failedPresets)>& finishedCB);

    /// Start an asynchronous Installation of a user preset resource, e.g. an autotext
    /// file, to copy as presetFile
    static void asyncInstallPreset(const std::shared_ptr<SocketPoll>& poll,
                                   const std::string& configId,
                                   const std::string& presetUri, const std::string& presetStamp,
                                   const std::string& presetFile, const std::string& id,
                                   const std::function<void(const std::string&, bool)>& finishedCB,
                                   const std::shared_ptr<ClientSession>& session);

    static Poco::URI getPresetUploadBaseUrl(const Poco::URI& uri);

    /// The file properties an editor gets from CheckFileInfo, without those of one session.
    static Poco::JSON::Object::Ptr makeEditorFileInfo(WopiStorage::WOPIFileInfo& wopiFileInfo,
                                                      const std::string& baseFileName,
                                                      const std::string& watermarkText);

    static std::shared_ptr<const http::Response> sendHttpSyncRequest(const std::string& url,
                                                                     const std::string& logContext);

    bool forwardPasteToChild(const std::string& viewId, const std::string& message, bool binary);
#endif // !MOBILEAPP

    /// Update the stored last-modified timestamp to match a collab
    /// PutFile that was done outside this DocumentBroker, or flag a
    /// conflict when the loaded document is older than that upload.
    void updateLastModifiedTime(const std::string& lastModifiedTime)
    {
        if (isLoaded()) {
            LOG_INF(
                "DocumentBroker [" << _docKey << "]: has loaded an older version than "
                << lastModifiedTime << " of a collab PutFile");
            _documentChangedInStorageByCollab = true;
            handleDocumentConflict(
                "Document changed in storage by a local editor.\nTimestamp in storage: "
                + lastModifiedTime);
            return;
        }
        LOG_INF("DocumentBroker [" << _docKey
                << "]: updating last modified time to " << lastModifiedTime
                << " (was " << _storageManager.getLastModifiedServerTimeString() << ')');
        _storageManager.setLastModifiedServerTimeString(lastModifiedTime);
    }

private:
    /// Checks if we really need to request tile rendering or it's in progress
    /// returns true if all tiles are of the same part and size so can be grouped
    inline bool requestTileRendering(TileDesc& tile, bool forceKeyFrame, int version,
                                     std::chrono::steady_clock::time_point now,
                                     std::vector<TileDesc>& tilesNeedsRendering,
                                     const std::shared_ptr<ClientSession>& session);

    /// Get the session that can write the document for save / locking / uploading.
    /// Note that if there is no loaded and writable session, the first will be returned. A removed
    /// session is returned only when no other session can save.
    std::shared_ptr<ClientSession> getWriteableSession() const;

    /// True when the session can upload the document: it can edit, its token is valid, and the
    /// file plugin has not withdrawn its user's credential.
    static bool canUploadWith(const ClientSession& session);

    /// True when the session can save the document: its view is loaded and it can upload.
    static bool canSaveWith(const ClientSession& session);

    /// The session that autosaves the document: the last editing one, while it can edit, has its
    /// view loaded and is not removed, else the writable one.
    std::shared_ptr<ClientSession> getSavingSession() const;

    /// The session that saves the document when the given session leaves as the last that can
    /// edit: the given session when it can save, else the saving session when that one can, else
    /// the given session.
    std::shared_ptr<ClientSession>
    getExitSavingSession(const std::shared_ptr<ClientSession>& session) const;

    /// Save the document through the given session, or through getSavingSession() when it is
    /// null, if the document is modified. The other parameters and the result are those of the
    /// public overload.
    bool autoSave(std::shared_ptr<ClientSession> savingSession, bool force,
                  bool dontSaveIfUnmodified, bool finalWrite);

    /// Get the first session that has a valid authorization. A removed session is returned only
    /// when no other session has one.
    std::shared_ptr<ClientSession> getFirstAuthorizedSession() const;

    void refreshLock();

    /// Loads a document from the public URI into the jail.
    bool download(const std::shared_ptr<ClientSession>& session, const std::string& jailId,
                  const Poco::URI& uriPublic,
                  const AdditionalFilePocoUris& additionalFileUrisPublic,
                  std::unique_ptr<WOPIFileInfo> wopiFileInfo);

    /// Actual document download and post-download processing.
    /// Must be called only when creating the storage for the first time.
    bool doDownloadDocument(const Authorization& auth, const std::string& templateSource,
                            const std::string& filename,
                            std::chrono::milliseconds& getFileCallDurationMs);

#if !MOBILEAPP
    /// The watermark from the support key if there is one, else the integrator's.
    static std::string getWatermarkText(const WOPIFileInfo& wopiFileInfo);

    /// Updates the Session with the wopiFileInfo given.
    /// Returns the templateSource, if any.
    std::string updateSessionWithWopiInfo(const std::shared_ptr<ClientSession>& session,
                                          WopiStorage* wopiStorage,
                                          std::unique_ptr<WOPIFileInfo> wopiFileInfo);

    /// Start an asynchronous CheckFileInfo request.
    void checkFileInfo(const std::shared_ptr<ClientSession>& uri, int redirectLimit);

    /// Saves for the latest security-label change when no save has been asked for since.
    void saveForSecurityLabel();

    /// Sends the kit of session the answer to its label request requestId.
    void answerLabelRequest(const std::shared_ptr<ClientSession>& session,
                            std::uint32_t requestId, FilePlugin::Access access);

    /// Tells the file plugin, if there is one, that the user of session changed the security
    /// label inside the document. Its answer is only logged.
    void tellFilePluginLabelChanged(const std::shared_ptr<ClientSession>& session,
                                    const FilePlugin::SecurityLabelChange& change);

    /// Asks the host, with each view's own token, whether its user may still access the
    /// document after a security-label change.
    void startAccessChecks();

    /// Starts the access checks that are due and acts on the ones that completed.
    void processAccessChecks(std::chrono::steady_clock::time_point now);

    /// Acts on a completed access check: disconnects a user who lost access or can no longer
    /// write, and closes the view when the host gave no decision. Returns true to retry the
    /// check later.
    bool handleAccessCheck(const std::shared_ptr<ClientSession>& session, CheckFileInfo& check);

    /// Disconnects a view, without saving for it, whose user lost access to the document.
    void revokeAccess(const std::shared_ptr<ClientSession>& session);

    /// Makes the view of a user who can no longer write the document read-only. The view stays
    /// open.
    void downgradeToReadOnly(const std::shared_ptr<ClientSession>& session);

    /// Closes a view whose access the host gave no decision on after a security-label change,
    /// saving its edits as any close does.
    void accessUndecided(const std::shared_ptr<ClientSession>& session);

    /// Asks the file plugin about the user of each view again, after the document that it judges
    /// by was stored with another security label.
    void recheckUsersWithFilePlugin();

    /// Withdraws the rechecks that the file plugin has not answered yet. The question about a
    /// user who is joining stays.
    void withdrawFilePluginRechecks();

    /// Takes the file plugin's answer about the user of a view that is already open: a refused
    /// user loses their view, and one who may only read can no longer write.
    void handleFilePluginRecheckAnswer(const std::string& sessionId, FilePlugin::Access access);

    /// When the next access check is due, or the epoch when none is waiting.
    std::chrono::steady_clock::time_point nextAccessCheck() const;

    /// Writes the presentation a source document wrote into the staging area of this
    /// document's jail. answer is the reply past its message name: a header line and then the
    /// file. Returns the name it was staged under, which is empty when the file could not be
    /// staged.
    std::string stageExportedSlides(std::string_view answer);
#endif // !MOBILEAPP

    bool isInteractive() const { return _docState.isInteractive(); }

    /// Before downloading the document, we lock if the document is loaded for editing.
    void lockIfEditing(const std::shared_ptr<ClientSession>& session);

    /// Updates the document's lock in storage to either locked or unlocked.
    /// @timeout overrides the default connection timeout; zero to use it.
    /// Returns true iff the operation was successful.
    bool updateStorageLockState(ClientSession& session, StorageBase::LockState lock,
                                std::string& error,
                                std::chrono::seconds timeout = std::chrono::seconds::zero(),
                                SocketPoll* poller = nullptr,
                                StorageBase::LockUpdateResult::Status* status = nullptr);

    /// Updates the document's lock in storage asynchronously to either locked or unlocked.
    /// Returns false if an error prevented issuing the asynchronous request.
    bool updateStorageLockStateAsync(const std::shared_ptr<ClientSession>& session,
                                     StorageBase::LockState lock, std::string& error);

    /// Handle the Un/Lock request result.
    /// Returns false on failure/unauthorized.
    bool handleLockResult(ClientSession& session, const StorageBase::LockUpdateResult& result);

    /// Returns the time elapsed since the last user activity.
    std::chrono::milliseconds getIdleTime() const
    {
        const auto duration = std::chrono::steady_clock::now() - _lastActivityTime;
        return std::chrono::duration_cast<std::chrono::milliseconds>(duration);
    }

    void handleTileResponse(const std::shared_ptr<Message>& message);
    void handleDialogPaintResponse(const std::vector<char>& payload, bool child);
    void handleTileCombinedResponse(const std::shared_ptr<Message>& message);
    void handleTileGoneResponse(const std::shared_ptr<Message>& message);
    void handleSlideLayerResponse(const std::shared_ptr<Message>& message);

    /// Gives the views that waited for a finished slide rendering what the kit produced for
    /// it, either the cached layers, the message that reports the failure, or a fresh
    /// rendering when the document changed while this one ran.
    void finishPendingSlideRender(const std::string& cacheKey,
                                  const std::shared_ptr<Message>& completion, bool cached);

    void handleDialogRequest(const std::string& dialogCmd);


    /// Invoked to issue a save before renaming the document filename.
    void startRenameFileCommand();

    /// Finish handling the renamefile command.
    void endRenameFileCommand();

    /// Starts the rename in storage with the session that asked for it, or ends the renamefile
    /// command when that session is gone. The reason says why the rename starts now.
    void renameInStorage(std::string_view reason);

    /// Shutdown all client connections with the given reason.
    void shutdownClients(std::string_view closeReason);

    /// This gracefully terminates the connection
    /// with the child and cleans up ChildProcess etc.
    void terminateChild(std::string_view closeReason);

#if !MOBILEAPP && !WASMAPP
    /// Invoked to switch from Online to Offline mode.
    void startSwitchingToOffline(const std::shared_ptr<ClientSession>& session);
    /// Finish switching to Offline.
    void endSwitchingToOffline();

    /// Invoked to switch from Offline to Online mode.
    void startSwitchingToOnline();
    /// Do the switching when all is ready.
    void switchToOffline();
    /// Finish switching to Online.
    void endSwitchingToOnline();
#endif // !MOBILEAPP && !WASMAPP

    /// Encodes whether or not saving is possible
    /// (regardless of whether we need to or not).
    STATE_ENUM(
        CanSave,
        Yes, ///< Saving is possible.
        NoKit, ///< There is no Kit.
        NotLoaded, ///< No document is loaded.
        NoWriteSession, ///< No available session can write.
    );

    /// Returns the state of whether saving is possible.
    /// (regardless of whether we need to or not).
    CanSave canSaveToDisk() const REQUIRES_THREAD(_pollThread)
    {
        if (_docState.isKitDisconnected() || getPid() <= 0)
        {
            return CanSave::NoKit;
        }

        if (!isLoaded())
        {
            return CanSave::NotLoaded;
        }

        if (_sessions.empty() || !getWriteableSession())
        {
            return CanSave::NoWriteSession;
        }

        return CanSave::Yes;
    }

    /// Encodes whether or not uploading is possible.
    /// (regardless of whether we need to or not).
    STATE_ENUM(
        CanUpload,
        Yes, ///< Uploading is possible.
        NoStorage, ///< Storage instance missing.
    );

    /// Returns the state of whether uploading is possible.
    /// (regardless of whether we need to or not).
    CanUpload canUploadToStorage() const
    {
        return _storage ? CanUpload::Yes : CanUpload::NoStorage;
    }

    /// Encodes whether or not uploading is needed.
    STATE_ENUM(NeedToUpload,
               No, ///< No need to upload, data up-to-date.
               Yes, ///< Data is out of date.
    );

    /// Returns the state of the need to upload.
    /// This includes out-of-date Document in Storage or
    /// always_save_on_exit.
    NeedToUpload needToUploadToStorage() const;

    /// Returns true iff the document on disk is newer than the one in Storage.
    bool isStorageOutdated() const;

    /// Starts the upload of a file saved while the last upload ran, when there is one. Returns
    /// whether that upload started, even when storage finished it before returning.
    bool uploadSavedDuringUpload();

    /// Uploads the document again after a failed upload, once the throttle allows it.
    void retryFailedUpload();

    /// Goes on with the activity that waited for the document to be in storage, such as a rename.
    void continueActivityAfterUpload();

    /// Forgets the upload of the document that waits for the running upload to end.
    void clearWaitingUpload()
    {
        _uploadWaiting = false;
        _uploadWaitingForced = false;
    }

    /// Returns true iff the file Core saved to has a modified time other than that of the file last
    /// uploaded, so Core wrote a new version of the document.
    bool isSavedFileNew() const;

    /// Returns true iff the file to upload is the one last refused, by the host with 428 or by the
    /// file plugin.
    bool isRefusedUpload() const;

    /// Upload the doc to the storage.
    void uploadToStorageInternal(const std::shared_ptr<ClientSession>& session,
                                 const std::string& saveAsPath, const std::string& saveAsFilename,
                                 bool isRename, bool isExport, bool force);

    /// Handles the completion of uploading to storage, both success and failure cases.
    void handleUploadToStorageResponse(const StorageBase::UploadResult& uploadResult);

    /// Handles the completion of successful uploading to storage.
    void handleUploadToStorageSuccessful(const StorageBase::UploadResult& uploadResult);

    /// A thumbnail file as it was when an upload of it started: its path, and the inode
    /// number and the modified time of the file then at that path.
    struct UploadedThumbnail
    {
        std::string path;
        ino_t inode;
        int64_t modifiedTimeUs;
    };

    /// Renames the thumbnails the kit wrote next to the .upload copy to the .uploading names.
    /// When wroteNewVersion is true, the .uploading copy is a new version of the document, and
    /// the thumbnails of the version before are deleted first. Afterwards the thumbnails under
    /// the .uploading names are those of the file under that name, or there are none.
    void renameThumbnailsForUpload(bool wroteNewVersion);

    /// Renames the file oldName in the jail to newName, a name in the same directory. Returns
    /// true when it was renamed.
    bool renameInJail(const std::string& oldName, const std::string& newName) const;

    /// The thumbnails next to the file at basePath, as they are on disk now.
    static std::vector<UploadedThumbnail> listThumbnails(const std::string& basePath);

    /// Deletes each of the given thumbnails whose file is still the one described, and leaves
    /// a file that was written since.
    void removeThumbnails(const std::vector<UploadedThumbnail>& thumbnails) const;

    /// Deletes the thumbnails of the current upload request when they are those of a Save As.
    void removeFailedSaveAsThumbnails();

    /// Drops what a failed upload leaves behind: the thumbnails of a Save As and the record of the
    /// upload that waited for it.
    void cleanUpAfterFailedUpload();

    /// Handles the completion of failed uploading to storage.
    void handleUploadToStorageFailed(const StorageBase::UploadResult& uploadResult);

    /// Send the error message about failed upload
    void reportUploadToStorageFailed(std::string_view reason = {});

    /// Forgets the saves sent while another save ran, and the sessions whose save results were
    /// skipped. Their results are not counted any more.
    void clearSavesWaitingInKit();

    /// Adds a session to the sessions that get the result of the last save, once.
    void addSessionOfSkippedSave(const std::string& sessionId);

    /// Sends the .uno:Save command to LoKit.
    bool sendUnoSave(const std::shared_ptr<ClientSession>& session, bool dontTerminateEdit = true,
                     bool dontSaveIfUnmodified = true, bool isAutosave = false, bool finalWrite = false,
                     const std::string& extendedData = std::string());

    /**
     * Report back the save result to PostMessage users (Action_Save_Resp)
     * @param success Whether saving was successful
     * @param result Short message why saving was (not) successful
     * @param errorMsg Long error msg (Error message from WOPI host if any)
     */
    void broadcastSaveResult(bool success, std::string_view result,
                             const std::string& errorMsg = std::string()) const;

    /// Broadcasts to all sessions the last modification time of the document.
    void broadcastLastModificationTime(const std::shared_ptr<ClientSession>& session = nullptr) const;

    /// True if there has been activity from a client after we last *requested* saving,
    /// since there are race conditions vis-a-vis user activity while saving.
    bool haveActivityAfterSaveRequest() const
    {
        return _saveManager.lastSaveRequestTime() < _lastActivityTime;
    }

    /// True if there has been potentially *document-modifying* activity from a client
    /// after we last *requested* saving, since there are race conditions while saving.
    bool haveModifyActivityAfterSaveRequest() const
    {
        return _saveManager.lastSaveRequestTime() < _lastModifyActivityTime;
    }

    /// Encodes whether or not saving is needed.
    STATE_ENUM(NeedToSave,
               No, ///< No need to save, data up-to-date.
               Maybe, ///< We have activity post saving.
               Yes_Modified, ///< Data is out of date.
               Yes_LastSaveFailed, ///< Yes, need to produce file on disk.
    );

    /// Returns the state of the need to save.
    NeedToSave needToSaveToDisk() const;

    /// True if we know the doc is modified or
    /// if there has been activity from a client after we last *requested* saving,
    /// since there are race conditions vis-a-vis user activity while saving.
    bool isPossiblyModified() const
    {
        if (haveModifyActivityAfterSaveRequest())
        {
            // Always assume possible modification when we have
            // user input after sending a .uno:Save, due to racing.
            return true;
        }

        if (_isViewFileExtension)
        {
            // ViewFileExtensions do not update the ModifiedStatus,
            // but, we want a success save anyway (including unmodified).
            return !_saveManager.lastSaveSuccessful();
        }

        // Regulard editable files, rely on the ModifiedStatus.
        return isModified();
    }

    /// True when there is at least one loaded, non-readonly session other than the given one that
    /// is not removed.
    /// Since only editable sessions can save, we need to use the last to
    /// save modified documents, otherwise we'll potentially have to save on
    /// every editable session disconnect, lest we lose data due to racing.
    bool haveAnotherEditableSession(const std::string& id) const;

    /// Returns the number of active sessions.
    /// This includes only those that are loaded, not closed and not removed.
    std::size_t countActiveSessions() const;

    /// Returns the number of sessions still loading.
    std::size_t countLoadingSessions() const;

    /// Clears the request to unload the document once its save and upload are done, and logs the
    /// reason when there was such a request.
    void keepLoaded(std::string_view reason);

    /// Notify and remove the loading sessions that we're unloading.
    void failLoadingSessions(bool remove);

    /// Starts the Kit <-> DocumentBroker shutdown handshake
    void disconnectSessionInternal(const std::shared_ptr<ClientSession>& session);

    /// Disconnects from the Kit every removed session that is not waiting for the Kit yet.
    void disconnectRemovedSessions();

    /// Forward a message from child session to its respective client session.
    bool forwardToClient(const std::shared_ptr<Message>& payload);

    /// The thread function that all of the I/O for all sessions
    /// associated with this document.
    void pollThread();

    /// Sum the I/O stats from all connected sessions
    void getIOStats(uint64_t &sent, uint64_t &recv);

    /// Returns true iff this is a Convert-To request.
    /// This is needed primarily for security reasons,
    /// because we can't trust the given file-path is
    /// a convert-to request or doctored to look like one.
    virtual bool isConvertTo() const { return false; }

    /// Report the given failure to a request that waits for this broker's outcome and has no
    /// session in it yet. The failure is its answer once its socket reaches this broker's poll.
    /// Does nothing for a broker that serves no such request.
    virtual void failWaitingRequest(const std::string& /*message*/) {}

    /// True from failWaitingRequest until the socket of the request it failed is gone.
    virtual bool hasWaitingRequestSocket() const { return false; }

    /// Run the poll for up to two seconds, while it holds sockets or hasWaitingRequestSocket is
    /// true, so the sockets send what they hold.
    void flushSockets();

    /// Request manager.
    /// Encapsulates common fields for
    /// Save and Upload requests.
    class RequestManager final
    {
    public:
        RequestManager(std::chrono::milliseconds minTimeBetweenRequests)
            : _minTimeBetweenRequests(minTimeBetweenRequests)
            , _lastRequestTime(now())
            , _lastResponseTime(now())
            , _lastRequestDuration(0)
            , _lastRequestFailureCount(0)
        {
        }

        /// Sets the time the last request was made to now.
        void markLastRequestTime() { _lastRequestTime = now(); }

        /// Returns the time the last request was made.
        std::chrono::steady_clock::time_point lastRequestTime() const { return _lastRequestTime; }

        /// How much time passed since the last request,
        /// regardless of whether we got a response or not.
        std::chrono::milliseconds timeSinceLastRequest(
            const std::chrono::steady_clock::time_point now = RequestManager::now()) const
        {
            return std::chrono::duration_cast<std::chrono::milliseconds>(now - _lastRequestTime);
        }

        /// True iff there is an active request and it has timed out.
        bool hasLastRequestTimedOut(std::chrono::milliseconds timeoutMs) const
        {
            return isActive() && timeSinceLastRequest() >= timeoutMs;
        }


        /// Sets the time the last response was received to now.
        void markLastResponseTime()
        {
            _lastResponseTime = now();
            _lastRequestDuration = std::chrono::duration_cast<std::chrono::milliseconds>(
                _lastResponseTime - _lastRequestTime);
        }

        /// Returns the time the last response was received.
        std::chrono::steady_clock::time_point lastResponseTime() const { return _lastResponseTime; }

        /// Returns the duration of the last request.
        std::chrono::milliseconds lastRequestDuration() const { return _lastRequestDuration; }

        /// How much time passed since the last response,
        /// regardless of whether there is a newer request or not.
        std::chrono::milliseconds timeSinceLastResponse(
            const std::chrono::steady_clock::time_point now = RequestManager::now()) const
        {
            return std::chrono::duration_cast<std::chrono::milliseconds>(now - _lastResponseTime);
        }


        /// Returns true iff there is an active request in progress.
        bool isActive() const { return _lastResponseTime < _lastRequestTime; }

        /// The minimum time to wait between requests.
        std::chrono::milliseconds minTimeBetweenRequests() const { return _minTimeBetweenRequests; }

        /// Returns how long before we can issue a new request now.
        /// Calculates based on time elapsed since the last request,
        /// including that more time than half the last request's
        /// duration has passed.
        /// When unloading, we reduce throttling significantly.
        std::chrono::milliseconds timeToNextRequest(bool unloading) const
        {
            std::chrono::milliseconds minTimeBetweenRequests =
                std::max(_minTimeBetweenRequests, _lastRequestDuration);
            if (unloading)
            {
                // More aggressive when unloading.
                minTimeBetweenRequests /= 10;
            }

            const auto now = RequestManager::now();
            const std::chrono::milliseconds timeSinceLastCommunication =
                std::min(timeSinceLastRequest(now), timeSinceLastResponse(now));

            return (timeSinceLastCommunication >= minTimeBetweenRequests)
                       ? std::chrono::milliseconds::zero()
                       : minTimeBetweenRequests - timeSinceLastCommunication;
        }

        /// Checks whether or not we can issue a new request now.
        /// Returns true iff there is no active request and sufficient
        /// time has elapsed since the last request.
        /// See timeToNextRequest() for details.
        bool canRequestNow(bool unloading) const
        {
            return !isActive() && timeToNextRequest(unloading) == std::chrono::milliseconds::zero();
        }

        /// Sets the last request's result, either to success or failure.
        /// And marks the last response time.
        void setLastRequestResult(bool success)
        {
            markLastResponseTime();
            if (success)
            {
                _lastRequestFailureCount = 0;
            }
            else
            {
                ++_lastRequestFailureCount;
            }
        }

        /// Indicates whether the last request was successful or not.
        bool lastRequestSuccessful() const { return _lastRequestFailureCount == 0; }

        /// Returns the number of failures in the previous requests. 0 for success.
        std::size_t lastRequestFailureCount() const { return _lastRequestFailureCount; }


        /// Helper to get the current time.
        static std::chrono::steady_clock::time_point now()
        {
            return std::chrono::steady_clock::now();
        }

    private:
        /// The minimum time between requests.
        const std::chrono::milliseconds _minTimeBetweenRequests;

        /// The last time we started an a request.
        std::chrono::steady_clock::time_point _lastRequestTime;

        /// The last time we received a response.
        std::chrono::steady_clock::time_point _lastResponseTime;

        /// The time we spent in the last request.
        std::chrono::milliseconds _lastRequestDuration;

        /// Counts the number of previous requests that failed.
        /// Note that this is interpreted by the request in question.
        /// For example, Core's Save operation turns 'false' for success
        /// when the file is unmodified, but that is still a successful result.
        std::size_t _lastRequestFailureCount;
    };

    /// Responsible for managing document saving.
    /// Tracks idle-saving and its interval.
    /// Tracks auto-saving and its interval.
    /// Tracks the last save request and response times.
    /// Tracks the local file's last modified time.
    /// Tracks the time a save response was received.
    class SaveManager final
    {
        /// Decide the auto-save interval. Returns 0 when disabled,
        /// otherwise, the minimum of idle- and auto-save.
        static std::chrono::milliseconds
        getCheckInterval(std::chrono::milliseconds idleSaveInterval,
                         std::chrono::milliseconds autoSaveInterval)
        {
            if (idleSaveInterval > idleSaveInterval.zero())
            {
                if (autoSaveInterval > autoSaveInterval.zero())
                    return std::min(idleSaveInterval, autoSaveInterval);
                return idleSaveInterval; // It's the only non-zero of the two.
            }

            return autoSaveInterval; // Regardless of whether it's 0 or not.
        }

    public:
        SaveManager(std::chrono::milliseconds idleSaveInterval,
                    std::chrono::milliseconds autoSaveInterval,
                    std::chrono::milliseconds minTimeBetweenSaves)
            : _request(minTimeBetweenSaves)
            , _idleSaveInterval(idleSaveInterval)
            , _autoSaveInterval(autoSaveInterval)
            , _checkInterval(getCheckInterval(idleSaveInterval, autoSaveInterval))
            , _savingTimeout(std::chrono::seconds::zero())
            , _lastAutosaveCheckTime(RequestManager::now())
            , _version(0)
        {
            if (Log::traceEnabled())
            {
                std::ostringstream oss(Util::makeDumpStateStream());
                dumpState(oss, ", ");
                LOG_TRC("Created SaveManager: " << oss.str());
            }
        }

        /// Returns true iff idle-save is enabled.
        bool isIdleSaveEnabled() const { return _idleSaveInterval > _idleSaveInterval.zero(); }

        /// Returns the idle-save interval.
        std::chrono::milliseconds idleSaveInterval() const { return _idleSaveInterval; }

        /// Returns true iff auto-save is enabled.
        bool isAutoSaveEnabled() const { return _autoSaveInterval > _autoSaveInterval.zero(); }

        /// Returns the auto-save interval.
        std::chrono::milliseconds autoSaveInterval() const { return _autoSaveInterval; }

        /// Returns true if it's time for an auto-save check.
        /// This is the minimum of idle-save and auto-save interval.
        bool needAutoSaveCheck() const
        {
            return _checkInterval > _checkInterval.zero() &&
                   std::chrono::duration_cast<std::chrono::seconds>(
                       RequestManager::now() - _lastAutosaveCheckTime) >= _checkInterval;
        }

        /// Marks autoSave check done.
        void autoSaveChecked() { _lastAutosaveCheckTime = RequestManager::now(); }

        /// Called to postpone autosaving by at least the given duration.
        void postponeAutosave(std::chrono::seconds seconds)
        {
            const auto now = RequestManager::now();

            const auto nextAutosaveCheck = _lastAutosaveCheckTime + _autoSaveInterval;
            const auto postponeTime = now + seconds;
            if (nextAutosaveCheck < postponeTime)
            {
                // Next autosave check will happen before the desired time.
                // Let's postpone it by the difference.
                const auto delay = postponeTime - nextAutosaveCheck;
                _lastAutosaveCheckTime += delay;
                LOG_TRC("Autosave check postponed by "
                        << std::chrono::duration_cast<std::chrono::milliseconds>(delay));
            }
        }

        /// Marks the last save request time as now.
        void markLastSaveRequestTime() { _request.markLastRequestTime(); }

        /// Returns whether the last save was successful or not.
        bool lastSaveSuccessful() const { return _request.lastRequestSuccessful(); }

        /// Returns the number of previous save failures. 0 for success.
        std::size_t saveFailureCount() const { return _request.lastRequestFailureCount(); }

        /// Sets whether the last save was successful or not.
        void setLastSaveResult(bool success, bool newVersion)
        {
            if (newVersion)
            {
                ++_version; // Bump the version.
                LOG_DBG("Saving of new version #"
                        << _version << (success ? " succeeded" : " failed") << " after "
                        << _request.timeSinceLastRequest());
            }
            else
            {
                LOG_DBG("Saving" << (success ? " succeeded" : " failed") << " after "
                                 << _request.timeSinceLastRequest()
                                 << " but no newer version than #" << _version << " is produced");
            }

            _request.setLastRequestResult(success);
        }

        /// Returns the last save request time.
        std::chrono::steady_clock::time_point lastSaveRequestTime() const
        {
            return _request.lastRequestTime();
        }

        /// Returns the last save response time.
        std::chrono::steady_clock::time_point lastSaveResponseTime() const
        {
            return _request.lastResponseTime();
        }

        /// Set the last modified time of the document.
        void setLastModifiedLocalTime(std::chrono::system_clock::time_point time)
        {
            _lastModifiedLocalTime = time;
        }

        /// Returns the last modified time of the document.
        std::chrono::system_clock::time_point getLastModifiedLocalTime() const
        {
            return _lastModifiedLocalTime;
        }

        /// True iff a save is in progress (requested but not completed).
        bool isSaving() const { return _request.isActive(); }

        /// Set the maximum time to wait for saving to finish.
        void setSavingTimeout(std::chrono::seconds savingTimeout)
        {
            _savingTimeout = savingTimeout;
        }

        /// Get the maximum time to wait for saving to finish.
        std::chrono::seconds getSavingTimeout() const { return _savingTimeout; }

        /// True iff the last save request has timed out.
        bool hasSavingTimedOut() const
        {
            return _request.hasLastRequestTimedOut(_savingTimeout);
        }

        /// The duration elapsed since we sent the last save request to Core.
        std::chrono::milliseconds timeSinceLastSaveRequest() const
        {
            return _request.timeSinceLastRequest();
        }

        /// The duration elapsed since we received the last save response from Core.
        std::chrono::milliseconds timeSinceLastSaveResponse() const
        {
            return _request.timeSinceLastResponse();
        }

        /// Returns how long the last save took.
        std::chrono::milliseconds lastSaveDuration() const
        {
            return _request.lastRequestDuration();
        }

        /// Returns the minimum time between saves.
        std::chrono::milliseconds minTimeBetweenSaves() const
        {
            return _request.minTimeBetweenRequests();
        }

        /// Returns the current saved version on disk, since loading.
        /// 0 for original, as-loaded version.
        std::size_t version() const { return _version.load(); }

        /// Returns the time to next save, or 0 if we can save now.
        std::chrono::milliseconds timeToNextSave(bool unloading) const
        {
            return _request.timeToNextRequest(unloading);
        }

        /// True if we aren't saving and the minimum time since last save has elapsed.
        bool canSaveNow(bool unloading) const { return _request.canRequestNow(unloading); }

        void dumpState(std::ostream& os, const std::string& indent = "\n  ") const
        {
            const auto now = std::chrono::steady_clock::now();
            os << indent << "version: " << version();
            os << indent << "isSaving now: " << isSaving();
            os << indent << "idle-save enabled: " << isIdleSaveEnabled();
            os << indent << "idle-save interval: " << idleSaveInterval();
            os << indent << "auto-save enabled: " << isAutoSaveEnabled();
            os << indent << "auto-save interval: " << autoSaveInterval();
            os << indent << "check interval: " << _checkInterval;
            os << indent
               << "last auto-save check time: " << Util::getTimeForLog(now, _lastAutosaveCheckTime);
            os << indent << "auto-save check needed: " << needAutoSaveCheck();

            os << indent
               << "last save request: " << Util::getTimeForLog(now, lastSaveRequestTime());
            os << indent
               << "last save response: " << Util::getTimeForLog(now, lastSaveResponseTime());
            os << indent << "last save duration: " << lastSaveDuration();
            os << indent << "min time between saves: " << minTimeBetweenSaves();

            os << indent
               << "file last modified time: " << Util::getTimeForLog(now, _lastModifiedLocalTime);
            os << indent << "saving-timeout: " << getSavingTimeout();
            os << indent << "last save timed-out: " << hasSavingTimedOut();
            os << indent << "last save successful: " << lastSaveSuccessful();
            os << indent << "save failure count: " << saveFailureCount();
        }

    private:
        /// Request tracking logic.
        RequestManager _request;

        /// The document's last-modified time.
        std::chrono::system_clock::time_point _lastModifiedLocalTime;

        /// The number of milliseconds between idlesave checks for modification.
        const std::chrono::milliseconds _idleSaveInterval;

        /// The number of milliseconds between autosave checks for modification.
        const std::chrono::milliseconds _autoSaveInterval;

        /// The number of milliseconds between idlesave/autosave checks.
        const std::chrono::milliseconds _checkInterval;

        /// The maximum time to wait for saving to finish.
        std::chrono::seconds _savingTimeout;

        /// The last autosave check time.
        std::chrono::steady_clock::time_point _lastAutosaveCheckTime;

        /// Current saved file version. Incremented after each successful save.
        std::atomic_int_fast32_t _version;
    };

    /// Represents an upload request.
    class UploadRequest final
    {
    public:
        UploadRequest(std::string uriAnonym,
                      std::chrono::system_clock::time_point newFileModifiedLocalTime,
                      const std::shared_ptr<class ClientSession>& session, bool isSaveAs,
                      std::vector<UploadedThumbnail> thumbnails, bool isExport, bool isRename)
            : _startTime(std::chrono::steady_clock::now())
            , _uriAnonym(std::move(uriAnonym))
            , _newFileModifiedLocalTime(newFileModifiedLocalTime)
            , _session(session)
            , _isSaveAs(isSaveAs)
            , _thumbnails(std::move(thumbnails))
            , _isExport(isExport)
            , _isRename(isRename)
            , _completed(false)
        {
        }

        std::chrono::steady_clock::time_point startTime() const { return _startTime; }

        const std::string& uriAnonym() const { return _uriAnonym; }
        const std::chrono::system_clock::time_point& newFileModifiedLocalTime() const
        {
            return _newFileModifiedLocalTime;
        }

        std::shared_ptr<class ClientSession> session() const { return _session.lock(); }
        bool isSaveAs() const { return _isSaveAs; }
        /// The thumbnails the upload carries with the file, as they were when it started. Empty
        /// when it carries none.
        const std::vector<UploadedThumbnail>& thumbnails() const { return _thumbnails; }
        bool isExport() const { return _isExport; }
        bool isRename() const { return _isRename; }
        /// Whether this is the WOPI PutFile of the document, not a Save As, an export or a rename.
        bool isPutFile() const { return !_isSaveAs && !_isExport && !_isRename; }

        /// The Base64 SHA-256 of the sent file, set only when a save replaced it during the upload.
        const std::string& sentFileHash() const { return _sentFileHash; }
        void setSentFileHash(std::string hash) { _sentFileHash = std::move(hash); }

        /// When the callback fires, we set this request as completed, so we destroy it.
        bool isComplete() const { return _completed; }
        void setComplete() { _completed = true; }

    private:
        const std::chrono::steady_clock::time_point _startTime; ///< The time we made the request.
        const std::string _uriAnonym;
        const std::chrono::system_clock::time_point _newFileModifiedLocalTime;
        const std::weak_ptr<class ClientSession> _session;
        const bool _isSaveAs;
        const std::vector<UploadedThumbnail> _thumbnails;
        const bool _isExport;
        const bool _isRename;
        std::string _sentFileHash;
        bool _completed;
    };

    /// Responsible for managing document uploading into storage.
    class StorageManager final
    {
    public:
        StorageManager(std::chrono::milliseconds minTimeBetweenUploads)
            : _request(minTimeBetweenUploads)
            , _sizeAsUploaded(0)
        {
            if (Log::traceEnabled())
            {
                std::ostringstream oss;
                dumpState(oss, ", ");
                LOG_TRC("Created StorageManager: " << oss.str());
            }
        }

        /// Returns whether the last upload was successful or not.
        bool lastUploadSuccessful() const { return _request.lastRequestSuccessful(); }

        /// Sets whether the last upload was successful or not.
        void setLastUploadResult(bool success)
        {
            LOG_DBG("Upload " << (success ? "succeeded" : "failed") << " after "
                              << _request.timeSinceLastRequest());
            _request.setLastRequestResult(success);
        }

        /// True iff an upload is in progress (requested but not completed).
        bool isUploading() const { return _request.isActive(); }

        /// Marks the last upload request time as now.
        void markLastUploadRequestTime() { _request.markLastRequestTime(); }

        /// Marks that an upload answered without telling anything about the document's own
        /// upload, so it neither fails nor succeeds.
        void markLastUploadResponseTime() { _request.markLastResponseTime(); }

        /// The duration elapsed since we sent the last upload request to storage.
        std::chrono::milliseconds timeSinceLastUploadRequest() const
        {
            return _request.timeSinceLastRequest();
        }

        /// The duration elapsed since we received the last upload response from storage.
        std::chrono::milliseconds timeSinceLastUploadResponse() const
        {
            return _request.timeSinceLastResponse();
        }

        /// Returns the number of previous upload failures. 0 for success.
        std::size_t uploadFailureCount() const { return _request.lastRequestFailureCount(); }

        /// Get the modified-timestamp of the local file on disk we last uploaded.
        std::chrono::system_clock::time_point getLastUploadedFileModifiedLocalTime() const
        {
            return _lastUploadedFileModifiedLocalTime;
        }

        /// Set the modified-timestamp of the local file on disk we last uploaded.
        void
        setLastUploadedFileModifiedLocalTime(std::chrono::system_clock::time_point modifiedTime)
        {
            _lastUploadedFileModifiedLocalTime = modifiedTime;
        }

        /// Set the last modified time of the document, keeping the old value.
        void setLastModifiedServerTimeString(const std::string& time)
        {
            if (!_lastModifiedServerTimeString.empty() && _lastModifiedServerTimeString != time)
            {
                _earlierModifiedServerTimeStrings.push_back(_lastModifiedServerTimeString);
                if (_earlierModifiedServerTimeStrings.size() > MaxEarlierModifiedTimes)
                    _earlierModifiedServerTimeStrings.erase(_earlierModifiedServerTimeStrings.begin());
            }

            _lastModifiedServerTimeString = time;
        }

        /// Returns the last modified time of the document.
        const std::string& getLastModifiedServerTimeString() const
        {
            return _lastModifiedServerTimeString;
        }

        /// True if time is one the document had before now.
        bool isEarlierModifiedServerTimeString(const std::string& time) const
        {
            return std::find(_earlierModifiedServerTimeStrings.begin(),
                             _earlierModifiedServerTimeStrings.end(),
                             time) != _earlierModifiedServerTimeStrings.end();
        }

        /// Set size of the document as we've uploaded.
        void setSizeAsUploaded(std::size_t size) { _sizeAsUploaded = size; }

        /// Get size of the document as we've set in our PutFile header. Used to
        /// guess whether an upload that got no response nevertheless landed.
        std::size_t getSizeAsUploaded() const { return _sizeAsUploaded; }

        /// Returns how long the last upload took.
        std::chrono::milliseconds lastUploadDuration() const
        {
            return _request.lastRequestDuration();
        }

        /// Returns the minimum time between uploads.
        std::chrono::milliseconds minTimeBetweenUploads() const
        {
            return _request.minTimeBetweenRequests();
        }

        /// Returns the time to next upload, or 0 if we can upload now.
        std::chrono::milliseconds timeToNextUpload(bool unloading) const
        {
            return _request.timeToNextRequest(unloading);
        }

        /// True if we aren't uploading and the minimum time since last upload has elapsed.
        bool canUploadNow(bool unloading) const { return _request.canRequestNow(unloading); }

        void dumpState(std::ostream& os, const std::string& indent = "\n  ") const
        {
            const auto now = std::chrono::steady_clock::now();
            os << indent << "isUploading now: " << isUploading();
            os << indent << "last upload request time: "
               << Util::getTimeForLog(now, _request.lastRequestTime());
            os << indent << "last upload response time: "
               << Util::getTimeForLog(now, _request.lastResponseTime());
            os << indent << "last upload duration: " << lastUploadDuration();
            os << indent << "min time between uploads: " << minTimeBetweenUploads();
            os << indent << "last modified time (on server): " << getLastModifiedServerTimeString();
            os << indent << "earlier modified times (on server): ";
            for (const auto& time : _earlierModifiedServerTimeStrings)
                os << '[' << time << ']';
            os << indent << "file last modified: "
               << Util::getTimeForLog(now, _lastUploadedFileModifiedLocalTime);
            os << indent << "last upload was successful: " << lastUploadSuccessful();
            os << indent << "upload failure count: " << uploadFailureCount();
            os << indent << "last upload size: " << _sizeAsUploaded;
        }

    private:
        /// Request tracking logic.
        RequestManager _request;

        /// The modified-timestamp of the local file on disk we uploaded last.
        std::chrono::system_clock::time_point _lastUploadedFileModifiedLocalTime;

        /// The modified time of the document in storage, as reported by the server.
        std::string _lastModifiedServerTimeString;

        /// How many recent earlier modified times to remember. A prefetched
        /// CheckFileInfo is only seconds stale, so a few of our own saves is plenty.
        static constexpr std::size_t MaxEarlierModifiedTimes = 4;

        /// Recent earlier modified times, oldest first.
        std::vector<std::string> _earlierModifiedServerTimeStrings;

        /// The size of the document as we uploaded to the server.
        std::size_t _sizeAsUploaded;
    };

    /// Represents a lock-state update request.
    class LockStateUpdateRequest final
    {
    public:
        LockStateUpdateRequest(StorageBase::LockState requestedLockState,
                               const std::shared_ptr<class ClientSession>& session)
            : _session(session)
            , _startTime(std::chrono::steady_clock::now())
            , _requestedLockState(requestedLockState)
        {
        }

        std::chrono::milliseconds timeSinceRequest() const
        {
            return std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - _startTime);
        }

        /// The requested new lock state.
        StorageBase::LockState requestedLockState() const { return _requestedLockState; }

        /// The ClientSession that requested this lock-state update, if any.
        /// Might be issued before a client is connected, or the client might have left later.
        std::shared_ptr<class ClientSession> session() const { return _session.lock(); }

    private:
        const std::weak_ptr<class ClientSession> _session; ///< Allows for cleanup, if it's closed.
        const std::chrono::steady_clock::time_point _startTime; ///< The time we made the request.
        const StorageBase::LockState _requestedLockState;
    };

private:
    // First member.
    /// The UnitWSD instance. We capture it here since
    /// this is our instance, but the test framework
    /// has a single global instance via UnitWSD::get().
    UnitWSD* const _unitWsd;

protected:
    std::string _uriOrig;
    /// Seconds to live for, or 0 forever
    std::chrono::seconds _limitLifeSeconds;
    /// True once a batch request, such as a conversion, was answered with its result.
    bool _batchSucceeded = false;

private:
    /// The state of the document.
    /// This regulates all other primary operations.
    class DocumentState final
    {
    public:
        /// Strictly speaking, these are phases that are directional.
        /// A document starts as New and progresses towards Unloaded.
        /// Upon error, intermediary states may be skipped.
        STATE_ENUM(Status,
                   None, ///< Doesn't exist, pending downloading.
                   Downloading, ///< Download from Storage to disk. Synchronous.
                   Loading, ///< Loading the document in Core.
                   Live, ///< General availability for viewing/editing.
                   Destroying, ///< End-of-life, marked to destroy.
                   Destroyed ///< Unloading complete, destruction pending.
        );

        /// The current activity taking place.
        /// Meaningful only when Status is Status::Live, but
        /// we may Save and Upload during Status::Destroying.
#if defined __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wembedded-directive"
#endif
        STATE_ENUM(Activity,
                   None, ///< No particular activity.
                   Rename, ///< The document is being renamed.
                   SaveAs, ///< The document format is being converted.
                   Conflict, ///< The document is conflicted in storaged.
                   Save, ///< The document is being saved, manually or auto-save.
                   Upload, ///< The document is being uploaded to storage.
                   SyncFileTimestamp, ///< Need to CheckFileInfo and get the modified timestamp.
#if !MOBILEAPP && !WASMAPP
                   SwitchingToOffline, ///< The document will switch to Offline mode.
                   SwitchingToOnline, ///< The document will switch to Online mode.
#endif // !MOBILEAPP && !WASMAPP
        );
#if defined __clang__
#pragma clang diagnostic pop
#endif

        STATE_ENUM(KitDisconnected,
                   No, ///< No, kit is not disconnected
                   Normal, ///< Yes, normal kit disconnection
                   Unexpected, ///< Yes, unexpected disconnection from Kit
        );

        DocumentState()
            : _status(Status::None)
            , _activity(Activity::None)
            , _loaded(false)
            , _closeRequested(false)
            , _unloadRequested(false)
            , _kitDisconnected(KitDisconnected::No)
            , _interactive(false)
        {
        }

        DocumentState::Status status() const { return _status; }
        void setStatus(Status newStatus)
        {
            LOG_TRC("Setting DocumentState from " << name(_status) << " to " << name(newStatus));
            assert(newStatus >= _status && "The document status cannot regress");
            _status = newStatus;
        }

        DocumentState::Activity activity() const { return _activity; }
        void setActivity(Activity newActivity)
        {
            LOG_TRC("Setting Document Activity from " << name(_activity) << " to "
                                                      << name(newActivity));
            _activity = newActivity;
        }

        /// True iff the document had ever loaded completely, without implying it's still loaded.
        bool hadLoaded() const { return _loaded; }

        /// True iff the document is fully loaded and available for viewing/editing.
        bool isLive() const { return _status == Status::Live; }

        /// Transitions to Status::Live, implying the document has loaded.
        void setLive()
        {
            LOG_TRC("Setting DocumentState to Loaded and Live");
            // assert(_status == Status::Loading
            //        && "Document wasn't in Loading state to transition to Status::Live");
            _loaded = true;
            setStatus(Status::Live);
        }

        /// Flags the document for unloading and destruction.
        void markToDestroy() { _status = Status::Destroying; }
        bool isMarkedToDestroy() const { return _status >= Status::Destroying; }

        /// Flag document termination. Cannot be reset.
        void setCloseRequested() { _closeRequested = true; }
        bool isCloseRequested() const { return _closeRequested; }

        void setInteractive(bool value) { _interactive = value; }
        bool isInteractive() const { return _interactive; }

        /// Flag to unload the document. Irreversible.
        void setUnloadRequested() { _unloadRequested = true; }
        void resetUnloadRequested() { _unloadRequested = false; }
        bool isUnloadRequested() const { return _unloadRequested; }

        /// Flag that we are disconnected from the Kit. Irreversible.
        void setKitDisconnected(KitDisconnected disconnected) { _kitDisconnected = disconnected; }
        DocumentState::KitDisconnected kitDisconnected() const { return _kitDisconnected; }
        bool isKitDisconnected() const { return kitDisconnected() != KitDisconnected::No; }

        bool getIsFollowmeSlideShowOn() const {return _isFollowmeSlideShowOn;}
        void setIsFollowmeSlideShowOn(bool isSlideShowRunning)  { _isFollowmeSlideShowOn = isSlideShowRunning;}

        int getLeaderSlide() const {return _currentLeaderSlide;}
        void setLeaderSlide(int leaderSlide)  { _currentLeaderSlide = leaderSlide;}

        int getLeaderEffect() const {return _currentLeaderEffect;}
        void setLeaderEffect(int leaderEffect)  { _currentLeaderEffect = leaderEffect;}

        int getLeaderViewId() const { return _leaderViewId; }
        void setLeaderViewId(int leaderViewId) { _leaderViewId = leaderViewId; }

        void dumpState(std::ostream& os, const std::string& indent = "\n  ") const
        {
            os << indent << "doc state: " << name(status());
            os << indent << "doc activity: " << name(activity());
            os << indent << "doc loaded: " << _loaded;
            os << indent << "interactive: " << _interactive;
            os << indent << "close requested: " << _closeRequested;
            os << indent << "unload requested: " << _unloadRequested;
            os << indent << "disconnected from kit: " << name(_kitDisconnected);
            os << indent << "follow-me presenter view: " << _leaderViewId;
        }

    private:
        Status _status;
        Activity _activity;
        std::atomic<bool> _loaded; ///< If the document ever loaded (check isLive to see if it still is).
        std::atomic<bool> _closeRequested; ///< Owner-Termination flag.
        std::atomic<bool> _unloadRequested; ///< Unload-Requested flag, which may be reset.
        std::atomic<KitDisconnected>
            _kitDisconnected; ///< Disconnected from the Kit. Implies unloading.
        bool _interactive; ///< If the document has interactive dialogs before load
        bool _isFollowmeSlideShowOn = false;
        int _currentLeaderEffect = 0;
        int _currentLeaderSlide = -1;
        /// The view that presents to all, or -1 when no follow-me slideshow runs.
        int _leaderViewId = -1;
    };

    /// Transition to a given activity. Returns false if an activity exists.
    bool startActivity(DocumentState::Activity activity)
    {
        if (activity == DocumentState::Activity::None)
        {
            LOG_DBG("Error: Cannot start 'None' activity.");
            assert(!"Cannot start 'None' activity.");
            return false;
        }

        if (_docState.activity() != DocumentState::Activity::None)
        {
            LOG_DBG("Error: Cannot start new activity ["
                    << DocumentState::name(activity) << "] while executing ["
                    << DocumentState::name(_docState.activity()) << ']');
            assert(!"Cannot start new activity while executing another.");
            return false;
        }

        LOG_DBG("Starting [" << DocumentState::name(activity) << "] activity");
        _docState.setActivity(activity);
        return true;
    }

    /// Ends the current activity.
    void endActivity();

    bool forwardUrpToChild(const std::string& message);

    /// Performs aggregated work after servicing all client sessions
    void processBatchUpdates();

    /// Turns accessibility on in the load command when the browser settings of the view ask for it.
    void applyBrowserAccessibility(LoadCommand& command, const std::string& viewId);

    /// Adds the signature settings of the view to the load command.
    void applySignViewSettings(LoadCommand& command,
                               const std::shared_ptr<ClientSession>& session) const;

    /// Adds the settings of the view to the load command and sends it to the kit.
    bool sendLoadToChild(const std::shared_ptr<ClientSession>& session, LoadCommand command);

    /// What type are we: affects priority.
    const Poco::URI _uriPublic;

    /// Manage saving in Core.
    SaveManager _saveManager;

    /// Manage uploading to Storage.
    StorageManager _storageManager;

    /// All session of this DocBroker by ID.
    SessionMap<ClientSession> _sessions OWNED_BY(_pollThread);

    ServerAuditUtil _serverAudit;

    struct RegisteredDownload
    {
        std::string url;
        /// True for the document converted by downloadas, false for a file the document exported.
        bool converted = false;
    };

    std::map<std::string, RegisteredDownload> _registeredDownloadLinks OWNED_BY(_pollThread);

    /// The remote links this document may subscribe to, with their
    /// subscriptions and the client-facing view of them.
    RemoteLinks _remoteLinks;

    /// The preview sessions of this document, by tag. Each holds one read-only view.
    std::map<std::string, std::shared_ptr<PreviewSession>> _previewSessions;

    /// Answers the preview requests whose deadline passed, and drops the preview sessions
    /// that expired or failed, with their views.
    void sweepPreviewSessions(std::chrono::steady_clock::time_point now);

    /// Answers every pending preview request as unavailable and drops the preview sessions
    /// without touching their views, for when the document is closing.
    void abandonPreviewSessions();

    /// Embedded media map [id, json].
    std::map<std::string, std::string> _embeddedMedia;

    /// stores timestamps of preset files when they get installed to compare later to check if they are modified
    std::map<std::string, std::chrono::file_clock::time_point> _presetTimestamp;

    /// Preset files ("group/file") that could not be fetched from the host when the user's
    /// settings were last installed. They were left out, so what the jail has under these names
    /// is not the user's file, and it must not be uploaded over the host's copy.
    std::set<std::string> _presetFetchFailed;

    /// If we set the user-requested initial (on load) settings to be forced.
    std::set<std::string> _isInitialStateSet;

    /// The next upload request's attributes, used during uno:Save only.
    /// Updated right before saving and when saving is completed.
    StorageBase::Attributes _nextStorageAttrs;
    /// The current upload request's attributes.
    /// Updated after saving and merged with 'last' when upload fails.
    StorageBase::Attributes _currentStorageAttrs;
    /// The last upload request's attributes. Re-used to retry after failure.
    /// Updated right before uploading.
    StorageBase::Attributes _lastStorageAttrs;

    /// URL-based key. May be repeated during the lifetime of WSD.
    const std::string _docKey;
    /// Short numerical ID. Unique during the lifetime of WSD.
    const std::string _docId;
    std::string _uriJailed;
    std::string _uriJailedAnonym;
    AdditionalFilePaths _additionalFileUrisJailed;
    std::string _jailId;
    std::string _filename;

    std::string _closeReason;
    std::string _renameFilename; ///< The new filename to rename to.
    std::string _renameSessionId; ///< The sessionId used for renaming.
    std::string _lastEditingSessionId; ///< The last session edited, for auto-saving.

    std::string _configId;

    bool _extensionsStarted = false;

    // configId for the user-level preset stream; empty when no integrator userSettingsUri is in
    // play:
    std::string _userConfigId;
    /// Where this document's configuration was read from, so it can be read again.
    std::string _userSettingsUri;

    std::shared_ptr<ChildProcess> _childProcess;

    /// =PY() requests of this document. Broker thread only. Unused, but present, when
    /// python compute is disabled or in the mobile build, so the class has the same members.
    struct PythonComputeQueued
    {
        std::string id;
        std::string json;
    };
    std::unordered_map<std::string, std::weak_ptr<http::Session>> _pythonComputeInFlight;
    std::deque<PythonComputeQueued> _pythonComputeQueue;

#if (defined(ENABLE_PYTHON_COMPUTE) && ENABLE_PYTHON_COMPUTE) && !MOBILEAPP
    void startPythonCompute(std::string id, std::string json);
    void finishPythonCompute(const std::string& id);
    void replyPythonComputeError(const std::string& id, const std::string& error);
    /// Cancels every request; called when teardown starts.
    void shutdownPythonCompute();
#endif

    /// The current CheckFileInfo request, if any.
    std::shared_ptr<CheckFileInfo> _checkFileInfo;

    /// A view's access check after a security-label change.
    struct AccessCheck
    {
        std::shared_ptr<CheckFileInfo> request; ///< Null until started, and between retries.
        std::chrono::steady_clock::time_point notBefore; ///< When to (re)start it.
        unsigned attempts = 0; ///< How many requests got no answer, or a transient one.
    };

    /// The access checks in progress, by session id.
    std::map<std::string, AccessCheck> _accessChecks;

#if !MOBILEAPP
    /// The open questions to the file plugin about users who join, by session id.
    std::map<std::string, std::unique_ptr<FilePlugin::Question>> _joinQuestions;

    /// The security label changes that the file plugin is told of, until it answers.
    std::map<std::uint64_t, std::unique_ptr<FilePlugin::Question>> _labelQuestions;
    std::uint64_t _labelQuestionCount = 0;

    /// A new security label that the kit of a session asks about, which waits for the file
    /// plugin until it is allowed.
    struct LabelRequest
    {
        std::uint32_t id = 0;
        /// The label asked for, as the JSON object that the kit sends.
        std::string label;
        std::unique_ptr<FilePlugin::Question> question;
        bool allowed = false;
    };

    /// The latest label request of each session, by session id, until the label is applied.
    std::map<std::string, LabelRequest> _labelRequests;

    /// A session that waits for its user to sign in through the file plugin.
    struct SignInWait
    {
        std::shared_ptr<ClientSession> session;
        std::string userId; ///< The user that the WOPI host named.
        std::string redirect; ///< Where the identity provider sends the sign-in window back.
        std::string postMessageOrigin; ///< The PostMessageOrigin of CheckFileInfo, or empty.
        std::string wopiBaseFileName; ///< The name of the document in storage.
        std::function<void(FilePlugin::Access, bool)> onSignedIn;
        int attempts = 0; ///< How often the user started to sign in.
        std::string state; ///< The state parameter of the sign-in that runs, or empty.
        std::string pending; ///< What the plugin needs again to finish that sign-in.
        std::unique_ptr<FilePlugin::Question> question;
        /// When the session stops waiting, signed in or not, or empty for no limit.
        std::chrono::steady_clock::time_point deadline;
        bool again = false; ///< The session has the document, and its user has to sign in again.
    };

    /// The sessions that wait for their user to sign in through the file plugin, by session id.
    std::map<std::string, SignInWait> _signInWaits;

    /// Adds session to the sessions that wait, without starting its sign-in. again says that
    /// the session has the document.
    void addSignInWait(const std::shared_ptr<ClientSession>& session, const std::string& userId,
                       const std::string& redirect, const std::string& postMessageOrigin,
                       const std::string& wopiBaseFileName, bool again,
                       std::function<void(FilePlugin::Access, bool)> onSignedIn);
    /// Asks the user of session, which has the document, to sign in again, and then uploads
    /// the document when it is not in storage.
    void signInAgainThroughFilePlugin(const std::shared_ptr<ClientSession>& session);
    void answerFilePluginSignInAgain(const std::shared_ptr<ClientSession>& session,
                                     FilePlugin::Access access);
    /// Starts a new sign-in for the session with sessionId, after a failed one when retry.
    void startFilePluginSignIn(const std::string& sessionId, bool retry);
    void answerFilePluginSignInStart(const std::string& sessionId, bool retry,
                                     FilePlugin::Access access,
                                     const FilePlugin::SignInWindow& window);
    void answerFilePluginSignInFinish(const std::string& sessionId, FilePlugin::Access access);
    /// Ends the sign-in of the session with sessionId and gives its onSignedIn Failed, and
    /// documentEnds. The session waits on until it is removed, so that removing it decides about
    /// the document.
    void failFilePluginSignIn(const std::string& sessionId, bool documentEnds = false);
    /// Fails every sign-in that still waits, because the document ends.
    void failFilePluginSignIns();
    /// Fails the sign-ins that are past their deadline at now.
    void expireFilePluginSignIns(std::chrono::steady_clock::time_point now);
    /// Stops the session with sessionId from waiting, and gives its onSignedIn Allowed.
    void allowFilePluginSignIn(const std::string& sessionId);
#endif // !MOBILEAPP

    /// Whether a session waits for its user to sign in through the file plugin.
    bool hasSignInWaits() const
    {
#if !MOBILEAPP
        return !_signInWaits.empty();
#else
        return false;
#endif
    }

    /// Security-label changes are numbered, so that we know which of them a file holds.
    /// The latest change, the one current when the last save was asked for, the one in the
    /// last saved file, the one in the file being uploaded, and the last one checked.
    unsigned _labelGeneration = 0;
    unsigned _labelGenerationInSave = 0;
    unsigned _labelGenerationSaved = 0;
    unsigned _labelGenerationUploading = 0;
    unsigned _labelGenerationChecked = 0;

    /// The latest change that removed the security label, or zero when none did.
    unsigned _labelGenerationRemoved = 0;

    /// The view that changed the security label last, or null when it has closed.
    std::weak_ptr<ClientSession> _labelSession;
    std::shared_ptr<PresetsInstallTask> _asyncInstallTask;

    std::shared_ptr<DocumentBrokerPoll> _poll;

    /// Held by the thread that runs _poll.
    ThreadRole _pollThread;

    /// The current upload request, if any.
    /// For now we can only have one at a time.
    std::unique_ptr<UploadRequest> _uploadRequest;

    /// The current lock-state update request, if any.
    std::unique_ptr<LockStateUpdateRequest> _lockStateUpdateRequest;

    std::unique_ptr<StorageBase> _storage;

    /// The Quarantine manager.
    std::unique_ptr<Quarantine> _quarantine;

    std::unique_ptr<TileCache> _tileCache;

    /// Cached slide layer for slideshow
    SlideLayerCacheMap _slideLayerCache;

    /// One slide rendering that the kit was asked for and has not finished yet.
    struct PendingSlideRender
    {
        /// The getslide request that asked for this rendering.
        std::string request;

        /// The views that asked for the same rendering while the kit was working on it.
        std::vector<std::weak_ptr<ClientSession>> waiters;

        /// True once the document changed while the kit was working on this rendering, which
        /// leaves its layers showing the document as it was before the change.
        bool outdated = false;
    };

    /// The slide renderings the kit is working on, under the cache key of each rendering.
    Util::UnorderedStringMap<PendingSlideRender> _pendingSlideRenders;

    std::unique_ptr<LockContext> _lockCtx;

    std::chrono::steady_clock::time_point _lastNotifiedActivityTime;

    /// Time of the last interactive event received.
    std::chrono::steady_clock::time_point _lastActivityTime;

    /// Time of the last interactive event that very likely modified the document.
    std::chrono::steady_clock::time_point _lastModifyActivityTime;

    std::chrono::steady_clock::time_point _createTime;
    std::chrono::milliseconds _loadDuration;
    std::chrono::milliseconds _wopiDownloadDuration;

    Util::LoadTimings _loadTimings;
    bool _firstTileSent = false;
    bool _loadStampsSent = false;
    /// App builds: the version store still owes a copy of the file as opened.
    bool _snapshotBeforeFirstWrite = false;

    /// Versioning is used to prevent races between
    /// painting and invalidation.
    std::atomic<int> _tileVersion;

    int _cursorPosX;
    int _cursorPosY;
    int _cursorWidth;
    int _cursorHeight;

    int _debugRenderedTileCount;

    // Relevant only in the mobile apps
    const unsigned _mobileAppDocId;

    /// True while the document has no client sessions on purpose. The app sets it from
    /// its own thread before it drops the last view, so it is read atomically.
    std::atomic<bool> _detached;

    /// Where the last view to leave this document was looking.
    ViewPosition _lastViewPosition;

    ChildType _type;

    /// The main state of the document.
    DocumentState _docState;

    std::atomic<bool> _migrateMsgReceived = false;

    std::atomic<bool> _isModified;

    std::atomic<bool> _stop;

    /// Set to true when document changed in storage and we are waiting
    /// for user's command to act.
    bool _documentChangedInStorage;

    /// Whether a /cool/collab client uploaded the document changed in storage (only meaningful
    /// while _documentChangedInStorage is set).
    bool _documentChangedInStorageByCollab;

    /// Whether the user asked that the next saved file replaces the one in storage.
    bool _forceUploadAfterSave;

    /// Whether the file saved for the forced upload is on disk and waits for its upload.
    bool _forceUploadOfSavedFile;

    /// The number of saves sent while another save ran, whose results have not come yet. Their
    /// results come after the result of the running save, in the order the saves were sent.
    std::size_t _savesWaitingInKit;

    /// The sessions whose save results were skipped, or whose saves were not sent because a save
    /// ran, since the last save result was handled.
    std::vector<std::string> _sessionsOfSkippedSaves;

    /// Whether we know that our last upload did not reach storage. When we do,
    /// any change in storage is somebody else's. When we don't, our own upload
    /// may have landed and we have to work out which version storage holds.
    bool _lastUploadDefinitelyFailed;

    /// The modified time of the document's file that was last refused, by the host with 428
    /// (Precondition Required) or by the file plugin, or the epoch when there is none. A file with
    /// this time or an older one is not sent again.
    std::chrono::system_clock::time_point _refusedUploadFileTime;

    /// True while the upload in flight, or the last one, uses an access token that has expired or
    /// that the host has rejected.
    bool _lastResortUpload;

    /// True when the last upload used an expired or rejected access token and failed.
    bool _lastResortUploadFailed;

    /// True when an upload of the document was asked for and could not start, as another upload ran
    /// or uploads were throttled after a failure. The file saved for it waits on disk.
    bool _uploadWaiting;

    /// True when the waiting upload was asked for with force.
    bool _uploadWaitingForced;

    /// Base64 SHA-256 of the bytes of our last upload, taken only when its fate
    /// is unknown and we may have to recognise them in storage. Empty otherwise.
    std::string _lastUploadedFileHash;

    /// Earliest time at which we may ask storage what it holds after an upload
    /// failure. Set ahead of now only when the upload got no response, to give
    /// a host that is still writing our bytes time to finish. Default-constructed
    /// (the clock's epoch) when there is nothing to wait for.
    std::chrono::steady_clock::time_point _checkFileInfoNotBefore;

    /// When the user's settings, saved by the kit, are to go up: a moment after
    /// the first save of a series, so that a quick series, such as words added
    /// one after the other, goes up once. Default-constructed when nothing is
    /// waiting.
    std::chrono::steady_clock::time_point _userConfigUploadDue;

    // When the names of the users who edit a local copy change at the end of a grace period (or the
    // default value when they do not):
    std::chrono::steady_clock::time_point _localEditorsExpiry;

    /// True for file that COOLWSD::IsViewFileExtension return true.
    /// These files, such as PDF, don't have a reliable ModifiedStatus.
    bool _isViewFileExtension;

    /// True when the document was loaded from a hybrid PDF. The file has a view-only extension, but
    /// the document is editable.
    bool _isHybridPDF = false;

    /// True when the document was loaded from a PDF that a save cannot write back as it was, such
    /// as one whose permissions deny changes. Every view of it is read-only, without comments.
    bool _isViewOnlyPDF = false;

    bool _isViewSettingsUpdated;

    /// True iff the config per_document.always_save_on_exit is true.
    const bool _alwaysSaveOnExit : 1;

    /// True iff the config per_document.background_autosave is true.
    const bool _backgroundAutoSave : 1;

    const bool _backgroundManualSave : 1;

    /// True once any save of this document has failed, whether or not a later save succeeded.
    bool _anySaveEverFailed : 1;

    /// Unique DocBroker ID for tracing and debugging.
    static std::atomic<unsigned> DocBrokerId;
};

/// The broker of the open in-process document with this app-side identifier, or a null
/// pointer when no open document has it.
std::shared_ptr<DocumentBroker> findBrokerByMobileAppDocId(unsigned mobileAppDocId);

/// End a document that was left loaded with no views of its own. Does nothing when the
/// document is not in that state, because closing its last session ends it instead.
void closeDetachedDocument(unsigned mobileAppDocId);

#if MOBILEAPP
/// Stores one settings file the Options dialog has uploaded, and, when the engine is the
/// one that reads it, applies it to every open document, so a setting saved now takes
/// effect without reopening them. Called from the app's own thread.
void uploadAndApplySettings(const std::string& payload);

/// Deletes one settings file the Options dialog lists, by its path below the configuration
/// folder, and, when the engine is the one that reads it, applies that to every open document
/// the same way.
void deleteAndApplySettings(const std::string& relPath);
#endif

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
