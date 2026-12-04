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

#include "StandaloneWindow.hpp"
#include "WebView.hpp"
#include "WindowUtils.hpp"

#include <common/Log.hpp>
#include <common/WelcomeWindow.hpp>

#include <QCloseEvent>
#include <QGuiApplication>
#include <QPalette>
#include <QScreen>
#include <QWindow>

#include <utility>

namespace
{
// The welcome slideshow gets the size of Desktop::welcomeWindowSize(), and the other standalone
// windows, such as a second view of a document and the presenter console, 1.5 times that.
std::pair<int, int> standaloneWindowSize(bool isWelcome)
{
    const int viewportWidth = QGuiApplication::primaryScreen()->availableGeometry().width();
    auto [width, height] = Desktop::welcomeWindowSize(viewportWidth);
    if (!isWelcome)
    {
        width = static_cast<int>(1.5 * width);
        height = static_cast<int>(1.5 * height);
    }
    return { width, height };
}
} // namespace

StandaloneWindow::StandaloneWindow(WebView* webView, QWidget* parent)
    : QMainWindow(parent)
    , _webView(webView)
    , _fullScreenResized(false)
    , _fullScreenCorrected(false)
{
    setCentralWidget(webView->webEngineView());
    webView->setMainWindow(this);

    // The view is on screen before it has painted, and Qt's palette is light whatever the
    // desktop theme says, so without this a dark page would show a white window first.
    QPalette palette = this->palette();
    palette.setColor(QPalette::Window, coda::themeBackgroundColor(coda::prefersDarkMode()));
    setPalette(palette);
    setAutoFillBackground(true);

    const bool isWelcome = webView->isWelcome();
    if (isWelcome)
    {
        setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
        setWindowModality(Qt::WindowModal);
    }
    else
        setMinimumSize(defaultWindowMinimumSize());

    auto[w, h] = standaloneWindowSize(isWelcome);
    resize(w, h);
    if (!isWelcome)
        centerOnWorkArea(this);

    installQuitShortcut(this);
}

StandaloneWindow* StandaloneWindow::wrap(WebView* webView, QWidget* parent)
{
    StandaloneWindow* w = new StandaloneWindow(webView, parent);
    w->show();
    return w;
}

// On a Wayland move to another output, tear the platform window down first so
// the reshow builds a fresh wl_surface. This works around QtWayland reusing the
// surface across hide and show, which the compositor rejects when the surface
// already had a buffer committed. Elsewhere just show full screen in place.
void StandaloneWindow::showFullScreenOnScreen(QScreen* screen)
{
    const bool wayland = QGuiApplication::platformName().startsWith(QLatin1String("wayland"));
    if (wayland && this->screen() != screen)
    {
        if (QWindow* handle = windowHandle())
            handle->destroy();
    }
    _fullScreenScreen = wayland ? screen : nullptr;
    _fullScreenResized = false;
    _fullScreenCorrected = false;
    setScreen(screen);
    move(screen->geometry().topLeft());
    showFullScreen();
}

bool StandaloneWindow::event(QEvent* event)
{
    const bool handled = QMainWindow::event(event);
    switch (event->type())
    {
        case QEvent::DevicePixelRatioChange:
            // A size that arrives after a change of scale is new, so it gets its own check.
            _fullScreenCorrected = false;
            correctFullScreenSize();
            break;
        case QEvent::Resize:
            _fullScreenResized = true;
            correctFullScreenSize();
            break;
        case QEvent::WindowStateChange:
            correctFullScreenSize();
            break;
        default:
            break;
    }
    return handled;
}

// Mutter in its physical layout mode sizes a full screen window for the scale of the screen it
// came from, and keeps that size after the window has entered a screen of another scale. Any
// change of window state makes it compute the size again, so toggle the maximized state, which
// leaves the window full screen.
void StandaloneWindow::correctFullScreenSize()
{
    if (!_fullScreenScreen || !_fullScreenResized || _fullScreenCorrected || !isFullScreen())
        return;
    QScreen* targetScreen = _fullScreenScreen;
    // Until the window has the scale of its new screen, its size is meant for the old one.
    if (screen() != targetScreen || devicePixelRatioF() != targetScreen->devicePixelRatio())
        return;
    const QSize screenSize = targetScreen->geometry().size();
    if (size() == screenSize)
        return;
    QWindow* handle = windowHandle();
    if (!handle)
        return;
    _fullScreenCorrected = true;
    LOG_INF("Full screen window is " << width() << 'x' << height() << " on a screen of "
            << screenSize.width() << 'x' << screenSize.height() << ", asking for its size again");
    handle->setWindowStates(handle->windowStates() ^ Qt::WindowMaximized);
}

void StandaloneWindow::closeEvent(QCloseEvent* event)
{
    if (_closeCallback)
    {
        // Move out first so a re-entrant close can't run it twice.
        auto cb = std::move(_closeCallback);
        cb();
    }
    _webView.reset();

    QMainWindow::closeEvent(event);
    deleteLater();
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
