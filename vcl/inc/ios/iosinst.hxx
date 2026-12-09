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

#include <premac.h>
#include <CoreGraphics/CoreGraphics.h>
#include <postmac.h>

#include <tools/link.hxx>

#include <SalYieldMutex.hxx>
#include "headless/svpinst.hxx"
#include "headless/svpframe.hxx"

class IosSalFrame;
class SystemFontList;

class IosSalInstance : public SvpSalInstance
{
public:
    IosSalInstance(std::unique_ptr<SalYieldMutex> pMutex);
    virtual ~IosSalInstance();
    static IosSalInstance* getInstance();

    std::unique_ptr<SalSystem> CreateSalSystem() override;

    void GetWorkArea(AbsoluteScreenPixelRectangle& rRect);
    SalFrame* CreateFrame(vcl::Window* pWindow, SalFrame* pParent,
                          SalFrameStyleFlags nStyle) override;
    SalFrame* CreateChildFrame(vcl::Window* pWindow, const SystemParentData& rParent,
                               SalFrameStyleFlags nStyle) override;
};

class SalData
{
public:
    std::unique_ptr<SystemFontList> mpFontList;
    CGColorSpaceRef mxRGBSpace;
    CGColorSpaceRef mxGraySpace;

    static void ensureThreadAutoreleasePool() {};

    explicit SalData();
    virtual ~SalData();
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
