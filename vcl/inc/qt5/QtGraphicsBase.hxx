/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include <sal/config.h>

#include "QtFrame.hxx"
#include "QtInstance.hxx"

#include <sal/types.h>

#include <QtWidgets/QApplication>

class QtGraphicsBase
{
    QtFrame* const m_pFrame;

public:
    QtGraphicsBase(QtFrame* pFrame)
        : m_pFrame(pFrame)
    {
    }

protected:
    QtFrame* GetFrame() const { return m_pFrame; }
    static void ImplGetResolution(sal_Int32& rDPIX, sal_Int32& rDPIY);
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
