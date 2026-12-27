// -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*-
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include <config.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <cwctype>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <optional>
#include <regex>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

#include <Windows.h>
#include <appmodel.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <fcntl.h>
#include <io.h>
#include <ole2.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <shobjidl.h>
#include <shobjidl_core.h>

#include <wincodec.h>
#include <wincred.h>
#include <wincrypt.h>
#include <winhttp.h>

#include <WebView2.h>
#include <WebView2EnvironmentOptions.h>

#include <wrl.h>
#include <wrl/ftm.h>
#include <wil/com.h>

#include <Poco/AutoPtr.h>
#include <Poco/DOM/DOMParser.h>
#include <Poco/DOM/Document.h>
#include <Poco/DOM/Element.h>
#include <Poco/DOM/NodeList.h>
#include <Poco/File.h>
#include <Poco/FileStream.h>
#include <Poco/JSON/Array.h>
#include <Poco/MemoryStream.h>
#include <Poco/Path.h>
#include <Poco/SAX/InputSource.h>
#include <Poco/StringTokenizer.h>

#include <common/AIHttpTransport.hpp>
#include <common/Clipboard.hpp>
#include <common/CODAConfig.hpp>
#include <common/Common.hpp>
#include <common/DraftStore.hpp>
#include <common/EditorFrameForm.hpp>
#include <common/EditorFrameMessages.hpp>
#include <common/EditorFrameScripts.hpp>
#include <common/FailurePage.hpp>
#include <common/FileExtensions.hpp>
#include <common/FileUtil.hpp>
#include <common/HyperlinkPolicy.hpp>
#include <common/JsonUtil.hpp>
#include <common/LangUtil.hpp>
#include <common/Protocol.hpp>
#include <common/Log.hpp>
#include <common/MobileApp.hpp>
#include <common/NumUtil.hpp>
#include <common/RecentFiles.hpp>
#include <common/RecoveredCopy.hpp>
#include <common/RecoveredDocuments.hpp>
#include <common/SettingsPageMessages.hpp>
#include <common/SettingsStorage.hpp>
#include <common/StringVector.hpp>
#include <common/Uri.hpp>
#include <common/Util.hpp>
#include <kit/EngineLibrary.hpp>
#include <net/FakeSocket.hpp>
#include <wsd/Extensions.hpp>
#include <wsd/COOLWSD.hpp>
#include <wsd/DocumentBroker.hpp>
#include <wsd/RequestDetails.hpp>

#include "CrashReport.hpp"
#include "Resource.h"
#include "windows.hpp"

extern std::map<std::string, std::shared_ptr<DocumentBroker>> DocBrokers;
extern std::mutex DocBrokersMutex;

// Note that all pathnames in this code that are plain narrow strings (std::string) are in UTF-8 and
// can thus *not* be used for actual file system operations. They must always be converted to UTF-16
// first with Util::string_to_wide_string(). URIs one the other hand are valid as such as narrow
// strings.

enum class DocumentType
{
    TEXT,
    SPREADSHEET,
    PRESENTATION,
    DRAWING,
};

// NEW is a draft: a document that the app made, which has no file that the user chose yet. Its file
// is in the drafts folder until the first Save As, see common/DraftStore.hpp.
enum class DocumentMode { EDIT, NEW, STARTER, CLOUD_ACCOUNT };

struct FilenameAndUri
{
    // Just the basename (and extension), without folder
    std::string filename;

    // Complete file: URI
    std::string uri;

    // The document opens in edit mode rather than read-only, the first time its page loads.
    bool startsInEditMode = false;
};

// One open document, shown as a tab of the tabbed window. The starter backstage is a tab too, at
// most one in each window. The presenter console is the only document of a window of its own.
struct DocumentTab
{
    int tabId = 0;
    // The window this document is shown in. A document can move to another window, and the
    // thread that forwards the engine's messages to the page reads this too.
    std::atomic<HWND> hWnd{ nullptr };
    // The presenter console this document opened, while it is presenting.
    HWND hConsoleWnd = 0;
    // For a presenter console, the document that opened it.
    int presentingTabId = 0;
    bool isConsole = false;
    int fakeClientFd = -1;
    int closeNotificationPipeForForwardingThread[2] = { -1, -1 };
    FilenameAndUri filenameAndUri;
    DocumentMode mode = DocumentMode::EDIT;
    int appDocId = 0;
    // The document kind the tab strip keys its icon and colour off: "writer",
    // "calc", "impress", "draw", "starter" or "other".
    std::string docType = "other";
    // The document holds changes that have not reached the file yet.
    bool isModified = false;
    // The close of the tab is posted, and the tab is not to be shown in the tab strip any more.
    bool leavingStrip = false;
    // A PNG image of what the document shows, sent by the page, or empty until the page has sent
    // one.
    std::string thumbnailPng;
    // The page has parsed its document and its stylesheets, so the WebView2 has something
    // styled to put on the screen. It stays hidden until then.
    bool hasContent = false;
    // The page agreed to the close, so the tab can go without asking it again.
    bool readyToClose = false;
    // For a secondary view of a document, from the debug tools, the tab of the first view. A
    // secondary view shares the appDocId of the first, and the document is the first view's.
    int firstViewTabId = 0;
    // The number in the window title of a secondary view. The first view is view 1.
    int viewNumber = 0;
    // The tabs of the secondary views of this document that are open.
    std::vector<int> secondaryViewTabIds;
    // The number in the window title of the next secondary view of this document.
    int nextViewNumber = 2;
    int docUnloadingRetries = 0;
    // The tab has no WebView2 of its own. The document stays loaded in the engine under appDocId,
    // with no session, until the tab gets a new WebView2.
    bool viewDiscarded = false;
    // The value of the activation counter when the tab was last brought to the front. The higher
    // the value, the more recently the user was on the tab.
    unsigned long long lastActiveTick = 0;
    // The GetTickCount64() value when the current WebView2 of the tab was asked for.
    ULONGLONG viewLiveSince = 0;
    // The live-view limit asked the page to save the document, and the answer has not come yet.
    bool dropWaitsForSave = false;
    // The live-view limit has asked the page to save the document since the tab was last brought
    // to the front.
    bool dropSaveAsked = false;
    // The page sent SAVESTARTED, and its SAVECOMPLETED or SAVEFAILED has not come yet.
    bool saveInFlight = false;
    // The user closed the document during that save, and the close goes once the save completes.
    bool closeWaitsForSave = false;
    // The session ends, and the page was asked to save the document. Its answer has not come yet.
    bool sessionEndWaitsForSave = false;
    // The draft is from an earlier run, or a page of the tab has had it before. The next page of
    // the tab cannot see whether the draft holds work, so it asks before the draft closes.
    bool draftMayHoldWork = false;
    // The Save As of the draft has started and has not ended: its dialog is open, or the engine
    // writes the file.
    bool draftSaveAsInFlight = false;
    // The close of the draft goes once that Save As has saved it.
    bool closeWaitsForSaveAs = false;
    // The user dismissed the notice that the file cannot be written, on a page of this tab.
    bool readOnlyNoticeDismissed = false;
    // The page of this tab is in edit mode.
    bool isInEditMode = false;
    wil::com_ptr<ICoreWebView2Controller> webViewController;
    wil::com_ptr<ICoreWebView2> webView;
    std::thread app2js;
    // The origin of the account window's first page, empty in any other window.
    std::string accountOrigin;
    // The id of the backstage account the account window was opened for, empty in any other window.
    std::string accountId;
    // The account window's sign-in window, while it is open.
    HWND signInWnd = nullptr;
    // The account window's Options window, while it is open.
    HWND settingsWnd = nullptr;
    // The engine's answers about sentence checking and translation, as JSON, by the name of their
    // query item.
    std::map<std::string, std::string> engineSettings;
    // The sign-in provider's origin from WebFinger or discovery, or empty. The account
    // window asks for it before its first page loads.
    std::string signInProvider;
    // The temporary copy of the remote document that the kit has open.
    std::string remoteCopyPath;
    bool isFirstPageLoaded = false;
    // The main frame's navigation has started and not completed.
    bool isNavigating = false;
    // True from a login accepted during the first page's load until that load ends.
    bool isLoadingAfterLogin = false;
    // The "Signing in" text over the account window, until the load after a login ends.
    HWND loginCover = nullptr;
    // The cover's font and the DPI it was made for. A closing window frees it with the tab.
    wil::unique_hfont loginCoverFont;
    UINT loginCoverDpi = 0;
    // The login was refused before the first page, and the window is closing.
    bool isLoginRefused = false;
    // The user refused a login from another address, so the window refuses the rest unasked.
    bool isOtherLoginRefused = false;
    // Logins posted to the login dialog that the user has not answered yet.
    int pendingLogins = 0;
    // window.open or a link in another account window opened this window.
    bool isOpenedByPage = false;
    // A page opened this window with no address.
    bool isOpenedEmpty = false;
    // A sign-in in a sign-in window reached the account's site.
    bool isSignedIn = false;
    std::string editorForm;
    std::string editorFormUrl;
    // The form's Origin header named the integrator. Nextcloud's says "null" (Referrer-Policy:
    // no-referrer), so then only a fresh frame takes the form: see putCodaPageIn.
    bool isEditorFormPosterKnown = false;
    std::set<std::string> editorOrigins;
    // The frame of an account window that shows CODA's editor
    // page, null in any other window.
    wil::com_ptr<ICoreWebView2Frame2> editorFrame;
    // The origin of the page in the editor frame, as of its latest message:
    std::string editorFrameOrigin;
    // The kept form that the editor frame's page came from, and where that form went (as the kept
    // form is replaced as soon as the integrator posts the next one):
    std::string frameForm;
    std::string frameFormUrl;
    // The origins whose documents open in the server's own editor, with the reason of each:
    std::map<std::string, std::string> serverEditorReasons;
    // The notice at the top of an account window, null until it first shows:
    HWND noticeWindow = nullptr;
    // Keeps the choice of the user not to see the current notice again:
    std::function<void()> dontShowNoticeAgain;
};

// One top-level window. It holds its documents in the order the tab strip shows
// them, and the window-wide state that belongs to none of them in particular.
struct WindowState
{
    HWND hWnd = 0;
    // The window shows documents as tabs, rather than being the starter backstage or a presenter
    // console.
    bool isTabbed = false;
    // The window holds a secondary view of a document, and newly opened documents do not go there.
    bool holdsSecondaryView = false;
    std::vector<int> tabIds;
    int activeTabId = 0;
    // The tab strip. It is created with the window and shown while the window holds a document.
    wil::com_ptr<ICoreWebView2Controller> stripController;
    wil::com_ptr<ICoreWebView2> stripWebView;
    bool stripIsVisible = false;
    bool stripHasContent = false;
    // The transparent window raised over the web view for the duration of a drag from the desktop,
    // and the drop target registered for it. Both are created when the first such drag arrives.
    HWND hOverlayWnd = 0;
    IDropTarget* dropTarget = nullptr;
    int numMonitors = 0;
    RECT originalRect;
    LONG originalStyle;
    bool isFullScreen = false;
    bool isPresFullScreen = false;
    // The window is closing: each tab that goes takes the next one with it.
    bool closingAll = false;
    // The GetTickCount64() value at which the pending run of the live-view limit is due, or 0
    // when no run is pending.
    ULONGLONG liveViewLimitDue = 0;
};

// Both keep their entries at a fixed address: the WebView2 completion handlers
// capture an entry by reference and run long after the container has grown.
static std::map<int, DocumentTab> documentTabs;
static std::map<HWND, WindowState> windows;

// The window that shows documents as tabs and that a newly opened document goes to. There can
// be several such windows once a tab has been moved out into a window of its own, and this is the
// one that was active last.
static HWND tabbedWindow = 0;

static DocumentTab* findTab(int tabId)
{
    const auto it = documentTabs.find(tabId);
    return it == documentTabs.end() ? nullptr : &it->second;
}

static WindowState* findWindow(HWND hWnd)
{
    const auto it = windows.find(hWnd);
    return it == windows.end() ? nullptr : &it->second;
}

static DocumentTab* activeTabOf(const WindowState& window)
{
    return findTab(window.activeTabId);
}

// Settings for automated tests, from the environment. Each is empty when its variable is not set.

// CODA_TEST_REMOTE_DEBUGGING_PORT: the port on which the WebView2 browser takes DevTools Protocol
// connections, for all web views of all windows. Decimal digits only.
static std::wstring testRemoteDebuggingPort;

static HINSTANCE appInstance;
static int appShowMode;

static bool weOwnTheClipboard = false;

// The COKit Office object, captured when the clipboard provider is installed, so a clipboard read
// can go straight to the process-shared clipboard without needing a particular document.
static COKit* office = nullptr;

const char* user_name = nullptr;
int coolwsd_server_socket_fd = -1;

static std::string app_exe_path;
std::string app_installation_path;

std::string app_installation_uri;

std::string localAppData;

// The dump of the last crash while the "closed unexpectedly" prompt is up.
static std::wstring pendingCrashDump;

static std::wstring appUserModelId;

static std::string uiLanguage = "en-US";
static std::wstring appName;

static COOLWSD* coolwsd = nullptr;

static std::thread coolwsdThread;

// The main window class name.
static const wchar_t windowClass[] = L"CODA";

// The class name of the transparent window that catches drops over the web view.
static const wchar_t overlayWindowClass[] = L"CODADropOverlayWindow";

// The class name of the card that shows a background document below its tab.
static const wchar_t hoverCardWindowClass[] = L"CODATabHoverCard";

// The class name of the notice at the top of an account window:
static wchar_t const noticeWindowClass[] = L"CODAAccountNotice";

// The class name of the window for a sign-in through another site:
static wchar_t const signInWindowClass[] = L"CODASignInWindow";

// The class name of the Options window of an account window:
static wchar_t const settingsWindowClass[] = L"CODASettingsWindow";

// The hidden file open dialog and clipboard owner window class name.
static const wchar_t hiddenOwnerWindowClass[] = L"CODAHiddenOwnerWindow";
// The handle of that dummy window.
static HWND hiddenOwnerWindow;

// The name of the mutex that the instance holds, and the title of its hidden window.
static std::wstring instanceName;

// A WM_COPYDATA message with the URIs of the documents that another instance was started with.
static const int COPYDATA_OPENDOCUMENTS = 1;

static bool acceptsForwardedDocuments = false;

// The tab whose web view the script or web message is meant for travels in the lParam of
// CODA_WM_EXECUTESCRIPT and CODA_WM_POSTWEBMESSAGE, as several documents share one window.
static const int CODA_WM_EXECUTESCRIPT = WM_APP + 1;
static const int CODA_WM_LOADNEXTDOCUMENT = WM_APP + 2;
static const int CODA_WM_POSTWEBMESSAGE = WM_APP + 3;
static const int CODA_WM_SHOWFILEPICKER = WM_APP + 4;
// Closes the tab named in the wParam. Posted rather than called, so a web view
// is never torn down from inside one of its own callbacks.
static const int CODA_WM_CLOSETAB = WM_APP + 5;
// Brings the next document of the window to the front, or the previous one when the wParam is -1
// rather than 1. Posted for the same reason the close above is.
static const int CODA_WM_ACTIVATEADJACENTTAB = WM_APP + 6;
// Pops up the menu for the tab named in the wParam, at the point of the window's client area in
// the lParam. Posted, so the menu's modal loop does not run inside a callback of the strip.
static const int CODA_WM_SHOWTABMENU = WM_APP + 7;
// Moves the tab named in the wParam into a new window of its own, placed at the point of the screen
// in the lParam. Posted, so the web views change windows outside a callback of the strip.
static const int CODA_WM_MOVETABTONEWWINDOW = WM_APP + 8;
// Moves the tab named in the wParam from another window into this one, to the position in the
// tab order given in the lParam, or to the end when that is -1. Posted for the same reason.
static const int CODA_WM_MOVETABTOWINDOW = WM_APP + 9;
// Retries the load of the tab named in the wParam. Posted to the hidden owner window.
static const int CODA_WM_RETRYAFTERUNLOADING = WM_APP + 10;
// Says why an account window stays empty, then closes it. The wParam owns the text.
static const int CODA_WM_REFUSEREDIRECT = WM_APP + 11;
// Opens a new window with the starter backstage. Posted to the hidden owner window.
static const int CODA_WM_OPENSTARTERWINDOW = WM_APP + 12;
// Asks for the login that an account's site wants. The wParam owns the LoginRequest.
static const int CODA_WM_ASKLOGIN = WM_APP + 13;
// Loads the first page of an account window. The wParam owns the AccountPageLoad.
static const int CODA_WM_LOADACCOUNTPAGE = WM_APP + 14;
// Says why something in an account window did not happen. The wParam owns the ReasonBox.
static const int CODA_WM_SHOWREASON = WM_APP + 15;
// Asks to save the edits of an editor frame that went away. The wParam is the tab id.
static const int CODA_WM_ASKSAVELOCALLY = WM_APP + 16;
// Remembers an engine answer about sentence checking or translation. Posted to the hidden owner
// window. The wParam owns the EngineSettingsAnswer.
static const int CODA_WM_ENGINESETTINGS = WM_APP + 17;
// The engine could not write the file of a Save As. Posted to the hidden owner window, with the id
// of the tab in the wParam.
static const int CODA_WM_SAVEASFAILED = WM_APP + 18;

// The title and text of a box over an account window.
struct ReasonBox
{
    std::wstring title;
    std::wstring text;
};

// The box's message loop runs posted messages, so a page could stack boxes without this.
static std::set<HWND> windowsShowingReason;

// One file pick the engine asked for, posted as CODA_WM_SHOWFILEPICKER to the hidden owner
// window; the wide strings own the dialog's title and filter text. A pick of where a new file
// goes has the file URL the save dialog starts with in suggestedUri.
struct FilePickerRequest
{
    std::wstring title;
    std::vector<std::pair<std::wstring, std::wstring>> filters;
    bool save = false;
    std::string suggestedUri;
    void (*pfnPicked)(void* pContext, const char* pUrl);
    void* pContext;
};

// A login that an account's site asks for, with the deferral that keeps its request waiting.
struct LoginRequest
{
    int accountTabId = 0;
    std::string address;
    // The login comes from an address other than the account's site.
    bool isOtherAddress = false;
    wil::com_ptr<ICoreWebView2BasicAuthenticationRequestedEventArgs> args;
    wil::com_ptr<ICoreWebView2Deferral> deferral;
};

// The hosts outside the account's site whose login the user let through in this session.
static std::set<std::string> allowedLoginHosts;

static void showLoginDialog(const LoginRequest& request);
static void askToSaveLocally(int tabId, bool hasUploadPending);
static void queueLogin(std::unique_ptr<LoginRequest> request);

// The login the open dialog shows, then the logins that wait for it to close.
static std::deque<std::unique_ptr<LoginRequest>> waitingLogins;

// The first page of an account window, and its sign-in provider, if any.
struct AccountPageLoad
{
    int accountTabId = 0;
    std::wstring url;
    std::string signInProvider;
};

// An answer of the engine for an account window.
struct EngineSettingsAnswer
{
    int accountTabId = 0;
    std::string message;
};

static HMONITOR primaryMonitor;

static RecentFiles recentFiles;

static FilenameAndUri fileSaveDialog(HWND hWnd,
                                     const std::string& name,
                                     const std::string& folder,
                                     const std::vector<COMDLG_FILTERSPEC>& extensions,
                                     size_t defaultTypeIndex = 0);

static void openCOOLWindow(const FilenameAndUri& filenameAndUri, DocumentMode mode,
                           WindowState* tabbedTarget);

static HANDLE copyEngineClipboardData(UINT format, const std::string& mimeType);

static std::string MIME_type_for_clipboard_format(UINT format);

static void applyTitleBarTheme(HWND hWnd);

static void applyTitleBarThemeToAllWindows();

static std::set<std::string> currentlyOpenDocumens()
{
    std::set<std::string> result;

    for (const auto& i : documentTabs)
        result.insert(i.second.filenameAndUri.uri);

    return result;
}

// Vector of documents to open passed on the command line, or multiple documents to open selected in
// a file open dialog. We open the next one only as soon as the previous one has finished loading.
// Only the UI thread uses it.
static std::deque<FilenameAndUri> filenamesAndUrisToOpen;

// Open the next document waiting in filenamesAndUrisToOpen, if there is one. This can be called on
// any thread, so it only posts a message, to the hidden window that is there for the whole run of
// the app. The UI thread then takes the document from the queue and opens its window.
void load_next_document()
{
    PostMessageW(hiddenOwnerWindow, CODA_WM_LOADNEXTDOCUMENT, 0, 0);
}

// The strings that CODA-W shows itself, in the user interface language, by context and source
// text. They come from the coda_*.ts catalogs that CODA-Q uses too, in the Qt Linguist XML format.
static std::map<std::pair<std::string, std::string>, std::wstring> translations;

// Add the translations of one catalog, in the Qt Linguist XML format, to the translations map. A
// string that the map has already gets the translation of this catalog.
static void readCatalog(const std::string& path)
{
    try
    {
        // The parser gets the file as a stream, as it would take a path name for a URI.
        Poco::FileInputStream stream(path);
        Poco::XML::InputSource input(stream);
        Poco::XML::DOMParser parser;
        Poco::AutoPtr<Poco::XML::Document> document = parser.parse(&input);
        Poco::AutoPtr<Poco::XML::NodeList> contexts = document->getElementsByTagName("context");
        for (unsigned long i = 0; i < contexts->length(); ++i)
        {
            auto context = static_cast<Poco::XML::Element*>(contexts->item(i));
            Poco::XML::Element* contextName = context->getChildElement("name");
            if (!contextName)
                continue;

            Poco::AutoPtr<Poco::XML::NodeList> messages = context->getElementsByTagName("message");
            for (unsigned long j = 0; j < messages->length(); ++j)
            {
                auto message = static_cast<Poco::XML::Element*>(messages->item(j));
                // A string with plural forms has a translation for each, and CODA-W has none.
                if (message->getAttribute("numerus") == "yes")
                    continue;

                Poco::XML::Element* source = message->getChildElement("source");
                Poco::XML::Element* translation = message->getChildElement("translation");
                if (!source || !translation || translation->innerText().empty())
                    continue;

                // As in a catalog that lrelease compiles for CODA-Q, a translation that is still
                // marked unfinished is used too, and one for a string that is gone is not.
                const std::string type = translation->getAttribute("type");
                if (type == "vanished" || type == "obsolete")
                    continue;

                translations[{ contextName->innerText(), source->innerText() }] =
                    Util::string_to_wide_string(translation->innerText());
            }
        }
    }
    catch (const Poco::Exception& exception)
    {
        LOG_ERR("Could not read the translations in '" << path << "': " << exception.displayText());
    }
}

// Read the catalog for the user interface language. The catalogs are named with an underscore, as
// coda_pt_BR.ts. The catalog of the language alone is read first and the one for the full name
// over it, so a string that coda_ca_valencia.ts lacks shows from coda_ca.ts, and de-AT, which has
// no catalog of its own, gets coda_de.ts. English is the source language and has no catalog.
static void loadTranslations()
{
    // A LANG environment variable can name a character set too, as in de_DE.UTF-8.
    std::string language = uiLanguage.substr(0, uiLanguage.find('.'));
    std::replace(language.begin(), language.end(), '-', '_');

    std::vector<std::string> names = { language.substr(0, language.find('_')) };
    if (language != names.front())
        names.push_back(language);

    for (const std::string& name : names)
    {
        const std::string path = app_installation_path + "translations\\coda_" + name + ".ts";
        if (Poco::File(path).exists())
            readCatalog(path);
    }
}

// The text of a string that CODA-W shows, in the user interface language, or in English when the
// catalog has no translation for it. The call has the form that lupdate looks for, with both
// arguments as string literals, so update-translations finds the string. A string that CODA-Q
// shows too uses the context that it has there, so that it is translated once.
static std::wstring translate(const char* context, const char* source)
{
    const auto it = translations.find({ context, source });
    if (it != translations.end())
        return it->second;
    return Util::string_to_wide_string(source);
}

// The text with each placeholder %1 to %9 replaced by the corresponding argument (the placeholders
// of QString::arg, which the strings in the Qt catalogs use):
static std::wstring fillPlaceholders(
    std::wstring const & text, std::vector<std::wstring> const & arguments)
{
    std::wstring result;
    for (std::size_t i = 0; i != text.size(); ++i) {
        if (text[i] == L'%' && i + 1 != text.size() && text[i + 1] >= L'1' && text[i + 1] <= L'9') {
            std::size_t const index = text[i + 1] - L'1';
            if (index < arguments.size()) {
                result += arguments[index];
                ++i;
                continue;
            }
        }
        result += text[i];
    }
    return result;
}

static void processMessage(DocumentTab& tab, wil::unique_cotaskmem_string& message);

static void requestCloseTab(HWND hWnd, int tabId);

static void saveAllForSessionEnd();

static void updateRestartRegistration();

static void draftSaveAsEnded(DocumentTab& tab, bool saved);

static void sessionEndCancelled();

static void closeSettingsWindow(const DocumentTab& account);

static void openStarterTab(WindowState& window);

static void activateAdjacentTab(WindowState& window, int direction);

static void showTabContextMenu(HWND hWnd, int tabId, POINT point);

static void moveTabToNewWindow(HWND hWnd, int tabId, const POINT* dropPoint = nullptr);

static void moveTabToWindow(int tabId, WindowState& target, int insertAt);

static void layoutTabs(WindowState& window);

static void enforceLiveViewLimit(WindowState& window);

static void restoreActiveTabView(WindowState& window);

static RECT documentArea(const WindowState& window);

static void updateStripVisibility(WindowState& window);

static void pushTabsToStrip(WindowState& window);

static void hideHoverCard();

static bool hasStripInTitleBar(const WindowState& window);

static int topResizeBorderHeight(HWND hWnd);

static int titleBarFrameHeight(const WindowState& window);

static std::string fileUriToWindowsPath(const std::string& uri);

static std::string pathToURI(const Poco::Path& path);

[[noreturn]] static void fatal(const std::string& message)
{
    MessageBoxW(hiddenOwnerWindow, Util::string_to_wide_string(message).c_str(), L"ERROR", MB_OK);
    std::abort();
}

// Make a new document as a draft: a copy of a template in the drafts folder. The page gives the
// name, and a number in parentheses is added when that name is taken. Returns the path of the
// draft, or an empty string when the copy could not be made.
static std::string new_document(DocumentType type, const std::string& templateRelativePath,
                                const std::string& basename)
{
    std::string templateExtension, templateSourcePath;

    if (templateRelativePath == "")
    {
        // Old-style simple blank documents
        std::string templateBasename;
        switch (type)
        {
            case DocumentType::TEXT:
                templateBasename = "TextDocument";
                templateExtension = "odt";
                break;
            case DocumentType::SPREADSHEET:
                templateBasename = "Spreadsheet";
                templateExtension = "ods";
                break;
            case DocumentType::PRESENTATION:
                templateBasename = "Presentation";
                templateExtension = "odp";
                break;
            case DocumentType::DRAWING:
                templateBasename = "Drawing";
                templateExtension = "odg";
                break;
            default:
                fatal("Unexpected case in new_document()");
        }
        templateSourcePath =
            app_installation_path + "..\\templates\\" + templateBasename + "." + templateExtension;
    }
    else
    {
        // A template chosen from the "Backstage"
        std::string decodedTemplateRelativePath;
        Poco::URI::decode(templateRelativePath, decodedTemplateRelativePath);

        templateSourcePath = app_installation_path + "..\\cool\\" + decodedTemplateRelativePath;
        auto const lastDot = decodedTemplateRelativePath.find_last_of('.');
        if (lastDot == std::string::npos)
            return {};
        templateExtension = decodedTemplateRelativePath.substr(lastDot + 1);
    }

    // The basename is URI-encoded because in some localisation it might contain spaces.
    std::string decodedBasename;
    Poco::URI::decode(basename, decodedBasename);
    return drafts::createFromTemplate(templateSourcePath, decodedBasename, templateExtension);
}

static int generate_new_app_doc_id()
{
    // Start with a random document id to catch code that might assume it to be some fixed value,
    // like 0 or 1. Also make it obvious that this numeric "app doc id", used by the mobile apps and
    // CODA, is not related to the string document ids (usually with several leading zeroes) used in
    // the C++ bits of normal COOL.
    static int id = 42 + (std::time(nullptr) % 100);

    DocumentData::allocate(id);
    return id++;
}

static void send2JS(const DocumentTab& tab, const char* buffer, std::size_t length)
{
    const bool binaryMessage = COOLProtocol::isBinaryMessage(buffer, length);
    std::string pretext{ binaryMessage
                             ? "window.TheFakeWebSocket.onmessage({'data': window.atob('"
                             : "window.TheFakeWebSocket.onmessage({'data': window.b64d('" };
    const std::string posttext{ "')});" };

    DWORD base64len = NumUtil::narrowing<DWORD>(length * 2 + 100);
    std::vector<char> base64(base64len);
    if (!CryptBinaryToStringA((BYTE*)buffer, NumUtil::narrowing<DWORD>(length),
                              CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF,
                              base64.data(), &base64len))
    {
        const DWORD error = GetLastError();
        LOG_ERR("CryptBinaryToStringA failed: " << Util::win32ErrorName(error));
        return;
    }

    if (binaryMessage)
        LOG_TRC("To execute in JS: " << pretext << "stuff" << posttext);
    else
    {
        auto s = std::string(buffer, length);
        LOG_TRC("To execute in JS: " << pretext << s << posttext);
    }
    Log::flush();

    char* wparam = _strdup((pretext + std::string(base64.data()) + posttext).c_str());

    PostMessageW(tab.hWnd, CODA_WM_EXECUTESCRIPT, (WPARAM)wparam, (LPARAM)tab.tabId);
}

static void syncSettingsToPage(const DocumentTab& tab)
{
    // The editor frame is in the remote server's origin, so it gets no secrets.
    Desktop::syncSettings([&tab](const std::vector<char>& buf) {
        send2JS(tab, buf.data(), buf.size());
    }, !tab.editorFrame);
}

// Convert a file: URI to a native Windows path. A URI of a file on a network share, like
// "file://host/share/dir/file", becomes "\\host\share\dir\file". A URI of a local file, like
// "file:///C:/dir/file", becomes "C:\dir\file". A URI of another scheme, and one that cannot be
// parsed, is returned unchanged.
static std::string fileUriToWindowsPath(const std::string& uri)
{
    if (Util::toLower(uri.substr(0, 5)) != "file:")
        return uri;

    try
    {
        const Poco::URI parsedUri(uri);
        const std::string host = parsedUri.getHost();
        std::string path = parsedUri.getPath();
        if (!host.empty())
            path = "\\\\" + host + path;
        else if (path.size() > 3 && path[0] == '/' && path[2] == ':')
            path = path.substr(1);
        for (char& c : path)
        {
            if (c == '/')
                c = '\\';
        }
        return path;
    }
    catch (const std::exception& exc)
    {
        LOG_ERR("Bad file URI [" << uri << "]: " << exc.what());
        return uri;
    }
}

static std::optional<RecoveredDocuments::Document> recoveredDocument(const std::string& uri)
{
    return RecoveredDocuments::Registry::instance().find(fileUriToWindowsPath(uri));
}

static INT_PTR CALLBACK RecoveryDialogProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    const HWND list = GetDlgItem(hWnd, IDC_RECOVERY_LIST);

    switch (message)
    {
        case WM_INITDIALOG:
        {
            SetWindowLongPtrW(hWnd, DWLP_USER, lParam);
            const auto& documents =
                *reinterpret_cast<std::vector<RecoveredDocuments::Document>*>(lParam);

            const std::wstring title =
                fillPlaceholders(translate("QObject", "%1 Document Recovery"), { appName });
            const std::wstring text = fillPlaceholders(
                translate("QObject",
                          "%1 could not finish recovering the documents you were working on. "
                          "Click 'Recover Selected' to recover the selected documents and discard "
                          "the others, or click 'Discard All' to discard all of them."),
                { appName });
            SetWindowTextW(hWnd, title.c_str());
            SetDlgItemTextW(hWnd, IDC_RECOVERY_TEXT, text.c_str());
            SetDlgItemTextW(hWnd, IDOK, translate("QObject", "Recover Selected").c_str());
            SetDlgItemTextW(hWnd, IDC_RECOVERY_DISCARD_ALL,
                            translate("QObject", "Discard All").c_str());

            ListView_SetExtendedListViewStyle(list, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT);
            RECT rect;
            GetClientRect(list, &rect);
            LVCOLUMNW column = {};
            column.mask = LVCF_WIDTH;
            column.cx = (rect.right - rect.left) / 2;
            ListView_InsertColumn(list, 0, &column);
            ListView_InsertColumn(list, 1, &column);

            for (int i = 0; i < (int)documents.size(); i++)
            {
                std::wstring name =
                    Util::string_to_wide_string(RecoveredDocuments::shownName(documents[i]));
                std::wstring folder =
                    Util::string_to_wide_string(fileUriToWindowsPath(documents[i].originalUri));
                folder.resize(folder.find_last_of(L'\\') + 1);

                LVITEMW item = {};
                item.mask = LVIF_TEXT;
                item.iItem = i;
                item.pszText = name.data();
                ListView_InsertItem(list, &item);
                ListView_SetItemText(list, i, 1, folder.data());
                ListView_SetCheckState(list, i, TRUE);
            }
            SetForegroundWindow(hWnd);
            return TRUE;
        }

        case WM_COMMAND:
            switch (LOWORD(wParam))
            {
                case IDOK:
                case IDC_RECOVERY_DISCARD_ALL:
                {
                    auto& documents = *reinterpret_cast<std::vector<RecoveredDocuments::Document>*>(
                        GetWindowLongPtrW(hWnd, DWLP_USER));
                    std::vector<RecoveredDocuments::Document> picked;
                    for (int i = 0; i < (int)documents.size(); i++)
                    {
                        if (LOWORD(wParam) == IDOK && ListView_GetCheckState(list, i))
                            picked.push_back(documents[i]);
                    }
                    const std::wstring question =
                        LOWORD(wParam) == IDC_RECOVERY_DISCARD_ALL
                            ? translate("QObject",
                                        "Are you sure you want to discard all the documents?")
                            : translate("QObject", "Are you sure you want to discard the documents "
                                                   "that are not selected?");
                    if (picked.size() != documents.size() &&
                        MessageBoxW(hWnd, question.c_str(),
                                    translate("QObject", "Document Recovery").c_str(),
                                    MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) != IDOK)
                        return TRUE;
                    documents = std::move(picked);
                    EndDialog(hWnd, IDOK);
                    return TRUE;
                }

                case IDCANCEL:
                    EndDialog(hWnd, IDCANCEL);
                    return TRUE;
            }
            break;
    }
    return FALSE;
}

// The last run left recovered documents that the user has not decided on, or ended without a normal
// exit while they were open. The user picks the documents that open now, and the others are
// discarded. Nothing is returned when the user closes the dialog.
static std::optional<std::vector<RecoveredDocuments::Document>>
pickRecoveredFilesToReopen(const std::vector<RecoveredDocuments::Document>& documents)
{
    INITCOMMONCONTROLSEX controls = { sizeof(INITCOMMONCONTROLSEX), ICC_LISTVIEW_CLASSES };
    InitCommonControlsEx(&controls);

    std::vector<RecoveredDocuments::Document> picked = documents;
    if (DialogBoxParamW(appInstance, MAKEINTRESOURCEW(IDD_RECOVERY), hiddenOwnerWindow,
                        RecoveryDialogProc, (LPARAM)&picked) != IDOK)
        return std::nullopt;
    return picked;
}

/// The document broker of the Windows app ("CO" is Collabora Office). A document recovered after a
/// crash loads from the copy of the emergency save as its own file, and nothing saves it until the
/// user decides.
class CODocumentBroker final : public DocumentBroker
{
public:
    CODocumentBroker(ChildType type, const std::string& uri, const Poco::URI& uriPublic,
                     const std::string& docKey, const std::string& configId,
                     unsigned mobileAppDocId)
        : DocumentBroker(type, uri, uriPublic, docKey, configId, mobileAppDocId)
        , _recoveredCopy(uriPublic)
    {
    }

    bool handleAppMessage(const std::shared_ptr<ClientSession>& session, const StringVector& tokens,
                          const std::string& /*firstLine*/) override
    {
        return _recoveredCopy.handleAppMessage(*this, session, tokens);
    }

    bool handleInput(const std::shared_ptr<Message>& message) override
    {
        if (_recoveredCopy.handleInput(*this, message))
            return true;
        return DocumentBroker::handleInput(message);
    }

    void dumpState(std::ostream& os) override
    {
        DocumentBroker::dumpState(os);
        _recoveredCopy.dumpState(os);
    }

    bool canWriteDocument() const override { return _recoveredCopy.canWriteDocument(); }

    std::string shownFileName(const std::string& fileName) const override
    {
        return _recoveredCopy.shownFileName(fileName);
    }

private:
    /// The copy of the emergency save while the document is a recovered one.
    RecoveredCopy _recoveredCopy;
};

// COKit file save dialog callback.
std::string output_file_dialog_from_core(const char* suggestedURI)
{
    // fileUriToWindowsPath returns a backslash-separated native path (UNC-aware),
    // so split the folder and filename on backslash.
    const std::string path = fileUriToWindowsPath(suggestedURI);
    const auto lastSlash = path.find_last_of('\\');
    const auto filename = path.substr(lastSlash + 1);
    const auto folder = path.substr(0, lastSlash);
    auto lastPeriod = filename.find_last_of('.');
    auto extension = filename.substr(lastPeriod + 1);
    auto filenameAndUri = fileSaveDialog(hiddenOwnerWindow, filename, folder,
                                         {
                                             {
                                                 Util::string_to_wide_string(extension).c_str(),
                                                 Util::string_to_wide_string("*." + extension).c_str()
                                             }
                                         });

    return filenameAndUri.uri;
}

// COKit reveal-in-file-manager callback: open Explorer with the document selected.
void reveal_in_file_manager(const char* uri)
{
    if (uri == nullptr || *uri == '\0')
        return;

    const std::wstring widePath = Util::string_to_wide_string(fileUriToWindowsPath(uri));
    PIDLIST_ABSOLUTE pidl = nullptr;
    if (SUCCEEDED(SHParseDisplayName(widePath.c_str(), nullptr, &pidl, 0, nullptr)) && pidl)
    {
        SHOpenFolderAndSelectItems(pidl, 0, nullptr, 0);
        CoTaskMemFree(pidl);
    }
}

static void stopServer()
{
    SigUtil::requestShutdown();

    // Wait until coolwsdThread is torn down, so that we don't start cleaning up too early.
    coolwsdThread.join();
}

// Each engine command whose answer is remembered, with the name of the query item for its values.
constexpr std::pair<std::string_view, const char*> ENGINE_SETTINGS_COMMANDS[] = {
    { ".uno:SentenceCheckingPackages", "sentence_checking" },
    { ".uno:RemoteGrammarCheckers", "remote_checkers" },
    { ".uno:TranslationProviders", "translation_providers" },
    { ".uno:BuiltInDictionaries", "builtin_dictionaries" },
};

static bool isEngineSettingsAnswer(std::string_view message)
{
    if (!message.starts_with("commandvalues:"))
        return false;

    for (const auto& [command, queryItem] : ENGINE_SETTINGS_COMMANDS)
        if (message.find(command) != std::string_view::npos)
            return true;
    return false;
}

static void rememberEngineSettings(DocumentTab& account, const std::string& message)
{
    Poco::JSON::Object::Ptr answer;
    if (!JsonUtil::parseJSON(message, answer))
        return;

    const std::string commandName = answer->optValue<std::string>("commandName", std::string());
    const auto command
        = std::find_if(std::begin(ENGINE_SETTINGS_COMMANDS), std::end(ENGINE_SETTINGS_COMMANDS),
                       [&commandName](const auto& entry) { return entry.first == commandName; });
    if (command == std::end(ENGINE_SETTINGS_COMMANDS))
        return;

    std::ostringstream values;
    if (Poco::JSON::Array::Ptr array = answer->getArray("commandValues"))
        array->stringify(values);
    else if (Poco::JSON::Object::Ptr object = answer->getObject("commandValues"))
        object->stringify(values);
    else
        return;

    account.engineSettings[command->second] = values.str();
}

static void createAndStartMessagePumpThread(DocumentTab& data)
{
    // Create a socket pair to notify the below thread when the document has been closed
    fakeSocketPipe2(data.closeNotificationPipeForForwardingThread);

    // Start another thread to read responses and forward them to the JavaScript
    data.app2js = std::thread(
        [&data]
        {
            ProcUtil::setThreadName("app2js " + std::to_string(data.appDocId));
            while (true)
            {
                struct pollfd pollfd[2];
                pollfd[0].fd = data.fakeClientFd;
                pollfd[0].events = POLLIN;
                pollfd[1].fd = data.closeNotificationPipeForForwardingThread[1];
                pollfd[1].events = POLLIN;
                if (fakeSocketPoll(pollfd, 2, -1) > 0)
                {
                    if (pollfd[1].revents == POLLIN)
                    {
                        // The code below handling the "BYE" fake Websocket message has closed the other
                        // end of the closeNotificationPipeForForwardingThread. Let's close the other
                        // end too just for cleanliness, even if a FakeSocket as such is not a system
                        // resource so nothing is saved by closing it.
                        fakeSocketClose(data.closeNotificationPipeForForwardingThread[1]);

                        // Close our end of the fake socket connection to the ClientSession thread, so
                        // that it terminates.
                        fakeSocketClose(data.fakeClientFd);

                        return;
                    }
                    if (pollfd[0].revents & POLLIN)
                    {
                        ssize_t n = fakeSocketAvailableDataLength(data.fakeClientFd);
                        // I don't want to check for n being -1 here, even if that will lead to a crash,
                        // as n being -1 is a sign of something being wrong elsewhere anyway, and I
                        // prefer to fix the root cause. Let's see how well this works out.
                        if (n == 0)
                            return;
                        std::vector<char> buf(n);
                        n = fakeSocketRead(data.fakeClientFd, buf.data(), n);

                        // The file is still unloading and the server drops the connection, so
                        // the page is reloaded to ask again, as in the Qt app.
                        if (std::string_view(buf.data(), n)
                                .starts_with("error: cmd=load kind=docunloading"))
                        {
                            PostMessageW(hiddenOwnerWindow, CODA_WM_RETRYAFTERUNLOADING,
                                         (WPARAM)data.tabId, 0);
                            return;
                        }

                        // The page loads no new file after a Save As that the engine could not
                        // write, so a close that waits for the Save As hears of it from here.
                        if (std::string_view(buf.data(), n).starts_with("error: cmd=saveas "))
                            PostMessageW(hiddenOwnerWindow, CODA_WM_SAVEASFAILED,
                                         (WPARAM)data.tabId, 0);

                        // The answer is kept on the thread of the windows.
                        if (data.mode == DocumentMode::CLOUD_ACCOUNT
                            && isEngineSettingsAnswer(std::string_view(buf.data(), n)))
                        {
                            auto answer = std::make_unique<EngineSettingsAnswer>();
                            answer->accountTabId = data.tabId;
                            answer->message.assign(buf.data(), n);
                            if (PostMessageW(hiddenOwnerWindow, CODA_WM_ENGINESETTINGS,
                                             reinterpret_cast<WPARAM>(answer.get()), 0))
                                answer.release();
                        }

                        send2JS(data, buf.data(), n);
                    }
                }
                else
                {
                    break;
                }
            }
            assert(false);
        });
}

static void do_hullo_handling_things(DocumentTab& data)
{
    // Now we know that the JS has started completely

    // Contact the permanently (during app lifetime) listening COOLWSD server "public" socket
    assert(coolwsd_server_socket_fd != -1);
    int rc = fakeSocketConnect(data.fakeClientFd, coolwsd_server_socket_fd);
    if (rc == -1)
    {
        LOG_ERR("HULLO: failed to connect fakesocket");
        return;
    }

    createAndStartMessagePumpThread(data);

    // First we must send the URL. This corresponds to the GET request with Upgrade to WebSocket.
    // This *must* be the first message written to the "client" thread. We don't need to do this
    // write in a separate thread, and we can't, because if we do that, we will occasionally run into
    // a bug when the "coolclient" message sent by the JS is received and gets forwarded to the
    // "client" thread before we have written the URL to it.

    std::string message(data.filenameAndUri.uri + " " + std::to_string(data.appDocId));
    fakeSocketWriteQueue(data.fakeClientFd, message.c_str(), message.size());
}

static void retryLoadAfterUnloading(int tabId)
{
    DocumentTab* tab = findTab(tabId);
    if (!tab || !tab->app2js.joinable())
        return;

    tab->app2js.join();
    fakeSocketClose(tab->closeNotificationPipeForForwardingThread[0]);
    fakeSocketClose(tab->closeNotificationPipeForForwardingThread[1]);
    fakeSocketClose(tab->fakeClientFd);
    tab->fakeClientFd = -1;

    if (tab->readyToClose)
        return;

    constexpr int maxRetries = 10;
    if (tab->docUnloadingRetries++ >= maxRetries)
    {
        LOG_WRN("Document [" << tab->filenameAndUri.uri
                             << "] is still unloading, closing its tab");
        tab->readyToClose = true;
        PostMessageW(tab->hWnd, CODA_WM_CLOSETAB, (WPARAM)tabId, 0);
        return;
    }

    tab->fakeClientFd = fakeSocketSocket();

    const UINT delayMilliseconds = 500 * tab->docUnloadingRetries * tab->docUnloadingRetries;
    LOG_INF("Document [" << tab->filenameAndUri.uri << "] is still unloading, reloading tab "
                         << tabId << " in " << delayMilliseconds << "ms");

    // The tab can move to another window meanwhile, so the timer is not one of its window.
    SetTimer(hiddenOwnerWindow, tabId, delayMilliseconds, nullptr);
}

static void reloadAfterUnloading(int tabId)
{
    KillTimer(hiddenOwnerWindow, tabId);

    DocumentTab* tab = findTab(tabId);
    if (!tab || tab->readyToClose || !tab->webView || tab->app2js.joinable())
        return;

    LOG_INF("Reloading tab " << tabId << " to load appDocId " << tab->appDocId
                             << " again, attempt " << tab->docUnloadingRetries);
    tab->webView->Reload();
}

static void enter_full_screen(WindowState& data, HMONITOR monitor, bool saveRestoreInfo)
{
    if (data.isFullScreen)
        return;

    LONG style = GetWindowLong(data.hWnd, GWL_STYLE);

    if (saveRestoreInfo)
    {
        GetWindowRect(data.hWnd, &data.originalRect);
        data.originalStyle = style;
    }

    // Remove window borders and title bar
    style &= ~(WS_OVERLAPPEDWINDOW);
    SetWindowLong(data.hWnd, GWL_STYLE, style);

    MONITORINFO monitorInfo{};
    monitorInfo.cbSize = sizeof(monitorInfo);
    GetMonitorInfo(monitor, &monitorInfo);

    // Resize window to fill the entire monitor
    SetWindowPos(data.hWnd, NULL,
                 monitorInfo.rcMonitor.left, monitorInfo.rcMonitor.top,
                 monitorInfo.rcMonitor.right - monitorInfo.rcMonitor.left,
                 monitorInfo.rcMonitor.bottom - monitorInfo.rcMonitor.top,
                 SWP_NOZORDER | SWP_FRAMECHANGED);
    data.isFullScreen = true;

    // The presentation has the monitor to itself, tab strip included.
    updateStripVisibility(data);
}

static void leave_full_screen(WindowState& data)
{
    if (!data.isFullScreen)
        return;

    SetWindowLong(data.hWnd, GWL_STYLE, data.originalStyle);

    // Restore in two steps, position first, then size.
    // So if we restore from external monitor at a different resolution than
    // the laptop monitor, that a WM_DPICHANGED triggered from changing monitor
    // (which gets processed during SetWindowPos) doesn't mangle the size.
    SetWindowPos(data.hWnd, NULL,
                 data.originalRect.left, data.originalRect.top,
                 data.originalRect.right - data.originalRect.left,
                 data.originalRect.bottom - data.originalRect.top,
                 SWP_NOZORDER | SWP_FRAMECHANGED | SWP_NOSIZE);
    SetWindowPos(data.hWnd, NULL,
                 data.originalRect.left, data.originalRect.top,
                 data.originalRect.right - data.originalRect.left,
                 data.originalRect.bottom - data.originalRect.top,
                 SWP_NOZORDER | SWP_FRAMECHANGED | SWP_NOMOVE);

    data.isFullScreen = false;

    updateStripVisibility(data);
}

static void do_bye_handling_things(const DocumentTab& data)
{
    LOG_TRC_NOFILE(
        "Document window terminating on JavaScript side. Closing our end of the socket.");

    // Close one end of the socket pair, that will wake up the forwarding thread above
    fakeSocketClose(data.closeNotificationPipeForForwardingThread[0]);
}

static void quit_application()
{
    // Ask each window to close, the same way the window's own close button does. The messages are
    // queued, so the windows are all still up when this returns. The application exits when the
    // last one has gone.
    for (const auto& entry : windows)
        PostMessageW(entry.first, WM_CLOSE, 0, 0);
}

static void do_print(int appDocId)
{
    COKitDocument* kitDocument = DocumentData::loadedKitDocument(appDocId);
    if (!kitDocument)
    {
        LOG_WRN("PRINT was ignored: the document is not loaded yet");
        return;
    }

    const std::string tempFile = FileUtil::createRandomTmpDir() + "\\p.pdf";
    const std::string tempFileUri = pathToURI(Poco::Path(tempFile));

    // Leave form fields, comments and the password out of the printout, like the browser does when
    // printing to PDF.
    kitDocument->saveAs(tempFileUri.c_str(), "pdf",
                        "{\"ExportFormFields\":{\"type\":\"boolean\",\"value\":\"false\"},"
                        "\"ExportNotes\":{\"type\":\"boolean\",\"value\":\"false\"},"
                        "\"EncryptFile\":{\"type\":\"boolean\",\"value\":\"false\"}}");

    STARTUPINFOW startupInfo{};
    startupInfo.cb = sizeof(startupInfo);
    PROCESS_INFORMATION processInformation;

    if (!CreateProcessW(
            Util::string_to_wide_string(app_installation_path + "..\\PrintPDFAndDelete.exe").c_str(),
            Util::string_to_wide_string("PrintPDFAndDelete " + tempFileUri).data(), NULL, NULL,
            TRUE, 0, NULL, NULL, &startupInfo, &processInformation))
    {
        const DWORD error = GetLastError();
        LOG_ERR("CreateProcess failed: " << Util::win32ErrorName(error));
    }
}

static void do_other_message_handling_things(const DocumentTab& data, const char* message)
{
    LOG_TRC_NOFILE("Handling other message:'" << message << "'");

    // Not before the next hello on the new connection.
    if (!data.app2js.joinable())
        return;

    fakeSocketWriteQueue(data.fakeClientFd, message, strlen(message));
}

namespace
{
// Deliver a reply to a browser-side postMobileCall() as a posted web message,
// i.e. structured data rather than generated JS source. We build the envelope
// {"id":<id>,"reply":<value>} and marshal it to the WebView2 UI thread, where
// PostWebMessageAsJson() hands the parsed value to the page's
// chrome.webview 'message' listener (see global.js). The browser receives
// <reply> as a real JS value (string or object), so Windows paths, file names
// etc. never get interpolated into a JS string literal. This mirrors how the
// macOS (WKScriptMessageHandlerWithReply) and Qt (QWebChannel) apps return
// values; JSON encoding takes care of all escaping.
void postReplyToCall(HWND hWnd, int tabId, int id, const Poco::Dynamic::Var& reply)
{
    Poco::JSON::Object::Ptr envelope = new Poco::JSON::Object();
    envelope->set("id", id);
    envelope->set("reply", reply);
    std::ostringstream oss;
    envelope->stringify(oss);
    PostMessageW(hWnd, CODA_WM_POSTWEBMESSAGE, (WPARAM)_strdup(oss.str().c_str()), (LPARAM)tabId);
}
} // namespace

// Zooms the whole page by the user interface zoom from the Options dialog. With no zoom picked,
// the page is at its normal size, which already follows the scaling of the display.
static void applyUIZoom(ICoreWebView2Controller* controller)
{
    const int percent = Desktop::getUIZoomPercent();
    controller->put_ZoomFactor(percent > 0 ? std::clamp(percent / 100.0, 0.25, 5.0) : 1.0);
}

static void do_getrecentdocs(const DocumentTab& data, int id)
{
    postReplyToCall(data.hWnd, data.tabId, id, recentFiles.serialiseFiltered(currentlyOpenDocumens()));
}

// It happens that some other process opens the clipboard for a short time, and if we happen to try
// during that time it will fail. Workaround for that: a function that tries a couple of times.

static BOOL try_open_clipboard(HWND hWnd)
{
    const int NTRIES = 10;
    for (int i = 0; i < NTRIES; i++)
    {
        if (OpenClipboard(hWnd))
            return TRUE;
        Sleep(5);
    }
    const DWORD error = GetLastError();
    LOG_ERR("OpenClipboard() failed repeatedly, last error: " << Util::win32ErrorName(error));
    return FALSE;
}

static std::wstring get_clipboard_format_name(UINT format)
{
    const int NNAME{ 1000 };
    wchar_t name[NNAME];
    int nwc = GetClipboardFormatNameW(format, name, NNAME);
    if (nwc)
        return std::wstring(name, nwc);
    return L"";
}

static std::string get_html_clipboard_fragment(const char* data)
{
    std::string htmlData(data);

    std::regex startRegex("(\r|\n)StartFragment:(\\d+)(\r|\n)");
    std::regex endRegex("(\r|\n)EndFragment:(\\d+)(\r|\n)");

    std::smatch match;
    size_t startPos = std::string::npos;
    size_t endPos = std::string::npos;

    if (std::regex_search(htmlData, match, startRegex))
        startPos = std::stoul(match[2]);

    if (std::regex_search(htmlData, match, endRegex))
        endPos = std::stoul(match[2]);

    if (startPos == std::string::npos || endPos == std::string::npos || startPos >= endPos || endPos > htmlData.size())
        return "";

    return htmlData.substr(startPos, endPos - startPos);
}

// Convert an HTML document into the Windows "HTML Format" clipboard payload.
//
// See
// https://learn.microsoft.com/en-us/windows/win32/dataxchg/html-clipboard-format
// for the specification of that format.
//
// This is deliberately a tiny tokenizer, not a full parser. It is not likely that
// engine would actually produce pathological HTML with things like the string "<body"
// inside an attribute, comment, or whatever, but be careful anyway.
//   * The <body> start tag may carry attributes; we find the true end '>'
//     of the start tag while respecting quoted attribute values.
//   * The substring "<body" may occur inside an attribute value in <head>
//     (e.g. <meta content="<body>">). Because we scan tag by tag and skip
//     over quoted attribute regions, such occurrences are not mistaken for
//     the body element.
//   * Comments, <!doctype>/<?...?> declarations, and the raw-text elements
//     <script>/<style>/<textarea>/<title> are skipped wholesale, so "<body"
//     or "</body>" appearing as text/inside them is ignored too.
//
//  Header lines use CRLF, matching what Windows browsers emit.

struct BodySpan
{
    bool found = false;
    bool endFound = false;
    std::size_t startBegin = 0;
    std::size_t endEnd = 0;
};

static bool case_insensitive_match(const std::string& haystack, std::size_t pos, const std::string_view needle)
{
    if (pos + needle.size() > haystack.size())
        return false;
    for (std::size_t k = 0; k < needle.size(); ++k)
    {
        auto a = static_cast<unsigned char>(haystack[pos + k]);
        auto b = static_cast<unsigned char>(needle[k]);
        if (std::tolower(a) != std::tolower(b))
            return false;
    }
    return true;
}

// i points at the '<' of a tag. Return the index just past the tag's
// closing '>', honoring single- and double-quoted attribute values (so a
// '>' inside a quoted value does not end the tag).
static std::size_t skip_tag(const std::string& s, std::size_t i)
{
    const std::size_t n = s.size();
    ++i;
    char quote = 0;
    while (i < n)
    {
        char c = s[i];
        if (quote)
        {
            if (c == quote)
                quote = 0;
        }
        else if (c == '"' || c == '\'')
            quote = c;
        else if (c == '>')
            return i + 1;
        ++i;
    }
    return n; // unterminated tag: treat rest of string as the tag
}

static bool name_equals(const std::string_view name, const std::string_view lit)
{
    if (name.size() != lit.size())
        return false;
    for (std::size_t k = 0; k < lit.size(); ++k)
    {
        if (std::tolower(static_cast<unsigned char>(name[k])) !=
            std::tolower(static_cast<unsigned char>(lit[k])))
            return false;
    }
    return true;
}

static BodySpan find_body(const std::string& s)
{
    BodySpan r;
    const std::size_t n = s.size();
    std::size_t i = 0;

    while (i < n)
    {
        if (s[i] != '<')
        {
            ++i;
            continue;
        }

        // Comment: <!-- ... -->
        if (case_insensitive_match(s, i, "<!--"))
        {
            std::size_t e = s.find("-->", i + 4);
            i = (e == std::string::npos) ? n : e + 3;
            continue;
        }
        // Declaration or processing instruction: <! ... >  /  <? ... >
        if (i + 1 < n && (s[i + 1] == '!' || s[i + 1] == '?'))
        {
            std::size_t e = s.find('>', i + 2);
            i = (e == std::string::npos) ? n : e + 1;
            continue;
        }

        const bool isEnd = (i + 1 < n && s[i + 1] == '/');
        const std::size_t nameStart = i + (isEnd ? 2 : 1);

        // Read an ASCII tag name (letters, digits, '-').
        std::size_t j = nameStart;
        while (j < n)
        {
            unsigned char u = static_cast<unsigned char>(s[j]);
            if (std::isalnum(u) || u == '-')
                ++j;
            else
                break;
        }
        std::string_view name(s.data() + nameStart, j - nameStart);

        if (name.empty()) // a bare '<' that isn't a real tag
        {
            ++i;
            continue;
        }

        if (!isEnd && name_equals(name, "body"))
        {
            r.found = true;
            r.startBegin = i;
            i = skip_tag(s, i); // step past the (possibly attributed) start tag
            continue;
        }
        if (isEnd && name_equals(name, "body"))
        {
            r.endFound = true;
            r.endEnd = skip_tag(s, i);
            break; // done: we have both ends
        }

        // Raw-text elements: skip their entire content to the matching end tag
        // so their text (which may contain '<', '>', quotes, "<body>", etc.)
        // never confuses the scan.
        if (!isEnd && (name_equals(name, "script") || name_equals(name, "style") ||
                       name_equals(name, "textarea") || name_equals(name, "title")))
        {
            std::size_t after = skip_tag(s, i);
            std::string endTag = "</";
            endTag.append(name);
            std::size_t e = after;
            std::size_t close = std::string::npos;
            while (e + endTag.size() <= n)
            {
                if (case_insensitive_match(s, e, endTag))
                {
                    close = e;
                    break;
                }
                ++e;
            }
            i = (close == std::string::npos) ? n : skip_tag(s, close);
            continue;
        }

        // Any other tag: skip it.
        i = skip_tag(s, i);
    }
    return r;
}

static std::string num10(std::size_t v)
{
    char b[24];
    std::snprintf(b, sizeof b, "%010zu", v);
    return std::string(b);
}

static std::string build_header(std::size_t startHtml, std::size_t endHtml,
                                std::size_t startFrag, std::size_t endFrag)
{
    std::string h;
    h += "Version:0.9\r\n";
    h += "StartHTML:"     + num10(startHtml) + "\r\n";
    h += "EndHTML:"       + num10(endHtml)   + "\r\n";
    h += "StartFragment:" + num10(startFrag) + "\r\n";
    h += "EndFragment:"   + num10(endFrag)   + "\r\n";
    return h;
}

std::string generate_html_format(const std::string& html)
{
    static const std::string SF = "<!--StartFragment-->";
    static const std::string EF = "<!--EndFragment-->";

    // Measure the headers once with dummy values.
    const std::size_t headerLen = build_header(0, 0, 0, 0).size();

    // Locate the body. Degrade gracefully if it's missing or unterminated.
    const BodySpan b = find_body(html);
    const std::size_t startBegin = b.found ? b.startBegin : 0;
    const std::size_t endEnd = (b.found && b.endFound) ? b.endEnd : html.size();

    // Assemble the content: prefix + <!--StartFragment--> + <body>..</body>
    //                       + <!--EndFragment--> + suffix.
    std::string content;
    content.reserve(html.size() + SF.size() + EF.size());
    content.append(html, 0, startBegin);
    content.append(SF);
    content.append(html, startBegin, endEnd - startBegin);
    content.append(EF);
    content.append(html, endEnd, std::string::npos);

    // Offsets are byte positions from the very start of the payload.
    const std::size_t startHtml = headerLen;
    const std::size_t endHtml = headerLen + content.size();
    const std::size_t startFrag = headerLen + startBegin + SF.size(); // at '<body'
    const std::size_t endFrag = headerLen + endEnd + SF.size(); // just past '</body>'

    return build_header(startHtml, endHtml, startFrag, endFrag) + content;
}

static void do_open_hyperlink(HWND hWnd, const std::wstring& url)
{
    const std::string address = Util::wide_string_to_string(url);
    std::wstring target;
    if (HyperlinkPolicy::isWebOrMailAddress(address))
        target = url;
    else if (Util::toLower(address.substr(0, 5)) == "file:")
    {
        std::optional<std::wstring> file = HyperlinkPolicy::openableLocalFile(
            Util::string_to_wide_string(fileUriToWindowsPath(address)));
        if (!file)
            return;
        target = std::move(*file);
    }
    else
    {
        LOG_WRN("link: not opened: " << address);
        return;
    }

    ShellExecuteW(hWnd, NULL, target.c_str(), NULL, NULL, SW_SHOW);
}

struct MonitorInfo
{
    HMONITOR hMonitor;
    DWORD dwFlags;
};

typedef std::vector<MonitorInfo> Monitors;

BOOL monitorEnum(HMONITOR monitor, HDC, LPRECT, LPARAM data)
{
    MONITORINFO monitorInfo{};
    monitorInfo.cbSize = sizeof(monitorInfo);
    GetMonitorInfo(monitor, &monitorInfo);

    Monitors& monitors = *reinterpret_cast<Monitors*>(data);
    monitors.push_back(MonitorInfo{monitor, monitorInfo.dwFlags});
    return true;
}

Monitors getMonitors()
{
    Monitors monitors;
    EnumDisplayMonitors(nullptr, nullptr, monitorEnum, reinterpret_cast<LPARAM>(&monitors));
    return monitors;
}

static void exchangeMonitors(DocumentTab& data)
{
    Monitors monitors(getMonitors());
    if (monitors.size() < 2)
        return;

    WindowState* presentationWindow = findWindow(data.hWnd);
    if (!presentationWindow)
        return;

    if (!presentationWindow->isPresFullScreen)
        return;

    WindowState* consoleWindow = data.hConsoleWnd ? findWindow(data.hConsoleWnd) : nullptr;

    HMONITOR hConsoleMonitor = data.hConsoleWnd ? MonitorFromWindow(data.hConsoleWnd, MONITOR_DEFAULTTONEAREST) : 0;
    HMONITOR hPresentationMonitor = MonitorFromWindow(data.hWnd, MONITOR_DEFAULTTONEAREST);

    size_t origConsoleMonitor = 0;
    size_t origPresentationMonitor = 0;
    for (size_t i = 0; i < monitors.size(); ++i)
    {
        if (hConsoleMonitor && monitors[i].hMonitor == hConsoleMonitor)
            origConsoleMonitor = i;
        if (monitors[i].hMonitor == hPresentationMonitor)
            origPresentationMonitor = i;
    }

    leave_full_screen(*presentationWindow);

    size_t newPresentationMonitor = origPresentationMonitor;

    if (consoleWindow)
    {
        leave_full_screen(*consoleWindow);

        size_t newConsoleMonitor = (origConsoleMonitor + 1) % monitors.size();
        if (newConsoleMonitor == newPresentationMonitor)
            newPresentationMonitor = (newPresentationMonitor + 1) % monitors.size();

        enter_full_screen(*consoleWindow, monitors[newConsoleMonitor].hMonitor, false);
    }
    else
    {
        newPresentationMonitor = (newPresentationMonitor + 1) % monitors.size();
    }

    enter_full_screen(*presentationWindow, monitors[newPresentationMonitor].hMonitor, false);
}

static std::string pathToURI(const Poco::Path& path)
{
    auto uri = Poco::URI(path);

    if (path.getNode() == "")
        return uri.toString();

    uri.setHost(path.getNode());
    return uri.toString();
}

static std::vector<FilenameAndUri> fileOpenDialog(HWND hWnd,
                                                  const std::wstring& title,
                                                  const std::vector<COMDLG_FILTERSPEC>& filters,
                                                  bool multiSelect)
{
    IFileOpenDialog* dialog;

    if (!SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER,
                                    IID_IFileOpenDialog, reinterpret_cast<void**>(&dialog))))
        fatal("CoCreateInstance(CLSID_FileOpenDialog) failed");

    if (!title.empty())
        dialog->SetTitle(title.c_str());

    if (!filters.empty())
        if (!SUCCEEDED(dialog->SetFileTypes(filters.size(), filters.data())))
            fatal("dialog->SetFileTypes() failed");

    FILEOPENDIALOGOPTIONS options;
    if (SUCCEEDED(dialog->GetOptions(&options)))
    {
        if (multiSelect)
            options |= FOS_ALLOWMULTISELECT;
        options &= ~FOS_DONTADDTORECENT;
        dialog->SetOptions(options);
    }

    HRESULT dialogResult = dialog->Show(hWnd);

    if (!SUCCEEDED(dialogResult))
        return {};

    std::vector<FilenameAndUri> result;

    IShellItemArray* items;
    if (!SUCCEEDED(dialog->GetResults(&items)))
        fatal("dialog->GetResults() failed");

    DWORD numItems;
    if (!SUCCEEDED(items->GetCount(&numItems)))
        fatal("items->GetCount() failed");

    for (int i = 0; i < numItems; i++)
    {
        IShellItem* item;
        PWSTR fileSysPath;
        if (SUCCEEDED(items->GetItemAt(i, &item)) &&
            SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &fileSysPath)))
        {
            auto path = Poco::Path(Util::wide_string_to_string(std::wstring(fileSysPath)));
            result.push_back({ path.getFileName(), pathToURI(path) });
            CoTaskMemFree(fileSysPath);
            item->Release();
        }
    }
    items->Release();
    dialog->Release();

    return result;
}

static std::vector<COMDLG_FILTERSPEC>getSaveAsFormats(COKitDocumentType docType)
{
    std::vector<COMDLG_FILTERSPEC> result;

    if (docType == COKitDocumentType::TEXT)
    {
        result.push_back({L"ODT", L"*.odt"});
        result.push_back({L"RTF", L"*.rtf"});
        result.push_back({L"DOCX", L"*.docx"});
        result.push_back({L"DOC", L"*.doc"});
    }
    else if (docType == COKitDocumentType::SPREADSHEET)
    {
        result.push_back({L"ODS", L"*.ods"});
        result.push_back({L"XLSX", L"*.xlsx"});
        result.push_back({L"XLS", L"*.xls"});
    }
    else if (docType == COKitDocumentType::PRESENTATION)
    {
        result.push_back({L"ODP", L"*.odp"});
        result.push_back({L"PPTX", L"*.pptx"});
        result.push_back({L"PPT", L"*.ppt"});
    }
    else if (docType == COKitDocumentType::DRAWING)
    {
        result.push_back({L"ODG", L"*.odg"});
    }

    return result;
}

static FilenameAndUri fileSaveDialog(HWND hWnd,
                                     const std::string& name,
                                     const std::string& folder,
                                     const std::vector<COMDLG_FILTERSPEC>& extensions,
                                     size_t defaultTypeIndex)
{
    IFileSaveDialog* dialog;

    if (!SUCCEEDED(CoCreateInstance(CLSID_FileSaveDialog, NULL, CLSCTX_INPROC_SERVER,
                                    IID_IFileSaveDialog, reinterpret_cast<void**>(&dialog))))
        fatal("CoCreateInstance(CLSID_FileSaveDialog) failed");

    FILEOPENDIALOGOPTIONS options;

    if (!SUCCEEDED(dialog->GetOptions(&options)))
        fatal("dialog->GetOptions() failed");

    options |= FOS_STRICTFILETYPES;

    if (!SUCCEEDED(dialog->SetOptions(options)))
        fatal("dialog->SetOptions() failed");

    if (extensions.size() > 0)
    {
        if (defaultTypeIndex >= extensions.size())
            defaultTypeIndex = 0;

        // The default extension is given without the leading "*." of the filter pattern.
        std::wstring defaultExtension = extensions[defaultTypeIndex].pszSpec;
        if (defaultExtension.starts_with(L"*."))
            defaultExtension = defaultExtension.substr(2);
        if (!SUCCEEDED(dialog->SetDefaultExtension(defaultExtension.c_str())))
            fatal("dialog->SetDefaultExtension() failed");

        if (!SUCCEEDED(dialog->SetFileTypes(extensions.size(), extensions.data())))
            fatal("dialog->SetFileTypes() failed");

        // The file type index of the dialog starts at 1.
        if (!SUCCEEDED(dialog->SetFileTypeIndex(static_cast<UINT>(defaultTypeIndex + 1))))
            fatal("dialog->SetFileTypeIndex() failed");
    }

    if (name != "" && !SUCCEEDED(dialog->SetFileName(Util::string_to_wide_string(name).c_str())))
        fatal("dialog->SetFileName() failed");

    if (folder != "")
    {
        std::wstring wfolder = Util::string_to_wide_string(folder);
        std::replace(wfolder.begin(), wfolder.end(), L'/', L'\\');

        IShellItem* psiFolder;
        if (SUCCEEDED(SHCreateItemFromParsingName(wfolder.c_str(), nullptr, IID_PPV_ARGS(&psiFolder))))
        {
            if (!SUCCEEDED(dialog->SetFolder(psiFolder)))
                fatal("dialog->SetFolder() failed");
            psiFolder->Release();
        }
    }

    if (!SUCCEEDED(dialog->Show(hWnd)))
        return {};

    IShellItem* item;
    if (!SUCCEEDED(dialog->GetResult(&item)))
        fatal("dialog->GetResult() failed");

    PWSTR fileSysPath;
    if (!SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &fileSysPath)))
        fatal("item->GetDisplayName() failed");

    auto path = Poco::Path(Util::wide_string_to_string(std::wstring(fileSysPath)));
    CoTaskMemFree(fileSysPath);
    item->Release();
    dialog->Release();

    return { path.getFileName(), pathToURI(path) };
}

static void arrangePresentationWindows(DocumentTab& data)
{
    WindowState* presentationWindow = findWindow(data.hWnd);
    if (!presentationWindow)
        return;
    WindowState* consoleWindow = data.hConsoleWnd ? findWindow(data.hConsoleWnd) : nullptr;

    Monitors monitors(getMonitors());
    presentationWindow->numMonitors = monitors.size();

    if (!presentationWindow->isPresFullScreen)
        return;

    HMONITOR laptopMonitor = 0;
    HMONITOR externalMonitor = 0;

    for (const auto& monitor : monitors)
    {
        if (monitor.dwFlags & MONITORINFOF_PRIMARY)
        {
            if (!laptopMonitor)
                laptopMonitor = monitor.hMonitor;
        }
        else
        {
            if (!externalMonitor)
                externalMonitor = monitor.hMonitor;
        }
    }

    if (!laptopMonitor || !externalMonitor)
    {
        laptopMonitor = MonitorFromWindow(data.hWnd, MONITOR_DEFAULTTONEAREST);
        externalMonitor = 0;
        for (const auto& monitor : monitors)
        {
            if (monitor.hMonitor != laptopMonitor)
            {
                externalMonitor = monitor.hMonitor;
                break;
            }
        }
    }

    leave_full_screen(*presentationWindow);
    if (consoleWindow)
        leave_full_screen(*consoleWindow);

    HMONITOR presenterMonitor = externalMonitor ? externalMonitor : laptopMonitor;

    enter_full_screen(*presentationWindow, presenterMonitor, true);

    if (consoleWindow)
    {
        if (externalMonitor)
            enter_full_screen(*consoleWindow, laptopMonitor, true);
        else
            BringWindowToTop(data.hConsoleWnd);
    }
}

// The MIME type that Windows has registered for the extension of the given file name, or an empty
// string when the extension is unknown. This is the same registry entry that the shell and the
// WebView2 read, so a file dropped on the app gets the same MIME type that the web content would
// have seen for it.
static std::string mimeTypeForFileName(const std::string& filename)
{
    const auto lastPeriod = filename.find_last_of('.');
    if (lastPeriod == std::string::npos)
        return "";

    const std::wstring extension = Util::string_to_wide_string(filename.substr(lastPeriod));

    wchar_t mimeType[200];
    DWORD numChars = sizeof(mimeType) / sizeof(mimeType[0]);
    if (AssocQueryStringW(ASSOCF_NONE, ASSOCSTR_CONTENTTYPE, extension.c_str(), nullptr, mimeType,
                          &numChars) != S_OK)
        return "";

    return Util::wide_string_to_string(std::wstring(mimeType));
}

// True for the files that go into a document instead of being opened as a document of their own.
// Images and media are what the document can hold, and what the browser side already knows how to
// insert.
static bool isInsertableIntoDocument(const std::string& mimeType)
{
    return mimeType.starts_with("image/") || mimeType.starts_with("audio/") ||
        mimeType.starts_with("video/");
}

// Hand a dropped image or media file to the JS, so that it ends up in the document the same way as
// a file dropped straight onto the document view used to. The bytes travel as base64 in a posted
// web message, because the bridge to the JavaScript carries strings only. The drop point travels
// with them, in physical pixels relative to the window client area, so that the insert can happen
// where the user aimed.
static void insertDroppedFile(HWND hWnd, int tabId, const std::string& path,
                              const std::string& mimeType, const POINT& point)
{
    const std::string filename = Poco::Path(path).getFileName();

    std::ifstream stream;
    FileUtil::openFileToIFStream(path, stream, std::ios_base::in | std::ios_base::binary);
    if (!stream.is_open())
    {
        LOG_ERR("Cannot open dropped file [" << path << "]");
        return;
    }

    const std::vector<char> contents((std::istreambuf_iterator<char>(stream)),
                                     std::istreambuf_iterator<char>());
    if (contents.empty())
        return;

    // The whole file becomes one base64 string, and its length has to fit in the DWORD that
    // CryptBinaryToStringA counts characters in.
    constexpr size_t maxSize = 256 * 1024 * 1024;
    if (contents.size() > maxSize)
    {
        LOG_ERR("Dropped file [" << filename << "] is too large to insert, " << contents.size()
                                 << " bytes");
        return;
    }

    // Four base64 characters for every three bytes, rounded up, and room for the terminating NUL
    // character.
    DWORD base64Length = static_cast<DWORD>((contents.size() + 2) / 3 * 4 + 8);
    std::vector<char> base64(base64Length);
    if (!CryptBinaryToStringA((BYTE*)contents.data(), static_cast<DWORD>(contents.size()),
                              CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, base64.data(),
                              &base64Length))
    {
        const auto error = GetLastError();
        LOG_ERR("CryptBinaryToStringA failed: " << Util::win32ErrorName(error));
        return;
    }

    Poco::JSON::Object::Ptr message = new Poco::JSON::Object();
    message->set("command", "insertdroppedfile");
    message->set("name", filename);
    message->set("mimetype", mimeType);
    message->set("data", std::string(base64.data()));
    message->set("x", point.x);
    message->set("y", point.y);
    std::ostringstream oss;
    message->stringify(oss);

    PostMessageW(hWnd, CODA_WM_POSTWEBMESSAGE, (WPARAM)_strdup(oss.str().c_str()), (LPARAM)tabId);
}

static void hideDropOverlay(WindowState& data);

// The timer that watches for a drag that goes away without the overlay hearing about it.
static const int TIMER_ID_DROP_OVERLAY = 1;
// The timer of a tabbed window that holds the pending run of the live-view limit.
static const int TIMER_ID_LIVE_VIEW_LIMIT = 2;
// The timer of a tabbed window that holds the pending build of the WebView2 of the tab on show.
static const int TIMER_ID_VIEW_RESTORE = 3;

// The pathnames in a CF_HDROP file list, in their order there.
static std::vector<std::wstring> pathsInFileList(HDROP drop)
{
    std::vector<std::wstring> paths;
    const UINT numFiles = DragQueryFileW(drop, 0xFFFFFFFF, NULL, 0);
    for (UINT i = 0; i < numFiles; i++)
    {
        // The length returned does not count the terminating NUL character, so the buffer needs
        // one more.
        const UINT length = DragQueryFileW(drop, i, NULL, 0);
        if (length == 0)
            continue;

        std::wstring path(length + 1, L'\0');
        if (DragQueryFileW(drop, i, path.data(), length + 1) == 0)
            continue;
        path.resize(length);
        paths.push_back(std::move(path));
    }
    return paths;
}

// Deal with the files in a drop, whether it arrived as a WM_DROPFILES message or through the drop
// target of the overlay window. An image or media file goes into the document, everything else
// becomes one more document to open: the first one opens right away, the rest follow one by one as
// each preceding document finishes loading. The drop point is in client coordinates, and negative
// when the drop happened outside the client area, on the window frame, in which case the file goes
// in at the cursor.
static void handleDroppedFiles(HWND hWnd, HDROP drop, const POINT& dropPoint)
{
    // The starter backstage and the presenter console show no document to insert into, so
    // everything dropped on them opens as a document. Otherwise the drop goes to the document on
    // show.
    WindowState* window = findWindow(hWnd);
    DocumentTab* tab = window ? activeTabOf(*window) : nullptr;
    const bool canInsert = tab && (tab->mode == DocumentMode::EDIT || tab->mode == DocumentMode::NEW)
                           && !tab->isConsole;

    // The document view starts below the tab strip, and the page places the insert relative to
    // its own top left corner. A drop on the window frame arrives negative and stays that way,
    // which puts the insert at the cursor instead.
    // The client coordinates of a mirrored window run from the right, and the page measures from
    // the left.
    POINT documentPoint = dropPoint;
    if (window && documentPoint.x >= 0 && documentPoint.y >= 0)
    {
        const RECT area = documentArea(*window);
        const bool mirrored = (GetWindowLongW(hWnd, GWL_EXSTYLE) & WS_EX_LAYOUTRTL) != 0;
        documentPoint.x = mirrored ? area.right - documentPoint.x : documentPoint.x - area.left;
        documentPoint.y -= area.top;
    }

    bool anyDocumentToOpen = false;
    for (const std::wstring& droppedPath : pathsInFileList(drop))
    {
        auto path = Poco::Path(Util::wide_string_to_string(droppedPath));
        const std::string mimeType = mimeTypeForFileName(path.getFileName());

        if (canInsert && isInsertableIntoDocument(mimeType))
        {
            insertDroppedFile(hWnd, tab->tabId, path.toString(), mimeType, documentPoint);
            continue;
        }

        filenamesAndUrisToOpen.push_back({ path.getFileName(), pathToURI(path) });
        anyDocumentToOpen = true;
    }

    if (anyDocumentToOpen)
        load_next_document();
}

// The drop target of the overlay window. Windows looks for a drop target by hit-testing the window
// under the pointer, so this one gets the drops that would otherwise go to the web view.
class FileDropTarget final : public IDropTarget
{
public:
    FileDropTarget(HWND hWnd)
        : m_hWnd(hWnd)
    {
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override
    {
        if (riid == IID_IUnknown || riid == IID_IDropTarget)
        {
            *object = static_cast<IDropTarget*>(this);
            AddRef();
            return S_OK;
        }
        *object = nullptr;
        return E_NOINTERFACE;
    }

    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&m_referenceCount); }

    ULONG STDMETHODCALLTYPE Release() override
    {
        const LONG count = InterlockedDecrement(&m_referenceCount);
        if (count == 0)
            delete this;
        return count;
    }

    HRESULT STDMETHODCALLTYPE DragEnter(IDataObject* dataObject, DWORD, POINTL,
                                        DWORD* effect) override
    {
        m_hasFiles = holdsFileList(dataObject);
        *effect = m_hasFiles ? DROPEFFECT_COPY : DROPEFFECT_NONE;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE DragOver(DWORD, POINTL, DWORD* effect) override
    {
        *effect = m_hasFiles ? DROPEFFECT_COPY : DROPEFFECT_NONE;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE DragLeave() override
    {
        if (WindowState* window = findWindow(m_hWnd))
            hideDropOverlay(*window);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Drop(IDataObject* dataObject, DWORD, POINTL point,
                                   DWORD* effect) override
    {
        *effect = DROPEFFECT_NONE;
        if (WindowState* window = findWindow(m_hWnd))
            hideDropOverlay(*window);

        FORMATETC format = { CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
        STGMEDIUM medium;
        if (dataObject->GetData(&format, &medium) != S_OK)
            return S_OK;

        // The drop point comes in screen coordinates, and the overlay covers the client area of the
        // document window, so the client coordinates of the window are what the document sees.
        POINT clientPoint = { point.x, point.y };
        ScreenToClient(m_hWnd, &clientPoint);

        handleDroppedFiles(m_hWnd, static_cast<HDROP>(medium.hGlobal), clientPoint);
        ReleaseStgMedium(&medium);

        *effect = DROPEFFECT_COPY;
        return S_OK;
    }

private:
    static bool holdsFileList(IDataObject* dataObject)
    {
        FORMATETC format = { CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
        return dataObject && dataObject->QueryGetData(&format) == S_OK;
    }

    HWND m_hWnd;
    LONG m_referenceCount = 1;
    bool m_hasFiles = false;
};

// The web view covers the whole client area and takes any drop there itself, so a file dropped on
// the document view never reaches the app. Raising this transparent window over the web view for as
// long as the drag lasts is what brings the drop to the app, with the paths of the dropped files.
// The web view reports the arriving drag, as it still sees the drag events until the overlay covers
// it.
static void showDropOverlay(WindowState& data)
{
    // Where the document view of the window is on the screen. The overlay is a window of its own
    // rather than a child window, because only a top-level window can be made transparent with a
    // layer, and it is owned by the document window, which keeps it above that window and takes it
    // away when the document window goes. It stops short of the tab strip, which takes its own
    // drags.
    // With exactly two points, MapWindowPoints() keeps left less than right also when it maps out
    // of a mirrored window.
    RECT bounds = documentArea(data);
    MapWindowPoints(data.hWnd, HWND_DESKTOP, reinterpret_cast<POINT*>(&bounds), 2);
    const int width = bounds.right - bounds.left;
    const int height = bounds.bottom - bounds.top;
    const POINT topLeft = { bounds.left, bounds.top };

    if (!data.hOverlayWnd)
    {
        data.hOverlayWnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                                           overlayWindowClass, L"", WS_POPUP, topLeft.x, topLeft.y,
                                           width, height, data.hWnd, NULL,
                                           appInstance, NULL);
        if (!data.hOverlayWnd)
        {
            const auto error = GetLastError();
            LOG_ERR("CreateWindowExW() for the drop overlay failed: "
                    << Util::win32ErrorName(error) << ", owner window " << data.hWnd << ", size "
                    << width << "x" << height);
            return;
        }

        // Just short of fully transparent. The window has to be visible to be hit-tested as a drop
        // target, but the document has to stay readable under it.
        if (!SetLayeredWindowAttributes(data.hOverlayWnd, 0, 1, LWA_ALPHA))
        {
            const auto error = GetLastError();
            LOG_ERR("SetLayeredWindowAttributes() for the drop overlay failed: "
                    << Util::win32ErrorName(error));
        }

        data.dropTarget = new FileDropTarget(data.hWnd);
        const HRESULT hr = RegisterDragDrop(data.hOverlayWnd, data.dropTarget);
        if (hr != S_OK)
        {
            LOG_ERR("RegisterDragDrop() failed: " << Util::hresultName(hr));
            data.dropTarget->Release();
            data.dropTarget = nullptr;
            DestroyWindow(data.hOverlayWnd);
            data.hOverlayWnd = 0;
            return;
        }
    }

    SetWindowPos(data.hOverlayWnd, HWND_TOP, topLeft.x, topLeft.y, width, height,
                 SWP_SHOWWINDOW | SWP_NOACTIVATE);

    SetTimer(data.hWnd, TIMER_ID_DROP_OVERLAY, 500, NULL);
}

static void hideDropOverlay(WindowState& data)
{
    if (!data.hOverlayWnd)
        return;

    KillTimer(data.hWnd, TIMER_ID_DROP_OVERLAY);
    ShowWindow(data.hOverlayWnd, SW_HIDE);
}

// A drag that ends on the overlay takes the overlay away with it, and so does one that leaves it.
// A drag can also pass over the web view and be gone again before the overlay is up, and then
// nothing else would ever take it away, and it would sit in front of the document and swallow the
// input meant for it. A drag holds a mouse button down, so the button coming up says the drag is
// over, whether the overlay saw any of it or not.
static void checkDropOverlayStillNeeded(WindowState& data)
{
    const bool buttonIsDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) ||
        (GetAsyncKeyState(VK_RBUTTON) & 0x8000);

    if (!buttonIsDown)
        hideDropOverlay(data);
}

static void destroyDropOverlay(WindowState& data)
{
    if (!data.hOverlayWnd)
        return;

    RevokeDragDrop(data.hOverlayWnd);
    data.dropTarget->Release();
    data.dropTarget = nullptr;
    DestroyWindow(data.hOverlayWnd);
    data.hOverlayWnd = 0;
}

// Identifier for the Ctrl+Shift+I hotkey that opens the WebView2 developer
// tools. The range 0x0000 to 0xBFFF is reserved for application hotkeys.
static const int HOTKEY_ID_DEVTOOLS = 0x00DA;

static void bringToFront(HWND hWnd)
{
    if (IsIconic(hWnd))
        ShowWindow(hWnd, SW_RESTORE);
    SetForegroundWindow(hWnd);
}

static void openStarterWindow();

// No web view can be made while the message of the other instance is handled, so the rest is posted.
static void openForwardedDocuments(const StringVector& uris)
{
    if (uris.empty())
    {
        PostMessageW(hiddenOwnerWindow, CODA_WM_OPENSTARTERWINDOW, 0, 0);
        return;
    }

    // A queue that is not empty is being worked through, and gets to these documents too.
    const bool queueIdle = filenamesAndUrisToOpen.empty();
    for (std::size_t i = 0; i < uris.size(); i++)
        filenamesAndUrisToOpen.push_back(
            { Poco::Path(fileUriToWindowsPath(uris[i])).getFileName(), uris[i] });
    if (queueIdle)
        load_next_document();
}

// Window procedure for a hidden window used as clipboard owner. It lives for the whole app run, so
// its delayed-render promise only has to be materialized (WM_RENDERALLFORMATS) once, when the app
// exits, not when an individual document window closes. Also used as parent window for the file
// open and save dialogs, to open the documents waiting in filenamesAndUrisToOpen one at a time, and
// to take the documents of another instance.
static LRESULT CALLBACK HiddenOwnerWndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
        case WM_RENDERFORMAT:
        {
            UINT format = (UINT)wParam;
            std::string mimeType = MIME_type_for_clipboard_format(format);
            if (!mimeType.empty())
            {
                HANDLE hData = copyEngineClipboardData(format, mimeType);
                if (hData)
                    SetClipboardData(format, hData);
            }
            return 0;
        }

        case WM_RENDERALLFORMATS:
            // This window is about to be destroyed (the app is exiting) while it still owns the
            // clipboard with formats it only promised. Render them all now, so the content outlives
            // the app. The engine still holds the one shared clipboard, so the bytes are available.
            materialize_clipboard_formats();
            return 0;

        case WM_DESTROYCLIPBOARD:
            weOwnTheClipboard = false;
            return 0;

        case WM_QUERYENDSESSION:
            // Windows ends the process once the session ends, so the documents are saved first.
            // The session ends even if a save fails, since the file keeps what the last save wrote.
            saveAllForSessionEnd();
            return TRUE;

        case WM_ENDSESSION:
            if (!wParam)
                sessionEndCancelled();
            return 0;

        case CODA_WM_SHOWFILEPICKER:
        {
            // The engine asked for a file (see filePickerProviderPick). Show the open
            // dialog here on the UI thread and answer the engine's completion; the
            // engine's main loop keeps running while the dialog is open.
            std::unique_ptr<FilePickerRequest> request(
                reinterpret_cast<FilePickerRequest*>(wParam));

            std::vector<COMDLG_FILTERSPEC> filterSpecs;
            for (auto const& f : request->filters)
                filterSpecs.push_back({ f.first.c_str(), f.second.c_str() });

            const HWND foreground = GetForegroundWindow();
            const HWND owner = findWindow(foreground) ? foreground : hiddenOwnerWindow;
            if (request->save)
            {
                std::string name;
                std::string folder;
                if (!request->suggestedUri.empty())
                {
                    const std::string path = fileUriToWindowsPath(request->suggestedUri);
                    const std::size_t lastSlash = path.find_last_of('\\');
                    name = path.substr(lastSlash + 1);
                    if (lastSlash != std::string::npos)
                        folder = path.substr(0, lastSlash);
                }
                FilenameAndUri saveResult = fileSaveDialog(owner, name, folder, filterSpecs);
                request->pfnPicked(request->pContext,
                                   saveResult.uri.empty() ? nullptr : saveResult.uri.c_str());
                return 0;
            }
            auto openResult = fileOpenDialog(owner, request->title, filterSpecs, false);
            if (!openResult.empty())
                request->pfnPicked(request->pContext, openResult[0].uri.c_str());
            else
                request->pfnPicked(request->pContext, nullptr);
            return 0;
        }

        case CODA_WM_LOADNEXTDOCUMENT:
            if (filenamesAndUrisToOpen.size() > 0)
            {
                auto nextDocument = filenamesAndUrisToOpen.front();
                filenamesAndUrisToOpen.pop_front();
                openCOOLWindow(nextDocument, DocumentMode::EDIT, nullptr);
            }
            return 0;

        case WM_COPYDATA:
        {
            const auto data = reinterpret_cast<const COPYDATASTRUCT*>(lParam);
            if (!acceptsForwardedDocuments || data->dwData != COPYDATA_OPENDOCUMENTS)
                return FALSE;
            openForwardedDocuments(
                StringVector::tokenize(static_cast<const char*>(data->lpData), data->cbData));
            return TRUE;
        }

        case CODA_WM_OPENSTARTERWINDOW:
            openStarterWindow();
            return 0;

        case CODA_WM_RETRYAFTERUNLOADING:
            retryLoadAfterUnloading((int)wParam);
            return 0;

        case CODA_WM_SAVEASFAILED:
            if (DocumentTab* tab = findTab((int)wParam))
                draftSaveAsEnded(*tab, false);
            return 0;

        case CODA_WM_ASKSAVELOCALLY:
            askToSaveLocally((int)wParam, lParam != 0);
            return 0;

        case CODA_WM_ASKLOGIN:
        {
            std::unique_ptr<LoginRequest> request(reinterpret_cast<LoginRequest*>(wParam));
            queueLogin(std::move(request));
            return 0;
        }

        case CODA_WM_LOADACCOUNTPAGE:
        {
            std::unique_ptr<AccountPageLoad> load(reinterpret_cast<AccountPageLoad*>(wParam));
            DocumentTab* account = findTab(load->accountTabId);
            if (!account)
            {
                LOG_DBG("The account window closed before its first page loaded");
                return 0;
            }

            account->signInProvider = std::move(load->signInProvider);
            account->webView->Navigate(load->url.c_str());
            return 0;
        }

        case CODA_WM_ENGINESETTINGS:
        {
            std::unique_ptr<EngineSettingsAnswer> answer(
                reinterpret_cast<EngineSettingsAnswer*>(wParam));
            if (DocumentTab* account = findTab(answer->accountTabId))
                rememberEngineSettings(*account, answer->message);
            return 0;
        }

        case WM_TIMER:
            reloadAfterUnloading((int)wParam);
            return 0;
    }
    return DefWindowProc(hWnd, message, wParam, lParam);
}

// The theme the title bars were last set to, which the "Signing in" cover follows.
static bool isTitleBarDark = false;

// The dark window frame and the text over it. Windows has no system colour for either.
constexpr COLORREF DARK_FRAME = RGB(0x12, 0x12, 0x12);
constexpr COLORREF DARK_FRAME_TEXT = RGB(0xe8, 0xe8, 0xe8);
// Made once at the start, for the window class and the "Signing in" cover.
static HBRUSH darkFrameBrush = nullptr;

static LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    // The system draws the caption buttons of a window with the strip in its title bar, and it
    // handles the mouse over them. WM_NCHITTEST asks it below, after the top resize border.
    WindowState* frameWindow = findWindow(hWnd);
    if (frameWindow && hasStripInTitleBar(*frameWindow) && message != WM_NCHITTEST)
    {
        LRESULT result;
        if (DwmDefWindowProc(hWnd, message, wParam, lParam, &result))
            return result;
    }

    switch (message)
    {
        // The "Signing in" cover is the only STATIC control in these windows, and it
        // follows the theme as the title bar does.
        case WM_CTLCOLORSTATIC:
        {
            const HDC dc = reinterpret_cast<HDC>(wParam);
            SetBkMode(dc, TRANSPARENT);
            if (!isTitleBarDark)
            {
                SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));
                return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
            }

            SetTextColor(dc, DARK_FRAME_TEXT);
            return reinterpret_cast<LRESULT>(darkFrameBrush);
        }

        case WM_NCCALCSIZE:
        {
            if (!wParam || !frameWindow || !hasStripInTitleBar(*frameWindow))
                return DefWindowProc(hWnd, message, wParam, lParam);

            // The client area takes the place of the title bar and of the resize border above it,
            // and the system keeps the borders at the sides and at the bottom. The client area
            // starts at the top of the window also in a maximized window, which reaches above the
            // screen by the height of that border. DWM places the caption buttons from the top of
            // the window in both cases.
            NCCALCSIZE_PARAMS* params = reinterpret_cast<NCCALCSIZE_PARAMS*>(lParam);
            const LONG top = params->rgrc[0].top;
            const LRESULT result = DefWindowProc(hWnd, message, wParam, lParam);
            params->rgrc[0].top = top;
            return result;
        }

        case WM_NCHITTEST:
        {
            const LRESULT result = DefWindowProc(hWnd, message, wParam, lParam);
            if (result != HTCLIENT || !frameWindow || !hasStripInTitleBar(*frameWindow))
                return result;

            // The strip takes the clicks on itself, so what comes here is the top resize border,
            // the caption buttons, or the part of the title bar between the strip and the
            // buttons. The resize border reaches over the buttons, as on a normal title bar.
            POINT point = { static_cast<short>(LOWORD(lParam)),
                            static_cast<short>(HIWORD(lParam)) };
            ScreenToClient(hWnd, &point);
            RECT client;
            GetClientRect(hWnd, &client);
            const int border = topResizeBorderHeight(hWnd);
            if (!IsZoomed(hWnd) && point.y < border)
            {
                // The hit test codes name the sides of the screen, also in a mirrored window,
                // whose client coordinates run from the right.
                const bool mirrored = (GetWindowLongW(hWnd, GWL_EXSTYLE) & WS_EX_LAYOUTRTL) != 0;
                if (point.x < border)
                    return mirrored ? HTTOPRIGHT : HTTOPLEFT;
                if (point.x >= client.right - border)
                    return mirrored ? HTTOPLEFT : HTTOPRIGHT;
                return HTTOP;
            }
            LRESULT buttonResult;
            if (DwmDefWindowProc(hWnd, message, wParam, lParam, &buttonResult))
                return buttonResult;
            if (point.y < titleBarFrameHeight(*frameWindow))
                return HTCAPTION;
            return HTCLIENT;
        }

        case WM_PAINT:
        {
            if (!frameWindow || !hasStripInTitleBar(*frameWindow))
                return DefWindowProc(hWnd, message, wParam, lParam);

            // Black is clear in the frame that DWM extends into the client area, so the frame and
            // the caption buttons show around the strip.
            PAINTSTRUCT paint;
            HDC dc = BeginPaint(hWnd, &paint);
            RECT frame;
            GetClientRect(hWnd, &frame);
            frame.bottom =
                std::min(frame.bottom, static_cast<LONG>(titleBarFrameHeight(*frameWindow)));
            FillRect(dc, &frame, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
            EndPaint(hWnd, &paint);
            return 0;
        }

        case WM_CREATE:
            {
                // Accept files dragged from Explorer onto the window, which arrive as WM_DROPFILES.
                DragAcceptFiles(hWnd, TRUE);

                // Set the title bar before the window is shown, so it is never drawn in the wrong
                // theme first.
                applyTitleBarTheme(hWnd);

                // Contrary to documentation, when you use CW_USEDEFAULT for the x and y parameters
                // in the CreateWindowW() call, Windows will occasionally place the window so that
                // it is partially obscured by the taskbar. Workaround for that.

                MONITORINFO monitorInfo;
                monitorInfo.cbSize = sizeof(monitorInfo);
                GetMonitorInfoW(MonitorFromWindow(hWnd, MONITOR_DEFAULTTOPRIMARY), &monitorInfo);

                CREATESTRUCT *cs = (CREATESTRUCT *)lParam;

                int x = cs->x, y = cs->y;

                if (cs->cx < (monitorInfo.rcWork.right - monitorInfo.rcWork.left))
                {
                    if (cs->x < monitorInfo.rcWork.left)
                    {
                        // Left edge obscured by taskbar at the left. Move window right by the width
                        // of the taskbar.
                        x = cs->x + (monitorInfo.rcWork.left - monitorInfo.rcMonitor.left);
                    } else if (cs->x + cs->cx > monitorInfo.rcWork.right)
                    {
                        // Left edge obscured by taskbar at the right. Move window left.
                        x = cs->x - (monitorInfo.rcMonitor.right - monitorInfo.rcWork.right);
                    }
                }
                if (cs->cy < (monitorInfo.rcWork.bottom - monitorInfo.rcWork.top))
                {
                    if (cs->y < monitorInfo.rcWork.top)
                    {
                        // Top edge obscured by taskbar at the top. Move window down by the height
                        // of the taskbar.
                        y = cs->y + (monitorInfo.rcWork.top - monitorInfo.rcMonitor.top);
                    } else if (cs->y + cs->cy > monitorInfo.rcWork.bottom)
                    {
                        // Bottom edge obscured by taskbar at the bottom. Move window up.
                        y = cs->y - (monitorInfo.rcMonitor.bottom - monitorInfo.rcWork.bottom);
                    }
                }

                if (x != cs->x || y != cs->y)
                    SetWindowPos(hWnd, NULL, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
                return 0;
            }

        case WM_SIZING:
            {
                int minimumWidth = 1000, minimumHeight = 800;

                HMONITOR monitor = MonitorFromWindow(hWnd, MONITOR_DEFAULTTONEAREST);
                MONITORINFO monitorInfo;
                monitorInfo.cbSize = sizeof(monitorInfo);
                if (GetMonitorInfoW(monitor, &monitorInfo))
                {
                    // If the monitor has a "reasonable" aspect ratio (1:1 to 2:1) (taking into
                    // account it might be in landscape or portrait orientation), set minimum width
                    // to a quarter of monitor width and minimum height to a third of monitior
                    // height. (Because COOL requires more essential space in the vertical
                    // direction, I think.)
                    double aspectRatio =
                        (double)(monitorInfo.rcWork.right - monitorInfo.rcWork.left) / (monitorInfo.rcWork.bottom - monitorInfo.rcWork.top);
                    if (aspectRatio >= 0.49 && aspectRatio <= 2.01)
                    {
                        // Reasonable case
                        minimumWidth = (monitorInfo.rcWork.right - monitorInfo.rcWork.left) / 4;
                        minimumHeight = (monitorInfo.rcWork.bottom - monitorInfo.rcWork.top) / 3;
                    }
                    else if (aspectRatio < 0.49)
                    {
                        // Very narrow, set just minimum height
                        minimumHeight = (monitorInfo.rcWork.bottom - monitorInfo.rcWork.top) / 3;
                    }
                    else if (aspectRatio > 2.01)
                    {
                        // Very wide, set just minimum width
                        minimumWidth = (monitorInfo.rcWork.right - monitorInfo.rcWork.left) / 4;
                    }
                }

                RECT* rect = (RECT*)lParam;
                if (rect->right - rect->left < minimumWidth)
                {
                    switch (wParam)
                    {
                        case WMSZ_LEFT:
                        case WMSZ_TOPLEFT:
                        case WMSZ_BOTTOMLEFT:
                            rect->left = rect->right - minimumWidth;
                            break;
                        case WMSZ_RIGHT:
                        case WMSZ_TOPRIGHT:
                        case WMSZ_BOTTOMRIGHT:
                            rect->right = rect->left + minimumWidth;
                            break;
                        case WMSZ_TOP:
                        case WMSZ_BOTTOM:
                            {
                                // Weird case, resizing height but still the width goes below the
                                // minimum? Grow width on both sizes.
                                auto mid = (rect->left + rect->right) / 2;
                                rect->left = mid - minimumWidth/2;
                                rect->right = rect->left + minimumWidth;
                            }
                            break;
                    }
                }
                if (rect->bottom - rect->top < minimumHeight)
                {
                    switch (wParam)
                    {
                        case WMSZ_TOP:
                        case WMSZ_TOPLEFT:
                        case WMSZ_TOPRIGHT:
                            rect->top = rect->bottom - minimumHeight;
                            break;
                        case WMSZ_BOTTOM:
                        case WMSZ_BOTTOMLEFT:
                        case WMSZ_BOTTOMRIGHT:
                            rect->bottom = rect->top + minimumHeight;
                            break;
                        case WMSZ_LEFT:
                        case WMSZ_RIGHT:
                            {
                                // Weird case, resizing width but still the height goes below the
                                // minimum? Grow height on both sizes.
                                auto mid = (rect->top + rect->bottom) / 2;
                                rect->top = mid - minimumHeight/2;
                                rect->bottom = rect->top + minimumHeight;
                            }
                            break;
                    }
                }
            }
            return TRUE;

        case WM_SIZE:
            if (WindowState* window = findWindow(hWnd))
                layoutTabs(*window);
            break;

        case WM_SETFOCUS:
            if (WindowState* window = findWindow(hWnd))
            {
                DocumentTab* tab = activeTabOf(*window);
                if (tab && tab->webViewController)
                    tab->webViewController->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
            }
            break;

        case WM_DPICHANGED:
        {
            const RECT* newRect = (RECT*)lParam;
            SetWindowPos(hWnd, NULL, newRect->left, newRect->top, newRect->right - newRect->left,
                         newRect->bottom - newRect->top, SWP_NOZORDER | SWP_NOACTIVATE);
        }
        break;

        case WM_DISPLAYCHANGE:
        {
            WindowState* window = findWindow(hWnd);
            DocumentTab* tab = window ? activeTabOf(*window) : nullptr;
            if (tab && (tab->hConsoleWnd || window->isPresFullScreen))
            {
                int numMonitors = getMonitors().size();
                if (window->numMonitors != numMonitors)
                    arrangePresentationWindows(*tab);
            }
        }
        break;

        case WM_SETTINGCHANGE:
            // Take into account the systme theme changes and use that for the titlebar in
            // case the in-app theme preference is not set. `applyTitleBarThemeToAllWindows`
            // need not be called since each window receives this message.
            if (lParam && wcscmp((const wchar_t*)lParam, L"ImmersiveColorSet") == 0)
                applyTitleBarTheme(hWnd);
        break;

        case WM_QUERYENDSESSION:
            // Each top-level window gets the message, and the first one to get it saves the
            // documents.
            saveAllForSessionEnd();
            return TRUE;

        case WM_ENDSESSION:
            if (!wParam)
                sessionEndCancelled();
            return 0;

        case WM_CLOSE:
        {
            WindowState* window = findWindow(hWnd);
            if (window && !window->tabIds.empty())
            {
                // Each document gets the close it would get if it were the only one here, one
                // after the other, and the last one takes the window with it.
                window->closingAll = true;
                requestCloseTab(hWnd, window->tabIds.front());
                break;
            }
            DestroyWindow(hWnd);
            break;
        }

        case WM_DESTROY:
            if (WindowState* window = findWindow(hWnd))
            {
                destroyDropOverlay(*window);
                // The kits drop the documents' data later, so count the windows.
                if (windows.size() == 1)
                {
                    stopServer();
                    // A recovered document that the user has not decided on makes the next start
                    // ask.
                    RecoveredDocuments::endReopeningIfDecided();
                }
            }
            break;

        case WM_NCDESTROY:
        {
            WindowState* window = findWindow(hWnd);
            if (window)
            {
                if (window->stripController)
                {
                    window->stripController->Close();
                    window->stripController = nullptr;
                }
                window->stripWebView = nullptr;
                windows.erase(hWnd);
                // New documents go to another tabbed window, if there is one left.
                if (tabbedWindow == hWnd)
                {
                    tabbedWindow = 0;
                    for (const auto& i : windows)
                    {
                        if (i.second.isTabbed && !i.second.holdsSecondaryView)
                        {
                            tabbedWindow = i.first;
                            break;
                        }
                    }
                }
            }
            break;
        }

        case CODA_WM_EXECUTESCRIPT:
        {
            DocumentTab* tab = findTab((int)lParam);
            if (tab && tab->editorFrame)
                tab->editorFrame->ExecuteScript(
                    Util::string_to_wide_string(std::string((char*)wParam)).c_str(), nullptr);
            else if (tab && tab->webView)
                tab->webView->ExecuteScript(
                    Util::string_to_wide_string(std::string((char*)wParam)).c_str(),
                    Microsoft::WRL::Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
                        [](HRESULT /*errorCode*/, LPCWSTR /*resultObjectAsJson*/) -> HRESULT
                        {
                            // LOG_TRC(Util::wide_string_to_string(resultObjectAsJson));
                            return S_OK;
                        })
                        .Get());
            std::free((char*)wParam);
            break;
        }

        case CODA_WM_POSTWEBMESSAGE:
        {
            DocumentTab* tab = findTab((int)lParam);
            if (tab && tab->editorFrame)
                tab->editorFrame->PostWebMessageAsJson(
                    Util::string_to_wide_string(std::string((char*)wParam)).c_str());
            else if (tab && tab->webView)
                tab->webView->PostWebMessageAsJson(
                    Util::string_to_wide_string(std::string((char*)wParam)).c_str());
            std::free((char*)wParam);
            break;
        }

        case CODA_WM_SHOWREASON:
        {
            std::unique_ptr<ReasonBox> box(reinterpret_cast<ReasonBox*>(wParam));
            if (windowsShowingReason.contains(hWnd))
            {
                LOG_DBG("The reason was not shown: another box is open");
                break;
            }

            windowsShowingReason.insert(hWnd);
            MessageBoxW(hWnd, box->text.c_str(), box->title.c_str(), MB_OK | MB_ICONWARNING);
            windowsShowingReason.erase(hWnd);
            break;
        }

        case CODA_WM_REFUSEREDIRECT:
        {
            std::unique_ptr<std::wstring> text(reinterpret_cast<std::wstring*>(wParam));

            const std::wstring title = translate("QObject", "Account not opened");
            MessageBoxW(hWnd, text->c_str(), title.c_str(), MB_OK | MB_ICONWARNING);
            PostMessageW(hWnd, WM_CLOSE, 0, 0);
            break;
        }

        case CODA_WM_CLOSETAB:
        {
            // The document can have moved to another window since the close was posted.
            DocumentTab* tab = findTab((int)wParam);
            WindowState* window = tab ? findWindow(tab->hWnd) : nullptr;
            if (!window)
                break;
            // A close of some other document than the next one in line is not part of closing
            // the whole window.
            if (window->tabIds.empty() || window->tabIds.front() != (int)wParam)
                window->closingAll = false;
            requestCloseTab(window->hWnd, (int)wParam);
            break;
        }

        case CODA_WM_ACTIVATEADJACENTTAB:
        {
            if (WindowState* window = findWindow(hWnd))
                activateAdjacentTab(*window, (int)wParam);
            break;
        }

        case CODA_WM_SHOWTABMENU:
            showTabContextMenu(hWnd, (int)wParam,
                               { (short)LOWORD(lParam), (short)HIWORD(lParam) });
            break;

        case CODA_WM_MOVETABTONEWWINDOW:
        {
            const POINT point = { (short)LOWORD(lParam), (short)HIWORD(lParam) };
            moveTabToNewWindow(hWnd, (int)wParam, &point);
            break;
        }

        case CODA_WM_MOVETABTOWINDOW:
        {
            if (WindowState* window = findWindow(hWnd))
                moveTabToWindow((int)wParam, *window, (int)lParam);
            break;
        }

        case WM_TIMER:
            if (wParam == TIMER_ID_DROP_OVERLAY)
            {
                if (WindowState* window = findWindow(hWnd))
                    checkDropOverlayStillNeeded(*window);
            }
            else if (wParam == TIMER_ID_LIVE_VIEW_LIMIT)
            {
                KillTimer(hWnd, TIMER_ID_LIVE_VIEW_LIMIT);
                if (WindowState* window = findWindow(hWnd))
                    enforceLiveViewLimit(*window);
            }
            else if (wParam == TIMER_ID_VIEW_RESTORE)
            {
                KillTimer(hWnd, TIMER_ID_VIEW_RESTORE);
                if (WindowState* window = findWindow(hWnd))
                    restoreActiveTabView(*window);
            }
            else
                return DefWindowProc(hWnd, message, wParam, lParam);
            break;

        case WM_DROPFILES:
        {
            // This is a drop on the window frame. A drop on the document view goes to the drop
            // target of the overlay window instead.
            HDROP drop = (HDROP)wParam;

            POINT dropPoint;
            if (!DragQueryPoint(drop, &dropPoint))
                dropPoint = { -1, -1 };

            handleDroppedFiles(hWnd, drop, dropPoint);
            DragFinish(drop);
            break;
        }

        case WM_ACTIVATE:
            // Hold the developer-tools hotkey only while this window is the
            // active one, so the key is not taken from other applications and
            // each window opens the developer tools of the document it shows.
            if (LOWORD(wParam) == WA_INACTIVE)
            {
                UnregisterHotKey(hWnd, HOTKEY_ID_DEVTOOLS);
                hideHoverCard();
            }
            else
            {
                RegisterHotKey(hWnd, HOTKEY_ID_DEVTOOLS,
                               MOD_CONTROL | MOD_SHIFT | MOD_NOREPEAT, 'I');
                // The tabbed window the user worked in last takes the next document opened.
                const WindowState* window = findWindow(hWnd);
                if (window && window->isTabbed && !window->holdsSecondaryView)
                    tabbedWindow = hWnd;
            }
            break;

        case WM_HOTKEY:
            if (wParam == HOTKEY_ID_DEVTOOLS)
            {
                WindowState* window = findWindow(hWnd);
                DocumentTab* tab = window ? activeTabOf(*window) : nullptr;
                if (tab && tab->webView)
                    tab->webView->OpenDevToolsWindow();
            }
            break;

        default:
            return DefWindowProc(hWnd, message, wParam, lParam);
            break;
    }

    return 0;
}

// From https://stackoverflow.com/questions/51334674/how-to-detect-windows-10-light-dark-mode-in-win32-application

static bool isLightTheme()
{
    int value;
    DWORD cbData = 4;
    auto res = RegGetValueW(
        HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"AppsUseLightTheme",
        RRF_RT_REG_DWORD,
        NULL,
        &value,
        &cbData);

    if (res != ERROR_SUCCESS)
        return true;

    return value == 1;
}

static bool darkModeEnabled() { return Desktop::getDarkMode().value_or(!isLightTheme()); }

// Make the native (DWM-drawn) title bar of a window match the effective dark mode. The document UI
// inside the web view follows the same state through the darkTheme parameter of the cool.html URL.
static void applyTitleBarTheme(HWND hWnd)
{
    isTitleBarDark = darkModeEnabled();
    const BOOL darkMode = isTitleBarDark ? TRUE : FALSE;
    HRESULT hr =
        DwmSetWindowAttribute(hWnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &darkMode, sizeof(darkMode));
    if (!SUCCEEDED(hr))
    {
        LOG_DBG("DwmSetWindowAttribute() for a dark title bar failed: " << Util::hresultName(hr));
        return;
    }

    // The frame around the caption buttons of a window with the strip in its title bar has the
    // background colour of the strip, which is --color-background-dark in the light palette and
    // --color-background-tabs-group in the dark one. Windows 10 has no caption colour and keeps
    // its own.
    const WindowState* window = findWindow(hWnd);
    if (window && hasStripInTitleBar(*window))
    {
        const COLORREF captionColor = darkMode ? RGB(0x30, 0x30, 0x30) : RGB(0xe8, 0xe8, 0xe8);
        DwmSetWindowAttribute(hWnd, DWMWA_CAPTION_COLOR, &captionColor, sizeof(captionColor));
    }

    // A window that is already on screen does not necessarily repaint its frame by itself, so ask
    // for that. Harmless for a window that is not visible yet (during WM_CREATE, say).
    SetWindowPos(hWnd, NULL, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

// Used when the dark mode changes for the whole application (the web UI asked for it with
// SETDARKMODE), as opposed to a platform theme change, which each window is told about separately
// with its own WM_SETTINGCHANGE.
static void applyTitleBarThemeToAllWindows()
{
    for (const auto& i : windows)
        applyTitleBarTheme(i.second.hWnd);
}

// A read-only IStream over the bytes [first, first + count) of another stream. WebView2 reads
// the response body on a thread of its own, after the handler has returned, so the stream is
// agile (FtmBase).
class MediaRangeStream final
    : public Microsoft::WRL::RuntimeClass<
          Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IStream,
          Microsoft::WRL::FtmBase>
{
public:
    MediaRangeStream(wil::com_ptr<IStream> source, ULONGLONG first, ULONGLONG count)
        : _source(std::move(source))
        , _first(first)
        , _count(count)
    {
    }

    ~MediaRangeStream() override
    {
        LOG_DBG_S("Media range " << _first << '-' << (_first + _count - 1) << ": read " << _read
                                 << " of " << _count << " bytes");
    }

    HRESULT STDMETHODCALLTYPE Read(void* buffer, ULONG size, ULONG* read) override
    {
        ULONG got = 0;
        const ULONGLONG remaining = _count - _pos;
        if (size > 0 && remaining > 0)
        {
            LARGE_INTEGER at;
            at.QuadPart = static_cast<LONGLONG>(_first + _pos);
            HRESULT hr = _source->Seek(at, STREAM_SEEK_SET, nullptr);
            if (FAILED(hr))
                return hr;
            hr = _source->Read(buffer, static_cast<ULONG>(std::min<ULONGLONG>(size, remaining)),
                               &got);
            if (FAILED(hr))
                return hr;
            _pos += got;
            _read += got;
        }
        if (read)
            *read = got;
        return got == size ? S_OK : S_FALSE;
    }

    HRESULT STDMETHODCALLTYPE Seek(LARGE_INTEGER move, DWORD origin,
                                   ULARGE_INTEGER* newPosition) override
    {
        LONGLONG base;
        switch (origin)
        {
            case STREAM_SEEK_SET:
                base = 0;
                break;
            case STREAM_SEEK_CUR:
                base = static_cast<LONGLONG>(_pos);
                break;
            case STREAM_SEEK_END:
                base = static_cast<LONGLONG>(_count);
                break;
            default:
                return STG_E_INVALIDFUNCTION;
        }
        const LONGLONG target = base + move.QuadPart;
        if (target < 0 || static_cast<ULONGLONG>(target) > _count)
            return STG_E_INVALIDFUNCTION;
        _pos = static_cast<ULONGLONG>(target);
        if (newPosition)
            newPosition->QuadPart = _pos;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Stat(STATSTG* stat, DWORD /*flags*/) override
    {
        if (!stat)
            return STG_E_INVALIDPOINTER;
        *stat = {};
        stat->type = STGTY_STREAM;
        stat->cbSize.QuadPart = _count;
        stat->grfMode = STGM_READ;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Write(const void*, ULONG, ULONG*) override
    {
        return STG_E_ACCESSDENIED;
    }
    HRESULT STDMETHODCALLTYPE SetSize(ULARGE_INTEGER) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CopyTo(IStream*, ULARGE_INTEGER, ULARGE_INTEGER*,
                                     ULARGE_INTEGER*) override
    {
        return E_NOTIMPL;
    }
    HRESULT STDMETHODCALLTYPE Commit(DWORD) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE Revert() override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE LockRegion(ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override
    {
        return E_NOTIMPL;
    }
    HRESULT STDMETHODCALLTYPE UnlockRegion(ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override
    {
        return E_NOTIMPL;
    }
    HRESULT STDMETHODCALLTYPE Clone(IStream**) override { return E_NOTIMPL; }

private:
    wil::com_ptr<IStream> _source;
    const ULONGLONG _first;
    const ULONGLONG _count;
    ULONGLONG _pos = 0;
    ULONGLONG _read = 0;
};

// The [first, end) of a "bytes=first-last", "bytes=first-" or "bytes=-count" Range header in a
// file of the given size, or nothing when the header is malformed or unsatisfiable.
static std::optional<std::pair<ULONGLONG, ULONGLONG>> parseByteRange(std::string_view header,
                                                                     ULONGLONG size)
{
    constexpr std::string_view prefix = "bytes=";
    if (!header.starts_with(prefix) || header.find(',') != std::string_view::npos)
        return std::nullopt;
    header.remove_prefix(prefix.size());

    const size_t dash = header.find('-');
    if (dash == std::string_view::npos)
        return std::nullopt;
    const std::string_view firstText = header.substr(0, dash);
    const std::string_view lastText = header.substr(dash + 1);

    // Either side may be empty; a side that is present has to be a number.
    const auto number = [](std::string_view text)
    {
        std::optional<ULONGLONG> result;
        ULONGLONG value = 0;
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
        if (error == std::errc() && end == text.data() + text.size())
            result = value;
        return result;
    };
    std::optional<ULONGLONG> first, last;
    if (!firstText.empty() && !(first = number(firstText)))
        return std::nullopt;
    if (!lastText.empty() && !(last = number(lastText)))
        return std::nullopt;

    if (!first && !last)
        return std::nullopt;
    if (!first)
    {
        // The last *last bytes of the file.
        if (*last == 0 || size == 0)
            return std::nullopt;
        return std::make_pair(*last >= size ? 0 : size - *last, size);
    }
    if (*first >= size)
        return std::nullopt;
    if (!last)
        return std::make_pair(*first, size);
    if (*last < *first)
        return std::nullopt;
    return std::make_pair(*first, *last >= size - 1 ? size : *last + 1);
}

// WebView2 reads an abandoned response stream to its end, so a Range response is capped at
// this size. Chromium accepts a short 206 on an http(s) URL only, see CODA_MEDIA_HOST.
constexpr ULONGLONG kMediaResponseChunk = 4 * 1024 * 1024;

// Answers a media request with a status and no body.
static HRESULT respondWithoutBody(ICoreWebView2Environment* env,
                                  ICoreWebView2WebResourceRequestedEventArgs* args, int status,
                                  const wchar_t* reason, const std::wstring& extraHeaders)
{
    const std::wstring headers =
        L"Access-Control-Allow-Origin: *\r\nContent-Length: 0\r\n" + extraHeaders;
    wil::com_ptr<ICoreWebView2WebResourceResponse> response;
    HRESULT hr = env->CreateWebResourceResponse(nullptr, status, reason, headers.c_str(),
                                                &response);
    if (!SUCCEEDED(hr))
    {
        LOG_ERR_S("CreateWebResourceResponse() failed");
        return hr;
    }
    return args->put_Response(response.get());
}

static HRESULT webResourceRequestedHandler(ICoreWebView2Environment* env,
                                           ICoreWebView2* /*sender*/,
                                           ICoreWebView2WebResourceRequestedEventArgs* args)
{
    wil::com_ptr<ICoreWebView2WebResourceRequest> request;
    HRESULT hr;

    hr = args->get_Request(&request);
    if (!SUCCEEDED(hr))
    {
        LOG_ERR_S("get_Request() failed");
        return hr;
    }

    wil::unique_cotaskmem_string uri;
    hr = request->get_Uri(&uri);
    if (!SUCCEEDED(hr))
    {
        LOG_ERR_S("get_Uri() failed");
        return hr;
    }

    std::string uri2 = Util::wide_string_to_string(uri.get());
    Poco::URI requestUri(uri2);
    Poco::URI::QueryParameters params = requestUri.getQueryParameters();
    std::string wopiSrc, tag;

    // Under the cool: scheme the leading "cool" of the path becomes the host.
    const std::string& path = requestUri.getPath();
    const bool isMedia = path == "/media" || path == "/cool/media";
    const bool isVtt = path == "/mediavtt" || path == "/cool/mediavtt";

    if (!isMedia && !isVtt)
    {
        LOG_WRN_S("Unhandled path [" << requestUri.getPath() << ']');
        return E_FAIL;
    }

    for (const auto& it : params)
    {
        if (it.first == "WOPISrc")
            wopiSrc = it.second;
        else if (it.first == "Tag")
            tag = it.second;
    }

    if (tag.empty() || wopiSrc.empty())
    {
        LOG_ERR_S("Missing WOPISrc or Tag in ["
                  << uri2 << ']');
        return E_FAIL;
    }

    // For some reason for local documents the WOPISrc comes
    // here with a drive letter in the host position of the URI.
    // I.e. "file://C:/Users/foo/bar.ext" =>
    // "file:///C:/Users/foo/bar.ext"
    if (wopiSrc.size() > 10)
    {
        if (isalpha((unsigned char)wopiSrc[7]) &&
            wopiSrc[8] == ':')
            wopiSrc = "file:///" +
                std::string(1, wopiSrc[7]) +
                ":" +
                wopiSrc.substr(9);
    }

    std::shared_ptr<DocumentBroker> docBroker;
    const std::string docKey = RequestDetails::getDocKey(wopiSrc);
    {
        std::lock_guard<std::mutex> lock(DocBrokersMutex);
        const auto it = DocBrokers.find(docKey);
        if (it != DocBrokers.end())
            docBroker = it->second;
    }
    if (!docBroker)
    {
        LOG_ERR_S("No DocBroker for WOPISrc [" << wopiSrc << ']');
        return E_FAIL;
    }

    // The same fields as ClientRequestDispatcher::handleMediaRequest(); most media has no "str".
    const char* field = isVtt ? "str" : "url";
    std::string mediaPath = docBroker->getEmbeddedMediaPath(tag, field);
    if (mediaPath.empty())
    {
        LOG_DBG_S("No media path for tag [" << tag << "] field [" << field << ']');
        return respondWithoutBody(env, args, 404, L"Not Found", L"");
    }

    // Yes, the same code snippet once again. FIXME: Should
    // obviously factor this out into a utility function.
    if (mediaPath.length() > 4 && mediaPath[0] == '/' &&
        mediaPath[2] == ':' && mediaPath[3] == '/')
        mediaPath = mediaPath.substr(1);

    wil::com_ptr<IStream> fileStream;
    hr = SHCreateStreamOnFileEx(Util::string_to_wide_string(mediaPath).c_str(),
                                STGM_READ | STGM_SHARE_DENY_NONE, FILE_ATTRIBUTE_NORMAL, FALSE,
                                nullptr, &fileStream);
    if (!SUCCEEDED(hr))
    {
        LOG_ERR_S("Cannot open [" << mediaPath << "]: " << hr);
        return respondWithoutBody(env, args, 404, L"Not Found", L"");
    }

    STATSTG fileStat{};
    hr = fileStream->Stat(&fileStat, STATFLAG_NONAME);
    if (!SUCCEEDED(hr))
    {
        LOG_ERR_S("Cannot stat [" << mediaPath << "]: " << hr);
        return respondWithoutBody(env, args, 404, L"Not Found", L"");
    }
    const ULONGLONG size = fileStat.cbSize.QuadPart;

    std::wstring headers = L"Content-Type: ";
    headers += isVtt ? L"text/vtt" : L"application/octet-stream";
    headers += L"\r\nAccess-Control-Allow-Origin: *\r\nAccept-Ranges: bytes\r\n"
               L"Cache-Control: no-store\r\n";

    int status = 200;
    const wchar_t* reason = L"OK";
    ULONGLONG first = 0;
    ULONGLONG end = size;
    wil::com_ptr<ICoreWebView2HttpRequestHeaders> requestHeaders;
    BOOL hasRange = FALSE;
    if (SUCCEEDED(request->get_Headers(&requestHeaders)) &&
        SUCCEEDED(requestHeaders->Contains(L"Range", &hasRange)) && hasRange)
    {
        wil::unique_cotaskmem_string range;
        if (SUCCEEDED(requestHeaders->GetHeader(L"Range", &range)))
        {
            const auto requested =
                parseByteRange(Util::wide_string_to_string(range.get()), size);
            if (!requested)
            {
                LOG_WRN_S("Unsatisfiable range [" << Util::wide_string_to_string(range.get())
                                                   << "] for [" << mediaPath << "] of " << size
                                                   << " bytes");
                return respondWithoutBody(env, args, 416, L"Range Not Satisfiable",
                                          L"Content-Range: bytes */" + std::to_wstring(size) +
                                              L"\r\n");
            }
            std::tie(first, end) = *requested;
            end = std::min<ULONGLONG>(end, first + kMediaResponseChunk);
            status = 206;
            reason = L"Partial Content";
            LOG_DBG_S("Media request for bytes " << first << '-' << (end - 1) << " of " << size
                                                 << " [" << mediaPath << ']');
            headers += L"Content-Range: bytes " + std::to_wstring(first) + L'-' +
                       std::to_wstring(end - 1) + L'/' + std::to_wstring(size) + L"\r\n";
        }
    }
    headers += L"Content-Length: " + std::to_wstring(end - first) + L"\r\n";

    wil::com_ptr<IStream> contentStream = fileStream;
    if (status == 206)
        contentStream = Microsoft::WRL::Make<MediaRangeStream>(fileStream, first, end - first).Get();

    wil::com_ptr<ICoreWebView2WebResourceResponse> response;
    hr = env->CreateWebResourceResponse(contentStream.get(), status, reason, headers.c_str(),
                                        &response);
    if (!SUCCEEDED(hr))
    {
        LOG_ERR_S("CreateWebResourceResponse() failed");
        return hr;
    }

    hr = args->put_Response(response.get());
    if (!SUCCEEDED(hr))
    {
        LOG_ERR_S("put_Response() failed");
        return hr;
    }
    return S_OK;
}

// Register the ODF IFilter (odffilter.dll) with Windows Search and the
// FullDetails / PreviewDetails property strings Explorer uses, both under
// HKCU\Software\Classes. The two bindings the MSIX manifest cannot
// express declaratively are:
//
//   - the per-extension IFilter chain Windows Search walks:
//       .odt -> PersistentHandler ->
//       PersistentAddinsRegistered\{IID_IFilter} -> IFilter CLSID
//   - the per-extension FullDetails / PreviewDetails strings under
//       SystemFileAssociations\.<ext>, which control the field list shown
//       in Properties->Details and in the preview pane (the property
//       handler itself is wired via desktop2:DesktopPropertyHandler in
//       the manifest, but it only fills the fields Explorer asks for).
//
// HKCU\Software\Classes is silo'd for packaged processes - writes from
// this process would land in a per-package virtual class hive that
// Windows Search and Explorer never read. ProcMon confirmed this even
// with unvirtualizedResources and with a self-respawned breakaway child:
// the silo follows packaged-EXE images regardless. So instead we build a
// .reg file and shell out to System32\reg.exe (unpackaged, escapes the
// silo with the DesktopAppBreakaway attribute). reg.exe writes the
// values to real HKCU where the shell looks for them.
//
// Idempotent on every launch.
//
// Limitation: HKCU writes survive package uninstall. Users who remove
// Collabora Office may continue to see (silent) failed lookups for ODF
// IFilter until the keys are pruned.
static void registerOdfShellExtensions()
{
    // CLSIDs match engine/shell/source/win32/shlxthandler/odffilter/odffilter.hxx
    static constexpr wchar_t kPersistentHandlerClsid[] =
        L"{3EE9BB34-748E-4FBA-B6A5-94C200A11455}";
    static constexpr wchar_t kIFilterClsid[] =
        L"{DEB88601-6245-4803-81A5-13082BB738FF}";
    // Microsoft's well-known IID_IFilter
    static constexpr wchar_t kIidIFilter[] =
        L"{89BCB740-6119-101A-BCB7-00DD010655AF}";

    // Extensions we can actually filter - matches OOFileExtensionTable in
    // engine/shell/source/win32/shlxthandler/util/fileextensions.cxx
    static constexpr const wchar_t* kExtensions[] = {
        L".odt", L".ott", L".odm", L".oth",
        L".ods", L".ots",
        L".odg", L".otg",
        L".odp", L".otp",
        L".odf", L".odb",
        L".sxw", L".stw", L".sxg",
        L".sxc", L".stc",
        L".sxi", L".sti",
        L".sxd", L".std",
        L".sxm",
        // Flat ODF (single XML file, no zip container).
        L".fodt", L".fods", L".fodg", L".fodp",
    };

    static constexpr wchar_t kFullDetails[] =
        L"prop:System.PropGroup.Description;"
        L"System.Title;System.Author;System.Subject;"
        L"System.Keywords;System.Comment;"
        L"System.PropGroup.FileSystem;"
        L"System.ItemNameDisplay;System.ItemTypeText;"
        L"System.ItemFolderPathDisplay;System.Size;"
        L"System.DateCreated;System.DateModified;System.FileAttributes";

    static constexpr wchar_t kPreviewDetails[] =
        L"prop:System.Title;*System.Author;*System.Subject;*System.Comment";

    // Build the .reg file content.
    std::wstring reg = L"Windows Registry Editor Version 5.00\r\n\r\n";
    for (const wchar_t* ext : kExtensions)
    {
        reg += L"[HKEY_CURRENT_USER\\Software\\Classes\\";
        reg += ext;
        reg += L"\\PersistentHandler]\r\n@=\"";
        reg += kPersistentHandlerClsid;
        reg += L"\"\r\n\r\n";
    }
    reg += L"[HKEY_CURRENT_USER\\Software\\Classes\\CLSID\\";
    reg += kPersistentHandlerClsid;
    reg += L"]\r\n@=\"Collabora Office ODF IFilter Persistent Handler\"\r\n\r\n";
    reg += L"[HKEY_CURRENT_USER\\Software\\Classes\\CLSID\\";
    reg += kPersistentHandlerClsid;
    reg += L"\\PersistentAddinsRegistered\\";
    reg += kIidIFilter;
    reg += L"]\r\n@=\"";
    reg += kIFilterClsid;
    reg += L"\"\r\n\r\n";
    for (const wchar_t* ext : kExtensions)
    {
        reg += L"[HKEY_CURRENT_USER\\Software\\Classes\\SystemFileAssociations\\";
        reg += ext;
        reg += L"]\r\n\"FullDetails\"=\"";
        reg += kFullDetails;
        reg += L"\"\r\n\"PreviewDetails\"=\"";
        reg += kPreviewDetails;
        reg += L"\"\r\n\r\n";
    }

    // Write the .reg file under %LocalAppData%\<appName> with the UTF-16 LE
    // BOM that reg.exe import expects.
    PWSTR appDataFolder = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, NULL, &appDataFolder)))
        return;
    std::wstring regFilePath = appDataFolder;
    CoTaskMemFree(appDataFolder);
    regFilePath += L"\\";
    regFilePath += appName;
    CreateDirectoryW(regFilePath.c_str(), nullptr);
    regFilePath += L"\\register-shellext.reg";

    HANDLE hFile = CreateFileW(regFilePath.c_str(), GENERIC_WRITE, 0, nullptr,
                               CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE)
        return;
    const WORD bom = 0xFEFF;
    DWORD written = 0;
    WriteFile(hFile, &bom, sizeof(bom), &written, nullptr);
    WriteFile(hFile, reg.data(),
              static_cast<DWORD>(reg.size() * sizeof(wchar_t)),
              &written, nullptr);
    CloseHandle(hFile);

    // Spawn System32\reg.exe import outside the silo via the
    // DesktopAppBreakaway process attribute. The breakaway attribute does
    // not let our own (packaged) EXE escape, but reg.exe is unpackaged so
    // it goes to a plain desktop process whose writes hit real HKCU.
    wchar_t systemDir[MAX_PATH];
    if (GetSystemDirectoryW(systemDir, ARRAYSIZE(systemDir)) == 0)
        return;
    std::wstring cmdLine = L"\"";
    cmdLine += systemDir;
    cmdLine += L"\\reg.exe\" import \"";
    cmdLine += regFilePath;
    cmdLine += L"\"";

    SIZE_T attrSize = 0;
    InitializeProcThreadAttributeList(NULL, 1, 0, &attrSize);
    if (attrSize == 0)
        return;
    std::vector<BYTE> attrBuffer(attrSize);
    LPPROC_THREAD_ATTRIBUTE_LIST attrList =
        reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attrBuffer.data());
    if (!InitializeProcThreadAttributeList(attrList, 1, 0, &attrSize))
        return;
    DWORD policy = PROCESS_CREATION_DESKTOP_APP_BREAKAWAY_ENABLE_PROCESS_TREE;
    if (!UpdateProcThreadAttribute(attrList, 0,
                                   PROC_THREAD_ATTRIBUTE_DESKTOP_APP_POLICY,
                                   &policy, sizeof(policy), NULL, NULL))
    {
        DeleteProcThreadAttributeList(attrList);
        return;
    }

    // Capture reg.exe's stderr/stdout via a pipe so a failure message can
    // be surfaced verbatim (e.g. "ERROR: Access is denied.") instead of
    // just the numeric exit code.
    SECURITY_ATTRIBUTES sa = { sizeof(sa), nullptr, TRUE };
    HANDLE hReadPipe = nullptr;
    HANDLE hWritePipe = nullptr;
    if (!CreatePipe(&hReadPipe, &hWritePipe, &sa, 65536))
    {
        DeleteProcThreadAttributeList(attrList);
        return;
    }
    SetHandleInformation(hReadPipe, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOEXW si = {};
    si.StartupInfo.cb = sizeof(si);
    si.StartupInfo.dwFlags = STARTF_USESHOWWINDOW | STARTF_USESTDHANDLES;
    si.StartupInfo.wShowWindow = SW_HIDE;
    si.StartupInfo.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    si.StartupInfo.hStdOutput = hWritePipe;
    si.StartupInfo.hStdError = hWritePipe;
    si.lpAttributeList = attrList;

    PROCESS_INFORMATION pi = {};
    BOOL ok = CreateProcessW(NULL, cmdLine.data(), NULL, NULL, TRUE,
                             EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW,
                             NULL, NULL,
                             reinterpret_cast<LPSTARTUPINFOW>(&si), &pi);
    DeleteProcThreadAttributeList(attrList);
    // Parent must close its copy of the write end so the read end sees EOF
    // when reg.exe exits.
    CloseHandle(hWritePipe);
    if (!ok)
    {
        CloseHandle(hReadPipe);
        return;
    }

    WaitForSingleObject(pi.hProcess, 5000);

    std::string output;
    char buf[1024];
    DWORD nRead = 0;
    while (ReadFile(hReadPipe, buf, sizeof(buf), &nRead, nullptr) && nRead > 0)
        output.append(buf, nRead);
    CloseHandle(hReadPipe);

    DWORD exitCode = STILL_ACTIVE;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (exitCode != 0)
    {
        while (!output.empty() && (output.back() == '\r' || output.back() == '\n'
                                   || output.back() == ' ' || output.back() == '\t'))
            output.pop_back();
        // reg.exe writes in the user's OEM (console) codepage; widen for
        // OutputDebugStringW. Log:: is not initialized yet at this point
        // in wWinMain. DebugView (Sysinternals) captures the output.
        int wlen = MultiByteToWideChar(CP_OEMCP, 0,
                                       output.c_str(), static_cast<int>(output.size()),
                                       nullptr, 0);
        std::wstring wide(wlen, L'\0');
        MultiByteToWideChar(CP_OEMCP, 0,
                            output.c_str(), static_cast<int>(output.size()),
                            wide.data(), wlen);
        std::wstring msg = L"registerOdfShellExtensions: reg.exe failed: ";
        msg += wide.empty() ? L"(no diagnostic on stderr)" : wide;
        msg += L"\n";
        OutputDebugStringW(msg.c_str());
    }
    DeleteFileW(regFilePath.c_str());
}

// The one WebView2 environment every web view in the app is created from, and
// the callbacks that asked for it while it was still being made.
static wil::com_ptr<ICoreWebView2Environment> webViewEnvironment;
static std::vector<std::function<void(ICoreWebView2Environment*)>> webViewEnvironmentWaiters;
static bool webViewEnvironmentUnderway = false;

// Hand the shared environment to the callback, creating it on the first call.
// Creation is asynchronous, so callers that arrive in the meantime wait and are
// served in order once it is there.
static void withWebView2Environment(std::function<void(ICoreWebView2Environment*)> callback)
{
    if (webViewEnvironment)
    {
        callback(webViewEnvironment.get());
        return;
    }

    webViewEnvironmentWaiters.push_back(std::move(callback));

    if (webViewEnvironmentUnderway)
        return;
    webViewEnvironmentUnderway = true;

    // Configure the "cool" custom scheme registration
    auto schemeRegistration =
        Microsoft::WRL::Make<CoreWebView2CustomSchemeRegistration>(L"cool");
    if (!SUCCEEDED(schemeRegistration->put_TreatAsSecure(TRUE)))
        fatal("schemeRegistration->put_TreatAsSecure() failed");
    if (!SUCCEEDED(schemeRegistration->put_HasAuthorityComponent(TRUE)))
        fatal("schemeRegistration->put_HasAuthorityComponent() failed");

    // We show a page from a file: URI, so we need to use "*"
    LPCWSTR allowedOrigins[1] = { L"*" };
    if (!SUCCEEDED(schemeRegistration->SetAllowedOrigins(1, allowedOrigins)))
        fatal("schemeRegistration->SetAllowedOrigins() failed");

    // Add the registration to the options (requires ICoreWebView2EnvironmentOptions4)
    ICoreWebView2CustomSchemeRegistration* registrations[1] =
        { schemeRegistration.Get() };

    // Required for instantiating new Web Workers, which otherwise fail with a
    // cross-origin SecurityError because file:// gets origin 'null'.
    std::wstring additionalArgs = L"--allow-file-access-from-files";
    if (!testRemoteDebuggingPort.empty())
        additionalArgs += L" --remote-debugging-port=" + testRemoteDebuggingPort;

    auto options = Microsoft::WRL::Make<CoreWebView2EnvironmentOptions>();
    options->put_AdditionalBrowserArguments(additionalArgs.c_str());

    Microsoft::WRL::ComPtr<ICoreWebView2EnvironmentOptions4> options4;
    if (!SUCCEEDED(options.As(&options4)))
        fatal("options.As() failed");
    if (!SUCCEEDED(options4->SetCustomSchemeRegistrations(1, registrations)))
        fatal("options4->SetCustomSchemeRegistrations() failed");

    CreateCoreWebView2EnvironmentWithOptions(
        nullptr,
        (Util::string_to_wide_string(localAppData) + L"\\UDF").c_str(),
        options.Get(),
        Microsoft::WRL::Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [](HRESULT /*result*/, ICoreWebView2Environment* env) -> HRESULT
            {
                if (!env)
                    fatal("CreateCoreWebView2EnvironmentWithOptions() gave us no environment");

                webViewEnvironment = env;

                const auto waiters = std::move(webViewEnvironmentWaiters);
                webViewEnvironmentWaiters.clear();
                for (const auto& waiter : waiters)
                    waiter(env);

                return S_OK;
            })
            .Get());
}

// The name of the document of a tab, as the user sees it. The file of a draft is in the format of
// its template, which the user did not choose, so a draft is shown without the extension.
static std::string displayName(const DocumentTab& tab)
{
    const std::string& name = tab.filenameAndUri.filename;
    const auto dot = name.find_last_of('.');
    if (tab.mode != DocumentMode::NEW || dot == std::string::npos || dot == 0)
        return name;
    return name.substr(0, dot);
}

// The window takes its title from the document it shows.
static std::wstring windowTitleForTab(const DocumentTab& tab)
{
    // An account window takes the title of its page while its editor frame shows no document.
    if (tab.mode == DocumentMode::CLOUD_ACCOUNT && !tab.editorFrame)
    {
        wil::unique_cotaskmem_string pageTitle;
        if (tab.webView && SUCCEEDED(tab.webView->get_DocumentTitle(&pageTitle)))
        {
            const std::wstring title(pageTitle.get());
            if (!title.empty())
                return title;
        }
        return Util::string_to_wide_string(APP_NAME);
    }
    if (tab.filenameAndUri.filename.empty())
        return Util::string_to_wide_string(APP_NAME);
    // The window title tells the two views of a document apart.
    if (tab.firstViewTabId)
        return Util::string_to_wide_string(tab.filenameAndUri.filename + " (view " +
                                           std::to_string(tab.viewNumber) + ") - " APP_NAME);
    if (tab.mode == DocumentMode::NEW)
        return fillPlaceholders(translate("QObject", "%1 (Draft)"),
                                { Util::string_to_wide_string(displayName(tab)) }) +
               Util::string_to_wide_string(" - " APP_NAME);
    return Util::string_to_wide_string(tab.filenameAndUri.filename + " - " APP_NAME);
}

// Give the window one more document, at the end of its tab order. The caller
// connects it to the server and gives it a document id, which the backstage and
// the presenter console, showing no document of their own, do without.
static DocumentTab& createTab(WindowState& window, const FilenameAndUri& filenameAndUri,
                              DocumentMode mode)
{
    static int nextTabId = 1;

    const int tabId = nextTabId++;

    DocumentTab& tab = documentTabs[tabId];
    tab.tabId = tabId;
    tab.hWnd = window.hWnd;
    tab.filenameAndUri = filenameAndUri;
    tab.mode = mode;
    if (mode == DocumentMode::STARTER)
        tab.docType = "starter";
    else
        tab.docType = FileExtensions::docTypeFromFilename(filenameAndUri.filename);

    window.tabIds.push_back(tabId);
    updateRestartRegistration();

    return tab;
}

// How tall the tab strip is at the standard resolution, in the same units the
// strip page lays itself out in.
static const int TAB_STRIP_HEIGHT = 36;

static int stripHeight(const WindowState& window)
{
    if (!window.stripIsVisible)
        return 0;
    return MulDiv(TAB_STRIP_HEIGHT, GetDpiForWindow(window.hWnd), USER_DEFAULT_SCREEN_DPI);
}

// A tabbed window shows its tab strip where the title bar would be. The client area covers the
// title bar, and DWM extends its frame down over the strip, so the system still draws the minimize,
// maximize and close buttons there. A window in full screen has no frame at all.
static bool hasStripInTitleBar(const WindowState& window)
{
    return window.isTabbed &&
           (GetWindowLongW(window.hWnd, GWL_STYLE) & WS_CAPTION) == WS_CAPTION;
}

// The height of the resize border along the top of a window. A window with the strip in its title
// bar has that border inside its client area.
static int topResizeBorderHeight(HWND hWnd)
{
    const UINT dpi = GetDpiForWindow(hWnd);
    return GetSystemMetricsForDpi(SM_CYFRAME, dpi) +
           GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
}

// Where the strip starts from the top of the client area. A strip in the title bar leaves the top
// resize border free. In a maximized window that border is above the screen, so the strip starts
// at the top of the screen.
static int stripTop(const WindowState& window)
{
    if (!hasStripInTitleBar(window))
        return 0;
    return topResizeBorderHeight(window.hWnd);
}

// The height of the frame that DWM extends into the client area, and that the caption buttons are
// in, or 0 for a window that keeps its own title bar.
static int titleBarFrameHeight(const WindowState& window)
{
    if (!hasStripInTitleBar(window))
        return 0;
    return stripTop(window) + MulDiv(TAB_STRIP_HEIGHT, GetDpiForWindow(window.hWnd),
                                     USER_DEFAULT_SCREEN_DPI);
}

// Where the caption buttons start in client coordinates, or the end of the client area for a
// window that keeps its own title bar. The buttons are at the end of the title bar, which is its
// left end in a mirrored window, and the client coordinates of a mirrored window run from the
// right. So in both cases the buttons are at the high end of the client coordinates.
static LONG captionButtonsLeft(const WindowState& window)
{
    RECT client;
    GetClientRect(window.hWnd, &client);

    RECT buttons;
    if (!hasStripInTitleBar(window) ||
        FAILED(DwmGetWindowAttribute(window.hWnd, DWMWA_CAPTION_BUTTON_BOUNDS, &buttons,
                                     sizeof(buttons))) ||
        buttons.right <= buttons.left)
        return client.right;

    // The bounds are relative to the window, so the space between the buttons and the nearer edge
    // of the window, less the border at the side of the client area, is what the client area has
    // beyond the buttons.
    RECT windowRect;
    GetWindowRect(window.hWnd, &windowRect);
    const LONG windowWidth = windowRect.right - windowRect.left;
    const LONG border = (windowWidth - (client.right - client.left)) / 2;
    const LONG beyond = std::max(0L, std::min(buttons.left, windowWidth - buttons.right) - border);
    return std::clamp(client.right - beyond - (buttons.right - buttons.left), client.left,
                      client.right);
}

// A minimized window has no client area at all, so both of these keep the
// bottom edge at or below the top one: a web view rejects a rectangle that is
// the wrong way round.
static RECT stripBounds(const WindowState& window)
{
    RECT bounds;
    GetClientRect(window.hWnd, &bounds);
    bounds.top = std::min(bounds.bottom, bounds.top + stripTop(window));
    bounds.bottom = std::min(bounds.bottom, bounds.top + stripHeight(window));
    bounds.right = captionButtonsLeft(window);
    return bounds;
}

static RECT documentArea(const WindowState& window)
{
    RECT bounds;
    GetClientRect(window.hWnd, &bounds);
    bounds.top = std::min(bounds.bottom, bounds.top + stripTop(window) + stripHeight(window));
    return bounds;
}

// DWM draws its frame, with the caption buttons, in the top of the client area of a window with the
// strip in its title bar.
static void updateTitleBarFrame(const WindowState& window)
{
    MARGINS margins = { 0, 0, titleBarFrameHeight(window), 0 };
    DwmExtendFrameIntoClientArea(window.hWnd, &margins);
}

// A point that the strip page gives in its own CSS pixels from the top left corner of the strip,
// in screen coordinates. The page itself is never mirrored, so its left is the left of the screen
// also in a mirrored window.
static POINT stripPointToScreen(const WindowState& window, double x, double y)
{
    // With exactly two points, MapWindowPoints() keeps left less than right also when it maps out
    // of a mirrored window.
    RECT strip = stripBounds(window);
    MapWindowPoints(window.hWnd, HWND_DESKTOP, reinterpret_cast<POINT*>(&strip), 2);

    // The strip does not zoom, so the window's DPI is all that tells the two units apart.
    const UINT dpi = GetDpiForWindow(window.hWnd);
    return { strip.left + MulDiv(static_cast<int>(std::lround(x)), dpi, USER_DEFAULT_SCREEN_DPI),
             strip.top + MulDiv(static_cast<int>(std::lround(y)), dpi, USER_DEFAULT_SCREEN_DPI) };
}

// The space around the text and the close button of an account window's notice, and the size of
// that button, in pixels at 96 DPI:
constexpr int NOTICE_PADDING = 8;
constexpr int NOTICE_BUTTON_WIDTH = 64;
constexpr int NOTICE_BUTTON_HEIGHT = 24;
// The space on either side of the text of the notice's button that hides it and keeps it hidden,
// in pixels at 96 DPI:
constexpr int NOTICE_DONT_SHOW_AGAIN_MARGIN = 12;
// The control IDs of the notice's buttons:
constexpr int NOTICE_CLOSE_ID = 1;
constexpr int NOTICE_DONT_SHOW_AGAIN_ID = 2;

static HFONT noticeFontOf(HWND notice) {
    auto const font = reinterpret_cast<HFONT>(GetWindowLongPtrW(notice, GWLP_USERDATA));
    return font ? font : static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
}

static int noticeDontShowAgainWidth(HWND notice);

// The text of a notice of the given size wraps to the left of its buttons:
static RECT noticeTextRect(HWND notice, int width, int height) {
    UINT const dpi = GetDpiForWindow(notice);
    int const padding = MulDiv(NOTICE_PADDING, dpi, USER_DEFAULT_SCREEN_DPI);
    int const buttonWidth = MulDiv(NOTICE_BUTTON_WIDTH, dpi, USER_DEFAULT_SCREEN_DPI);
    int const dontShowAgainWidth = noticeDontShowAgainWidth(notice);
    return {
        padding, padding,
        std::max(padding, width - 3 * padding - buttonWidth - dontShowAgainWidth),
        std::max(padding, height - padding)};
}

static std::wstring noticeText(HWND notice) {
    std::wstring text(GetWindowTextLengthW(notice) + 1, L'\0');
    text.resize(GetWindowTextW(notice, text.data(), static_cast<int>(text.size())));
    return text;
}

// The width of the notice's button that hides it and keeps it hidden, as its text needs in the
// notice's font:
static int noticeDontShowAgainWidth(HWND notice) {
    UINT const dpi = GetDpiForWindow(notice);
    std::wstring const text = noticeText(GetDlgItem(notice, NOTICE_DONT_SHOW_AGAIN_ID));
    HDC const dc = GetDC(notice);
    HGDIOBJ const oldFont = SelectObject(dc, noticeFontOf(notice));
    SIZE size = {};
    GetTextExtentPoint32W(dc, text.c_str(), text.size(), &size);
    SelectObject(dc, oldFont);
    ReleaseDC(notice, dc);
    return size.cx + 2 * MulDiv(NOTICE_DONT_SHOW_AGAIN_MARGIN, dpi, USER_DEFAULT_SCREEN_DPI);
}

// Puts the notice at the top of the bounds, as high as its wrapped text needs, with the message
// font at the notice's DPI, and gives the height it takes:
static int placeNotice(HWND notice, RECT const & bounds) {
    UINT const dpi = GetDpiForWindow(notice);
    NONCLIENTMETRICSW metrics{};
    metrics.cbSize = sizeof(metrics);
    HFONT font = nullptr;
    if (SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0, dpi)) {
        font = CreateFontIndirectW(&metrics.lfMessageFont);
    }
    auto const oldFont = reinterpret_cast<HFONT>(
        SetWindowLongPtrW(notice, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(font)));
    HWND const close = GetDlgItem(notice, NOTICE_CLOSE_ID);
    SendMessageW(close, WM_SETFONT, reinterpret_cast<WPARAM>(noticeFontOf(notice)), FALSE);
    HWND const dontShowAgain = GetDlgItem(notice, NOTICE_DONT_SHOW_AGAIN_ID);
    SendMessageW(dontShowAgain, WM_SETFONT, reinterpret_cast<WPARAM>(noticeFontOf(notice)), FALSE);
    if (oldFont) {
        DeleteObject(oldFont);
    }

    int const width = bounds.right - bounds.left;
    int const padding = MulDiv(NOTICE_PADDING, dpi, USER_DEFAULT_SCREEN_DPI);
    int const buttonWidth = MulDiv(NOTICE_BUTTON_WIDTH, dpi, USER_DEFAULT_SCREEN_DPI);
    int const buttonHeight = MulDiv(NOTICE_BUTTON_HEIGHT, dpi, USER_DEFAULT_SCREEN_DPI);
    int const dontShowAgainWidth = noticeDontShowAgainWidth(notice);
    RECT text = noticeTextRect(notice, width, 0);
    HDC const dc = GetDC(notice);
    HGDIOBJ const oldDcFont = SelectObject(dc, noticeFontOf(notice));
    DrawTextW(dc, noticeText(notice).c_str(), -1, &text, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(dc, oldDcFont);
    ReleaseDC(notice, dc);
    int const height = std::max<int>(text.bottom - text.top, buttonHeight) + 2 * padding;

    SetWindowPos(
        notice, nullptr, bounds.left, bounds.top, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
    SetWindowPos(
        close, nullptr, width - padding - buttonWidth, padding, buttonWidth, buttonHeight,
        SWP_NOZORDER | SWP_NOACTIVATE);
    SetWindowPos(
        dontShowAgain, nullptr, width - 2 * padding - buttonWidth - dontShowAgainWidth, padding,
        dontShowAgainWidth, buttonHeight, SWP_NOZORDER | SWP_NOACTIVATE);
    InvalidateRect(notice, nullptr, FALSE);
    return height;
}

// The bounds of the tab's web view, below the tab's notice while that shows:
static RECT belowNotice(DocumentTab const & tab, RECT bounds) {
    bool const showsNotice
        = tab.noticeWindow && (GetWindowLongW(tab.noticeWindow, GWL_STYLE) & WS_VISIBLE) != 0;
    if (showsNotice) {
        bounds.top = std::min(bounds.bottom, bounds.top + placeNotice(tab.noticeWindow, bounds));
    }
    return bounds;
}

static LRESULT CALLBACK NoticeWndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_COMMAND:
        if (LOWORD(wParam) == NOTICE_DONT_SHOW_AGAIN_ID) {
            for (auto & [id, tab]: documentTabs) {
                if (tab.noticeWindow == hWnd && tab.dontShowNoticeAgain) {
                    tab.dontShowNoticeAgain();
                }
            }
        }
        // Either button hides the notice, and the web view takes its place:
        ShowWindow(hWnd, SW_HIDE);
        if (WindowState * window = findWindow(GetParent(hWnd))) {
            layoutTabs(*window);
        }
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT paint;
        HDC const dc = BeginPaint(hWnd, &paint);
        RECT client;
        GetClientRect(hWnd, &client);
        FillRect(dc, &client, GetSysColorBrush(COLOR_INFOBK));
        HGDIOBJ const oldFont = SelectObject(dc, noticeFontOf(hWnd));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, GetSysColor(COLOR_INFOTEXT));
        RECT text = noticeTextRect(hWnd, client.right, client.bottom);
        DrawTextW(dc, noticeText(hWnd).c_str(), -1, &text, DT_WORDBREAK | DT_NOPREFIX);
        SelectObject(dc, oldFont);
        EndPaint(hWnd, &paint);
        return 0;
    }
    case WM_DESTROY:
        if (auto const font = reinterpret_cast<HFONT>(GetWindowLongPtrW(hWnd, GWLP_USERDATA))) {
            DeleteObject(font);
        }
        break;
    }
    return DefWindowProcW(hWnd, message, wParam, lParam);
}

// Shows the text at the top of the account window, above its web view, until the user closes it:
static void showNotice(
    DocumentTab & account, std::wstring const & text, std::function<void()> const & dontShowAgain)
{
    if (!account.noticeWindow) {
        account.noticeWindow = CreateWindowExW(
            0, noticeWindowClass, L"", WS_CHILD | WS_CLIPCHILDREN, 0, 0, 0, 0, account.hWnd,
            nullptr, appInstance, nullptr);
        if (!account.noticeWindow) {
            LOG_ERR("CreateWindowExW() for the notice of an account window failed");
            return;
        }
        CreateWindowExW(
            0, L"BUTTON", translate("QObject", "Close").c_str(),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 0, 0, 0, 0, account.noticeWindow,
            reinterpret_cast<HMENU>(NOTICE_CLOSE_ID), appInstance, nullptr);
        CreateWindowExW(
            0, L"BUTTON", translate("QObject", "Don't show again").c_str(),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 0, 0, 0, 0, account.noticeWindow,
            reinterpret_cast<HMENU>(NOTICE_DONT_SHOW_AGAIN_ID), appInstance, nullptr);
    }
    SetWindowTextW(account.noticeWindow, text.c_str());
    account.dontShowNoticeAgain = dontShowAgain;
    ShowWindow(account.noticeWindow, SW_SHOWNA);
    if (WindowState * window = findWindow(account.hWnd)) {
        layoutTabs(*window);
    }
}

static void hideNotice(DocumentTab & account) {
    if (!account.noticeWindow) {
        return;
    }
    ShowWindow(account.noticeWindow, SW_HIDE);
    if (WindowState * window = findWindow(account.hWnd)) {
        layoutTabs(*window);
    }
}

static void placeLoginCover(DocumentTab& account, const RECT& bounds);

static void layoutTabs(WindowState& window)
{
    updateTitleBarFrame(window);

    if (window.stripController)
        window.stripController->put_Bounds(stripBounds(window));

    // Every document keeps the right size, not just the one on show, so a
    // switch between tabs never lands on a stale layout.
    const RECT bounds = documentArea(window);
    for (int tabId : window.tabIds)
    {
        DocumentTab* tab = findTab(tabId);
        if (!tab || !tab->webViewController)
            continue;

        const RECT tabBounds = belowNotice(*tab, bounds);
        tab->webViewController->put_Bounds(tabBounds);
        if (tab->loginCover)
            placeLoginCover(*tab, tabBounds);
    }
}

// Fresh strips start in the saved dark mode choice, or in the system theme.
static std::string currentStripTheme()
{
    return darkModeEnabled() ? "dark" : "light";
}

// The state the tab strip draws, one entry per document in tab order.
static std::string currentTabsJson(const WindowState& window)
{
    Poco::JSON::Array tabs;
    for (int tabId : window.tabIds)
    {
        const DocumentTab* tab = findTab(tabId);
        if (!tab || tab->leavingStrip)
            continue;

        Poco::JSON::Object::Ptr entry = new Poco::JSON::Object();
        entry->set("id", tab->tabId);
        entry->set("title", tab->mode == DocumentMode::STARTER
                                ? Util::wide_string_to_string(translate("WebView", "Start"))
                                : displayName(*tab));
        // The full path of the document file. The starter backstage has none, and the file of a
        // draft is in a folder of the app, which is nothing to show the user.
        if (tab->mode != DocumentMode::STARTER && tab->mode != DocumentMode::NEW)
            entry->set("path", fileUriToWindowsPath(tab->filenameAndUri.uri));
        entry->set("docType", tab->docType);
        entry->set("modified", tab->isModified);
        entry->set("draft", tab->mode == DocumentMode::NEW);
        entry->set("active", tab->tabId == window.activeTabId);
        entry->set("hasThumbnail", !tab->thumbnailPng.empty());
        tabs.add(entry);
    }

    std::ostringstream oss;
    tabs.stringify(oss);
    return oss.str();
}

// The strip page reads a notification as {signal, args}, the mirror image of the
// {call, args} it posts back.
static void notifyStrip(WindowState& window, const std::string& signal,
                        const std::string& argument)
{
    if (!window.stripWebView)
        return;

    Poco::JSON::Array::Ptr args = new Poco::JSON::Array();
    args->add(argument);

    Poco::JSON::Object::Ptr envelope = new Poco::JSON::Object();
    envelope->set("signal", signal);
    envelope->set("args", args);

    std::ostringstream oss;
    envelope->stringify(oss);

    window.stripWebView->PostWebMessageAsJson(
        Util::string_to_wide_string(oss.str()).c_str());
}

static void updateStripVisibility(WindowState& window)
{
    // The strip is to take the place of the title bar, so a tabbed window shows it also with a
    // single document. A presentation wants the whole monitor.
    const bool visible = window.isTabbed && !window.tabIds.empty() && !window.isFullScreen;
    if (visible == window.stripIsVisible)
        return;

    window.stripIsVisible = visible;
    if (!visible)
        hideHoverCard();
    if (window.stripController)
        window.stripController->put_IsVisible(visible && window.stripHasContent);
    layoutTabs(window);
}

static void pushTabsToStrip(WindowState& window)
{
    updateStripVisibility(window);
    notifyStrip(window, "tabsChanged", currentTabsJson(window));
}

// The strip page handles no keys, so the keyboard belongs to the document even
// when the click that got us here landed on a tab.
static void focusActiveDocument(const WindowState& window)
{
    // Only the foreground window moves the focus to its document, so the other windows stay behind.
    if (GetForegroundWindow() != window.hWnd)
        return;

    DocumentTab* tab = activeTabOf(window);
    if (tab && tab->webViewController && tab->hasContent)
        tab->webViewController->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
}

// How long the pointer has to rest on a tab before its hover card shows, in milliseconds.
static const UINT HOVER_CARD_DELAY = 500;
// The timer of the hover card window that holds that delay.
static const int TIMER_ID_HOVER_CARD = 1;
// The sizes in the hover card, at the standard resolution. The frame of the image has the shape of
// a 16:9 slide, and the corners of the image have the radius of --border-radius.
static const int HOVER_CARD_IMAGE_WIDTH = 240;
static const int HOVER_CARD_IMAGE_HEIGHT = 135;
static const int HOVER_CARD_IMAGE_RADIUS = 4;
// The border of the card, and the space inside it around the title and the image and between the
// two.
static const int HOVER_CARD_BORDER = 1;
static const int HOVER_CARD_PADDING = 8;
// The title is one line of 12px text, as --default-font-size, with a line height of 16px. It starts
// a little in from the edge of the image.
static const int HOVER_CARD_TITLE_FONT_SIZE = 12;
static const int HOVER_CARD_TITLE_HEIGHT = 16;
static const int HOVER_CARD_TITLE_INDENT = 2;
// The space between the foot of the tab and the top of the card.
static const int HOVER_CARD_GAP = 4;

// The card with the name and the image of a background document, below the tab that the pointer
// rests on. One card serves every window, because the pointer rests on one tab at a time.
struct HoverCard
{
    HWND hWnd = 0;
    // The system rounds the corners of the card and draws its border, which Windows 11 does and
    // Windows 10 does not.
    bool systemDrawsBorder = false;
    // The tab the card is for, or 0 when the pointer rests on no tab.
    int tabId = 0;
    // The bottom corner of that tab where the tab starts, in screen coordinates.
    POINT position = {};
    // The tabs run from right to left, so the card lines up with the right edge of its tab.
    bool rightToLeft = false;
    // The colours of the card, from the theme of the strip. The image background shows around an
    // image of another shape than its frame.
    COLORREF background = RGB(0xf8, 0xf9, 0xfa);
    COLORREF text = RGB(0x33, 0x33, 0x33);
    COLORREF border = RGB(0x94, 0x94, 0x94);
    COLORREF imageBackground = RGB(0xe8, 0xe8, 0xe8);
    // What the card shows, drawn whole, and painted as it is.
    HBITMAP picture = nullptr;
};

static HoverCard hoverCard;

// A colour from the strip page, which gives it as a CSS colour string such as "#f8f9fa" or
// "rgb(248, 249, 250)". Any other form gives the fallback.
static COLORREF cssColor(const std::string& css, COLORREF fallback)
{
    const std::size_t first = css.find_first_not_of(" \t");
    if (first == std::string::npos)
        return fallback;
    const std::string value = css.substr(first, css.find_last_not_of(" \t") - first + 1);

    if (value[0] == '#')
    {
        const std::string hex = value.substr(1);
        if (hex.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos)
            return fallback;
        // The short forms have one digit for each channel, and an alpha channel is ignored.
        if (hex.size() == 3 || hex.size() == 4)
            return RGB(std::stoi(hex.substr(0, 1), nullptr, 16) * 17,
                       std::stoi(hex.substr(1, 1), nullptr, 16) * 17,
                       std::stoi(hex.substr(2, 1), nullptr, 16) * 17);
        if (hex.size() == 6 || hex.size() == 8)
            return RGB(std::stoi(hex.substr(0, 2), nullptr, 16),
                       std::stoi(hex.substr(2, 2), nullptr, 16),
                       std::stoi(hex.substr(4, 2), nullptr, 16));
        return fallback;
    }

    if (value.starts_with("rgb(") || value.starts_with("rgba("))
    {
        const char* p = value.c_str() + value.find('(') + 1;
        int channels[3];
        for (int& channel : channels)
        {
            char* end;
            const long number = std::strtol(p, &end, 10);
            if (end == p || number < 0 || number > 255)
                return fallback;
            channel = static_cast<int>(number);
            p = end + std::strspn(end, " ,");
        }
        return RGB(channels[0], channels[1], channels[2]);
    }

    return fallback;
}


// A PNG image fitted inside a box of the given size in pixels, keeping its shape, as rows of
// pixels from the top down, in BGRA with the colour multiplied by the alpha. The size of the image
// goes to size. There are no pixels when the PNG cannot be read.
static std::vector<uint32_t> fittedImage(const std::string& png, int boxWidth, int boxHeight,
                                         SIZE& size)
{
    wil::com_ptr<IWICImagingFactory> factory;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(factory.put()))))
        return {};

    wil::com_ptr<IWICStream> stream;
    if (FAILED(factory->CreateStream(&stream)) ||
        FAILED(stream->InitializeFromMemory(
            reinterpret_cast<BYTE*>(const_cast<char*>(png.data())),
            static_cast<DWORD>(png.size()))))
        return {};

    wil::com_ptr<IWICBitmapDecoder> decoder;
    wil::com_ptr<IWICBitmapFrameDecode> frame;
    UINT width, height;
    if (FAILED(factory->CreateDecoderFromStream(stream.get(), nullptr,
                                                WICDecodeMetadataCacheOnDemand, &decoder)) ||
        FAILED(decoder->GetFrame(0, &frame)) || FAILED(frame->GetSize(&width, &height)) ||
        width == 0 || height == 0)
        return {};

    const double scale = std::min(static_cast<double>(boxWidth) / width,
                                  static_cast<double>(boxHeight) / height);
    const UINT fittedWidth = std::max(1U, static_cast<UINT>(std::lround(width * scale)));
    const UINT fittedHeight = std::max(1U, static_cast<UINT>(std::lround(height * scale)));

    wil::com_ptr<IWICBitmapScaler> scaler;
    wil::com_ptr<IWICFormatConverter> converter;
    if (FAILED(factory->CreateBitmapScaler(&scaler)) ||
        FAILED(scaler->Initialize(frame.get(), fittedWidth, fittedHeight,
                                  WICBitmapInterpolationModeFant)) ||
        FAILED(factory->CreateFormatConverter(&converter)) ||
        FAILED(converter->Initialize(scaler.get(), GUID_WICPixelFormat32bppPBGRA,
                                     WICBitmapDitherTypeNone, nullptr, 0.0,
                                     WICBitmapPaletteTypeCustom)))
        return {};

    std::vector<uint32_t> pixels(static_cast<std::size_t>(fittedWidth) * fittedHeight);
    const UINT stride = fittedWidth * 4;
    if (FAILED(converter->CopyPixels(nullptr, stride, stride * fittedHeight,
                                     reinterpret_cast<BYTE*>(pixels.data()))))
        return {};

    size = { static_cast<LONG>(fittedWidth), static_cast<LONG>(fittedHeight) };
    return pixels;
}

// How much of the pixel at x, y a rectangle of the given size at the origin, with rounded corners
// of the given radius, covers, from 0 to 1. The edge is smoothed over one pixel.
static float roundedRectCoverage(int x, int y, float width, float height, float radius)
{
    const float qx = std::abs(x + 0.5f - width / 2) - (width / 2 - radius);
    const float qy = std::abs(y + 0.5f - height / 2) - (height / 2 - radius);
    const float distance = std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f)) +
                           std::min(std::max(qx, qy), 0.0f) - radius;
    return std::clamp(0.5f - distance, 0.0f, 1.0f);
}


static void hideHoverCard()
{
    hoverCard.tabId = 0;
    if (hoverCard.hWnd)
    {
        KillTimer(hoverCard.hWnd, TIMER_ID_HOVER_CARD);
        ShowWindow(hoverCard.hWnd, SW_HIDE);
    }
}

// A bitmap that the pixels can be written to directly, rows from the top down.
static HBITMAP createPixelBitmap(int width, int height, uint32_t*& pixels)
{
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    pixels = static_cast<uint32_t*>(bits);
    return bitmap;
}

// Show the card for the tab that the pointer rests on, with the image that its document sent
// last. The active tab shows the document itself, so it gets no card.
static void showHoverCard()
{
    DocumentTab* tab = findTab(hoverCard.tabId);
    WindowState* window = tab ? findWindow(tab->hWnd) : nullptr;
    if (!hoverCard.hWnd || !window || tab->thumbnailPng.empty() ||
        window->activeTabId == tab->tabId)
    {
        if (hoverCard.hWnd)
            ShowWindow(hoverCard.hWnd, SW_HIDE);
        return;
    }

    const UINT dpi = GetDpiForWindow(window->hWnd);
    const auto scaled = [dpi](int value) { return MulDiv(value, dpi, USER_DEFAULT_SCREEN_DPI); };

    const int border = std::max(1, scaled(HOVER_CARD_BORDER));
    const int padding = scaled(HOVER_CARD_PADDING);
    const int imageWidth = scaled(HOVER_CARD_IMAGE_WIDTH);
    const int imageHeight = scaled(HOVER_CARD_IMAGE_HEIGHT);
    const int titleHeight = scaled(HOVER_CARD_TITLE_HEIGHT);
    const int cardWidth = 2 * (border + padding) + imageWidth;
    const int cardHeight = 2 * (border + padding) + titleHeight + padding + imageHeight;
    const int imageLeft = border + padding;
    const int imageTop = border + padding + titleHeight + padding;

    // The tooltip of a tab shows the full path of its document, so the card does too. A draft
    // has only its name there.
    const std::string path = tab->mode == DocumentMode::NEW
                                 ? std::string()
                                 : fileUriToWindowsPath(tab->filenameAndUri.uri);
    const std::wstring title = Util::string_to_wide_string(path.empty() ? displayName(*tab) : path);
    std::wstring accessibleName = translate("TabManager", "Preview of %1");
    const std::size_t placeholder = accessibleName.find(L"%1");
    if (placeholder != std::wstring::npos)
        accessibleName.replace(placeholder, 2, title);
    SetWindowTextW(hoverCard.hWnd, accessibleName.c_str());

    uint32_t* card = nullptr;
    HBITMAP picture = createPixelBitmap(cardWidth, cardHeight, card);
    HDC dc = CreateCompatibleDC(nullptr);
    if (!picture || !dc)
    {
        if (picture)
            DeleteObject(picture);
        if (dc)
            DeleteDC(dc);
        return;
    }

    // The background, the border where the system draws none, and the title, which starts a
    // little in from the edge of the image.
    const HGDIOBJ oldBitmap = SelectObject(dc, picture);
    const RECT cardRect = { 0, 0, cardWidth, cardHeight };
    HBRUSH backgroundBrush = CreateSolidBrush(hoverCard.background);
    FillRect(dc, &cardRect, backgroundBrush);
    DeleteObject(backgroundBrush);
    if (!hoverCard.systemDrawsBorder)
    {
        HBRUSH borderBrush = CreateSolidBrush(hoverCard.border);
        FrameRect(dc, &cardRect, borderBrush);
        DeleteObject(borderBrush);
    }

    NONCLIENTMETRICSW metrics{};
    metrics.cbSize = sizeof(metrics);
    LOGFONTW logFont = {};
    if (SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0, dpi))
        logFont = metrics.lfMessageFont;
    logFont.lfHeight = -scaled(HOVER_CARD_TITLE_FONT_SIZE);
    logFont.lfWidth = 0;
    HFONT font = CreateFontIndirectW(&logFont);
    const HGDIOBJ oldFont =
        SelectObject(dc, font ? static_cast<HGDIOBJ>(font) : GetStockObject(DEFAULT_GUI_FONT));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, hoverCard.text);
    // When the tabs run from right to left, the title lines up with the right edge of the image.
    // A path reads from left to right in any language, so its reading order stays as it is.
    RECT titleRect = { imageLeft, border + padding, imageLeft + imageWidth,
                       border + padding + titleHeight };
    if (hoverCard.rightToLeft)
        titleRect.right -= scaled(HOVER_CARD_TITLE_INDENT);
    else
        titleRect.left += scaled(HOVER_CARD_TITLE_INDENT);
    DrawTextW(dc, title.c_str(), -1, &titleRect,
              DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_PATH_ELLIPSIS
                  | (hoverCard.rightToLeft ? DT_RIGHT : DT_LEFT));
    GdiFlush();
    SelectObject(dc, oldFont);
    if (font)
        DeleteObject(font);
    SelectObject(dc, oldBitmap);
    DeleteDC(dc);

    // The image, fitted inside its frame and centred on the image background. The frame has
    // rounded corners, so at its corners the background of the card shows. The pixels of the
    // image have the colour multiplied by the alpha.
    SIZE fittedSize = {};
    const std::vector<uint32_t> image =
        fittedImage(tab->thumbnailPng, imageWidth, imageHeight, fittedSize);
    const int fittedLeft = (imageWidth - fittedSize.cx) / 2;
    const int fittedTop = (imageHeight - fittedSize.cy) / 2;
    const float imageRadius = static_cast<float>(scaled(HOVER_CARD_IMAGE_RADIUS));
    const auto channel = [](uint32_t pixel, int shift) { return (pixel >> shift) & 0xff; };
    const auto colorChannel = [](COLORREF color, int shift)
    {
        // A COLORREF holds red, green and blue from the low byte up, and a bitmap pixel holds
        // them from the high byte down.
        return shift == 0 ? GetBValue(color) : shift == 8 ? GetGValue(color) : GetRValue(color);
    };
    for (int y = 0; y < imageHeight; y++)
    {
        for (int x = 0; x < imageWidth; x++)
        {
            const int fittedX = x - fittedLeft;
            const int fittedY = y - fittedTop;
            const bool inImage = fittedX >= 0 && fittedX < fittedSize.cx && fittedY >= 0 &&
                                 fittedY < fittedSize.cy;
            const uint32_t imagePixel = inImage ? image[fittedY * fittedSize.cx + fittedX] : 0;
            const float coverage = roundedRectCoverage(x, y, static_cast<float>(imageWidth),
                                                       static_cast<float>(imageHeight),
                                                       imageRadius);

            uint32_t& pixel = card[(imageTop + y) * cardWidth + imageLeft + x];
            uint32_t result = 0;
            for (int shift = 0; shift <= 16; shift += 8)
            {
                const float uncovered = 1 - channel(imagePixel, 24) / 255.0f;
                const float framed = channel(imagePixel, shift) +
                                     colorChannel(hoverCard.imageBackground, shift) * uncovered;
                const float value = framed * coverage + channel(pixel, shift) * (1 - coverage);
                result |= static_cast<uint32_t>(std::lround(std::clamp(value, 0.0f, 255.0f)))
                          << shift;
            }
            pixel = result;
        }
    }

    if (hoverCard.picture)
        DeleteObject(hoverCard.picture);
    hoverCard.picture = picture;

    if (hoverCard.systemDrawsBorder)
        DwmSetWindowAttribute(hoverCard.hWnd, DWMWA_BORDER_COLOR, &hoverCard.border,
                              sizeof(hoverCard.border));

    // The card stands a little below the tab, and lines up with the edge of the tab where the tab
    // starts. It stays on the monitor of the tab, even for a tab near its edge.
    POINT position = { hoverCard.rightToLeft ? hoverCard.position.x - cardWidth
                                             : hoverCard.position.x,
                       hoverCard.position.y + scaled(HOVER_CARD_GAP) };
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    if (GetMonitorInfoW(MonitorFromPoint(hoverCard.position, MONITOR_DEFAULTTONEAREST), &monitor))
        position.x = std::max(monitor.rcWork.left,
                              std::min(position.x, monitor.rcWork.right - cardWidth));

    SetWindowPos(hoverCard.hWnd, HWND_TOPMOST, position.x, position.y, cardWidth, cardHeight,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(hoverCard.hWnd, nullptr, FALSE);
}

// The pointer has come to rest on a tab of the window. The point is the bottom corner of the tab
// where the tab starts, in the CSS pixels of the strip, which is its right corner when the tabs run
// from right to left. The colours are those of the theme of the strip.
static void startHoverCard(const WindowState& window, int tabId, POINT point,
                           const std::string& background, const std::string& text,
                           const std::string& border, bool rightToLeft,
                           const std::string& imageBackground)
{
    if (!hoverCard.hWnd)
    {
        hoverCard.hWnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST,
                                         hoverCardWindowClass, L"", WS_POPUP, 0, 0, 0, 0,
                                         nullptr, nullptr, appInstance, nullptr);
        if (!hoverCard.hWnd)
            return;

        // Windows 11 rounds the corners of the card, as those of a tooltip, and draws its border.
        // Windows 10 does not know the attribute and keeps the card square.
        const DWORD roundSmall = DWMWCP_ROUNDSMALL;
        hoverCard.systemDrawsBorder =
            SUCCEEDED(DwmSetWindowAttribute(hoverCard.hWnd, DWMWA_WINDOW_CORNER_PREFERENCE,
                                            &roundSmall, sizeof(roundSmall)));
    }

    hoverCard.tabId = tabId;
    hoverCard.position = stripPointToScreen(window, point.x, point.y);
    hoverCard.rightToLeft = rightToLeft;
    hoverCard.background = cssColor(background, RGB(0xf8, 0xf9, 0xfa));
    hoverCard.text = cssColor(text, RGB(0x33, 0x33, 0x33));
    hoverCard.border = cssColor(border, RGB(0x94, 0x94, 0x94));
    hoverCard.imageBackground = cssColor(imageBackground, RGB(0xe8, 0xe8, 0xe8));

    // Moving from one tab to the next while a card is up swaps the card at once.
    if (IsWindowVisible(hoverCard.hWnd))
        showHoverCard();
    else
        SetTimer(hoverCard.hWnd, TIMER_ID_HOVER_CARD, HOVER_CARD_DELAY, nullptr);
}

// The card only shows what the pointer rests on, so it takes neither the focus nor the mouse.
static LRESULT CALLBACK HoverCardWndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
        case WM_TIMER:
            if (wParam != TIMER_ID_HOVER_CARD)
                break;
            KillTimer(hWnd, TIMER_ID_HOVER_CARD);
            showHoverCard();
            return 0;

        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;

        case WM_NCHITTEST:
            return HTTRANSPARENT;

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT:
        {
            PAINTSTRUCT paint;
            HDC dc = BeginPaint(hWnd, &paint);
            if (hoverCard.picture)
            {
                if (HDC pictureDC = CreateCompatibleDC(dc))
                {
                    BITMAP size;
                    GetObjectW(hoverCard.picture, sizeof(size), &size);
                    const HGDIOBJ oldBitmap = SelectObject(pictureDC, hoverCard.picture);
                    BitBlt(dc, 0, 0, size.bmWidth, size.bmHeight, pictureDC, 0, 0, SRCCOPY);
                    SelectObject(pictureDC, oldBitmap);
                    DeleteDC(pictureDC);
                }
            }
            EndPaint(hWnd, &paint);
            return 0;
        }
    }

    return DefWindowProcW(hWnd, message, wParam, lParam);
}

static void createDocumentView(int tabId);

// How long the live-view limit waits before it runs, in milliseconds. A tab switch is one of a run
// of them as often as not, and the tab the user stops on is the one that matters.
static const UINT LIVE_VIEW_LIMIT_DELAY = 1000;
// How long a tab has to stay the one on show before it gets a WebView2 again, in milliseconds.
static const UINT VIEW_RESTORE_DELAY = 250;

// Counts tab activations. Each tab records the value it saw when it was last activated.
static unsigned long long activationTick = 0;

// Whether the live-view limit may take the WebView2 of this tab away. The tab has to show a
// document from a file, and the page has to have a session that the document can do without.
static bool mayDiscardView(const DocumentTab& tab)
{
    // The starter backstage and a presenter console hold no document of their own. A page that
    // has not said hello has no session yet, and a tab that is closing goes anyway.
    if (tab.viewDiscarded || tab.isConsole || tab.readyToClose || !tab.app2js.joinable())
        return false;
    // Two views of one document keep their sessions while both are open.
    if (tab.firstViewTabId || !tab.secondaryViewTabIds.empty())
        return false;
    // A draft has no file of the user that its page could save it to before the WebView2 goes.
    if (tab.mode != DocumentMode::EDIT)
        return false;
    if (!tab.filenameAndUri.uri.starts_with("file:"))
        return false;

    // A running presentation ends with the view it was started from.
    const WindowState* window = findWindow(tab.hWnd);
    if (!window || window->isPresFullScreen || tab.hConsoleWnd)
        return false;

    return true;
}

// Milliseconds this tab still has to keep its WebView2 before the live-view limit may take it, or
// 0 when it has had its time.
static int millisecondsUntilViewSettled(const DocumentTab& tab)
{
    // A view is kept for a few seconds after it is built, so that switching quickly between more
    // tabs than the limit allows leaves the views it just built alone. The page needs about a
    // second of that to load and rejoin its document.
    constexpr ULONGLONG settleMilliseconds = 5000;
    const ULONGLONG age = GetTickCount64() - tab.viewLiveSince;
    if (age < settleMilliseconds)
        return static_cast<int>(settleMilliseconds - age);

    // The server stops a document whose last session goes before it has loaded.
    const std::shared_ptr<DocumentBroker> broker = findBrokerByMobileAppDocId(tab.appDocId);
    return broker && broker->isLoaded() ? 0 : 1000;
}

// Take the WebView2 of a tab away, and with it the renderer process of its page. The document stays
// loaded in the engine, with no session, until the tab gets a new WebView2.
static void discardTabView(DocumentTab& tab)
{
    // The broker is marked before the socket goes, so it never sees an empty session list that it
    // would take for the end of the document.
    const std::shared_ptr<DocumentBroker> broker = findBrokerByMobileAppDocId(tab.appDocId);
    if (!broker)
        return;

    LOG_INF("Discarding the view of appDocId " << tab.appDocId << ", client fd "
                                               << tab.fakeClientFd);
    broker->setDetached(true);

    // The goodbye wakes the forwarding thread, which closes the client socket, and with it the
    // session of this view, and then ends.
    do_bye_handling_things(tab);
    tab.app2js.join();
    tab.fakeClientFd = -1;

    if (tab.webViewController)
    {
        tab.webViewController->Close();
        tab.webViewController = nullptr;
    }
    tab.webView = nullptr;
    tab.hasContent = false;
    tab.viewDiscarded = true;
}

// Give a tab whose WebView2 was taken away a new one.
static void restoreTabView(DocumentTab& tab)
{
    if (!tab.viewDiscarded)
        return;

    LOG_INF("Restoring the view of appDocId " << tab.appDocId);

    // The page connects this socket when it says hello, and the first message carries the appDocId
    // of the document that is still loaded, so the page rejoins it rather than loading the file
    // again.
    tab.fakeClientFd = fakeSocketSocket();
    tab.viewDiscarded = false;
    createDocumentView(tab.tabId);
}

static void scheduleLiveViewLimit(WindowState& window, UINT delayMilliseconds);

// Whether the page of the tab can hold changes of its own. The changes made in a secondary view
// are the first view's.
static bool pageMayHaveEdits(const DocumentTab& tab)
{
    return !tab.readyToClose && !tab.isConsole && !tab.firstViewTabId &&
           tab.mode != DocumentMode::STARTER;
}

// Whether the page of the tab can run a script and answer it. An account window answers only
// once its editor frame shows a CODA page.
static bool pageCanAnswer(const DocumentTab& tab)
{
    return tab.app2js.joinable() && tab.webView && tab.hasContent &&
           (tab.mode != DocumentMode::CLOUD_ACCOUNT || tab.editorFrame);
}

// Ask the page of a tab to save its document quietly. The page answers with SAVECOMPLETED or
// SAVEFAILED when the save finishes, or with SAVECOMPLETED at once when there is nothing to save.
// The save is a quiet one, so the user stays on the tab they are on when it fails. A page that
// cannot run the script answers nothing, and then scriptFailed gets the tab, if it still exists.
static void requestQuietSave(DocumentTab& tab, void (*scriptFailed)(DocumentTab&))
{
    const wchar_t* script = L"if (window.app && window.app.map)"
                            L"  window.app.map._saveQuietlyForNativeHost();"
                            L"else window.postMobileMessage('SAVECOMPLETED');";
    const int tabId = tab.tabId;
    auto completed = Microsoft::WRL::Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
        [tabId, scriptFailed](HRESULT errorCode, LPCWSTR) -> HRESULT
        {
            if (FAILED(errorCode))
            {
                LOG_WRN("The page of tab " << tabId << " could not be asked to save: "
                                           << Util::hresultName(errorCode));
                if (DocumentTab* saving = findTab(tabId))
                    scriptFailed(*saving);
            }
            return S_OK;
        });

    // The document of an account window is in its editor frame.
    if (tab.editorFrame)
        tab.editorFrame->ExecuteScript(script, completed.Get());
    else
        tab.webView->ExecuteScript(script, completed.Get());
}

// Ask the page of a tab beyond the live-view limit to save its document, so that the tab can lose
// its WebView2 without losing a change. One drop asks for one save, so a document whose save fails
// keeps its WebView2.
static void requestSaveThenDiscard(DocumentTab& tab)
{
    if (tab.dropWaitsForSave || tab.dropSaveAsked || !tab.webView)
        return;

    LOG_TRC("Tab " << tab.tabId << " saves before its WebView2 goes");
    tab.dropWaitsForSave = true;
    tab.dropSaveAsked = true;

    requestQuietSave(tab, [](DocumentTab& saving) { saving.dropWaitsForSave = false; });
}

// Run the live-view limit of a tabbed window after a delay, so that a run of tab switches settles
// first.
static void scheduleLiveViewLimit(WindowState& window, UINT delayMilliseconds)
{
    if (!window.isTabbed || CODAConfig::instance().liveViewLimit() <= 0)
        return;

    // A run that is already due sooner covers this one too.
    const ULONGLONG due = GetTickCount64() + delayMilliseconds;
    if (window.liveViewLimitDue != 0 && window.liveViewLimitDue <= due)
        return;

    window.liveViewLimitDue = due;
    SetTimer(window.hWnd, TIMER_ID_LIVE_VIEW_LIMIT, delayMilliseconds, nullptr);
}

// Take the WebView2 away from every tab of the window beyond the live-view limit, least recently
// used first, so the number of renderer processes stays bounded as documents are opened. The limit
// counts the tabs of this window only, as in CODA-Q, so each window keeps up to the limit live.
static void enforceLiveViewLimit(WindowState& window)
{
    window.liveViewLimitDue = 0;

    const int limit = CODAConfig::instance().liveViewLimit();
    if (limit <= 0)
        return;

    // Most recently used first. The tab on show is always the most recent one.
    std::vector<DocumentTab*> byUse;
    byUse.reserve(window.tabIds.size());
    for (int tabId : window.tabIds)
    {
        if (DocumentTab* tab = findTab(tabId))
            byUse.push_back(tab);
    }
    std::sort(byUse.begin(), byUse.end(), [](const DocumentTab* a, const DocumentTab* b)
              { return a->lastActiveTick > b->lastActiveTick; });

    int live = 0;
    int retryInMilliseconds = -1;
    for (DocumentTab* tab : byUse)
    {
        if (tab->viewDiscarded)
            continue;
        ++live;
        if (live <= limit || tab->tabId == window.activeTabId || !mayDiscardView(*tab))
            continue;

        const int settleMilliseconds = millisecondsUntilViewSettled(*tab);
        if (settleMilliseconds > 0)
        {
            if (retryInMilliseconds < 0 || settleMilliseconds < retryInMilliseconds)
                retryInMilliseconds = settleMilliseconds;
            continue;
        }

        // Only a document whose content is already in its file loses its view, so the drop costs
        // no content at all.
        if (tab->isModified || tab->dropWaitsForSave)
        {
            requestSaveThenDiscard(*tab);
            continue;
        }

        discardTabView(*tab);
        if (tab->viewDiscarded)
            --live;
    }

    // A view that only has to grow older is worth asking about again once it has.
    if (retryInMilliseconds > 0)
        scheduleLiveViewLimit(window, static_cast<UINT>(retryInMilliseconds));
}

// Give the tab on show its WebView2 again, once the user has stayed on it.
static void restoreActiveTabView(WindowState& window)
{
    DocumentTab* tab = activeTabOf(window);
    if (!tab || !tab->viewDiscarded)
        return;

    restoreTabView(*tab);
    scheduleLiveViewLimit(window, LIVE_VIEW_LIMIT_DELAY);
}

// Bring one document of the window to the front and leave the rest behind it.
static void activateTab(WindowState& window, int tabId)
{
    DocumentTab* tab = findTab(tabId);
    if (!tab)
        return;

    hideHoverCard();

    // The tab the user leaves sends an image of what it shows, for the card of its tab.
    DocumentTab* previous = activeTabOf(window);
    if (previous && previous != tab && previous->webView && previous->hasContent)
        previous->webView->ExecuteScript(
            L"if (window.app && window.app.map && window.app.map.requestTabThumbnail)"
            L"  window.app.map.requestTabThumbnail();",
            Microsoft::WRL::Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
                [](HRESULT, LPCWSTR) -> HRESULT { return S_OK; })
                .Get());

    window.activeTabId = tabId;
    tab->lastActiveTick = ++activationTick;
    // A save that the live-view limit asked for still finishes. The next time the user leaves
    // this tab, the limit may ask for another one.
    tab->dropSaveAsked = false;
    tab->dropWaitsForSave = false;

    // A tab the user passes through gets no WebView2 until they stay on it.
    if (tab->viewDiscarded)
        SetTimer(window.hWnd, TIMER_ID_VIEW_RESTORE, VIEW_RESTORE_DELAY, nullptr);
    else
        KillTimer(window.hWnd, TIMER_ID_VIEW_RESTORE);

    for (int otherId : window.tabIds)
    {
        DocumentTab* other = findTab(otherId);
        if (other && other->webViewController)
            other->webViewController->put_IsVisible(otherId == tabId && other->hasContent);
    }

    focusActiveDocument(window);

    SetWindowTextW(window.hWnd, windowTitleForTab(*tab).c_str());

    pushTabsToStrip(window);

    scheduleLiveViewLimit(window, LIVE_VIEW_LIMIT_DELAY);
}

static void removeTabFromWindow(WindowState& window, int tabId);

static void closeTab(WindowState& window, int tabId)
{
    DocumentTab* tab = findTab(tabId);
    if (!tab)
        return;

    if (hoverCard.tabId == tabId)
        hideHoverCard();

    // The secondary views of the document go with the first, which owns the document.
    const std::vector<int> secondaryViewTabIds = std::move(tab->secondaryViewTabIds);
    tab->secondaryViewTabIds.clear();
    for (const int secondaryViewTabId : secondaryViewTabIds)
        if (DocumentTab* secondary = findTab(secondaryViewTabId))
            requestCloseTab(secondary->hWnd, secondaryViewTabId);

    if (tab->isConsole)
    {
        // The presentation ends with its console: the document comes out of
        // full screen and forgets the window it was driving.
        DocumentTab* presenting = findTab(tab->presentingTabId);
        if (presenting)
        {
            WindowState* presentingWindow = findWindow(presenting->hWnd);
            if (presentingWindow)
            {
                presentingWindow->isPresFullScreen = false;
                leave_full_screen(*presentingWindow);
            }
            presenting->hConsoleWnd = 0;
        }
    }
    else if (tab->mode != DocumentMode::STARTER && tab->mode != DocumentMode::CLOUD_ACCOUNT)
    {
        // A presentation ends with the document driving it: the console window
        // goes, and the window this document was playing in comes back out of
        // full screen with its tab strip.
        if (tab->hConsoleWnd)
        {
            PostMessageW(tab->hConsoleWnd, WM_CLOSE, 0, 0);
            tab->hConsoleWnd = 0;
        }
        if (window.isPresFullScreen)
        {
            window.isPresFullScreen = false;
            leave_full_screen(window);
        }

        // A document whose page never said hello has no forwarding thread to
        // wake and no socket of its own to close yet.
        if (tab->app2js.joinable())
        {
            do_bye_handling_things(*tab);

            // The goodbye closed the thread's end of the socket, so the thread
            // is on its way out and joins straight away.
            tab->app2js.join();
        }

        if (tab->firstViewTabId)
        {
            // The document stays open after a secondary view of it closes.
            if (DocumentTab* first = findTab(tab->firstViewTabId))
                std::erase(first->secondaryViewTabIds, tabId);
        }
        else
        {
            // A document whose tab lost its WebView2 stays loaded with no session until it is
            // ended here. A document that has a session of its own is left as it is.
            closeDetachedDocument(tab->appDocId);
            // The entry lives as long as the document in the tab, through any reload of it in
            // the engine.
            DocumentData::deallocate(tab->appDocId);
        }
    }
    else if (tab->mode == DocumentMode::CLOUD_ACCOUNT)
    {
        // The document of the editor iframe, once its page said hello.
        if (tab->app2js.joinable())
        {
            do_bye_handling_things(*tab);
            tab->app2js.join();
        }
        DocumentData::deallocate(tab->appDocId);

        if (!tab->remoteCopyPath.empty())
            FileUtil::removeFile(tab->remoteCopyPath);
    }

    if (tab->webViewController)
    {
        tab->webViewController->Close();
        tab->webViewController = nullptr;
    }
    tab->webView = nullptr;

    documentTabs.erase(tabId);
    RecoveredDocuments::endReopeningIfDecided();

    removeTabFromWindow(window, tabId);
    updateRestartRegistration();
}

// A document the user may have edited goes only once its page answers CLOSE_WINDOW.
static void requestCloseTab(HWND hWnd, int tabId)
{
    WindowState* window = findWindow(hWnd);
    DocumentTab* tab = findTab(tabId);
    if (!window || !tab)
        return;

    if (pageMayHaveEdits(*tab) && pageCanAnswer(*tab))
    {
        // While a save uploads, the page finds nothing left to save and would close at once.
        if (tab->saveInFlight)
        {
            LOG_DBG("Tab " << tabId << " closes once its save completes");
            tab->closeWaitsForSave = true;
            return;
        }

        const wchar_t* script =
            L"(() => {"
            L"  try {"
            L"    if (window.app && window.app.map"
            L"        && typeof window.app.map._saveAndClose === 'function')"
            L"      window.app.map._saveAndClose();"
            L"    else window.postMobileMessage('CLOSE_WINDOW');"
            L"    return true;"
            L"  } catch (e) {"
            L"    try { window.postMobileMessage('CLOSE_WINDOW'); return true; }"
            L"    catch (e) { return false; }"
            L"  }"
            L"})()";

        // The tab closes anyway when the script cannot run, such as after the
        // renderer process died, or when the frame has no CODA page to ask.
        auto completed = Microsoft::WRL::Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
            [tabId](HRESULT errorCode, LPCWSTR result) -> HRESULT
            {
                const bool asked =
                    SUCCEEDED(errorCode) && result && std::wstring_view(result) == L"true";
                if (asked)
                    return S_OK;
                LOG_WRN("No CODA page in tab " << tabId
                                               << ", closing it: " << Util::hresultName(errorCode));
                if (DocumentTab* closing = findTab(tabId))
                {
                    closing->readyToClose = true;
                    PostMessageW(closing->hWnd, CODA_WM_CLOSETAB, (WPARAM)tabId, 0);
                }
                return S_OK;
            });

        if (tab->editorFrame)
            tab->editorFrame->ExecuteScript(script, completed.Get());
        else
            tab->webView->ExecuteScript(script, completed.Get());
        return;
    }

    const bool closingAll = window->closingAll;

    // The last document of a window gives its place to a start page, and the window stays. The
    // document leaves the strip in the same change that brings the start page there. A window
    // whose tabs all close at once goes away, and so does a window whose last tab is the start
    // page.
    if (window->isTabbed && !window->holdsSecondaryView && !closingAll &&
        window->tabIds.size() == 1 && tab->mode != DocumentMode::STARTER)
    {
        tab->leavingStrip = true;
        openStarterTab(*window);
    }

    closeTab(*window, tabId);
    // The window is what is left of the last document, so it goes too. That frees its state.
    if (window->tabIds.empty())
    {
        DestroyWindow(hWnd);
        return;
    }
    // Posted rather than called, so the next document's page gets its turn to answer.
    if (closingAll)
        PostMessageW(hWnd, CODA_WM_CLOSETAB, (WPARAM)window->tabIds.front(), 0);
}

static void saveEnded(DocumentTab& tab, bool saved)
{
    tab.saveInFlight = false;
    tab.sessionEndWaitsForSave = false;
    if (!tab.closeWaitsForSave)
        return;

    tab.closeWaitsForSave = false;
    if (!saved)
    {
        // The page prompts about the failed save, so the user decides whether to close again.
        LOG_INF("Tab " << tab.tabId << " stays open: the save its close waited for failed");
        if (WindowState* window = findWindow(tab.hWnd))
            window->closingAll = false;
        return;
    }

    PostMessageW(tab.hWnd, CODA_WM_CLOSETAB, (WPARAM)tab.tabId, 0);
}

// The Save As of a draft ended: the user left its dialog, the engine could not write the file, or
// the tab has the saved file now. A close that waited for it goes on only when the draft is saved.
static void draftSaveAsEnded(DocumentTab& tab, bool saved)
{
    tab.draftSaveAsInFlight = false;
    if (!tab.closeWaitsForSaveAs)
        return;

    tab.closeWaitsForSaveAs = false;
    if (!saved)
    {
        LOG_INF("Tab " << tab.tabId << " stays open: its draft was not saved");
        if (WindowState* window = findWindow(tab.hWnd))
            window->closingAll = false;
        return;
    }

    // The Save As has just written the document, so its page is not asked again.
    tab.readyToClose = true;
    PostMessageW(tab.hWnd, CODA_WM_CLOSETAB, (WPARAM)tab.tabId, 0);
}

// Give up the file of a draft, when its document is in a file of the user or the user does not
// want it. Windows does not delete a file that the engine still has open, and the engine can
// write the file once more, so the file is also marked, and the next start of the app deletes it.
static void discardDraft(DocumentTab& tab)
{
    if (tab.mode != DocumentMode::NEW)
        return;

    // The end of the last session of a modified document saves it, here to the draft.
    if (tab.fakeClientFd != -1 && tab.app2js.joinable())
    {
        const std::string unmodified =
            "uno .uno:Modified {\"Modified\":{\"type\":\"boolean\",\"value\":\"false\"}}";
        fakeSocketWriteQueue(tab.fakeClientFd, unmodified.c_str(), unmodified.size());
    }
    drafts::discard(fileUriToWindowsPath(tab.filenameAndUri.uri));
}

// The session that the save ran in has ended, so no SAVECOMPLETED or SAVEFAILED follows.
static void forgetPageSave(DocumentTab& tab)
{
    if (tab.closeWaitsForSave)
    {
        LOG_INF("Tab " << tab.tabId << " stays open: its session ended during the save");
        if (WindowState* window = findWindow(tab.hWnd))
            window->closingAll = false;
    }

    tab.saveInFlight = false;
    tab.closeWaitsForSave = false;
    tab.dropWaitsForSave = false;
    tab.sessionEndWaitsForSave = false;
}

// The live-view limit can wait for the save of the page, and by the time it ends the user can be
// back on this tab, so the limit is asked again rather than the WebView2 going now.
static void pageSaveEnded(DocumentTab& tab, bool saved)
{
    saveEnded(tab, saved);
    if (!tab.dropWaitsForSave)
        return;

    tab.dropWaitsForSave = false;
    if (WindowState* window = findWindow(tab.hWnd))
        scheduleLiveViewLimit(*window, LIVE_VIEW_LIMIT_DELAY);
}

// The start of a command line argument that names a document to open in edit mode.
static const wchar_t* const editModeArgumentPrefix = L"--edit=";

// The longest time that the end of the session waits for the saves of the documents.
static const ULONGLONG SESSION_END_SAVE_TIMEOUT = 30000;

// The documents were saved for the end of the session that Windows announced last. Each top-level
// window of the app gets the announcement, and the documents are saved once.
static bool savedForSessionEnd = false;

// Ask Windows to start the app again after the session ends, with the files of the open documents
// on the command line, so that they open again. Windows does that after a restart for an update,
// and after a logout or a shutdown only when the user has turned on the restart of apps at sign-in.
// The registration is the one in place when the session ends, so it follows each change to the
// open documents. The documents go window by window, in the order of their tabs, as long as the
// command line has room for them. A document whose page is in edit mode opens in edit mode again. A
// document of an account window has no file of its own. A draft, and a recovered document that the
// user has not decided on, open at the next start anyway. With no document to open, the app does
// not ask for a restart.
static void updateRestartRegistration()
{
    std::wstring commandLine;
    std::set<std::string> listed;
    int left = 0;
    for (const auto& [hWnd, window] : windows)
    {
        for (int tabId : window.tabIds)
        {
            const DocumentTab* tab = findTab(tabId);
            if (!tab || tab->isConsole || tab->firstViewTabId || tab->mode != DocumentMode::EDIT)
                continue;
            const std::string& uri = tab->filenameAndUri.uri;
            if (!uri.starts_with("file:") || recoveredDocument(uri) || !listed.insert(uri).second)
                continue;

            // A Windows path cannot hold a double quote.
            const std::wstring argument =
                L'"' + std::wstring(tab->isInEditMode ? editModeArgumentPrefix : L"") +
                Util::string_to_wide_string(fileUriToWindowsPath(uri)) + L'"';
            const size_t length = commandLine.size() + (commandLine.empty() ? 0 : 1) +
                                  argument.size();
            if (length >= RESTART_MAX_CMD_LINE)
            {
                ++left;
                continue;
            }
            if (!commandLine.empty())
                commandLine += L' ';
            commandLine += argument;
        }
    }

    if (commandLine.empty())
    {
        UnregisterApplicationRestart();
        return;
    }
    if (left > 0)
        LOG_DBG("The restart after the session opens " << listed.size() - left
                                                      << " documents, not all");
    const HRESULT result =
        RegisterApplicationRestart(commandLine.c_str(), RESTART_NO_CRASH | RESTART_NO_HANG);
    if (FAILED(result))
        LOG_WRN("RegisterApplicationRestart() failed: " << Util::hresultName(result));
}

// The session ends, by a logout, a restart or a shutdown, and Windows ends the process without
// closing its windows. Every page that can hold changes saves its document now, as the save timers
// of wsd would do a little later, and this returns once each page has answered or the time is up.
// The WebView2 processes still run until every app has answered WM_QUERYENDSESSION, so the pages
// can save while it is being handled. Windows shows the reason given here when the saves take more
// than a few seconds, and lets the user end the session without waiting.
static void saveAllForSessionEnd()
{
    // The loop below can let the query to another window in.
    static bool saving = false;
    if (saving || savedForSessionEnd)
        return;
    saving = true;

    std::set<HWND> blockingWindows;
    const std::wstring reason = translate("QObject", "Saving documents");
    for (auto& [tabId, tab] : documentTabs)
    {
        if (!pageMayHaveEdits(tab) || !pageCanAnswer(tab))
            continue;
        tab.sessionEndWaitsForSave = true;
        requestQuietSave(tab, [](DocumentTab& asked) { asked.sessionEndWaitsForSave = false; });
        if (blockingWindows.insert(tab.hWnd.load()).second)
            ShutdownBlockReasonCreate(tab.hWnd, reason.c_str());
    }
    LOG_INF("The session ends, and " << blockingWindows.size() << " windows save their documents");

    const auto waiting = []()
    {
        return std::any_of(documentTabs.begin(), documentTabs.end(),
                           [](const auto& entry) { return entry.second.sessionEndWaitsForSave; });
    };
    const ULONGLONG deadline = GetTickCount64() + SESSION_END_SAVE_TIMEOUT;
    bool quit = false;
    MSG msg;
    while (!quit && waiting())
    {
        const ULONGLONG now = GetTickCount64();
        if (now >= deadline)
        {
            LOG_WRN("The session ends before every document is saved");
            break;
        }
        MsgWaitForMultipleObjects(0, nullptr, FALSE, static_cast<DWORD>(deadline - now),
                                  QS_ALLINPUT);
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            // The main loop ends the app, so it gets the quit message again.
            if (msg.message == WM_QUIT)
            {
                PostQuitMessage(static_cast<int>(msg.wParam));
                quit = true;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    for (auto& [tabId, tab] : documentTabs)
        tab.sessionEndWaitsForSave = false;
    for (HWND hWnd : blockingWindows)
        ShutdownBlockReasonDestroy(hWnd);
    saving = false;
    savedForSessionEnd = true;
}

// The session goes on after all, so the next end of the session saves the documents again.
static void sessionEndCancelled()
{
    savedForSessionEnd = false;
}

// The page is about to prompt, and a hidden page shows no prompt, so its tab comes to the front.
static void showTabForPrompt(const DocumentTab& tab)
{
    WindowState* window = findWindow(tab.hWnd);
    if (window && window->activeTabId != tab.tabId)
        activateTab(*window, tab.tabId);
}

// Take a document out of the tab order of its window. If it was the one on show, the one that
// moves up into its place, or the last one, comes to the front instead.
static void removeTabFromWindow(WindowState& window, int tabId)
{
    const auto position = std::find(window.tabIds.begin(), window.tabIds.end(), tabId);
    size_t index = 0;
    if (position != window.tabIds.end())
    {
        index = static_cast<size_t>(std::distance(window.tabIds.begin(), position));
        window.tabIds.erase(position);
    }

    if (window.tabIds.empty())
    {
        window.activeTabId = 0;
        return;
    }

    if (window.activeTabId == tabId)
    {
        activateTab(window, window.tabIds[std::min(index, window.tabIds.size() - 1)]);
    }
    else
    {
        pushTabsToStrip(window);
        focusActiveDocument(window);
    }
}

static void reorderTab(WindowState& window, int fromIndex, int toIndex)
{
    const int count = static_cast<int>(window.tabIds.size());
    if (fromIndex < 0 || fromIndex >= count || toIndex < 0 || toIndex >= count ||
        fromIndex == toIndex)
        return;

    const int tabId = window.tabIds[fromIndex];
    window.tabIds.erase(window.tabIds.begin() + fromIndex);
    window.tabIds.insert(window.tabIds.begin() + toIndex, tabId);
    updateRestartRegistration();

    pushTabsToStrip(window);
    focusActiveDocument(window);
}

// Walk the tab order by one, wrapping at either end, and bring that document to the front.
static void activateAdjacentTab(WindowState& window, int direction)
{
    const int count = static_cast<int>(window.tabIds.size());
    if (count < 2)
        return;

    const auto position =
        std::find(window.tabIds.begin(), window.tabIds.end(), window.activeTabId);
    if (position == window.tabIds.end())
        return;

    const int index = static_cast<int>(std::distance(window.tabIds.begin(), position));
    activateTab(window, window.tabIds[((index + direction) % count + count) % count]);
}

// The menu a right click on a tab brings up.
static void showTabContextMenu(HWND hWnd, int tabId, POINT point)
{
    if (!findWindow(hWnd) || !findTab(tabId))
        return;

    hideHoverCard();

    enum
    {
        CLOSE = 1,
        CLOSE_OTHERS,
        MOVE_TO_NEW_WINDOW
    };

    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, CLOSE, translate("TabManager", "Close").c_str());
    AppendMenuW(menu, MF_STRING, CLOSE_OTHERS, translate("TabManager", "Close Others").c_str());
    // The only tab of a window is already alone in it. A starter backstage tab stays in its window.
    const WindowState* tabWindow = findWindow(hWnd);
    const bool mayMove = tabWindow && tabWindow->tabIds.size() > 1 &&
                         findTab(tabId)->mode != DocumentMode::STARTER;
    AppendMenuW(menu, MF_STRING | (mayMove ? 0 : MF_GRAYED), MOVE_TO_NEW_WINDOW,
                translate("TabManager", "Move Tab to New Window").c_str());

    ClientToScreen(hWnd, &point);
    const int command = static_cast<int>(TrackPopupMenu(
        menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, point.x, point.y, 0, hWnd, nullptr));
    DestroyMenu(menu);

    // The menu runs a message loop of its own, which can have taken the window or the tab away.
    WindowState* window = findWindow(hWnd);
    if (!window || !findTab(tabId))
        return;

    // Each close is posted, as from a tab's close button, so the window goes with its last
    // document.
    if (command == CLOSE)
    {
        PostMessageW(hWnd, CODA_WM_CLOSETAB, (WPARAM)tabId, 0);
    }
    else if (command == CLOSE_OTHERS)
    {
        for (int otherId : window->tabIds)
        {
            if (otherId != tabId)
                PostMessageW(hWnd, CODA_WM_CLOSETAB, (WPARAM)otherId, 0);
        }
    }
    else if (command == MOVE_TO_NEW_WINDOW)
    {
        moveTabToNewWindow(hWnd, tabId);
    }
}

// Ctrl+Tab and Ctrl+Shift+Tab move between the documents of a window. The app takes those keys
// rather than leaving them to the page, because a document knows nothing about the other tabs.
static void installTabSwitchAccelerator(ICoreWebView2Controller* controller)
{
    EventRegistrationToken token;
    controller->add_AcceleratorKeyPressed(
        Microsoft::WRL::Callback<ICoreWebView2AcceleratorKeyPressedEventHandler>(
            [](ICoreWebView2Controller* sender,
               ICoreWebView2AcceleratorKeyPressedEventArgs* args) -> HRESULT
            {
                COREWEBVIEW2_KEY_EVENT_KIND kind;
                UINT key;
                if (FAILED(args->get_KeyEventKind(&kind)) ||
                    FAILED(args->get_VirtualKey(&key)))
                    return S_OK;

                if (kind != COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN &&
                    kind != COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_DOWN)
                    return S_OK;

                if (key != VK_TAB || !(GetKeyState(VK_CONTROL) & 0x8000))
                    return S_OK;

                // The window the WebView2 is in now, as a document can move to another one.
                HWND hWnd;
                if (FAILED(sender->get_ParentWindow(&hWnd)))
                    return S_OK;

                const WindowState* window = findWindow(hWnd);
                if (!window)
                    return S_OK;

                // A full-screen presentation hides the tab strip, and the key does nothing there.
                if (window->isFullScreen)
                {
                    args->put_Handled(TRUE);
                    return S_OK;
                }

                // A window showing a single document has no other tab to move to, so the
                // key belongs to the document.
                if (window->tabIds.size() < 2)
                    return S_OK;

                const int direction = (GetKeyState(VK_SHIFT) & 0x8000) ? -1 : 1;
                PostMessageW(hWnd, CODA_WM_ACTIVATEADJACENTTAB, (WPARAM)direction, 0);

                args->put_Handled(TRUE);
                return S_OK;
            })
            .Get(),
        &token);
}

// What the tab strip page asks of the app, as {call, args}.
static void processStripMessage(WindowState& window, const std::string& message)
{
    Poco::JSON::Object::Ptr object;
    if (!JsonUtil::parseJSON(message, object))
    {
        LOG_ERR("Unparseable message from the tab strip: '" << message << "'");
        return;
    }

    const std::string call = object->optValue<std::string>("call", std::string());
    Poco::JSON::Array::Ptr args = object->getArray("args");
    const std::size_t argCount = args ? args->size() : 0;

    if (call == "requestSync")
    {
        // The page has its handlers in place and wants the state it missed.
        notifyStrip(window, "themeChanged", currentStripTheme());
        pushTabsToStrip(window);
    }
    else if (call == "tabActivated" && argCount >= 1)
    {
        activateTab(window, args->getElement<int>(0));
    }
    else if (call == "tabCloseRequested" && argCount >= 1)
    {
        PostMessageW(window.hWnd, CODA_WM_CLOSETAB, (WPARAM)args->getElement<int>(0), 0);
    }
    else if (call == "tabContextMenuRequested" && argCount >= 3)
    {
        POINT point = stripPointToScreen(window, args->getElement<double>(1),
                                         args->getElement<double>(2));
        ScreenToClient(window.hWnd, &point);
        PostMessageW(window.hWnd, CODA_WM_SHOWTABMENU, (WPARAM)args->getElement<int>(0),
                     MAKELPARAM(point.x, point.y));
    }
    else if (call == "tabReordered" && argCount >= 2)
    {
        reorderTab(window, args->getElement<int>(0), args->getElement<int>(1));
    }
    else if (call == "newTabRequested")
    {
        openStarterTab(window);
    }
    else if (call == "debug" && argCount >= 1)
    {
        LOG_DBG("From the tab strip: " << args->getElement<std::string>(0));
    }
    else if (call == "tabDragEnded" && argCount >= 2)
    {
        // A drop on the strip has already reordered the tabs. The page sees no difference between
        // a drag cancelled with Escape and a drop that nothing took, so the key is checked here.
        if (args->getElement<bool>(1) || (GetAsyncKeyState(VK_ESCAPE) & 0x8000))
            return;

        // A tab released over the desktop, or over another application, moves out into a window
        // of its own, as with the context menu. The drop overlay belongs to the document window
        // that owns it.
        const int tabId = args->getElement<int>(0);
        POINT point;
        if (!GetCursorPos(&point))
            return;
        const HWND root = GetAncestor(WindowFromPoint(point), GA_ROOT);
        WindowState* target = root ? findWindow(root) : nullptr;
        if (!target && root)
            target = findWindow(GetWindow(root, GW_OWNER));
        if (!target)
        {
            PostMessageW(window.hWnd, CODA_WM_MOVETABTONEWWINDOW, (WPARAM)tabId,
                         MAKELPARAM(point.x, point.y));
            return;
        }

        // Released over the document of another tabbed window, the tab joins that window at the
        // end. A drop on the strip of that window arrives from its page as
        // tabAdoptFromOtherWindow instead, with the position in the tab order.
        if (target == &window || !target->isTabbed)
            return;
        RECT strip = stripBounds(*target);
        MapWindowPoints(target->hWnd, HWND_DESKTOP, reinterpret_cast<POINT*>(&strip), 2);
        if (PtInRect(&strip, point))
            return;
        PostMessageW(target->hWnd, CODA_WM_MOVETABTOWINDOW, (WPARAM)tabId, (LPARAM)-1);
    }
    else if (call == "tabAdoptFromOtherWindow" && argCount >= 2)
    {
        PostMessageW(window.hWnd, CODA_WM_MOVETABTOWINDOW, (WPARAM)args->getElement<int>(0),
                     (LPARAM)args->getElement<int>(1));
    }
    else if (call == "tabHoverStarted" && argCount >= 8)
    {
        const POINT point = { static_cast<LONG>(std::lround(args->getElement<double>(1))),
                              static_cast<LONG>(std::lround(args->getElement<double>(2))) };
        startHoverCard(window, args->getElement<int>(0), point, args->getElement<std::string>(3),
                       args->getElement<std::string>(4), args->getElement<std::string>(5),
                       args->getElement<bool>(6), args->getElement<std::string>(7));
    }
    else if (call == "tabHoverEnded")
    {
        hideHoverCard();
    }
    else if (call == "tabDragStarted" || call == "targetDragOver")
    {
        // The app learns where a tab drag ended from tabDragEnded, and from the drop calls of the
        // strip it ended on, so it does not follow the drag as it goes. The start of a drag only
        // takes the hover card away.
        if (call == "tabDragStarted")
            hideHoverCard();
    }
    else
    {
        LOG_ERR("Unhandled message from the tab strip: '" << message << "'");
    }
}

// The tab strip is the same page CODA-Q draws, in a web view of its own along the top of the
// window.
static void createTabStrip(WindowState& window)
{
    const HWND hWnd = window.hWnd;

    withWebView2Environment(
        [hWnd](ICoreWebView2Environment* env)
        {
            env->CreateCoreWebView2Controller(
                hWnd,
                Microsoft::WRL::Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                    [hWnd](HRESULT /*result*/, ICoreWebView2Controller* controller) -> HRESULT
                    {
                        WindowState* window = findWindow(hWnd);
                        if (!controller || !window)
                            return E_FAIL;

                        ICoreWebView2* webView;
                        controller->get_CoreWebView2(&webView);
                        window->stripWebView = wil::com_ptr<ICoreWebView2>(webView);
                        window->stripController = controller;

                        wil::com_ptr<ICoreWebView2Settings> settings;
                        webView->get_Settings(&settings);
                        settings->put_IsScriptEnabled(TRUE);
                        settings->put_IsWebMessageEnabled(TRUE);
                        settings->put_AreDefaultContextMenusEnabled(FALSE);
                        // The strip is part of the window frame rather than content, so it stays at
                        // one scale. Ctrl with the wheel and the keyboard shortcuts go through
                        // IsZoomControlEnabled, and a touch pinch has its own setting on
                        // ICoreWebView2Settings5.
                        settings->put_IsZoomControlEnabled(FALSE);
                        wil::com_ptr<ICoreWebView2Settings5> settings5
                            = settings.try_query<ICoreWebView2Settings5>();
                        if (settings5)
                            settings5->put_IsPinchZoomEnabled(FALSE);
                        // The strip stays on the one page it loaded, so a horizontal swipe across
                        // it does not navigate.
                        wil::com_ptr<ICoreWebView2Settings6> settings6
                            = settings.try_query<ICoreWebView2Settings6>();
                        if (settings6)
                            settings6->put_IsSwipeNavigationEnabled(FALSE);
                        // The page marks the space around the tabs with app-region: drag, and a
                        // drag there moves the window as a drag on the title bar does.
                        wil::com_ptr<ICoreWebView2Settings9> settings9
                            = settings.try_query<ICoreWebView2Settings9>();
                        if (settings9)
                            settings9->put_IsNonClientRegionSupportEnabled(TRUE);

                        EventRegistrationToken token;
                        webView->add_WebMessageReceived(
                            Microsoft::WRL::Callback<ICoreWebView2WebMessageReceivedEventHandler>(
                                [hWnd](ICoreWebView2* /*sender*/,
                                       ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT
                                {
                                    WindowState* window = findWindow(hWnd);
                                    if (!window)
                                        return S_OK;

                                    // The page posts an object, so the message
                                    // arrives as JSON rather than as a string.
                                    wil::unique_cotaskmem_string json;
                                    if (SUCCEEDED(args->get_WebMessageAsJson(&json)))
                                        processStripMessage(
                                            *window, Util::wide_string_to_string(json.get()));
                                    return S_OK;
                                })
                                .Get(),
                            &token);

                        installTabSwitchAccelerator(controller);

                        controller->put_IsVisible(FALSE);
                        controller->put_Bounds(stripBounds(*window));

                        // As for a document, the strip appears only once it has something styled
                        // to show, so the window frame covers the gap instead of a white page.
                        EventRegistrationToken readyToken;
                        if (auto stripWebView2 = window->stripWebView.try_query<ICoreWebView2_2>())
                            stripWebView2->add_DOMContentLoaded(
                                Microsoft::WRL::Callback<ICoreWebView2DOMContentLoadedEventHandler>(
                                    [hWnd](ICoreWebView2* /*sender*/,
                                           ICoreWebView2DOMContentLoadedEventArgs* /*args*/) -> HRESULT
                                    {
                                        WindowState* stripWindow = findWindow(hWnd);
                                        if (stripWindow && !stripWindow->stripHasContent)
                                        {
                                            stripWindow->stripHasContent = true;
                                            if (stripWindow->stripController)
                                                stripWindow->stripController->put_IsVisible(
                                                    stripWindow->stripIsVisible);
                                        }

                                        // The window is up and the web view has loaded its own
                                        // libraries, so the engine starts now, while the user
                                        // picks a document.
                                        startEngine();
                                        return S_OK;
                                    })
                                    .Get(),
                                &readyToken);

                        // A text of the strip in the user interface language, as a parameter
                        // of the query string.
                        const auto textParameter = [](const char* name, const std::wstring& text)
                        {
                            std::string encoded;
                            Poco::URI::encode(Util::wide_string_to_string(text), "&=+#?", encoded);
                            return std::string("&") + name + "=" + encoded;
                        };

                        // The page reads the theme out of the query string, so
                        // it is in the right colours from its first paint.
                        const std::string stripURL =
                            app_installation_uri + "../cool/qtapp-tabstrip.html?darkTheme=" +
                            (currentStripTheme() == "dark" ? "true" : "false") + "&titleBar=true" +
                            // The tabs run from right to left in a language written that way, as
                            // the document UI does.
                            (LangUtil::isRtlLanguage(uiLanguage) ? "&dir=rtl" : "") +
                            //: Tooltip of the button that closes a tab
                            textParameter("closeTabText", translate("TabManager", "Close tab")) +
                            //: Tooltip of the + button at the end of the tab strip
                            textParameter("newText", translate("TabManager", "New")) +
                            //: Tooltip of the + button at the end of the tab strip while the
                            //: Start page is the active tab
                            textParameter("startOpenText",
                                          translate("TabManager",
                                                    "The Start page is already open")) +
                            //: Badge in a tab whose document is a draft, not yet saved to a
                            //: file of its own
                            textParameter("draftText", translate("TabManager", "Draft")) +
                            //: The name in a tab whose document has no name
                            textParameter("untitledText", translate("TabManager", "(untitled)"));
                        webView->Navigate(Util::string_to_wide_string(stripURL).c_str());

                        return S_OK;
                    })
                    .Get());
        });
}

// The address of the next page of a document tab, or of the starter backstage.
static std::string documentPageUrl(DocumentTab& data)
{
    std::string coolURL = app_installation_uri + "../cool/cool.html?";
    if (data.mode == DocumentMode::STARTER)
        coolURL += "starterMode=true";
    else
    {
        coolURL += "file_path=" + data.filenameAndUri.uri + std::string("&permission=edit") +
                   std::string("&appdocid=") + std::to_string(data.appDocId) +
                   std::string("&userinterfacemode=notebookbar");
    }

    coolURL += "&lang=" + uiLanguage;
    coolURL += "&dir=" + std::string(LangUtil::isRtlLanguage(uiLanguage) ? "rtl" : "");

    // Saved choice wins, otherwise follow the system theme.
    coolURL += darkModeEnabled() ? "&darkTheme=true" : "&darkTheme=false";

    // A document from an edit mode argument opens in edit mode the first time, and a later load
    // of its page starts read-only.
    const bool startsReadOnly =
        data.mode != DocumentMode::NEW && !data.filenameAndUri.startsInEditMode;
    data.filenameAndUri.startsInEditMode = false;
    if (data.mode != DocumentMode::STARTER && startsReadOnly)
        coolURL += "&startreadonly=true";

    // The page of a draft asks for a file name at each Save, and settles the draft when it
    // closes. It closes a draft that it has not seen change without asking, unless the draft can
    // hold work from before the page.
    if (data.mode == DocumentMode::NEW)
    {
        coolURL += "&draft=1";
        if (data.draftMayHoldWork)
            coolURL += "&recovered=1";
        data.draftMayHoldWork = true;
    }

    if (data.firstViewTabId)
        coolURL += "&secondaryview=true";

    if (data.readOnlyNoticeDismissed)
        coolURL += "&readonlynoticedismissed=true";

    return coolURL;
}

// The web view of one document, in the window its tab belongs to. The document
// itself is loaded once the page reports back with HULLO.
static void createDocumentView(int tabId)
{
    if (DocumentTab* tab = findTab(tabId))
        tab->viewLiveSince = GetTickCount64();

    withWebView2Environment(
        [tabId](ICoreWebView2Environment* env)
        {
            DocumentTab* tab = findTab(tabId);
            if (!tab)
                return;

            // Create a CoreWebView2Controller and get the associated CoreWebView2 whose parent is
            // the window the document is shown in
            env->CreateCoreWebView2Controller(
                tab->hWnd,
                Microsoft::WRL::Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                    [tabId, env](HRESULT /*result*/, ICoreWebView2Controller* controller) -> HRESULT
                    {
                        DocumentTab* data = findTab(tabId);
                        if (!controller || !data)
                            return E_FAIL;

                        ICoreWebView2* webView;
                        controller->get_CoreWebView2(&webView);
                        data->webView = wil::com_ptr<ICoreWebView2>(webView);
                        data->webViewController = controller;

                        wil::com_ptr<ICoreWebView2_22> webView22 = data->webView.try_query<ICoreWebView2_22>();
                        if (!webView22)
                            fatal("Could not get webView22");

                        // Add a few settings for the webview
                        // The demo step is redundant since the values are the default settings
                        wil::com_ptr<ICoreWebView2Settings> settings;
                        webView->get_Settings(&settings);
                        settings->put_IsScriptEnabled(TRUE);
                        settings->put_AreDefaultScriptDialogsEnabled(TRUE);
                        settings->put_IsWebMessageEnabled(TRUE);
                        // Stop browser shortcut keys (such as F12 for the
                        // developer tools and F5 for reload) from being
                        // handled by the WebView, so the keys reach the
                        // document instead. F12 then toggles the numbered
                        // list rather than opening the developer tools.
                        wil::com_ptr<ICoreWebView2Settings4> settings4
                            = settings.try_query<ICoreWebView2Settings4>();
                        if (settings4)
                            settings4->put_AreBrowserAcceleratorKeysEnabled(FALSE);

                        // The document can have moved to another window while its WebView2 was
                        // being made.
                        controller->put_ParentWindow(data->hWnd);

                        installTabSwitchAccelerator(controller);

                        applyUIZoom(controller);

                        // Fit the WebView to the part of the window below the tab strip. It stays
                        // hidden until its page has something styled to show, so what fills the
                        // window until then is the frame, in the colour of the theme.
                        WindowState* window = findWindow(data->hWnd);
                        if (window)
                        {
                            controller->put_Bounds(documentArea(*window));
                            controller->put_IsVisible(FALSE);
                        }

                        // The page has parsed its document and the stylesheets that block its
                        // first paint. A navigation that fails reaches the second of these and
                        // not the first, and an empty document view is still better than one
                        // that never appears.
                        EventRegistrationToken readyToken;
                        auto showWhenReady = [tabId]()
                        {
                            DocumentTab* tab = findTab(tabId);
                            WindowState* tabWindow = tab ? findWindow(tab->hWnd) : nullptr;
                            if (!tab || !tabWindow || tab->hasContent)
                                return;

                            tab->hasContent = true;
                            if (tabWindow->activeTabId != tabId || !tab->webViewController)
                                return;

                            tab->webViewController->put_IsVisible(TRUE);
                            focusActiveDocument(*tabWindow);
                        };

                        if (auto webView2 = data->webView.try_query<ICoreWebView2_2>())
                            webView2->add_DOMContentLoaded(
                                Microsoft::WRL::Callback<ICoreWebView2DOMContentLoadedEventHandler>(
                                    [showWhenReady](ICoreWebView2* /*sender*/,
                                                    ICoreWebView2DOMContentLoadedEventArgs* /*args*/)
                                        -> HRESULT
                                    {
                                        showWhenReady();
                                        return S_OK;
                                    })
                                    .Get(),
                                &readyToken);

                        webView->add_NavigationCompleted(
                            Microsoft::WRL::Callback<ICoreWebView2NavigationCompletedEventHandler>(
                                [showWhenReady](ICoreWebView2* /*sender*/,
                                                ICoreWebView2NavigationCompletedEventArgs* /*args*/)
                                    -> HRESULT
                                {
                                    showWhenReady();
                                    return S_OK;
                                })
                                .Get(),
                            &readyToken);

                        // A renderer of the web view that crashed or hangs leaves a white window:
                        // load the page again. An open document lives in the engine and rejoins its
                        // session (see HULLO). When the browser process exits, the whole web view is
                        // gone; that is only logged.
                        EventRegistrationToken processFailedToken;
                        webView->add_ProcessFailed(
                            Microsoft::WRL::Callback<ICoreWebView2ProcessFailedEventHandler>(
                                [tabId](ICoreWebView2* sender,
                                        ICoreWebView2ProcessFailedEventArgs* args) -> HRESULT
                                {
                                    COREWEBVIEW2_PROCESS_FAILED_KIND kind;
                                    if (FAILED(args->get_ProcessFailedKind(&kind)))
                                        return S_OK;
                                    LOG_ERR("WebView2 process failed, kind " << static_cast<int>(kind));
                                    if (kind == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED
                                        || kind
                                               == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_UNRESPONSIVE)
                                    {
                                        // The new page of a draft cannot see whether the draft
                                        // was changed before, so its address says that it may
                                        // hold work.
                                        DocumentTab* failed = findTab(tabId);
                                        if (failed && failed->mode == DocumentMode::NEW)
                                            sender->Navigate(Util::string_to_wide_string(
                                                                 documentPageUrl(*failed))
                                                                 .c_str());
                                        else
                                            sender->Reload();
                                    }
                                    return S_OK;
                                })
                                .Get(),
                            &processFailedToken);

                        EventRegistrationToken token;
                        HRESULT hr;

                        hr = (webView22->AddWebResourceRequestedFilterWithRequestSourceKinds(
                                  L"cool://*",
                                  COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL,
                                  COREWEBVIEW2_WEB_RESOURCE_REQUEST_SOURCE_KINDS_ALL));
                        if (!SUCCEEDED(hr))
                        {
                            LOG_ERR_S("AddWebResourceRequestedFilterWithRequestSourceKinds() failed");
                            return hr;
                        }

                        // Embedded media has its own https host, see CODA_MEDIA_HOST.
                        hr = (webView22->AddWebResourceRequestedFilterWithRequestSourceKinds(
                                  (L"https://" + Util::string_to_wide_string(CODA_MEDIA_HOST) +
                                   L"/*")
                                      .c_str(),
                                  COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL,
                                  COREWEBVIEW2_WEB_RESOURCE_REQUEST_SOURCE_KINDS_ALL));
                        if (!SUCCEEDED(hr))
                        {
                            LOG_ERR_S("AddWebResourceRequestedFilterWithRequestSourceKinds() for "
                                      "the media host failed");
                            return hr;
                        }

                        hr = webView->add_WebResourceRequested(
                            Microsoft::WRL::Callback<ICoreWebView2WebResourceRequestedEventHandler>(
                                [env](ICoreWebView2* sender,
                                      ICoreWebView2WebResourceRequestedEventArgs* args) -> HRESULT
                                {
                                    return webResourceRequestedHandler(env, sender, args);
                                }).Get(), &token);

                        if (!SUCCEEDED(hr))
                        {
                            LOG_ERR_S("add_WebResourceRequested() failed");
                            return hr;
                        }

                        // Communication between host and web content
                        // Set an event handler for the host to return received message back to the web content
                        webView->add_WebMessageReceived(
                            Microsoft::WRL::Callback<
                                ICoreWebView2WebMessageReceivedEventHandler>(
                                [tabId](
                                    ICoreWebView2* /*webView*/,
                                    ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT
                                {
                                    DocumentTab* tab = findTab(tabId);
                                    if (!tab)
                                        return S_OK;

                                    wil::unique_cotaskmem_string message;
                                    args->TryGetWebMessageAsString(&message);
                                    processMessage(*tab, message);
                                    return S_OK;
                                })
                                .Get(),
                            &token);

                        webView->add_ContainsFullScreenElementChanged(
                            Microsoft::WRL::Callback<ICoreWebView2ContainsFullScreenElementChangedEventHandler>(
                                [tabId](ICoreWebView2* sender, IUnknown* /*args*/) -> HRESULT
                                {
                                    DocumentTab* tab = findTab(tabId);
                                    WindowState* window = tab ? findWindow(tab->hWnd) : nullptr;
                                    if (!window)
                                        return S_OK;

                                    BOOL containsFullscreenElement;
                                    sender->get_ContainsFullScreenElement(&containsFullscreenElement);
                                    if (containsFullscreenElement)
                                    {
                                        HMONITOR monitor = MonitorFromWindow(tab->hWnd, MONITOR_DEFAULTTONEAREST);
                                        enter_full_screen(*window, monitor, true);
                                    }
                                    else
                                        leave_full_screen(*window);
                                    return S_OK;
                                })
                                .Get(),
                            nullptr);

                        // New windows appear to need to reuse the original env of the parent, a good explanation
                        // of use at: https://github.com/MicrosoftEdge/WebView2Feedback/discussions/4501#discussioncomment-9215801
                        webView->add_NewWindowRequested(
                            Microsoft::WRL::Callback<ICoreWebView2NewWindowRequestedEventHandler>(
                                [env, tabId](ICoreWebView2* /*sender*/, ICoreWebView2NewWindowRequestedEventArgs* args)
                                {
                                    DocumentTab* data = findTab(tabId);
                                    if (!data)
                                        return S_OK;

                                    wil::com_ptr<ICoreWebView2Deferral> deferral;
                                    args->GetDeferral(&deferral);

                                    HMONITOR hMonitor = MonitorFromWindow(data->hWnd, MONITOR_DEFAULTTONEAREST);
                                    MONITORINFO monitorInfo{};
                                    monitorInfo.cbSize = sizeof(monitorInfo);
                                    GetMonitorInfo(hMonitor, &monitorInfo);
                                    const RECT& area = monitorInfo.rcWork;
                                    int areaWidth = area.right - area.left;
                                    int areaHeight = area.bottom - area.top;
                                    int width = areaWidth * 17 / 20;
                                    int height = areaHeight * 17 / 20;
                                    int x = area.left + (areaWidth - width) / 2;
                                    int y = area.top + (areaHeight - height) / 2;

                                    // The presenter console is a window of its own rather than a
                                    // tab: it plays full screen on the monitor the presentation
                                    // does not use.
                                    data->hConsoleWnd = CreateWindowW(windowClass,
                                            Util::string_to_wide_string(APP_NAME).c_str(),
                                            WS_OVERLAPPEDWINDOW,
                                            x, y, width, height,
                                            NULL, NULL, appInstance, NULL);

                                    WindowState& consoleWindow = windows[data->hConsoleWnd];
                                    consoleWindow.hWnd = data->hConsoleWnd;

                                    DocumentTab& consoleTab = createTab(consoleWindow, {},
                                                                        DocumentMode::EDIT);
                                    consoleTab.isConsole = true;
                                    consoleTab.presentingTabId = tabId;
                                    consoleWindow.activeTabId = consoleTab.tabId;
                                    const int consoleTabId = consoleTab.tabId;

                                    ShowWindow(data->hConsoleWnd, appShowMode);

                                    env->CreateCoreWebView2Controller(
                                        data->hConsoleWnd,
                                        Microsoft::WRL::Callback<
                                            ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                                            [consoleTabId, tabId, args, deferral](HRESULT /*result*/, ICoreWebView2Controller* controller) -> HRESULT
                                            {
                                                DocumentTab* consoleData = findTab(consoleTabId);
                                                DocumentTab* presenting = findTab(tabId);
                                                if (!controller || !consoleData || !presenting)
                                                    return E_FAIL;

                                                ICoreWebView2* webView;
                                                controller->get_CoreWebView2(&webView);
                                                consoleData->webView = wil::com_ptr<ICoreWebView2>(webView);

                                                webView->add_WindowCloseRequested(
                                                    Microsoft::WRL::Callback<ICoreWebView2WindowCloseRequestedEventHandler>(
                                                        [consoleTabId](ICoreWebView2* /*sender*/, IUnknown* /*args*/)
                                                        {
                                                            DocumentTab* consoleData = findTab(consoleTabId);
                                                            if (consoleData)
                                                                PostMessageW(consoleData->hWnd, WM_CLOSE, 0, 0);
                                                            return S_OK;
                                                        })
                                                        .Get(),
                                                    nullptr);

                                                controller->put_IsVisible(TRUE);

                                                consoleData->webViewController = controller;

                                                // Resize WebView to fit the bounds of the parent window
                                                RECT bounds;
                                                GetClientRect(consoleData->hWnd, &bounds);
                                                controller->put_Bounds(bounds);

                                                args->put_NewWindow(consoleData->webView.get());
                                                args->put_Handled(TRUE);
                                                deferral->Complete();

                                                arrangePresentationWindows(*presenting);

                                                return S_OK;
                                            })
                                            .Get());

                                    return S_OK;
                                })
                                .Get(),
                            nullptr);

                        webView->Navigate(
                            Util::string_to_wide_string(documentPageUrl(*data)).c_str());

                        return S_OK;
                    })
                    .Get());
        });
}

// Set up a top-level window of the app's own class, ready to take documents.
static WindowState& createAppWindow(const std::wstring& title, DWORD style, int x, int y,
                                    int width, int height)
{
    const HWND hWnd = CreateWindowW(windowClass, title.c_str(), style, x, y, width, height,
                                    NULL, NULL, appInstance, NULL);

    WindowState& window = windows[hWnd];
    window.hWnd = hWnd;

    ShowWindow(hWnd, appShowMode);
    UpdateWindow(hWnd);

    AddClipboardFormatListener(hWnd);

    return window;
}

// Set size of document window to be 90% of monitor width and height.
//
// FIXME: Should we actually, at least for text documents, ideally peek into the document and
// check what its page size is, and in the common case of a portrait orientation text document,
// make the document window also (if the monitor is large enough) higher than wider? On small
// monitors (1280x768 or less?) we should probably default to making the document window
// full-screen?
//
// FIXME: My initial assumption that the COOL window would open up on the monitor where the
// file section dialog was is incorrect.
static void defaultWindowSize(int& width, int& height)
{
    MONITORINFO monitorInfo;
    monitorInfo.cbSize = sizeof(monitorInfo);
    if (GetMonitorInfoW(primaryMonitor, &monitorInfo))
    {
        width = 0.9 * (monitorInfo.rcWork.right - monitorInfo.rcWork.left);
        height = 0.9 * (monitorInfo.rcWork.bottom - monitorInfo.rcWork.top);
    }
    else
    {
        width = 1200;
        height = 900;
    }
}

// A new window that shows documents as tabs. It goes once its last tab closes. Given a point of the
// screen, the window comes up with that point on its title bar, and inside the work area of the
// monitor the point is on.
static WindowState& createTabbedWindow(const POINT* titleBarPoint = nullptr)
{
    int width, height;
    defaultWindowSize(width, height);

    int x = CW_USEDEFAULT, y = CW_USEDEFAULT;
    if (titleBarPoint)
    {
        x = titleBarPoint->x - width / 2;
        y = titleBarPoint->y - GetSystemMetrics(SM_CYSIZEFRAME) -
            GetSystemMetrics(SM_CXPADDEDBORDER) - GetSystemMetrics(SM_CYCAPTION) / 2;

        // The default size is taken from the primary monitor, which can be larger than this one.
        MONITORINFO monitorInfo;
        monitorInfo.cbSize = sizeof(monitorInfo);
        if (GetMonitorInfoW(MonitorFromPoint(*titleBarPoint, MONITOR_DEFAULTTONEAREST),
                            &monitorInfo))
        {
            const RECT& work = monitorInfo.rcWork;
            width = std::min(width, static_cast<int>(work.right - work.left));
            height = std::min(height, static_cast<int>(work.bottom - work.top));
            x = std::clamp(x, static_cast<int>(work.left), static_cast<int>(work.right) - width);
            y = std::clamp(y, static_cast<int>(work.top), static_cast<int>(work.bottom) - height);
        }
    }

    WindowState& window = createAppWindow(Util::string_to_wide_string(APP_NAME),
                                          WS_OVERLAPPEDWINDOW, x, y, width, height);
    window.isTabbed = true;
    tabbedWindow = window.hWnd;

    // In a language written from right to left the window is mirrored, as the tab strip is, so the
    // strip starts at the right and the caption buttons are at the left. The web views in it are
    // not mirrored, as their pages lay themselves out from the dir parameter.
    if (LangUtil::isRtlLanguage(uiLanguage))
        SetWindowLongW(window.hWnd, GWL_EXSTYLE,
                       GetWindowLongW(window.hWnd, GWL_EXSTYLE) | WS_EX_LAYOUTRTL |
                           WS_EX_NOINHERITLAYOUT);

    // The window was created before it was known to be tabbed, so its frame and the colour of its
    // title bar are computed again.
    applyTitleBarTheme(window.hWnd);

    createTabStrip(window);

    return window;
}

// The tabbed window that a newly opened document goes to, made with the first document.
static WindowState& getOrCreateTabbedWindow()
{
    WindowState* existing = findWindow(tabbedWindow);
    // A presentation keeps its window to itself.
    if (existing && !existing->isFullScreen)
        return *existing;

    return createTabbedWindow();
}

// Take a document out of its window, and show it in another tabbed window, at the position
// insertAt in the tab order of that window, or at the end when insertAt is -1. The WebView2 moves
// with it, so the document stays loaded as it is. The window it leaves goes if it has no other
// document.
static void moveTabToWindow(int tabId, WindowState& target, int insertAt)
{
    // A starter backstage tab stays in its window.
    DocumentTab* tab = findTab(tabId);
    WindowState* source = tab ? findWindow(tab->hWnd) : nullptr;
    if (!source || source == &target || !source->isTabbed || !target.isTabbed ||
        target.isFullScreen || tab->mode == DocumentMode::STARTER)
        return;

    removeTabFromWindow(*source, tabId);

    tab->hWnd = target.hWnd;
    const int count = static_cast<int>(target.tabIds.size());
    target.tabIds.insert(target.tabIds.begin() +
                             (insertAt < 0 || insertAt > count ? count : insertAt),
                         tabId);
    updateRestartRegistration();
    if (tab->webViewController)
    {
        tab->webViewController->put_ParentWindow(target.hWnd);
        tab->webViewController->put_Bounds(documentArea(target));
    }

    activateTab(target, tabId);
    SetForegroundWindow(target.hWnd);

    // The WebView2 has a new parent by now, so it lives on when the window it left goes.
    if (source->tabIds.empty())
        DestroyWindow(source->hWnd);
}

// Take a document out of its window, and show it in a new tabbed window of its own, with the title
// bar at the drop point when there is one.
static void moveTabToNewWindow(HWND hWnd, int tabId, const POINT* dropPoint)
{
    WindowState* source = findWindow(hWnd);
    DocumentTab* tab = findTab(tabId);
    if (!source || !tab || tab->hWnd != hWnd || source->tabIds.size() < 2 ||
        tab->mode == DocumentMode::STARTER)
        return;

    moveTabToWindow(tabId, createTabbedWindow(dropPoint), -1);
}

// Find out whether the document is already open, and return its tab if it is.
static DocumentTab* findOpenDocumentTab(const std::string& uri)
{
    if (uri.empty())
        return nullptr;

    const std::string path = fileUriToWindowsPath(uri);
    for (auto& i : documentTabs)
    {
        if (!i.second.firstViewTabId && fileUriToWindowsPath(i.second.filenameAndUri.uri) == path)
            return &i.second;
    }
    return nullptr;
}

// Open a document or the starter backstage, in the given tabbed window, or when none is given, in
// the one that new documents go to.
static void openCOOLWindow(const FilenameAndUri& filenameAndUri, DocumentMode mode,
                           WindowState* tabbedTarget)
{
    // Don't open an already open document in a new tab, switch to its tab instead.
    if (mode == DocumentMode::EDIT)
    {
        if (DocumentTab* openTab = findOpenDocumentTab(filenameAndUri.uri))
        {
            if (WindowState* openWindow = findWindow(openTab->hWnd))
            {
                if (openWindow->isFullScreen && openWindow->activeTabId != openTab->tabId)
                    moveTabToNewWindow(openWindow->hWnd, openTab->tabId);
                else
                {
                    bringToFront(openWindow->hWnd);
                    activateTab(*openWindow, openTab->tabId);
                }
            }
            // Go on with the rest when several documents are opened at once.
            load_next_document();
            return;
        }
    }

    // A file in the drafts folder is a draft, whatever asked for it. One that the app did not make
    // just now is from an earlier run, and can hold work.
    const bool isNewDraft = mode == DocumentMode::NEW;
    if (mode == DocumentMode::EDIT && filenameAndUri.uri.starts_with("file:") &&
        drafts::contains(fileUriToWindowsPath(filenameAndUri.uri)))
        mode = DocumentMode::NEW;

    WindowState* window = tabbedTarget ? tabbedTarget : &getOrCreateTabbedWindow();
    // The document the user just asked for comes to the front.
    bringToFront(window->hWnd);

    DocumentTab& tab = createTab(*window, filenameAndUri, mode);
    if (mode != DocumentMode::STARTER)
    {
        tab.fakeClientFd = fakeSocketSocket();
        tab.appDocId = generate_new_app_doc_id();
    }
    if (mode == DocumentMode::NEW)
    {
        tab.draftMayHoldWork = !isNewDraft;
        // The name can be that of a draft discarded earlier, and the next start must not delete
        // this one.
        drafts::unmarkForDeletion(fileUriToWindowsPath(filenameAndUri.uri));
    }
    // A recovered document without an original loads from its copy, which is no file of the user.
    const std::optional<RecoveredDocuments::Document> recovered =
        recoveredDocument(filenameAndUri.uri);
    const bool isRecoveredCopy = recovered && recovered->originalUri.empty();
    // A draft is in the list of recent files only once it is saved to a file of the user.
    if (mode != DocumentMode::STARTER && mode != DocumentMode::NEW && !isRecoveredCopy)
        recentFiles.add(filenameAndUri.uri);

    activateTab(*window, tab.tabId);
    createDocumentView(tab.tabId);
}

// Open one more view of the document in a window of its own, as one more user would have it. For
// the debug tools.
static void openSecondaryView(DocumentTab& first)
{
    // A remote document is driven by the page's own collab connection, which another page would
    // not share.
    if (first.firstViewTabId || first.isConsole || first.editorFrame || first.appDocId == 0 ||
        (first.mode != DocumentMode::EDIT && first.mode != DocumentMode::NEW))
    {
        LOG_WRN("No secondary view for appDocId " << first.appDocId);
        return;
    }

    // Newly opened documents keep going to the window they went to before.
    const HWND documentWindow = tabbedWindow;
    WindowState& window = createTabbedWindow();
    window.holdsSecondaryView = true;
    tabbedWindow = documentWindow;

    // The same file and appDocId reach the document broker that is already open. It adds a
    // session for this view, as for one more user.
    DocumentTab& secondary = createTab(window, first.filenameAndUri, DocumentMode::EDIT);
    secondary.fakeClientFd = fakeSocketSocket();
    secondary.appDocId = first.appDocId;
    secondary.firstViewTabId = first.tabId;
    secondary.viewNumber = first.nextViewNumber++;
    first.secondaryViewTabIds.push_back(secondary.tabId);
    LOG_INF("Opening a secondary view of appDocId " << secondary.appDocId << " in tab "
                                                    << secondary.tabId);

    activateTab(window, secondary.tabId);
    createDocumentView(secondary.tabId);
}

// A window has at most one starter backstage tab. Asking for another selects the one that is open.
static void openStarterTab(WindowState& window)
{
    for (int tabId : window.tabIds)
    {
        const DocumentTab* tab = findTab(tabId);
        if (tab && tab->mode == DocumentMode::STARTER)
        {
            activateTab(window, tabId);
            return;
        }
    }

    openCOOLWindow({}, DocumentMode::STARTER, &window);
}

static void openStarterWindow() { openStarterTab(createTabbedWindow()); }

/// 2 MiB. The form an integrator posts for a document is about 5 KB.
constexpr size_t MAX_FORM_BYTES = 2 * 1024 * 1024;
constexpr ULONG FORM_CHUNK_BYTES = 4096;

// The injected script puts this path in front of the relative paths in CODA's page, so
// "global.js" becomes "/coollocal/bundled/global.js" on the COOL server's origin. CODA answers the
// requests under this path with the local files.
constexpr std::string_view COOLLOCAL_BUNDLED_PATH = "/coollocal/bundled/";

static std::wstring bundledContentType(const std::string& name)
{
    // The kinds of file in CODA's browser folder. The Windows registry often has
    // no content type for .js, and a script without one does not run.
    static const std::map<std::string, std::wstring> contentTypes = {
        { "html", L"text/html; charset=utf-8" },
        { "css", L"text/css" },
        { "js", L"text/javascript" },
        { "json", L"application/json" },
        { "svg", L"image/svg+xml" },
        { "png", L"image/png" },
        { "gif", L"image/gif" },
        { "ttf", L"font/ttf" },
    };

    const auto known = contentTypes.find(Poco::Path(name).getExtension());
    if (known == contentTypes.end())
        return L"application/octet-stream";
    return known->second;
}

// A web address (http or https) with a host, which Poco::URI can parse.
static bool isValidURI(const std::string& address)
{
    try
    {
        const Poco::URI uri(address);
        return (uri.getScheme() == "https" || uri.getScheme() == "http") &&
               !uri.getHost().empty();
    }
    catch (const Poco::SyntaxException&)
    {
        return false;
    }
}

// The longest host name, 253 characters, and its terminating null.
constexpr int MAX_HOST_CHARS = 254;

// WebView2 reports a host with letters outside ASCII in its ASCII form, "xn--...".
static std::string asciiHostOf(const std::string& host)
{
    const auto isAsciiByte = [](unsigned char c) { return c < 0x80; };
    if (std::all_of(host.begin(), host.end(), isAsciiByte))
        return host;

    const std::wstring wideHost = Util::string_to_wide_string(host);
    wchar_t asciiHost[MAX_HOST_CHARS] = {};
    if (IdnToAscii(0, wideHost.c_str(), -1, asciiHost, MAX_HOST_CHARS) == 0)
    {
        LOG_WRN("A host name has no ASCII form: " << Util::win32ErrorName(GetLastError()));
        return host;
    }

    return Util::wide_string_to_string(asciiHost);
}

// The port is always written, so two addresses of one origin give the same text.
static std::string originOf(const Poco::URI& uri)
{
    // Poco::URI::getHost returns an IPv6 host without its brackets.
    std::string host = asciiHostOf(Util::toLower(uri.getHost()));

    if (host.find(':') != std::string::npos)
        host = '[' + host + ']';
    return uri.getScheme() + "://" + host + ':' + std::to_string(uri.getPort());
}

static std::string originOf(const wchar_t* address)
{
    // blob:https://site/id has the origin of https://site, as in a browser.
    // The Poco::URI overload gives it "blob://:0", which matches no site.
    constexpr std::string_view blobPrefix = "blob:";
    std::string url = Util::wide_string_to_string(address);
    if (url.starts_with(blobPrefix))
        url.erase(0, blobPrefix.size());

    try
    {
        return originOf(Poco::URI(url));
    }
    catch (const Poco::SyntaxException&)
    {
        return std::string();
    }
}

static std::string posterOf(ICoreWebView2WebResourceRequest* request)
{
    wil::com_ptr<ICoreWebView2HttpRequestHeaders> headers;
    wil::unique_cotaskmem_string poster;
    request->get_Headers(&headers);

    if (!headers || FAILED(headers->GetHeader(L"Origin", &poster)))
    {
        LOG_DBG("The form has no Origin header");
        return std::string();
    }

    if (std::wstring_view(poster.get()) == L"null")
    {
        LOG_DBG("The form's Origin header is null");
        return std::string();
    }

    return originOf(poster.get());
}

// The integrator opens a document by posting a form with the token and settings into the iframe
// that holds the editor. We save that form because we don't want the cool.html from the remote
// coolwsd to load. CODA's page gets the access token from the form, and the form is posted again
// where the frame falls back to the server's own editor.
static void keepEditorForm(DocumentTab& account, ICoreWebView2WebResourceRequest* request,
                           const std::string& url)
{
    wil::com_ptr<IStream> body;
    if (FAILED(request->get_Content(&body)) || !body)
    {
        LOG_WRN("No form was kept: the form posted into an editor frame has no body");
        return;
    }

    std::string form;
    char chunk[FORM_CHUNK_BYTES];
    while (form.size() <= MAX_FORM_BYTES)
    {
        ULONG read = 0;
        const HRESULT readResult = body->Read(chunk, sizeof(chunk), &read);
        if (FAILED(readResult) || read == 0)
            break;
        form.append(chunk, read);
    }

    // The request reads the form from the start when it goes on to coolwsd.
    const LARGE_INTEGER start{};
    body->Seek(start, STREAM_SEEK_SET, nullptr);

    if (form.size() > MAX_FORM_BYTES)
    {
        LOG_WRN("No form was kept: the form posted into an editor frame is at least "
                << form.size() << " bytes, over the limit of " << MAX_FORM_BYTES << " bytes");
        return;
    }

    account.editorForm = std::move(form);
    account.editorFormUrl = url;
    account.isEditorFormPosterKnown = !posterOf(request).empty();
    LOG_DBG("Kept the " << account.editorForm.size() << "-byte form posted into an editor frame");
}

// The path of a file in CODA's browser folder, or an empty string when the segments lead out of it.
// TODO: Qt and macOS check their bundled files by the same rules. Move this to common/.
static std::string bundledFilePath(const std::vector<std::string>& segments)
{
    if (segments.empty())
        return std::string();

    std::string path = app_installation_path + "..\\cool";
    for (const std::string& segment : segments)
    {
        const bool isHidden = segment.starts_with('.');
        const bool hasSeparator = segment.find_first_of("\\:") != std::string::npos;
        if (segment.empty() || isHidden || hasSeparator)
            return std::string();

        path += '\\' + segment;
    }

    return path;
}

// "/coollocal/bundled/global.js" gets global.js from CODA's browser folder.
static void serveBundledFile(const DocumentTab& account,
                             ICoreWebView2WebResourceRequestedEventArgs* args, const Poco::URI& uri)
{
    if (!account.editorOrigins.contains(originOf(uri)))
    {
        LOG_DBG("A request for a bundled file goes on unanswered: no editor form was posted to "
                "its origin");
        return;
    }

    // The path starts with the segments of COOLLOCAL_BUNDLED_PATH, "coollocal" and "bundled".
    std::vector<std::string> segments;
    uri.getPathSegments(segments);
    segments.erase(segments.begin(), segments.begin() + 2);

    const std::string path = bundledFilePath(segments);
    if (path.empty())
    {
        LOG_WRN("A request for a bundled file was refused: it leads out of the folder");
        respondWithoutBody(webViewEnvironment.get(), args, 404, L"Not Found", L"");
        return;
    }

    wil::com_ptr<IStream> file;
    HRESULT hr = SHCreateStreamOnFileEx(Util::string_to_wide_string(path).c_str(),
                                        STGM_READ | STGM_SHARE_DENY_NONE, FILE_ATTRIBUTE_NORMAL,
                                        FALSE, nullptr, &file);
    if (FAILED(hr))
    {
        const std::string name = uri.getPath().substr(COOLLOCAL_BUNDLED_PATH.size());
        LOG_DBG("'" << name << "' was not found in CODA's bundled folder");
        respondWithoutBody(webViewEnvironment.get(), args, 404, L"Not Found", L"");
        return;
    }

    // no-store keeps the files out of the memory cache, which WebResourceRequested never sees.
    const std::wstring headers = L"Content-Type: " + bundledContentType(segments.back()) +
                                 L"\r\nCache-Control: no-store\r\n";
    wil::com_ptr<ICoreWebView2WebResourceResponse> response;
    hr = webViewEnvironment->CreateWebResourceResponse(file.get(), 200, L"OK", headers.c_str(),
                                                       &response);
    if (FAILED(hr))
    {
        LOG_ERR("CreateWebResourceResponse() failed");
        return;
    }

    args->put_Response(response.get());
}

// We keep an editor form only while the window shows the account address the
// user entered in the backstage view, and only when a page on that address
// posted it. When the browser does not say who posted it, we check that the
// frame it goes into is a fresh one: see putCodaPageIn.
static bool isPostedByIntegrator(const DocumentTab& account,
                                 ICoreWebView2WebResourceRequest* request)
{
    wil::unique_cotaskmem_string mainAddress;
    account.webView->get_Source(&mainAddress);
    if (originOf(mainAddress.get()) != account.accountOrigin)
    {
        LOG_WRN("No form was kept: the account window does not show the integrator's page");
        return false;
    }

    const std::string poster = posterOf(request);
    if (!poster.empty() && poster != account.accountOrigin)
    {
        LOG_WRN("No form was kept: a page other than the integrator's posted it");
        return false;
    }

    return true;
}

// WebView2 calls this for every request that matches one of the account window's filters.
static void handleAccountRequest(int accountTabId, ICoreWebView2WebResourceRequestedEventArgs* args)
{
    DocumentTab* account = findTab(accountTabId);
    if (!account)
    {
        LOG_DBG("A request of a closed account window goes on as it is");
        return;
    }

    wil::com_ptr<ICoreWebView2WebResourceRequest> request;
    wil::unique_cotaskmem_string address;
    wil::unique_cotaskmem_string method;
    COREWEBVIEW2_WEB_RESOURCE_CONTEXT context;
    args->get_Request(&request);
    request->get_Uri(&address);
    request->get_Method(&method);
    args->get_ResourceContext(&context);

    const std::string url = Util::wide_string_to_string(address.get());
    const Poco::URI uri(url);
    const bool isPost = std::wstring_view(method.get()) == L"POST";
    const bool isGet = std::wstring_view(method.get()) == L"GET";
    const bool isDocument = context == COREWEBVIEW2_WEB_RESOURCE_CONTEXT_DOCUMENT;
    const bool isEditorPage = uri.getPath().ends_with("/cool.html");
    const bool isBundledFile = uri.getPath().starts_with(COOLLOCAL_BUNDLED_PATH);

    if (isDocument && isEditorPage && isPost)
    {
        if (uri.getFragment() == EditorFrameScripts::serverEditorFragment) {
            return;
        }

        if (!isPostedByIntegrator(*account, request.get()))
            return;

        keepEditorForm(*account, request.get(), url);
    }
    else if (isBundledFile && isGet)
    {
        serveBundledFile(*account, args, uri);
    }
}

static UINT32 frameIdOf(ICoreWebView2Frame* frame)
{
    // Only the newer ICoreWebView2Frame5 interface of a frame has its id.
    const auto frameWithId = wil::try_com_query<ICoreWebView2Frame5>(frame);
    if (!frameWithId)
        return 0;

    UINT32 id = 0;
    frameWithId->get_FrameId(&id);
    return id;
}

static bool isEditorFrame(const DocumentTab& account, ICoreWebView2Frame* frame)
{
    if (!account.editorFrame)
        return false;

    const UINT32 id = frameIdOf(frame);
    return id != 0 && id == frameIdOf(account.editorFrame.get());
}

// What CODA's editor page may ask native code for. A refused call still gets an
// empty reply, because the page code that made it waits for one.
static bool isAllowedFromEditorPage(const DocumentTab& account, const std::wstring& message)
{
    const std::string text = Util::wide_string_to_string(message);
    if (text.starts_with("ERR ") || text.starts_with("DBG "))
        return true;

    if (text.starts_with("MSG "))
        return EditorFrameMessages::isAllowed(text.substr(4));

    // "CALL <id> <name> <arguments>", with single spaces before the name (as processMessage takes
    // the name from its position in the message):
    const StringVector tokens = StringVector::tokenize(text);
    const bool isCall = tokens.size() > 2 && tokens.equals(0, "CALL")
        && text.starts_with("CALL " + tokens[1] + ' ' + tokens[2]);
    if (!isCall)
    {
        LOG_WRN("A message from the editor frame was refused: it is not MSG, CALL, ERR or DBG: "
                << text);
        return false;
    }

    if (EditorFrameMessages::isAllowedCall(tokens[2]))
        return true;

    const int id = std::atoi(tokens[1].c_str());
    postReplyToCall(account.hWnd, account.tabId, id, std::string());
    return false;
}

// Ctrl+V, Ctrl+Shift+V or Shift+Insert, which the user pressed in an account window, lets the
// pastes into the editor frame's document read the clipboard for a short time (page script cannot
// send a key press that reaches native code):
static void allowPasteOnPasteKey(
    int accountTabId, ICoreWebView2AcceleratorKeyPressedEventArgs * args)
{
    COREWEBVIEW2_KEY_EVENT_KIND kind;
    UINT key;
    if (FAILED(args->get_KeyEventKind(&kind)) || FAILED(args->get_VirtualKey(&key))) {
        return;
    }
    bool const isControl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    bool const isShift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    bool const isAlt = (GetKeyState(VK_MENU) & 0x8000) != 0;
    bool const isPasteKey = kind == COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN && !isAlt
        && ((key == 'V' && isControl) || (key == VK_INSERT && isShift && !isControl));
    if (!isPasteKey) {
        return;
    }
    DocumentTab const * const account = findTab(accountTabId);
    if (account == nullptr) {
        return;
    }
    if (COKitDocument * const document = DocumentData::loadedKitDocument(account->appDocId)) {
        document->allowPlatformPaste();
    }
}

static void handleEditorFrameMessage(int accountTabId, ICoreWebView2Frame* sender,
                                     ICoreWebView2WebMessageReceivedEventArgs* args)
{
    DocumentTab* account = findTab(accountTabId);
    if (!account)
    {
        LOG_DBG("A message from an editor frame arrived after its account window closed");
        return;
    }

    if (!isEditorFrame(*account, sender))
    {
        LOG_WRN("A message was refused: it came from a frame without CODA's editor page");
        return;
    }

    wil::unique_cotaskmem_string source;
    args->get_Source(&source);
    const Poco::URI sourceUri(Util::wide_string_to_string(source.get()));
    if (!account->editorOrigins.contains(originOf(sourceUri)))
    {
        LOG_WRN("A message from the editor frame was refused: its page is not on a COOL server");
        return;
    }

    wil::unique_cotaskmem_string message;
    if (FAILED(args->TryGetWebMessageAsString(&message)))
    {
        LOG_WRN("A message from the editor frame was refused: it is not text");
        return;
    }

    if (!isAllowedFromEditorPage(*account, message.get()))
        return;

    account->editorFrameOrigin = originOf(sourceUri);
    processMessage(*account, message);
}

// Says at the top of the account window why its editor frame shows the server's own editor:
static void showServerEditorNotice(
    DocumentTab & account, std::string const & editorUrl, std::string const & reason)
{
    std::string const origin = originOf(Poco::URI(editorUrl));
    if (Desktop::isServerEditorNoticeHidden(reason, origin)) {
        return;
    }
    auto const dontShowAgain = [reason, origin] {
        Desktop::hideServerEditorNotice(reason, origin);
    };
    std::wstring text;
    if (reason == EditorFrameScripts::disabledReason) {
        text = translate(
            "QObject",
            "%1 does not allow editing in %2, so the document is open in the server's own editor. "
            "To edit documents from %1 in %2, ask the server's administrator to allow that "
            "(client_document_loading.enable in coolwsd.xml).");
    } else if (reason == EditorFrameScripts::outdatedReason) {
        text = translate(
            "QObject",
            "This version of %2 is too old to edit documents from %1, so the document is open in "
            "the server's own editor. To edit documents from %1 in %2, update your copy of %2.");
    } else {
        text = translate(
            "QObject",
            "%1 runs a version of Collabora Office for Web that does not support editing in %2, "
            "so the document is open in the server's own editor.");
    }
    showNotice(
        account,
        fillPlaceholders(
            text,
            {Util::string_to_wide_string(Poco::URI(editorUrl).getHost()),
             Util::string_to_wide_string(APP_NAME)}),
        dontShowAgain);
}

static std::string browserOriginOf(const std::string& url);

// A modal box inside a WebView2 event lets WebView2 call back in, so the box shows later.
static void showReason(HWND hWnd, const std::wstring& title, const std::wstring& text)
{
    auto box = std::make_unique<ReasonBox>(ReasonBox{ title, text });
    const BOOL isPosted = PostMessageW(hWnd, CODA_WM_SHOWREASON, reinterpret_cast<WPARAM>(box.get()), 0);
    if (isPosted)
        box.release();
}

static void showDocumentRefused(int accountTabId, const std::wstring& reason)
{
    const DocumentTab* account = findTab(accountTabId);
    if (!account)
        return;

    const std::wstring title = translate("QObject", "Document not opened");
    const std::wstring notOpened = translate("QObject", "The document from %1 was not opened.");
    const std::wstring site = Util::string_to_wide_string(account->accountOrigin);
    showReason(account->hWnd, title, reason + L" " + fillPlaceholders(notOpened, { site }));
}

// Posts the integrator's form into the frame again, for the server's own editor:
static void postServerEditorForm(int accountTabId, ICoreWebView2Frame2 * frame,
                                 std::string const & formUrl, std::string const & form)
{
    Poco::JSON::Array arguments;
    arguments.add(formUrl);
    arguments.add(browserOriginOf(formUrl));
    arguments.add(form);
    std::ostringstream argumentsJson;
    arguments.stringify(argumentsJson);
    const std::string json = argumentsJson.str();
    const std::string list = json.substr(1, json.size() - 2);
    std::string const script
        = "(" + EditorFrameScripts::serverEditorFormScript + ")(" + list + ")";

    const auto sayRefused = [accountTabId](HRESULT result, LPCWSTR isPosted) {
        if (FAILED(result) || !isPosted)
        {
            LOG_WRN("The form was not posted: the script did not run in the frame");
            return S_OK;
        }

        if (std::wstring_view(isPosted) != L"false")
            return S_OK;

        LOG_WRN("The form was not posted: the frame is not on the editor's origin");
        showDocumentRefused(accountTabId, translate("QObject", "The editor frame went to another site before the server's editor could start."));
        return S_OK;
    };

    const auto handler = Microsoft::WRL::Callback<ICoreWebView2ExecuteScriptCompletedHandler>(sayRefused);
    frame->ExecuteScript(Util::string_to_wide_string(script).c_str(), handler.Get());
}

// The editor frame's page asks for the server's own editor, for one of the reasons in
// common/EditorFrameScripts.hpp:
static void useServerEditor(DocumentTab & account, std::string const & reason) {
    if (!EditorFrameScripts::isServerEditorReason(reason)) {
        LOG_WRN("The server's own editor was refused: an unknown reason");
        return;
    }
    if (!account.editorFrame) {
        LOG_WRN("The server's own editor was not shown: there is no editor frame");
        return;
    }
    // A document that the page switched to the server goes to the server's own editor without a
    // notice, and the next document from that server goes to CODA's page again:
    if (reason == EditorFrameScripts::switchReason) {
        LOG_INF(
            "The editor frame's page switched its document to the server, so the frame shows the "
            "server's own editor");
    } else {
        LOG_INF(
            "No client document loading (" << reason
            << "), so the editor frame shows the server's own editor");
        account.serverEditorReasons[originOf(Poco::URI(account.frameFormUrl))] = reason;
        showServerEditorNotice(account, account.frameFormUrl, reason);
    }
    closeSettingsWindow(account);
    postServerEditorForm(account.tabId, account.editorFrame.get(), account.frameFormUrl, account.frameForm);
}

// The origin as a browser writes it, without the scheme's default port.
static std::string browserOriginOf(const std::string& url)
{
    const std::string origin = originOf(Poco::URI(url));
    if (Uri::originPort(url) != -1)
        return origin;

    return origin.substr(0, origin.rfind(':'));
}

static void fillEditorFrame(int accountTabId, const wil::com_ptr<ICoreWebView2Frame2>& frame2,
                            const std::string& formUrl);

// address holds where the frame navigates now, and changes with each of its navigations.
static void putCodaPageIn(int accountTabId, ICoreWebView2Frame* frame,
                          const std::shared_ptr<std::string>& address, bool isFreshFrame)
{
    DocumentTab* account = findTab(accountTabId);
    if (!account)
    {
        LOG_DBG("A frame loaded after its account window closed");
        return;
    }

    if (account->editorForm.empty() || *address != account->editorFormUrl)
        return;

    // Only the page that made a frame can post into it while it is still blank. A page that goes
    // blank later keeps its own origin. Only the main frame's direct children are watched (see
    // FrameCreated), so a frame nested in another iframe never gets here.
    if (!account->isEditorFormPosterKnown && !isFreshFrame)
    {
        LOG_WRN("The form was not used: another site's page posted it");
        return;
    }

    wil::com_ptr<ICoreWebView2Frame2> frame2;
    if (FAILED(frame->QueryInterface(IID_PPV_ARGS(&frame2))))
    {
        LOG_ERR("The editor frame cannot run a script");
        return;
    }

    // A stopped navigation leaves the frame's earlier page, so the frame is filled only when its
    // page is on the form's origin. Page scripts cannot redefine location.origin.
    const std::string formUrl = account->editorFormUrl;
    const std::wstring browserOrigin = Util::string_to_wide_string(browserOriginOf(formUrl));
    const std::wstring formOrigin = L"\"" + browserOrigin + L"\"";
    const auto fillIfOnFormOrigin = [accountTabId, frame2, address, formUrl, formOrigin](
                                        HRESULT result, LPCWSTR origin) {
        if (*address != formUrl)
        {
            LOG_DBG("The form was not used: the frame navigated elsewhere meanwhile");
            return S_OK;
        }

        if (FAILED(result) || !origin)
        {
            LOG_WRN("The form was not used: the frame's origin could not be read");
            return S_OK;
        }

        if (formOrigin != origin)
        {
            LOG_WRN("The form was not used: the frame's page is not on the form's origin");
            showDocumentRefused(accountTabId, translate("QObject", "The editor frame loaded a page from another site."));
            return S_OK;
        }

        fillEditorFrame(accountTabId, frame2, formUrl);
        return S_OK;
    };

    const auto originCheck =
        Microsoft::WRL::Callback<ICoreWebView2ExecuteScriptCompletedHandler>(fillIfOnFormOrigin);
    frame2->ExecuteScript(L"location.origin", originCheck.Get());
}

static void fillEditorFrame(int accountTabId, const wil::com_ptr<ICoreWebView2Frame2>& frame2,
                            const std::string& formUrl)
{
    DocumentTab* account = findTab(accountTabId);
    if (!account)
    {
        LOG_DBG("The account window closed before its editor frame was filled");
        return;
    }

    if (account->editorFormUrl != formUrl)
    {
        LOG_DBG("The editor frame was not filled: another form came in meanwhile");
        return;
    }

    account->editorOrigins.insert(originOf(Poco::URI(account->editorFormUrl)));

    // A server without client document loading gets the form again, into its own editor (with the
    // notice shown only for its first document in the window):
    auto const reason
        = account->serverEditorReasons.find(originOf(Poco::URI(account->editorFormUrl)));
    if (reason != account->serverEditorReasons.end()) {
        LOG_INF(
            "The server allows no client document loading, so the form goes to the server's own "
            "editor");
        postServerEditorForm(accountTabId, frame2.get(), account->editorFormUrl, account->editorForm);
        return;
    }

    closeSettingsWindow(*account);
    account->engineSettings.clear();

    account->editorFrame = frame2;
    account->frameForm = account->editorForm;
    account->frameFormUrl = account->editorFormUrl;
    hideNotice(*account);

    Poco::JSON::Object::Ptr config = new Poco::JSON::Object();
    config->set("formUrl", account->editorFormUrl);
    config->set("formOrigin", browserOriginOf(account->editorFormUrl));
    config->set(
        "accessToken", EditorFrameForm::accessToken(account->editorFormUrl, account->editorForm));
    config->set(
        "accessTokenTtl",
        EditorFrameForm::accessTokenTtl(account->editorFormUrl, account->editorForm));
    config->set("base", std::string(COOLLOCAL_BUNDLED_PATH));
    config->set("page", "cool.html");
    // The reason for the server's own editor goes in a call whose reply nobody waits for.
    std::string const script = "(" + EditorFrameScripts::putCodaPageInScript + ")("
        + JsonUtil::jsonToString(config) + ", "
        + EditorFrameScripts::clientDocumentLoadingRefusalScript
        + ", (config, reason) =>"
          " window.chrome.webview.postMessage('CALL 0 serverEditor ' + reason))";

    frame2->ExecuteScript(Util::string_to_wide_string(script).c_str(), nullptr);
    LOG_DBG("Putting CODA's editor page into the editor frame");
}

// Engine output and replies go to editorFrame, so it is forgotten once the
// iframe loads another page or goes away.
static void forgetEditorFrame(int accountTabId, ICoreWebView2Frame* frame)
{
    DocumentTab* account = findTab(accountTabId);
    if (!account)
        return;
    if (!isEditorFrame(*account, frame))
        return;

    LOG_DBG("The editor frame left CODA's editor page");
    account->editorFrame = nullptr;
    SetWindowTextW(account->hWnd, windowTitleForTab(*account).c_str());
}

// WebView2 does not say which frame a request is for. So each frame reports where it navigates,
// and gets CODA's page once it has loaded the address the kept form was posted to.
static void watchAccountFrame(int accountTabId, ICoreWebView2Frame* created)
{
    wil::com_ptr<ICoreWebView2Frame2> frame;
    if (FAILED(created->QueryInterface(IID_PPV_ARGS(&frame))))
    {
        LOG_ERR("A frame of an account window has no navigation events");
        return;
    }

    auto address = std::make_shared<std::string>();
    auto isFreshFrame = std::make_shared<bool>(true);
    EventRegistrationToken token;
    frame->add_NavigationStarting(
        Microsoft::WRL::Callback<ICoreWebView2FrameNavigationStartingEventHandler>(
            [accountTabId, address](ICoreWebView2Frame* sender,
                                    ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT
            {
                wil::unique_cotaskmem_string uri;
                args->get_Uri(&uri);
                *address = Util::wide_string_to_string(uri.get());
                forgetEditorFrame(accountTabId, sender);
                return S_OK;
            })
            .Get(),
        &token);

    frame->add_NavigationCompleted(
        Microsoft::WRL::Callback<ICoreWebView2FrameNavigationCompletedEventHandler>(
            [accountTabId, address, isFreshFrame](
                ICoreWebView2Frame* sender, ICoreWebView2NavigationCompletedEventArgs*) -> HRESULT
            {
                putCodaPageIn(accountTabId, sender, address, *isFreshFrame);
                // A frame is fresh until it loads something other than about:blank.
                if (*address != "about:blank")
                    *isFreshFrame = false;
                return S_OK;
            })
            .Get(),
        &token);

    frame->add_Destroyed(
        Microsoft::WRL::Callback<ICoreWebView2FrameDestroyedEventHandler>(
            [accountTabId](ICoreWebView2Frame* sender, IUnknown*) -> HRESULT
            {
                forgetEditorFrame(accountTabId, sender);
                return S_OK;
            })
            .Get(),
        &token);

    frame->add_WebMessageReceived(
        Microsoft::WRL::Callback<ICoreWebView2FrameWebMessageReceivedEventHandler>(
            [accountTabId](ICoreWebView2Frame* sender,
                           ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT
            {
                handleEditorFrameMessage(accountTabId, sender, args);
                return S_OK;
            })
            .Get(),
        &token);
}

// Other schemes would start other apps, so only web and mail addresses go to the system.
static void openInSystemBrowser(HWND hWnd, const std::wstring& address, bool isClicked)
{
    const std::string utf8Address = Util::wide_string_to_string(address);
    const bool isWebAddress =
        Uri::isWebAddress(utf8Address) || Util::toLower(utf8Address).starts_with("mailto:");
    if (!isWebAddress)
    {
        LOG_WRN("A link from an account window was not opened: it is not a web address");

        // A page could otherwise raise boxes in a loop without a click.
        if (!isClicked)
            return;

        const std::wstring title = translate("QObject", "Address not opened");
        const std::wstring text = translate("QObject", "Only web addresses open in the browser. This one starts with \"%1:\".");
        const std::wstring scheme = address.substr(0, address.find(L':'));
        showReason(hWnd, title, fillPlaceholders(text, { scheme }));
        return;
    }

    ShellExecuteW(hWnd, nullptr, address.c_str(), nullptr, nullptr, SW_SHOW);
}

// The state of a sign-in window, kept in its GWLP_USERDATA.
struct SignInWindow
{
    int accountTabId = 0;
    wil::com_ptr<ICoreWebView2Controller> controller;
    // The sign-in reached the account's site, so a close of the window cancels nothing.
    bool isDone = false;
};

static SignInWindow* signInWindowOf(HWND hWnd)
{
    return reinterpret_cast<SignInWindow*>(GetWindowLongPtrW(hWnd, GWLP_USERDATA));
}

static void cancelSignIn(HWND hWnd, const SignInWindow& signIn)
{
    DocumentTab* account = findTab(signIn.accountTabId);
    if (!account)
    {
        LOG_DBG("The sign-in window closed after its account window");
        return;
    }

    // After a finished sign-in, the account window can already have another sign-in window.
    if (account->signInWnd == hWnd)
        account->signInWnd = nullptr;

    if (signIn.isDone)
        return;

    if (account->isSignedIn)
    {
        LOG_INF("A sign-in window was closed after a sign-in was done");
        return;
    }

    // Closing the account window would lose the document's unsaved edits.
    if (account->editorFrame)
    {
        LOG_INF("The sign-in was cancelled, and the open document stays");
        return;
    }

    LOG_INF("The sign-in was cancelled before the account opened");

    // The account window that opened this one stays open, so there is nothing to say.
    if (account->isOpenedByPage)
    {
        LOG_INF("Closing a new window whose sign-in was cancelled");
        PostMessageW(account->hWnd, WM_CLOSE, 0, 0);
        return;
    }

    const std::wstring cancelled = translate("QObject", "The sign-in to %1 was cancelled, so the account was not opened.");
    const std::wstring origin = Util::string_to_wide_string(account->accountOrigin);
    auto text = std::make_unique<std::wstring>(fillPlaceholders(cancelled, { origin }));
    const BOOL isPosted = PostMessageW(account->hWnd, CODA_WM_REFUSEREDIRECT, reinterpret_cast<WPARAM>(text.get()), 0);
    if (isPosted)
        text.release();
}

static LRESULT CALLBACK SignInWndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    SignInWindow* signIn = signInWindowOf(hWnd);
    switch (message)
    {
        case WM_SIZE:
            if (signIn && signIn->controller)
            {
                RECT bounds;
                GetClientRect(hWnd, &bounds);
                signIn->controller->put_Bounds(bounds);
            }
            break;

        case WM_SETFOCUS:
            if (signIn && signIn->controller)
                signIn->controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
            break;

        case WM_DPICHANGED:
        {
            const RECT* newRect = reinterpret_cast<const RECT*>(lParam);
            const int width = newRect->right - newRect->left;
            const int height = newRect->bottom - newRect->top;
            const UINT flags = SWP_NOZORDER | SWP_NOACTIVATE;
            SetWindowPos(hWnd, nullptr, newRect->left, newRect->top, width, height, flags);
            break;
        }

        case WM_DESTROY:
            if (!signIn)
                break;

            if (signIn->controller)
                signIn->controller->Close();
            cancelSignIn(hWnd, *signIn);
            break;

        case WM_NCDESTROY:
            SetWindowLongPtrW(hWnd, GWLP_USERDATA, 0);
            delete signIn;
            break;
    }

    return DefWindowProcW(hWnd, message, wParam, lParam);
}

static void keepSignInOnHttps(int accountTabId, ICoreWebView2NavigationStartingEventArgs* args)
{
    wil::unique_cotaskmem_string address;
    args->get_Uri(&address);

    const std::string lowerAddress = Util::toLower(Util::wide_string_to_string(address.get()));
    if (lowerAddress.starts_with("https://"))
        return;

    const DocumentTab* account = findTab(accountTabId);
    const bool isAccountOrigin = account && originOf(address.get()) == account->accountOrigin;
    if (isAccountOrigin)
        return;

    args->put_Cancel(TRUE);
    LOG_WRN("The sign-in window refused a page: it is neither https nor on the account's origin");
}

static void showSignInHost(HWND hWnd, ICoreWebView2* webView)
{
    wil::unique_cotaskmem_string address;
    webView->get_Source(&address);

    std::wstring host;
    try
    {
        const Poco::URI uri(Util::wide_string_to_string(address.get()));
        host = Util::string_to_wide_string(uri.getHost());
    }
    catch (const Poco::SyntaxException&)
    {
        LOG_DBG("The sign-in window's title has no host: the address does not parse");
    }

    const std::wstring title = fillPlaceholders(translate("QObject", "Sign in - %1"), { host });
    SetWindowTextW(hWnd, title.c_str());
}

// Once a page on the account's site has loaded, the profile that both windows share holds the
// cookies of the sign-in, and the account window loads that page.
static void finishSignIn(HWND hWnd, int accountTabId, ICoreWebView2* webView,
                         ICoreWebView2NavigationCompletedEventArgs* args)
{
    SignInWindow* signIn = signInWindowOf(hWnd);
    if (!signIn || signIn->isDone)
    {
        LOG_DBG("The sign-in window loaded a page after the sign-in was done");
        return;
    }

    DocumentTab* account = findTab(accountTabId);
    if (!account)
    {
        LOG_DBG("The sign-in window loaded a page after its account window closed");
        return;
    }

    wil::unique_cotaskmem_string address;
    webView->get_Source(&address);
    BOOL isSuccess = FALSE;
    args->get_IsSuccess(&isSuccess);

    const std::string origin = originOf(address.get());
    const bool isAccountSite = Uri::isWithinSite(account->accountOrigin, origin);
    if (!isSuccess || !isAccountSite)
        return;

    signIn->isDone = true;
    account->isSignedIn = true;
    account->signInWnd = nullptr;
    PostMessageW(hWnd, WM_CLOSE, 0, 0);

    // Loading would replace the page and the editor frame in it, with the document's unsaved edits.
    if (account->editorFrame)
    {
        LOG_INF("The sign-in is done, and the page with the open document stays");
        return;
    }

    account->accountOrigin = origin;
    LOG_INF("The sign-in is done, so the account window loads its page");
    account->webView->Navigate(address.get());
}

// Poco reads the host of "proxy:8080" as a scheme, so an address without one gets "http://".
static Poco::URI loginUriOf(const std::string& address)
{
    const bool hasScheme = address.find("://") != std::string::npos;
    return Poco::URI(hasScheme ? address : "http://" + address);
}

// Whether address is on a proxy that the user's settings name, as "proxy:8080" or
// "http=proxy:8080;https=proxy:8443". A proxy found by detection or a script is not listed there.
static bool isUserProxy(const wchar_t* address)
{
    if (!address)
        return false;

    WINHTTP_CURRENT_USER_IE_PROXY_CONFIG config = {};
    if (!WinHttpGetIEProxyConfigForCurrentUser(&config))
        return false;

    const auto freeConfig = wil::scope_exit([&] {
        GlobalFree(config.lpszProxy);
        GlobalFree(config.lpszProxyBypass);
        GlobalFree(config.lpszAutoConfigUrl);
    });

    if (!config.lpszProxy)
        return false;

    std::string host;
    int port = 0;
    try
    {
        const Poco::URI uri = loginUriOf(Util::wide_string_to_string(address));
        host = Util::toLower(uri.getHost());
        port = uri.getPort();
    }
    catch (const Poco::SyntaxException&)
    {
        return false;
    }

    const std::string list = Util::toLower(Util::wide_string_to_string(config.lpszProxy));
    const Poco::StringTokenizer entries(list, "; ", Poco::StringTokenizer::TOK_IGNORE_EMPTY);
    for (const std::string& entry : entries)
    {
        // An entry is "host:port", or "scheme=host:port" for one scheme.
        const std::size_t equals = entry.find('=');
        const bool isForOneScheme = equals != std::string::npos;
        const std::string proxyAddress = isForOneScheme ? entry.substr(equals + 1) : entry;
        try
        {
            const Poco::URI proxy = loginUriOf(proxyAddress);
            const bool isSameHost = proxy.getHost() == host;
            const bool isSamePort = proxy.getPort() == port;
            if (isSameHost && isSamePort)
                return true;
        }
        catch (const Poco::SyntaxException&)
        {
            LOG_DBG("A proxy in the user's settings does not parse");
        }
    }

    return false;
}

// The host that asks for a login.
static std::string loginHostOf(const std::string& address)
{
    try
    {
        return Util::toLower(loginUriOf(address).getHost());
    }
    catch (const Poco::SyntaxException&)
    {
        return {};
    }
}

// Returns false when the web view cannot refuse logins or downloads.
static bool setUpSignInView(HWND hWnd, int accountTabId, ICoreWebView2* webView)
{
    EventRegistrationToken token;
    webView->add_NavigationStarting(
        Microsoft::WRL::Callback<ICoreWebView2NavigationStartingEventHandler>(
            [accountTabId](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args)
                -> HRESULT
            {
                keepSignInOnHttps(accountTabId, args);
                return S_OK;
            })
            .Get(),
        &token);

    webView->add_SourceChanged(
        Microsoft::WRL::Callback<ICoreWebView2SourceChangedEventHandler>(
            [hWnd](ICoreWebView2* sender, ICoreWebView2SourceChangedEventArgs*) -> HRESULT
            {
                showSignInHost(hWnd, sender);
                return S_OK;
            })
            .Get(),
        &token);

    webView->add_NavigationCompleted(
        Microsoft::WRL::Callback<ICoreWebView2NavigationCompletedEventHandler>(
            [hWnd, accountTabId](ICoreWebView2* sender,
                                 ICoreWebView2NavigationCompletedEventArgs* args) -> HRESULT
            {
                finishSignIn(hWnd, accountTabId, sender, args);
                return S_OK;
            })
            .Get(),
        &token);

    // A target="_blank" link or a window.open call on the provider's pages, such as a help page,
    // opens in the system browser, as in the account window.
    webView->add_NewWindowRequested(
        Microsoft::WRL::Callback<ICoreWebView2NewWindowRequestedEventHandler>(
            [hWnd](ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* args) -> HRESULT
            {
                args->put_Handled(TRUE);

                BOOL isUserInitiated = FALSE;
                args->get_IsUserInitiated(&isUserInitiated);
                if (!isUserInitiated)
                {
                    LOG_WRN("The sign-in window refused a new window opened without a click");
                    return S_OK;
                }

                wil::unique_cotaskmem_string address;
                args->get_Uri(&address);
                LOG_INF("Opening a new window of the sign-in window in the system browser");
                // TODO: The sign-in window has no handler for a box, so a refused address
                // there only logs for now, as on the Mac.
                openInSystemBrowser(hWnd, address.get(), false);
                return S_OK;
            })
            .Get(),
        &token);

    webView->add_PermissionRequested(
        Microsoft::WRL::Callback<ICoreWebView2PermissionRequestedEventHandler>(
            [](ICoreWebView2*, ICoreWebView2PermissionRequestedEventArgs* args) -> HRESULT
            {
                args->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY);
                LOG_WRN("The sign-in window refused a permission");
                return S_OK;
            })
            .Get(),
        &token);

    const auto webView10 = wil::try_com_query<ICoreWebView2_10>(webView);
    if (!webView10)
    {
        LOG_ERR("The sign-in window's web view cannot refuse logins or downloads");
        return false;
    }

    webView10->add_BasicAuthenticationRequested(
        Microsoft::WRL::Callback<ICoreWebView2BasicAuthenticationRequestedEventHandler>(
            [](ICoreWebView2*, ICoreWebView2BasicAuthenticationRequestedEventArgs* args) -> HRESULT
            {
                // A proxy's login comes with the proxy's address. WebView2's prompt names it.
                wil::unique_cotaskmem_string address;
                args->get_Uri(&address);
                if (isUserProxy(address.get()))
                {
                    LOG_INF("A login of the user's proxy goes to WebView2's prompt");
                    return S_OK;
                }

                const std::string host = loginHostOf(Util::wide_string_to_string(address.get()));
                if (allowedLoginHosts.contains(host))
                {
                    LOG_INF("A login the user let through before goes to WebView2's prompt");
                    return S_OK;
                }

                args->put_Cancel(TRUE);
                LOG_WRN("The sign-in window refused a login");
                return S_OK;
            })
            .Get(),
        &token);

    webView10->add_DownloadStarting(
        Microsoft::WRL::Callback<ICoreWebView2DownloadStartingEventHandler>(
            [](ICoreWebView2*, ICoreWebView2DownloadStartingEventArgs* args) -> HRESULT
            {
                args->put_Cancel(TRUE);
                LOG_WRN("The sign-in window refused a download");
                return S_OK;
            })
            .Get(),
        &token);

    return true;
}

// The sign-in window shares the account window's profile, so the account window gets the cookies
// that the sign-in sets.
static void openSignInWindow(DocumentTab& account, const std::wstring& address)
{
    if (account.signInWnd)
    {
        LOG_INF("A sign-in window is open, raising it");
        SetForegroundWindow(account.signInWnd);
        return;
    }

    // The account window owns it, so the sign-in window stays above it and closes with it.
    HWND hWnd = CreateWindowExW(0, signInWindowClass, L"", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT,
                                CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, account.hWnd,
                                nullptr, appInstance, nullptr);
    if (!hWnd)
    {
        LOG_ERR("The sign-in window was not created");
        return;
    }

    const int accountTabId = account.tabId;
    SetWindowLongPtrW(hWnd, GWLP_USERDATA,
                      reinterpret_cast<LONG_PTR>(new SignInWindow{ accountTabId, nullptr, false }));
    account.signInWnd = hWnd;
    applyTitleBarTheme(hWnd);

    // A minimized account window sits at -32000, so the sign-in window
    // takes its restored place.
    WINDOWPLACEMENT placement{};
    placement.length = sizeof(placement);
    GetWindowPlacement(account.hWnd, &placement);
    placement.flags = 0;
    placement.showCmd = SW_SHOWNORMAL;
    SetWindowPlacement(hWnd, &placement);
    // The first call can move it to a monitor of another DPI, which resizes it.
    SetWindowPlacement(hWnd, &placement);
    LOG_INF("Opening a sign-in window");

    withWebView2Environment(
        [accountTabId, hWnd, address](ICoreWebView2Environment* env)
        {
            env->CreateCoreWebView2Controller(
                hWnd,
                Microsoft::WRL::Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                    [accountTabId, hWnd, address](HRESULT, ICoreWebView2Controller* controller) -> HRESULT
                    {
                        const DocumentTab* account = findTab(accountTabId);
                        const bool isOpen = account && account->signInWnd == hWnd;
                        if (!isOpen)
                        {
                            LOG_DBG("The sign-in window closed before its web view was made");
                            if (controller)
                                controller->Close();
                            return S_OK;
                        }

                        if (!controller)
                        {
                            LOG_ERR("The sign-in window got no web view, so it closes");
                            PostMessageW(hWnd, WM_CLOSE, 0, 0);
                            return E_FAIL;
                        }

                        signInWindowOf(hWnd)->controller = controller;
                        applyUIZoom(controller);

                        RECT bounds;
                        GetClientRect(hWnd, &bounds);
                        controller->put_Bounds(bounds);
                        controller->put_IsVisible(TRUE);
                        if (GetFocus() == hWnd)
                            controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);

                        wil::com_ptr<ICoreWebView2> webView;
                        controller->get_CoreWebView2(&webView);
                        if (!setUpSignInView(hWnd, accountTabId, webView.get()))
                        {
                            PostMessageW(hWnd, WM_CLOSE, 0, 0);
                            return E_FAIL;
                        }

                        webView->Navigate(address.c_str());
                        return S_OK;
                    })
                    .Get());
        });
}

// The settings page does not load global.js, so it gets the parts of it that it uses here.
constexpr const char* SETTINGS_BRIDGE_SCRIPT = R"JS(
(() => {
    window.ThisIsTheWindowsApp = true;
    window.postMobileMessage = (msg) => window.chrome.webview.postMessage('MSG ' + msg);
    window.postMobileError = (msg) => window.chrome.webview.postMessage('ERR ' + msg);
    window.postMobileDebug = (msg) => window.chrome.webview.postMessage('DBG ' + msg);

    let nextId = 1;
    const pending = new Map();
    window.chrome.webview.addEventListener('message', (event) => {
        const data = event.data;
        if (!data || typeof data.id !== 'number' || !pending.has(data.id))
            return;
        const resolve = pending.get(data.id);
        pending.delete(data.id);
        resolve(data.reply);
    });
    window.postMobileCall = (msg) => new Promise((resolve) => {
        const id = nextId++;
        pending.set(id, resolve);
        window.chrome.webview.postMessage('CALL ' + id + ' ' + msg);
    });
})();
)JS";

// The state of an Options window, kept in its GWLP_USERDATA.
struct SettingsWindow
{
    int accountTabId = 0;
    wil::com_ptr<ICoreWebView2Controller> controller;
    wil::com_ptr<ICoreWebView2> webView;
    // The settings page, as a tab with no document.
    DocumentTab page;
};

static SettingsWindow* settingsWindowOf(HWND hWnd)
{
    return reinterpret_cast<SettingsWindow*>(GetWindowLongPtrW(hWnd, GWLP_USERDATA));
}

static Poco::URI settingsPageUri()
{
    Poco::URI uri(app_installation_uri + "../cool/adminIntegratorSettings.html");
    uri.normalize();
    return uri;
}

static bool isSettingsPage(const wchar_t* address)
{
    try
    {
        Poco::URI uri(Util::wide_string_to_string(address));
        uri.normalize();
        const Poco::URI own = settingsPageUri();
        return uri.getScheme() == "file"
               && Util::toLower(uri.getHost()) == Util::toLower(own.getHost())
               && Util::toLower(uri.getPath()) == Util::toLower(own.getPath());
    }
    catch (const Poco::Exception&)
    {
        return false;
    }
}

// What the settings page may ask native code for. A refused call still gets an empty reply, because
// the page code that made it waits for one.
static bool isAllowedFromSettingsPage(HWND hWnd, const std::wstring& message)
{
    const std::string text = Util::wide_string_to_string(message);
    if (text.starts_with("ERR ") || text.starts_with("DBG "))
        return true;

    const StringVector tokens = StringVector::tokenize(text);
    // SETTINGSCLOSED may come alone. The other messages carry a value after one space.
    const bool isMessage = tokens.size() > 1 && tokens.equals(0, "MSG")
        && (tokens.equals(1, "SETTINGSCLOSED") || text.starts_with("MSG " + tokens[1] + ' '));
    if (isMessage && SettingsPageMessages::isAllowedMessage(tokens[1]))
        return true;

    const bool isCall = tokens.size() > 2 && tokens.equals(0, "CALL")
        && text.starts_with("CALL " + tokens[1] + ' ' + tokens[2]);
    if (isCall && SettingsPageMessages::isAllowedCall(tokens[2]))
        return true;

    LOG_WRN("The Options window refused a message: " << COOLProtocol::getAbbreviatedMessage(text));
    if (isCall)
        postReplyToCall(hWnd, 0, std::atoi(tokens[1].c_str()), std::string());
    return false;
}

static void handleSettingsMessage(HWND hWnd, ICoreWebView2WebMessageReceivedEventArgs* args)
{
    SettingsWindow* settings = settingsWindowOf(hWnd);
    if (!settings)
        return;

    wil::unique_cotaskmem_string source;
    args->get_Source(&source);
    if (!isSettingsPage(source.get()))
    {
        LOG_WRN("The Options window refused a message: it is not from the settings page");
        return;
    }

    wil::unique_cotaskmem_string message;
    if (FAILED(args->TryGetWebMessageAsString(&message)))
        return;

    const std::wstring text(message.get());
    if (!isAllowedFromSettingsPage(hWnd, text))
        return;

    const StringVector tokens = StringVector::tokenize(Util::wide_string_to_string(text));
    if (tokens.equals(0, "MSG") && tokens.equals(1, "SETTINGSCLOSED"))
    {
        // The page reports a change of the AI settings after "saved".
        const bool saved = tokens.equals(2, "saved");
        const bool aiConfigured = saved && tokens.equals(3, "aiconfigured");
        const bool aiKeyMissing = saved && tokens.equals(3, "aikeymissing");
        DocumentTab* account = findTab(settings->accountTabId);
        if (saved && account && account->editorFrame)
        {
            // The page gets the notice after the settings, so it acts on the server's reply.
            syncSettingsToPage(*account);
            const std::string aiChange =
                aiConfigured ? "aiconfigured" : aiKeyMissing ? "aikeymissing" : "";
            const std::string notice = "settingssaved: " + aiChange;
            send2JS(*account, notice.data(), notice.size());
        }

        // Posted, so the web view closes after this callback returns.
        PostMessageW(hWnd, WM_CLOSE, 0, 0);
        return;
    }

    processMessage(settings->page, message);
}

static LRESULT CALLBACK SettingsWndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    SettingsWindow* settings = settingsWindowOf(hWnd);
    switch (message)
    {
        case WM_SIZE:
            if (settings && settings->controller)
            {
                RECT bounds;
                GetClientRect(hWnd, &bounds);
                settings->controller->put_Bounds(bounds);
            }
            break;

        case WM_SETFOCUS:
            if (settings && settings->controller)
                settings->controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
            break;

        case WM_DPICHANGED:
        {
            const RECT* newRect = reinterpret_cast<const RECT*>(lParam);
            const int width = newRect->right - newRect->left;
            const int height = newRect->bottom - newRect->top;
            const UINT flags = SWP_NOZORDER | SWP_NOACTIVATE;
            SetWindowPos(hWnd, nullptr, newRect->left, newRect->top, width, height, flags);
            break;
        }

        case CODA_WM_POSTWEBMESSAGE:
            if (settings && settings->webView)
                settings->webView->PostWebMessageAsJson(
                    Util::string_to_wide_string(std::string((char*)wParam)).c_str());
            std::free((char*)wParam);
            return 0;

        case WM_CLOSE:
        {
            // Activate the account window first. The focus is in the web view, which is a window
            // of another process, so Windows does not give the activation back by itself.
            const HWND foreground = GetForegroundWindow();
            if (foreground == hWnd || IsChild(hWnd, foreground))
                SetForegroundWindow(GetWindow(hWnd, GW_OWNER));
            break;
        }

        case WM_DESTROY:
            if (!settings)
                break;

            if (settings->controller)
                settings->controller->Close();
            if (DocumentTab* account = findTab(settings->accountTabId);
                account && account->settingsWnd == hWnd)
                account->settingsWnd = nullptr;
            break;

        case WM_NCDESTROY:
            SetWindowLongPtrW(hWnd, GWLP_USERDATA, 0);
            delete settings;
            break;
    }

    return DefWindowProcW(hWnd, message, wParam, lParam);
}

static void setUpSettingsView(HWND hWnd, ICoreWebView2* webView)
{
    wil::com_ptr<ICoreWebView2Settings> settings;
    webView->get_Settings(&settings);
    settings->put_IsStatusBarEnabled(FALSE);

    EventRegistrationToken token;
    webView->add_WebMessageReceived(
        Microsoft::WRL::Callback<ICoreWebView2WebMessageReceivedEventHandler>(
            [hWnd](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT
            {
                handleSettingsMessage(hWnd, args);
                return S_OK;
            })
            .Get(),
        &token);

    // The window shows only the settings page. A link clicked on it opens in the system browser.
    webView->add_NavigationStarting(
        Microsoft::WRL::Callback<ICoreWebView2NavigationStartingEventHandler>(
            [hWnd](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT
            {
                wil::unique_cotaskmem_string address;
                args->get_Uri(&address);
                if (isSettingsPage(address.get()))
                    return S_OK;

                args->put_Cancel(TRUE);
                BOOL isUserInitiated = FALSE;
                args->get_IsUserInitiated(&isUserInitiated);
                if (!isUserInitiated)
                {
                    LOG_WRN("The Options window refused a navigation away from the settings page");
                    return S_OK;
                }

                openInSystemBrowser(hWnd, address.get(), false);
                return S_OK;
            })
            .Get(),
        &token);

    webView->add_NewWindowRequested(
        Microsoft::WRL::Callback<ICoreWebView2NewWindowRequestedEventHandler>(
            [hWnd](ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* args) -> HRESULT
            {
                args->put_Handled(TRUE);

                BOOL isUserInitiated = FALSE;
                args->get_IsUserInitiated(&isUserInitiated);
                if (!isUserInitiated)
                {
                    LOG_WRN("The Options window refused a new window opened without a click");
                    return S_OK;
                }

                wil::unique_cotaskmem_string address;
                args->get_Uri(&address);
                openInSystemBrowser(hWnd, address.get(), false);
                return S_OK;
            })
            .Get(),
        &token);

    webView->add_PermissionRequested(
        Microsoft::WRL::Callback<ICoreWebView2PermissionRequestedEventHandler>(
            [](ICoreWebView2*, ICoreWebView2PermissionRequestedEventArgs* args) -> HRESULT
            {
                args->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY);
                LOG_WRN("The Options window refused a permission");
                return S_OK;
            })
            .Get(),
        &token);
}

// The size of the inside of the Options window, in pixels at 96 DPI.
constexpr int SETTINGS_WINDOW_WIDTH = 800;
constexpr int SETTINGS_WINDOW_HEIGHT = 510;
// The Options window can be resized, but it has only a close button, as a dialog has.
constexpr DWORD SETTINGS_WINDOW_STYLE = WS_OVERLAPPEDWINDOW & ~(WS_MINIMIZEBOX | WS_MAXIMIZEBOX);

static void openSettingsWindow(DocumentTab& account, const std::wstring& section)
{
    if (account.settingsWnd)
    {
        LOG_INF("The Options window is open, raising it");
        SetForegroundWindow(account.settingsWnd);
        return;
    }

    const UINT dpi = GetDpiForWindow(account.hWnd);
    RECT frame = { 0, 0, MulDiv(SETTINGS_WINDOW_WIDTH, dpi, USER_DEFAULT_SCREEN_DPI),
                   MulDiv(SETTINGS_WINDOW_HEIGHT, dpi, USER_DEFAULT_SCREEN_DPI) };
    AdjustWindowRectExForDpi(&frame, SETTINGS_WINDOW_STYLE, FALSE, 0, dpi);
    int width = frame.right - frame.left;
    int height = frame.bottom - frame.top;
    RECT accountRect;
    GetWindowRect(account.hWnd, &accountRect);
    int x = accountRect.left + (accountRect.right - accountRect.left - width) / 2;
    int y = accountRect.top + (accountRect.bottom - accountRect.top - height) / 2;

    // The window fits in the work area of the account window's monitor.
    MONITORINFO monitorInfo;
    monitorInfo.cbSize = sizeof(monitorInfo);
    if (GetMonitorInfoW(MonitorFromWindow(account.hWnd, MONITOR_DEFAULTTONEAREST), &monitorInfo))
    {
        const RECT& work = monitorInfo.rcWork;
        width = std::min(width, static_cast<int>(work.right - work.left));
        height = std::min(height, static_cast<int>(work.bottom - work.top));
        x = std::clamp(x, static_cast<int>(work.left), static_cast<int>(work.right) - width);
        y = std::clamp(y, static_cast<int>(work.top), static_cast<int>(work.bottom) - height);
    }

    HWND hWnd = CreateWindowExW(0, settingsWindowClass, translate("QObject", "Options").c_str(),
                                SETTINGS_WINDOW_STYLE, x, y, width, height,
                                account.hWnd, nullptr, appInstance, nullptr);
    if (!hWnd)
    {
        LOG_ERR("The Options window was not created");
        return;
    }

    auto* settings = new SettingsWindow;
    settings->accountTabId = account.tabId;
    settings->page.hWnd = hWnd;
    SetWindowLongPtrW(hWnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(settings));
    account.settingsWnd = hWnd;
    applyTitleBarTheme(hWnd);

    ShowWindow(hWnd, SW_SHOWNORMAL);
    LOG_INF("Opening the Options window");

    Poco::URI uri = settingsPageUri();
    uri.addQueryParameter("ui_theme", darkModeEnabled() ? "dark" : "light");
    uri.addQueryParameter("lang", uiLanguage);
    uri.addQueryParameter("show_left_nav", "true");
    uri.addQueryParameter("editor_frame", "true");
    if (!section.empty())
        uri.addQueryParameter("scroll_target", Util::wide_string_to_string(section));
    for (const auto& [item, json] : account.engineSettings)
        uri.addQueryParameter(item, json);
    const std::wstring address = Util::string_to_wide_string(uri.toString());

    const int accountTabId = account.tabId;
    withWebView2Environment(
        [accountTabId, hWnd, address](ICoreWebView2Environment* env)
        {
            env->CreateCoreWebView2Controller(
                hWnd,
                Microsoft::WRL::Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                    [accountTabId, hWnd, address](HRESULT, ICoreWebView2Controller* controller) -> HRESULT
                    {
                        const DocumentTab* account = findTab(accountTabId);
                        if (!account || account->settingsWnd != hWnd)
                        {
                            LOG_DBG("The Options window closed before its web view was made");
                            if (controller)
                                controller->Close();
                            return S_OK;
                        }

                        if (!controller)
                        {
                            LOG_ERR("The Options window got no web view, so it closes");
                            PostMessageW(hWnd, WM_CLOSE, 0, 0);
                            return E_FAIL;
                        }

                        SettingsWindow* settings = settingsWindowOf(hWnd);
                        settings->controller = controller;
                        controller->get_CoreWebView2(settings->webView.put());
                        setUpSettingsView(hWnd, settings->webView.get());
                        applyUIZoom(controller);

                        RECT bounds;
                        GetClientRect(hWnd, &bounds);
                        controller->put_Bounds(bounds);
                        controller->put_IsVisible(TRUE);
                        if (GetFocus() == hWnd)
                            controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);

                        // The page is loaded only after the bridge script is added.
                        settings->webView->AddScriptToExecuteOnDocumentCreated(
                            Util::string_to_wide_string(SETTINGS_BRIDGE_SCRIPT).c_str(),
                            Microsoft::WRL::Callback<
                                ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler>(
                                [hWnd, address](HRESULT result, LPCWSTR) -> HRESULT
                                {
                                    SettingsWindow* settings = settingsWindowOf(hWnd);
                                    if (FAILED(result) || !settings || !settings->webView)
                                    {
                                        LOG_ERR("The Options window has no bridge, so it closes");
                                        PostMessageW(hWnd, WM_CLOSE, 0, 0);
                                        return S_OK;
                                    }

                                    settings->webView->Navigate(address.c_str());
                                    return S_OK;
                                })
                                .Get());
                        return S_OK;
                    })
                    .Get());
        });
}

static void closeSettingsWindow(const DocumentTab& account)
{
    if (account.settingsWnd)
        PostMessageW(account.settingsWnd, WM_CLOSE, 0, 0);
}

static void keepOnIntegratorSite(int accountTabId, ICoreWebView2NavigationStartingEventArgs* args)
{
    DocumentTab* account = findTab(accountTabId);
    if (!account)
        return;

    wil::unique_cotaskmem_string address;
    args->get_Uri(&address);
    const std::string targetOrigin = originOf(address.get());
    const std::string url = Util::wide_string_to_string(address.get());
    // A window opened empty loads about:blank before its opener gives it an address.
    const bool isEmptyWindow = account->isOpenedEmpty && !account->isFirstPageLoaded
                               && Uri::isEmptyAddress(url);
    if (targetOrigin == account->accountOrigin || isEmptyWindow)
        return;

    BOOL isUserInitiated = FALSE;
    BOOL isRedirected = FALSE;
    args->get_IsUserInitiated(&isUserInitiated);
    args->get_IsRedirected(&isRedirected);

    const bool isFirstAddress = !account->isFirstPageLoaded;
    const bool isWithinSite = Uri::isWithinSite(account->accountOrigin, targetOrigin);
    if (isRedirected && isFirstAddress && isWithinSite)
    {
        account->accountOrigin = targetOrigin;
        LOG_INF("The account address redirects within its site");
        return;
    }

    const bool isSignIn = Uri::isSignInRequest(url, account->accountOrigin);
    const bool hasProvider = !account->signInProvider.empty();
    const bool isProvider = hasProvider && targetOrigin == account->signInProvider;
    const bool isSignInRedirect = isRedirected && !isWithinSite && isSignIn;
    // OpenCloud's page starts its sign-in with a script, not a redirect. A link to the
    // provider opens in the sign-in window too, as on Qt.
    const bool isProviderNavigation = !isRedirected && isProvider;
    if (isSignInRedirect || isProviderNavigation)
    {
        args->put_Cancel(TRUE);
        // WebView2 still follows a cancelled redirect when the next one comes back to the
        // account's site. That would use up the sign-in code before the sign-in window has it.
        if (isRedirected)
            account->webView->Stop();

        LOG_INF("A sign-in on another site opens in a sign-in window");
        openSignInWindow(*account, address.get());
        return;
    }

    // A click opened this window. Its first address is not on the account's site,
    // so we open that address in the browser and close the window.
    if (account->isOpenedByPage && isFirstAddress)
    {
        args->put_Cancel(TRUE);
        LOG_INF("A new window's first address is on another site, so the browser opens it");
        PostMessageW(account->hWnd, WM_CLOSE, 0, 0);
        // TODO: The window closes first, so a box posted to it would never show. The Mac
        // shows the box and closes the window after it.
        openInSystemBrowser(account->hWnd, address.get(), false);
        return;
    }

    if (isRedirected && isFirstAddress)
    {
        args->put_Cancel(TRUE);
        LOG_WRN("The account window refused: the account address redirects to another site");

        const std::wstring redirected = translate("QObject", "%1 redirected to %2, so the account was not opened.");
        const std::wstring from = Util::string_to_wide_string(account->accountOrigin);
        const std::wstring to = Util::string_to_wide_string(targetOrigin);
        auto text = std::make_unique<std::wstring>(fillPlaceholders(redirected, { from, to }));
        const BOOL isPosted = PostMessageW(account->hWnd, CODA_WM_REFUSEREDIRECT, reinterpret_cast<WPARAM>(text.get()), 0);
        if (isPosted)
            text.release();
        return;
    }

    args->put_Cancel(TRUE);

    if (!isUserInitiated || isRedirected)
    {
        LOG_WRN("The account window was kept from leaving the integrator's site");
        return;
    }

    LOG_INF("Opening a link from an account window in the system browser");
    openInSystemBrowser(account->hWnd, address.get(), true);
}

// The size of the busy bar under the "Signing in" text, and its distance below the
// middle of the cover, in pixels at 96 DPI.
constexpr int LOGIN_BAR_WIDTH = 200;
constexpr int LOGIN_BAR_HEIGHT = 8;
constexpr int LOGIN_BAR_OFFSET = 20;

static void placeLoginCover(DocumentTab& account, const RECT& bounds)
{
    const int width = bounds.right - bounds.left;
    const int height = bounds.bottom - bounds.top;
    SetWindowPos(account.loginCover, HWND_TOP, bounds.left, bounds.top, width, height, SWP_NOACTIVATE);

    const UINT dpi = GetDpiForWindow(account.hWnd);
    if (dpi != account.loginCoverDpi)
    {
        NONCLIENTMETRICSW metrics{};
        metrics.cbSize = sizeof(metrics);
        const BOOL hasMetrics = SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0, dpi);
        if (hasMetrics)
        {
            wil::unique_hfont font(CreateFontIndirectW(&metrics.lfMessageFont));
            SendMessageW(account.loginCover, WM_SETFONT, reinterpret_cast<WPARAM>(font.get()), TRUE);
            account.loginCoverFont = std::move(font);
            account.loginCoverDpi = dpi;
        }
    }

    const int barWidth = MulDiv(LOGIN_BAR_WIDTH, dpi, USER_DEFAULT_SCREEN_DPI);
    const int barHeight = MulDiv(LOGIN_BAR_HEIGHT, dpi, USER_DEFAULT_SCREEN_DPI);
    const int barLeft = (width - barWidth) / 2;
    const int barTop = height / 2 + MulDiv(LOGIN_BAR_OFFSET, dpi, USER_DEFAULT_SCREEN_DPI);

    const HWND bar = GetWindow(account.loginCover, GW_CHILD);
    SetWindowPos(bar, nullptr, barLeft, barTop, barWidth, barHeight, SWP_NOZORDER | SWP_NOACTIVATE);
}

// The web view stays empty until the login is done, so the window says what it waits for.
static void showLoginCover(DocumentTab& account, const std::wstring& host)
{
    const std::wstring text = fillPlaceholders(translate("QObject", "Signing in to %1..."), { host });
    if (!account.loginCover)
    {
        account.loginCover = CreateWindowExW(
            0, L"STATIC", L"", WS_CHILD | WS_CLIPCHILDREN | SS_CENTER | SS_CENTERIMAGE | SS_NOPREFIX, 0, 0, 0, 0,
            account.hWnd, nullptr, appInstance, nullptr);
        if (!account.loginCover)
        {
            LOG_ERR("CreateWindowExW() for the login cover of an account window failed");
            return;
        }

        const HWND bar = CreateWindowExW(0, PROGRESS_CLASSW, nullptr,
                                         WS_CHILD | PBS_MARQUEE, 0, 0, 0, 0,
                                         account.loginCover, nullptr, appInstance, nullptr);
        SendMessageW(bar, PBM_SETMARQUEE, TRUE, 0);
    }

    RECT bounds;
    account.webViewController->get_Bounds(&bounds);
    account.webViewController->put_IsVisible(FALSE);

    SetWindowTextW(account.loginCover, text.c_str());
    placeLoginCover(account, bounds);
    ShowWindow(account.loginCover, SW_SHOWNA);

    // The page's request waits for the dialog's answer, so the bar shows only after OK.
    ShowWindow(GetWindow(account.loginCover, GW_CHILD), SW_HIDE);
}

static void hideLoginCover(DocumentTab& account)
{
    if (!account.loginCover)
        return;

    DestroyWindow(account.loginCover);
    account.loginCover = nullptr;
    account.loginCoverFont.reset();
    account.loginCoverDpi = 0;
    account.webViewController->put_IsVisible(TRUE);
}

// Asks for a user name and password when the account's site wants them, as a browser does.
// WebView2's prompt answers the user's proxy, and another address once the user agrees.
static void askForLogin(int accountTabId, ICoreWebView2BasicAuthenticationRequestedEventArgs* args)
{
    DocumentTab* account = findTab(accountTabId);
    if (!account)
    {
        LOG_DBG("The account window closed before its login was posted");
        args->put_Cancel(TRUE);
        return;
    }

    wil::unique_cotaskmem_string address;
    args->get_Uri(&address);
    const bool isOtherAddress = originOf(address.get()) != account->accountOrigin;
    if (isOtherAddress)
    {
        // A proxy's login comes with the proxy's address. WebView2's prompt names it.
        if (isUserProxy(address.get()))
        {
            LOG_INF("A login of the user's proxy goes to WebView2's prompt");
            return;
        }
    }

    auto request = std::make_unique<LoginRequest>();
    request->accountTabId = accountTabId;
    request->address = Util::wide_string_to_string(address.get());
    request->isOtherAddress = isOtherAddress;
    request->args = args;

    if (FAILED(args->GetDeferral(&request->deferral)))
    {
        LOG_ERR("The login of an account window got no deferral");
        args->put_Cancel(TRUE);
        return;
    }

    // A modal dialog inside a WebView2 event lets WebView2 call back in, so the dialog shows later.
    const BOOL isPosted = PostMessageW(hiddenOwnerWindow, CODA_WM_ASKLOGIN, reinterpret_cast<WPARAM>(request.get()), 0);
    if (!isPosted)
    {
        LOG_ERR("The login of an account window was not posted");
        args->put_Cancel(TRUE);
        request->deferral->Complete();
        return;
    }

    request.release();
    account->pendingLogins++;
}

// A login posted while a login dialog is open waits here until it closes.
static void queueLogin(std::unique_ptr<LoginRequest> request)
{
    waitingLogins.push_back(std::move(request));
    if (waitingLogins.size() > 1)
    {
        LOG_DBG("A login waits for the open login dialog");
        return;
    }

    while (!waitingLogins.empty())
    {
        LoginRequest& next = *waitingLogins.front();
        showLoginDialog(next);

        if (DocumentTab* account = findTab(next.accountTabId))
            account->pendingLogins--;
        next.deferral->Complete();
        waitingLogins.pop_front();
    }
}

// A login from an address other than the account's site, and not from a proxy in the Windows
// settings, reaches WebView2's prompt only when the user says yes, once for each host.
static void askBeforeOtherLogin(const DocumentTab& account, const LoginRequest& request)
{
    const std::string host = loginHostOf(request.address);
    if (host.empty())
    {
        LOG_WRN("A login from another address was refused: its address has no host");
        request.args->put_Cancel(TRUE);
        return;
    }

    if (allowedLoginHosts.contains(host))
    {
        LOG_INF("A login the user let through before goes to WebView2's prompt");
        return;
    }

    if (account.isOtherLoginRefused)
    {
        LOG_DBG("A login from another address was refused: the user refused one in this window");
        request.args->put_Cancel(TRUE);
        return;
    }

    const std::wstring wideHost = Util::string_to_wide_string(host);
    const std::wstring caption = translate("QObject", "Sign in - %1");
    const std::wstring question = translate("QObject", "%1 asks for a user name and password, and it is not the account's site. Sign in anyway?");
    const std::wstring title = fillPlaceholders(caption, { wideHost });
    const std::wstring text = fillPlaceholders(question, { wideHost });
    const int answer = MessageBoxW(account.hWnd, text.c_str(), title.c_str(), MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2);
    if (answer != IDYES)
    {
        LOG_WRN("A login from another address was refused by the user");
        request.args->put_Cancel(TRUE);

        // The account window can close while the box is open.
        if (DocumentTab* tab = findTab(request.accountTabId))
            tab->isOtherLoginRefused = true;
        return;
    }

    LOG_INF("The user let a login from another address through to WebView2's prompt");
    allowedLoginHosts.insert(host);
}

static void showLoginDialog(const LoginRequest& request)
{
    DocumentTab* account = findTab(request.accountTabId);
    if (!account)
    {
        LOG_DBG("The account window closed before it showed the login dialog");
        request.args->put_Cancel(TRUE);
        return;
    }

    if (account->isLoginRefused)
    {
        LOG_DBG("A login was refused: the account window is closing after a refused login");
        request.args->put_Cancel(TRUE);
        return;
    }

    if (request.isOtherAddress)
    {
        askBeforeOtherLogin(*account, request);
        return;
    }

    const Poco::URI uri(request.address);
    const std::wstring host = Util::string_to_wide_string(uri.getHost());
    if (!account->isFirstPageLoaded)
        showLoginCover(*account, host);

    std::wstring message = fillPlaceholders(translate("QObject", "%1 asks for a user name and password."), { host });
    if (uri.getScheme() != "https")
        message += L"\n" + translate("QObject", "Not secure: the connection is not encrypted.");

    const std::wstring caption = fillPlaceholders(translate("QObject", "Sign in - %1"), { host });

    CREDUI_INFOW info{};
    info.cbSize = sizeof(info);
    info.hwndParent = account->hWnd;
    info.pszCaptionText = caption.c_str();
    info.pszMessageText = message.c_str();

    ULONG package = 0;
    void* credentials = nullptr;
    ULONG credentialsSize = 0;
    const DWORD result =
        CredUIPromptForWindowsCredentialsW(&info, 0, &package, nullptr, 0, &credentials,
                                           &credentialsSize, nullptr, CREDUIWIN_GENERIC);
    const wil::unique_cotaskmem_secure_ptr<void> credentialsOwner(credentials);

    // The dialog runs a message loop, and the account window can close in it.
    account = findTab(request.accountTabId);
    if (!account)
    {
        LOG_DBG("The account window closed while it showed the login dialog");
        request.args->put_Cancel(TRUE);
        return;
    }

    const std::wstring cancelledText = translate("QObject", "The sign-in was cancelled, so the account was not opened.");
    const std::wstring failedText = translate("QObject", "The sign-in failed, so the account was not opened.");

    const auto refuseLogin = [&request, account](const std::wstring& reason)
    {
        request.args->put_Cancel(TRUE);
        if (account->isFirstPageLoaded)
            return;

        account->isLoginRefused = true;

        // The account window that opened this one stays open, so there is nothing to say.
        if (account->isOpenedByPage)
        {
            LOG_INF("Closing a new window whose login was refused");
            PostMessageW(account->hWnd, WM_CLOSE, 0, 0);
            return;
        }

        const std::wstring origin = Util::string_to_wide_string(account->accountOrigin);
        auto text = std::make_unique<std::wstring>(reason + L"\n" + origin);
        const BOOL isPosted = PostMessageW(account->hWnd, CODA_WM_REFUSEREDIRECT, reinterpret_cast<WPARAM>(text.get()), 0);
        if (isPosted)
            text.release();
    };

    if (result == ERROR_CANCELLED)
    {
        LOG_DBG("The user cancelled the login of an account window");
        refuseLogin(cancelledText);
        return;
    }

    if (result != ERROR_SUCCESS)
    {
        LOG_WRN("The login dialog failed: " << Util::win32ErrorName(result));
        refuseLogin(failedText);
        return;
    }

    wchar_t userName[CREDUI_MAX_USERNAME_LENGTH + 1] = {};
    wchar_t password[CREDUI_MAX_PASSWORD_LENGTH + 1] = {};
    const auto wipePassword = wil::scope_exit([&] { SecureZeroMemory(password, sizeof(password)); });

    DWORD userNameLength = ARRAYSIZE(userName);
    DWORD domainLength = 0;
    DWORD passwordLength = ARRAYSIZE(password);
    const BOOL isUnpacked = CredUnPackAuthenticationBufferW(
        CRED_PACK_GENERIC_CREDENTIALS, credentials, credentialsSize, userName, &userNameLength,
        nullptr, &domainLength, password, &passwordLength);

    if (!isUnpacked)
    {
        LOG_ERR("The login dialog's answer was not read: " << Util::win32ErrorName(GetLastError()));
        refuseLogin(failedText);
        return;
    }

    // WebView2 shows its own prompt for a response with no user name and no password.
    const bool isEmptyAnswer = userName[0] == L'\0' && password[0] == L'\0';
    if (isEmptyAnswer)
    {
        LOG_DBG("The login dialog's answer is empty, so the login is cancelled");
        refuseLogin(cancelledText);
        return;
    }

    wil::com_ptr<ICoreWebView2BasicAuthenticationResponse> response;
    if (FAILED(request.args->get_Response(&response)))
    {
        LOG_ERR("The login of an account window got no response to fill in");
        refuseLogin(failedText);
        return;
    }

    response->put_UserName(userName);
    response->put_Password(password);

    account->isLoadingAfterLogin = !account->isFirstPageLoaded && account->isNavigating;
    if (!account->isLoadingAfterLogin)
    {
        // No page load waits on this login, so nothing else takes the cover down.
        hideLoginCover(*account);
        return;
    }

    // The cover stays until the first page's load ends, with the busy bar under it.
    if (account->loginCover)
        ShowWindow(GetWindow(account->loginCover, GW_CHILD), SW_SHOWNA);
}

// The cool.html and bundled-file requests of an account window are answered by native code.
static void filterAccountRequests(DocumentTab& account)
{
    const auto webView22 = account.webView.try_query<ICoreWebView2_22>();
    const auto allSources = COREWEBVIEW2_WEB_RESOURCE_REQUEST_SOURCE_KINDS_ALL;

    webView22->AddWebResourceRequestedFilterWithRequestSourceKinds(
        L"*/cool.html*",
        COREWEBVIEW2_WEB_RESOURCE_CONTEXT_DOCUMENT,
        allSources);

    webView22->AddWebResourceRequestedFilterWithRequestSourceKinds(
        L"*/coollocal/bundled/*",
        COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL,
        allSources);

    const int tabId = account.tabId;
    const auto answer = [tabId](ICoreWebView2*, ICoreWebView2WebResourceRequestedEventArgs* args) {
        handleAccountRequest(tabId, args);
        return S_OK;
    };

    const auto handler = Microsoft::WRL::Callback<ICoreWebView2WebResourceRequestedEventHandler>(answer);
    EventRegistrationToken token;
    account.webView->add_WebResourceRequested(handler.Get(), &token);
}

static void makeAccountWindow(const std::string& origin, const std::string& accountId,
                              bool isOpenedByPage,
                              const std::function<void(DocumentTab*)>& onReady);

// A new window on the account's site opens as an account window, as a browser opens a
// tab. One on another site opens in the system browser.
static void openNewWindow(int accountTabId, ICoreWebView2NewWindowRequestedEventArgs* args)
{
    // Unless the event is handled, WebView2 opens a plain popup window.
    args->put_Handled(TRUE);

    DocumentTab* account = findTab(accountTabId);
    if (!account)
    {
        LOG_DBG("The account window closed before its new window opened");
        return;
    }

    wil::unique_cotaskmem_string address;
    args->get_Uri(&address);
    const std::string requested = Util::wide_string_to_string(address.get());

    wil::com_ptr<ICoreWebView2FrameInfo> frame;
    if (const auto args3 = wil::try_com_query<ICoreWebView2NewWindowRequestedEventArgs3>(args))
        args3->get_OriginalSourceFrameInfo(&frame);

    wil::unique_cotaskmem_string frameSource;
    if (frame)
        frame->get_Source(&frameSource);

    // A new window has the origin of the frame that asked for it until a page commits there, so
    // only a frame on the account's site gets an account window.
    const bool isEmpty = Uri::isEmptyAddress(requested);
    const bool isFromAccountSite = frameSource && originOf(frameSource.get()) == account->accountOrigin;
    BOOL isUserInitiated = FALSE;
    args->get_IsUserInitiated(&isUserInitiated);

    if (isEmpty && !isFromAccountSite)
    {
        LOG_WRN("An empty window was refused: the frame that asked is not on the account's site");

        // A frame could otherwise raise boxes in a loop without a click.
        if (!isUserInitiated)
            return;

        std::wstring text = translate("QObject", "Content from another site, shown on %1, asked to open a window.");
        const bool isEditor = frameSource && account->editorOrigins.contains(originOf(frameSource.get()));
        if (isEditor)
            text = translate("QObject", "The editor asked to open a window, which a document from %1 cannot open yet.");

        const std::wstring site = Util::string_to_wide_string(account->accountOrigin);
        showReason(account->hWnd, translate("QObject", "Window not opened"), fillPlaceholders(text, { site }));
        return;
    }

    const bool isOtherSite = originOf(address.get()) != account->accountOrigin;
    if (!isEmpty && isOtherSite)
    {
        LOG_INF("Opening a new window of an account window in the system browser");
        openInSystemBrowser(account->hWnd, address.get(), isUserInitiated);
        return;
    }

    if (!isFromAccountSite)
    {
        LOG_INF("A frame from another site asked for a new window, so the browser opens it");
        openInSystemBrowser(account->hWnd, address.get(), isUserInitiated);
        return;
    }

    // A page could otherwise open account windows in a loop without a click.
    if (!isUserInitiated && isEmpty)
    {
        LOG_WRN("An empty window was refused: no click asked for it");
        return;
    }

    if (!isUserInitiated)
    {
        LOG_INF("Opening a new window that no click asked for in the system browser");
        openInSystemBrowser(account->hWnd, address.get(), false);
        return;
    }

    wil::com_ptr<ICoreWebView2Deferral> deferral;
    if (FAILED(args->GetDeferral(&deferral)))
    {
        LOG_ERR("The new window of an account window got no deferral");
        return;
    }

    // put_NewWindow needs the scripts added before it, and the request filters added after it.
    const auto openIn = [args = wil::com_ptr(args),
                         deferral,
                         isEmpty,
                         provider = account->signInProvider](DocumentTab* opened)
    {
        if (!opened)
        {
            LOG_WRN("The new account window did not open");
            deferral->Complete();
            return;
        }

        if (FAILED(args->put_NewWindow(opened->webView.get())))
        {
            LOG_WRN("The new account window was not given to the page that opened it");
            PostMessageW(opened->hWnd, WM_CLOSE, 0, 0);
            deferral->Complete();
            return;
        }

        opened->isOpenedEmpty = isEmpty;
        opened->signInProvider = provider;
        filterAccountRequests(*opened);
        deferral->Complete();
    };

    LOG_INF("Opening a new account window, as a browser opens a tab");
    makeAccountWindow(account->accountOrigin, account->accountId, true, openIn);
}

// The about:blank of an empty window does not count as its first page.
// A first page that fails after a login loads once more.
static void finishAccountNavigation(int accountTabId,
                                    ICoreWebView2NavigationCompletedEventArgs* args)
{
    DocumentTab* account = findTab(accountTabId);
    if (!account)
    {
        LOG_DBG("The account window closed before its page loaded");
        return;
    }

    BOOL isSuccess = FALSE;
    COREWEBVIEW2_WEB_ERROR_STATUS status = COREWEBVIEW2_WEB_ERROR_STATUS_UNKNOWN;
    args->get_IsSuccess(&isSuccess);
    args->get_WebErrorStatus(&status);

    if (!isSuccess)
        LOG_DBG("The account window's page did not load, WebErrorStatus " << status);

    // A page that asks for a login ends with this status while the login dialog is open.
    // So does a page whose 401 wants a Bearer token, which the dialog cannot give.
    const bool isLoginStatus =
        status == COREWEBVIEW2_WEB_ERROR_STATUS_VALID_AUTHENTICATION_CREDENTIALS_REQUIRED;
    const bool isLoginPending = account->pendingLogins > 0;
    if (isLoginStatus && isLoginPending)
    {
        LOG_DBG("The account window waits for the user to log in");
        return;
    }

    account->isNavigating = false;

    int httpStatus = 0;
    if (const auto args2 = wil::try_com_query<ICoreWebView2NavigationCompletedEventArgs2>(args))
        args2->get_HttpStatusCode(&httpStatus);

    const bool isAfterLogin = std::exchange(account->isLoadingAfterLogin, false);
    const bool isCancelled = status == COREWEBVIEW2_WEB_ERROR_STATUS_OPERATION_CANCELED;
    const bool isNetworkError = !isSuccess && !isCancelled && httpStatus == 0;

    // Chromium can send the NTLM login on a spare HTTP/2 connection, which IIS resets.
    // The page then fails once, and a second load goes over HTTP/1.1 and works.
    if (isAfterLogin && isNetworkError)
    {
        LOG_WRN("The account window's page failed after a login with WebErrorStatus " << status
                << ", loading it again");
        const bool isReloading = SUCCEEDED(account->webView->Reload());
        if (isReloading)
            return;

        LOG_WRN("The account window's page was not loaded again");
    }

    if (!account->isLoginRefused)
        hideLoginCover(*account);

    wil::unique_cotaskmem_string source;
    account->webView->get_Source(&source);
    const bool isEmpty = Uri::isEmptyAddress(Util::wide_string_to_string(source.get()));
    if (isSuccess && !isEmpty)
        account->isFirstPageLoaded = true;
}

// WebView2 saves a download that is a new window's first load, as Qt does.
static void handOverDownload(int accountTabId, ICoreWebView2DownloadStartingEventArgs* args)
{
    DocumentTab* account = findTab(accountTabId);
    if (!account)
    {
        LOG_DBG("The account window closed before its download started");
        return;
    }

    if (!account->isOpenedByPage || account->isFirstPageLoaded)
        return;

    wil::com_ptr<ICoreWebView2DownloadOperation> download;
    if (FAILED(args->get_DownloadOperation(&download)) || !download)
    {
        LOG_ERR("A new window's download has no operation");
        return;
    }

    const auto closeIfBlank = [accountTabId](HRESULT errorCode, LPCWSTR result) -> HRESULT {
        if (FAILED(errorCode))
        {
            LOG_WRN("A new window stays after its download: " << Util::hresultName(errorCode));
            return S_OK;
        }

        const bool isBlank = result && std::wstring_view(result) == L"true";
        if (!isBlank)
        {
            LOG_DBG("A new window stays after its download: the page wrote into it");
            return S_OK;
        }

        if (DocumentTab* opened = findTab(accountTabId))
            PostMessageW(opened->hWnd, WM_CLOSE, 0, 0);

        return S_OK;
    };

    // Closing the window would cancel the download, so it closes once the download
    // ends. A window from window.open('') stays when the page wrote into it.
    const auto closeWhenDone = [accountTabId, closeIfBlank](ICoreWebView2DownloadOperation* sender,
                                                            IUnknown*) {
        COREWEBVIEW2_DOWNLOAD_STATE state = COREWEBVIEW2_DOWNLOAD_STATE_IN_PROGRESS;
        sender->get_State(&state);
        if (state == COREWEBVIEW2_DOWNLOAD_STATE_IN_PROGRESS)
            return S_OK;

        if (state == COREWEBVIEW2_DOWNLOAD_STATE_INTERRUPTED)
            LOG_WRN("A new window's download was interrupted");

        DocumentTab* opened = findTab(accountTabId);
        if (!opened)
            return S_OK;

        if (!opened->isOpenedEmpty)
        {
            PostMessageW(opened->hWnd, WM_CLOSE, 0, 0);
            return S_OK;
        }

        const auto blankHandler =
            Microsoft::WRL::Callback<ICoreWebView2ExecuteScriptCompletedHandler>(closeIfBlank);
        opened->webView->ExecuteScript(
            Util::string_to_wide_string(EditorFrameScripts::blankDocumentScript).c_str(),
            blankHandler.Get());
        return S_OK;
    };

    const auto handler = Microsoft::WRL::Callback<ICoreWebView2StateChangedEventHandler>(closeWhenDone);

    LOG_INF("A new window's first load is a download, so WebView2 saves it");
    EventRegistrationToken token;
    download->add_StateChanged(handler.Get(), &token);
}

// onReady gets the window before its web view loads, or null when it fails to open.
static void makeAccountWindow(const std::string& origin, const std::string& accountId,
                              bool isOpenedByPage,
                              const std::function<void(DocumentTab*)>& onReady)
{
    int width, height;
    defaultWindowSize(width, height);
    WindowState& window = createAppWindow(Util::string_to_wide_string(APP_NAME),
                                          WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                                          width, height);
    DocumentTab& account = createTab(window, {}, DocumentMode::CLOUD_ACCOUNT);
    account.hasContent = true;
    account.accountOrigin = origin;
    account.accountId = accountId;
    account.isOpenedByPage = isOpenedByPage;
    activateTab(window, account.tabId);

    const int accountTabId = account.tabId;
    withWebView2Environment(
        [accountTabId, onReady](ICoreWebView2Environment* env)
        {
            DocumentTab* tab = findTab(accountTabId);
            if (!tab)
            {
                LOG_DBG("The account window closed before its web view was made");
                onReady(nullptr);
                return;
            }

            env->CreateCoreWebView2Controller(
                tab->hWnd,
                Microsoft::WRL::Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                    [accountTabId, onReady](HRESULT result, ICoreWebView2Controller* controller) -> HRESULT
                    {
                        DocumentTab* account = findTab(accountTabId);
                        WindowState* window = account ? findWindow(account->hWnd) : nullptr;
                        if (!window)
                        {
                            LOG_DBG("The account window closed before WebView2 made its web view");
                            onReady(nullptr);
                            return E_FAIL;
                        }

                        const auto closeWithReason = [account](const std::wstring& reason) {
                            // The account window that opened this one stays open, so there is nothing to say.
                            if (account->isOpenedByPage)
                            {
                                PostMessageW(account->hWnd, WM_CLOSE, 0, 0);
                                return;
                            }

                            const std::wstring origin = Util::string_to_wide_string(account->accountOrigin);
                            auto text = std::make_unique<std::wstring>(fillPlaceholders(reason, { origin }));
                            const BOOL isPosted = PostMessageW(account->hWnd, CODA_WM_REFUSEREDIRECT, reinterpret_cast<WPARAM>(text.get()), 0);
                            if (isPosted)
                                text.release();
                        };

                        if (!controller)
                        {
                            LOG_WRN("The account window closes, as WebView2 made no web view: "
                                    << Util::hresultName(result));
                            closeWithReason(translate("QObject", "The web view for %1 could not be started, so the account was not opened."));
                            onReady(nullptr);
                            return E_FAIL;
                        }

                        account->webViewController = controller;
                        applyUIZoom(controller);
                        controller->get_CoreWebView2(account->webView.put());
                        controller->put_Bounds(documentArea(*window));
                        controller->put_IsVisible(TRUE);

                        auto webView22 = account->webView.try_query<ICoreWebView2_22>();
                        if (!webView22)
                        {
                            LOG_ERR("The account window closes: its WebView2 runtime is too old "
                                    "to filter requests by their source");
                            closeWithReason(translate("QObject", "The WebView2 runtime is too old to open %1, so the account was not opened."));
                            onReady(nullptr);
                            return E_FAIL;
                        }

                        EventRegistrationToken token;

                        // The main frame loads a page: a link click, a form post or a redirect.
                        account->webView->add_NavigationStarting(
                            Microsoft::WRL::Callback<ICoreWebView2NavigationStartingEventHandler>(
                                [accountTabId](ICoreWebView2*,
                                               ICoreWebView2NavigationStartingEventArgs* args)
                                    -> HRESULT
                                {
                                    if (DocumentTab* account = findTab(accountTabId))
                                        account->isNavigating = true;

                                    keepOnIntegratorSite(accountTabId, args);
                                    return S_OK;
                                })
                                .Get(),
                            &token);

                        account->webView->add_NavigationCompleted(
                            Microsoft::WRL::Callback<ICoreWebView2NavigationCompletedEventHandler>(
                                [accountTabId](ICoreWebView2*,
                                               ICoreWebView2NavigationCompletedEventArgs* args)
                                    -> HRESULT
                                {
                                    finishAccountNavigation(accountTabId, args);
                                    return S_OK;
                                })
                                .Get(),
                            &token);

                        account->webView->add_DocumentTitleChanged(
                            Microsoft::WRL::Callback<ICoreWebView2DocumentTitleChangedEventHandler>(
                                [accountTabId](ICoreWebView2*, IUnknown*) -> HRESULT
                                {
                                    if (const DocumentTab* account = findTab(accountTabId))
                                        SetWindowTextW(account->hWnd,
                                                       windowTitleForTab(*account).c_str());
                                    return S_OK;
                                })
                                .Get(),
                            &token);

                        // Any frame asks for another window: window.open or a target=_blank link.
                        account->webView->add_NewWindowRequested(
                            Microsoft::WRL::Callback<ICoreWebView2NewWindowRequestedEventHandler>(
                                [accountTabId](ICoreWebView2*,
                                               ICoreWebView2NewWindowRequestedEventArgs* args)
                                    -> HRESULT
                                {
                                    openNewWindow(accountTabId, args);
                                    return S_OK;
                                })
                                .Get(),
                            &token);

                        // As in a browser, only a window that a page opened closes on window.close.
                        account->webView->add_WindowCloseRequested(
                            Microsoft::WRL::Callback<ICoreWebView2WindowCloseRequestedEventHandler>(
                                [accountTabId](ICoreWebView2*, IUnknown*) -> HRESULT
                                {
                                    const DocumentTab* account = findTab(accountTabId);
                                    if (account && account->isOpenedByPage)
                                        PostMessageW(account->hWnd, WM_CLOSE, 0, 0);
                                    return S_OK;
                                })
                                .Get(),
                            &token);

                        account->webViewController->add_AcceleratorKeyPressed(
                            Microsoft::WRL::Callback<
                                ICoreWebView2AcceleratorKeyPressedEventHandler>(
                                [accountTabId](
                                    ICoreWebView2Controller*,
                                    ICoreWebView2AcceleratorKeyPressedEventArgs* args) -> HRESULT
                                {
                                    allowPasteOnPasteKey(accountTabId, args);
                                    return S_OK;
                                })
                                .Get(),
                            &token);

                        // A page's read of the clipboard fails at once (so that a paste only takes
                        // what the user pastes with their own key press, and no answer of the user
                        // is kept for later reads), while other permissions get WebView2's prompt:
                        account->webView->add_PermissionRequested(
                            Microsoft::WRL::Callback<ICoreWebView2PermissionRequestedEventHandler>(
                                [](ICoreWebView2*, ICoreWebView2PermissionRequestedEventArgs* args)
                                    -> HRESULT
                                {
                                    COREWEBVIEW2_PERMISSION_KIND kind;
                                    if (SUCCEEDED(args->get_PermissionKind(&kind))
                                        && kind == COREWEBVIEW2_PERMISSION_KIND_CLIPBOARD_READ)
                                    {
                                        LOG_WRN("account window: refused: a page asked to read "
                                                "the clipboard");
                                        args->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY);
                                    }
                                    return S_OK;
                                })
                                .Get(),
                            &token);

                        webView22->add_BasicAuthenticationRequested(
                            Microsoft::WRL::Callback<
                                ICoreWebView2BasicAuthenticationRequestedEventHandler>(
                                [accountTabId](
                                    ICoreWebView2*,
                                    ICoreWebView2BasicAuthenticationRequestedEventArgs* args)
                                    -> HRESULT
                                {
                                    askForLogin(accountTabId, args);
                                    return S_OK;
                                })
                                .Get(),
                            &token);

                        webView22->add_DownloadStarting(
                            Microsoft::WRL::Callback<ICoreWebView2DownloadStartingEventHandler>(
                                [accountTabId](ICoreWebView2*,
                                               ICoreWebView2DownloadStartingEventArgs* args)
                                    -> HRESULT
                                {
                                    handOverDownload(accountTabId, args);
                                    return S_OK;
                                })
                                .Get(),
                            &token);

                        webView22->add_FrameCreated(
                            Microsoft::WRL::Callback<ICoreWebView2FrameCreatedEventHandler>(
                                [accountTabId](ICoreWebView2*,
                                               ICoreWebView2FrameCreatedEventArgs* args) -> HRESULT
                                {
                                    wil::com_ptr<ICoreWebView2Frame> frame;
                                    args->get_Frame(&frame);
                                    watchAccountFrame(accountTabId, frame.get());
                                    return S_OK;
                                })
                                .Get(),
                            &token);

                        account->webView->AddScriptToExecuteOnDocumentCreated(
                            Util::string_to_wide_string(EditorFrameScripts::emptyCoolPageScript)
                                .c_str(),
                            Microsoft::WRL::Callback<
                                ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler>(
                                [accountTabId, onReady](HRESULT result, LPCWSTR) -> HRESULT
                                {
                                    if (FAILED(result))
                                        LOG_ERR("The script that empties coolwsd's page is not in");

                                    DocumentTab* account = findTab(accountTabId);
                                    if (!account)
                                    {
                                        LOG_DBG("The account window closed before it loaded");
                                        onReady(nullptr);
                                        return S_OK;
                                    }

                                    onReady(account);
                                    return S_OK;
                                })
                                .Get());

                        return S_OK;
                    })
                    .Get());
        });
}

static void askForSignInProvider(int accountTabId, const std::string& url);

// A window of the account shows a document in CODA's editor, or the engine still holds edits or a
// save of the window's last document.
static bool hasAccountDocument(const std::string& accountId)
{
    for (const auto& [tabId, tab] : documentTabs)
    {
        if (tab.mode != DocumentMode::CLOUD_ACCOUNT || tab.accountId != accountId)
            continue;

        if (tab.editorFrame || tab.isModified || tab.saveInFlight)
            return true;
    }

    return false;
}

static void openAccountWindow(const std::string& url, const std::string& accountId)
{
    if (!isValidURI(url))
    {
        LOG_WRN("Can't open an account window: the address is not valid");
        return;
    }

    const auto load = [url](DocumentTab* account)
    {
        if (!account)
            return;

        filterAccountRequests(*account);
        askForSignInProvider(account->tabId, url);
    };

    makeAccountWindow(originOf(Poco::URI(url)), accountId, false, load);
}

namespace
{
// Result of a WinHTTP request: an HTTP status code (>= 100), or one of the
// ai:: sentinels (HttpNoResponse / HttpConnectFailed) when no response arrived.
struct HttpResult
{
    int statusCode;
    std::string body;
    // The Location header of a redirect that the request did not follow.
    std::string location;
};

// The defaults change nothing. A reply larger than maxBodyBytes, or one that is
// still arriving at the deadline, is dropped as if no response came.
struct HttpLimits
{
    bool followRedirects = true;
    std::size_t maxBodyBytes = 0;
    std::chrono::steady_clock::time_point deadline = std::chrono::steady_clock::time_point::max();
};

// Perform a blocking HTTP request with WinHTTP. The desktop app has no COOL net
// stack for outbound requests, so the AI proxy and the Options dialog's model
// listing reach providers through this. \c authHeader, when non-empty, becomes
// the Authorization header value (e.g. "Bearer <key>").
HttpResult winHttpRequest(const wchar_t* verb, const std::string& url,
                          const std::string& authHeader, const std::string& body,
                          int timeoutSeconds, const HttpLimits& limits = HttpLimits())
{
    HttpResult result{ ai::HttpConnectFailed, std::string(), std::string() };

    const std::wstring wideUrl = Util::string_to_wide_string(url);
    URL_COMPONENTS components;
    ZeroMemory(&components, sizeof(components));
    components.dwStructSize = sizeof(components);
    wchar_t hostName[256] = {};
    wchar_t urlPath[8192] = {};
    components.lpszHostName = hostName;
    components.dwHostNameLength = ARRAYSIZE(hostName);
    components.lpszUrlPath = urlPath;
    components.dwUrlPathLength = ARRAYSIZE(urlPath);
    if (!WinHttpCrackUrl(wideUrl.c_str(), 0, 0, &components))
        return result;

    HINTERNET session = WinHttpOpen(L"CODA", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (session == nullptr)
        return result;

    if (timeoutSeconds > 0)
    {
        const int ms = timeoutSeconds * 1000;
        WinHttpSetTimeouts(session, ms, ms, ms, ms);
    }

    HINTERNET connection = WinHttpConnect(session, hostName, components.nPort, 0);
    if (connection == nullptr)
    {
        WinHttpCloseHandle(session);
        return result;
    }

    const DWORD flags = (components.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET request = WinHttpOpenRequest(connection, verb, urlPath, nullptr, WINHTTP_NO_REFERER,
                                           WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (request == nullptr)
    {
        WinHttpCloseHandle(connection);
        WinHttpCloseHandle(session);
        return result;
    }

    if (!limits.followRedirects)
    {
        DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        const BOOL isSet = WinHttpSetOption(request, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy));
        if (!isSet)
        {
            LOG_ERR("A request was not sent: WinHTTP would follow its redirects");
            WinHttpCloseHandle(request);
            WinHttpCloseHandle(connection);
            WinHttpCloseHandle(session);
            return result;
        }
    }

    // WinHttpSetTimeouts leaves the wait for the response headers at its own default.
    const bool hasDeadline = limits.deadline != std::chrono::steady_clock::time_point::max();
    if (hasDeadline)
    {
        const auto remaining = limits.deadline - std::chrono::steady_clock::now();
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(remaining);
        DWORD leftMs = static_cast<DWORD>(std::clamp<long long>(left.count(), 1, MAXDWORD));
        WinHttpSetOption(request, WINHTTP_OPTION_RECEIVE_RESPONSE_TIMEOUT, &leftMs, sizeof(leftMs));
    }

    std::wstring headers = L"Content-Type: application/json\r\n";
    if (!authHeader.empty())
        headers += L"Authorization: " + Util::string_to_wide_string(authHeader) + L"\r\n";
    WinHttpAddRequestHeaders(request, headers.c_str(), static_cast<DWORD>(-1),
                             WINHTTP_ADDREQ_FLAG_ADD);

    BOOL ok = WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                                 body.empty() ? WINHTTP_NO_REQUEST_DATA
                                              : const_cast<char*>(body.data()),
                                 static_cast<DWORD>(body.size()),
                                 static_cast<DWORD>(body.size()), 0);
    if (ok)
        ok = WinHttpReceiveResponse(request, nullptr);

    if (!ok)
    {
        result.statusCode =
            (GetLastError() == ERROR_WINHTTP_TIMEOUT) ? ai::HttpNoResponse : ai::HttpConnectFailed;
        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connection);
        WinHttpCloseHandle(session);
        return result;
    }

    DWORD statusCode = 0;
    DWORD statusLen = sizeof(statusCode);
    WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusLen,
                        WINHTTP_NO_HEADER_INDEX);
    result.statusCode = static_cast<int>(statusCode);

    const bool isRedirect = statusCode >= 300 && statusCode < 400;
    DWORD locationBytes = 0;
    if (isRedirect && !limits.followRedirects)
        WinHttpQueryHeaders(request, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX,
                            WINHTTP_NO_OUTPUT_BUFFER, &locationBytes, WINHTTP_NO_HEADER_INDEX);

    std::wstring location(locationBytes / sizeof(wchar_t), L'\0');
    const bool hasLocation = locationBytes > 0
        && WinHttpQueryHeaders(request, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX,
                               location.data(), &locationBytes, WINHTTP_NO_HEADER_INDEX);
    if (hasLocation)
    {
        location.resize(std::wcslen(location.c_str()));
        result.location = Util::wide_string_to_string(location);
    }

    DWORD available = 0;
    do
    {
        available = 0;
        if (!WinHttpQueryDataAvailable(request, &available) || available == 0)
            break;
        std::string chunk(available, '\0');
        DWORD read = 0;
        if (!WinHttpReadData(request, &chunk[0], available, &read))
            break;
        chunk.resize(read);
        result.body += chunk;

        const bool isTooLarge = limits.maxBodyBytes > 0 && result.body.size() > limits.maxBodyBytes;
        if (isTooLarge)
            LOG_WRN("A response was dropped: it is at least " << result.body.size()
                    << " bytes, over the limit of " << limits.maxBodyBytes << " bytes");

        const bool isLate = std::chrono::steady_clock::now() > limits.deadline;
        if (isLate)
            LOG_WRN("A response was dropped: it was still arriving at its deadline");

        if (isTooLarge || isLate)
        {
            result.statusCode = ai::HttpNoResponse;
            result.body.clear();
            break;
        }
    } while (available > 0);

    WinHttpCloseHandle(request);
    WinHttpCloseHandle(connection);
    WinHttpCloseHandle(session);
    return result;
}

// Redirects followed within a site, such as Nextcloud's to /index.php/.well-known/.
constexpr int HTTP_MAX_REDIRECTS_WITHIN_SITE = 3;

// A redirect to another site stops the request before anything reaches that site.
HttpResult winHttpGetWithinSite(const std::string& site, std::string address, int stepTimeoutSeconds, const HttpLimits& limits)
{
    HttpLimits stepLimits = limits;
    stepLimits.followRedirects = false;

    for (int redirects = 0; redirects <= HTTP_MAX_REDIRECTS_WITHIN_SITE; ++redirects)
    {
        if (std::chrono::steady_clock::now() >= limits.deadline)
        {
            LOG_WRN("A request stopped: it ran past its deadline");
            return HttpResult{ ai::HttpNoResponse, std::string(), std::string() };
        }

        // A request that starts close to the deadline gets only the time left for each step.
        const auto left = std::chrono::duration_cast<std::chrono::seconds>(limits.deadline - std::chrono::steady_clock::now());
        const int seconds = static_cast<int>(std::clamp<long long>(left.count(), 1, stepTimeoutSeconds));
        HttpResult result = winHttpRequest(L"GET", address, "", "", seconds, stepLimits);
        const bool isRedirect = result.statusCode >= 300 && result.statusCode < 400;
        if (!isRedirect || result.location.empty())
            return result;

        try
        {
            address = Poco::URI(Poco::URI(address), result.location).toString();
        }
        catch (const Poco::SyntaxException&)
        {
            LOG_WRN("A request stopped: its redirect is not a valid URI");
            return HttpResult{ ai::HttpNoResponse, std::string(), std::string() };
        }

        if (!Uri::isWithinSite(site, address))
        {
            LOG_WRN("A request stopped: it redirects to another site");
            return HttpResult{ ai::HttpNoResponse, std::string(), std::string() };
        }
    }

    LOG_WRN("A request stopped: it redirects too many times");
    return HttpResult{ ai::HttpNoResponse, std::string(), std::string() };
}

// Register the AI chat HTTP transport. AIChatSession reaches the provider
// through this platform hook (the Windows counterpart of Qt's
// registerAIHttpTransport()). onDone may run on any thread; AIChatSession hops
// back onto its polling thread itself.
void registerAIHttpTransport()
{
    ai::setHttpPostFn(
        [](const std::string& url, const std::string& authHeader, std::string body,
           int timeoutSeconds, ai::HttpDoneCallback onDone)
        {
            // Called on the document's polling thread; run the blocking WinHTTP
            // request on its own thread so we don't stall that thread.
            std::thread(
                [url, authHeader, body = std::move(body), timeoutSeconds,
                 onDone = std::move(onDone)]() mutable
                {
                    ProcUtil::setThreadName("aihttp");
                    const HttpResult result =
                        winHttpRequest(L"POST", url, authHeader, body, timeoutSeconds);
                    onDone(result.statusCode, std::move(result.body));
                })
                .detach();
        });
}

// Fetch an AI provider's model list for the Options dialog. The desktop apps
// have no server-side proxy, so the app issues the request itself, mirroring
// Qt's Desktop::fetchAIModels(). The payload is {"provider","apiKey","baseUrl"};
// returns the provider's JSON body verbatim ({"data":[...]} or its own error
// JSON), or an {"error":...} JSON of our own.
std::string fetchAIModels(const std::string& payload)
{
    Poco::JSON::Object::Ptr obj;
    if (!JsonUtil::parseJSON(payload, obj))
        return R"({"error":"Invalid payload"})";

    std::string provider, apiKey, baseUrl;
    JsonUtil::findJSONValue(obj, "provider", provider);
    JsonUtil::findJSONValue(obj, "apiKey", apiKey);
    JsonUtil::findJSONValue(obj, "baseUrl", baseUrl);

    if (provider.empty() || apiKey.empty())
        return R"({"error":"Missing provider or apiKey"})";

    if (provider != "custom")
    {
        // Keep in sync with preCannedAIProviderBaseUrl() in wsd/FileServer.cpp
        // and the same map in qt/Application.cpp / macos COWrapper.mm.
        static const std::map<std::string, std::string> preCanned = {
            { "openai", "https://api.openai.com" },
            { "groq", "https://api.groq.com/openai" },
            { "together", "https://api.together.xyz" },
            { "mistral", "https://api.mistral.ai" },
        };
        const auto it = preCanned.find(provider);
        if (it == preCanned.end())
            return R"({"error":"Unknown provider"})";
        baseUrl = it->second;
    }
    else if (baseUrl.empty())
    {
        return R"({"error":"Missing baseUrl for custom provider"})";
    }

    if (!baseUrl.empty() && baseUrl.back() == '/')
        baseUrl.pop_back();
    baseUrl += "/v1/models";

    const HttpResult result = winHttpRequest(L"GET", baseUrl, "Bearer " + apiKey, std::string(), 30);
    if (result.statusCode < 100 && result.body.empty())
        return R"({"error":"Failed to reach the AI provider"})";
    return result.body;
}
} // namespace

// The WinHTTP timeout of each step of a lookup: resolve, connect, send and receive.
constexpr int PROVIDER_LOOKUP_STEP_TIMEOUT_SECONDS = 10;
// How long all the lookups may take together, as the first page waits for them.
constexpr std::chrono::seconds PROVIDER_LOOKUP_DEADLINE(20);
// The largest reply taken. A discovery document is about 2 to 5 KB.
constexpr std::size_t PROVIDER_REPLY_MAX_BYTES = 64 * 1024;

// The account's first page loads only once the account has named its sign-in provider, as a page
// such as OpenCloud's starts a sign-in as soon as it loads.
static void askForSignInProvider(int accountTabId, const std::string& url)
{
    Poco::URI origin(url);
    origin.setUserInfo(std::string());
    origin.setPathEtc(std::string());
    origin.setHost(asciiHostOf(origin.getHost()));

    std::string accountOrigin = origin.toString();
    auto load = std::make_unique<AccountPageLoad>(accountTabId, Util::string_to_wide_string(url));

    auto lookUp = [load = std::move(load), accountOrigin = std::move(accountOrigin)]() mutable {
        ProcUtil::setThreadName("signinprovider");

        HttpLimits limits;
        limits.maxBodyBytes = PROVIDER_REPLY_MAX_BYTES;
        limits.deadline = std::chrono::steady_clock::now() + PROVIDER_LOOKUP_DEADLINE;

        // WebFinger comes first, so its reply wins over the discovery document.
        for (const std::string& lookup : Uri::signInProviderLookups(accountOrigin))
        {
            const HttpResult result = winHttpGetWithinSite(accountOrigin, lookup, PROVIDER_LOOKUP_STEP_TIMEOUT_SECONDS, limits);
            if (result.statusCode != 200)
            {
                LOG_DBG("A sign-in provider lookup got no usable response");
                continue;
            }

            const std::string provider = Uri::signInProviderOrigin(result.body);
            if (provider.empty())
                continue;

            try
            {
                load->signInProvider = originOf(Poco::URI(provider));
            }
            catch (const Poco::SyntaxException&)
            {
                LOG_WRN("A sign-in provider was ignored: it is not a valid URI");
                continue;
            }

            LOG_INF("The account names a sign-in provider");
            break;
        }

        const BOOL isPosted = PostMessageW(hiddenOwnerWindow, CODA_WM_LOADACCOUNTPAGE, reinterpret_cast<WPARAM>(load.get()), 0);
        if (!isPosted)
        {
            LOG_WRN("The account window's first page was not loaded: the app is closing");
            return;
        }

        load.release();
    };

    std::thread(std::move(lookUp)).detach();
}

static HANDLE copyEngineClipboardData(UINT format, const std::string& mimeType)
{
    // The clipboard is process-global (one shared clipboard for the desktop app), so read it
    // straight from the engine; no document is involved.
    std::vector<char> bytes;
    if (!office || !office->getGlobalClipboardData(mimeType.c_str(), bytes))
        return 0;

    HGLOBAL hMem;
    const void *src;
    size_t size;
    std::wstring wtemp;
    std::string temp;
    if (format == CF_UNICODETEXT && mimeType == "text/plain;charset=utf-8")
    {
        wtemp = Util::string_to_wide_string(std::string_view(bytes.data(), bytes.size()));
        src = wtemp.c_str();
        size = (wtemp.length() + 1) * 2;
    }
    else if (format == RegisterClipboardFormatW(L"HTML Format") && mimeType == "text/html")
    {
        temp = generate_html_format(std::string(bytes.data(), bytes.size()));
        src = temp.c_str();
        size = temp.length();
    }
    else
    {
        src = bytes.data();
        size = bytes.size();
    }
    hMem = GlobalAlloc(GMEM_MOVEABLE, size);
    if (hMem == NULL)
    {
        return 0;
    }
    void* dest = GlobalLock(hMem);
    if (dest == nullptr)
    {
        GlobalFree(hMem);
        return 0;
    }
    std::memcpy(dest, src, size);
    GlobalUnlock(hMem);

    return hMem;
}

static std::string MIME_type_for_clipboard_format(UINT format)
{
    if (format == CF_UNICODETEXT)
        return "text/plain;charset=utf-8";
    if (format == CF_HDROP)
        return "text/uri-list";

    auto name = get_clipboard_format_name(format);

    if (name == L"text/markdown" ||
        name == L"text/rtf" ||
        name == L"image/png" ||
        name == L"image/svg+xml")
        // Clipboard format names that are directly MIME types
        return Util::wide_string_to_string(name);
    else if (name == L"Markdown")
        return "text/markdown";
    else if (name == L"Star Embed Source (XML)")
        return "application/x-openoffice-embed-source-xml;windows_formatname=\"Star Embed Source (XML)\"";
    else if (name == L"Star Object Descriptor (XML)")
        return "application/x-openoffice-objectdescriptor-xml;windows_formatname=\"Star Object Descriptor (XML)\"";
    else if (name == L"PNG")
        return "image/png";
    else if (name == L"Rich Text Format")
        return "text/rtf";
    else if (name == L"HTML Format")
        return "text/html";
    else if (name == L"FileNameW")
        return "text/uri-list";

    return "";
}

static std::vector<int> clipboard_formats_for_MIME_type(const char* mimeType)
{
    std::vector<int> result;

    if (std::strcmp(mimeType, "text/plain;charset=utf-8") == 0)
        result.push_back(CF_UNICODETEXT);
    else if (std::strcmp(mimeType, "text/rtf") == 0)
        result.push_back(RegisterClipboardFormatW(L"Rich Text Format"));
    else if (std::strcmp(mimeType, "text/html") == 0)
        result.push_back(RegisterClipboardFormatW(L"HTML Format"));
    else if (std::strcmp(mimeType, "text/markdown") == 0)
    {
        result.push_back(RegisterClipboardFormatW(L"text/markdown"));
        result.push_back(RegisterClipboardFormatW(L"Markdown"));
    }
    else if (std::strcmp(mimeType, "image/png") == 0)
    {
        result.push_back(RegisterClipboardFormatW(L"image/png"));
        result.push_back(RegisterClipboardFormatW(L"PNG"));
    }
    else if (std::strcmp(mimeType, "application/x-openoffice-embed-source-xml;windows_formatname=\"Star Embed Source (XML)\"") == 0)
        result.push_back(RegisterClipboardFormatW(L"Star Embed Source (XML)"));
    else if (std::string(mimeType).starts_with("application/x-openoffice-objectdescriptor-xml;"))
        result.push_back(RegisterClipboardFormatW(L"Star Object Descriptor (XML)"));
    else if (std::strcmp(mimeType, "image/svg+xml;windows_formatname=\"image/svg+xml\"") == 0)
        result.push_back(RegisterClipboardFormatW(L"image/svg+xml"));

    return result;
}

/**
 * The clipboard provider the engine drives. On copy the engine advertises its formats through
 * advertise; on an external paste it reads the clipboard one format at a time. The callbacks
 * act on the process, not one window, so the one shared clipboard is reached from whichever
 * document is current.
 */

static void clipboardProviderAdvertise(std::span<const std::string> mimeTypes)
{
    // Delayed rendering needs a live window to own the clipboard and receive WM_RENDERFORMAT. Use
    // the hidden owner window, which lives for the whole app run. The clipboard is only rendered in
    // full (WM_RENDERALLFORMATS) when the app exits, not when an individual document window closes.
    if (!hiddenOwnerWindow)
        return;

    if (!try_open_clipboard(hiddenOwnerWindow))
        return;

    if (!EmptyClipboard())
    {
        CloseClipboard();
        return;
    }

    bool didSetData = false;

    for (const std::string& mimeType : mimeTypes)
    {
        auto formats = clipboard_formats_for_MIME_type(mimeType.c_str());
        if (formats.size() != 0)
        {
            for (auto const &format : formats)
                SetClipboardData(format, NULL);
            didSetData = true;
        }
    }

    if (didSetData)
        weOwnTheClipboard = true;

    CloseClipboard();
}

static bool clipboardProviderOwns()
{
    return weOwnTheClipboard;
}

static std::vector<std::string> clipboardProviderGetMimeTypes()
{
    // Reading needs no owner window, so open the clipboard for the current "task".
    //
    // (Task is an 16-bit Windows term still used in documentation for the clipboard API that is
    // basically unchanged since then. In current Windows, it means thread, more or less.)
    if (!try_open_clipboard(NULL))
        return {};

    UINT format = 0;

    std::vector<std::string> mimeTypes;
    std::set<std::string> doneMimeTypes;

    while ((format = EnumClipboardFormats(format)) != 0)
    {
        if (format == CF_UNICODETEXT)
        {
            mimeTypes.push_back("text/plain;charset=utf-8");
            doneMimeTypes.insert("text/plain;charset=utf-8");
        }
        else
        {
            auto mimeType = MIME_type_for_clipboard_format(format);

            if (mimeType != "" && doneMimeTypes.count(mimeType) == 0)
            {
                doneMimeTypes.insert(mimeType);
                mimeTypes.push_back(mimeType);
            }
        }
    }

    CloseClipboard();

    return mimeTypes;
}

// When the user copies files in Explorer, the clipboard holds the files as a CF_HDROP file list. It
// also holds the FileNameW format, which is the pathname of the first file only, in UTF-16 and
// followed by a null. The text/uri-list made from them holds the file: URI of each file, each
// followed by CRLF.
static bool getClipboardFilesAsUriList(std::vector<char>* pOutData)
{
    if (!try_open_clipboard(NULL))
        return false;

    std::vector<std::wstring> paths;
    if (HANDLE handle = GetClipboardData(CF_HDROP))
        paths = pathsInFileList(static_cast<HDROP>(handle));

    if (paths.empty())
    {
        if (HANDLE handle = GetClipboardData(RegisterClipboardFormatW(L"FileNameW")))
        {
            if (const wchar_t* wpath = (const wchar_t*)GlobalLock(handle))
            {
                // The block can be larger than the data in it, so the pathname ends at the first
                // null.
                std::wstring path(wpath, wcsnlen(wpath, GlobalSize(handle) / sizeof(wchar_t)));
                GlobalUnlock(handle);
                if (!path.empty())
                    paths.push_back(std::move(path));
            }
        }
    }
    CloseClipboard();

    if (paths.empty())
        return false;

    std::string uriList;
    for (const std::wstring& path : paths)
        uriList += pathToURI(Poco::Path(Util::wide_string_to_string(path))) + "\r\n";
    pOutData->assign(uriList.begin(), uriList.end());

    return true;
}

static bool clipboardProviderGetData(const char* pMimeType, std::vector<char>* pOutData)
{
    if (std::strcmp(pMimeType, "text/uri-list") == 0)
        return getClipboardFilesAsUriList(pOutData);

    auto formats = clipboard_formats_for_MIME_type(pMimeType);

    if (formats.size() == 0)
        return false;

    if (!try_open_clipboard(NULL))
        return false;

    for (const auto& format : formats)
    {
        HANDLE handle;

        if (format == CF_UNICODETEXT)
        {
            handle = GetClipboardData(format);
            if (!handle)
                continue;
            wchar_t* wtext = (wchar_t*)GlobalLock(handle);
            if (!wtext)
                continue;

            std::string text = Util::wide_string_to_string(std::wstring(wtext));
            GlobalUnlock(handle);
            (*pOutData).resize(text.length());
            std::memcpy((*pOutData).data(), text.c_str(), text.length());

            CloseClipboard();

            return true;
        }

        handle = GetClipboardData(format);
        if (!handle)
            continue;
        size_t size = GlobalSize(handle);
        const char* source = (const char*)GlobalLock(handle);
        if (!source)
            continue;
        std::string fragment;
        if (format == RegisterClipboardFormatW(L"HTML Format"))
        {
            fragment = get_html_clipboard_fragment(source).c_str();
            source = fragment.c_str();
            size = std::strlen(source);
        }
        (*pOutData).resize(size);
        std::memcpy((*pOutData).data(), source, size);
        GlobalUnlock(handle);
        CloseClipboard();

        return true;
    }

    CloseClipboard();
    return false;
}


// Install the process-global clipboard provider (declared in windows.hpp). After this the engine
// advertises formats on copy and reads the clipboard on paste through the callbacks above, using
// one shared clipboard for every document.
void install_clipboard_provider(COKit& kitOffice)
{
    office = &kitOffice;

    static COKitClipboardProvider provider{};
    provider.advertiseToPlatform = clipboardProviderAdvertise;
    provider.ownsClipboard = clipboardProviderOwns;
    provider.getMimeTypes = clipboardProviderGetMimeTypes;
    provider.getDataForMimeType = clipboardProviderGetData;
    kitOffice.installClipboardProvider(&provider);
}

// The engine asks the user for a file. Copy the details, hand them to the hidden owner
// window's thread, and let CODA_WM_SHOWFILEPICKER show the dialog there; the completion
// answers from the dialog result.
static void filePickerProviderPick(const char* pTitle, const COKitFilePickerFilter* pFilters,
                                   size_t nFilters,
                                   void (*pfnPicked)(void* pContext, const char* pUrl),
                                   void* pContext)
{
    auto request = std::make_unique<FilePickerRequest>();
    if (pTitle)
        request->title = Util::string_to_wide_string(pTitle);
    for (size_t i = 0; i < nFilters; ++i)
        request->filters.push_back({ Util::string_to_wide_string(pFilters[i].pName),
                                     Util::string_to_wide_string(pFilters[i].pWildcards) });
    request->pfnPicked = pfnPicked;
    request->pContext = pContext;

    PostMessageW(hiddenOwnerWindow, CODA_WM_SHOWFILEPICKER,
                 reinterpret_cast<WPARAM>(request.release()), 0);
}

// The engine asks where a new file goes, the chapter of a master document for example. As for an
// open-file pick, CODA_WM_SHOWFILEPICKER shows the save dialog on the hidden owner window's thread.
static void filePickerProviderPickSaveLocation(const char* pTitle, const char* pSuggestedUrl,
                                               const COKitFilePickerFilter* pFilters,
                                               size_t nFilters,
                                               void (*pfnPicked)(void* pContext, const char* pUrl),
                                               void* pContext)
{
    std::unique_ptr<FilePickerRequest> request = std::make_unique<FilePickerRequest>();
    if (pTitle)
        request->title = Util::string_to_wide_string(pTitle);
    for (size_t i = 0; i < nFilters; ++i)
        request->filters.push_back({ Util::string_to_wide_string(pFilters[i].pName),
                                     Util::string_to_wide_string(pFilters[i].pWildcards) });
    request->save = true;
    if (pSuggestedUrl)
        request->suggestedUri = pSuggestedUrl;
    request->pfnPicked = pfnPicked;
    request->pContext = pContext;

    PostMessageW(hiddenOwnerWindow, CODA_WM_SHOWFILEPICKER,
                 reinterpret_cast<WPARAM>(request.release()), 0);
}

void install_filepicker_provider(COKit& kitOffice)
{
    static COKitFilePickerProvider provider{};
    provider.pick = filePickerProviderPick;
    provider.pickSaveLocation = filePickerProviderPickSaveLocation;
    // The native picker gives the file the user picked, which a document may link to.
    provider.picksFilesInPlace = true;
    kitOffice.installFilePickerProvider(&provider);
}

void materialize_clipboard_formats()
{
    static bool beenHere = false;

    if (beenHere)
        return;

    beenHere = true;

    if (GetClipboardOwner() == hiddenOwnerWindow)
    {
        if (try_open_clipboard(hiddenOwnerWindow))
        {
            // Collect the promised formats first, then render each. Do not probe with
            // GetClipboardData here(): on a still-promised format it would send
            // WM_RENDERFORMAT again. Re-setting an already-rendered format is harmless.
            std::vector<UINT> formats;
            UINT format = 0;
            while ((format = EnumClipboardFormats(format)) != 0)
                formats.push_back(format);
            for (UINT f : formats)
            {
                std::string mimeType = MIME_type_for_clipboard_format(f);
                if (mimeType.empty())
                    continue;
                HANDLE hData = copyEngineClipboardData(f, mimeType);
                if (hData)
                    SetClipboardData(f, hData);
            }
            CloseClipboard();
        }
    }
}

// Closes the tab's document in the in-process kit.
static void endLocalSession(DocumentTab& data)
{
    // Close the existing fakesocket
    if (data.fakeClientFd != -1)
    {
        fakeSocketClose(data.fakeClientFd);
        data.fakeClientFd = -1;
    }

    // Close the existing forwarding thread
    if (data.app2js.joinable()) {
        fakeSocketClose(data.closeNotificationPipeForForwardingThread[0]);
        data.app2js.join();
    }
    DocumentData::deallocate(data.appDocId);
    forgetPageSave(data);
}

static std::string remoteCopyPathPrefix()
{
    return FileUtil::getSysTempDirectoryPath() + "\\coda-remote-";
}

// Writes the remote document to a temporary file and returns its path.
static void writeRemoteDocFile(DocumentTab& data, int id, const std::string& arguments)
{
    if (data.mode != DocumentMode::CLOUD_ACCOUNT)
    {
        LOG_WRN("A remote document was not written: the call is not from an account window");
        postReplyToCall(data.hWnd, data.tabId, id, std::string());
        return;
    }

    std::string name;
    std::string base64;
    try
    {
        const auto values = Poco::JSON::Parser().parse(arguments).extract<Poco::JSON::Array::Ptr>();
        name = values->getElement<std::string>(0);
        base64 = values->getElement<std::string>(1);
    }
    catch (const Poco::Exception&)
    {
        LOG_WRN("A remote document was not written: the call has no name and bytes");
        postReplyToCall(data.hWnd, data.tabId, id, std::string());
        return;
    }

    // The engine picks its import filter by the extension, which is
    // the only part of the integrator's name that goes into the path.
    const std::string extension = FileUtil::extractFileExtension(name);
    if (!FileUtil::isPlainExtension(extension))
    {
        LOG_WRN("A remote document was not written: the name has no plain extension");
        postReplyToCall(data.hWnd, data.tabId, id, std::string());
        return;
    }

    if (!FileExtensions::isDocumentExtension(extension))
    {
        LOG_WRN("A remote document was not written: ." << extension << " is not a document type");
        postReplyToCall(data.hWnd, data.tabId, id, std::string());
        return;
    }

    const std::string path = remoteCopyPathPrefix() + Util::rng::getFilename(6) + "." + extension;
    const std::string bytes = Util::base64Decode(base64);
    std::ofstream stream;

    FileUtil::openFileToOFStream(path, stream, std::ios_base::out | std::ios_base::binary);
    stream.write(bytes.data(), bytes.size());
    stream.close();
    if (!stream)
    {
        LOG_ERR("A remote document was not written: its local copy could not be written");
        postReplyToCall(data.hWnd, data.tabId, id, std::string());
        return;
    }

    // A reload, or another document in the same window, ends the earlier document first.
    endLocalSession(data);
    if (!data.remoteCopyPath.empty())
        FileUtil::removeFile(data.remoteCopyPath);

    data.fakeClientFd = fakeSocketSocket();
    data.appDocId = generate_new_app_doc_id();
    DocumentData::get(data.appDocId).inEditorFrame = true;
    DocumentData::get(data.appDocId).remoteOrigin = data.editorFrameOrigin;
    data.filenameAndUri = { name, pathToURI(Poco::Path(path)) };
    data.remoteCopyPath = path;
    SetWindowTextW(data.hWnd, windowTitleForTab(data).c_str());
    postReplyToCall(data.hWnd, data.tabId, id, path);
}

// Returns the bytes of the document's local copy in base64.
static void readLocalDocBytes(const DocumentTab& data, int id)
{
    std::ifstream stream;
    FileUtil::openFileToIFStream(fileUriToWindowsPath(data.filenameAndUri.uri), stream,
                                 std::ios_base::in | std::ios_base::binary);
    if (!stream.is_open())
    {
        LOG_ERR("The local copy of a remote document cannot be read");
        postReplyToCall(data.hWnd, data.tabId, id, std::string());
        return;
    }

    const std::string bytes((std::istreambuf_iterator<char>(stream)),
                            std::istreambuf_iterator<char>());
    postReplyToCall(data.hWnd, data.tabId, id, Util::base64Encode(bytes));
}

// The editor frame went away. Its unsaved edits, or a save the server does not have yet, are only
// in the engine, so a box asks the user to save the document on this computer.
static void askToSaveLocally(int tabId, bool hasUploadPending)
{
    DocumentTab* data = findTab(tabId);
    if (!data)
    {
        LOG_DBG("The document of a gone editor frame closed before it was saved");
        return;
    }

    const bool hasEdits = data->isModified || hasUploadPending;
    if (!hasEdits || data->readyToClose)
    {
        LOG_DBG("The editor frame went away with nothing to save");
        return;
    }

    if (data->fakeClientFd == -1)
    {
        LOG_DBG("The editor frame went away after its document was closed");
        return;
    }

    const std::wstring title = translate("QObject", "Changes not saved");
    const std::wstring text = translate("QObject",
        "The document closed before your latest changes could reach the server. They are still "
        "here. Save them on this computer, then upload the file to the server.");
    const std::wstring saveLocally = translate("QObject", "Save Locally...");
    const TASKDIALOG_BUTTON button = { IDOK, saveLocally.c_str() };

    // With one button and no TDF_ALLOW_DIALOG_CANCELLATION, the box has no way to cancel.
    TASKDIALOGCONFIG box{};
    box.cbSize = sizeof(box);
    box.hwndParent = data->hWnd;
    box.pszWindowTitle = title.c_str();
    box.pszMainIcon = TD_WARNING_ICON;
    box.pszContent = text.c_str();
    box.cButtons = 1;
    box.pButtons = &button;

    const int appDocId = data->appDocId;
    TaskDialogIndirect(&box, nullptr, nullptr, nullptr);

    // The window can close, or open another document, while the box is open.
    data = findTab(tabId);
    if (!data || data->appDocId != appDocId)
    {
        LOG_WRN("The unsaved edits of a gone editor frame were lost: the document closed");
        return;
    }

    LOG_INF("The editor frame went away with unsaved edits");
    auto saveAs = wil::make_cotaskmem_string(L"MSG uno .uno:SaveAs");
    processMessage(*data, saveAs);
}

// The arguments are a JSON array with the path, like ["device-desktop.css"].
static void getBundledFile(const DocumentTab& data, int id, const std::string& arguments)
{
    std::string name;
    try
    {
        const auto values = Poco::JSON::Parser().parse(arguments).extract<Poco::JSON::Array::Ptr>();
        name = values->getElement<std::string>(0);
    }
    catch (const Poco::Exception&)
    {
        LOG_WRN("A bundled file was not read: the call has no path");
        postReplyToCall(data.hWnd, data.tabId, id, std::string());
        return;
    }

    const Poco::StringTokenizer tokens(name, "/");
    const std::vector<std::string> segments(tokens.begin(), tokens.end());
    const std::string path = bundledFilePath(segments);
    if (path.empty())
    {
        LOG_WRN("A bundled file was not read: its path leads out of the folder");
        postReplyToCall(data.hWnd, data.tabId, id, std::string());
        return;
    }

    // TODO: readFile fails for a file over 256 KiB, and the page then gets an
    // empty reply. It should not, at least in this case.
    std::string text;
    if (FileUtil::readFile(path, text) < 0)
    {
        LOG_DBG("'" << name << "' could not be read from CODA's bundled folder");
        postReplyToCall(data.hWnd, data.tabId, id, std::string());
        return;
    }

    postReplyToCall(data.hWnd, data.tabId, id, text);
}

static void processMessage(DocumentTab& data, wil::unique_cotaskmem_string& message)
{
    std::wstring s(message.get());
    LOG_TRC(COOLProtocol::getAbbreviatedMessage(Util::wide_string_to_string(s)));
    if (s.starts_with(L"MSG "))
    {
        s = s.substr(4);
        if (s == L"HULLO")
        {
            // If displaying the starter screen, do nothing
            if (data.mode == DocumentMode::STARTER)
                return;

            if (data.fakeClientFd == -1)
            {
                LOG_WRN("HULLO was ignored: no document is open yet");
                return;
            }

            // A HULLO while the connection is up comes from a reload of the page.
            if (data.app2js.joinable())
            {
                // The document stays loaded while it has no session.
                if (auto broker = findBrokerByMobileAppDocId(data.appDocId))
                    broker->setDetached(true);

                // This wakes app2js, which closes the old socket and exits.
                fakeSocketClose(data.closeNotificationPipeForForwardingThread[0]);
                data.app2js.join();
                data.fakeClientFd = fakeSocketSocket();
                forgetPageSave(data);
                LOG_INF("HULLO: rejoining appDocId " << data.appDocId << " after a reload");
            }

            do_hullo_handling_things(data);
        }
        else if (s == L"crashReportDone" || s == L"crashReportDone dontask")
        {
            // The prompt is closed: the dump goes with the handled ones (a sent one already has).
            if (!pendingCrashDump.empty())
                CrashReport::markHandled(pendingCrashDump);
            pendingCrashDump.clear();
            if (s == L"crashReportDone dontask")
                CrashReport::setDontAsk();
        }
        else if (s == L"FILEDRAGENTER")
        {
            // A drag carrying files has arrived over the web view. Take the drop away from the web
            // view, so that the app gets to see what was dropped. Repeats while the drag is still
            // in the part of the window the web view has, and stop once the overlay is up.
            if (WindowState* window = findWindow(data.hWnd))
                showDropOverlay(*window);
        }
        else if (s == L"BYE" && data.mode == DocumentMode::CLOUD_ACCOUNT)
        {
            // The editor closed its document, and the account window stays, as on the Mac.
            LOG_INF("The editor frame closed appDocId " << data.appDocId);
            endLocalSession(data);
            data.isModified = false;
        }
        else if (s == L"BYE" || s == L"CLOSE_WINDOW")
        {
            // The page is done with its document, so its tab goes. The close of the tab
            // says the goodbye, once.
            data.readyToClose = true;
            PostMessageW(data.hWnd, CODA_WM_CLOSETAB, (WPARAM)data.tabId, 0);
        }
        else if (s == L"CLOSE_CANCELLED")
        {
            // The user kept the document, so the window it is in stays. Other windows that are
            // closing still go.
            if (WindowState* window = findWindow(data.hWnd))
                window->closingAll = false;
        }
        else if (s == L"DISCARD_DRAFT")
        {
            // The user does not keep the draft, or it holds nothing. The page asks for the close
            // of its tab next.
            discardDraft(data);
        }
        else if (s == L"SAVEAS_AND_CLOSE")
        {
            // The page asked for the Save As of its draft just before this, and the tab closes
            // once the draft is saved. When that Save As has ended already, the tab still holds
            // a draft only if nothing was saved.
            data.closeWaitsForSaveAs = true;
            if (!data.draftSaveAsInFlight)
                draftSaveAsEnded(data, data.mode != DocumentMode::NEW);
        }
        else if (s == L"switchToServerMode")
        {
            // The page now edits on the COOL server, so the local document is closed.
            if (data.mode == DocumentMode::CLOUD_ACCOUNT && data.app2js.joinable())
                endLocalSession(data);
        }
        else if (s == L"EDITMODE on" || s == L"EDITMODE off")
        {
            data.isInEditMode = s == L"EDITMODE on";
            updateRestartRegistration();
        }
        else if (s == L"READONLYNOTICEDISMISSED")
        {
            // The tab passes this on to each page it loads for the document from now on.
            data.readOnlyNoticeDismissed = true;
        }
        else if (s.starts_with(L"REMOTEUNSAVED "))
        {
            const bool hasUploadPending = s.ends_with(L"uploadpending=1");
            PostMessageW(hiddenOwnerWindow, CODA_WM_ASKSAVELOCALLY, data.tabId, hasUploadPending);
        }
        else if (s == L"SAVESTARTED" || s == L"SAVECOMPLETED" || s == L"SAVEFAILED")
        {
            // The message does not go on to wsd.
            if (s == L"SAVESTARTED")
                data.saveInFlight = true;
            else
                pageSaveEnded(data, s == L"SAVECOMPLETED");
        }
        else if (s == L"RECOVEREDSAVED")
        {
            // The page saved a recovered document to its own file, and keeps it open.
            RecoveredDocuments::endReopeningIfDecided();
            pageSaveEnded(data, true);
        }
        else if (s == L"SAVEFAILED prompt")
        {
            // The page is about to prompt about the failed save.
            saveEnded(data, false);
            showTabForPrompt(data);
        }
        else if (s == L"BRING_TO_FRONT")
        {
            // The page is about to prompt before the document closes.
            showTabForPrompt(data);
        }
        else if (s == L"EXIT_TEST")
        {
            // The end of an automated test run. Every window closes, as for File > Quit, and the
            // application exits.
            quit_application();
        }
        else if (s == L"PRINT")
        {
            do_print(data.appDocId);
        }
        else if (s.starts_with(L"TEXTCLIPBOARD "))
        {
            // A plain-text copy from the web UI (for example the About dialog), not document
            // content, so it does not go through the engine's clipboard. Own it with the same
            // hidden window the provider uses, so no document window ever owns the clipboard.
            std::wstring text = s.substr(14);
            if (try_open_clipboard(hiddenOwnerWindow))
            {
                EmptyClipboard();
                HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, (text.size() + 1) * sizeof(wchar_t));
                if (hMem)
                {
                    memcpy(GlobalLock(hMem), text.c_str(), (text.size() + 1) * sizeof(wchar_t));
                    GlobalUnlock(hMem);
                    SetClipboardData(CF_UNICODETEXT, hMem);
                }
                CloseClipboard();
            }
        }
        else if (s.starts_with(L"TABTHUMBNAIL "))
        {
            // An image of what the document shows, as a "data:image/png;base64," URL. Anything
            // else is ignored.
            const std::string dataUrl = Util::wide_string_to_string(s.substr(13));
            constexpr std::string_view prefix = "data:image/png;base64,";
            if (!dataUrl.starts_with(prefix))
                return;
            std::string png = Util::base64Decode(dataUrl.substr(prefix.size()));
            if (png.empty())
                return;

            // The strip only needs to know that a tab has an image, so later images skip the
            // push.
            const bool isFirstThumbnail = data.thumbnailPng.empty();
            data.thumbnailPng = std::move(png);
            WindowState* window = findWindow(data.hWnd);
            if (isFirstThumbnail && window)
                pushTabsToStrip(*window);
            if (hoverCard.tabId == data.tabId && IsWindowVisible(hoverCard.hWnd))
                showHoverCard();
        }
        else if (s.starts_with(L"REMOTEBOOTSTRAPFAILED "))
        {
            // The integrator's page stays, and only the editor frame shows the failure.
            if (!data.editorFrame)
            {
                LOG_WRN("A remote bootstrap failure was not shown: there is no editor frame");
                return;
            }

            LOG_ERR("The remote bootstrap failed in the editor frame");

            std::string server = "the Collabora Office for Web server";
            if (!data.editorFormUrl.empty())
                server = originOf(Poco::URI(data.editorFormUrl));

            const std::string error =
                Util::wide_string_to_string(s.substr(strlen("REMOTEBOOTSTRAPFAILED ")));
            const std::string notOpened = "Could not open the document from " + server + ".";
            const std::string reason = "Details: " + error;

            const std::string script = FailurePage::script("Cannot open remote document",
                                                           { notOpened, reason });

            PostMessageW(data.hWnd, CODA_WM_EXECUTESCRIPT, (WPARAM)_strdup(script.c_str()),
                         (LPARAM)data.tabId);
        }
        else if (s.starts_with(L"HYPERLINK "))
        {
            do_open_hyperlink(data.hWnd, s.substr(10));
        }
        else if (s == L"LICENSE")
        {
            std::wstring licensePath = Util::string_to_wide_string(app_installation_path + "..\\LICENSE.html");
            ShellExecuteW(nullptr, L"open", licensePath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }
        else if (s == L"EXCHANGEMONITORS")
        {
            exchangeMonitors(data);
        }
        else if (s.starts_with(L"FULLSCREENPRESENTATION "))
        {
            WindowState* window = findWindow(data.hWnd);
            if (!window)
                return;

            window->isPresFullScreen = s.substr(23) == L"true";
            if (window->isPresFullScreen)
                arrangePresentationWindows(data);
            else
                leave_full_screen(*window);
        }
        else if (s == L"OPENSETTINGS" || s.starts_with(L"OPENSETTINGS "))
        {
            if (!data.editorFrame)
            {
                LOG_WRN("OPENSETTINGS was ignored: it is not from an editor frame");
                return;
            }

            openSettingsWindow(data, s.size() > strlen("OPENSETTINGS ")
                                         ? s.substr(strlen("OPENSETTINGS "))
                                         : std::wstring());
        }
        else if (s == L"SYNCSETTINGS")
        {
            syncSettingsToPage(data);
        }
        else if (s.starts_with(L"UPLOADSETTINGS "))
        {
            uploadAndApplySettings(Util::wide_string_to_string(s.substr(strlen("UPLOADSETTINGS "))));
        }
        else if (s.starts_with(L"DELETESETTINGS "))
        {
            deleteAndApplySettings(Util::wide_string_to_string(s.substr(strlen("DELETESETTINGS "))));
        }
        else if (s.starts_with(L"SETUIZOOM "))
        {
            int percent = 0;
            try
            {
                percent = std::stoi(s.substr(strlen("SETUIZOOM ")));
            }
            catch (const std::exception&)
            {
                LOG_ERR("Invalid user interface zoom: " << Util::wide_string_to_string(s));
                return;
            }
            Desktop::setUIZoomPercent(percent);
            // The zoom is a preference of the whole app, so every open window follows it at once.
            for (auto& i : documentTabs)
            {
                if (i.second.webViewController)
                    applyUIZoom(i.second.webViewController.get());

                const HWND signInWnd = i.second.signInWnd;
                if (!signInWnd)
                    continue;

                const SignInWindow* signIn = signInWindowOf(signInWnd);
                if (signIn->controller)
                    applyUIZoom(signIn->controller.get());
            }
        }
        else if (s == L"OPENSECONDARYVIEW")
        {
            openSecondaryView(data);
        }
        else if (s.starts_with(L"SETDARKMODE "))
        {
            Desktop::setDarkMode(s.substr(strlen("SETDARKMODE ")) == L"true");
            applyTitleBarThemeToAllWindows();

            // The tab strip is a page of its own and follows along.
            for (auto& i : windows)
                notifyStrip(i.second, "themeChanged", currentStripTheme());
        }
        else if (s.starts_with(L"COMMANDSTATECHANGED "))
        {
            Poco::JSON::Object::Ptr object;
            if (!JsonUtil::parseJSON(Util::wide_string_to_string(s), object))
                return;

            if (object->optValue<std::string>("commandName", std::string()) !=
                ".uno:ModifiedStatus")
                return;

            const bool modified =
                object->optValue<std::string>("state", std::string()) == "true";
            if (modified == data.isModified)
                return;

            // The tab shows a document with unwritten changes differently. A document whose
            // changes have just reached its file can lose its WebView2 now.
            data.isModified = modified;
            if (WindowState* window = findWindow(data.hWnd))
            {
                pushTabsToStrip(*window);
                if (!modified)
                    scheduleLiveViewLimit(*window, LIVE_VIEW_LIMIT_DELAY);
            }
        }
        else if (s.starts_with(L"downloadas "))
        {
            // "downloadas name=document.rtf id=export format=rtf options="
            auto const ns = Util::wide_string_to_string(s);
            auto const tokens = StringVector::tokenize(ns);
            std::string name;
            if (!COOLProtocol::getTokenString(tokens, "name", name))
            {
                LOG_ERR("No name parameter in message '" << ns << "'");
                return;
            }
            auto dot = name.find_last_of('.');
            if (dot == std::string::npos || dot == name.length() - 1)
            {
                LOG_ERR("No file name extension in '" << ns << "'");
                return;
            }
            auto const extension = name.substr(dot + 1);
            auto const basename = data.filenameAndUri.filename.substr(
                0, data.filenameAndUri.filename.find_last_of('.'));
            auto filenameAndUri = fileSaveDialog(data.hWnd, basename + "." + extension,
                                                 "",
                                                 {
                                                     {
                                                         Util::string_to_wide_string(extension).c_str(),
                                                         Util::string_to_wide_string("*." + extension).c_str()
                                                     }
                                                 });

            if (filenameAndUri.filename != "")
                DocumentData::get(data.appDocId).loKitDocument->saveAs(filenameAndUri.uri.c_str(), extension.c_str(), nullptr);
        }
        else if (s.starts_with(L"exportfile "))
        {
            // "exportfile url=file:///C:/Users/.../tmp/image.png"
            auto const ns = Util::wide_string_to_string(s);
            auto const tokens = StringVector::tokenize(ns);
            std::string fileUrl;
            if (!COOLProtocol::getTokenString(tokens, "url", fileUrl))
            {
                LOG_ERR("No url parameter in message '" << ns << "'");
                return;
            }

            // The paths are UTF-8, and a narrow path names a file in the ANSI code page on Windows,
            // so the file calls get the paths as wide strings.
            const std::string srcPath = fileUriToWindowsPath(fileUrl);
            const std::wstring wideSrcPath = Util::string_to_wide_string(srcPath);

            if (!std::filesystem::exists(wideSrcPath))
            {
                LOG_ERR("exportfile: source file not found: " << srcPath);
                return;
            }

            auto const extension = Poco::Path(srcPath).getExtension();
            auto filenameAndUri = fileSaveDialog(data.hWnd, "image." + extension,
                                                 "",
                                                 {
                                                     {
                                                         Util::string_to_wide_string(extension).c_str(),
                                                         Util::string_to_wide_string("*." + extension).c_str()
                                                     }
                                                 });

            if (filenameAndUri.filename != "")
            {
                const std::string destPath = fileUriToWindowsPath(filenameAndUri.uri);
                std::error_code ec;
                std::filesystem::copy_file(wideSrcPath, Util::string_to_wide_string(destPath),
                                           std::filesystem::copy_options::overwrite_existing, ec);
                if (ec)
                    LOG_ERR("exportfile: failed to copy to '" << destPath << "': " << ec.message());
                else
                    LOG_INF("exportfile: saved image to " << destPath);
            }
        }
        else if (s.starts_with(L"extensionsavefile "))
        {
            // A JS extension (see browser Control.Extension.ts) generated a file
            // - e.g. LibreLogo's PICTURE "x.svg" export - and asked to save it.
            // The bytes travel base64 in the message; decode them and write to
            // the user's chosen path, reusing the exportfile save dialog.
            auto const ns = Util::wide_string_to_string(s);
            auto const tokens = StringVector::tokenize(ns);
            std::string encodedName, base64;
            COOLProtocol::getTokenString(tokens, "name", encodedName);
            if (!COOLProtocol::getTokenString(tokens, "data", base64))
            {
                LOG_ERR("extensionsavefile: no data= in message '" << ns << "'");
                return;
            }
            std::string name;
            Poco::URI::decode(encodedName, name);
            if (name.empty())
                name = "file";

            // Decode the base64 payload.
            DWORD cbBinary = 0;
            if (!CryptStringToBinaryA(base64.c_str(), static_cast<DWORD>(base64.size()),
                                      CRYPT_STRING_BASE64, nullptr, &cbBinary, nullptr, nullptr))
            {
                const DWORD error = GetLastError();
                LOG_ERR("extensionsavefile: base64 decode sizing failed: "
                        << Util::win32ErrorName(error));
                return;
            }
            std::vector<BYTE> bytes(cbBinary);
            if (!CryptStringToBinaryA(base64.c_str(), static_cast<DWORD>(base64.size()),
                                      CRYPT_STRING_BASE64, bytes.data(), &cbBinary, nullptr, nullptr))
            {
                const DWORD error = GetLastError();
                LOG_ERR("extensionsavefile: base64 decode failed: " << Util::win32ErrorName(error));
                return;
            }

            auto const extension = Poco::Path(name).getExtension();
            auto filenameAndUri = fileSaveDialog(
                data.hWnd, Poco::Path(name).getFileName(), "",
                extension.empty()
                    ? std::vector<COMDLG_FILTERSPEC>{}
                    : std::vector<COMDLG_FILTERSPEC>{
                          { Util::string_to_wide_string(extension).c_str(),
                            Util::string_to_wide_string("*." + extension).c_str() } });

            if (filenameAndUri.filename != "")
            {
                const std::string destPath = fileUriToWindowsPath(filenameAndUri.uri);
                std::ofstream out;
                FileUtil::openFileToOFStream(destPath, out, std::ios::out | std::ios::trunc);
                if (!out || !out.write(reinterpret_cast<const char*>(bytes.data()), bytes.size()))
                    LOG_ERR("extensionsavefile: failed to write '" << destPath << "'");
                else
                    LOG_INF("extensionsavefile: saved " << destPath);
            }
        }
        else if (s.starts_with(L"loaddocument "))
        {
            // "loaddocument url=file:///path/to/file.ext"
            auto const ns = Util::wide_string_to_string(s);
            auto const tokens = StringVector::tokenize(ns);
            std::string url;
            if (!COOLProtocol::getTokenString(tokens, "url", url))
            {
                LOG_ERR("No url parameter in message '" << ns << "'");
                return;
            }
            // The document of a draft is in a file of the user now, so the draft goes.
            const bool wasDraft = data.mode == DocumentMode::NEW;
            discardDraft(data);
            endLocalSession(data);

            data.fakeClientFd = fakeSocketSocket();
            data.appDocId = generate_new_app_doc_id();
            auto path = Poco::URI(url).getPath();
            auto lastSlash = path.find_last_of('/');
            auto filename = path.substr(lastSlash + 1);
            data.filenameAndUri = { filename, Poco::URI(url).toString() } ;
            if (wasDraft)
                data.mode = DocumentMode::EDIT;
            recentFiles.add(data.filenameAndUri.uri);
            updateRestartRegistration();
            data.docType = FileExtensions::docTypeFromFilename(filename);
            data.isModified = false;
            data.readyToClose = false;
            data.docUnloadingRetries = 0;
            RecoveredDocuments::endReopeningIfDecided();
            // A close that waited for the Save As of the draft goes on.
            if (wasDraft)
                draftSaveAsEnded(data, true);

            // Connect to COOLWSD
            int rc = fakeSocketConnect(data.fakeClientFd, coolwsd_server_socket_fd);
            if (rc == -1)
            {
                LOG_ERR("loaddocument: failed to connect fakesocket");
                return;
            }

            createAndStartMessagePumpThread(data);

            // Send the initial message with the new file URL and appDocId
            std::string message(data.filenameAndUri.uri + " " + std::to_string(data.appDocId));
            fakeSocketWriteQueue(data.fakeClientFd, message.c_str(), message.size());

            // Update window title and tab with new filename
            if (WindowState* window = findWindow(data.hWnd))
            {
                if (window->activeTabId == data.tabId)
                    SetWindowTextW(data.hWnd, windowTitleForTab(data).c_str());
                pushTabsToStrip(*window);
            }
        }
        else if (s == L"uno .uno:Open")
        {
            auto openResult = fileOpenDialog(
                data.hWnd,
                L"",
                { { L"",
                    L"*.odt;*.fodt;*.docx;*.docm;*.doc;*.rtf;*.txt;*.md;*.ods;*.fods;*.xlsx;*.xlsm;*.xls;*.odp;*.fodp;*.pptx;*.pptm;*.ppsx;*.ppt;*.pdf" },
                  { L"", L"*.*" } },
                true);
            if (openResult.size() > 0)
            {
                for (const auto& i: openResult)
                    filenamesAndUrisToOpen.push_back(i);

                load_next_document();

                // The picked document opens in a tab of its own; return the
                // originating document to its document view, and close the
                // starter it was picked from.
                if (data.mode != DocumentMode::STARTER)
                    PostMessageW(data.hWnd, CODA_WM_EXECUTESCRIPT,
                                 (WPARAM)_strdup("window.app?.map?.backstageView?.returnToDocumentView()"),
                                 (LPARAM)data.tabId);
                else
                {
                    // The document opens before the starter closes, and the strip shows the
                    // document in place of the starter.
                    data.leavingStrip = true;
                    PostMessageW(data.hWnd, CODA_WM_CLOSETAB, (WPARAM)data.tabId, 0);
                }
            }
        }
        else if (s == L"uno .uno:SaveAs" || s.starts_with(L"uno .uno:SaveAs "))
        {
            // The page can name the format that the dialog starts with, as in
            // "uno .uno:SaveAs format=docx label=...". It does that for the save of a draft.
            std::string wantedFormat;
            COOLProtocol::getTokenString(StringVector::tokenize(Util::wide_string_to_string(s)),
                                         "format", wantedFormat);
            wantedFormat = Util::toLower(wantedFormat);

            auto loKitDoc = DocumentData::get(data.appDocId).loKitDocument;
            const COKitDocumentType docType = loKitDoc->getDocumentType();
            auto formats = getSaveAsFormats(docType);
            const auto typeOf = [&formats](const std::string& extension)
            {
                const std::wstring pattern = Util::string_to_wide_string("*." + extension);
                const auto match = std::find_if(formats.begin(), formats.end(),
                                                [&](const COMDLG_FILTERSPEC& format)
                                                { return pattern == format.pszSpec; });
                return static_cast<size_t>(match - formats.begin());
            };

            // The dialog starts with the name and the file type of the document. A type that
            // is not in the list for this kind of document is added to the end of it.
            std::string currentName = data.filenameAndUri.filename;
            const auto currentDot = currentName.find_last_of('.');
            std::wstring currentLabel, currentPattern;
            size_t typeIndex = 0;
            if (currentDot != std::string::npos && currentDot < currentName.length() - 1)
            {
                std::string extension = Util::toLower(currentName.substr(currentDot + 1));
                if (!wantedFormat.empty() && typeOf(wantedFormat) < formats.size())
                {
                    extension = wantedFormat;
                    currentName = currentName.substr(0, currentDot + 1) + extension;
                }
                currentPattern = Util::string_to_wide_string("*." + extension);
                typeIndex = typeOf(extension);
                if (typeIndex == formats.size())
                {
                    currentLabel = Util::string_to_wide_string(extension);
                    for (wchar_t& c : currentLabel)
                        c = std::towupper(c);
                    formats.push_back({ currentLabel.c_str(), currentPattern.c_str() });
                }
            }

            const int tabId = data.tabId;
            if (data.mode == DocumentMode::NEW)
                data.draftSaveAsInFlight = true;

            // A file in the drafts folder is deleted without asking the user: when its draft is
            // discarded, or at the next start of the app once it is marked.
            FilenameAndUri filenameAndUri;
            for (;;)
            {
                filenameAndUri = fileSaveDialog(data.hWnd, currentName, "", formats, typeIndex);
                if (filenameAndUri.filename == "" ||
                    !drafts::contains(fileUriToWindowsPath(filenameAndUri.uri)))
                    break;
                MessageBoxW(data.hWnd,
                            translate("QObject", "This folder holds the drafts and is cleaned up "
                                                 "automatically. Choose another location.")
                                .c_str(),
                            translate("QObject", "Save Document").c_str(),
                            MB_OK | MB_ICONWARNING);
            }

            // The tab can close while the dialog is open.
            if (findTab(tabId) != &data)
                return;

            const auto cancelled = [&data]
            {
                draftSaveAsEnded(data, false);
                PostMessageW(data.hWnd, CODA_WM_EXECUTESCRIPT,
                             (WPARAM)_strdup("window.app?.map?.fire('saveascancelled')"),
                             (LPARAM)data.tabId);
            };
            if (filenameAndUri.filename == "")
                cancelled();
            else
            {
                auto dot = filenameAndUri.filename.find_last_of('.');
                if (dot == std::string::npos || dot == filenameAndUri.filename.length() - 1)
                {
                    LOG_ERR("No file name extension in '" << filenameAndUri.filename << "'");
                    cancelled();
                    return;
                }
                std::string saveUri = filenameAndUri.uri;
                std::string takeOwnershipToken;
                // A recovered document saved to its own file stays loaded.
                if (recoveredDocument(data.filenameAndUri.uri) &&
                    Util::iequal(fileUriToWindowsPath(saveUri),
                                 fileUriToWindowsPath(data.filenameAndUri.uri)))
                {
                    saveUri = data.filenameAndUri.uri;
                    takeOwnershipToken = " takeownership=true";
                }
                // Send saveas command to COOLWSD with the selected format
                std::string saveasCmd = "saveas url=" + saveUri +
                    " format=" + filenameAndUri.filename.substr(dot + 1) + takeOwnershipToken +
                    " options=";
                fakeSocketWriteQueue(data.fakeClientFd, saveasCmd.c_str(), saveasCmd.size());
            }
        }
        else if (s == L"uno .uno:CloseWin")
        {
            PostMessageW(data.hWnd, CODA_WM_CLOSETAB, (WPARAM)data.tabId, 0);
        }
        else if (s == L"uno .uno:Quit")
        {
            quit_application();
        }
        else if (s.starts_with(L"newdoc "))
        {
            auto const ns = Util::wide_string_to_string(s);
            auto const tokens = StringVector::tokenize(ns);
            std::string typeToken, templateToken, basenameToken;
            if (!COOLProtocol::getTokenString(tokens, "type", typeToken))
            {
                LOG_ERR("No type parameter in message '" << ns << "'");
                return;
            }
            if (!COOLProtocol::getTokenString(tokens, "basename", basenameToken))
            {
                LOG_ERR("No basename parameter in message '" << ns << "'");
                return;
            }
            DocumentType type;
            if (typeToken == "writer")
                type = DocumentType::TEXT;
            else if (typeToken == "calc")
                type = DocumentType::SPREADSHEET;
            else if (typeToken == "impress")
                type = DocumentType::PRESENTATION;
            else if (typeToken == "draw")
                type = DocumentType::DRAWING;
            else
                fatal("Unexpected type in newdoc message");

            // This might leave templateToken empty if it is an old-style newdoc message with just
            // the type parameter.
            COOLProtocol::getTokenString(tokens, "template", templateToken);
            const std::string newDocument = new_document(type, templateToken, basenameToken);
            // The document opens before the starter closes, and the strip shows the document in
            // place of the starter.
            if (data.mode == DocumentMode::STARTER)
                data.leavingStrip = true;
            if (!newDocument.empty())
            {
                const Poco::Path path(newDocument);
                openCOOLWindow({ path.getFileName(), pathToURI(path) }, DocumentMode::NEW, nullptr);
            }
            if (data.mode == DocumentMode::STARTER)
                PostMessageW(data.hWnd, CODA_WM_CLOSETAB, (WPARAM)data.tabId, 0);
        }
        else if (s.starts_with(L"openremote "))
        {
            // "openremote <url> account=<id>"
            const StringVector tokens = StringVector::tokenize(Util::wide_string_to_string(s));
            if (tokens.size() < 2)
            {
                LOG_WRN("An account was not opened: the message names no address");
                return;
            }

            std::string accountId;
            COOLProtocol::getTokenString(tokens, "account", accountId);
            openAccountWindow(tokens[1], accountId);
        }
        else if (s.starts_with(L"opendoc "))
        {
            auto const ns = Util::wide_string_to_string(s);
            auto const tokens = StringVector::tokenize(ns);

            // Despite the name, the "file" parameter in the opendoc message is a file: URI, not a
            // pathname. Which is good as it reduces the character set confusion possibilities.
            std::string fileToken;
            if (!COOLProtocol::getTokenString(tokens, "file", fileToken))
            {
                LOG_ERR("No file parameter in message '" << ns << "'");
                return;
            }

            // For some reason, the URI has been pointlessly percent-re-encoded.
            fileToken = Uri::decode(fileToken);

            std::vector<std::string> segments;
            Poco::URI(fileToken).getPathSegments(segments);

            if (segments.empty())
            {
                LOG_ERR("Weird file parameter in message '" << ns << "'");
                return;
            }

            filenamesAndUrisToOpen.push_back({ segments.back(), fileToken });
            load_next_document();
            // The document opens before the starter closes, and the strip shows the document in
            // place of the starter.
            if (data.mode == DocumentMode::STARTER)
            {
                data.leavingStrip = true;
                PostMessageW(data.hWnd, CODA_WM_CLOSETAB, (WPARAM)data.tabId, 0);
            }
        }
        else
        {
            do_other_message_handling_things(data, Util::wide_string_to_string(s).c_str());
        }
    }
    else if (s.starts_with(L"CALL "))
    {
        s = s.substr(5);
        std::wstringstream ss(s);
        int id;
        ss >> id;
        s = s.substr(s.find_first_of(L' ') + 1);

        if (s == L"GETRECENTDOCS")
        {
            do_getrecentdocs(data, id);
        }
        else if (s == L"crashReportStatus")
        {
            // Asked once per window load; only the first one in a run gets the pending crash.
            const CrashReport::Pending pending = CrashReport::takePending();
            if (!pending.dumpPath.empty())
                pendingCrashDump = pending.dumpPath;
            Poco::JSON::Object::Ptr reply = new Poco::JSON::Object();
            reply->set("pending", !pending.dumpPath.empty());
            reply->set("time", pending.crashTime);
            reply->set("canSend", pending.canSend);
            postReplyToCall(data.hWnd, data.tabId, id, reply);
        }
        else if (s == L"crashReportSend")
        {
            // The upload takes a moment: not on the thread of the window.
            const std::wstring dump = pendingCrashDump;
            const HWND hWnd = data.hWnd;
            const int tabId = data.tabId;
            std::thread(
                [dump, hWnd, tabId, id]()
                {
                    std::string result = "There is no crash report to send.";
                    const bool sent = !dump.empty() && CrashReport::send(dump, result);
                    if (sent)
                        CrashReport::markHandled(dump);
                    Poco::JSON::Object::Ptr reply = new Poco::JSON::Object();
                    reply->set("sent", sent);
                    reply->set("result", result);
                    postReplyToCall(hWnd, tabId, id, reply);
                })
                .detach();
        }
        else if (s == L"crashReportSave")
        {
            std::string saved;
            if (!pendingCrashDump.empty())
            {
                const FilenameAndUri target = fileSaveDialog(
                    data.hWnd, Util::wide_string_to_string(CrashReport::copyFileName(pendingCrashDump)),
                    std::string(), { { L"Crash report", L"*.dmp" } }, 0);
                if (!target.uri.empty())
                {
                    const std::string path = fileUriToWindowsPath(target.uri);
                    if (CopyFileW(pendingCrashDump.c_str(), Util::string_to_wide_string(path).c_str(),
                                  FALSE))
                        saved = path;
                    else
                        LOG_WRN("Saving a copy of the crash report to " << path << " failed");
                }
            }
            postReplyToCall(data.hWnd, data.tabId, id, saved);
        }
        else if (s.starts_with(L"FETCHSETTINGSFILE "))
        {
            auto result = Desktop::fetchSettingsFile(Util::wide_string_to_string(s.substr(strlen("FETCHSETTINGSFILE "))));
            if (result.content.empty())
            {
                LOG_WRN("FETCHSETTINGSFILE found no file to return");
                postReplyToCall(data.hWnd, data.tabId, id, std::string());
                return;
            }

            // The JS caller reads result.content, so the reply is an object.
            Poco::JSON::Object::Ptr reply = new Poco::JSON::Object();
            reply->set("fileName", result.fileName);
            reply->set("mimeType", result.mimeType);
            reply->set("content", result.content);
            postReplyToCall(data.hWnd, data.tabId, id, reply);
        }
        else if (s.starts_with(L"removecloudaccount "))
        {
            const StringVector tokens = StringVector::tokenize(Util::wide_string_to_string(s));
            std::string accountId;
            COOLProtocol::getTokenString(tokens, "account", accountId);

            if (hasAccountDocument(accountId))
            {
                LOG_WRN("removecloudaccount: refused, the account still has open documents");
                postReplyToCall(data.hWnd, data.tabId, id, std::string("refused"));
                return;
            }

            // There is nothing to delete for now.
            // TODO: Give each account a WebView2 profile, as Qt does, and delete it here.
            postReplyToCall(data.hWnd, data.tabId, id, std::string());
        }
        else if (s == L"GETUIZOOM")
        {
            postReplyToCall(data.hWnd, data.tabId, id, Desktop::getUIZoomPercent());
        }
        else if (s == L"GETVERSIONINFO")
        {
            postReplyToCall(data.hWnd, data.tabId, id, Util::getVersionJSON(EnableExperimental));
        }
        else if (s == L"FETCHSETTINGSCONFIG")
        {
            postReplyToCall(data.hWnd, data.tabId, id, Desktop::fetchSettingsConfig());
        }
        else if (s.starts_with(L"FETCHAIMODELS "))
        {
            // The Options dialog asks for an AI provider's model list. This
            // performs a network request, so run it off the message thread and
            // reply asynchronously, mirroring the Qt and macOS apps.
            const std::string payload =
                Util::wide_string_to_string(s.substr(strlen("FETCHAIMODELS ")));
            const HWND hWnd = data.hWnd;
            const int tabId = data.tabId;
            std::thread(
                [payload, hWnd, tabId, id]()
                {
                    ProcUtil::setThreadName("aimodels");
                    const std::string result = fetchAIModels(payload);
                    postReplyToCall(hWnd, tabId, id, result);
                })
                .detach();
        }
        else if (s.starts_with(L"GETGLOBALCOMMANDVALUES "))
        {
            // The engine answers once it has initialised, and under its own lock, so a thread of
            // its own asks, and the reply follows when the answer is there.
            const std::string command =
                Util::wide_string_to_string(s.substr(strlen("GETGLOBALCOMMANDVALUES ")));
            const HWND hWnd = data.hWnd;
            const int tabId = data.tabId;
            std::thread(
                [command, hWnd, tabId, id]()
                {
                    ProcUtil::setThreadName("commandvalues");
                    postReplyToCall(hWnd, tabId, id, getGlobalCommandValues(command));
                })
                .detach();
        }
        else if (s.starts_with(L"writeRemoteDocFile "))
        {
            const std::string arguments =
                Util::wide_string_to_string(s.substr(strlen("writeRemoteDocFile ")));
            writeRemoteDocFile(data, id, arguments);
        }
        else if (s.starts_with(L"readLocalDocBytes "))
        {
            readLocalDocBytes(data, id);
        }
        else if (s.starts_with(L"serverEditor "))
        {
            useServerEditor(data, Util::wide_string_to_string(s.substr(strlen("serverEditor "))));
            postReplyToCall(data.hWnd, data.tabId, id, std::string());
        }
        else if (s.starts_with(L"getBundledFile "))
        {
            const std::string arguments =
                Util::wide_string_to_string(s.substr(strlen("getBundledFile ")));
            getBundledFile(data, id, arguments);
        }
        else if (s.starts_with(L"saveCompleted "))
        {
            saveEnded(data, true);
            postReplyToCall(data.hWnd, data.tabId, id, std::string());
        }
        else if (s.starts_with(L"getAllPrefs "))
        {
            // TODO: CODA-W has no store for the preferences yet.
            postReplyToCall(data.hWnd, data.tabId, id, std::string("{}"));
        }
        else if (s.starts_with(L"setPref "))
        {
            LOG_DBG("A preference was not kept: CODA-W has no store for the preferences yet");
            postReplyToCall(data.hWnd, data.tabId, id, std::string());
        }
        else
        {
            // The page code that made the call waits for a reply.
            LOG_ERR("Unhandled CALL message: " + Util::wide_string_to_string(s));
            postReplyToCall(data.hWnd, data.tabId, id, std::string());
        }
    }
    else if (s.starts_with(L"ERR "))
    {
        LOG_ERR("From JS: " + Util::wide_string_to_string(s));
    }
    else if (s.starts_with(L"DBG "))
    {
        LOG_DBG("From JS: " + Util::wide_string_to_string(s));
    }
}

extern "C" BOOLEAN WINAPI GetUserNameExW(
    ULONG NameFormat,   // EXTENDED_NAME_FORMAT underlying type
    LPWSTR lpNameBuffer,
    PULONG nSize
);

static const char* getUserName()
{
    static wchar_t buffer[256];
    static std::string userNameStorage;
    DWORD size = sizeof(buffer) / sizeof(wchar_t);

    // Try full display name
    if (GetUserNameExW(3 /* NameDisplay */, buffer, &size)) {
        if (buffer[0] != L'\0') {
            userNameStorage = Util::wide_string_to_string(std::wstring(buffer));
            return userNameStorage.c_str();
        }
    }

    // Reset size before next call
    size = sizeof(buffer) / sizeof(wchar_t);

    // Fallback: login name
    if (GetUserNameW(buffer, &size)) {
        if (buffer[0] != L'\0') {
            userNameStorage = Util::wide_string_to_string(std::wstring(buffer));
            return userNameStorage.c_str();
        }
    }

    return nullptr;
}

// These functions in the Desktop namespace are called from SettingsStorage.cpp. Unclear whether
// will be needed in the end. The name comes from CODA-Q. Should ideally be changed to FileUtil,
// perhaps.

// Expected to return the folder where installed data for the app is stored. Should not end with a
// slash (or backslash). Note the impedance mismatch with our app_installation_path.
std::string Desktop::getDataDir()
{
    std::string result = app_installation_path;
    if (!(result.ends_with("/") || result.ends_with("\\")))
        result += "/";
    result += "..";
    return result;
}

Poco::Path Desktop::getConfigPath()
{
    return Poco::Path(localAppData);
}

// The document of a command line argument. An argument that starts with editModeArgumentPrefix
// names a document that opens in edit mode.
static FilenameAndUri documentArgument(const wchar_t* argument)
{
    std::wstring_view path(argument);
    const bool editMode = path.starts_with(editModeArgumentPrefix);
    if (editMode)
        path.remove_prefix(std::wcslen(editModeArgumentPrefix));
    const Poco::Path pocoPath(Util::wide_string_to_string(std::wstring(path)));
    return { pocoPath.getFileName(), pathToURI(pocoPath), editMode };
}

static bool hasDocumentArguments()
{
    return __argc > 1 && wcscmp(__wargv[1], L"--disable-background-networking") != 0;
}

static bool isElevated()
{
    TOKEN_ELEVATION elevation = {};
    DWORD size = 0;
    return GetTokenInformation(GetCurrentProcessToken(), TokenElevation, &elevation,
                               sizeof(elevation), &size) &&
           elevation.TokenIsElevated;
}

// True when another instance runs, and this start ends.
static bool tryForwardToExistingInstance()
{
    // Released when the process ends, also by a crash.
    const HANDLE mutex =
        CreateMutexExW(nullptr, (L"Local\\" + instanceName).c_str(), 0, SYNCHRONIZE);
    if (!mutex)
        return false;

    std::string uris;
    if (hasDocumentArguments())
    {
        for (int i = 1; i < __argc; i++)
            uris += documentArgument(__wargv[i]).uri + ' ';
    }
    COPYDATASTRUCT data = { COPYDATA_OPENDOCUMENTS, static_cast<DWORD>(uris.size()), uris.data() };

    // The other instance may be starting or ending.
    constexpr UINT timeoutMilliseconds = 10000;
    ULONGLONG deadline = GetTickCount64() + timeoutMilliseconds;
    while (GetTickCount64() < deadline)
    {
        if (WaitForSingleObject(mutex, 100) != WAIT_TIMEOUT)
            return false;

        const HWND window = FindWindowW(hiddenOwnerWindowClass, instanceName.c_str());
        if (!window)
            continue;

        DWORD processId = 0;
        GetWindowThreadProcessId(window, &processId);
        AllowSetForegroundWindow(processId);
        DWORD_PTR accepted = FALSE;
        if (SendMessageTimeoutW(window, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&data),
                                SMTO_ABORTIFHUNG, timeoutMilliseconds, &accepted))
        {
            if (accepted)
                return true;
            deadline = GetTickCount64() + timeoutMilliseconds;
        }
        // An instance with higher rights takes no messages from this one.
        else if (GetLastError() == ERROR_ACCESS_DENIED)
            return false;
    }

    const std::wstring message =
        appName + L" is already running, but it does not respond. Close it and try again.";
    MessageBoxW(nullptr, message.c_str(), appName.c_str(), MB_OK | MB_ICONWARNING);
    return true;
}

// A program with windows has no standard output and no standard error unless the program that
// starts it gives it some, and the output window of a debugger shows only what is passed to
// OutputDebugString(). So under a debugger, with no standard error, standard output and standard
// error both go to a pipe, and a thread passes each line that it reads from the pipe to
// OutputDebugString(). The debugger then shows what the libraries of the engine print.
static void showStandardOutputInDebugger()
{
    if (!IsDebuggerPresent())
        return;
    const HANDLE standardError = GetStdHandle(STD_ERROR_HANDLE);
    if (standardError != nullptr && standardError != INVALID_HANDLE_VALUE)
        return;

    HANDLE readEnd;
    HANDLE writeEnd;
    if (!CreatePipe(&readEnd, &writeEnd, nullptr, 0))
        return;

    // The file descriptor owns writeEnd and stays open for the life of the process.
    const int writeDescriptor = _open_osfhandle(reinterpret_cast<intptr_t>(writeEnd), 0);
    if (writeDescriptor == -1)
    {
        CloseHandle(readEnd);
        CloseHandle(writeEnd);
        return;
    }

    for (FILE* stream : { stdout, stderr })
    {
        // The stream has no file descriptor. Opening NUL gives it one, which then becomes a copy
        // of the write end of the pipe.
        FILE* reopened;
        if (freopen_s(&reopened, "NUL", "w", stream) != 0)
            continue;
        _dup2(writeDescriptor, _fileno(stream));
        setvbuf(stream, nullptr, _IONBF, 0);
    }
    SetStdHandle(STD_OUTPUT_HANDLE, writeEnd);
    SetStdHandle(STD_ERROR_HANDLE, writeEnd);

    std::thread(
        [readEnd]
        {
            std::string line;
            char buffer[4096];
            DWORD count;
            while (ReadFile(readEnd, buffer, sizeof(buffer), &count, nullptr) && count > 0)
            {
                for (DWORD i = 0; i < count; ++i)
                {
                    // The streams are in text mode and write each newline as CR LF.
                    if (buffer[i] == '\r')
                        continue;
                    line += buffer[i];
                    if (buffer[i] == '\n')
                    {
                        OutputDebugStringA(line.c_str());
                        line.clear();
                    }
                }
            }
        })
        .detach();
}

int APIENTRY wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int showWindowMode)
{
    // Before anything prints.
    showStandardOutputInDebugger();

    appInstance = hInstance;
    appShowMode = showWindowMode;

    user_name = getUserName();

    wchar_t fileName[1000];
    GetModuleFileNameW(NULL, fileName, sizeof(fileName) / sizeof(fileName[0]));
    app_installation_path = app_exe_path = Util::wide_string_to_string(std::wstring(fileName));
    app_installation_path.resize(app_installation_path.find_last_of(L'\\') + 1);
    app_installation_uri = pathToURI(Poco::Path(app_installation_path));

#if ENABLE_DEBUG
    // cool/ next to the install root is the vcxproj's robocopy of browser/dist/:
    Extensions::synthesizeBuiltinExtensionsIndex(app_installation_path + "..\\cool\\extensions");
#endif

    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    appName = Util::string_to_wide_string(APP_NAME);

    if (!SUCCEEDED(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE)))
        fatal("CoInitializeEx() failed");

    // Drag and drop needs the OLE libraries on top of COM. The drop target that DragAcceptFiles()
    // installs to turn a drop into a WM_DROPFILES message is registered through RegisterDragDrop(),
    // which works only once OLE has been initialized. The apartment stays as CoInitializeEx() set it
    // up above.
    if (!SUCCEEDED(OleInitialize(NULL)))
        fatal("OleInitialize() failed");

    primaryMonitor = MonitorFromPoint({ 0, 0 }, MONITOR_DEFAULTTOPRIMARY);

    UINT32 length = 0;
    LONG rc = GetCurrentApplicationUserModelId(&length, NULL);
    if (rc == ERROR_INSUFFICIENT_BUFFER)
    {
        appUserModelId.resize(length);
        GetCurrentApplicationUserModelId(&length, appUserModelId.data());
    }
    else
    {
        appUserModelId = Util::string_to_wide_string(APP_VENDOR) + L"." + appName;
        rc = SetCurrentProcessExplicitAppUserModelID(appUserModelId.c_str());
    }

    PWSTR appDataFolder;
    SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, NULL, &appDataFolder);
    localAppData = Util::wide_string_to_string(std::wstring(appDataFolder) + L"\\" + appName);
    CoTaskMemFree(appDataFolder);

    // CODA_TEST_DATA_DIR is a folder for the settings, the recent files list and the WebView2
    // profile, in place of the folder under LocalAppData. A test run then starts from nothing and
    // leaves the data of the user alone.
    if (const wchar_t* testDataDir = _wgetenv(L"CODA_TEST_DATA_DIR"))
    {
        std::error_code ec;
        std::filesystem::create_directories(testDataDir, ec);
        localAppData = Util::wide_string_to_string(testDataDir);
    }

    // Before COKit starts: it passes crashes on to the exception filter set before it.
    CrashReport::install(Util::string_to_wide_string(localAppData) + L"\\CrashDumps");

    instanceName =
        std::wstring(appUserModelId.c_str()) + L" " + Util::string_to_wide_string(localAppData);
    std::replace(instanceName.begin(), instanceName.end(), L'\\', L'/');
    // An instance run as administrator and one that is not run apart, so a document never gets the
    // rights of the other one.
    if (isElevated())
        instanceName += L" administrator";
    if (tryForwardToExistingInstance())
        return 0;

    if (const wchar_t* testPort = _wgetenv(L"CODA_TEST_REMOTE_DEBUGGING_PORT"))
    {
        const std::wstring port = testPort;
        if (!port.empty() && port.find_first_not_of(L"0123456789") == std::wstring::npos)
            testRemoteDebuggingPort = port;
    }

    // Wire up the ODF IFilter into Windows Search and the FullDetails /
    // PreviewDetails strings the Properties dialog needs, both under
    // HKCU\Software\Classes. See registerOdfShellExtensions() for the
    // silo-escape mechanism. Idempotent on every launch.
    registerOdfShellExtensions();

    // A "LANG" environment variable is not a thing on Windows, but check
    // for a such anyway, for easier testing.
    auto langEnv = std::getenv("LANG");

    wchar_t bcp47[LOCALE_NAME_MAX_LENGTH];

    if (langEnv)
        uiLanguage = langEnv;
    else if (LCIDToLocaleName(MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT),
                              bcp47, LOCALE_NAME_MAX_LENGTH, 0))
        uiLanguage = Util::wide_string_to_string(bcp47);

    // Windows names Valencian ca-ES-valencia, and the UI language and the catalogs name it
    // ca-valencia, so coda_ca_valencia.ts is found and coda_ca.ts is the fallback.
    if (uiLanguage == "ca-ES-valencia")
        uiLanguage = "ca-valencia";

    // Allow overriding log level in the debugger. Note that logging *always* goes just to
    // OutputDebugString() if running under a debugger. Never to stderr or stdout.
    const char* loglevel = std::getenv("CODA_LOGLEVEL");
    // COOLWSD_LOGLEVEL comes from the project file and differs for Debug and Release builds.
    if (!loglevel)
        loglevel = COOLWSD_LOGLEVEL;
    Log::initialize("CODA", loglevel);

    const INITCOMMONCONTROLSEX controls = { sizeof(controls), ICC_PROGRESS_CLASS };
    InitCommonControlsEx(&controls);

    ProcUtil::setThreadName("main");

    loadTranslations();

    recentFiles.load(localAppData + "\\recentFiles.txt", 10);

    // Create a dummy hidden owner window so that the file open dialog can inherit its icon for the
    // task switcher (Alt-Tab) from it.

    {
        WNDCLASSEXW wcex;

        wcex.cbSize = sizeof(WNDCLASSEXW);
        wcex.style = 0;
        wcex.lpfnWndProc = HiddenOwnerWndProc;
        wcex.cbClsExtra = 0;
        wcex.cbWndExtra = 0;
        wcex.hInstance = hInstance;
        wcex.hIcon = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_CODA));
        wcex.hCursor = LoadCursor(NULL, IDC_ARROW);
        wcex.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        wcex.lpszMenuName = NULL;
        wcex.lpszClassName = hiddenOwnerWindowClass;
        wcex.hIconSm = NULL;

        if (!RegisterClassExW(&wcex))
        {
            MessageBoxW(NULL, L"Call to RegisterClassExW failed", Util::string_to_wide_string(APP_NAME).c_str(), NULL);
            return 1;
        }

        hiddenOwnerWindow = CreateWindowW(hiddenOwnerWindowClass, instanceName.c_str(),
                                          WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                                          100, 100, NULL, NULL,
                                          hInstance, NULL);
        ShowWindow(hiddenOwnerWindow, SW_HIDE);
    }

    DocumentMode mode = DocumentMode::EDIT;
    if (!hasDocumentArguments())
    {
        // No documents given on the command line, show the "Starter" "Backstage" dialog
        mode = DocumentMode::STARTER;
    }
    else
    {
        for (int i = 1; i < __argc; i++)
            filenamesAndUrisToOpen.push_back(documentArgument(__wargv[i]));
    }

    fakeSocketSetLoggingCallback([](const std::string& line) { LOG_TRC_NOFILE(line); });

    // Give AIChatSession a native HTTP transport (no server-side AI proxy here).
    registerAIHttpTransport();

    // New documents are drafts in a folder of the app until the user saves them to a file. A draft
    // that was discarded while its file was still in use is deleted now.
    drafts::initialize(localAppData);
    drafts::deleteMarked();

    // The engine starts with the first document, so the documents of the emergency save are read
    // from its profile before that. Forced read-only mode could not save them, so they stay for the
    // next normal run.
    std::vector<RecoveredDocuments::Document> recovered;
    if (!CODAConfig::instance().isForcedReadOnly())
        recovered = RecoveredDocuments::takeOver(localAppData + "\\user", std::string(),
                                                 remoteCopyPathPrefix(), localAppData);

    // A document that the user does not pick is discarded, and so is its draft. When the user
    // closes the dialog, the app does not start, and the next start asks again.
    const std::optional<std::vector<RecoveredDocuments::Document>> reopened =
        RecoveredDocuments::documentsToReopen(
            std::move(recovered), pickRecoveredFilesToReopen,
            [](const RecoveredDocuments::Document& document)
            {
                const std::string path = RecoveredDocuments::loadPath(document);
                if (drafts::contains(path))
                    drafts::discard(path);
            });
    if (!reopened)
        return 0;

    // The drafts that an earlier run left behind have no other file, so they open again, before
    // the documents of the command line. A recovered draft is among the recovered documents
    // already. Forced read-only mode could not save the drafts, so they stay for the next normal
    // run.
    if (!CODAConfig::instance().isForcedReadOnly())
    {
        const std::vector<std::string> leftovers = drafts::leftovers();
        for (auto it = leftovers.rbegin(); it != leftovers.rend(); ++it)
        {
            const Poco::Path path(*it);
            const std::string windowsPath = fileUriToWindowsPath(pathToURI(path));
            const bool isRecovered =
                std::any_of(reopened->begin(), reopened->end(),
                            [&windowsPath](const RecoveredDocuments::Document& document)
                            {
                                const Poco::Path loaded(RecoveredDocuments::loadPath(document));
                                return Util::iequal(fileUriToWindowsPath(pathToURI(loaded)),
                                                    windowsPath);
                            });
            if (!isRecovered)
                filenamesAndUrisToOpen.push_front({ path.getFileName(), pathToURI(path) });
        }
        if (!leftovers.empty() && mode == DocumentMode::STARTER)
            mode = DocumentMode::EDIT;
    }

    if (!reopened->empty())
    {
        for (auto it = reopened->rbegin(); it != reopened->rend(); ++it)
            filenamesAndUrisToOpen.push_front(
                { RecoveredDocuments::shownName(*it),
                  pathToURI(Poco::Path(RecoveredDocuments::loadPath(*it))) });
        if (mode == DocumentMode::STARTER)
            mode = DocumentMode::EDIT;
    }

    DocumentBroker::setBrokerFactory(
        [](DocumentBroker::ChildType type, const std::string& uri, const Poco::URI& uriPublic,
           const std::string& docKey, const std::string& configId,
           unsigned mobileAppDocId) -> std::shared_ptr<DocumentBroker>
        {
            return std::make_shared<CODocumentBroker>(type, uri, uriPublic, docKey, configId,
                                                      mobileAppDocId);
        });

    coolwsdThread = std::thread(
        []
        {
            assert(coolwsd == nullptr);
            char* argv[2];
            // Yes, strdup() is apparently not standard, so MS wants you to call it as
            // _strdup(), and warns if you call strdup(). Sure, we could just silence such
            // warnings, but let's try to do as they want.
            argv[0] = _strdup("mobile");
            argv[1] = nullptr;
            ProcUtil::setThreadName("app");
            coolwsd = new COOLWSD();
            coolwsd->run(1, argv);
            // We will actually not get here, Util::forcedExit() will be called
            delete coolwsd;
            coolwsd = nullptr;
            LOG_TRC("COOLWSD completed");
        });

    {
        WNDCLASSEXW wcex;

        wcex.cbSize = sizeof(WNDCLASSEXW);
        wcex.style = CS_HREDRAW | CS_VREDRAW;
        wcex.lpfnWndProc = WndProc;
        wcex.cbClsExtra = 0;
        wcex.cbWndExtra = 0;
        wcex.hInstance = hInstance;
        wcex.hIcon = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_CODA));
        wcex.hCursor = LoadCursor(NULL, IDC_ARROW);
        // The window frame shows through until a WebView2 covers it, so it follows the dark mode
        // the app will use, which is the saved choice where there is one and the system theme
        // otherwise. The class keeps the brush it is registered with, so a later change of theme
        // reaches the frame only on the next run.
        darkFrameBrush = CreateSolidBrush(DARK_FRAME);
        if (darkModeEnabled())
            wcex.hbrBackground = darkFrameBrush;
        else
            wcex.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        wcex.lpszMenuName = NULL;
        wcex.lpszClassName = windowClass;
        wcex.hIconSm = NULL;

        if (!RegisterClassExW(&wcex))
        {
            MessageBoxW(NULL, L"Call to RegisterClassExW failed", Util::string_to_wide_string(APP_NAME).c_str(), NULL);
            return 1;
        }
   }

    {
        // The class of the transparent window that catches drops over the web view. It shows
        // nothing of its own, so it needs no window procedure or icon.
        WNDCLASSEXW wcex{};
        wcex.cbSize = sizeof(wcex);

        wcex.lpfnWndProc = DefWindowProcW;
        wcex.hInstance = hInstance;
        wcex.hCursor = LoadCursor(NULL, IDC_ARROW);
        wcex.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
        wcex.lpszClassName = overlayWindowClass;

        if (!RegisterClassExW(&wcex))
            fatal("RegisterClassExW() for the drop overlay window failed");
    }

    {
        WNDCLASSEXW wcex{};
        wcex.cbSize = sizeof(wcex);

        // A drop shadow, as on the tooltips of the system.
        wcex.style = CS_DROPSHADOW;
        wcex.lpfnWndProc = HoverCardWndProc;
        wcex.hInstance = hInstance;
        wcex.hCursor = LoadCursor(NULL, IDC_ARROW);
        wcex.lpszClassName = hoverCardWindowClass;

        if (!RegisterClassExW(&wcex))
            fatal("RegisterClassExW() for the tab hover card failed");
    }

    {
        WNDCLASSEXW wcex{};
        wcex.cbSize = sizeof(wcex);

        wcex.lpfnWndProc = NoticeWndProc;
        wcex.hInstance = hInstance;
        wcex.hCursor = LoadCursor(NULL, IDC_ARROW);
        wcex.lpszClassName = noticeWindowClass;

        if (!RegisterClassExW(&wcex)) {
            fatal("RegisterClassExW() for the notice of an account window failed");
        }
    }

    {
        WNDCLASSEXW wcex{};
        wcex.cbSize = sizeof(wcex);

        wcex.lpfnWndProc = SignInWndProc;
        wcex.hInstance = hInstance;
        wcex.hIcon = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_CODA));
        wcex.hCursor = LoadCursor(NULL, IDC_ARROW);
        if (darkModeEnabled())
            wcex.hbrBackground = darkFrameBrush;
        else
            wcex.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        wcex.lpszClassName = signInWindowClass;

        if (!RegisterClassExW(&wcex))
            fatal("RegisterClassExW() for the sign-in window failed");
    }

    {
        WNDCLASSEXW wcex{};
        wcex.cbSize = sizeof(wcex);

        wcex.lpfnWndProc = SettingsWndProc;
        wcex.hInstance = hInstance;
        wcex.hIcon = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_CODA));
        wcex.hCursor = LoadCursor(NULL, IDC_ARROW);
        if (darkModeEnabled())
            wcex.hbrBackground = darkFrameBrush;
        else
            wcex.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        wcex.lpszClassName = settingsWindowClass;

        if (!RegisterClassExW(&wcex))
            fatal("RegisterClassExW() for the Options window failed");
    }

    // Open the first document here, then open the rest one by one once the previous has loaded.
    if (mode == DocumentMode::STARTER)
        openCOOLWindow({ }, mode, nullptr);
    else
        load_next_document();

    acceptsForwardedDocuments = true;

    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0))
    {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    return (int)msg.wParam;
}

// vim:set shiftwidth=4 softtabstop=4 expandtab:
