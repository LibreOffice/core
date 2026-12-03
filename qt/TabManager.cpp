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

#include <config.h>

#include "TabManager.hpp"
#include "TabShellBridge.hpp"
#include "TabbedWindow.hpp"
#include "WebView.hpp"
#include "WindowDecorations.hpp"

#include <QPoint>

#define KIT_USE_UNSTABLE_API
#include <COKit/COKit.hxx>
#include <Poco/File.h>
#include <Poco/Path.h>

#include <common/CODAConfig.hpp>
#include <qt/qt.hpp>
#include <common/LangUtil.hpp>
#include <common/Log.hpp>
#include <common/SettingsStorage.hpp>

#include <Poco/URI.h>

#include <QApplication>
#include <QCursor>
#include <QDropEvent>
#include <QEvent>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QPainter>
#include <QAction>
#include <QColor>
#include <QFontMetrics>
#include <QFont>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QLabel>
#include <QPalette>
#include <QPixmap>
#include <QStackedWidget>
#include <QString>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QWebChannel>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineView>
#include <QWidget>

#include <algorithm>
#include <utility>

namespace
{
constexpr int kShellHeight = 36;
constexpr int kDecoratedShellExtraHeight = 4;

// Which theme fresh tab strips start in: the saved dark mode choice wins,
// otherwise the system theme, like the document views. Updated on SETDARKMODE.
QString& currentTheme()
{
    static QString theme =
        coda::prefersDarkMode() ? QStringLiteral("dark") : QStringLiteral("light");
    return theme;
}

// A release can outrun the strip's acceptance and end as leave + cancel
// instead of a drop; such a leave precedes the dragend by mere message
// latency, while a real drag-away is human-scale older.
constexpr qint64 kReleaseUnwindGraceMs = 250;

// How long the live-view limit waits before it runs. A tab switch is one of a run of
// them as often as not, and the tab the user stops on is the one that matters.
constexpr int kLiveViewLimitDelayMilliseconds = 1000;
// How long a tab has to stay the active one before its view is built again.
constexpr int kViewRestoreDelayMilliseconds = 250;
// How long the pointer has to rest on a tab before its hover card shows.
constexpr int kHoverCardDelayMilliseconds = 500;
// The frame of the image in the hover card, in device independent pixels. It has the shape of a
// 16:9 slide.
constexpr int kHoverCardImageWidth = 240;
constexpr int kHoverCardImageHeight = 135;
// The radius of the image corners, as --border-radius, and of the card corners, as a tooltip.
constexpr int kHoverCardImageRadius = 4;
constexpr int kHoverCardRadius = 6;
// The space between the foot of the tab and the top of the card.
constexpr int kHoverCardGap = 4;
// The title starts a little in from the edge of the image.
constexpr int kHoverCardTitleIndent = 2;
// The blur of the card shadow, as --shadow-subtle, and the transparent margin of the card window
// that the shadow is drawn in.
constexpr int kHoverCardShadowBlur = 6;
constexpr int kHoverCardShadowMargin = 6;

// A CSS colour from the strip, or the fallback when Qt cannot read it. Qt reads the alpha of an
// #rrggbbaa colour first, as #aarrggbb.
QColor stripColor(const QString& rgba, const char* fallback)
{
    const auto read = [](const QString& value) {
        return QColor::fromString(
            value.size() == 9 ? QLatin1Char('#') + value.right(2) + value.mid(1, 6) : value);
    };
    const QColor color = read(rgba);
    return color.isValid() ? color : read(QLatin1String(fallback));
}

// The strip page only makes tabs draggable, so the source view identifies a
// tab drag. The text/x-coda-tab type is invisible to QMimeData: Chromium
// pickles custom types into chromium/x-web-custom-data.
bool isTabStripDrag(const QDropEvent* ev)
{
    QObject* src = ev->source();
    if (!src)
        return false;
    for (TabbedWindow* w : TabbedWindow::allWindows())
    {
        QWidget* strip = w->manager()->shellWidget();
        for (QObject* o = src; o; o = o->parent())
            if (o == strip)
                return true;
    }
    return false;
}
} // namespace

TabManager::TabManager(TabbedWindow* window, QWebEngineProfile* profile)
    : QObject(window)
    , _window(window)
    , _profile(profile)
    , _stack(new QStackedWidget(window))
    , _shellView(new QWebEngineView(window))
    , _shellBridge(new TabShellBridge(this))
    , _liveViewLimitTimer(new QTimer(this))
    , _viewRestoreTimer(new QTimer(this))
    , _hoverCard(new QWidget(window, Qt::ToolTip | Qt::FramelessWindowHint))
    , _hoverCardFrame(new QFrame(_hoverCard))
    , _hoverCardShadow(new QGraphicsDropShadowEffect(_hoverCardFrame))
    , _hoverCardTitle(new QLabel(_hoverCardFrame))
    , _hoverCardImage(new QLabel(_hoverCardFrame))
    , _hoverCardTimer(new QTimer(this))
    , _decorations(WindowDecorations::wanted() ? new WindowDecorations(window) : nullptr)
{
    _liveViewLimitTimer->setSingleShot(true);
    connect(_liveViewLimitTimer, &QTimer::timeout, this, &TabManager::enforceLiveViewLimit);
    _viewRestoreTimer->setSingleShot(true);
    connect(_viewRestoreTimer, &QTimer::timeout, this, &TabManager::restoreActiveTabView);
    _hoverCardTimer->setSingleShot(true);
    connect(_hoverCardTimer, &QTimer::timeout, this, &TabManager::showHoverCard);

    // The card only shows what the pointer rests on, so it never takes focus or clicks.
    // The window is transparent around the rounded card, so its shadow shows there.
    _hoverCard->setAttribute(Qt::WA_ShowWithoutActivating);
    _hoverCard->setAttribute(Qt::WA_TransparentForMouseEvents);
    _hoverCard->setAttribute(Qt::WA_TranslucentBackground);
    _hoverCard->setFocusPolicy(Qt::NoFocus);
    QVBoxLayout* windowLayout = new QVBoxLayout(_hoverCard);
    windowLayout->setContentsMargins(kHoverCardShadowMargin, kHoverCardShadowMargin,
                                     kHoverCardShadowMargin, kHoverCardShadowMargin);
    windowLayout->addWidget(_hoverCardFrame);
    _hoverCardFrame->setObjectName(QStringLiteral("tabHoverCard"));
    _hoverCardShadow->setBlurRadius(kHoverCardShadowBlur);
    _hoverCardShadow->setOffset(0, 0);
    _hoverCardFrame->setGraphicsEffect(_hoverCardShadow);
    QVBoxLayout* cardLayout = new QVBoxLayout(_hoverCardFrame);
    cardLayout->setContentsMargins(8, 8, 8, 8);
    cardLayout->setSpacing(8);
    cardLayout->addWidget(_hoverCardTitle);
    cardLayout->addWidget(_hoverCardImage);
    // One line of 12px text, as --default-font-size, with a line height of 16px.
    QFont titleFont = _hoverCardTitle->font();
    titleFont.setPixelSize(12);
    _hoverCardTitle->setFont(titleFont);
    _hoverCardTitle->setFixedHeight(16);
    // Every card is the same size. An image of another shape is fitted inside and centred.
    _hoverCardImage->setFixedSize(kHoverCardImageWidth, kHoverCardImageHeight);
    _hoverCardImage->setAlignment(Qt::AlignCenter);
    _hoverCard->hide();

    _shellView->setFixedHeight(kShellHeight + (_decorations ? kDecoratedShellExtraHeight : 0));
    // setPage() destroys the default page, so install ours before wiring the channel.
    QWebEnginePage* page = new QWebEnginePage(profile, _shellView);
    _shellView->setPage(page);
    // Set window transparent when drawing CSD so the rounded corners render correctly.
    if (_decorations)
        page->setBackgroundColor(Qt::transparent);
    _shellView->setContextMenuPolicy(Qt::NoContextMenu);

    QWebChannel* channel = new QWebChannel(page);
    channel->registerObject(QStringLiteral("tabBridge"), _shellBridge);
    page->setWebChannel(channel);

    // Same dist folder as cool.html, so the strip shares its color palette.
    Poco::Path stripHtmlPath(getDataDir());
    stripHtmlPath.append("/browser/dist/qtapp-tabstrip.html");
    Poco::URI stripUrl(stripHtmlPath);
    stripUrl.setScheme("file");
    stripUrl.addQueryParameter("darkTheme",
                               currentTheme() == QStringLiteral("dark") ? "true" : "false");
    // The tabs run from right to left in a language written that way, as the document UI does.
    if (LangUtil::isRtlLanguage(getUILanguage()))
        stripUrl.addQueryParameter("dir", "rtl");
    // The texts of the strip, in the user interface language.
    //: Tooltip of the button that closes a tab
    stripUrl.addQueryParameter("closeTabText", tr("Close tab").toStdString());
    //: Tooltip of the + button at the end of the tab strip
    stripUrl.addQueryParameter("newText", tr("New").toStdString());
    //: Tooltip of the + button at the end of the tab strip while the Start page is the active tab
    stripUrl.addQueryParameter("startOpenText",
                               tr("The Start page is already open").toStdString());
    //: The name in a tab whose document has no name
    stripUrl.addQueryParameter("untitledText", tr("(untitled)").toStdString());
    //: Badge in a tab whose document is a draft, not yet saved to a file of its own
    stripUrl.addQueryParameter("draftText", tr("Draft").toStdString());
    // The strip takes the place of the title bar, with the window controls the desktop asks for.
    if (_decorations)
    {
        stripUrl.addQueryParameter("csd", "true");
        stripUrl.addQueryParameter(
            "windowControls", DecorationSettings::instance()->buttonLayout().toStdString());
        //: Tooltip of the button that minimizes the window
        stripUrl.addQueryParameter("minimizeText", tr("Minimize").toStdString());
        //: Tooltip of the button that maximizes the window
        stripUrl.addQueryParameter("maximizeText", tr("Maximize").toStdString());
        //: Tooltip of the button that brings a maximized window back to its size
        stripUrl.addQueryParameter("restoreText", tr("Restore").toStdString());
        //: Tooltip of the button that closes the window
        stripUrl.addQueryParameter("closeWindowText", tr("Close").toStdString());
        connect(_decorations, &WindowDecorations::stateChanged, _shellBridge,
                &TabShellBridge::sendWindowState);
        connect(DecorationSettings::instance(), &DecorationSettings::buttonLayoutChanged,
                _shellBridge, &TabShellBridge::windowControlsChanged);
    }
    _shellView->load(QUrl(QString::fromStdString(stripUrl.toString())));

    _shellView->setFocusPolicy(Qt::NoFocus);
    // The strip's render widget (its focus proxy) is created lazily by Chromium
    // and can be recreated, so watch the view's child events and (re)attach.
    _shellView->installEventFilter(this);
    attachStripFocusFilter();

    // Hidden until there are 2+ tabs; see emitTabsChangedNow().
    _shellView->hide();
}

TabManager::~TabManager()
{
    // Unparent the views before the unique_ptrs delete them, so Qt's child
    // destruction does not race the deletes. End presentations first so their
    // console/full-screen windows are not left dangling around a deleted view.
    for (auto& entry : _tabs)
    {
        entry.webView->endPresentation();
        _stack->removeWidget(entry.webView->webEngineView());
    }
}

QWidget* TabManager::shellWidget() const { return _shellView; }

void TabManager::attachStripFocusFilter()
{
    QWidget* proxy = _shellView->focusProxy();
    if (!proxy || proxy == _stripProxy)
        return;
    if (_stripProxy)
        _stripProxy->removeEventFilter(this);
    _stripProxy = proxy;
    proxy->installEventFilter(this);
}

void TabManager::focusActiveDocument()
{
    if (QWidget* w = _stack->currentWidget())
        w->setFocus(Qt::OtherFocusReason);
}

bool TabManager::eventFilter(QObject* obj, QEvent* ev)
{
    if (obj == _shellView &&
        (ev->type() == QEvent::ChildAdded || ev->type() == QEvent::ChildPolished))
    {
        attachStripFocusFilter();
    }
    else if (obj == _stripProxy && ev->type() == QEvent::FocusIn)
    {
        // Let the strip's focus change settle, then hand focus back to the
        // document - doing it synchronously here gets undone.
        QMetaObject::invokeMethod(this, &TabManager::focusActiveDocument,
                                  Qt::QueuedConnection);
    }
    else if ((obj == _shellView || obj == _stripProxy) &&
             (ev->type() == QEvent::DragEnter || ev->type() == QEvent::DragMove))
    {
        // The != this guard keeps re-registration on moves from clobbering
        // the slot the page reported (see onTargetDragOver).
        if (s_dragHoverTarget != this && isTabStripDrag(static_cast<const QDropEvent*>(ev)))
        {
            s_dragHoverTarget = this;
            s_dragHoverInsertAt = tabCount(); // append until the page reports a slot
            s_lastHoverTarget = nullptr;
        }
    }
    else if ((obj == _shellView || obj == _stripProxy) && ev->type() == QEvent::DragLeave)
    {
        // Only the native leave can end the hover: QDragLeaveEvent has no
        // position, so the page cannot tell this exit from moving between
        // tabs. Demote rather than forget - a dragend right behind this
        // leave is an unwound release (see kReleaseUnwindGraceMs).
        if (s_dragHoverTarget == this)
        {
            s_dragHoverTarget = nullptr;
            s_lastHoverTarget = this;
            s_lastHoverInsertAt = s_dragHoverInsertAt;
            s_lastHoverLeftAt.start();
            emit _shellBridge->dragExited();
        }
    }
    return QObject::eventFilter(obj, ev);
}

WebView* TabManager::webViewForTab(int tabId) const
{
    auto it = findTab(tabId);
    return it == _tabs.end() ? nullptr : it->webView.get();
}

int TabManager::tabIdForWebView(WebView* wv) const
{
    auto it = std::find_if(_tabs.begin(), _tabs.end(),
                           [wv](const Entry& e) { return e.webView.get() == wv; });
    return it == _tabs.end() ? -1 : it->id;
}

std::vector<TabManager::Entry>::iterator TabManager::findTab(int tabId)
{
    return std::find_if(_tabs.begin(), _tabs.end(),
                        [tabId](const Entry& e) { return e.id == tabId; });
}

std::vector<TabManager::Entry>::const_iterator TabManager::findTab(int tabId) const
{
    return std::find_if(_tabs.begin(), _tabs.end(),
                        [tabId](const Entry& e) { return e.id == tabId; });
}

int TabManager::s_nextTabId = 1;
QPointer<TabManager> TabManager::s_dragHoverTarget;
int TabManager::s_dragHoverInsertAt = -1;
QPointer<TabManager> TabManager::s_lastHoverTarget;
int TabManager::s_lastHoverInsertAt = -1;
QElapsedTimer TabManager::s_lastHoverLeftAt;

QWidget* TabManager::stackWidgetFor(const Entry& e) const
{
    if (e.webView->isViewDiscarded())
        return e.placeholder;
    return e.webView->webEngineView();
}

void TabManager::restoreTabView(std::vector<Entry>::iterator it)
{
    if (!it->webView->isViewDiscarded())
        return;

    const int index = static_cast<int>(std::distance(_tabs.begin(), it));
    it->webView->restoreDiscardedView();
    it->webView->setMainWindow(_window);
    // Insert before the placeholder goes, so the tab keeps its place in the stack.
    _stack->insertWidget(index, it->webView->webEngineView());
    _stack->removeWidget(it->placeholder);
    delete it->placeholder;
    it->placeholder = nullptr;
}

void TabManager::enforceLiveViewLimit()
{
    const int limit = CODAConfig::instance().liveViewLimit();
    if (limit <= 0)
        return;

    // Most recently used first. The active tab is always the most recent one.
    std::vector<Entry*> byUse;
    byUse.reserve(_tabs.size());
    for (Entry& e : _tabs)
        byUse.push_back(&e);
    std::sort(byUse.begin(), byUse.end(),
              [](const Entry* a, const Entry* b) { return a->lastActiveTick > b->lastActiveTick; });

    int live = 0;
    int retryInMilliseconds = -1;
    for (Entry* e : byUse)
    {
        if (e->webView->isViewDiscarded())
            continue;
        ++live;
        if (live <= limit || !e->webView->mayDiscardView())
            continue;

        const int settleMilliseconds = e->webView->millisecondsUntilViewSettled();
        if (settleMilliseconds > 0)
        {
            if (retryInMilliseconds < 0 || settleMilliseconds < retryInMilliseconds)
                retryInMilliseconds = settleMilliseconds;
            continue;
        }

        if (!e->webView->isReadyToDiscardView())
        {
            requestSaveThenDiscard(*e);
            continue;
        }

        discardTabView(*e);
        --live;
    }

    // A view that only has to grow older is worth asking about again once it has.
    if (retryInMilliseconds > 0)
        scheduleLiveViewLimit(retryInMilliseconds);
}

void TabManager::scheduleLiveViewLimit(int delayMilliseconds)
{
    // A run that is already due sooner covers this one too.
    if (_liveViewLimitTimer->isActive() && _liveViewLimitTimer->remainingTime() <= delayMilliseconds)
        return;
    _liveViewLimitTimer->start(delayMilliseconds);
}

void TabManager::discardTabView(Entry& e)
{
    const int index = static_cast<int>(std::distance(_tabs.data(), &e));
    QWidget* placeholder = new QWidget();
    // Insert before the view goes, so the tab keeps its place in the stack.
    _stack->insertWidget(index, placeholder);
    _stack->removeWidget(e.webView->webEngineView());
    e.placeholder = placeholder;
    e.webView->discardView();
}

void TabManager::requestSaveThenDiscard(Entry& e)
{
    if (e.dropWaitsForSave || e.dropSaveAsked || e.closeWaitsForSave)
        return;

    QPointer<TabManager> self = this;
    const int tabId = e.id;
    if (!e.webView->requestSave([self, tabId](bool) {
            if (!self)
                return;
            auto entry = self->findTab(tabId);
            if (entry == self->_tabs.end())
                return;
            entry->dropWaitsForSave = false;
            // The save took time, and in that time the user can have come back to this
            // tab. Ask the whole policy again rather than dropping this view now.
            self->scheduleLiveViewLimit(kLiveViewLimitDelayMilliseconds);
        }))
        return;

    LOG_TRC("TabManager::requestSaveThenDiscard: tab " << tabId << " saves before its view goes");
    e.dropWaitsForSave = true;
    e.dropSaveAsked = true;
}

int TabManager::registerTab(std::unique_ptr<WebView> wv, int insertAt)
{
    const int size = static_cast<int>(_tabs.size());
    if (insertAt < 0 || insertAt > size)
        insertAt = size;

    // A new or adopted tab means this window is not going away; abandon any
    // close-everything chain before it sweeps the new tab up.
    stopCloseAll();

    const int id = s_nextTabId++;
    WebView* raw = wv.get();
    _tabs.insert(_tabs.begin() + insertAt, Entry{ id, std::move(wv) });
    _stack->insertWidget(insertAt, raw->webEngineView());

    raw->setMainWindow(_window);
    raw->setOnCloseRequest([this, raw]() {
        int tid = tabIdForWebView(raw);
        if (tid >= 0)
            closeTab(tid);
    });
    // The user kept a document from the page's close prompt, so this window
    // is not going away; abandon any close-everything chain.
    raw->setOnCloseCancelled([this]() { stopCloseAll(); });
    raw->setOnTitleChange([this, raw](const QString& title) { onWebViewTitleChanged(raw, title); });
    raw->setOnModifiedStatusChange([this](bool) { emitTabsChangedNow(); });
    raw->setOnThumbnailChange([this, raw](bool isFirstThumbnail)
                              { onThumbnailChanged(raw, isFirstThumbnail); });
    // A document whose content has just reached the disk can be dropped now, so the limit
    // does not have to wait for the next tab activation to notice.
    raw->setOnUnmodified([this]() { scheduleLiveViewLimit(kLiveViewLimitDelayMilliseconds); });

    activateTab(id);
    return id;
}

std::unique_ptr<WebView> TabManager::detachAt(std::vector<Entry>::iterator it)
{
    if (it == _tabs.end())
        return nullptr;
    // A close waiting on this tab's save (see closeTab) holds an override
    // cursor; release it here, the tab is leaving another way.
    if (it->closeWaitsForSave)
    {
        it->closeWaitsForSave = false;
        QApplication::restoreOverrideCursor();
    }
    // A close or a drop parked on this tab's save would act on the tab in whichever
    // window ends up hosting it, so drop the callback.
    it->dropWaitsForSave = false;
    it->webView->onSaveComplete(nullptr);
    it->webView->endPresentation();
    const int detachedIndex = static_cast<int>(std::distance(_tabs.begin(), it));
    const int detachedId = it->id;
    if (detachedId == _hoverCardTabId)
        hideHoverCard();
    QWidget* stackWidget = stackWidgetFor(*it);
    QWidget* placeholder = it->placeholder;
    std::unique_ptr<WebView> wv = std::move(it->webView);
    _tabs.erase(it);

    _stack->removeWidget(stackWidget);
    delete placeholder;
    wv->setOnCloseRequest({});
    wv->setOnCloseCancelled({});
    wv->setOnTitleChange({});
    wv->setOnModifiedStatusChange({});
    wv->setOnThumbnailChange({});
    wv->setOnUnmodified({});

    // activateTab() below already emits; only emit here if it did not run.
    bool reactivated = false;
    if (detachedId == _activeTabId)
    {
        _activeTabId = -1;
        if (!_tabs.empty())
        {
            int newIdx = std::min(detachedIndex, static_cast<int>(_tabs.size()) - 1);
            activateTab(_tabs[newIdx].id);
            reactivated = true;
        }
    }

    if (!reactivated)
        emitTabsChangedNow();
    return wv;
}

int TabManager::addStarterTab()
{
    // A window has at most one starter tab. Asking for another selects the one that is open.
    for (const Entry& entry : _tabs)
    {
        if (entry.webView && entry.webView->isStarterScreen())
        {
            activateTab(entry.id);
            return entry.id;
        }
    }

    auto wv = std::make_unique<WebView>(_profile);
    WebView* raw = wv.get();
    int id = registerTab(std::move(wv), -1);
    raw->load(Poco::URI(), /*isStarterMode*/ true);
    return id;
}

int TabManager::addDocumentTab(const Poco::URI& fileURL, bool asDraft, bool recoveredDraft)
{
    auto wv = std::make_unique<WebView>(_profile);
    WebView* raw = wv.get();
    int id = registerTab(std::move(wv), -1);
    raw->load(fileURL, /*isStarterMode*/ false, asDraft, recoveredDraft);
    return id;
}

int TabManager::adoptTab(WebView* webView, int insertAt)
{
    return registerTab(std::unique_ptr<WebView>(webView), insertAt);
}

int TabManager::adoptFromOtherWindow(int srcTabId, int insertAt)
{
    for (TabbedWindow* w : TabbedWindow::allWindows())
    {
        TabManager* src = w->manager();
        if (src == this || !src->webViewForTab(srcTabId))
            continue;

        if (auto wv = src->releaseTab(srcTabId))
        {
            int id = adoptTab(wv.release(), insertAt);
            _window->raise();
            _window->activateWindow();
            return id;
        }
        return -1;
    }
    return -1;
}

void TabManager::onTargetDragOver(int insertAt)
{
    // This report can trail the native DragLeave that already ended the
    // hover; never let it re-register a strip the drag has left.
    if (s_dragHoverTarget == this)
        s_dragHoverInsertAt = insertAt;
}

std::unique_ptr<WebView> TabManager::releaseTab(int tabId)
{
    // A tab moved out while this window closes its tabs takes any close prompt with it, and
    // the window would wait for its answer forever.
    stopCloseAll();
    auto it = findTab(tabId);
    if (it != _tabs.end())
        restoreTabView(it);
    auto wv = detachAt(findTab(tabId));
    if (_tabs.empty())
        emit requestWindowClose();
    return wv;
}

void TabManager::closeTab(int tabId)
{
    auto it = findTab(tabId);
    if (it == _tabs.end())
        return;

    // A close chain closes one tab at a time, so a close aimed anywhere else is direct user
    // interaction; abandon the chain rather than resume it when this close completes.
    if (tabId != _chainTabId)
        stopCloseAll();

    WebView* wv = it->webView.get();

    // A ready-to-close tab skips both round-trips below: its page-JS may be
    // terminating already (BYE/EXIT_TEST), and a stale save-in-flight flag
    // would park this close on a SAVECOMPLETED that never arrives. A discarded
    // tab has no page either, and its content is already on disk.
    if (!wv->isReadyToClose() && !wv->isViewDiscarded())
    {
        // The tab was closed while a save is still round-tripping: wait for
        // the save and then close, rather than asking about "unsaved changes"
        // that are already being saved.
        if (wv->isSaveInFlight())
        {
            // A close is already parked on this save; re-parking would push
            // a second override cursor that nothing ever pops.
            if (it->closeWaitsForSave)
                return;
            it->closeWaitsForSave = true;
            // The close callback replaces the callback of a drop that waits on this save.
            // The limit may ask again when the save fails and the user keeps the tab.
            it->dropWaitsForSave = false;
            it->dropSaveAsked = false;
            LOG_TRC("TabManager::closeTab: save in flight, deferring close");
            QPointer<TabManager> self = this;
            wv->closeWaitsForSave([self, tabId](bool saved) {
                if (!self)
                    return;
                auto entry = self->findTab(tabId);
                if (entry == self->_tabs.end())
                    return;
                entry->closeWaitsForSave = false;
                // The page shows its close prompt for a failed save.
                if (saved)
                    self->closeTab(tabId);
            });
            return;
        }

        // Hand off to JS to save if dirty, or to settle a draft, and post CLOSE_WINDOW once
        // done; its handler trips _readyToClose and re-enters here.
        LOG_TRC("TabManager::closeTab: save-if-dirty round-trip");
        wv->saveAndClose();
        return;
    }

    // Announce the orderly close to the per-document collab broker (no-op for
    // local-only docs) before the WebView is destroyed, so it can reach the
    // bridge's _document while it is still alive.
    wv->sendCollabBye();

    // The last document of a window gives its place to a start page, and the window stays. The
    // document leaves the strip in the same change that brings the start page there. A window
    // whose tabs all close at once goes away, and so does a window whose last tab is the start
    // page.
    if (_tabs.size() == 1 && !_closingAll && !wv->isStarterScreen())
    {
        setTabLeavingStrip(wv, true);
        addStarterTab();
        detachAt(findTab(tabId));
        return;
    }

    detachAt(it);
    if (_tabs.empty())
        emit requestWindowClose();
    else if (_closingAll)
        continueCloseChain();
}

void TabManager::requestCloseAll()
{
    if (_tabs.empty())
    {
        emit requestWindowClose();
        return;
    }
    // A chain under way asks again about the tab it is closing, and then goes on with every
    // tab.
    _keepTabId = -1;
    if (_closingAll)
    {
        closeTab(_chainTabId);
        return;
    }
    _closingAll = true;
    continueCloseChain();
}

void TabManager::closeOthers(int keepTabId)
{
    if (findTab(keepTabId) == _tabs.end())
        return;
    stopCloseAll();
    _closingAll = true;
    _keepTabId = keepTabId;
    continueCloseChain();
}

void TabManager::stopCloseAll()
{
    if (!_closingAll)
        return;
    _closingAll = false;
    _keepTabId = -1;
    _chainTabId = -1;
    emit closeAllStopped();
}

void TabManager::continueCloseChain()
{
    for (const Entry& e : _tabs)
    {
        if (e.id != _keepTabId)
        {
            _chainTabId = e.id;
            closeTab(e.id);
            return;
        }
    }
    _closingAll = false;
    _keepTabId = -1;
    _chainTabId = -1;
}

void TabManager::activateTab(int tabId)
{
    auto it = findTab(tabId);
    if (it == _tabs.end())
        return;
    hideHoverCard();
    // The tab the user leaves sends an image of its visible area, for its thumbnail.
    auto previous = findTab(_activeTabId);
    if (previous != _tabs.end() && previous != it && !previous->webView->isViewDiscarded())
        previous->webView->evalJS(
            "if (window.app && window.app.map && window.app.map.requestTabThumbnail)"
            "  window.app.map.requestTabThumbnail();");
    _activeTabId = tabId;
    it->lastActiveTick = ++_activationTick;
    // The user is on this tab again, so the limit may ask it to save once more when it
    // next falls behind. A save that never came back is forgotten with the rest: a live
    // save still refuses a second request on its own.
    it->dropSaveAsked = false;
    it->dropWaitsForSave = false;
    // A tab the user passes through keeps its placeholder until they stay on it.
    if (it->webView->isViewDiscarded())
        _viewRestoreTimer->start(kViewRestoreDelayMilliseconds);
    else
        _viewRestoreTimer->stop();
    WebView* wv = it->webView.get();
    _stack->setCurrentWidget(stackWidgetFor(*it));
    _window->setWindowTitle(wv->composedWindowTitle());
    emitTabsChangedNow();
    focusActiveDocument();
    scheduleLiveViewLimit(kLiveViewLimitDelayMilliseconds);
}

void TabManager::activateAdjacentTab(int delta)
{
    const int size = static_cast<int>(_tabs.size());
    if (size < 2)
        return;
    auto it = findTab(_activeTabId);
    if (it == _tabs.end())
        return;
    const int index = static_cast<int>(it - _tabs.begin());
    activateTab(_tabs[(index + delta + size) % size].id);
}

void TabManager::activateRecentlyUsedTab()
{
    if (_tabs.size() < 2)
        return;
    const Entry* pick = nullptr;
    for (const Entry& e : _tabs)
    {
        if (e.id == _activeTabId)
            continue;
        if (!pick || e.lastActiveTick > pick->lastActiveTick)
            pick = &e;
    }
    if (pick)
    {
        // activateTab() changes the entries, so take the id first.
        const int id = pick->id;
        activateTab(id);
    }
}

void TabManager::restoreActiveTabView()
{
    auto it = findTab(_activeTabId);
    if (it == _tabs.end() || !it->webView->isViewDiscarded())
        return;

    restoreTabView(it);
    _stack->setCurrentWidget(it->webView->webEngineView());
    focusActiveDocument();
    scheduleLiveViewLimit(kLiveViewLimitDelayMilliseconds);
}

void TabManager::reorderTab(int fromIndex, int toIndex)
{
    const int size = static_cast<int>(_tabs.size());
    if (fromIndex < 0 || fromIndex >= size || toIndex < 0 || toIndex >= size ||
        fromIndex == toIndex)
        return;

    // A presenting tab's view lives in the full-screen window, not the stack;
    // end the presentation so we reparent the real view.
    _tabs[fromIndex].webView->endPresentation();

    Entry e = std::move(_tabs[fromIndex]);
    QWidget* view = stackWidgetFor(e);
    const int activeId = _activeTabId;
    const int movedId = e.id;
    _tabs.erase(_tabs.begin() + fromIndex);
    _tabs.insert(_tabs.begin() + toIndex, std::move(e));

    _stack->removeWidget(view);
    _stack->insertWidget(toIndex, view);
    if (activeId == movedId)
        _stack->setCurrentWidget(view);

    emitTabsChangedNow();
    focusActiveDocument();
}

void TabManager::onWebViewTitleChanged(WebView* wv, const QString& title)
{
    int id = tabIdForWebView(wv);
    if (id < 0)
        return;
    if (id == _activeTabId)
        _window->setWindowTitle(title);
    emitTabsChangedNow();
}

void TabManager::onWindowActiveChanged(bool active)
{
    if (!active)
        hideHoverCard();
    for (const Entry& e : _tabs)
        e.webView->onWindowActiveChanged(active);
}

QString TabManager::currentTabsJson() const
{
    QJsonArray arr;
    for (const auto& e : _tabs)
    {
        if (e.leavingStrip)
            continue;
        QJsonObject obj;
        obj["id"] = e.id;
        obj["title"] = e.webView->documentTitle();
        obj["path"] = e.webView->documentPath();
        obj["docType"] = e.webView->documentType();
        obj["modified"] = e.webView->isDocumentModified();
        obj["draft"] = e.webView->isDraft();
        obj["active"] = (e.id == _activeTabId);
        obj["hasThumbnail"] = !e.webView->thumbnail().isNull();
        arr.append(obj);
    }
    return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

void TabManager::setTabLeavingStrip(WebView* wv, bool leaving)
{
    for (Entry& e : _tabs)
    {
        if (e.webView.get() != wv)
            continue;
        if (e.leavingStrip == leaving)
            return;
        e.leavingStrip = leaving;
        // A tab that leaves goes from the strip with the next change, together with the tab that
        // takes its place. A tab that comes back shows at once.
        if (!leaving)
            emitTabsChangedNow();
        return;
    }
}

void TabManager::emitTabsChangedNow()
{
    // The strip shows with a single tab too, so that its + button is always there.
    _shellView->setVisible(!_tabs.empty());
    if (_tabs.size() < 2)
        hideHoverCard();
    emit _shellBridge->tabsChanged(currentTabsJson());
}

void TabManager::emitInitialState()
{
    emitTabsChangedNow();
    emit _shellBridge->themeChanged(currentTheme());
    if (_decorations)
        _shellBridge->sendWindowState(_decorations->state(), _decorations->isActive());
}

void TabManager::applyTheme(const QString& theme)
{
    currentTheme() =
        (theme == QStringLiteral("dark")) ? QStringLiteral("dark") : QStringLiteral("light");
    emit _shellBridge->themeChanged(currentTheme());
    applyBackgroundColor();
}

void TabManager::applyBackgroundColor()
{
    const QColor background =
        coda::themeBackgroundColor(currentTheme() == QStringLiteral("dark"));
    const auto paint = [&background](QWidget* widget)
    {
        if (!widget)
            return;
        QPalette palette = widget->palette();
        palette.setColor(QPalette::Window, background);
        widget->setPalette(palette);
        widget->setAutoFillBackground(true);
    };

    // The window clears its whole area, the tab strip's included, when the layout changes.
    // A window with CSD paints its background itself.
    if (_decorations)
        _decorations->setDark(currentTheme() == QStringLiteral("dark"));
    else
    {
        paint(_window);
        paint(_window->centralWidget());
    }
    paint(_stack);

    for (Entry& entry : _tabs)
    {
        if (entry.placeholder)
            paint(entry.placeholder);
        if (entry.webView && !entry.webView->isViewDiscarded())
            entry.webView->webEngineView()->page()->setBackgroundColor(background);
    }
}

void TabManager::showTabContextMenu(int tabId, int x, int y)
{
    auto it = findTab(tabId);
    if (it == _tabs.end())
        return;

    hideHoverCard();
    QMenu menu(_shellView);

    QAction* closeAction = menu.addAction(tr("Close"));
    connect(closeAction, &QAction::triggered, this, [this, tabId]() {
        closeTab(tabId);
    });

    QAction* closeOthersAction = menu.addAction(tr("Close Others"));
    connect(closeOthersAction, &QAction::triggered, this, [this, tabId]() {
        closeOthers(tabId);
    });
    closeOthersAction->setEnabled(_tabs.size() > 1);

    QAction* moveToNewWindowAction = menu.addAction(tr("Move Tab to New Window"));
    connect(moveToNewWindowAction, &QAction::triggered, this, [this, tabId]() {
        onSourceDragEnded(tabId, false);
    });
    // The only tab of a window is already alone in it. A Backstage tab stays in its window.
    moveToNewWindowAction->setEnabled(_tabs.size() > 1 && !it->webView->isStarterScreen());

    QPoint globalPos = _shellView->mapToGlobal(QPoint(x, y));
    menu.exec(globalPos);
}

void TabManager::onThumbnailChanged(WebView* wv, bool isFirstThumbnail)
{
    // The strip only needs to know that a tab has an image, so later images skip the push.
    if (isFirstThumbnail)
        emitTabsChangedNow();
    if (_hoverCard->isVisible() && tabIdForWebView(wv) == _hoverCardTabId)
        showHoverCard();
}

void TabManager::onTabHoverStarted(int tabId, int x, int y, const QString& background,
                                   const QString& text, const QString& border, bool rightToLeft,
                                   const QString& imageBackground, const QString& shadow)
{
    _hoverCardTabId = tabId;
    _hoverCardPosition = QPoint(x, y);
    _hoverCardRightToLeft = rightToLeft;
    _hoverCardImageBackground = stripColor(imageBackground, "#e8e8e8");
    _hoverCardShadow->setColor(stripColor(shadow, "#4d4d4d80"));
    _hoverCardFrame->setStyleSheet(
        QStringLiteral("#tabHoverCard { background: %1; border: 1px solid %3;"
                       " border-radius: %4px; }"
                       "#tabHoverCard QLabel { color: %2; background: transparent; }")
            .arg(stripColor(background, "#f8f9fa").name(), stripColor(text, "#333333").name(),
                 stripColor(border, "#949494").name())
            .arg(kHoverCardRadius));

    // Moving from one tab to the next while a card is up swaps the card at once.
    if (_hoverCard->isVisible())
        showHoverCard();
    else
        _hoverCardTimer->start(kHoverCardDelayMilliseconds);
}

void TabManager::hideHoverCard()
{
    _hoverCardTimer->stop();
    _hoverCardTabId = -1;
    _hoverCard->hide();
}

void TabManager::showHoverCard()
{
    // The active tab shows the document itself, so it gets no card.
    WebView* wv = webViewForTab(_hoverCardTabId);
    if (!wv || wv->thumbnail().isNull() || _hoverCardTabId == _activeTabId)
    {
        _hoverCard->hide();
        return;
    }

    // An image of another shape is fitted inside the frame and centred on the image background.
    // The frame has rounded corners.
    const QString title = wv->documentTitle();
    const qreal pixelRatio = _window->devicePixelRatioF();
    const QSize frameSize(qRound(kHoverCardImageWidth * pixelRatio),
                          qRound(kHoverCardImageHeight * pixelRatio));
    const QImage image =
        wv->thumbnail().scaled(frameSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QImage framed(frameSize, QImage::Format_ARGB32_Premultiplied);
    framed.fill(_hoverCardImageBackground);
    {
        QPainter painter(&framed);
        painter.drawImage((frameSize.width() - image.width()) / 2,
                          (frameSize.height() - image.height()) / 2, image);
    }
    QPixmap pixmap(frameSize);
    pixmap.fill(Qt::transparent);
    {
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QBrush(framed));
        const qreal radius = kHoverCardImageRadius * pixelRatio;
        painter.drawRoundedRect(QRectF(QPointF(0, 0), QSizeF(frameSize)), radius, radius);
    }
    pixmap.setDevicePixelRatio(pixelRatio);
    _hoverCardImage->setPixmap(pixmap);
    // The title starts a little in from the edge of the image where the tab starts. The
    // application stays left to right in a right-to-left language, so the side is given
    // absolutely.
    const bool rightToLeft = _hoverCardRightToLeft;
    _hoverCardTitle->setAlignment(Qt::AlignVCenter | Qt::AlignAbsolute
                                  | (rightToLeft ? Qt::AlignRight : Qt::AlignLeft));
    _hoverCardTitle->setContentsMargins(rightToLeft ? 0 : kHoverCardTitleIndent, 0,
                                        rightToLeft ? kHoverCardTitleIndent : 0, 0);
    _hoverCardTitle->setText(
        _hoverCardTitle->fontMetrics().elidedText(title, Qt::ElideMiddle,
                                                  kHoverCardImageWidth - kHoverCardTitleIndent));
    _hoverCard->setAccessibleName(tr("Preview of %1").arg(title));

    // The card stands a little below the tab. The window is larger than the card by the shadow
    // margin on every side.
    _hoverCard->adjustSize();
    QPoint position = _shellView->mapToGlobal(_hoverCardPosition);
    position.ry() += kHoverCardGap - kHoverCardShadowMargin;
    if (_hoverCardRightToLeft)
        position.rx() -= _hoverCard->width() - kHoverCardShadowMargin;
    else
        position.rx() -= kHoverCardShadowMargin;
    _hoverCard->move(position);
    _hoverCard->show();
}

void TabManager::onSourceDragStarted(int tabId)
{
    // A tabsChanged rebuild can destroy the drag source mid-drag and Chromium
    // then never fires its dragend, so the previous drag's hover state can
    // still be set here.
    LOG_TRC("TabManager::onSourceDragStarted: tab " << tabId << ", clearing hover state");
    hideHoverCard();
    s_dragHoverTarget = nullptr;
    s_dragHoverInsertAt = -1;
    s_lastHoverTarget = nullptr;
    s_lastHoverInsertAt = -1;
}

void TabManager::onSourceDragEnded(int tabId, bool inStripDropHandled)
{
    // Snapshot and clear the hover state so the next drag starts clean.
    TabManager* target = s_dragHoverTarget.data();
    int insertAt = s_dragHoverInsertAt;
    if (!target && s_lastHoverTarget && !s_lastHoverLeftAt.hasExpired(kReleaseUnwindGraceMs))
    {
        target = s_lastHoverTarget.data();
        insertAt = s_lastHoverInsertAt;
    }
    s_dragHoverTarget = nullptr;
    s_lastHoverTarget = nullptr;

    // A target strip's drop, or our own, already handled the move.
    if (findTab(tabId) == _tabs.end() || inStripDropHandled)
        return;

    // The strip's drop never reached its page; complete the move here.
    if (target && target != this)
    {
        target->adoptFromOtherWindow(tabId, insertAt);
        return;
    }
    // A dropless release on our own strip: keep the current order.
    if (target == this)
        return;

    // Released away from every strip: detach into a new window at the cursor.
    // Wayland compositors may ignore the requested position.
    QPoint cursorPos = QCursor::pos();
    TabbedWindow* fresh = new TabbedWindow(_profile);
    fresh->move(cursorPos.x() - fresh->size().width() / 2, cursorPos.y() - 18);
    fresh->show();
    if (auto wv = releaseTab(tabId))
        fresh->manager()->adoptTab(wv.release(), /*insertAt*/ -1);
    else
        fresh->close();
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
