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

#include <QMainWindow>
#include <QPointer>

#include <functional>
#include <memory>

class QCloseEvent;
class QScreen;
class WebView;

// A window hosting a single WebView (non-tabbed): the welcome slideshow, a second view of a
// document, or the presenter console. Owns the WebView and deletes it on close; the app autosaves
// on exit, so there is no save prompt.
class StandaloneWindow : public QMainWindow
{
public:
    static StandaloneWindow* wrap(WebView* webView, QWidget* parent = nullptr);

    void setCloseCallback(std::function<void()> cb) { _closeCallback = std::move(cb); }

    void showFullScreenOnScreen(QScreen* screen);

protected:
    bool event(QEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private:
    StandaloneWindow(WebView* webView, QWidget* parent);

    void correctFullScreenSize();

    std::unique_ptr<WebView> _webView;
    std::function<void()> _closeCallback;
    // The screen that the window was last sent full screen to, on Wayland only.
    QPointer<QScreen> _fullScreenScreen;
    // Whether the compositor has sized the window since then.
    bool _fullScreenResized;
    bool _fullScreenCorrected;
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
