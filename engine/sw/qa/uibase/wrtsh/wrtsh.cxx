/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <wrtsh.hxx>

#include <optional>

#include <com/sun/star/awt/Point.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/text/TextContentAnchorType.hpp>
#include <com/sun/star/awt/Size.hpp>
#include <com/sun/star/drawing/XDrawPageSupplier.hpp>
#include <com/sun/star/drawing/XShape.hpp>
#include <com/sun/star/lang/XMultiServiceFactory.hpp>
#include <com/sun/star/text/XTextContent.hpp>
#include <com/sun/star/text/XTextRange.hpp>
#include <com/sun/star/text/XTextDocument.hpp>

#include <COKit/COKit.hxx>
#include <comphelper/kit.hxx>
#include <rtl/ustring.hxx>
#include <sal/types.h>
#include <comphelper/propertyvalue.hxx>
#include <comphelper/configuration.hxx>
#include <comphelper/scopeguard.hxx>
#include <cpo/uno/Sequence.hxx>
#include <editeng/fontitem.hxx>
#include <editeng/lrspitem.hxx>
#include <editeng/svxenum.hxx>
#include <officecfg/Office/Common.hxx>
#include <numrule.hxx>
#include <sfx2/dispatch.hxx>
#include <sfx2/kit/helper.hxx>
#include <sfx2/viewfrm.hxx>

#include <swmodeltestbase.hxx>
#include <doc.hxx>
#include <docsh.hxx>
#include <formatlinebreak.hxx>
#include <ndtxt.hxx>
#include <textcontentcontrol.hxx>
#include <unotxdoc.hxx>
#include <fmtanchr.hxx>
#include <view.hxx>
#include <itabenum.hxx>
#include <frmmgr.hxx>
#include <formatflysplit.hxx>
#include <frmatr.hxx>

#include <vcl/scheduler.hxx>

#include <svx/fontworkbar.hxx>
#include <svx/svdpage.hxx>
#include <svx/svdobj.hxx>
#include <svx/svdview.hxx>
#include <svx/svxids.hrc>
#include <drawdoc.hxx>
#include <IDocumentDrawModelAccess.hxx>
#include <swdtflvr.hxx>
#include <SecLabelApply.hxx>
#include <svx/seclabel/SecLabelStore.hxx>
#include <svx/seclabel/SecLabelUndo.hxx>
#include <svx/seclabel/SecurityLabelTarget.hxx>
#include <svx/seclabel/StanagLabel.hxx>
#include <sfx2/watermarkitem.hxx>
#include <swundo.hxx>
#include <fmthdft.hxx>
#include <pagedesc.hxx>
#include <IDocumentUndoRedo.hxx>
#include <com/sun/star/frame/XModel.hpp>
#include <com/sun/star/awt/FontSlant.hpp>
#include <com/sun/star/style/ParagraphAdjust.hpp>
#include <IDocumentRedlineAccess.hxx>
#include <redline.hxx>
#include <vcl/keycodes.hxx>
#include <editeng/acorrcfg.hxx>
#include <editeng/svxacorr.hxx>
#include <svl/srchitem.hxx>
#include <IDocumentState.hxx>

using namespace css;
using namespace ::cpo;
using namespace ::cpo::uno;

namespace
{
/// Covers sw/source/uibase/wrtsh/ fixes.
class Test : public SwModelTestBase
{
public:
    Test()
        : SwModelTestBase(u"/sw/qa/uibase/wrtsh/data/"_ustr)
    {
    }

protected:
    /// Creates a document with "SEcret body" as its body text and the security label marking
    /// "SEcret" in its header. In the paragraph of the marking, position 0 is before the marking
    /// control, positions 1 to 7 are inside it and position 8 is after it.
    void createDocumentWithMarking()
    {
        createSwDoc();
        uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
        xTextDocument->getText()->setString(u"SEcret body"_ustr);
        uno::Reference<frame::XModel> xModel(mxComponent, uno::UNO_QUERY);
        sw::seclabel::applyMarking(xModel, u"SEcret"_ustr, 0xC00000, u"Standard"_ustr);
    }

    /// The text of the header of the default page style.
    OUString getHeaderString()
    {
        uno::Reference<beans::XPropertySet> xPageStyle(
            getStyles(u"PageStyles"_ustr)->getByName(u"Standard"_ustr), uno::UNO_QUERY);
        uno::Reference<text::XText> xHeader(xPageStyle->getPropertyValue(u"HeaderText"_ustr),
                                            uno::UNO_QUERY);
        return xHeader->getString();
    }

    /// The text portion that starts the marking text, at position 1 of the marking paragraph.
    uno::Reference<beans::XPropertySet> getMarkingTextPortion()
    {
        uno::Reference<beans::XPropertySet> xPageStyle(
            getStyles(u"PageStyles"_ustr)->getByName(u"Standard"_ustr), uno::UNO_QUERY);
        uno::Reference<text::XText> xHeader(xPageStyle->getPropertyValue(u"HeaderText"_ustr),
                                            uno::UNO_QUERY);
        uno::Reference<text::XTextCursor> xCursor = xHeader->createTextCursor();
        xCursor->gotoStart(/*bExpand=*/false);
        xCursor->goRight(2, /*bExpand=*/false);
        return uno::Reference<beans::XPropertySet>(xCursor, uno::UNO_QUERY);
    }

    /// Puts the cursor into the paragraph of the header marking at nPoint, selecting from nMark
    /// when that is given.
    void setHeaderCursor(sal_Int32 nPoint, sal_Int32 nMark = -1)
    {
        SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
        CPPUNIT_ASSERT(pWrtShell->SetCursorInHdFt(SIZE_MAX, /*bInHeader=*/true));
        pWrtShell->SttPara(/*bSelect=*/false);
        const sal_Int32 nStart = nMark >= 0 ? nMark : nPoint;
        if (nStart > 0)
            pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, nStart,
                             /*bBasicCall=*/false);
        if (nMark >= 0 && nPoint > nMark)
            pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/true, nPoint - nMark,
                             /*bBasicCall=*/false);
        CPPUNIT_ASSERT_EQUAL(nPoint, pWrtShell->GetCursor()->GetPoint()->GetContentIndex());
        Scheduler::ProcessEventsToIdle();
    }

    /// Sends one key press of nKeyCode, with nCharacter as its text.
    void pressKey(sal_Unicode nCharacter, sal_uInt16 nKeyCode)
    {
        SwXTextDocument* pTextDocument = getSwTextDoc();
        pTextDocument->postKeyEvent(COKitKeyEventType::DOWN, nCharacter, nKeyCode);
        pTextDocument->postKeyEvent(COKitKeyEventType::UP, nCharacter, nKeyCode);
        Scheduler::ProcessEventsToIdle();
    }
};

CPPUNIT_TEST_FIXTURE(Test, testInsertLineBreak)
{
    // Given an empty document:
    createSwDoc();

    // When inserting a clearing break:
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    std::optional<SwLineBreakClear> oClear = SwLineBreakClear::ALL;
    pWrtShell->InsertLineBreak(oClear);

    // Then make sure it's not just a plain linebreak:
    uno::Reference<css::text::XTextRange> xTextPortion = getRun(getParagraph(1), 1);
    auto aPortionType = getProperty<OUString>(xTextPortion, u"TextPortionType"_ustr);
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: LineBreak
    // - Actual  : Text
    // i.e. the line break lost its "clear" property.
    CPPUNIT_ASSERT_EQUAL(u"LineBreak"_ustr, aPortionType);
    auto xLineBreak
        = getProperty<uno::Reference<text::XTextContent>>(xTextPortion, u"LineBreak"_ustr);
    auto eClear = getProperty<sal_Int16>(xLineBreak, u"Clear"_ustr);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int16>(SwLineBreakClear::ALL), eClear);
}

CPPUNIT_TEST_FIXTURE(Test, testGotoContentControl)
{
    // Given a document with a content control:
    createSwDoc();
    SwDoc* pDoc = getSwDoc();
    uno::Reference<lang::XMultiServiceFactory> xMSF(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XText> xText = xTextDocument->getText();
    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();
    xText->insertString(xCursor, u"test"_ustr, /*bAbsorb=*/false);
    xCursor->gotoStart(/*bExpand=*/false);
    xCursor->gotoEnd(/*bExpand=*/true);
    uno::Reference<text::XTextContent> xContentControl(
        xMSF->createInstance(u"com.sun.star.text.ContentControl"_ustr), uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xContentControlProps(xContentControl, uno::UNO_QUERY);
    xContentControlProps->setPropertyValue(u"ShowingPlaceHolder"_ustr, cpo::uno::Any(true));
    xText->insertTextContent(xCursor, xContentControl, /*bAbsorb=*/true);

    // When going to that content control in placeholder mode:
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SwNodeOffset nIndex = pWrtShell->GetCursor()->GetPointNode().GetIndex();
    SwTextNode* pTextNode = pDoc->GetNodes()[nIndex]->GetTextNode();
    SwTextAttr* pAttr = pTextNode->GetTextAttrForCharAt(0, RES_TXTATR_CONTENTCONTROL);
    auto pTextContentControl = static_txtattr_cast<SwTextContentControl*>(pAttr);
    auto& rFormatContentControl
        = static_cast<SwFormatContentControl&>(pTextContentControl->GetAttr());
    pWrtShell->GotoContentControl(rFormatContentControl);

    // Then make sure that the content control is selected (without the dummy character):
    // Without the accompanying fix in place, this test would have failed, the user had to manually
    // select the placeholder text.
    sal_Int32 nStart = pWrtShell->GetCursor()->Start()->GetContentIndex();
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1), nStart);
    sal_Int32 nEnd = pWrtShell->GetCursor()->End()->GetContentIndex();
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(5), nEnd);
}

CPPUNIT_TEST_FIXTURE(Test, testTickCheckboxContentControl)
{
    // Given a document with a checkbox (checked) content control:
    createSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();

    // The default Liberation Serif doesn't have a checkmark glyph, avoid font fallback.
    SwView& rView = pWrtShell->GetView();
    SfxItemSet aSet(
        SfxItemSet::makeFixedSfxItemSet<RES_CHRATR_BEGIN, RES_CHRATR_END>(rView.GetPool()));
    SvxFontItem aFont(FAMILY_DONTKNOW, u"DejaVu Sans"_ustr, OUString(), PITCH_DONTKNOW,
                      RTL_TEXTENCODING_DONTKNOW, RES_CHRATR_FONT);
    aSet.Put(aFont);
    pWrtShell->SetAttrSet(aSet);

    uno::Reference<lang::XMultiServiceFactory> xMSF(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XText> xText = xTextDocument->getText();
    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();
    xText->insertString(xCursor, u"☒"_ustr, /*bAbsorb=*/false);
    xCursor->gotoStart(/*bExpand=*/false);
    xCursor->gotoEnd(/*bExpand=*/true);
    uno::Reference<text::XTextContent> xContentControl(
        xMSF->createInstance(u"com.sun.star.text.ContentControl"_ustr), uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xContentControlProps(xContentControl, uno::UNO_QUERY);
    xContentControlProps->setPropertyValue(u"Checkbox"_ustr, cpo::uno::Any(true));
    xContentControlProps->setPropertyValue(u"Checked"_ustr, cpo::uno::Any(true));
    xContentControlProps->setPropertyValue(u"CheckedState"_ustr, cpo::uno::Any(u"☒"_ustr));
    xContentControlProps->setPropertyValue(u"UncheckedState"_ustr, cpo::uno::Any(u"☐"_ustr));
    xText->insertTextContent(xCursor, xContentControl, /*bAbsorb=*/true);

    // When clicking on that content control:
    SwTextNode* pTextNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    SwTextAttr* pAttr = pTextNode->GetTextAttrForCharAt(0, RES_TXTATR_CONTENTCONTROL);
    auto pTextContentControl = static_txtattr_cast<SwTextContentControl*>(pAttr);
    auto& rFormatContentControl
        = static_cast<SwFormatContentControl&>(pTextContentControl->GetAttr());
    pWrtShell->GotoContentControl(rFormatContentControl);

    // Then make sure that the checkbox is no longer checked:
    // Without the accompanying fix in place, this test would have failed:
    // - Expected: ☐
    // - Actual  : ☒
    // i.e. the text node's text was "Ballot Box with X", not just "Ballot Box".
    CPPUNIT_ASSERT_EQUAL(u"☐"_ustr, pTextNode->GetExpandText(pWrtShell->GetLayout()));
}

CPPUNIT_TEST_FIXTURE(Test, testInsertContentControl)
{
    // Given an empty document:
    createSwDoc();

    // When inserting a content control:
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->InsertContentControl(SwContentControlType::RICH_TEXT);

    // Then make sure that the matching text attribute is added to the document model:
    SwTextNode* pTextNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    // Without the accompanying fix in place, this test would have failed, nothing happened on
    // InsertContentControl().
    CPPUNIT_ASSERT(pTextNode->GetTextAttrForCharAt(0, RES_TXTATR_CONTENTCONTROL));
}

CPPUNIT_TEST_FIXTURE(Test, testInsertCheckboxContentControl)
{
    // Given an empty document:
    createSwDoc();

    // When inserting a content control:
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();

    // The default Liberation Serif doesn't have a checkmark glyph, avoid font fallback.
    SwView& rView = pWrtShell->GetView();
    SfxItemSet aSet(
        SfxItemSet::makeFixedSfxItemSet<RES_CHRATR_BEGIN, RES_CHRATR_END>(rView.GetPool()));
    SvxFontItem aFont(FAMILY_DONTKNOW, u"DejaVu Sans"_ustr, OUString(), PITCH_DONTKNOW,
                      RTL_TEXTENCODING_DONTKNOW, RES_CHRATR_FONT);
    aSet.Put(aFont);
    pWrtShell->SetAttrSet(aSet);

    pWrtShell->InsertContentControl(SwContentControlType::CHECKBOX);

    // Then make sure that the matching text attribute is added to the document model:
    SwTextNode* pTextNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    SwTextAttr* pAttr = pTextNode->GetTextAttrForCharAt(0, RES_TXTATR_CONTENTCONTROL);
    auto pTextContentControl = static_txtattr_cast<SwTextContentControl*>(pAttr);
    auto& rFormatContentControl
        = static_cast<SwFormatContentControl&>(pTextContentControl->GetAttr());
    std::shared_ptr<SwContentControl> pContentControl = rFormatContentControl.GetContentControl();
    // Without the accompanying fix in place, this test would have failed, the inserted content
    // control wasn't a checkbox one.
    CPPUNIT_ASSERT(pContentControl->GetCheckbox());
}

CPPUNIT_TEST_FIXTURE(Test, testSelectDropdownContentControl)
{
    // Given a document with a dropdown content control:
    createSwDoc();
    uno::Reference<lang::XMultiServiceFactory> xMSF(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XText> xText = xTextDocument->getText();
    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();
    xText->insertString(xCursor, u"choose an item"_ustr, /*bAbsorb=*/false);
    xCursor->gotoStart(/*bExpand=*/false);
    xCursor->gotoEnd(/*bExpand=*/true);
    uno::Reference<text::XTextContent> xContentControl(
        xMSF->createInstance(u"com.sun.star.text.ContentControl"_ustr), uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xContentControlProps(xContentControl, uno::UNO_QUERY);
    {
        cpo::uno::Sequence<beans::PropertyValues> aListItems = {
            {
                comphelper::makePropertyValue(u"DisplayText"_ustr, cpo::uno::Any(u"red"_ustr)),
                comphelper::makePropertyValue(u"Value"_ustr, cpo::uno::Any(u"R"_ustr)),
            },
            {
                comphelper::makePropertyValue(u"DisplayText"_ustr, cpo::uno::Any(u"green"_ustr)),
                comphelper::makePropertyValue(u"Value"_ustr, cpo::uno::Any(u"G"_ustr)),
            },
            {
                comphelper::makePropertyValue(u"DisplayText"_ustr, cpo::uno::Any(u"blue"_ustr)),
                comphelper::makePropertyValue(u"Value"_ustr, cpo::uno::Any(u"B"_ustr)),
            },
        };
        xContentControlProps->setPropertyValue(u"ListItems"_ustr, cpo::uno::Any(aListItems));
    }
    xText->insertTextContent(xCursor, xContentControl, /*bAbsorb=*/true);

    // When clicking on that content control:
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SwTextNode* pTextNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    SwTextAttr* pAttr = pTextNode->GetTextAttrForCharAt(0, RES_TXTATR_CONTENTCONTROL);
    auto pTextContentControl = static_txtattr_cast<SwTextContentControl*>(pAttr);
    auto& rFormatContentControl
        = static_cast<SwFormatContentControl&>(pTextContentControl->GetAttr());
    rFormatContentControl.GetContentControl()->SetSelectedListItem(0);
    pWrtShell->GotoContentControl(rFormatContentControl);

    // Then make sure that the document text is updated:
    // Without the accompanying fix in place, this test would have failed:
    // - Expected: red
    // - Actual  : choose an item
    // i.e. the document text was unchanged instead of display text of the first list item.
    CPPUNIT_ASSERT_EQUAL(u"red"_ustr, pTextNode->GetExpandText(pWrtShell->GetLayout()));
}

CPPUNIT_TEST_FIXTURE(Test, testInsertDropdownContentControl)
{
    // Given an empty document:
    createSwDoc();

    // When inserting a content control:
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->InsertContentControl(SwContentControlType::DROP_DOWN_LIST);

    // Then make sure that the matching text attribute is added to the document model:
    SwTextNode* pTextNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    SwTextAttr* pAttr = pTextNode->GetTextAttrForCharAt(0, RES_TXTATR_CONTENTCONTROL);
    auto pTextContentControl = static_txtattr_cast<SwTextContentControl*>(pAttr);
    auto& rFormatContentControl
        = static_cast<SwFormatContentControl&>(pTextContentControl->GetAttr());
    std::shared_ptr<SwContentControl> pContentControl = rFormatContentControl.GetContentControl();
    // Without the accompanying fix in place, this test would have failed:
    // - Expected: 1
    // - Actual  : 0
    // i.e. the inserted content control was a default (rich text) one, not a dropdown.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), pContentControl->GetListItems().size());
}

CPPUNIT_TEST_FIXTURE(Test, testReplacePictureContentControl)
{
    // Given a document with a picture content control:
    createSwDoc();
    uno::Reference<lang::XMultiServiceFactory> xMSF(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XText> xText = xTextDocument->getText();
    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();
    uno::Reference<beans::XPropertySet> xTextGraphic(
        xMSF->createInstance(u"com.sun.star.text.TextGraphicObject"_ustr), uno::UNO_QUERY);
    xTextGraphic->setPropertyValue(u"AnchorType"_ustr,
                                   cpo::uno::Any(text::TextContentAnchorType_AS_CHARACTER));
    uno::Reference<text::XTextContent> xTextContent(xTextGraphic, uno::UNO_QUERY);
    xText->insertTextContent(xCursor, xTextContent, false);
    xCursor->gotoStart(/*bExpand=*/false);
    xCursor->gotoEnd(/*bExpand=*/true);
    uno::Reference<text::XTextContent> xContentControl(
        xMSF->createInstance(u"com.sun.star.text.ContentControl"_ustr), uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xContentControlProps(xContentControl, uno::UNO_QUERY);
    xContentControlProps->setPropertyValue(u"ShowingPlaceHolder"_ustr, cpo::uno::Any(true));
    xContentControlProps->setPropertyValue(u"Picture"_ustr, cpo::uno::Any(true));
    xText->insertTextContent(xCursor, xContentControl, /*bAbsorb=*/true);

    // When clicking on that content control:
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GotoObj(/*bNext=*/true, GotoObjFlags::Any);
    pWrtShell->EnterSelFrameMode();
    const SwFrameFormat* pFlyFormat = pWrtShell->GetFlyFrameFormat();
    const SwFormatAnchor& rFormatAnchor = pFlyFormat->GetAnchor();
    SwNode* pAnchorNode = rFormatAnchor.GetAnchorNode();
    SwTextNode* pTextNode = pAnchorNode->GetTextNode();
    SwTextAttr* pAttr = pTextNode->GetTextAttrForCharAt(0, RES_TXTATR_CONTENTCONTROL);
    auto pTextContentControl = static_txtattr_cast<SwTextContentControl*>(pAttr);
    auto& rFormatContentControl
        = static_cast<SwFormatContentControl&>(pTextContentControl->GetAttr());
    pWrtShell->GotoContentControl(rFormatContentControl);

    // Then make sure that the placeholder stays until a picture is chosen:
    CPPUNIT_ASSERT(rFormatContentControl.GetContentControl()->GetShowingPlaceHolder());
    // Without the accompanying fix in place, this test would have failed, there was no special
    // handling for picture content control (how to interact with them), and the default handler
    // killed the image selection.
    CPPUNIT_ASSERT(pWrtShell->IsFrameSelected());
}

CPPUNIT_TEST_FIXTURE(Test, testInsertPictureContentControl)
{
    // Given an empty document:
    createSwDoc();

    // When inserting a content control:
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->InsertContentControl(SwContentControlType::PICTURE);

    // Then make sure that the matching text attribute is added to the document model:
    SwTextNode* pTextNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    SwTextAttr* pAttr = pTextNode->GetTextAttrForCharAt(0, RES_TXTATR_CONTENTCONTROL);
    auto pTextContentControl = static_txtattr_cast<SwTextContentControl*>(pAttr);
    auto& rFormatContentControl
        = static_cast<SwFormatContentControl&>(pTextContentControl->GetAttr());
    std::shared_ptr<SwContentControl> pContentControl = rFormatContentControl.GetContentControl();
    // Without the accompanying fix in place, this test would have failed, there was no special
    // handling for picture content control, no placeholder fly content was inserted.
    CPPUNIT_ASSERT(pContentControl->GetPicture());
    CPPUNIT_ASSERT(pTextNode->GetTextAttrForCharAt(1, RES_TXTATR_FLYCNT));
}

CPPUNIT_TEST_FIXTURE(Test, testSelectDateContentControl)
{
    // Given a document with a date content control:
    createSwDoc();
    uno::Reference<lang::XMultiServiceFactory> xMSF(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XText> xText = xTextDocument->getText();
    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();
    xText->insertString(xCursor, u"test"_ustr, /*bAbsorb=*/false);
    xCursor->gotoStart(/*bExpand=*/false);
    xCursor->gotoEnd(/*bExpand=*/true);
    uno::Reference<text::XTextContent> xContentControl(
        xMSF->createInstance(u"com.sun.star.text.ContentControl"_ustr), uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xContentControlProps(xContentControl, uno::UNO_QUERY);
    xContentControlProps->setPropertyValue(u"Date"_ustr, cpo::uno::Any(true));
    xContentControlProps->setPropertyValue(u"DateFormat"_ustr, cpo::uno::Any(u"YYYY-MM-DD"_ustr));
    xContentControlProps->setPropertyValue(u"DateLanguage"_ustr, cpo::uno::Any(u"en-US"_ustr));
    xText->insertTextContent(xCursor, xContentControl, /*bAbsorb=*/true);

    // When clicking on that content control:
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SwTextNode* pTextNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    SwTextAttr* pAttr = pTextNode->GetTextAttrForCharAt(0, RES_TXTATR_CONTENTCONTROL);
    auto pTextContentControl = static_txtattr_cast<SwTextContentControl*>(pAttr);
    auto& rFormatContentControl
        = static_cast<SwFormatContentControl&>(pTextContentControl->GetAttr());
    rFormatContentControl.GetContentControl()->SetSelectedDate(44705);
    pWrtShell->GotoContentControl(rFormatContentControl);

    // Then make sure that the document text is updated:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 2022-05-24
    // - Actual  : test
    // i.e. the content control was not updated.
    CPPUNIT_ASSERT_EQUAL(u"2022-05-24"_ustr, pTextNode->GetExpandText(pWrtShell->GetLayout()));
    CPPUNIT_ASSERT_EQUAL(u"2022-05-24T00:00:00Z"_ustr,
                         rFormatContentControl.GetContentControl()->GetCurrentDate());
}

CPPUNIT_TEST_FIXTURE(Test, testInsertDateContentControl)
{
    // Given an empty document:
    createSwDoc();

    // When inserting a date content control:
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->InsertContentControl(SwContentControlType::DATE);

    // Then make sure that the matching text attribute is added to the document model:
    SwTextNode* pTextNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    SwTextAttr* pAttr = pTextNode->GetTextAttrForCharAt(0, RES_TXTATR_CONTENTCONTROL);
    auto pTextContentControl = static_txtattr_cast<SwTextContentControl*>(pAttr);
    auto& rFormatContentControl
        = static_cast<SwFormatContentControl&>(pTextContentControl->GetAttr());
    std::shared_ptr<SwContentControl> pContentControl = rFormatContentControl.GetContentControl();
    // Without the accompanying fix in place, this test would have failed, there was no special
    // handling for date content control.
    CPPUNIT_ASSERT(pContentControl->GetDate());
}

CPPUNIT_TEST_FIXTURE(Test, testInsertPlainTextContentControl)
{
    // Given an empty document:
    createSwDoc();

    // When inserting a plain text content control:
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->InsertContentControl(SwContentControlType::PLAIN_TEXT);

    // Then make sure that the matching text attribute is added to the document model:
    SwTextNode* pTextNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    SwTextAttr* pAttr = pTextNode->GetTextAttrForCharAt(0, RES_TXTATR_CONTENTCONTROL);
    auto pTextContentControl = static_txtattr_cast<SwTextContentControl*>(pAttr);
    auto& rFormatContentControl
        = static_cast<SwFormatContentControl&>(pTextContentControl->GetAttr());
    std::shared_ptr<SwContentControl> pContentControl = rFormatContentControl.GetContentControl();
    // Without the accompanying fix in place, this test would have failed, there was no special
    // handling for plain text content controls.
    CPPUNIT_ASSERT(pContentControl->GetPlainText());

    CPPUNIT_ASSERT(pContentControl->GetShowingPlaceHolder());
    pWrtShell->GotoContentControl(rFormatContentControl);
    CPPUNIT_ASSERT(pContentControl->GetShowingPlaceHolder());
    pWrtShell->Insert(u"Foo"_ustr);
    // No longer showing placeholder text, as it has been changed
    CPPUNIT_ASSERT(!pContentControl->GetShowingPlaceHolder());
}

CPPUNIT_TEST_FIXTURE(Test, testInsertComboBoxContentControl)
{
    // Given an empty document:
    createSwDoc();

    // When inserting a combo box content control:
    dispatchCommand(mxComponent, u".uno:InsertComboBoxContentControl"_ustr, {});

    // Then make sure that the matching text attribute is added to the document model:
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SwTextNode* pTextNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    // Without the accompanying fix in place, this test would have failed, no content control was
    // inserted.
    SwTextAttr* pAttr = pTextNode->GetTextAttrForCharAt(0, RES_TXTATR_CONTENTCONTROL);
    CPPUNIT_ASSERT(pAttr);
    auto pTextContentControl = static_txtattr_cast<SwTextContentControl*>(pAttr);
    auto& rFormatContentControl
        = static_cast<SwFormatContentControl&>(pTextContentControl->GetAttr());
    std::shared_ptr<SwContentControl> pContentControl = rFormatContentControl.GetContentControl();
    CPPUNIT_ASSERT(pContentControl->GetComboBox());
}

void InsertSplitFly(SwWrtShell* pWrtShell)
{
    SwPosition aInsertPos = *pWrtShell->GetCursor()->GetPoint();
    // Insert a table:
    SwInsertTableOptions aTableOptions(SwInsertTableFlags::DefaultBorder, 0);
    pWrtShell->InsertTable(aTableOptions, /*nRows=*/2, /*nCols=*/1);
    pWrtShell->MoveTable(GotoPrevTable, fnTableStart);
    pWrtShell->GoPrevCell();
    pWrtShell->Insert(u"A1"_ustr);
    // Select cell:
    pWrtShell->SelAll();
    // Select table:
    pWrtShell->SelAll();
    // Wrap the table in a text frame:
    SwFlyFrameAttrMgr aMgr(true, pWrtShell, Frmmgr_Type::TEXT, nullptr);
    pWrtShell->StartAllAction();
    aMgr.InsertFlyFrame(RndStdIds::FLY_AT_PARA, aMgr.GetPos(), aMgr.GetSize());
    pWrtShell->EndAllAction();
    // Set fly properties:
    pWrtShell->StartAllAction();
    SwFrameFormat* pFly = pWrtShell->GetFlyFrameFormat();
    SwAttrSet aSet(pFly->GetAttrSet());
    aSet.Put(SwFormatFlySplit(true));
    SwFormatAnchor aAnchor(RndStdIds::FLY_AT_PARA);
    aAnchor.SetAnchor(&aInsertPos);
    aSet.Put(aAnchor);
    SwDoc* pDoc = pWrtShell->GetDoc();
    pDoc->SetAttr(aSet, *pFly);
    pWrtShell->EndAllAction();
    pWrtShell->EnterStdMode();
}

CPPUNIT_TEST_FIXTURE(Test, testSplitFlysAnchorJoin)
{
    // Given a document with two paragraphs, each serving as an anchor of a split fly:
    createSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"first para"_ustr);
    pWrtShell->SplitNode();
    pWrtShell->Insert(u"second para"_ustr);
    pWrtShell->SttEndDoc(/*bStt=*/true);
    InsertSplitFly(pWrtShell);
    pWrtShell->SttEndDoc(/*bStt=*/false);
    pWrtShell->SttPara();
    InsertSplitFly(pWrtShell);

    // When trying to delete at the end of the first para:
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->EndPara();
    pWrtShell->DelRight();

    // Then make sure the join doesn't happen till a text node can only be an anchor for one split
    // fly:
    pWrtShell->SttEndDoc(/*bStt=*/true);
    SwCursor* pCursor = pWrtShell->GetCursor();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: first para
    // - Actual  : first parasecond para
    // i.e. we did join the 2 anchors and for complex enough documents the layout never finished.
    CPPUNIT_ASSERT_EQUAL(u"first para"_ustr, pCursor->GetPointNode().GetTextNode()->GetText());
    pWrtShell->SttEndDoc(/*bStt=*/false);
    CPPUNIT_ASSERT_EQUAL(u"second para"_ustr, pCursor->GetPointNode().GetTextNode()->GetText());
}

CPPUNIT_TEST_FIXTURE(Test, testBulletCharChangeOnIndent)
{
    // Given an empty document:
    createSwDoc();

    // When adding 2 bullets, A is level 1, B is level 2:
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->BulletOn();
    pWrtShell->Insert(u"A"_ustr);
    pWrtShell->SplitNode();
    // Increase indent: downgrade to level 2.
    pWrtShell->NumUpDown(/*bDown=*/true);
    pWrtShell->Insert(u"B"_ustr);

    // Then make sure the bullet characters are different:
    pWrtShell->Up(/*bSelect=*/false);
    SwCursor* pCursor = pWrtShell->GetCursor();
    sal_UCS4 nBullet1 = 0;
    {
        SwTextNode* pTextNode = pCursor->GetPointNode().GetTextNode();
        SwNumRule* pNumRule = pTextNode->GetNumRule();
        const SwNumFormat& rNumFormat = pNumRule->Get(pTextNode->GetActualListLevel());
        nBullet1 = rNumFormat.GetBulletChar();
    }
    pWrtShell->Down(/*bSelect=*/false);
    sal_UCS4 nBullet2 = 0;
    {
        SwTextNode* pTextNode = pCursor->GetPointNode().GetTextNode();
        SwNumRule* pNumRule = pTextNode->GetNumRule();
        const SwNumFormat& rNumFormat = pNumRule->Get(pTextNode->GetActualListLevel());
        nBullet2 = rNumFormat.GetBulletChar();
    }
    // Without the accompanying fix in place, this test would have failed, while nBullet1 should be
    // • and nBullet2 should be ◦.
    CPPUNIT_ASSERT(nBullet1 != nBullet2);
}

CPPUNIT_TEST_FIXTURE(Test, testRemoveIndent)
{
    // Given a document with an empty, bulleted paragraph at the document end:
    createSwDoc("remove-indent.docx");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->SttEndDoc(/*bStt=*/false);
    // Press backspace once to make it not numbered:
    bool bOnlyBackspaceKey = true;
    pWrtShell->NumOrNoNum(!bOnlyBackspaceKey);

    // When pressing backspace again to try to decrease its indent to change from left margin to
    // first line margin:
    pWrtShell->TryRemoveIndent();

    // Then make sure we actually decrease the indent:
    SwPaM* pCursor = pWrtShell->GetCursor();
    SwTextNode* pTextNode = pCursor->GetPointNode().GetTextNode();
    SwTwips nLeftMargin = pTextNode->GetSwAttrSet().GetTextLeftMargin().GetTextLeft().m_dValue;
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1135
    // - Actual  : 1418
    // i.e. there was no decrease of the left text margin on pressing backspace.
    CPPUNIT_ASSERT_EQUAL(static_cast<SwTwips>(1135), nLeftMargin);
}

CPPUNIT_TEST_FIXTURE(Test, testCutFontworkObject)
{
    // Given a document with a fontwork object named "fontwork1":
    createSwDoc("tdf58511.odt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SwDoc* pDoc = getSwDoc();

    // First, verify that the fontwork object exists
    SwDrawModel* pDrawModel = pDoc->getIDocumentDrawModelAccess().GetDrawModel();
    SdrPage* pPage = pDrawModel->GetPage(0);
    SdrObject* pFontworkObj = nullptr;

    // Search for the fontwork object by name
    for (size_t i = 0; i < pPage->GetObjCount(); ++i)
    {
        SdrObject* pObj = pPage->GetObj(i);
        if (pObj && pObj->GetName() == u"fontwork1")
        {
            // Check if it's actually a fontwork object using the helper function
            if (svx::checkForFontWork(pObj))
            {
                pFontworkObj = pObj;
                break;
            }
        }
    }

    // Make sure the fontwork object was found initially
    CPPUNIT_ASSERT(pFontworkObj != nullptr);

    // Select the fontwork object
    SdrView* pSdrView = pWrtShell->GetDrawView();
    CPPUNIT_ASSERT(pSdrView != nullptr);

    // Clear any existing selection
    pSdrView->UnmarkAll();

    // Mark the fontwork object
    pSdrView->MarkObj(pFontworkObj, pSdrView->GetSdrPageView());

    // Verify the object is selected
    const SdrMarkList& rMarkList = pSdrView->GetMarkedObjectList();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rMarkList.GetMarkCount());
    CPPUNIT_ASSERT_EQUAL(pFontworkObj, rMarkList.GetMark(0)->GetMarkedSdrObj());

    // When cutting the fontwork object - use SwTransferable::Copy with bIsCut = true:
    rtl::Reference<SwTransferable> xTransfer(new SwTransferable(*pWrtShell));
    xTransfer->Cut();

    // Then make sure the fontwork object is deleted from the document:
    pFontworkObj = nullptr;
    for (size_t i = 0; i < pPage->GetObjCount(); ++i)
    {
        SdrObject* pObj = pPage->GetObj(i);
        if (pObj && pObj->GetName() == u"fontwork1")
        {
            if (svx::checkForFontWork(pObj))
            {
                pFontworkObj = pObj;
                break;
            }
        }
    }

    // Without the accompanying fix in place, this test would have failed because
    // the fontwork object was not properly deleted when cut.
    CPPUNIT_ASSERT(pFontworkObj == nullptr);
}
}

CPPUNIT_TEST_FIXTURE(Test, testMultiSelectionTextSelectionCallback)
{
    // Given a document with "ABC" and COKit active:
    comphelper::COKit::setActive(true);
    createSwDoc();
    SwXTextDocument* pTextDocument = getSwTextDoc();
    pTextDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    int nViewId = KitHelper::getView(*pWrtShell->GetSfxViewShell());
    pWrtShell->Insert(u"ABC"_ustr);
    pWrtShell->SttEndDoc(/*bStt=*/true);

    // When having a multi-selection: "A" is selected and also the cursor is after "B":
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/true, 1, /*bBasicCall=*/false);
    // Move past "B" without selecting (ctrl+click equivalent):
    pWrtShell->EnterAddMode();
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);

    // Then the COKit text selection payload should not be empty:
    std::optional<OString> aPayload
        = pWrtShell->getKitPayload(COKitCallbackType::TEXT_SELECTION, nViewId);
    CPPUNIT_ASSERT(aPayload.has_value());
    // Without the fix in place, this test would have failed, only the non-range "after B" selection
    // was part of the payload.
    CPPUNIT_ASSERT(!aPayload->isEmpty());

    // Tear down COKit:
    mxComponent->dispose();
    mxComponent.clear();
    comphelper::COKit::setActive(false);
}

CPPUNIT_TEST_FIXTURE(Test, testSetAsDefaultNumberingListFormat)
{
    // A saved numbered default keeps its per-level type and list format, here
    // upper roman wrapped as "(I)", when the numbered-list toggle runs.
    {
        auto pBatch = comphelper::ConfigurationChanges::create();
        officecfg::Office::Common::BulletsNumbering::DefaultListNumbering::set(
            cpo::uno::Sequence<sal_Int32>{ SVX_NUM_ROMAN_UPPER }, pBatch);
        officecfg::Office::Common::BulletsNumbering::DefaultListFormats::set(
            cpo::uno::Sequence<OUString>{ u"(%1%)"_ustr }, pBatch);
        pBatch->commit();
    }
    comphelper::ScopeGuard aReset([] {
        auto pBatch = comphelper::ConfigurationChanges::create();
        officecfg::Office::Common::BulletsNumbering::DefaultListNumbering::set(
            cpo::uno::Sequence<sal_Int32>{ SVX_NUM_ARABIC }, pBatch);
        officecfg::Office::Common::BulletsNumbering::DefaultListFormats::set(
            cpo::uno::Sequence<OUString>(), pBatch);
        pBatch->commit();
    });

    createSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"A"_ustr);
    dispatchCommand(mxComponent, u".uno:DefaultNumbering"_ustr, {});

    const SwNumRule* pNumRule = pWrtShell->GetCursor()->GetPointNode().GetTextNode()->GetNumRule();
    CPPUNIT_ASSERT(pNumRule);
    const SwNumFormat& rFormat = pNumRule->Get(0);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(SVX_NUM_ROMAN_UPPER),
                         static_cast<sal_uInt16>(rFormat.GetNumberingType()));
    CPPUNIT_ASSERT(rFormat.HasListFormat());
    CPPUNIT_ASSERT_EQUAL(u"(%1%)"_ustr, rFormat.GetListFormat());
}

CPPUNIT_TEST_FIXTURE(Test, testSetAsDefaultMixedOutline)
{
    // A saved mixed outline default (level 1 numbered as "1.", level 2 a
    // bullet) is rebuilt by the "Select Outline Format" button.
    {
        auto pBatch = comphelper::ConfigurationChanges::create();
        officecfg::Office::Common::BulletsNumbering::DefaultOutlineNumbering::set(
            cpo::uno::Sequence<sal_Int32>{ SVX_NUM_ARABIC, SVX_NUM_NUMBER_NONE }, pBatch);
        officecfg::Office::Common::BulletsNumbering::DefaultOutlineBullets::set(
            cpo::uno::Sequence<OUString>{ u"•"_ustr, u"▪"_ustr }, pBatch);
        officecfg::Office::Common::BulletsNumbering::DefaultOutlineBulletsFonts::set(
            cpo::uno::Sequence<OUString>{ u"OpenSymbol"_ustr, u"OpenSymbol"_ustr }, pBatch);
        officecfg::Office::Common::BulletsNumbering::DefaultOutlineListFormats::set(
            cpo::uno::Sequence<OUString>{ u"%1%."_ustr, u""_ustr }, pBatch);
        pBatch->commit();
    }
    comphelper::ScopeGuard aReset([] {
        auto pBatch = comphelper::ConfigurationChanges::create();
        officecfg::Office::Common::BulletsNumbering::DefaultOutlineNumbering::set(
            cpo::uno::Sequence<sal_Int32>(), pBatch);
        pBatch->commit();
    });

    createSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"A"_ustr);
    dispatchCommand(mxComponent, u".uno:SetOutline"_ustr, {});

    const SwNumRule* pNumRule = pWrtShell->GetCursor()->GetPointNode().GetTextNode()->GetNumRule();
    CPPUNIT_ASSERT(pNumRule);
    // Level 1 keeps the numbered type and its "1." format.
    const SwNumFormat& rLevel0 = pNumRule->Get(0);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(SVX_NUM_ARABIC),
                         static_cast<sal_uInt16>(rLevel0.GetNumberingType()));
    CPPUNIT_ASSERT(rLevel0.HasListFormat());
    CPPUNIT_ASSERT_EQUAL(u"%1%."_ustr, rLevel0.GetListFormat());
    // Level 2 is the saved bullet.
    const SwNumFormat& rLevel1 = pNumRule->Get(1);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(SVX_NUM_CHAR_SPECIAL),
                         static_cast<sal_uInt16>(rLevel1.GetNumberingType()));
    CPPUNIT_ASSERT_EQUAL(sal_UCS4(0x25AA), rLevel1.GetBulletChar());
}

CPPUNIT_TEST_FIXTURE(Test, testOutlineToggleOff)
{
    // A second click on "Select Outline Format" removes the mixed outline.
    {
        auto pBatch = comphelper::ConfigurationChanges::create();
        officecfg::Office::Common::BulletsNumbering::DefaultOutlineNumbering::set(
            cpo::uno::Sequence<sal_Int32>{ SVX_NUM_ARABIC, SVX_NUM_NUMBER_NONE }, pBatch);
        officecfg::Office::Common::BulletsNumbering::DefaultOutlineBullets::set(
            cpo::uno::Sequence<OUString>{ u"•"_ustr, u"▪"_ustr }, pBatch);
        officecfg::Office::Common::BulletsNumbering::DefaultOutlineBulletsFonts::set(
            cpo::uno::Sequence<OUString>{ u"OpenSymbol"_ustr, u"OpenSymbol"_ustr }, pBatch);
        officecfg::Office::Common::BulletsNumbering::DefaultOutlineListFormats::set(
            cpo::uno::Sequence<OUString>{ u"%1%."_ustr, u""_ustr }, pBatch);
        pBatch->commit();
    }
    comphelper::ScopeGuard aReset([] {
        auto pBatch = comphelper::ConfigurationChanges::create();
        officecfg::Office::Common::BulletsNumbering::DefaultOutlineNumbering::set(
            cpo::uno::Sequence<sal_Int32>(), pBatch);
        pBatch->commit();
    });

    createSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"A"_ustr);

    // First click applies the mixed outline.
    dispatchCommand(mxComponent, u".uno:SetOutline"_ustr, {});
    CPPUNIT_ASSERT(pWrtShell->GetCursor()->GetPointNode().GetTextNode()->GetNumRule());

    // Second click removes it, so the paragraph is no longer in a list.
    dispatchCommand(mxComponent, u".uno:SetOutline"_ustr, {});
    CPPUNIT_ASSERT(!pWrtShell->GetCursor()->GetPointNode().GetTextNode()->GetNumRule());
}

CPPUNIT_TEST_FIXTURE(Test, testSeveralShapesGetIndividualHandles)
{
    // Selecting several drawing objects shows the handles of each one, the way Toggle Point Edit
    // Mode does, and the command still toggles that back and forth.
    createSwDoc();

    auto xFactory(mxComponent.queryThrow<lang::XMultiServiceFactory>());
    auto xDrawPage(mxComponent.queryThrow<drawing::XDrawPageSupplier>()->getDrawPage());
    std::vector<SdrObject*> aShapes;
    for (sal_Int32 nShape = 0; nShape < 3; ++nShape)
    {
        auto xShape(xFactory->createInstance(u"com.sun.star.drawing.RectangleShape"_ustr)
                        .queryThrow<drawing::XShape>());
        xDrawPage->add(xShape);
        xShape->setPosition(awt::Point(1000 + nShape * 3000, 1000));
        xShape->setSize(awt::Size(2000, 2000));
        SdrObject* pObject = SdrObject::getSdrObjectFromXShape(xShape);
        CPPUNIT_ASSERT(pObject);
        aShapes.push_back(pObject);
    }

    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SwView& rView = pWrtShell->GetView();
    SdrView* pDrawView = pWrtShell->GetDrawView();
    CPPUNIT_ASSERT(pDrawView);

    // Toggle Point Edit Mode is handled by the drawing object shell. StopShellTimer brings that
    // shell up at once instead of waiting for the timer the selection started.
    auto togglePointEditMode = [&rView] {
        rView.StopShellTimer();
        rView.GetViewFrame().GetDispatcher()->Execute(SID_BEZIER_EDIT, SfxCallMode::SYNCHRON);
        Scheduler::ProcessEventsToIdle();
    };

    // One selected object keeps the single surrounding frame.
    pWrtShell->SelectObj(Point(), 0, aShapes[0]);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pDrawView->IsFrameDragSingles());
    CPPUNIT_ASSERT(rView.IsDrawSelMode());

    // A second selected object brings up the handles of both.
    pWrtShell->SelectObj(Point(), SW_ADD_SELECT, aShapes[1]);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!pDrawView->IsFrameDragSingles());
    // The view keeps its own copy of the mode, so the command shows the right state.
    CPPUNIT_ASSERT(!rView.IsDrawSelMode());

    // The command turns the individual handles off and on again.
    togglePointEditMode();
    CPPUNIT_ASSERT(pDrawView->IsFrameDragSingles());
    togglePointEditMode();
    CPPUNIT_ASSERT(!pDrawView->IsFrameDragSingles());

    // Turning them off and then selecting one more object keeps them off, so the choice the user
    // made holds while the same objects stay selected.
    togglePointEditMode();
    CPPUNIT_ASSERT(pDrawView->IsFrameDragSingles());
    pWrtShell->SelectObj(Point(), SW_ADD_SELECT, aShapes[2]);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pDrawView->IsFrameDragSingles());

    // Falling back to one selected object restores the single frame and arms the default again.
    pWrtShell->SelectObj(Point(), 0, aShapes[0]);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pDrawView->IsFrameDragSingles());
    CPPUNIT_ASSERT(rView.IsDrawSelMode());
    pWrtShell->SelectObj(Point(), SW_ADD_SELECT, aShapes[1]);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!pDrawView->IsFrameDragSingles());
    CPPUNIT_ASSERT(!rView.IsDrawSelMode());
}

namespace
{
/// Puts two differently sized rectangles into the document, anchored to the paragraph.
std::vector<SdrObject*> lcl_addTwoShapes(const uno::Reference<lang::XComponent>& xComponent)
{
    auto xFactory(xComponent.queryThrow<lang::XMultiServiceFactory>());
    auto xDrawPage(xComponent.queryThrow<drawing::XDrawPageSupplier>()->getDrawPage());
    const awt::Size aSizes[] = { awt::Size(4000, 2000), awt::Size(2000, 4000) };
    std::vector<SdrObject*> aShapes;
    for (size_t nShape = 0; nShape < std::size(aSizes); ++nShape)
    {
        auto xShape(xFactory->createInstance(u"com.sun.star.drawing.RectangleShape"_ustr)
                        .queryThrow<drawing::XShape>());
        xDrawPage->add(xShape);
        // A shape anchored as character makes Writer protect the whole selection against
        // resizing, so anchor these the way the drawing toolbar does.
        xShape.queryThrow<beans::XPropertySet>()->setPropertyValue(
            u"AnchorType"_ustr, uno::Any(text::TextContentAnchorType_AT_PARAGRAPH));
        xShape->setPosition(awt::Point(1000 + nShape * 6000, 1000));
        xShape->setSize(aSizes[nShape]);
        SdrObject* pObject = SdrObject::getSdrObjectFromXShape(xShape);
        CPPUNIT_ASSERT(pObject);
        aShapes.push_back(pObject);
    }
    return aShapes;
}

/// Drags the given handle of the first shape by the given distance, with both shapes selected.
void lcl_dragHandleOfFirstShape(SwWrtShell* pWrtShell, const std::vector<SdrObject*>& rShapes,
                                SdrHdlKind eKind, const Point& rDistance)
{
    pWrtShell->SelectObj(Point(), 0, rShapes[0]);
    pWrtShell->SelectObj(Point(), SW_ADD_SELECT, rShapes[1]);
    Scheduler::ProcessEventsToIdle();

    SdrView* pDrawView = pWrtShell->GetDrawView();
    SdrHdl* pDragHandle = nullptr;
    const SdrHdlList& rHandles = pDrawView->GetHdlList();
    for (size_t i = 0; i < rHandles.GetHdlCount(); ++i)
    {
        if (rHandles.GetHdl(i)->GetKind() == eKind && rHandles.GetHdl(i)->GetObj() == rShapes[0])
            pDragHandle = rHandles.GetHdl(i);
    }
    CPPUNIT_ASSERT_MESSAGE("the first shape has no handle of that kind", pDragHandle);

    const Point aStart = pDragHandle->GetPos();
    CPPUNIT_ASSERT(pDrawView->BegDragObj(aStart, nullptr, pDragHandle, 0));
    pDrawView->MovDragObj(aStart + rDistance);
    pDrawView->EndDragObj();
    Scheduler::ProcessEventsToIdle();
}
}

CPPUNIT_TEST_FIXTURE(Test, testOneResizeHandleResizesEverySelectedShape)
{
    // Dragging the resize handle of one selected shape grows every selected shape by the same
    // factor, each around its own opposite corner, and a single undo puts them all back.
    createSwDoc();
    std::vector<SdrObject*> aShapes = lcl_addTwoShapes(mxComponent);
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    // Snapping would round the drag, and these assertions are about the exact geometry.
    pWrtShell->GetDrawView()->SetSnapEnabled(false);

    const tools::Rectangle aWide(aShapes[0]->GetSnapRect());
    const tools::Rectangle aTall(aShapes[1]->GetSnapRect());
    lcl_dragHandleOfFirstShape(pWrtShell, aShapes, SdrHdlKind::LowerRight, Point(1000, 500));

    // The dragged corner ends up where the pointer left it, and the opposite corner stays.
    const tools::Rectangle aNewWide(aShapes[0]->GetSnapRect());
    CPPUNIT_ASSERT_POINT_EQUAL_WITH_TOLERANCE(aWide.TopLeft(), aNewWide.TopLeft(), 1);
    CPPUNIT_ASSERT_POINT_EQUAL_WITH_TOLERANCE(aWide.BottomRight() + Point(1000, 500),
                                              aNewWide.BottomRight(), 1);

    // The other shape grows by that same factor around its own top left corner, which is what
    // makes this different from moving both corners by the same distance.
    const double fHorizontal = double(aNewWide.GetWidth()) / aWide.GetWidth();
    const double fVertical = double(aNewWide.GetHeight()) / aWide.GetHeight();
    const tools::Rectangle aNewTall(aShapes[1]->GetSnapRect());
    CPPUNIT_ASSERT_POINT_EQUAL_WITH_TOLERANCE(aTall.TopLeft(), aNewTall.TopLeft(), 1);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(aTall.GetWidth() * fHorizontal, aNewTall.GetWidth(), 2.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(aTall.GetHeight() * fVertical, aNewTall.GetHeight(), 2.0);

    // One undo brings both shapes back.
    pWrtShell->Do(SwWrtShell::UNDO, 1, 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_RECTANGLE_EQUAL_WITH_TOLERANCE(aWide, aShapes[0]->GetSnapRect(), 1);
    CPPUNIT_ASSERT_RECTANGLE_EQUAL_WITH_TOLERANCE(aTall, aShapes[1]->GetSnapRect(), 1);
}

CPPUNIT_TEST_FIXTURE(Test, testOneRotateHandleTurnsEverySelectedShape)
{
    // Dragging the rotate handle of one selected shape turns every selected shape by the same
    // angle, each around its own centre, and a single undo puts them all back.
    createSwDoc();
    std::vector<SdrObject*> aShapes = lcl_addTwoShapes(mxComponent);
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetDrawView()->SetSnapEnabled(false);

    const tools::Rectangle aWide(aShapes[0]->GetSnapRect());
    const tools::Rectangle aTall(aShapes[1]->GetSnapRect());
    lcl_dragHandleOfFirstShape(pWrtShell, aShapes, SdrHdlKind::Rotate, Point(1000, 1000));

    // Both shapes end up turned by the same angle, and neither is left unturned.
    const Degree100 nWideAngle = aShapes[0]->GetRotateAngle();
    CPPUNIT_ASSERT(nWideAngle.get() != 0);
    CPPUNIT_ASSERT_EQUAL(nWideAngle.get(), aShapes[1]->GetRotateAngle().get());

    // Each shape turned around its own centre, so no shape travelled across the page.
    CPPUNIT_ASSERT_POINT_EQUAL_WITH_TOLERANCE(aWide.Center(), aShapes[0]->GetSnapRect().Center(),
                                              2);
    CPPUNIT_ASSERT_POINT_EQUAL_WITH_TOLERANCE(aTall.Center(), aShapes[1]->GetSnapRect().Center(),
                                              2);

    // One undo brings both shapes back.
    pWrtShell->Do(SwWrtShell::UNDO, 1, 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), aShapes[0]->GetRotateAngle().get());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), aShapes[1]->GetRotateAngle().get());
    CPPUNIT_ASSERT_RECTANGLE_EQUAL_WITH_TOLERANCE(aWide, aShapes[0]->GetSnapRect(), 1);
    CPPUNIT_ASSERT_RECTANGLE_EQUAL_WITH_TOLERANCE(aTall, aShapes[1]->GetSnapRect(), 1);
}

CPPUNIT_TEST_FIXTURE(Test, testTogglePointEditModeReportsTheDrawingViewState)
{
    // Toggle Point Edit Mode shows the mode the drawing view is in, also for a line, which
    // draws its point handles whatever the mode says. One press then changes the mode.
    createSwDoc();
    std::vector<SdrObject*> aShapes = lcl_addTwoShapes(mxComponent);

    auto xFactory(mxComponent.queryThrow<lang::XMultiServiceFactory>());
    auto xDrawPage(mxComponent.queryThrow<drawing::XDrawPageSupplier>()->getDrawPage());
    auto xLine(xFactory->createInstance(u"com.sun.star.drawing.LineShape"_ustr)
                   .queryThrow<drawing::XShape>());
    xDrawPage->add(xLine);
    xLine.queryThrow<beans::XPropertySet>()->setPropertyValue(
        u"AnchorType"_ustr, uno::Any(text::TextContentAnchorType_AT_PARAGRAPH));
    xLine->setPosition(awt::Point(1000, 6000));
    xLine->setSize(awt::Size(3000, 0));
    SdrObject* pLine = SdrObject::getSdrObjectFromXShape(xLine);
    CPPUNIT_ASSERT(pLine);

    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SwView& rView = pWrtShell->GetView();
    SdrView* pDrawView = pWrtShell->GetDrawView();
    CPPUNIT_ASSERT(pDrawView);

    // Two selected shapes turn Point Edit Mode on.
    pWrtShell->SelectObj(Point(), 0, aShapes[0]);
    pWrtShell->SelectObj(Point(), SW_ADD_SELECT, aShapes[1]);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!pDrawView->IsFrameDragSingles());
    CPPUNIT_ASSERT(!rView.IsDrawSelMode());

    // Selecting the line alone turns Point Edit Mode off, and the view says the same.
    pWrtShell->SelectObj(Point(), 0, pLine);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pDrawView->IsFrameDragSingles());
    CPPUNIT_ASSERT_EQUAL(pDrawView->IsFrameDragSingles(), rView.IsDrawSelMode());

    // The first press of the command turns Point Edit Mode back on.
    rView.StopShellTimer();
    rView.GetViewFrame().GetDispatcher()->Execute(SID_BEZIER_EDIT, SfxCallMode::SYNCHRON);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!pDrawView->IsFrameDragSingles());
    CPPUNIT_ASSERT_EQUAL(pDrawView->IsFrameDragSingles(), rView.IsDrawSelMode());
}

CPPUNIT_TEST_FIXTURE(Test, testSecurityLabelMarkingKeepsHeaderAndFooter)
{
    // A header and footer that hold a security label marking stay on, on the first page too,
    // with the same content sharing, whichever way the user tries to change that:
    createDocumentWithMarking();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    const SwPageDesc aOld(pWrtShell->GetPageDesc(0));

    // The menu and the header bar:
    pWrtShell->ChangeHeaderOrFooter(UIName(), /*bHeader=*/true, /*bOn=*/false,
                                    /*bShowWarning=*/false);
    pWrtShell->ChangeHeaderOrFooter(UIName(), /*bHeader=*/false, /*bOn=*/false,
                                    /*bShowWarning=*/false);

    // A changed page style, as the sidebar and the page style dialog apply theirs:
    auto changePageStyle = [pWrtShell](auto aChange) {
        SwPageDesc aDesc(pWrtShell->GetPageDesc(0));
        aChange(aDesc);
        pWrtShell->ChgPageDesc(0, aDesc);
    };
    changePageStyle([](SwPageDesc& rDesc) {
        rDesc.GetMaster().SetFormatAttr(SwFormatHeader(false));
        rDesc.GetMaster().SetFormatAttr(SwFormatFooter(false));
    });
    changePageStyle([](SwPageDesc& rDesc) {
        rDesc.ChgWithoutFirstHeader(true);
        rDesc.ChgWithoutFirstFooter(true);
    });
    changePageStyle([](SwPageDesc& rDesc) {
        rDesc.ChgHeaderShare(!rDesc.IsHeaderShared());
        rDesc.ChgFooterShare(!rDesc.IsFooterShared());
    });
    changePageStyle([](SwPageDesc& rDesc) { rDesc.ChgFirstShare(!rDesc.IsFirstShared()); });

    const SwPageDesc& rKept = pWrtShell->GetPageDesc(0);
    CPPUNIT_ASSERT(rKept.GetMaster().GetHeader().IsActive());
    CPPUNIT_ASSERT(rKept.GetMaster().GetFooter().IsActive());
    CPPUNIT_ASSERT(!rKept.IsWithoutFirstHeader());
    CPPUNIT_ASSERT(!rKept.IsWithoutFirstFooter());
    CPPUNIT_ASSERT_EQUAL(aOld.IsHeaderShared(), rKept.IsHeaderShared());
    CPPUNIT_ASSERT_EQUAL(aOld.IsFooterShared(), rKept.IsFooterShared());
    CPPUNIT_ASSERT_EQUAL(aOld.IsFirstShared(), rKept.IsFirstShared());
    CPPUNIT_ASSERT_EQUAL(u"SEcret"_ustr, getHeaderString());
    CPPUNIT_ASSERT(sw::seclabel::hasLockedMarking(*getSwDoc(), rKept, /*bHeader=*/true));
}

CPPUNIT_TEST_FIXTURE(Test, testHeaderAndFooterWithoutMarkingCanBeSwitchedOff)
{
    // A header and footer that hold only the user's text can be switched off from the menu and
    // through a changed page style:
    createSwDoc();
    uno::Reference<beans::XPropertySet> xPageStyle(
        getStyles(u"PageStyles"_ustr)->getByName(u"Standard"_ustr), uno::UNO_QUERY);
    for (const OUString& rArea : { u"Header"_ustr, u"Footer"_ustr })
    {
        xPageStyle->setPropertyValue(rArea + "IsOn", cpo::uno::Any(true));
        uno::Reference<text::XText> xText(xPageStyle->getPropertyValue(rArea + "Text"),
                                          uno::UNO_QUERY);
        xText->setString(u"Mine"_ustr);
    }
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->ChangeHeaderOrFooter(UIName(), /*bHeader=*/true, /*bOn=*/false,
                                    /*bShowWarning=*/false);
    SwPageDesc aDesc(pWrtShell->GetPageDesc(0));
    aDesc.GetMaster().SetFormatAttr(SwFormatFooter(false));
    pWrtShell->ChgPageDesc(0, aDesc);
    CPPUNIT_ASSERT(!getProperty<bool>(xPageStyle, u"HeaderIsOn"_ustr));
    CPPUNIT_ASSERT(!getProperty<bool>(xPageStyle, u"FooterIsOn"_ustr));
}

CPPUNIT_TEST_FIXTURE(Test, testSecurityLabelMarkingRefusesTyping)
{
    // Given a header with a security label marking:
    createDocumentWithMarking();

    // When typing inside the marking, and Backspace and Delete at its edges:
    setHeaderCursor(3);
    emulateTyping(u"x");
    setHeaderCursor(8);
    pressKey(0, KEY_BACKSPACE);
    setHeaderCursor(0);
    pressKey(0, KEY_DELETE);

    // Then the marking is unchanged:
    CPPUNIT_ASSERT_EQUAL(u"SEcret"_ustr, getHeaderString());

    // And typing just before and just after the marking adds the user's text:
    setHeaderCursor(8);
    emulateTyping(u"b");
    setHeaderCursor(0);
    emulateTyping(u"a");
    CPPUNIT_ASSERT_EQUAL(u"aSEcretb"_ustr, getHeaderString());
}

CPPUNIT_TEST_FIXTURE(Test, testSecurityLabelMarkingRefusesTrackedDeletion)
{
    // Given a header with a security label marking, and change tracking on:
    createDocumentWithMarking();
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, {});
    SwDoc* pDoc = getSwDoc();
    CPPUNIT_ASSERT(pDoc->getIDocumentRedlineAccess().IsRedlineOn());

    // When deleting the whole marking paragraph:
    setHeaderCursor(8, 0);
    pressKey(0, KEY_DELETE);

    // Then the marking is unchanged and no deletion is recorded:
    CPPUNIT_ASSERT_EQUAL(u"SEcret"_ustr, getHeaderString());
    CPPUNIT_ASSERT_EQUAL(SwRedlineTable::size_type(0),
                         pDoc->getIDocumentRedlineAccess().GetRedlineTable().size());
}

CPPUNIT_TEST_FIXTURE(Test, testSecurityLabelMarkingIsNoTrackedChange)
{
    // With change tracking on, applying, changing and removing a label records no change, so
    // rejecting changes cannot take a marking away:
    createSwDoc();
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, {});
    SwDoc* pDoc = getSwDoc();
    CPPUNIT_ASSERT(pDoc->getIDocumentRedlineAccess().IsRedlineOn());
    uno::Reference<frame::XModel> xModel(mxComponent, uno::UNO_QUERY);
    sw::seclabel::applyMarking(xModel, u"SEcret"_ustr, 0xC00000, u"Standard"_ustr);
    sw::seclabel::applyMarking(xModel, u"Other"_ustr, 0xC00000, u"Standard"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"Other"_ustr, getHeaderString());
    sw::seclabel::removeLabel(xModel, u"Standard"_ustr);
    CPPUNIT_ASSERT_EQUAL(OUString(), getHeaderString());
    CPPUNIT_ASSERT_EQUAL(SwRedlineTable::size_type(0),
                         pDoc->getIDocumentRedlineAccess().GetRedlineTable().size());
    CPPUNIT_ASSERT(pDoc->getIDocumentRedlineAccess().IsRedlineOn());
}

CPPUNIT_TEST_FIXTURE(Test, testSecurityLabelMarkingRefusesCutAndPaste)
{
    // Given a header with a security label marking:
    createDocumentWithMarking();

    // When cutting the marking text:
    setHeaderCursor(7, 1);
    dispatchCommand(mxComponent, u".uno:Cut"_ustr, {});

    // And pasting the copied body text into the marking:
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->EndPara(/*bSelect=*/true);
    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});
    setHeaderCursor(4);
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});

    // Then the marking is unchanged:
    CPPUNIT_ASSERT_EQUAL(u"SEcret"_ustr, getHeaderString());
}

CPPUNIT_TEST_FIXTURE(Test, testSecurityLabelMarkingRefusesReplaceAll)
{
    // "SEcret" is in the body text and is the header marking:
    createDocumentWithMarking();
    auto replaceAll = [this] {
        dispatchCommand(mxComponent, u".uno:ExecuteSearch"_ustr,
                        { comphelper::makePropertyValue(u"SearchItem.SearchString"_ustr,
                                                        u"SEcret"_ustr),
                          comphelper::makePropertyValue(u"SearchItem.ReplaceString"_ustr,
                                                        u"public"_ustr),
                          comphelper::makePropertyValue(
                              u"SearchItem.Command"_ustr,
                              static_cast<sal_Int16>(SvxSearchCmd::REPLACE_ALL)) });
    };

    // Replace All changes the body text and not the marking:
    replaceAll();
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"public body"_ustr, xTextDocument->getText()->getString());
    CPPUNIT_ASSERT_EQUAL(u"SEcret"_ustr, getHeaderString());

    // When only the marking matches, Replace All does not take the document as modified:
    getSwDoc()->getIDocumentState().ResetModified();
    replaceAll();
    CPPUNIT_ASSERT_EQUAL(u"SEcret"_ustr, getHeaderString());
    CPPUNIT_ASSERT(!getSwDoc()->getIDocumentState().IsModified());
}

CPPUNIT_TEST_FIXTURE(Test, testSecurityLabelMarkingRefusesAutoCorrect)
{
    // Given a header marking "SEcret", which the two initial capitals correction would change to
    // "Secret":
    SvxAutoCorrect* pAutoCorrect = SvxAutoCorrCfg::Get().GetAutoCorrect();
    const bool bCapitalStartWord = pAutoCorrect->IsAutoCorrFlag(ACFlags::CapitalStartWord);
    pAutoCorrect->SetAutoCorrFlag(ACFlags::CapitalStartWord, true);
    comphelper::ScopeGuard aGuard([pAutoCorrect, bCapitalStartWord] {
        pAutoCorrect->SetAutoCorrFlag(ACFlags::CapitalStartWord, bCapitalStartWord);
    });
    createDocumentWithMarking();

    // When typing a space just after the marking:
    setHeaderCursor(8);
    emulateTyping(u" ");

    // Then the marking is unchanged:
    CPPUNIT_ASSERT_EQUAL(u"SEcret "_ustr, getHeaderString());

    // While the same correction applies to the body text:
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->SttEndDoc(/*bStt=*/false);
    emulateTyping(u" SEcret ");
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"SEcret body Secret "_ustr, xTextDocument->getText()->getString());
}

CPPUNIT_TEST_FIXTURE(Test, testSecurityLabelMarkingRefusesCharacterFormatting)
{
    // Given a header with a security label marking:
    createDocumentWithMarking();

    // When making the marking text italic and giving it another character style:
    setHeaderCursor(7, 1);
    dispatchCommand(mxComponent, u".uno:Italic"_ustr, {});
    dispatchCommand(mxComponent, u".uno:StyleApply"_ustr,
                    { comphelper::makePropertyValue(u"Style"_ustr, u"Emphasis"_ustr),
                      comphelper::makePropertyValue(u"FamilyName"_ustr,
                                                    u"CharacterStyles"_ustr) });

    // Then its formatting is unchanged:
    uno::Reference<beans::XPropertySet> xPortion = getMarkingTextPortion();
    CPPUNIT_ASSERT_EQUAL(awt::FontSlant_NONE,
                         getProperty<awt::FontSlant>(xPortion, u"CharPosture"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"Security Label"_ustr,
                         getProperty<OUString>(xPortion, u"CharStyleName"_ustr));
}

CPPUNIT_TEST_FIXTURE(Test, testSecurityLabelMarkingAllowsParagraphFormatting)
{
    // Given a header with a centred security label marking:
    createDocumentWithMarking();

    // When aligning the marking paragraph left, with the cursor just after the marking:
    setHeaderCursor(8);
    dispatchCommand(mxComponent, u".uno:LeftPara"_ustr, {});

    // Then the paragraph is aligned left:
    CPPUNIT_ASSERT_EQUAL(
        style::ParagraphAdjust_LEFT,
        static_cast<style::ParagraphAdjust>(
            getProperty<sal_Int16>(getMarkingTextPortion(), u"ParaAdjust"_ustr)));
}

CPPUNIT_TEST_FIXTURE(Test, testSecurityLabelUndoKeepsEarlierEdits)
{
    // Given a document without a header or a footer, where a word was typed:
    createSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"typed"_ustr);
    uno::Reference<beans::XPropertySet> xPageStyle(
        getStyles(u"PageStyles"_ustr)->getByName(u"Standard"_ustr), uno::UNO_QUERY);
    CPPUNIT_ASSERT(!getProperty<bool>(xPageStyle, u"HeaderIsOn"_ustr));

    // When a label with a watermark is applied in one undo step:
    uno::Reference<frame::XModel> xModel(mxComponent, uno::UNO_QUERY);
    pWrtShell->StartUndo(SwUndoId::SECURITY_LABEL);
    sw::seclabel::applyMarking(xModel, u"SEcret"_ustr, 0xC00000, u"Standard"_ustr);
    SfxWatermarkItem aWatermark;
    aWatermark.SetText(u"SEcret"_ustr);
    pWrtShell->SetWatermark(aWatermark);
    pWrtShell->EndUndo(SwUndoId::SECURITY_LABEL);
    CPPUNIT_ASSERT(getProperty<bool>(xPageStyle, u"HeaderIsOn"_ustr));
    CPPUNIT_ASSERT(getProperty<bool>(xPageStyle, u"FooterIsOn"_ustr));
    CPPUNIT_ASSERT(getShapes() > 0);

    // Then one undo puts the document back as it was before the label:
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    // Without the fix, the label deleted the undo history, so the header stayed on.
    CPPUNIT_ASSERT(!getProperty<bool>(xPageStyle, u"HeaderIsOn"_ustr));
    CPPUNIT_ASSERT(!getProperty<bool>(xPageStyle, u"FooterIsOn"_ustr));
    CPPUNIT_ASSERT_EQUAL(0, getShapes());
    CPPUNIT_ASSERT_EQUAL(u"typed"_ustr, getParagraph(1)->getString());

    // And the typing made before the label can still be undone:
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(OUString(), getParagraph(1)->getString());
}

CPPUNIT_TEST_FIXTURE(Test, testSecurityLabelUndoOfUnsharedHeader)
{
    // Given a page style whose header and footer are off, and whose left, right and first pages
    // do not share them, in a document where a word was typed:
    createSwDoc();
    SwDoc* pDoc = getSwDoc();
    {
        ::sw::UndoGuard const aUndoGuard(pDoc->GetIDocumentUndoRedo());
        SwPageDesc aDesc(pDoc->GetPageDesc(0));
        aDesc.ChgHeaderShare(false);
        aDesc.ChgFooterShare(false);
        aDesc.ChgFirstShare(false);
        pDoc->ChgPageDesc(0, aDesc);
    }
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"typed"_ustr);

    // When a label is applied in one undo step:
    uno::Reference<frame::XModel> xModel(mxComponent, uno::UNO_QUERY);
    pWrtShell->StartUndo(SwUndoId::SECURITY_LABEL);
    sw::seclabel::applyMarking(xModel, u"SEcret"_ustr, 0xC00000, u"Standard"_ustr);
    pWrtShell->EndUndo(SwUndoId::SECURITY_LABEL);
    uno::Reference<beans::XPropertySet> xPageStyle(
        getStyles(u"PageStyles"_ustr)->getByName(u"Standard"_ustr), uno::UNO_QUERY);
    CPPUNIT_ASSERT(getProperty<bool>(xPageStyle, u"HeaderIsOn"_ustr));
    const bool bHeaderShared = getProperty<bool>(xPageStyle, u"HeaderIsShared"_ustr);
    const bool bFirstShared = getProperty<bool>(xPageStyle, u"FirstIsShared"_ustr);

    // Then undo switches the header and footer off again:
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT(!getProperty<bool>(xPageStyle, u"HeaderIsOn"_ustr));
    CPPUNIT_ASSERT(!getProperty<bool>(xPageStyle, u"FooterIsOn"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"typed"_ustr, getParagraph(1)->getString());

    // And the typing can still be undone, so no header nodes were left behind:
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL_MESSAGE(OString("header shared: " + OString::boolean(bHeaderShared)
                                         + ", first shared: " + OString::boolean(bFirstShared))
                                     .getStr(),
                                 OUString(), getParagraph(1)->getString());
}

CPPUNIT_TEST_FIXTURE(Test, testSecurityLabelRedoWithHeaderAndFooter)
{
    // Given a document that has a header and a footer:
    createSwDoc();
    uno::Reference<beans::XPropertySet> xPageStyle(
        getStyles(u"PageStyles"_ustr)->getByName(u"Standard"_ustr), uno::UNO_QUERY);
    xPageStyle->setPropertyValue(u"HeaderIsOn"_ustr, cpo::uno::Any(true));
    xPageStyle->setPropertyValue(u"FooterIsOn"_ustr, cpo::uno::Any(true));

    // When a label is applied in one undo step, and undone:
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    uno::Reference<frame::XModel> xModel(mxComponent, uno::UNO_QUERY);
    pWrtShell->StartUndo(SwUndoId::SECURITY_LABEL);
    sw::seclabel::applyMarking(xModel, u"SEcret"_ustr, 0xC00000, u"Standard"_ustr);
    pWrtShell->EndUndo(SwUndoId::SECURITY_LABEL);
    CPPUNIT_ASSERT_EQUAL(u"SEcret"_ustr, getHeaderString());
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(OUString(), getHeaderString());
    CPPUNIT_ASSERT(getProperty<bool>(xPageStyle, u"HeaderIsOn"_ustr));

    // Then redo puts the marking back:
    dispatchCommand(mxComponent, u".uno:Redo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(u"SEcret"_ustr, getHeaderString());
}

namespace
{
/// A label target for Writer that marks the header and footer of the default page style, and
/// opens the undo step of a security label.
class LabelTarget : public svx::seclabel::SecurityLabelTarget
{
public:
    LabelTarget(SwWrtShell& rShell, uno::Reference<frame::XModel> xModel)
        : m_rShell(rShell)
        , m_xModel(std::move(xModel))
    {
    }
    uno::Reference<frame::XModel> getModel() const override { return m_xModel; }
    void applyMarking(const svx::seclabel::LabelPlacement& rPlacement) override
    {
        sw::seclabel::applyMarking(m_xModel, rPlacement.aMarking, 0xC00000, u"Standard"_ustr);
    }
    void clearMarkings() override { sw::seclabel::removeLabel(m_xModel, u"Standard"_ustr); }
    void notify(const svx::seclabel::LabelChange&) override {}
    bool beginUndoStep() override
    {
        m_rShell.StartUndo(SwUndoId::SECURITY_LABEL);
        return true;
    }
    void endUndoStep() override { m_rShell.EndUndo(SwUndoId::SECURITY_LABEL); }

private:
    SwWrtShell& m_rShell;
    uno::Reference<frame::XModel> m_xModel;
};

/// Applies the label rClassification, with the marking rClassification and the countries
/// rReleasableTo, as the dialog does.
void applyLabel(LabelTarget& rTarget, const OUString& rClassification,
                const std::vector<OUString>& rReleasableTo = {})
{
    svx::seclabel::StanagLabel aLabel;
    aLabel.aPolicyName = u"Test Policy"_ustr;
    aLabel.aPolicyId = u"urn:oid:1.2.3.6"_ustr;
    aLabel.aClassification = rClassification;
    aLabel.aCreationDateTime = u"2026-12-12T10:00:00Z"_ustr;
    aLabel.aReviewDateTime = u"2027-12-12T10:00:00Z"_ustr;
    aLabel.aMarking = rClassification;
    if (!rReleasableTo.empty())
    {
        svx::seclabel::StanagCategory aCategory;
        aCategory.aTagName = u"Releasable To"_ustr;
        aCategory.aType = u"PERMISSIVE"_ustr;
        aCategory.aValues = rReleasableTo;
        aLabel.aCategories.push_back(aCategory);
    }
    const uno::Reference<frame::XModel> xModel = rTarget.getModel();
    svx::seclabel::editInUndoStep(rTarget, xModel, [&] {
        svx::seclabel::storeLabelPart(
            xModel, aLabel.toBindingXml(),
            svx::seclabel::buildItemProps(u"{B6E4D8A1-1A35-4F0E-9B7A-71F4C0F5E0D3}"_ustr,
                                         svx::seclabel::STANAG_BINDING_SCHEMA));
        svx::seclabel::LabelPlacement aPlacement;
        aPlacement.aMarking = rClassification;
        rTarget.applyMarking(aPlacement);
    });
}

/// The countries of the Releasable To category of the label of xModel, space-joined.
OUString releasableTo(const uno::Reference<frame::XModel>& xModel)
{
    OUString aCountries;
    for (const auto& rCategory : svx::seclabel::readLabelSummary(xModel).aCategories)
    {
        if (rCategory.aTagName != "Releasable To")
            continue;
        for (const auto& rValue : rCategory.aValues)
        {
            if (!aCountries.isEmpty())
                aCountries += " ";
            aCountries += rValue;
        }
    }
    return aCountries;
}
}

CPPUNIT_TEST_FIXTURE(Test, testSecurityLabelUndoRestoresLabel)
{
    // Given a document with a header and a footer, and the label OFFICIAL:
    createSwDoc();
    uno::Reference<beans::XPropertySet> xPageStyle(
        getStyles(u"PageStyles"_ustr)->getByName(u"Standard"_ustr), uno::UNO_QUERY);
    xPageStyle->setPropertyValue(u"HeaderIsOn"_ustr, cpo::uno::Any(true));
    xPageStyle->setPropertyValue(u"FooterIsOn"_ustr, cpo::uno::Any(true));
    uno::Reference<frame::XModel> xModel(mxComponent, uno::UNO_QUERY);
    LabelTarget aTarget(*getSwDocShell()->GetWrtShell(), xModel);
    applyLabel(aTarget, u"OFFICIAL"_ustr);
    const svx::seclabel::LabelPart aOfficialPart = svx::seclabel::readLabelPart(xModel);

    // When the label is changed to SECRET, releasable to GBR:
    applyLabel(aTarget, u"SECRET"_ustr, { u"GBR"_ustr });
    CPPUNIT_ASSERT_EQUAL(u"SECRET"_ustr, svx::seclabel::readLabelSummary(xModel).aClassification);
    CPPUNIT_ASSERT_EQUAL(u"GBR"_ustr, releasableTo(xModel));
    CPPUNIT_ASSERT_EQUAL(u"SECRET"_ustr, getHeaderString());

    // Then one undo puts back the stored label part of OFFICIAL and its marking:
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    const svx::seclabel::LabelPart aPart = svx::seclabel::readLabelPart(xModel);
    CPPUNIT_ASSERT_EQUAL(aOfficialPart.xBinding, aPart.xBinding);
    CPPUNIT_ASSERT_EQUAL(aOfficialPart.nIndex, aPart.nIndex);
    CPPUNIT_ASSERT_EQUAL(OUString(), releasableTo(xModel));
    CPPUNIT_ASSERT_EQUAL(u"OFFICIAL"_ustr, getHeaderString());

    // And redo puts back SECRET:
    dispatchCommand(mxComponent, u".uno:Redo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(u"SECRET"_ustr, svx::seclabel::readLabelSummary(xModel).aClassification);
    CPPUNIT_ASSERT_EQUAL(u"GBR"_ustr, releasableTo(xModel));
    CPPUNIT_ASSERT_EQUAL(u"SECRET"_ustr, getHeaderString());

    // And undoing both changes leaves no label:
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT(!svx::seclabel::readLabelPart(xModel).xBinding.is());
    CPPUNIT_ASSERT_EQUAL(OUString(), getHeaderString());
}

CPPUNIT_TEST_FIXTURE(Test, testWatermarkIsOneUndoStep)
{
    // Given a document without a header, where a word was typed:
    createSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"typed"_ustr);

    // When a watermark is set:
    SfxWatermarkItem aWatermark;
    aWatermark.SetText(u"Draft"_ustr);
    pWrtShell->SetWatermark(aWatermark);
    uno::Reference<beans::XPropertySet> xStandard(
        getStyles(u"PageStyles"_ustr)->getByName(u"Standard"_ustr), uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xFirstPage(
        getStyles(u"PageStyles"_ustr)->getByName(u"First Page"_ustr), uno::UNO_QUERY);
    CPPUNIT_ASSERT(getProperty<bool>(xStandard, u"HeaderIsOn"_ustr));
    CPPUNIT_ASSERT(getProperty<bool>(xFirstPage, u"HeaderIsOn"_ustr));
    CPPUNIT_ASSERT(getShapes() > 0);

    // Then one undo removes the watermark and the headers it switched on:
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(0, getShapes());
    CPPUNIT_ASSERT(!getProperty<bool>(xStandard, u"HeaderIsOn"_ustr));
    CPPUNIT_ASSERT(!getProperty<bool>(xFirstPage, u"HeaderIsOn"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"typed"_ustr, getParagraph(1)->getString());

    // And the next undo removes the typing:
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(OUString(), getParagraph(1)->getString());
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
