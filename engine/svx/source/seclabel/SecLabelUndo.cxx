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

#include <svx/seclabel/SecLabelUndo.hxx>
#include <svx/seclabel/SecurityLabelTarget.hxx>

#include <com/sun/star/frame/XModel.hpp>

#include <comphelper/scopeguard.hxx>
#include <sfx2/objsh.hxx>
#include <sfx2/viewfrm.hxx>
#include <sfx2/viewsh.hxx>

#include <memory>
#include <utility>

using namespace css;
using namespace ::cpo;

namespace svx::seclabel
{
namespace
{
/// The view that runs the undo when it shows the document of xModel, else the first view of the
/// document, or none.
SfxViewShell* findView(const uno::Reference<frame::XModel>& xModel)
{
    SfxObjectShell* pDocShell = SfxObjectShell::GetShellFromComponent(xModel);
    if (!pDocShell)
        return nullptr;
    SfxViewShell* pView = SfxViewShell::Current();
    if (pView && pView->GetObjectShell() == pDocShell)
        return pView;
    SfxViewFrame* pFrame = SfxViewFrame::GetFirst(pDocShell);
    return pFrame ? pFrame->GetViewShell() : nullptr;
}
}

void editInUndoStep(SecurityLabelTarget& rTarget, const uno::Reference<frame::XModel>& xModel,
                    const std::function<void()>& rEdits)
{
    const bool bUndoStep = rTarget.beginUndoStep();
    comphelper::ScopeGuard aEndUndoStep([&rTarget, bUndoStep] {
        if (bUndoStep)
            rTarget.endUndoStep();
    });
    LabelPart aBefore = readLabelPart(xModel);
    rEdits();
    if (!bUndoStep)
        return;
    SfxObjectShell* pDocShell = SfxObjectShell::GetShellFromComponent(xModel);
    if (SfxUndoManager* pUndoManager = pDocShell ? pDocShell->GetUndoManager() : nullptr)
        pUndoManager->AddUndoAction(
            std::make_unique<LabelPartUndoAction>(xModel, std::move(aBefore), readLabelPart(xModel)));
}

LabelPartUndoAction::LabelPartUndoAction(const uno::Reference<frame::XModel>& xModel,
                                         LabelPart aBefore, LabelPart aAfter)
    : m_xModel(xModel)
    , m_aBefore(std::move(aBefore))
    , m_aAfter(std::move(aAfter))
{
}

void LabelPartUndoAction::Undo() { restore(m_aBefore); }

void LabelPartUndoAction::Redo() { restore(m_aAfter); }

void LabelPartUndoAction::restore(const LabelPart& rPart)
{
    uno::Reference<frame::XModel> xModel(m_xModel);
    if (!xModel.is())
        return;
    const LabelSummary aFrom = readLabelSummary(xModel);
    writeLabelPart(xModel, rPart);
    if (SfxViewShell* pView = findView(xModel))
        notifyLabelChange(*pView, makeLabelChange(aFrom, readLabelSummary(xModel)));
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
