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

#ifndef INCLUDED_SVX_SECLABEL_SECLABELUNDO_HXX
#define INCLUDED_SVX_SECLABEL_SECLABELUNDO_HXX

#include <svx/svxdllapi.h>
#include <svx/seclabel/SecLabelStore.hxx>
#include <cppuhelper/weakref.hxx>
#include <svl/undo.hxx>

#include <functional>

namespace com::sun::star::frame
{
class XModel;
}

namespace svx::seclabel
{
class SecurityLabelTarget;

/// Runs rEdits, the edits of a label change, in one undo step of the document, when rTarget
/// opens one, together with an undo action for the label part of the document.
SVXCORE_DLLPUBLIC void editInUndoStep(SecurityLabelTarget& rTarget,
                                      const cpo::uno::Reference<css::frame::XModel>& xModel,
                                      const std::function<void()>& rEdits);

/// The change of the label part of a document, as an undo action. It holds the label part before
/// and after the change. Its undo and redo send the label change to the clients of the document.
class SVXCORE_DLLPUBLIC LabelPartUndoAction final : public SfxUndoAction
{
public:
    LabelPartUndoAction(const cpo::uno::Reference<css::frame::XModel>& xModel, LabelPart aBefore,
                        LabelPart aAfter);

    void Undo() override;
    void Redo() override;

private:
    void restore(const LabelPart& rPart);

    /// The undo manager that holds this action belongs to the document, so the reference to the
    /// document is weak.
    cpo::uno::WeakReference<css::frame::XModel> m_xModel;
    LabelPart m_aBefore;
    LabelPart m_aAfter;
};
}

#endif // INCLUDED_SVX_SECLABEL_SECLABELUNDO_HXX

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
