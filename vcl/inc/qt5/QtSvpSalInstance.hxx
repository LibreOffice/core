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

#include "QtInstance.hxx"

class VCLPLUG_QT_PUBLIC QtSvpSalInstance : public QtInstance
{
    Q_OBJECT

public:
    explicit QtSvpSalInstance();
    virtual ~QtSvpSalInstance() override;

    virtual std::unique_ptr<SalVirtualDevice>
    CreateVirtualDevice(SalGraphics& rGraphics, tools::Long nDX, tools::Long nDY,
                        DeviceFormat eFormat, bool bAlphaMaskTransparent = false) override;

    virtual std::unique_ptr<SalVirtualDevice>
    CreateVirtualDevice(SalGraphics& rGraphics, tools::Long& nDX, tools::Long& nDY,
                        DeviceFormat eFormat, const SystemGraphicsData& rData) override;

    virtual std::shared_ptr<SalBitmap> CreateSalBitmap() override;

    virtual const cairo_font_options_t* GetCairoFontOptions() override;

protected:
    virtual QtFrame* DoCreateFrame(vcl::Window* pWindow, SalFrameStyleFlags nStyle,
                                   QtFrame* pParent) override;
    OUString getRenderingBackendName() const override;

private:
    static std::unique_ptr<SalVirtualDevice>
    ImplCreateVirtualDevice(SalGraphics& rGraphics, tools::Long& nDX, tools::Long& nDY,
                            const SystemGraphicsData* pData = nullptr,
                            bool bAlphaMaskTransparent = false);
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
