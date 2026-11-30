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

#include "QtFrame.hxx"

#include <headless/CairoCommon.hxx>

#include <vcl/cairo.hxx>

class QtSvpGraphics;

struct CairoDeleter
{
    void operator()(cairo_surface_t* pSurface) const;
};

using UniqueCairoSurface = std::unique_ptr<cairo_surface_t, CairoDeleter>;

class VCLPLUG_QT_PUBLIC QtSvpSalFrame final : public QtFrame
{
    Q_OBJECT

    UniqueCairoSurface m_pSurface;
    std::unique_ptr<QtSvpGraphics> m_pSvpGraphics;
    DamageHandler m_aDamageHandler;

public:
    QtSvpSalFrame(vcl::Window* pWindow, QtFrame* pParent, SalFrameStyleFlags nSalFrameStyle);
    virtual ~QtSvpSalFrame() override;

protected:
    virtual SalGraphics* GetGraphics() override;
    virtual QImage GetImage() override;
    virtual SalGraphics* DoAcquireGraphics(const QSize& rSize) override;
    virtual void DoHandleResizeEvent(int nWidth, int nHeight) override;
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
