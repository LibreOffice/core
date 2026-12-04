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

#include <vcl/weld.hxx>

/// Lets the user pick which kinds of content Compare Documents reports changes in, and the author
/// of those changes. The choices are the Office.Writer/Comparison settings, written when the user
/// presses OK.
class SwCompareOptionsDlg final : public weld::GenericDialogController
{
    std::unique_ptr<weld::CheckButton> m_xTables;
    std::unique_ptr<weld::CheckButton> m_xTextFrames;
    std::unique_ptr<weld::CheckButton> m_xHeadersFooters;
    std::unique_ptr<weld::CheckButton> m_xFootnotesEndnotes;
    std::unique_ptr<weld::CheckButton> m_xFormatting;
    std::unique_ptr<weld::CheckButton> m_xMovedText;
    std::unique_ptr<weld::Entry> m_xAuthor;
    std::unique_ptr<weld::Button> m_xOk;

    DECL_LINK(OkHdl, weld::Button&, void);

public:
    SwCompareOptionsDlg(weld::Window* pParent);
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
