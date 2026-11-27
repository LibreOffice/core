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

#include <sal/config.h>

#include <vector>

#include <swdllapi.h>

class SwDocShell;
class SwWrtShell;
namespace sfx2 { class SvBaseLink; }

// Lets the section links of a document read the files that the user chose for them while an
// instance of this class lives (e.g., in the "Insert Section" dialog), also while the links of the
// document are not allowed to be updated, and then offers that update for the further links that
// those files brought along (e.g., a linked image in a chapter file):
class SW_DLLPUBLIC ChosenLinkFiles {
public:
    explicit ChosenLinkFiles(SwWrtShell & shell);

    ~ChosenLinkFiles();

    ChosenLinkFiles(ChosenLinkFiles const &) = delete;
    ChosenLinkFiles & operator=(ChosenLinkFiles const &) = delete;

private:
    SwDocShell & docShell_;
    std::vector<sfx2::SvBaseLink const *> const linksBefore_;
    std::vector<sfx2::SvBaseLink const *> chosenLinks_;
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
