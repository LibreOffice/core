/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <SvxSecurityLabelDialog.hxx>

#include <svx/dialmgr.hxx>
#include <svx/seclabel/SecLabelStore.hxx>
#include <svx/seclabel/SecLabelUndo.hxx>
#include <svx/seclabel/SecurityLabelDialog.hxx>
#include <svx/seclabel/StanagLabel.hxx>
#include <svx/strings.hrc>

#include <com/sun/star/frame/XModel.hpp>

#include <comphelper/kit.hxx>
#include <rtl/ustrbuf.hxx>
#include <rtl/uuid.h>
#include <sax/tools/converter.hxx>
#include <sfx2/request.hxx>
#include <sfx2/sfxsids.hrc>
#include <sfx2/viewsh.hxx>
#include <svl/hint.hxx>
#include <svl/intitem.hxx>
#include <svl/stritem.hxx>
#include <tools/datetime.hxx>
#include <vcl/abstdlgimpl.hxx>

#include <set>
#include <utility>

using namespace css;
using namespace ::cpo;

namespace
{
// The embedder's answer to a label request, which the view that asked broadcasts.
class LabelAnswerHint final : public SfxHint
{
public:
    LabelAnswerHint(sal_uInt32 nRequestId, OUString aResult)
        : SfxHint(SfxHintId::SvxSecurityLabelAnswer)
        , m_nRequestId(nRequestId)
        , m_aResult(std::move(aResult))
    {
    }

    sal_uInt32 getRequestId() const { return m_nRequestId; }
    const OUString& getResult() const { return m_aResult; }

private:
    sal_uInt32 m_nRequestId;
    OUString m_aResult;
};

// Whether the embedder of rTarget's document decides if a new label may be applied.
bool needsApproval(const svx::seclabel::SecurityLabelTarget& rTarget)
{
    const SfxViewShell* pView = rTarget.getView();
    return pView && comphelper::COKit::isActive()
           && comphelper::COKit::isLabelApprovalRequired(pView->GetDocId());
}

OUString formatViolation(const svx::seclabel::SpifViolation& rViolation)
{
    using T = svx::seclabel::SpifViolationType;
    switch (rViolation.eType)
    {
        case T::MinSelection:
            return SvxResId(RID_SVXSTR_SECLABEL_MIN)
                .replaceFirst(u"%1", OUString::number(rViolation.nMinSelection))
                .replaceFirst(u"%2", rViolation.aName);
        case T::MaxSelection:
            return SvxResId(RID_SVXSTR_SECLABEL_MAX)
                .replaceFirst(u"%1", OUString::number(rViolation.nMaxSelection))
                .replaceFirst(u"%2", rViolation.aName);
        case T::ExcludedCategory:
            return SvxResId(RID_SVXSTR_SECLABEL_EXCLUDED).replaceFirst(u"%1", rViolation.aName);
        case T::RequiredCategory:
            return SvxResId(RID_SVXSTR_SECLABEL_REQUIRED).replaceFirst(u"%1", rViolation.aName);
    }
    return OUString();
}

// A short note on how many categories the tag admits (empty when unconstrained),
// derived from singleSelection (a max of one) and min/maxSelection (-1 = unbounded).
// nSelectable is how many categories the group actually offers.
OUString selectionHint(const svx::seclabel::SpifCategoryTag& rTag, sal_Int32 nSelectable)
{
    const sal_Int32 nMin = rTag.nMinSelection < 0 ? 0 : rTag.nMinSelection;
    sal_Int32 nMax = rTag.bSingleSelection ? 1 : rTag.nMaxSelection;

    // A max that admits every category on offer rules nothing out.
    if (nMax >= nSelectable)
    {
        nMax = -1;
    }

    if (nMax < 0)
    {
        if (nMin <= 0)
            return OUString(); // unbounded both ways: no note
        return SvxResId(RID_SVXSTR_SECLABEL_HINT_ATLEAST).replaceFirst(u"%1", OUString::number(nMin));
    }
    if (nMin <= 0)
        return SvxResId(RID_SVXSTR_SECLABEL_HINT_ATMOST).replaceFirst(u"%1", OUString::number(nMax));
    if (nMin >= nMax)
        return SvxResId(RID_SVXSTR_SECLABEL_HINT_EXACTLY).replaceFirst(u"%1", OUString::number(nMax));
    return SvxResId(RID_SVXSTR_SECLABEL_HINT_RANGE)
        .replaceFirst(u"%1", OUString::number(nMin))
        .replaceFirst(u"%2", OUString::number(nMax));
}

// Random itemID for the customXml part: {XXXXXXXX-XXXX-XXXX-XXXX-XXXXXXXXXXXX}.
OUString makeGuid()
{
    sal_uInt8 aId[16];
    rtl_createUuid(aId, nullptr, false);
    OUStringBuffer aBuf(u"{");
    for (int i = 0; i < 16; ++i)
    {
        if (i == 4 || i == 6 || i == 8 || i == 10)
            aBuf.append(u"-");
        const OUString aByte = OUString::number(aId[i], 16).toAsciiUpperCase();
        if (aByte.getLength() == 1)
            aBuf.append(u"0");
        aBuf.append(aByte);
    }
    aBuf.append(u"}");
    return aBuf.makeStringAndClear();
}

// A label date as the XML Schema date and time that STANAG 4774 uses, such as
// 2026-12-17T10:20:30Z for a time in UTC.
OUString labelDateTime(const DateTime& rUtc)
{
    util::DateTime aDateTime = rUtc.GetUNODateTime();
    aDateTime.IsUTC = true;
    OUStringBuffer aBuffer;
    sax::Converter::convertDateTime(aBuffer, aDateTime, nullptr, /*bAddTimeIf0AM=*/true);
    return aBuffer.makeStringAndClear();
}
}

SvxSecurityLabelDialog::SvxSecurityLabelDialog(
    weld::Window* pParent, std::unique_ptr<svx::seclabel::SecurityLabelTarget> pTarget)
    : GenericDialogController(pParent, u"svx/ui/seclabeldialog.ui"_ustr,
                              u"SecurityLabelDialog"_ustr)
    , m_pTarget(std::move(pTarget))
    , m_xEditBox(m_xBuilder->weld_widget(u"editbox"_ustr))
    , m_xPolicy(m_xBuilder->weld_combo_box(u"policy"_ustr))
    , m_xClassification(m_xBuilder->weld_combo_box(u"classification"_ustr))
    , m_xCategoriesWin(m_xBuilder->weld_scrolled_window(u"categorieswin"_ustr))
    , m_xPreview(m_xBuilder->weld_label(u"preview"_ustr))
    , m_xOverflow(m_xBuilder->weld_label(u"seclabeloverflow"_ustr))
    , m_xWarning(m_xBuilder->weld_label(u"seclabelwarning"_ustr))
    , m_xOkBtn(m_xBuilder->weld_button(u"ok"_ustr))
    , m_xRelabelBtn(m_xBuilder->weld_button(u"relabel"_ustr))
    , m_xRemoveBtn(m_xBuilder->weld_button(u"remove"_ustr))
{
    // Cap the category area's height so it (and only it) scrolls. This bounds the
    // desktop weld rendering; in online the dialog is laid out by the browser, where
    // the cap comes from jsdialogs.css (#SecurityLabelDialog #categorieswin) instead.
    m_xCategoriesWin->set_size_request(-1, m_xCategoriesWin->get_text_height() * 16);

    // Weld the static category pool (group boxes, header labels, checkboxes) and hide
    // it all; PopulateCategories shows and labels what the active policy needs.
    for (int i = 0; i < MAX_GROUPS; ++i)
    {
        m_xGroupBoxes.push_back(m_xBuilder->weld_widget("group" + OUString::number(i)));
        m_xGroupLabels.push_back(m_xBuilder->weld_label("group" + OUString::number(i) + "label"));
        m_xGroupHints.push_back(m_xBuilder->weld_label("group" + OUString::number(i) + "hint"));
        m_xGroupBoxes[i]->set_visible(false);

        std::vector<std::unique_ptr<weld::CheckButton>> aChecks;
        for (int j = 0; j < MAX_CATS; ++j)
        {
            auto xCheck = m_xBuilder->weld_check_button("g" + OUString::number(i) + "c"
                                                        + OUString::number(j));
            xCheck->set_visible(false);
            xCheck->connect_toggled(LINK(this, SvxSecurityLabelDialog, CategoryToggleHdl));
            aChecks.push_back(std::move(xCheck));
        }
        m_xChecks.push_back(std::move(aChecks));
    }

    // The provisioned policies (WOPI-preset spif/ dir, with the dev stopgap).
    m_aPolicySet.loadProvisioned();

    PopulatePolicies();
    initFromExistingLabel();

    // Removal is offered whenever the document already carries a label.
    m_xRemoveBtn->set_visible(m_bHasLabel);

    m_xPolicy->connect_changed(LINK(this, SvxSecurityLabelDialog, PolicyHdl));
    m_xClassification->connect_changed(LINK(this, SvxSecurityLabelDialog, ClassificationHdl));
    m_xOkBtn->connect_clicked(LINK(this, SvxSecurityLabelDialog, OkHdl));
    m_xRelabelBtn->connect_clicked(LINK(this, SvxSecurityLabelDialog, RelabelHdl));
    m_xRemoveBtn->connect_clicked(LINK(this, SvxSecurityLabelDialog, RemoveHdl));

    m_xWarning->set_label_type(weld::LabelType::Warning);
    m_xOverflow->set_label_type(weld::LabelType::Error);

    // The marking preview reads as a banner, like the one the document gets, so it
    // stands out from the form below it. Online styles it from jsdialogs.css instead
    // (#SecurityLabelDialog #preview); neither the background nor the label type
    // reaches the browser.
    m_xPreview->set_title_background();
    m_xPreview->set_label_type(weld::LabelType::Title);

    UpdatePreview();
}

SvxSecurityLabelDialog::~SvxSecurityLabelDialog() {}

void SvxSecurityLabelDialog::PopulatePolicies()
{
    m_xPolicy->clear();
    for (const auto& rPolicy : m_aPolicySet.aPolicies)
        m_xPolicy->append_text(rPolicy.aName);

    if (m_aPolicySet.empty())
    {
        // Nothing to label with: hide the editor and Apply, leaving only the notice.
        m_pPolicy = nullptr;
        m_xWarning->set_label(SvxResId(RID_SVXSTR_SECLABEL_NOPOLICY));
        m_xWarning->set_visible(true);
        m_xEditBox->set_visible(false);
        m_xOkBtn->set_visible(false);
        return;
    }

    m_xPolicy->set_active(0);
    setActivePolicy(0);
}

void SvxSecurityLabelDialog::setActivePolicy(int nIndex)
{
    if (nIndex < 0 || nIndex >= static_cast<int>(m_aPolicySet.aPolicies.size()))
    {
        m_pPolicy = nullptr;
        return;
    }
    m_pPolicy = &m_aPolicySet.aPolicies[nIndex];
    PopulateClassifications();

    // Returning to the label's own policy restores its stored classification and
    // selections (the cross-policy check-preservation in PopulateCategories cannot,
    // since the other policy's categories never matched).
    if (m_bHasLabel && !m_bForeignPolicy && m_pPolicy->matchesLabel(m_aLabel))
    {
        restoreFromLabel();
        return;
    }
    PopulateCategories();
}

void SvxSecurityLabelDialog::PopulateClassifications()
{
    m_xClassification->clear();
    if (!m_pPolicy)
        return;

    // Obsolete values are hidden for new labels; initFromExistingLabel re-adds one
    // when editing an existing label that uses it.
    for (const auto& rClass : m_pPolicy->aClassifications)
    {
        if (!rClass.bObsolete)
            m_xClassification->append_text(rClass.aName);
    }
}

void SvxSecurityLabelDialog::PopulateCategories()
{
    // Preserve the current checks across a rebuild (classification change), keyed by
    // tag name + category name.
    std::set<std::pair<OUString, OUString>> aChecked;
    for (size_t g = 0; g < m_aGroups.size(); ++g)
    {
        for (int c = 0; c < m_aGroups[g].nCats; ++c)
        {
            if (m_xChecks[g][c]->get_active())
                aChecked.emplace(m_aGroups[g].aTag, m_aGroups[g].aCategories[c]);
        }
    }

    // Reset the pool: hide every group and checkbox, drop the used-slot bookkeeping.
    for (int g = 0; g < MAX_GROUPS; ++g)
    {
        m_xGroupBoxes[g]->set_visible(false);
        for (int c = 0; c < MAX_CATS; ++c)
            m_xChecks[g][c]->set_visible(false);
    }
    m_aGroups.clear();
    m_aCheckGroup.clear();
    m_xOverflow->set_visible(false);
    if (!m_pPolicy || m_xClassification->get_active() == -1)
        return;

    // What the pool cannot show: the tags past the last group slot, and one line per tag
    // with more categories than a group has checkboxes.
    std::vector<OUString> aGroupsNotShown;
    OUString sOverflow;

    const OUString sClassification = m_xClassification->get_active_text();
    int g = 0;
    for (const auto& rTagSet : m_pPolicy->aTagSets)
    {
        for (const auto& rTag : rTagSet.aTags)
        {
            // A group per securityCategoryTag that has at least one category selectable
            // under the current classification.
            std::vector<const svx::seclabel::SpifTagCategory*> aSelectable;
            for (const auto& rCategory : rTag.aCategories)
            {
                if (rCategory.isSelectable(sClassification))
                    aSelectable.push_back(&rCategory);
            }
            if (aSelectable.empty())
                continue;

            if (g >= MAX_GROUPS)
            {
                SAL_WARN("svx.seclabel", "category groups exceed pool of "
                                             << MAX_GROUPS << "; tag '" << rTag.aName
                                             << "' truncated");
                aGroupsNotShown.push_back(rTag.aName);
                continue;
            }

            m_xGroupLabels[g]->set_label(rTag.aName);
            const OUString sHint = selectionHint(rTag, static_cast<sal_Int32>(aSelectable.size()));
            m_xGroupHints[g]->set_label(sHint);
            m_xGroupHints[g]->set_visible(!sHint.isEmpty());
            m_xGroupBoxes[g]->set_visible(true);

            GroupSlot aSlot;
            aSlot.bSingle = rTag.bSingleSelection;
            aSlot.nSelectable = static_cast<int>(aSelectable.size());
            aSlot.aTag = rTag.aName;
            int c = 0;
            for (const auto* pCategory : aSelectable)
            {
                if (c >= MAX_CATS)
                {
                    SAL_WARN("svx.seclabel", "categories of tag '"
                                                 << rTag.aName << "' exceed pool of " << MAX_CATS
                                                 << "; remainder truncated");
                    break;
                }
                const bool bChecked = aChecked.count({ rTag.aName, pCategory->aName }) != 0;
                m_xChecks[g][c]->set_label(pCategory->aName);
                m_xChecks[g][c]->set_active(bChecked);
                m_xChecks[g][c]->set_visible(true);
                m_aCheckGroup[m_xChecks[g][c].get()] = m_aGroups.size();
                aSlot.aCategories.push_back(pCategory->aName);
                ++c;
            }
            aSlot.nCats = c;
            m_aGroups.push_back(std::move(aSlot));
            ++g;

            const sal_Int32 nSelectable = static_cast<sal_Int32>(aSelectable.size());
            if (nSelectable > MAX_CATS)
            {
                sOverflow += (sOverflow.isEmpty() ? u""_ustr : u"\n"_ustr)
                             + SvxResId(RID_SVXSTR_SECLABEL_TOO_MANY_CATEGORIES)
                                   .replaceFirst(u"%1", rTag.aName)
                                   .replaceFirst(u"%2", OUString::number(nSelectable))
                                   .replaceFirst(u"%3", OUString::number(MAX_CATS))
                                   .replaceFirst(u"%4", OUString::number(nSelectable - MAX_CATS));
            }
        }
    }

    if (!aGroupsNotShown.empty())
    {
        OUString sNames;
        for (const OUString& rName : aGroupsNotShown)
            sNames += (sNames.isEmpty() ? u""_ustr : u", "_ustr) + "'" + rName + "'";

        const sal_Int32 nGroups = MAX_GROUPS + static_cast<sal_Int32>(aGroupsNotShown.size());
        sOverflow = SvxResId(RID_SVXSTR_SECLABEL_TOO_MANY_GROUPS)
                        .replaceFirst(u"%1", m_pPolicy->aName)
                        .replaceFirst(u"%2", OUString::number(nGroups))
                        .replaceFirst(u"%3", OUString::number(MAX_GROUPS))
                        .replaceFirst(u"%4", sNames)
                    + (sOverflow.isEmpty() ? u""_ustr : u"\n"_ustr) + sOverflow;
    }

    m_xOverflow->set_label(sOverflow);
    m_xOverflow->set_visible(!sOverflow.isEmpty());
}

void SvxSecurityLabelDialog::initFromExistingLabel()
{
    uno::Reference<frame::XModel> xModel = m_pTarget->getModel();
    if (!xModel.is())
        return;

    if (!svx::seclabel::readLabel(xModel, m_aLabel))
        return;

    m_bHasLabel = true;

    // A label written under a policy we don't have can't be edited structurally;
    // show it read-only and offer re-labeling under an available policy.
    const svx::seclabel::SpifPolicy* pMatch = m_aPolicySet.findByLabel(m_aLabel);
    if (!pMatch)
    {
        enterForeignMode(m_aLabel);
        return;
    }

    // Make the matching policy active in the selector; setActivePolicy restores the
    // stored classification and selections (now that m_bHasLabel/m_aLabel are set).
    const int nIndex = static_cast<int>(pMatch - m_aPolicySet.aPolicies.data());
    m_xPolicy->set_active(nIndex);
    setActivePolicy(nIndex);
}

void SvxSecurityLabelDialog::restoreFromLabel()
{
    // Select the stored classification. An obsolete value is hidden for new labels but
    // must render when editing one that uses it, so append it.
    int nPos = m_xClassification->find_text(m_aLabel.aClassification);
    if (nPos == -1)
    {
        m_xClassification->append_text(m_aLabel.aClassification);
        nPos = m_xClassification->find_text(m_aLabel.aClassification);
    }
    if (nPos != -1)
        m_xClassification->set_active(nPos);

    PopulateCategories();

    // Check the boxes whose tag and category name are among the label's values. Groups can
    // have categories of the same name, which only the tag tells apart.
    std::set<std::pair<OUString, OUString>> aValues;
    for (const auto& rCategory : m_aLabel.aCategories)
    {
        for (const auto& rValue : rCategory.aValues)
            aValues.emplace(rCategory.aTagName, rValue);
    }
    for (size_t nGroup = 0; nGroup < m_aGroups.size(); ++nGroup)
    {
        const GroupSlot& rSlot = m_aGroups[nGroup];
        for (int c = 0; c < rSlot.nCats; ++c)
        {
            // Set both ways: switching policies and back must clear stale ticks, not
            // just add new ones.
            const bool bChecked = aValues.count({ rSlot.aTag, rSlot.aCategories[c] }) != 0;
            m_xChecks[nGroup][c]->set_active(bChecked);
        }
    }
}

void SvxSecurityLabelDialog::enterForeignMode(const svx::seclabel::StanagLabel& rLabel)
{
    m_bForeignPolicy = true;

    // The policy that defines the exact marking is not available here, so show the
    // marking cached with the label, as the banner does; the 4774 label's summary
    // stands in for labels written before the marking was cached.
    setPreview(rLabel.aMarking.isEmpty() ? rLabel.summary() : rLabel.aMarking);

    const OUString sPolicy = rLabel.aPolicyName.isEmpty() ? rLabel.aPolicyId : rLabel.aPolicyName;
    m_xWarning->set_label(SvxResId(RID_SVXSTR_SECLABEL_FOREIGN).replaceFirst(u"%1", sPolicy));
    m_xWarning->set_visible(true);

    // View-only: hide the (provisioned-policy) editor and Apply. Offer Re-label only
    // if there is a provisioned policy to re-label under.
    m_xEditBox->set_visible(false);
    m_xOverflow->set_visible(false);
    m_xOkBtn->set_visible(false);
    m_xRelabelBtn->set_visible(!m_aPolicySet.empty());
}

std::vector<bool> SvxSecurityLabelDialog::collectSelection() const
{
    // One bit per selectable category, in tag-set/tag/category order: exactly how
    // buildLabel and validate index. A tag that outgrew the pool has no checkbox for
    // the remainder, so pad those false -- otherwise every following group is read at
    // a shifted index and the label gets categories nobody checked.
    std::vector<bool> aSelected;
    for (size_t g = 0; g < m_aGroups.size(); ++g)
    {
        for (int c = 0; c < m_aGroups[g].nCats; ++c)
        {
            aSelected.push_back(m_xChecks[g][c]->get_active());
        }

        for (int c = m_aGroups[g].nCats; c < m_aGroups[g].nSelectable; ++c)
        {
            aSelected.push_back(false);
        }
    }

    return aSelected;
}

void SvxSecurityLabelDialog::UpdatePreview()
{
    if (m_bForeignPolicy || !m_pPolicy)
        return; // the foreign/no-policy view owns the preview and notice

    // No marking until a classification is chosen.
    const bool bClassified = m_xClassification->get_active() != -1;
    m_xOkBtn->set_sensitive(bClassified);
    if (!bClassified)
    {
        setPreview(OUString());
        m_xWarning->set_visible(false);
        return;
    }

    const OUString sClassification = m_xClassification->get_active_text();
    const std::vector<bool> aSelected = collectSelection();

    // The marking is derived from a label (the authoritative form); timestamps are
    // irrelevant to the visual marking, so a preview label with empty ones is fine.
    setPreview(m_pPolicy->deriveMarking(
        m_pPolicy->buildLabel(sClassification, aSelected, OUString(), OUString())));

    OUString sWarning;
    for (const auto& rViolation : m_pPolicy->validate(sClassification, aSelected))
    {
        if (!sWarning.isEmpty())
            sWarning += u"\n";
        sWarning += formatViolation(rViolation);
    }
    m_xWarning->set_label(sWarning);
    m_xWarning->set_visible(!sWarning.isEmpty());
}

void SvxSecurityLabelDialog::setPreview(const OUString& rMarking)
{
    m_xPreview->set_label(rMarking);
    m_xPreview->set_visible(!rMarking.isEmpty());
}

IMPL_LINK_NOARG(SvxSecurityLabelDialog, ClassificationHdl, weld::ComboBox&, void)
{
    PopulateCategories();
    UpdatePreview();
}

IMPL_LINK(SvxSecurityLabelDialog, CategoryToggleHdl, weld::Toggleable&, rToggle, void)
{
    // Single-selection group: when a box is checked, clear the others of its group so
    // it behaves like a radio set.
    const auto it = m_aCheckGroup.find(&rToggle);
    if (it != m_aCheckGroup.end() && m_aGroups[it->second].bSingle && rToggle.get_active())
    {
        for (auto& xCheck : m_xChecks[it->second])
        {
            if (xCheck.get() != &rToggle)
                xCheck->set_active(false);
        }
    }

    UpdatePreview();
}

SvxSecurityLabelDialog::PreparedLabel
SvxSecurityLabelDialog::prepareLabel(const OUString& rClassification,
                                     const std::vector<bool>& rSelected) const
{
    DateTime aNow = DateTime::CreateSystemUTC();
    aNow.SetNanoSec(0);
    DateTime aReview(aNow);
    aReview.AddYears(1);

    svx::seclabel::StanagLabel aLabel = m_pPolicy->buildLabel(
        rClassification, rSelected, labelDateTime(aNow), labelDateTime(aReview));
    // Cache the derived marking in the 4778 binding so the banner is correct even when
    // this policy is not provisioned on a later open (the label stays authoritative).
    const OUString sMarking = m_pPolicy->deriveMarking(aLabel);
    aLabel.aMarking = sMarking;
    const OUString sItemProps
        = svx::seclabel::buildItemProps(makeGuid(), svx::seclabel::STANAG_BINDING_SCHEMA);
    // The target renders the marking + placements. The marking is the one just cached.
    svx::seclabel::LabelPlacement aPlacement;
    aPlacement.aMarking = sMarking;
    for (const auto& rClass : m_pPolicy->aClassifications)
    {
        if (rClass.aName == rClassification)
        {
            aPlacement.nColor = svx::seclabel::resolveColor(rClass.aColor);
            break;
        }
    }
    aPlacement.bCoverStart = m_pPolicy->wantsDocumentStart(rClassification, rSelected);
    aPlacement.bCoverEnd = m_pPolicy->wantsDocumentEnd(rClassification, rSelected);
    aPlacement.bPortion = m_pPolicy->wantsPortionMarking(rClassification, rSelected);
    aPlacement.bWatermark = m_pPolicy->wantsWatermark(rClassification, rSelected);
    return { aLabel, sItemProps, aPlacement };
}

void SvxSecurityLabelDialog::applyLabel(const PreparedLabel& rLabel, sal_uInt32 nRequestId)
{
    uno::Reference<frame::XModel> xModel = m_pTarget->getModel();
    if (!xModel.is())
        return;
    const svx::seclabel::LabelSummary aBefore = svx::seclabel::readLabelSummary(xModel);

    svx::seclabel::editInUndoStep(*m_pTarget, xModel, [&] {
        svx::seclabel::storeLabelPart(xModel, rLabel.aLabel.toBindingXml(), rLabel.sItemProps);
        m_pTarget->applyMarking(rLabel.aPlacement);
    });

    // Broadcast the lifecycle event, from the label the document had before and has now.
    svx::seclabel::LabelChange aChange
        = svx::seclabel::makeLabelChange(aBefore, svx::seclabel::readLabelSummary(xModel));
    aChange.nRequestId = nRequestId;
    m_pTarget->notify(aChange);
}

void SvxSecurityLabelDialog::askForLabel(PreparedLabel aLabel)
{
    uno::Reference<frame::XModel> xModel = m_pTarget->getModel();
    if (!xModel.is())
        return;

    const svx::seclabel::LabelSummary aAfter{ aLabel.aLabel.aClassification,
                                              aLabel.aLabel.aCategories,
                                              aLabel.aPlacement.aMarking };
    svx::seclabel::LabelChange aChange
        = svx::seclabel::makeLabelChange(svx::seclabel::readLabelSummary(xModel), aAfter);
    // Shared by all dialogs, so a late answer to a closed dialog never matches a new request.
    static sal_uInt32 nLastRequestId = 0;
    aChange.nRequestId = ++nLastRequestId;
    m_oPending = PendingRequest{ aChange.nRequestId, std::move(aLabel) };
    StartListening(*m_pTarget->getView());

    setWaiting(true);
    m_xWarning->set_label(SvxResId(RID_SVXSTR_SECLABEL_CHECKING));
    m_xWarning->set_visible(true);
    svx::seclabel::requestLabelChange(*m_pTarget->getView(), aChange);
}

void SvxSecurityLabelDialog::setWaiting(bool bWaiting)
{
    m_xEditBox->set_sensitive(!bWaiting);
    m_xOkBtn->set_sensitive(!bWaiting);
    m_xRemoveBtn->set_sensitive(!bWaiting);
}

void SvxSecurityLabelDialog::Notify(SfxBroadcaster& rBC, const SfxHint& rHint)
{
    // The view that asked closes, so no answer will come.
    if (rHint.GetId() == SfxHintId::Dying)
    {
        m_oPending.reset();
        return;
    }

    // Only the view that asked is heard, so an answer in another view never arrives here.
    if (rHint.GetId() != SfxHintId::SvxSecurityLabelAnswer || !m_oPending)
        return;

    const auto& rAnswer = static_cast<const LabelAnswerHint&>(rHint);
    if (rAnswer.getRequestId() == m_oPending->nId)
        answer(static_cast<SfxViewShell&>(rBC), rAnswer.getResult());
}

void SvxSecurityLabelDialog::answer(SfxViewShell& rView, std::u16string_view aResult)
{
    EndListening(rView);
    const PendingRequest aPending = std::move(*m_oPending);
    m_oPending.reset();

    m_xWarning->set_visible(true);

    // A view that may no longer write keeps the document's label, whatever the answer. The
    // editor stays off, as asking again cannot change that.
    if (rView.IsKitReadOnlyView())
    {
        m_xWarning->set_label(SvxResId(RID_SVXSTR_SECLABEL_READONLY));
        return;
    }

    if (aResult == u"allowed")
    {
        applyLabel(aPending.aLabel, aPending.nId);
        m_xDialog->response(RET_OK);
        return;
    }

    setWaiting(false);
    m_xWarning->set_label(SvxResId(aResult == u"refused" ? RID_SVXSTR_SECLABEL_REFUSED
                                                          : RID_SVXSTR_SECLABEL_NOT_CHECKED));
}

IMPL_LINK_NOARG(SvxSecurityLabelDialog, PolicyHdl, weld::ComboBox&, void)
{
    setActivePolicy(m_xPolicy->get_active());
    UpdatePreview();
}

IMPL_LINK_NOARG(SvxSecurityLabelDialog, OkHdl, weld::Button&, void)
{
    if (m_bForeignPolicy || !m_pPolicy || m_xClassification->get_active() == -1 || m_oPending)
        return; // nothing to apply in the read-only foreign or no-policy view, without a
                // classification, or while waiting
    const OUString sClassification = m_xClassification->get_active_text();
    const std::vector<bool> aSelected = collectSelection();
    if (!m_pPolicy->validate(sClassification, aSelected).empty())
        return; // the warning label already shows why; keep the dialog open

    PreparedLabel aLabel = prepareLabel(sClassification, aSelected);
    if (needsApproval(*m_pTarget))
    {
        // The dialog stays open until the embedder answers.
        askForLabel(std::move(aLabel));
        return;
    }
    applyLabel(aLabel, 0);
    m_xDialog->response(RET_OK);
}

IMPL_LINK_NOARG(SvxSecurityLabelDialog, RelabelHdl, weld::Button&, void)
{
    // Leave the read-only foreign view and start a fresh label under the policy
    // selected in the selector: re-enable the editor, drop the notice, restore Apply.
    m_bForeignPolicy = false;
    m_xRelabelBtn->set_visible(false);
    m_xEditBox->set_visible(true);
    m_xOkBtn->set_visible(true);
    setActivePolicy(m_xPolicy->get_active());
    UpdatePreview();
}

IMPL_LINK_NOARG(SvxSecurityLabelDialog, RemoveHdl, weld::Button&, void)
{
    // A removal is not asked about, as the next save keeps the encryption that the document has.
    if (m_oPending)
        return;
    uno::Reference<frame::XModel> xModel = m_pTarget->getModel();
    if (!xModel.is())
        return;
    const svx::seclabel::LabelSummary aBefore = svx::seclabel::readLabelSummary(xModel);
    svx::seclabel::editInUndoStep(*m_pTarget, xModel, [this, &xModel] {
        svx::seclabel::removeLabelPart(xModel); // the customXml part
        m_pTarget->clearMarkings(); // header/footer, body, watermark
    });

    // Broadcast the removal; the empty new marking hides the banner.
    m_pTarget->notify(
        svx::seclabel::makeLabelChange(aBefore, svx::seclabel::readLabelSummary(xModel)));
    m_xDialog->response(RET_OK);
}

namespace svx::seclabel
{
VclPtr<VclAbstractDialog>
CreateSecurityLabelDialog(weld::Window* pParent, std::unique_ptr<SecurityLabelTarget> pTarget)
{
    using AbstractImpl = vcl::AbstractDialogImpl_Async<VclAbstractDialog, SvxSecurityLabelDialog>;
    return VclPtr<AbstractImpl>::Create(pParent, std::move(pTarget));
}

void answerLabelRequest(SfxViewShell& rView, const SfxRequest& rReq)
{
    const SfxUInt32Item* pRequestId = rReq.GetArg<SfxUInt32Item>(FN_PARAM_1);
    const SfxStringItem* pResult = rReq.GetArg<SfxStringItem>(FN_PARAM_2);
    if (!pRequestId || !pResult)
        return;

    rView.Broadcast(LabelAnswerHint(pRequestId->GetValue(), pResult->GetValue()));
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
