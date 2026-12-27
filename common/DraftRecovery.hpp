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

#include <common/DraftStore.hpp>
#include <common/RecoveredDocuments.hpp>

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace drafts
{
/// The documents that open again at the start of the app.
struct Reopened
{
    /// The recovered documents that are no drafts.
    std::vector<RecoveredDocuments::Document> recovered;
    /// The paths of the drafts that an earlier run left behind. A recovered draft is one of them,
    /// and its tab loads the draft file.
    std::vector<std::string> draftPaths;
};

/// Decides what opens again at the start of the app, from the documents of the last emergency
/// save and the drafts folder. A recovered document that the user does not pick is discarded,
/// and so is its draft, when it is one. The drafts come only when openDrafts is set. Nothing
/// comes back when the user closes the dialog that pick shows.
inline std::optional<Reopened> reopenAtStart(std::vector<RecoveredDocuments::Document> recovered,
                                             const RecoveredDocuments::PickFunction& pick,
                                             bool openDrafts)
{
    std::optional<std::vector<RecoveredDocuments::Document>> picked =
        RecoveredDocuments::documentsToReopen(
            std::move(recovered), pick,
            [](const RecoveredDocuments::Document& document)
            {
                const std::string path = RecoveredDocuments::loadPath(document);
                if (contains(path))
                    discard(path);
            });
    if (!picked)
        return std::nullopt;

    Reopened reopened;
    for (RecoveredDocuments::Document& document : *picked)
        if (!contains(RecoveredDocuments::loadPath(document)))
            reopened.recovered.push_back(std::move(document));
    if (openDrafts)
        reopened.draftPaths = leftovers();
    return reopened;
}
} // namespace drafts

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
