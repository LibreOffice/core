
/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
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

#include <condition_variable>
#include <list>
#include <mutex>

#include <comphelper/solarmutex.hxx>
#include <osl/conditn.hxx>
#include <osl/thread.hxx>
#include <tools/long.hxx>

#include "MacInstance.hxx"
#include "clipboard.hxx"

class AquaSalFrame;
class SalFrame;
class SalObject;
class ApplicationEvent;
class Image;
enum class SalEvent;

class AquaSalInstance : public MacInstance, public SalUserEventList
{
    friend class AquaSalFrame;

    bool RunInMainYield( bool bHandleAllCurrentEvents );

    virtual void ProcessEvent( SalUserEvent aEvent ) override;

public:
    virtual void TriggerUserEventProcessing() override;

    NSButtonCell*                           mpButtonCell;
    NSButtonCell*                           mpCheckCell;
    NSButtonCell*                           mpRadioCell;
    NSTextFieldCell*                        mpTextFieldCell;
    NSComboBoxCell*                         mpComboBoxCell;
    NSPopUpButtonCell*                      mpPopUpButtonCell;
    NSStepperCell*                          mpStepperCell;
    NSButtonCell*                           mpListNodeCell;
    osl::Mutex                              maUserEventListMutex;
    osl::Condition                          maWaitingYieldCond;
    bool                                    mbTimerProcessed;
    AquaClipboard*                          mpAquaClipboard;

    static std::list<const ApplicationEvent*> aAppEventList;

    AquaSalInstance();
    virtual ~AquaSalInstance() override;

    virtual void AfterAppInit() override;
    virtual int SVMainRun() override;

    virtual SalFrame* CreateChildFrame(vcl::Window* pWindow, const SystemParentData& rParent,
                                       SalFrameStyleFlags nStyle) override;
    virtual SalFrame* CreateFrame(vcl::Window* pWindow, SalFrame* pParent,
                                  SalFrameStyleFlags nStyle) override;
    virtual void            DestroyFrame( SalFrame* pFrame ) override;
    virtual SalObject* CreateObject(SalFrame* pParent, SystemWindowData* pWindowData) override;
    virtual void            DestroyObject( SalObject* pObject ) override;
    virtual std::unique_ptr<SalVirtualDevice>
                            CreateVirtualDevice( SalGraphics& rGraphics,
                                                   tools::Long nDX, tools::Long nDY,
                                                   DeviceFormat eFormat,
                                                   bool bAlphaMaskTransparent = false ) override;
    virtual std::unique_ptr<SalVirtualDevice>
                            CreateVirtualDevice( SalGraphics& rGraphics,
                                                   tools::Long &nDX, tools::Long &nDY,
                                                   DeviceFormat eFormat,
                                                   const SystemGraphicsData& rData ) override;
    virtual SalTimer*       CreateSalTimer() override;
    virtual std::unique_ptr<SalSystem> CreateSalSystem() override;
    virtual std::shared_ptr<SalBitmap> CreateSalBitmap() override;
    virtual bool            DoYield(bool bWait, bool bHandleAllCurrentEvents) override;
    virtual bool            AnyInput( VclInputFlags nType ) override;
    virtual std::unique_ptr<SalMenu>     CreateMenu( bool bMenuBar, Menu* pVCLMenu ) override;
    virtual std::unique_ptr<SalMenuItem> CreateMenuItem( const SalItemParams & rItemData ) override;
    virtual OpenGLContext*  CreateOpenGLContext() override;
    virtual void            AddToRecentDocumentList(const OUString& rFileUrl, const OUString& rMimeType,
                                                    const OUString& rDocumentService) override;

    virtual OUString        getOSVersion() override;
    virtual OUString GetToolkitName() const override;

    // dtrans implementation
    virtual css::uno::Reference<css::datatransfer::clipboard::XClipboard>
    CreateClipboard(ClipboardSelectionType eSelection) override;
    virtual css::uno::Reference<css::datatransfer::dnd::XDragSource>
    ImplCreateDragSource(const SystemEnvData& rSysEnv) override;
    virtual css::uno::Reference<css::datatransfer::dnd::XDropTarget>
    ImplCreateDropTarget(const SystemEnvData& rSysEnv) override;

    static void handleAppDefinedEvent( NSEvent* pEvent );

    // check whether a particular string is passed on the command line
    // this is needed to avoid duplicate open events through a) command line and b) NSApp's openFile
    static bool isOnCommandLine( const OUString& );

    void delayedSettingsChanged( bool bInvalidate );

    // Is this the NSAppThread?
    virtual bool IsMainThread() const override;

    // event subtypes for NSEventTypeApplicationDefined events
    static const short AppExecuteSVMain   = 1;
    static const short AppStartTimerEvent = 10;
    static const short YieldWakeupEvent   = 20;
    static const short DispatchTimerEvent = 30;

    static NSMenu* GetDynamicDockMenu();

private:
    NSDictionary *mpMenuTranslations;
};

CGImageRef CreateCGImage( const Image& );
NSImage*   CreateNSImage( const Image& );

inline AquaSalInstance* GetAquaSalInstance()
{
    return static_cast<AquaSalInstance*>(GetSalInstance());
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
