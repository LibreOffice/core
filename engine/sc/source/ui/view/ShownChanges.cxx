/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * Copyright the Collabora Office contributors.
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

#include <ShownChanges.hxx>

#include <chgviset.hxx>
#include <document.hxx>
#include <viewutil.hxx>

namespace sc
{
void forEachShownChange(ScDocument& rDocument, SCTAB nTab, const ScRange& rArea,
                        const std::function<void(const ShownChange&)>& rShow)
{
    ScChangeTrack* pTrack = rDocument.GetChangeTrack();
    ScChangeViewSettings* pSettings = rDocument.GetChangeViewSettings();
    if (!pTrack || !pTrack->GetFirst() || !pSettings || !pSettings->ShowChanges())
        return;

    ScActionColorChanger aColorChanger(*pTrack);
    auto show = [&](const ScChangeAction& rAction, const ScRange& rRange, bool bMoveSource)
    {
        if (!rRange.Intersects(rArea) || !ScViewUtil::IsActionShown(rAction, *pSettings, rDocument))
            return;
        aColorChanger.Update(rAction);
        rShow(ShownChange{ rAction, rRange, bMoveSource, aColorChanger.GetColor() });
    };

    for (const ScChangeAction* pAction = pTrack->GetFirst(); pAction; pAction = pAction->GetNext())
    {
        if (!pAction->IsVisible())
            continue;
        const ScChangeActionType eType = pAction->GetType();
        const ScBigRange& rBig = pAction->GetBigRange();
        if (rBig.aStart.Tab() == nTab)
        {
            ScRange aRange = rBig.MakeRange(rDocument);
            if (eType == SC_CAT_DELETE_ROWS)
                aRange.aEnd.SetRow(aRange.aStart.Row());
            else if (eType == SC_CAT_DELETE_COLS)
                aRange.aEnd.SetCol(aRange.aStart.Col());
            show(*pAction, aRange, /*bMoveSource*/ false);
        }
        if (eType == SC_CAT_MOVE)
        {
            const ScBigRange& rFrom
                = static_cast<const ScChangeActionMove*>(pAction)->GetFromRange();
            if (rFrom.aStart.Tab() == nTab)
                show(*pAction, rFrom.MakeRange(rDocument), /*bMoveSource*/ true);
        }
    }
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
