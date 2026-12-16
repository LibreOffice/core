/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#ifndef INCLUDED_SVX_SECLABEL_SECURITYLABELTARGET_HXX
#define INCLUDED_SVX_SECLABEL_SECURITYLABELTARGET_HXX

#include <svx/svxdllapi.h>
#include <svx/seclabel/SecLabelStore.hxx>
#include <cpo/uno/Reference.hxx>
#include <rtl/ustring.hxx>

class SfxViewShell;

namespace com::sun::star::frame
{
class XModel;
}

namespace svx::seclabel
{
/// The visible marking to place, and which policy-driven placements are active.
/// The header/footer ("page") marking is always applied; the flags gate the rest.
struct LabelPlacement
{
    OUString aMarking; ///< the marking string to render
    sal_Int32 nColor = 0; ///< RGB (from the classification colour)
    bool bCoverStart = false; ///< documentStart: cover-page marking
    bool bCoverEnd = false; ///< documentEnd: end-page marking
    bool bPortion = false; ///< portionMarking: mark the selected portion
    bool bWatermark = false; ///< waterMark
};

/// A security-label lifecycle event, pushed to the browser so every client's banner
/// updates and the host receives a postMessage. The wire form is the enriched
/// `.uno:SecurityLabel` statechanged JSON (broadcast at the wsd layer).
struct LabelChange
{
    /// "applied" (no prior label), "changed" (prior label replaced), or "removed".
    OUString aAction;
    OUString aClassification; ///< the new classification (empty on removed)
    std::vector<StanagCategory> aCategories; ///< the new categories (empty on removed)
    OUString aMarking; ///< the new visual marking (empty on removed)
    OUString aOldClassification; ///< the prior classification (empty on applied)
    std::vector<StanagCategory> aOldCategories; ///< the prior categories (empty on applied)
    OUString aOldMarking; ///< the prior visual marking (empty on applied)
    /// The request that the embedder allowed for this change, or 0 when nobody was asked.
    sal_uInt32 nRequestId = 0;
};

/// App-specific placement of a security-label marking. The (app-agnostic) dialog
/// computes the marking + placements from the SPIF policy and drives one of these;
/// each app (Writer/Calc/Impress) renders the marking its own way. Label storage is
/// app-agnostic and handled separately (see <svx/seclabel/SecLabelStore.hxx>).
/// The change from the label rBefore to the label rAfter: applied when rBefore is no label,
/// removed when rAfter is no label, changed otherwise.
SVXCORE_DLLPUBLIC LabelChange makeLabelChange(const LabelSummary& rBefore,
                                              const LabelSummary& rAfter);

/// The .uno:SecurityLabel state message for rChange, as notifyLabelChange sends it.
SVXCORE_DLLPUBLIC OString makeLabelChangeMessage(const LabelChange& rChange);

/// The .uno:SecurityLabelRequest state message, which asks the embedder whether rChange may be
/// applied. It has the fields of the .uno:SecurityLabel state, and rChange.nRequestId names it.
SVXCORE_DLLPUBLIC OString makeLabelRequestMessage(const LabelChange& rChange);

/// Sends rChange to the clients of the document of rView as the state of .uno:SecurityLabel. The
/// banner of every client and the Security_Label_Changed postMessage follow it. Nothing is sent
/// when COKit is not active.
SVXCORE_DLLPUBLIC void notifyLabelChange(SfxViewShell& rView, const LabelChange& rChange);

/// Sends the request for rChange to the embedder of rView, which answers it with
/// .uno:SecurityLabelAnswer. Nothing is sent when COKit is not active.
SVXCORE_DLLPUBLIC void requestLabelChange(SfxViewShell& rView, const LabelChange& rChange);

class SVXCORE_DLLPUBLIC SecurityLabelTarget
{
public:
    virtual ~SecurityLabelTarget();

    /// The document the label applies to (for the app-agnostic storage helpers).
    virtual cpo::uno::Reference<css::frame::XModel> getModel() const = 0;

    /// The view the label is changed in, or null when there is none to ask the embedder through.
    virtual SfxViewShell* getView() const { return nullptr; }

    /// Render the marking with the requested placements, replacing any prior one.
    virtual void applyMarking(const LabelPlacement& rPlacement) = 0;

    /// Clear all label markings this target renders (page/body/watermark).
    virtual void clearMarkings() = 0;

    /// Push a label lifecycle event to any live UI: every client's classification
    /// banner (broadcast) and a host postMessage. No-op off-line.
    virtual void notify(const LabelChange& rChange) = 0;

    /// Opens one undo step of the document for the edits of a label change, and returns true. The
    /// default opens none and returns false, for an app whose label edits are not recorded.
    virtual bool beginUndoStep() { return false; }

    /// Closes the undo step that beginUndoStep opened.
    virtual void endUndoStep() {}
};

} // namespace svx::seclabel

#endif // INCLUDED_SVX_SECLABEL_SECURITYLABELTARGET_HXX

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
