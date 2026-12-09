/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <sal/config.h>

#include <QtInstanceWindow.hxx>
#include <QtInstanceWindow.moc>

#include <vcl/qt/QtUtils.hxx>

#include <QtGui/QWindow>

QtInstanceWindow::QtInstanceWindow(QWidget* pWidget)
    : QtInstanceContainer(pWidget)
{
    // install event filter to handle window activation/deactivation events
    pWidget->installEventFilter(this);
}

QtInstanceWindow::~QtInstanceWindow()
{
    if (m_xWindow.is())
        m_xWindow->clear();
}

void QtInstanceWindow::set_title(const OUString& rTitle)
{
    SolarMutexGuard g;
    QtInstance& rQtInstance = GetQtInstance();
    if (!rQtInstance.IsMainThread())
    {
        rQtInstance.RunInMainThread([&] { set_title(rTitle); });
        return;
    }

    getQWidget()->setWindowTitle(toQString(rTitle));
}

OUString QtInstanceWindow::get_title() const
{
    SolarMutexGuard g;
    QtInstance& rQtInstance = GetQtInstance();
    if (!rQtInstance.IsMainThread())
    {
        OUString sTitle;
        rQtInstance.RunInMainThread([&] { sTitle = get_title(); });
        return sTitle;
    }

    return toOUString(getQWidget()->windowTitle());
}

void QtInstanceWindow::window_move(int x, int y)
{
    SolarMutexGuard g;

    GetQtInstance().RunInMainThread([&] { getQWidget()->move(x, y); });
}

bool QtInstanceWindow::get_resizable() const
{
    SolarMutexGuard g;
    bool bResizable = true;
    GetQtInstance().RunInMainThread(
        [&]
        {
            const QSizePolicy aSizePolicy = getQWidget()->sizePolicy();
            bResizable = (aSizePolicy.horizontalPolicy() != QSizePolicy::Policy::Fixed)
                         || (aSizePolicy.verticalPolicy() != QSizePolicy::Policy::Fixed);
        });
    return bResizable;
}

Size QtInstanceWindow::get_size() const
{
    SolarMutexGuard g;

    Size aSize;
    GetQtInstance().RunInMainThread([&] { aSize = toSize(getQWidget()->size()); });
    return aSize;
}

Point QtInstanceWindow::get_position() const
{
    SolarMutexGuard g;

    Point aPosition;
    GetQtInstance().RunInMainThread([&]
                                    { aPosition = toPoint(getQWidget()->geometry().topLeft()); });
    return aPosition;
}

bool QtInstanceWindow::has_toplevel_focus() const
{
    SolarMutexGuard g;

    bool bFocus = false;
    GetQtInstance().RunInMainThread(
        [&]
        {
            // workaround for QTBUG-148561 ("Wayland: QApplication::activeWindow returns
            // previously active window in QApplication::focusChanged callback"):
            // if there's a focus widget, manually check whether that one is in the
            // window instead of calling QApplication::activeWindow
            if (QWidget* pFocusWidget = QApplication::focusWidget())
            {
                bFocus = pFocusWidget->window() == getQWidget();
                return;
            }

            bFocus = QApplication::activeWindow() == getQWidget();
        });
    return bFocus;
}

void QtInstanceWindow::present()
{
    SolarMutexGuard g;
    GetQtInstance().RunInMainThread(
        [&]
        {
            if (QWindow* pWindow = getQWidget()->windowHandle())
                pWindow->requestActivate();
        });
}

void QtInstanceWindow::set_window_state(const vcl::WindowData& rState)
{
    SolarMutexGuard g;

    const vcl::WindowDataMask eMask = rState.mask();

    GetQtInstance().RunInMainThread(
        [&]
        {
            QRect aGeometry = getQWidget()->geometry();
            if (eMask & vcl::WindowDataMask::X)
                aGeometry.setX(rState.x());
            if (eMask & vcl::WindowDataMask::Y)
                aGeometry.setY(rState.y());
            if (eMask & vcl::WindowDataMask::Width)
                aGeometry.setWidth(rState.width());
            if (eMask & vcl::WindowDataMask::Height)
                aGeometry.setHeight(rState.height());

            getQWidget()->setGeometry(aGeometry);

            if (eMask & vcl::WindowDataMask::State)
            {
                Qt::WindowStates eWindowStates = getQWidget()->windowState();
                eWindowStates
                    &= ~(Qt::WindowState::WindowFullScreen | Qt::WindowState::WindowMaximized
                         | Qt::WindowState::WindowMinimized);

                const vcl::WindowState eState = rState.state();
                if (eState & vcl::WindowState::FullScreen)
                    eWindowStates |= Qt::WindowState::WindowFullScreen;
                else if (eState & vcl::WindowState::Maximized)
                    eWindowStates |= Qt::WindowState::WindowMaximized;
                else if (eState & vcl::WindowState::Minimized)
                    eWindowStates |= Qt::WindowState::WindowMinimized;

                getQWidget()->setWindowState(eWindowStates);
            }
        });
}

vcl::WindowData QtInstanceWindow::get_window_state(vcl::WindowDataMask eMask) const
{
    SolarMutexGuard g;

    vcl::WindowData aData;
    GetQtInstance().RunInMainThread(
        [&]
        {
            aData.setMask(eMask);
            QRect aGeometry = getQWidget()->geometry();
            if (eMask & vcl::WindowDataMask::X)
                aData.setX(aGeometry.x());
            if (eMask & vcl::WindowDataMask::Y)
                aData.setY(aGeometry.y());
            if (eMask & vcl::WindowDataMask::Width)
                aData.setWidth(aGeometry.width());
            if (eMask & vcl::WindowDataMask::Height)
                aData.setHeight(aGeometry.height());
            if (eMask & vcl::WindowDataMask::State)
            {
                vcl::WindowState nState = vcl::WindowState::NONE;
                if (getQWidget()->isMaximized())
                    nState |= vcl::WindowState::Maximized;
                else if (getQWidget()->isMinimized())
                    nState |= vcl::WindowState::Minimized;
                else
                    nState |= vcl::WindowState::Normal;
                aData.setState(nState);
            }
        });

    return aData;
}

css::uno::Reference<css::awt::XWindow> QtInstanceWindow::GetXWindow()
{
    if (!m_xWindow.is())
        m_xWindow.set(new QtXWindow(this));
    return m_xWindow;
}

SystemEnvData QtInstanceWindow::get_system_data() const
{
    assert(false && "Not implemented yet");
    const SystemEnvData* pEnvData = nullptr;

    return *pEnvData;
}

void QtInstanceWindow::resize_to_request() { queue_resize(); }

void QtInstanceWindow::collectScreenShotData(QWidget& rWidget,
                                             weld::ScreenShotCollection& rScreenShotCollection)
{
    if (!rWidget.isVisible())
        return;

    const QRect aGeometry(
        rWidget.mapTo(rWidget.topLevelWidget(), rWidget.mapFromParent(rWidget.pos())),
        rWidget.size());

    const basegfx::B2IRange aRange(aGeometry.left(), aGeometry.top(), aGeometry.right(),
                                   aGeometry.bottom());
    if (!aGeometry.isEmpty())
        rScreenShotCollection.emplace_back(QtInstanceWidget::getHelpId(rWidget), aRange);

    for (QObject* pChild : rWidget.children())
    {
        if (pChild && pChild->isWidgetType())
            collectScreenShotData(static_cast<QWidget&>(*pChild), rScreenShotCollection);
    }
}

weld::ScreenShotCollection QtInstanceWindow::collect_screenshot_data()
{
    weld::ScreenShotCollection aScreenShotCollection;
    collectScreenShotData(*getQWidget(), aScreenShotCollection);
    return aScreenShotCollection;
}

VclPtr<VirtualDevice> QtInstanceWindow::screenshot()
{
    SolarMutexGuard g;

    VclPtr<VirtualDevice> xOutput(VclPtr<VirtualDevice>::Create(DeviceFormat::WITHOUT_ALPHA));
    GetQtInstance().RunInMainThread(
        [&]
        {
            resize_to_request();

            QImage aImage(getQWidget()->size(), QImage::Format_ARGB32);
            getQWidget()->render(&aImage);

            xOutput->SetOutputSize(toSize(aImage.size()));
            xOutput->DrawImage(Point(0, 0), toImage(aImage));
        });

    return xOutput;
}

bool QtInstanceWindow::eventFilter(QObject* pObject, QEvent* pEvent)
{
    SolarMutexGuard g;
    assert(GetQtInstance().IsMainThread());

    if (pObject != getQWidget())
        return false;

    switch (pEvent->type())
    {
        case QEvent::WindowActivate:
        case QEvent::WindowDeactivate:
            signal_container_focus_changed();
            return false;
        default:
            return QtInstanceContainer::eventFilter(pObject, pEvent);
    }
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
