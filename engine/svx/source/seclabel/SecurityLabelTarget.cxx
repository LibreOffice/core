/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <svx/seclabel/SecurityLabelTarget.hxx>

#include <COKit/COKit.hxx>
#include <comphelper/kit.hxx>
#include <sfx2/viewsh.hxx>
#include <tools/json_writer.hxx>

namespace svx::seclabel
{
namespace
{
// The label as an object, which has no keys when there is no label.
void putLabel(tools::JsonWriter& rJson, std::string_view aName, const OUString& rClassification,
              const std::vector<StanagCategory>& rCategories)
{
    auto aLabel = rJson.startNode(aName);
    if (rClassification.isEmpty())
        return;

    rJson.put("classification", rClassification);
    auto aArray = rJson.startArray("categories");
    for (const auto& rCategory : rCategories)
    {
        auto aCategory = rJson.startStruct();
        rJson.put("tagName", rCategory.aTagName);
        auto aValues = rJson.startArray("values");
        for (const auto& rValue : rCategory.aValues)
            rJson.putSimpleValue(rValue);
    }
}

OString makeMessage(const LabelChange& rChange, std::string_view aCommandName)
{
    tools::JsonWriter aJson;
    aJson.put("commandName", aCommandName);
    {
        auto aState = aJson.startNode("state");
        aJson.put("action", rChange.aAction);
        aJson.put("marking", rChange.aMarking);
        aJson.put("classification", rChange.aClassification);
        putLabel(aJson, "label", rChange.aClassification, rChange.aCategories);
        aJson.put("oldMarking", rChange.aOldMarking);
        aJson.put("oldClassification", rChange.aOldClassification);
        putLabel(aJson, "oldLabel", rChange.aOldClassification, rChange.aOldCategories);
        if (rChange.nRequestId)
            aJson.put("requestId", rChange.nRequestId);
    }
    return aJson.finishAndGetAsOString();
}
}

SecurityLabelTarget::~SecurityLabelTarget() {}

LabelChange makeLabelChange(const LabelSummary& rBefore, const LabelSummary& rAfter)
{
    LabelChange aChange;
    if (rAfter.aClassification.isEmpty())
        aChange.aAction = u"removed"_ustr;
    else if (rBefore.aClassification.isEmpty())
        aChange.aAction = u"applied"_ustr;
    else
        aChange.aAction = u"changed"_ustr;
    aChange.aClassification = rAfter.aClassification;
    aChange.aCategories = rAfter.aCategories;
    aChange.aMarking = rAfter.aMarking;
    aChange.aOldClassification = rBefore.aClassification;
    aChange.aOldCategories = rBefore.aCategories;
    aChange.aOldMarking = rBefore.aMarking;
    return aChange;
}

OString makeLabelChangeMessage(const LabelChange& rChange)
{
    // The enriched .uno:SecurityLabel statechanged payload: the browser banner reads
    // state.marking (empty => hide) and fires a Security_Label_Changed postMessage from
    // state.action + old/new. wsd broadcasts this to every session. label and oldLabel hold the
    // whole label, for readers that need more than its marking.
    return makeMessage(rChange, ".uno:SecurityLabel");
}

OString makeLabelRequestMessage(const LabelChange& rChange)
{
    // The same fields, so the embedder reads a request as it reads a change.
    return makeMessage(rChange, ".uno:SecurityLabelRequest");
}

void notifyLabelChange(SfxViewShell& rView, const LabelChange& rChange)
{
    if (!comphelper::COKit::isActive())
        return;

    rView.viewCallback(COKitCallbackType::STATE_CHANGED, makeLabelChangeMessage(rChange));
}

void requestLabelChange(SfxViewShell& rView, const LabelChange& rChange)
{
    if (!comphelper::COKit::isActive())
        return;

    rView.viewCallback(COKitCallbackType::STATE_CHANGED, makeLabelRequestMessage(rChange));
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
