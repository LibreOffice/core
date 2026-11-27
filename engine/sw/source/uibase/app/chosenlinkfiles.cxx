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

#include <sal/config.h>

#include <algorithm>
#include <vector>

#include <comphelper/embeddedobjectcontainer.hxx>
#include <sfx2/linkmgr.hxx>

#include <DocumentLinksAdministrationManager.hxx>
#include <IDocumentLinksAdministration.hxx>
#include <chosenlinkfiles.hxx>
#include <doc.hxx>
#include <docsh.hxx>
#include <view.hxx>
#include <wrtsh.hxx>

namespace {

std::vector<sfx2::SvBaseLink const *> getLinks(SwDocShell & docShell) {
    std::vector<sfx2::SvBaseLink const *> links;
    for (auto const & link:
         docShell.GetDoc()->getIDocumentLinksAdministration().GetLinkManager().GetLinks())
    {
        links.push_back(link.get());
    }
    return links;
}

}

ChosenLinkFiles::ChosenLinkFiles(SwWrtShell & shell):
    docShell_(*shell.GetView().GetDocShell()), linksBefore_(getLinks(docShell_))
{
    docShell_.GetDoc()->GetDocumentLinksAdministrationManager().SetChosenLinks(chosenLinks_);
}

ChosenLinkFiles::~ChosenLinkFiles() {
    docShell_.GetDoc()->GetDocumentLinksAdministrationManager().ResetChosenLinks();
    if (docShell_.getEmbeddedObjectContainer().getUserAllowsLinkUpdate()) {
        return;
    }
    for (auto const link: getLinks(docShell_)) {
        if (std::find(linksBefore_.begin(), linksBefore_.end(), link) == linksBefore_.end()
            && std::find(chosenLinks_.begin(), chosenLinks_.end(), link) == chosenLinks_.end())
        {
            docShell_.OfferLinkUpdate();
            break;
        }
    }
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
