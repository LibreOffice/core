/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 * This file incorporates work covered by the following license notice:
 *
 *   Licensed to the Apache Software Foundation (ASF) under one or more
 *   contributor license agreements. See the NOTICE file distributed
 *   with this work for additional information regarding copyright
 *   ownership. The ASF licenses this file to you under the Apache
 *   License, Version 2.0 (the "License"); you may not use this file
 *   except in compliance with the License. You may obtain a copy of
 *   the License at http://www.apache.org/licenses/LICENSE-2.0 .
 */

#pragma once

#include <sal/config.h>
#include <config_vclplug.h>

#include "QtTools.hxx"
#include "QtWidget.hxx"

#include <salframe.hxx>
#if defined MACOSX
#include <osx/sessioninhibitor.hxx>
#elif defined LINUX || defined __sun || defined FREEBSD || defined OPENBSD
#include <unx/sessioninhibitor.hxx>
#endif
#include <vclpluginapi.h>

#include <sal/types.h>
#include <vcl/svapp.hxx>
#include <vcl/sysdata.hxx>

#include <QtCore/QObject>
#include <QtCore/QPointer>

#if CHECK_ANY_QT_USING_X11
// any better way to get rid of the X11 / Qt type clashes?
#undef Bool
#undef CursorShape
#undef Expose
#undef KeyPress
#undef KeyRelease
#undef FocusIn
#undef FocusOut
#undef FontChange
#undef None
#undef Status
#undef Unsorted
#endif

class QtDragSource;
class QtDropTarget;
class QtInstance;
class QtMainWindow;
class QtMenu;

class QDragMoveEvent;
class QDropEvent;
class QImage;
class QMimeData;
class QPaintDevice;
class QScreen;
class QWidget;

/** Abstract base class for Qt based SalFrame implementations.
 *  Subclasses need to implement the purely virtual graphics-related
 *  methods using a specific graphics backend.
 */
class VCLPLUG_QT_PUBLIC QtFrame : public QObject, public SalFrame
{
    Q_OBJECT

    friend class QtWidget;

    QtWidget* m_pQWidget;
    QtMainWindow* m_pTopLevel;

    QRegion m_aRegion;
    bool m_bNullRegion;

    bool m_bGraphicsInUse;
    SalFrameStyleFlags m_nStyle;
    QtFrame* m_pParent;
    PointerStyle m_ePointerStyle;

    SystemEnvData m_aSystemData;

    QPointer<QtDragSource> m_pDragSource;
    QPointer<QtDropTarget> m_pDropTarget;

    bool m_bDefaultSize;
    bool m_bDefaultPos;
    bool m_bFullScreen;
    bool m_bFullScreenSpanAll;
    sal_uInt32 m_nRestoreScreen;
    QRect m_aRestoreGeometry;

#if defined LINUX || defined __sun || defined FREEBSD || defined OPENBSD || defined MACOSX
    SessionManagerInhibitor m_SessionManagerInhibitor;
#endif
#if CHECK_ANY_QT_USING_X11
    ModKeyFlags m_nKeyModifiers;
#endif

    LanguageType m_nInputLanguage;

    OUString m_aTooltipText;
    QRect m_aTooltipArea;

    void SetDefaultPos();
    Size CalcDefaultSize();
    void SetDefaultSize();

    bool isChild(bool bPlug = true, bool bSysChild = true) const
    {
        SalFrameStyleFlags nMask = SalFrameStyleFlags::NONE;
        if (bPlug)
            nMask |= SalFrameStyleFlags::PLUG;
        if (bSysChild)
            nMask |= SalFrameStyleFlags::SYSTEMCHILD;
        return bool(m_nStyle & nMask);
    }

    bool isWindow() const;
    QWindow* windowHandle() const;
    QScreen* screen() const;
    sal_Int32 screenNumber() const;
    bool isMinimized() const;
    bool isMaximized() const;
    void SetWindowStateImpl(Qt::WindowStates eState);
    void Resize(const QSize& size);

    static int toQtKeyCode(sal_uInt16 nVclCode);

#if QT_VERSION < QT_VERSION_CHECK(6, 6, 0)
private Q_SLOTS:
    void screenChanged(QScreen*);
#endif

protected:
    virtual SalGraphics* GetGraphics() = 0;
    virtual QImage GetImage() = 0;
    virtual SalGraphics* DoAcquireGraphics(const QSize& rSize) = 0;
    virtual void DoHandleResizeEvent(int nWidth, int nHeight) = 0;

    QtFrame(vcl::Window* pWindow, QtFrame* pParent, SalFrameStyleFlags nSalFrameStyle);

public:
    virtual ~QtFrame() override;

    QWidget& GetQWidget() const { return *m_pQWidget; }
    QtMainWindow* GetTopLevelWindow() const { return m_pTopLevel; }
    QWidget* asChild() const;
    qreal devicePixelRatioF() const;

    void Damage(sal_Int32 nExtentsX, sal_Int32 nExtentsY, sal_Int32 nExtentsWidth,
                sal_Int32 nExtentsHeight) const;

    virtual SalGraphics* AcquireGraphics() override;
    virtual void ReleaseGraphics(SalGraphics* pGraphics) override;

    virtual bool PostEvent(std::unique_ptr<ImplSVEvent> pData) override;

    virtual void SetTitle(const OUString& rTitle) override;
    virtual void SetIcon(sal_uInt16 nIcon) override;
    virtual void SetMenu(SalMenu* pMenu) override;

    void registerDragSource(QtDragSource* pDragSource);
    void registerDropTarget(QtDropTarget* pDropTarget);

    void handleDragEnter(QDragEnterEvent* pEvent);
    void handleDragLeave();
    void handleDragMove(QDragMoveEvent* pEvent);
    void handleDrop(QDropEvent* pEvent);
    void handleMoveEvent(QMoveEvent* pEvent);
    void handlePaintEvent(const QPaintEvent* pEvent, QWidget* pWidget);
    void handleResizeEvent(const QResizeEvent* pEvent);
    void handleDevicePixelRatioChange();

    virtual void Show(bool bVisible, bool bNoActivate = false) override;
    virtual void SetMinClientSize(tools::Long nWidth, tools::Long nHeight) override;
    virtual void SetMaxClientSize(tools::Long nWidth, tools::Long nHeight) override;
    virtual void SetPosSize(tools::Long nX, tools::Long nY, tools::Long nWidth, tools::Long nHeight,
                            sal_uInt16 nFlags) override;
    virtual bool StartSystemMove() override;
    virtual Size GetClientSize() override;
    SalFrameGeometry GetUnmirroredGeometry() const override;
    virtual void GetWorkArea(AbsoluteScreenPixelRectangle& rRect) override;
    virtual SalFrame* GetParent() const override;
    virtual void SetModal(bool bModal) override;
    virtual void SetWindowState(const vcl::WindowData& rState) override;
    virtual vcl::WindowData GetWindowState() override;
    virtual void ShowFullScreen(bool bFullScreen, sal_Int32 nDisplay) override;
    virtual void StartPresentation(bool bStart) override;
    virtual void SetAlwaysOnTop(bool bOnTop) override;
    virtual void ToTop(SalFrameToTop nFlags) override;
    virtual void SetPointer(PointerStyle ePointerStyle) override;
    virtual void CaptureMouse(bool bMouse) override;
    virtual void SetPointerPos(tools::Long nX, tools::Long nY) override;
    virtual bool ShowTooltip(const OUString& rText, const tools::Rectangle& rHelpArea) override;
    using SalFrame::Flush;
    virtual void Flush() override;
    virtual void SetInputContext(SalInputContext* pContext) override;
    virtual void EndExtTextInput(EndExtTextInputFlags nFlags) override;
    virtual OUString GetKeyName(sal_uInt16 nKeyCode) override;
    virtual bool MapUnicodeToKeyCode(sal_Unicode aUnicode, LanguageType aLangType,
                                     vcl::KeyCode& rKeyCode) override;
    virtual LanguageType GetInputLanguage() override;
    virtual void UpdateSettings(AllSettings& rSettings) override;
    virtual void Beep() override;
    virtual const SystemEnvData& GetSystemData() const override { return m_aSystemData; }
    virtual SalPointerState GetPointerState() override;
    virtual KeyIndicatorState GetIndicatorState() override;
    virtual void SetParent(SalFrame* pNewParent) override;
    virtual void SetPluginParent(SystemParentData* pNewParent) override;
    virtual void ResetClipRegion() override;
    virtual void BeginSetClipRegion(sal_uInt32 nRects) override;
    virtual void UnionClipRegion(tools::Long nX, tools::Long nY, tools::Long nWidth,
                                 tools::Long nHeight) override;
    virtual void EndSetClipRegion() override;

    virtual void SetScreenNumber(unsigned int) override;
    virtual void SetApplicationID(const OUString&) override;
#if defined(UNX) && !defined(ANDROID) && !defined(IOS) && !defined(MACOSX)
    virtual void ResolveWindowHandle(SystemEnvData& rData) const override;
#endif
    virtual bool GetUseDarkMode() const override;
    virtual bool GetUseReducedAnimation() const override;

    inline bool CallCallback(SalEvent nEvent, const void* pEvent) const;

    void setInputLanguage(LanguageType);
    inline bool isPopup() const;
    static void FillSystemEnvData(SystemEnvData&, QWidget* pWidget, QtFrame* pFrame = nullptr);
};

inline bool QtFrame::CallCallback(SalEvent nEvent, const void* pEvent) const
{
    SolarMutexGuard aGuard;
    return SalFrame::CallCallback(nEvent, pEvent);
}

inline bool QtFrame::isPopup() const
{
    return ((m_nStyle & SalFrameStyleFlags::FLOAT)
            && !(m_nStyle & SalFrameStyleFlags::OWNERDRAWDECORATION));
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
