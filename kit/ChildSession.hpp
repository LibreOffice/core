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

#include <common/FileUtil.hpp>
#include <common/Session.hpp>
#include <kit/Kit.hpp>
#include <kit/StateRecorder.hpp>
#include <kit/Watermark.hpp>

#include <chrono>
#include <mutex>
#include <optional>
#include <queue>
#include <set>
#include <string>
#include <string_view>
#include <vector>

class Document;
class ChildSession;

struct LogUiCommandsLine {
    std::chrono::steady_clock::time_point _timeStart;
    std::chrono::steady_clock::time_point _timeEnd;
    int _repeat = 0;
    int _undoChange = 0;
    std::string _cmd;
    std::string _subCmd;
};

class LogUiCommands {
public:
    ChildSession& _session;
    int _lastUndoCount = 0;
    const StringVector* _tokens;
    LogUiCommands(ChildSession& session, const StringVector* tokens);
    LogUiCommands(ChildSession& session) : _session(session),_tokens(nullptr) {}
    ~LogUiCommands();
    void logSaveLoad(std::string cmd, const std::string & path, std::chrono::steady_clock::time_point timeStart);
private:
    std::weak_ptr<COKitDocument> _document;
    // list the commands to log here.
    std::set<std::string> _cmdToLog = {
        "uno", "key", "mouse", "textinput", "removetextcontext",
        "paste", "insertfile", "dialogevent" };
    // list the the uno commands here, that are not to log. It will search these strings as a prefixes
    std::set<std::string> _unoCmdToNotLog = {
        ".uno:SidebarShow", ".uno:ToolbarMode" };
    void logLine(LogUiCommandsLine &line, bool isUndoChange=false);
};

enum class LokEventTargetEnum: std::uint8_t
{
    Document,
    Window
};

class SlideCompressor;

/// Represents a session to the WSD process, in a Kit process. Note that this is not a singleton.
class ChildSession final : public Session
{
public:
    static bool NoCapsForKit;

    /// Create a new ChildSession
    /// jailId The JailID of the jail root directory,
    //         used by downloadas to construct jailed path.
    ChildSession(
        const std::shared_ptr<ProtocolHandlerInterface> &protocol,
        const std::string& id,
        const std::string& jailId,
        const std::string& jailRoot,
        Document& document);
    virtual ~ChildSession();

    void cancelPendingProxyCalls();

    bool getStatus();
    bool getPartStatus();

    /// Starts a batch of core callbacks: a callback that changes the status then only notes it.
    void beginCallbackBatch() { _inCallbackBatch = true; }
    /// Ends the batch, and sends the status once if a callback of the batch changed it, unless
    /// sendStatus is false because the document is stopping.
    void endCallbackBatch(bool sendStatus);

    int getViewId() const { return _viewId; }
    void setViewId(const int viewId) { _viewId = viewId; }
    const std::string& getCurrentPartId() const { return _currentPartId; }
    const std::string& getViewUserId() const { return getUserId(); }
    const std::string& getViewUserName() const { return getUserName(); }
    const std::string& getViewUserExtraInfo() const { return getUserExtraInfo(); }
    const std::string& getViewUserPrivateInfo() const { return getUserPrivateInfo(); }
    bool isRemoteLink() const { return _isRemoteLink; }
    bool isSecurityLabelApproval() const { return _isSecurityLabelApproval; }
    void updateSpeed();
    std::size_t getSpeed();
    bool isDocLoaded() const { return _isDocLoaded; }

    /// Whether this view has entered the correct password to modify the document.
    bool isDocPasswordToModifyEntered() const { return _isDocPasswordToModifyEntered; }

    void loKitCallback(COKitCallbackType type, const std::string& payload);

    /// Initializes the watermark support, if enabled and required.
    /// Returns true if watermark is enabled and initialized.
    bool initWatermark()
    {
        if (hasWatermark())
        {
            _docWatermark = std::make_shared<Watermark>(getLOKitDocument(), getWatermarkText(),
                                                        getWatermarkOpacity());
        }

        return _docWatermark != nullptr;
    }

    const std::shared_ptr<Watermark>& watermark() const { return _docWatermark; };

    bool sendTextFrame(const char* buffer, std::size_t length) override
    {
        if (_docManager == nullptr)
        {

            LOG_TRC("No DocManager; dropping message to client-"
                    << getId() << ": " << std::string_view(buffer, length));

            return false;
        }
        const auto msg = "client-" + getId() + ' ' + std::string(buffer, length);
        return _docManager->sendFrame(msg, WSOpCode::Text);
    }

    bool sendBinaryFrame(const char* buffer, std::size_t length) override
    {
        if (_docManager == nullptr)
        {
            LOG_TRC("No DocManager; dropping binary to client-" << getId());

            return false;
        }
        const auto msg = "client-" + getId() + ' ' + std::string(buffer, length);
        return _docManager->sendFrame(msg, WSOpCode::Binary);
    }

    bool sendProgressFrame(const char* id, const std::string& jsonProps,
                           const std::string& forcedID = "");

    using Session::sendTextFrame;

    bool getClipboard(const StringVector& tokens);

    void resetDocManager()
    {
        disconnect();
        cancelPendingProxyCalls();
        _docManager = nullptr;
    }

    // Only called by kit.
    void setCanonicalViewId(CanonicalViewId viewId) { _canonicalViewId = viewId; }

    CanonicalViewId getCanonicalViewId() const { return _canonicalViewId; }

    void setViewRenderState(const std::string& state) { _viewRenderState = state; }

    bool getDumpTiles() const { return _isDumpingTiles; }

    void setDumpTiles(bool dumpTiles) { _isDumpingTiles = dumpTiles; }

    const std::string& getViewRenderState() const { return _viewRenderState; }

    TilePrioritizer::Priority getTilePriority(const TileDesc &desc) const;

    void saveLogUiBackground();

    /// One "download as" export: where in the jail the copy is written, the format and
    /// filter options to write it in, and the id and file name the client's reply has to
    /// carry back.
    struct DownloadAsRequest
    {
        FileUtil::DownloadJailPath _path;
        std::string _id;
        std::string _filename;
        std::string _format;
        std::string _filterOptions;
    };

    /// Writes the given pages of this document out here and sends them to the client in an
    /// exportslides frame. pages is a list of part ids or of slide identifiers, and an empty
    /// list writes every page.
    bool exportSlidesHere(const std::string& pages);

    /// Writes the given pages out in a forked child and sends them once it is done. Returns
    /// false when no child could be forked, and the export has then not started. ended runs
    /// in this process once the export is over, whichever way it ended.
    bool exportSlidesBackground(const std::string& pages, const std::function<void()>& ended);

private:
    /// Sends the status after a callback that changed it, or notes it during a batch.
    void updateStatusAfterCallback();

    /// Reply to the client for the export that ran in a forked process.
    void sendBackgroundDownloadAsResult(bool success);

    /// Run the export that was handed to a forked process here instead, because core asked
    /// the person something that only this process can put in front of them.
    void downloadAsInForeground();

    /// Parses the "load" command as coolwsd writes it for the kit.
    void parseLoadCommand(const StringVector& tokens, std::string& part);
    /// Adds the signing certificates of a signatureconfig load option to the user private info.
    void applySignatureConfig(const std::string& signatureData);
    bool loadDocument(const StringVector& tokens);
    bool saveDocumentBackground(const StringVector &tokens);

    bool getCommandValues(const StringVector& tokens);

    bool clientZoom(const StringVector& tokens);
    bool clientVisibleArea(const StringVector& tokens);
    bool outlineState(const StringVector& tokens);

    /// Says whether this client wants to be told the mouse pointer the document asks for.
    bool reportMousePointer(const StringVector& tokens);

    /// Says whether this client moves the cell cursor and selects cells by itself.
    bool setLocalCellCursor(const StringVector& tokens);

    /// Marks the objects the client names, which it worked out from the geometry it holds. An
    /// empty list marks nothing, which is how the client asks for no selection at all.
    bool selectObjects(const StringVector& tokens);
    /// Converts the objects the client names to curves, polygons, contours or editable paths,
    /// and each new object keeps the id of the object it replaces.
    bool convertObjects(const StringVector& tokens);
    /// Deletes the objects the client names. The client is told when nothing is deleted.
    bool deleteObjects(const StringVector& tokens);
    /// Moves, adds and removes the points and weights of a drawing object's path which the client
    /// names, and leaves the rest of the path as it stands.
    bool setObjectPoints(const StringVector& tokens);

    /// Splits the open path of a drawing object into two objects at one of its points.
    bool splitObjectPath(const StringVector& tokens);

    /// Closes the path of a drawing object, or opens it, at one of its points where it names one.
    bool setObjectPathClosed(const StringVector& tokens);

    /// Reads the object id from the token after the command name, and makes this view the
    /// current one. Returns false and sends an error when the id is missing or the view is
    /// read-only.
    bool readObjectToChange(const StringVector& tokens, const std::string_view command,
                            unsigned long long& objectId);

    /// Reads the object id, the polygon and the point from the three tokens after the command
    /// name, and makes this view the current one. Returns false and sends an error when a token
    /// is missing or the view is read-only.
    bool readPointToChange(const StringVector& tokens, const std::string_view command,
                           unsigned long long& objectId, int& polygon, int& point);

    /// Moves one of the points a drawing object was given for a connector to tie itself to.
    bool setObjectGluePoint(const StringVector& tokens);

    /// Gives a drawing object a new point for a connector to tie itself to.
    bool insertObjectGluePoint(const StringVector& tokens);

    /// Takes one of the points a drawing object was given for a connector to tie itself to away.
    bool deleteObjectGluePoint(const StringVector& tokens);

    /// Sets the way a connector leaves a drawing object at one of the points it was given.
    bool setObjectGluePointWayOut(const StringVector& tokens);

    /// Sets what a point a drawing object was given is anchored to.
    bool setObjectGluePointAnchor(const StringVector& tokens);

    /// Gives the drawing objects the client names the mapping they are to be drawn by, which
    /// moves, scales or turns them.
    bool setObjectTransform(const StringVector& tokens);

    /// Moves one of the points a custom shape is shaped by.
    bool setObjectControlPoint(const StringVector& tokens);
    bool setObjectHandle(const StringVector& tokens);
    bool cropObject(const StringVector& tokens);
    /// Operates a form control of the page the way a person using it does: presses a button,
    /// sets the state of a check box, checks an option button, types the text of a field,
    /// selects the entries of a list, moves a scroll bar or a spin button, spins a field, sets
    /// a date.
    bool formControl(const StringVector& tokens);
    /// Selects a range of cells of a table, or no cell where the first column is below 0.
    bool selectCells(const StringVector& tokens);
    bool setConnectorEnd(const StringVector& tokens);
    bool downloadAs(const StringVector& tokens);
    /// Whether core will put a question to the person while writing the document out in
    /// this format.
    bool exportRaisesDialog(const std::string& format);
    /// Add the password the document was opened with to the arguments of a save. False when the
    /// document has no password.
    bool addPasswordArguments(Poco::JSON::Object::Ptr& arguments) const;
    /// Write a copy of the document to a path in the jail, without adopting it.
    bool exportCopy(const std::string& path, const std::string& format,
                    const std::string& filterOptions);
    bool downloadAsBackground(const DownloadAsRequest& request);
    /// Export in this process, holding off everything else on the document while it runs.
    bool downloadAsHere(const DownloadAsRequest& request);
    void sendDownloadAsResult(const DownloadAsRequest& request, bool success);
    bool getChildId();
    bool getTextSelection(const StringVector& tokens);
    bool setClipboard(const StringVector& tokens);
    std::string getTextSelectionInternal(const std::string& mimeType);
    bool paste(const char* buffer, std::size_t length, const StringVector& tokens);
    bool insertPastedGif(const char* data, std::size_t size);
    /// Embeds the pictures and media of a text/uri-list that this process
    /// can read, in one undo step. Returns how many went in.
    std::size_t insertReadableFiles(std::string_view uriList);
    /// The insertfilelist message: a dropped text/uri-list after the first line.
    bool insertFileList(const char* buffer, std::size_t length, const StringVector& tokens);
    /// True when a pasted file list went in, so the paste stops here.
    bool pasteFileList();
    std::string writeFileToJail(const std::string& path, const char* data, std::size_t size);
    void postInsertCommand(const std::string& type, const std::string& url, int multimedia_width,
                           int multimedia_height);
    bool insertFile(const StringVector& tokens);
    bool setVideoPoster(const StringVector& tokens);
    /// Writes the given pages of this document out as a presentation staged in its own jail.
    bool exportSlides(const StringVector& tokens);
    /// A new directory for one slide export to write in, or an empty string when none could be
    /// made.
    std::string createSlideExportDirectory();
    /// Writes the pages out to the presentation file in directory. Returns whether it was
    /// written.
    bool writeSlides(const std::string& pages, const std::string& directory);
    /// Sends the presentation in directory to the client, or the failure when written is false
    /// or the file is no answer, and removes the directory.
    bool sendWrittenSlides(bool written, const std::string& directory);
    bool slideImportInsert(const StringVector& tokens);
    bool slideLink(const StringVector& tokens);
    bool slideLinkList();
    bool slideLinkUpdate(const StringVector& tokens);
    bool slideLinkBreak(const StringVector& tokens);
    /// Keeps a source document in the document, or keeps it no more.
    bool slideLinkKeepSource(const StringVector& tokens);
    /// The links of the document to the slides and the sections of other documents, as the JSON
    /// body of a slidelinks: message. A document that reports none gives an empty list.
    std::string getSlideLinksJson();
    bool linkedFile(const StringVector& tokens);
    bool linkedFileSource(const StringVector& tokens);
    bool linkedFileRelink(const StringVector& tokens);
    bool linkedFileMoved(const StringVector& tokens);
    /// The files that sections of the document link to, as the JSON body of a linkedfiles:
    /// message. A document that reports none gives an empty list.
    std::string getLinkedFilesJson();
    /// The linked files a REFRESH_LINKED_FILES request names, in the form of getLinkedFilesJson().
    std::string getLinkedFilesToRefreshJson(const Poco::JSON::Object::Ptr& requestObject);
    bool keyEvent(const StringVector& tokens, LokEventTargetEnum target);
    bool extTextInputEvent(const StringVector& tokens);
    bool dialogKeyEvent(const char* buffer, std::size_t length, const std::vector<std::string>& tokens);
    bool mouseEvent(const StringVector& tokens, LokEventTargetEnum target);
    bool gestureEvent(const StringVector& tokens);
    bool dialogEvent(const StringVector& tokens);
    bool completeFunction(const StringVector& tokens);
    bool unoCommand(const StringVector& tokens);
    bool unoSignatureCommand(std::string_view commandName);
    /// Adds the SignatureCert/SignatureKey properties from the session's user
    /// private info to the given UNO command arguments. Returns true if both
    /// were present and added.
    bool addSignatureArguments(Poco::JSON::Object::Ptr& argumentsObj);
    bool editWithPassword(const StringVector& tokens);
    bool setSessionReadOnly();
    /// A read-only view may also neither change comments nor manage tracked changes.
    void setLOKitViewReadOnly(bool readOnly);
    bool selectText(const StringVector& tokens, LokEventTargetEnum target);
    bool selectGraphic(const StringVector& tokens);
    bool setInPlaceObjectArea(const StringVector& tokens);
    bool renderNextSlideLayer(SlideCompressor& scomp, unsigned width, unsigned height,
                              double devicePixelRatio, bool& done, const std::string& cacheKey,
                              bool isCompressed);
    bool renderSlide(const StringVector& tokens);
    /// Reads the window id in tokens[1], which is 0 when there is no such token. Sends an error
    /// and returns false when the id is not a number that fits in 32 bits.
    bool getWindowId(const StringVector& tokens, unsigned& winId);
    bool renderWindow(const StringVector& tokens);
    /// Paints the area of the document given in twips into an image of the given pixel size and
    /// encodes that image as PNG into png. The image is of the part with the identifier partId,
    /// or of the part the view shows when partId is empty. preview is true when the image is a
    /// small preview of the part rather than a tile of the editing viewport. Returns false when
    /// the image could not be encoded.
    bool renderToPng(int width, int height, int xTwips, int yTwips, int widthTwips, int heightTwips,
                     const std::string& partId, bool preview, std::vector<char>& png);
    /// Writes a PNG thumbnail of the document, named after basePath, for every size the host
    /// asked for, after deleting the thumbnails of an earlier save under those names. Nothing
    /// is written when the host asked for no sizes, when the document is password protected,
    /// when the session has a watermark, or when the view of a presentation shows the notes or
    /// handout pages. A failure is logged and leaves the document alone.
    void renderThumbnails(const std::string& basePath);
    bool resizeWindow(const StringVector& tokens);
    bool resetSelection(const StringVector& tokens);
    bool saveAs(const StringVector& tokens);
    bool exportAs(const StringVector& tokens);
    bool setClientPart(const StringVector& tokens);
    bool selectClientPart(const StringVector& tokens);
    bool moveSelectedClientParts(const StringVector& tokens);
    bool setPage(const StringVector& tokens);
    bool sendWindowCommand(const StringVector& tokens);
    /// Compress data with zstd and send it as a binary frame: the
    /// newline-terminated name header followed by the compressed bytes.
    /// Returns false if the data could not be compressed and sent.
    bool sendZstdFrame(std::string_view headerName, const char* data, size_t size);

public:
    /// The frame a zstd-compressed payload travels in: the header name, then the compressed
    /// bytes. Empty when the compression failed.
    static std::vector<char> zstdFrame(std::string_view headerName, const char* data, size_t size);

    /// True when a vector primitives response served this session the part with the given id.
    bool holdsVectorPart(const std::string& partId) const
    {
        return _vectorParts.contains(partId);
    }

    /// Takes the part with the given id out of the parts this session holds. Returns true when
    /// the session held it.
    bool dropVectorPart(const std::string& partId) { return _vectorParts.erase(partId) != 0; }

    /// The ids of the parts that vector primitives responses served this session and that it
    /// has not forgotten since.
    const std::set<std::string>& getVectorParts() const { return _vectorParts; }

    /// Sends a vector primitives delta: the compressed delta behind this session's own header
    /// line when there is one, otherwise the payload as a command values text frame.
    void sendVectorDelta(const std::vector<char>& compressed, std::string_view payload);

    /// True when this session holds vector parts and has not heard yet of the newest input
    /// applied.
    bool owesAppliedInputAnswer() const
    {
        return !_vectorParts.empty() && _inputSequence > _inputSequenceAnswered;
    }

    /// Sends inputapplied with the newest input applied, when this session owes that answer.
    /// Returns true when it sent the message.
    bool answerAppliedInput();

private:
    /// Drops the cursor events older than EventStorageInterval before now.
    void dropOldCursorEvents(std::chrono::steady_clock::time_point now);
    bool askSignatureStatus(const char* buffer, std::size_t length, const StringVector& tokens);
    bool renderShapeSelection(const StringVector& tokens);
    /// Paints the first 100 slides of a presentation or drawing into one PNG, the slides in rows
    /// from left to right, and sends it as a sendslidesheet: frame.
    bool renderSlideSheet();
    bool removeTextContext(const StringVector& tokens);
    bool setTextCursor(const StringVector& tokens);
    bool setCellCursor(const StringVector& tokens);
#if ENABLE_FEATURE_LOCK || ENABLE_FEATURE_RESTRICTION || ENABLE_DEBUG
    bool updateBlockingCommandStatus(const StringVector& tokens);
    std::string getBlockedCommandType(const std::string& command) const;
#endif
    bool handleZoteroMessage(const StringVector& tokens);
    bool formFieldEvent(const char* buffer, std::size_t length, const StringVector& tokens);
    bool contentControlEvent(const StringVector& tokens);
    bool filePickerResult(const StringVector& tokens);
    bool linkPickerResult(const StringVector& tokens);
    bool renderSearchResult(const char* buffer, std::size_t length, const StringVector& tokens);
    bool setAccessibilityState(bool enable);
    bool firstTileSent();
    bool getA11yFocusedParagraph();
    bool getA11yCaretPosition();
    bool setA11yCaretInCell(const StringVector& tokens);
    bool getPresentationInfo();
    bool executeScript(char const * buffer, std::size_t length, StringVector const & tokens);
    bool proxyReturn(char const * buffer, std::size_t length);
    bool getSlideSections();
    bool getSlideContentHashes();
    /// Has the content hash of every slide made anew when the document was saved in a forked
    /// child since the hashes were last made.
    void refreshSlideContentHashes();
    bool createVectorThumbnail(const StringVector& tokens);

    void rememberEventsForInactiveUser(COKitCallbackType type, const std::string& payload);
    /// Keeps a .uno:TextEditLocked state change for a user who is away, when it is one that user
    /// is told about on return.
    void rememberTextEditLockedForInactiveUser(const std::string& payload);

    virtual void disconnect() override;
    virtual bool _handleInput(const char* buffer, std::size_t length) override;

    static void dumpRecordedUnoCommands();

    std::shared_ptr<COKitDocument> getLOKitDocument() const
    {
        return _docManager->getLOKitDocument();
    }

    std::shared_ptr<COKit> getLOKit() const
    {
        return _docManager->getLOKit();
    }

    std::string getLOKitLastError() const
    {
        return _docManager->getLOKit()->getError();
    }

    void updateCursorPosition(const std::string &rect);
    void updateCursorPositionJSON(const std::string &payload);
    void noteInputSequence(const StringVector& tokens);
    std::string inputSequenceToken() const;
    std::string withInputSequence(const std::string& json) const;
    std::string getJailDocRoot() const;
    static std::string getZoomPercent(const std::string &payload);

public:
    // simple one line for priming
    std::string getActivityState()
    {
        std::stringstream ss;
        ss << "view: " << _viewId
           << ", session " << getId()
           << (isReadOnly() ? ", ro": ", rw")
           << ", user: '" << getUserNameAnonym() << "'"
              ", load" << (_isDocLoaded ? "ed" : "ing")
           << ", type: " << _docType
           << ", lang: " << getLang();
        return ss.str();
    }

    void dumpState(std::ostream& oss) override
    {
        Session::dumpState(oss);

        oss << "\n\tviewId: " << _viewId
            << "\n\tpartId: " << _currentPartId
            << "\n\tcursor: " << _cursorPosition.toString()
            << "\n\tcanonicalViewId: " << _canonicalViewId
            << "\n\tisDocLoaded: " << _isDocLoaded
            << "\n\tisDocPasswordToModifyEntered: " << _isDocPasswordToModifyEntered
            << "\n\tisRestrictedUser: " << _isRestrictedUser
            << "\n\tisRemoteLink: " << _isRemoteLink
            << "\n\tisSecurityLabelApproval: " << _isSecurityLabelApproval
            << "\n\tvectorParts: " << _vectorParts.size()
            << "\n\tinputSequence: " << _inputSequence
            << "\n\tinputSequenceAnswered: " << _inputSequenceAnswered
            << "\n\tdocType: " << _docType
            << "\n\tcopyingToClipboard: " << _copyToClipboard
            << "\n\tdocType: " << _docType
            // FIXME: _pixmapCache
            << "\n\texportAsWopiUrl: " << _exportAsWopiUrl
            << "\n\texportBlockedUI: " << _exportBlockedUI
            << "\n\tviewRenderedState: " << _viewRenderState
            << "\n\tisDumpingTiles: " <<_isDumpingTiles
            << "\n\tclientVisibleArea: " << _clientVisibleArea.toString()
            << "\n\thasURP: " << _hasURP
            << "\n\tURPContext?: " << (_urpContext == nullptr)
            << "\n\tpendingProxyCallIds: " << pendingProxyCallCount()
            << "\n\tbackgroundDownloadAs: "
            << (_downloadAs ? _downloadAs->_path.tmpDir : std::string("none"))
            << "\n\tthumbnailSizes:";
        for (const auto& [width, height] : _thumbnailSizes)
            oss << ' ' << width << 'x' << height;
        oss << '\n';

        _stateRecorder.dumpState(oss);
    }

private:
    const std::string _jailId;
    const std::string _jailRoot;
    Document* _docManager;

    std::shared_ptr<Watermark> _docWatermark;

    std::queue<std::chrono::steady_clock::time_point> _cursorInvalidatedEvent;
    static constexpr std::chrono::seconds EventStorageInterval{ 15 };

    /// View ID, returned by createView() or 0 by default.
    int _viewId;

    /// True while Document::drainCallbacks handles the queued callbacks.
    bool _inCallbackBatch = false;
    /// A callback of the current batch changed the status, so it is sent when the batch ends.
    bool _statusPending = false;

    /// The currently visible part, by the identifier the client uses: the page's
    /// GUID as a braced string for a presentation or drawing document, the part
    /// index in decimal form for the other document types. Empty before any part
    /// is known.
    std::string _currentPartId;

    /// Last known position of a cursor for prioritizing rendering
    Util::Rectangle _cursorPosition;

    /// Whether document has been opened successfully
    bool _isDocLoaded;

    /// Whether this view has entered the correct password to modify the document
    bool _isDocPasswordToModifyEntered;

    /// Whether the user of this view is restricted, as the last blockingcommandstatus said.
    bool _isRestrictedUser = false;

    /// True when another document reads this one through this view, to show and copy its slides.
    bool _isRemoteLink = false;

    /// True when coolwsd asks the file plugin about each new security label before it applies.
    bool _isSecurityLabelApproval = false;

    /// The ids of the vector parts a primitives response served this session. A client that
    /// holds a part draws the document from primitives, and one that holds none draws it from
    /// bitmap tiles.
    std::set<std::string> _vectorParts;
    /// The sequence number of the newest textinput, key, mouse, removetextcontext or textcursor
    /// message applied to the document, 0 before any.
    int _inputSequence = 0;
    /// The input sequence that the last inputapplied message named, 0 before the first.
    int _inputSequenceAnswered = 0;

    std::string _docType;

    /// The pixel sizes, as (width, height), of the boxes the thumbnails of the document are
    /// rendered to fit in with each upload. Empty when the host wants no thumbnails.
    std::vector<std::pair<int, int>> _thumbnailSizes;

    StateRecorder _stateRecorder;

    /// If we are copying to clipboard.
    bool _copyToClipboard;

    std::vector<uint64_t> _pixmapCache;

    /// How many sessions / clients we have
    static size_t NumSessions;

    /// stores wopi url for export as operation
    std::string _exportAsWopiUrl;

    /// Whether "PENDING" blocked the UI for an export.
    bool _exportBlockedUI = false;

    /// stores info about the view
    std::string _viewRenderState;

    /// the canonical id unique to the set of rendering properties of this session
    CanonicalViewId _canonicalViewId;

    /// whether we are dumping tiles as they are being drawn
    bool _isDumpingTiles;

    Util::Rectangle _clientVisibleArea;

    void* _urpContext;

    /// whether there is a URP session created for this ChildSession
    bool _hasURP;

    /// The export running in a forked process, empty when none is.
    std::optional<DownloadAsRequest> _downloadAs;

    /// The IDs of the proxy calls that this session sent to its client, whose results have not
    /// arrived yet:
    std::mutex _pendingProxyCallIdsMutex;
    std::set<std::string> _pendingProxyCallIds;

    // When state is added - please update dumpState above.

    std::size_t pendingProxyCallCount() {
        std::scoped_lock lock(_pendingProxyCallIdsMutex);
        return _pendingProxyCallIds.size();
    }

    friend class LogUiCommands;
    int _lastUiCmdLinesLoggedCount = 0;
    LogUiCommandsLine _lastUiCmdLinesLogged[2];
    std::chrono::steady_clock::time_point _logUiSaveBackGroundTimeStart;
    std::chrono::steady_clock::time_point _logUiDownloadBackGroundTimeStart;
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
