/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "sdmodeltestbase.hxx"

#include <config_folders.h>

#include <COKit/COKit.hxx>

#include <comphelper/base64.hxx>
#include <comphelper/classids.hxx>
#include <comphelper/processfactory.hxx>
#include <comphelper/scopeguard.hxx>
#include <osl/file.hxx>
#include <rtl/bootstrap.hxx>
#include <rtl/ustrbuf.hxx>

#include <com/sun/star/animations/XAnimationNodeSupplier.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/datatransfer/clipboard/XClipboard.hpp>
#include <com/sun/star/container/XIndexReplace.hpp>
#include <com/sun/star/container/XNameAccess.hpp>
#include <com/sun/star/awt/Point.hpp>
#include <com/sun/star/awt/Size.hpp>
#include <com/sun/star/drawing/XDrawPagesSupplier.hpp>
#include <com/sun/star/drawing/XShape.hpp>
#include <com/sun/star/lang/Locale.hpp>
#include <com/sun/star/lang/XComponent.hpp>
#include <com/sun/star/lang/XMultiServiceFactory.hpp>
#include <com/sun/star/linguistic2/LinguServiceManager.hpp>
#include <com/sun/star/linguistic2/XSpellChecker.hpp>
#include <com/sun/star/lang/XServiceInfo.hpp>
#include <com/sun/star/beans/XPropertyContainer.hpp>
#include <com/sun/star/beans/PropertyAttribute.hpp>
#include <com/sun/star/document/XDocumentPropertiesSupplier.hpp>
#include <com/sun/star/document/XDocumentProperties.hpp>
#include <com/sun/star/frame/Desktop.hpp>
#include <com/sun/star/frame/DispatchResultEvent.hpp>
#include <com/sun/star/frame/XStorable.hpp>
#include <cpo/uno/Reference.hxx>
#include <com/sun/star/drawing/LineStyle.hpp>
#include <com/sun/star/drawing/FillStyle.hpp>
#include <com/sun/star/drawing/XDrawView.hpp>
#include <com/sun/star/drawing/XDrawPage.hpp>
#include <com/sun/star/drawing/XDrawPageDuplicator.hpp>
#include <com/sun/star/drawing/XMasterPageTarget.hpp>
#include <com/sun/star/style/ParagraphAdjust.hpp>
#include <com/sun/star/style/XStyleFamiliesSupplier.hpp>
#include <com/sun/star/style/NumberingType.hpp>
#include <com/sun/star/table/XColumnRowRange.hpp>
#include <com/sun/star/table/XMergeableCell.hpp>
#include <com/sun/star/text/GraphicCrop.hpp>
#include <com/sun/star/text/XText.hpp>
#include <com/sun/star/text/XTextCursor.hpp>
#include <com/sun/star/text/XTextRange.hpp>
#include <com/sun/star/text/VertOrientation.hpp>
#include <com/sun/star/text/WritingMode2.hpp>
#include <cpo/view/XSelectionSupplier.hpp>

#include <comphelper/propertysequence.hxx>
#include <comphelper/sequence.hxx>
#include <editeng/adjustitem.hxx>
#include <editeng/brushitem.hxx>
#include <editeng/editobj.hxx>
#include <editeng/editview.hxx>
#include <editeng/eeitem.hxx>
#include <editeng/fhgtitem.hxx>
#include <editeng/flditem.hxx>
#include <editeng/lrspitem.hxx>
#include <editeng/numitem.hxx>
#include <editeng/outliner.hxx>
#include <editeng/ulspitem.hxx>
#include <editeng/wghtitem.hxx>
#include <sfx2/cokitfilepicker.hxx>
#include <sfx2/bindings.hxx>
#include <sfx2/dispatch.hxx>
#include <sfx2/docfile.hxx>
#include <sfx2/docfilt.hxx>
#include <sfx2/kit/ParsedCommand.hxx>
#include <sfx2/request.hxx>
#include <sfx2/viewfrm.hxx>
#include <svl/intitem.hxx>
#include <svl/srchitem.hxx>
#include <svx/EffectItems.hxx>
#include <svx/f3dchild.hxx>
#include <svx/hlnkitem.hxx>
#include <svx/svxids.hrc>
#include <vcl/filter/PDFiumLibrary.hxx>
#include <svx/documentbullets.hxx>
#include <svx/svdoashp.hxx>
#include <svx/scene3d.hxx>
#include <svx/svdogrp.hxx>
#include <svx/svdpagv.hxx>
#include <sot/exchange.hxx>
#include <vcl/remoteclipboard.hxx>
#include <basegfx/polygon/b2dpolygon.hxx>
#include <svx/svdopath.hxx>
#include <svx/svdorect.hxx>
#include <svx/svdhdl.hxx>
#include <svx/svddrgmt.hxx>
#include <svx/svdomedia.hxx>
#include <avmedia/mediaitem.hxx>
#include <avmedia/mediawindow.hxx>
#include <svx/sdr/table/tablecontroller.hxx>
#include <svx/svdotable.hxx>
#include <svx/sdtaitm.hxx>
#include <svx/xlineit0.hxx>
#include <svx/xlnclit.hxx>
#include <svx/xfillit0.hxx>
#include <svx/xflhtit.hxx>
#include <svx/xflclit.hxx>
#include <svx/xflgrit.hxx>
#include <svx/xlndsit.hxx>
#include <svx/xlnwtit.hxx>
#include <svx/sderitm.hxx>
#include <DrawViewShell.hxx>
#include <SdSecurityLabelTarget.hxx>
#include <svx/seclabel/SecLabelStore.hxx>
#include <svx/seclabel/StanagLabel.hxx>
#include <SlideSorterViewShell.hxx>
#include <SlideSorter.hxx>
#include <controller/SlsClipboard.hxx>
#include <controller/SlideSorterController.hxx>
#include <controller/SlsPageSelector.hxx>
#include <svl/stritem.hxx>
#include <undo/undomanager.hxx>
#include <vcl/font.hxx>
#include <vcl/scheduler.hxx>
#include <docmodel/uno/UnoComplexColor.hxx>
#include <comphelper/propertyvalue.hxx>
#include <comphelper/sequenceashashmap.hxx>
#include <comphelper/kit.hxx>
#include <comphelper/scopeguard.hxx>
#include <docmodel/uno/UnoTheme.hxx>
#include <docmodel/theme/Theme.hxx>
#include <docmodel/color/ComplexColorJSON.hxx>

#include <drawdoc.hxx>
#include <glob.hxx>
#include <stlpool.hxx>
#include <DrawDocShell.hxx>
#include <Outliner.hxx>
#include <SlideSectionManager.hxx>
#include <DesignTemplates.hxx>
#include <ViewShell.hxx>
#include <ViewShellBase.hxx>
#include <OutlineView.hxx>
#include <Window.hxx>
#include <app.hrc>
#include <sdpage.hxx>
#include <vcl/bitmap.hxx>
#include <sot/formats.hxx>
#include <vcl/transfer.hxx>
#include <unomodel.hxx>
#include <osl/thread.hxx>
#include <tools/json_writer.hxx>
#include <slideshow.hxx>
#include <sdresid.hxx>
#include <strings.hrc>
#include <unopage.hxx>
#include <editeng/outlobj.hxx>
#include <sdmod.hxx>
#include <sdxfer.hxx>
#include <officecfg/Office/Impress.hxx>
#include <unotools/lingucfg.hxx>
#include <svx/sdgcpitm.hxx>
#include <svx/svdograf.hxx>
#include <svx/nbdtmg.hxx>
#include <svx/nbdtmgfact.hxx>
#include <svx/svdotext.hxx>
#include <svx/svdoutl.hxx>
#include <map>
#include <set>
#include <sstream>
#include <vector>

#include <tools/color.hxx>
#include <tools/stream.hxx>
#include <vcl/BinaryDataContainer.hxx>
#include <vcl/alpha.hxx>
#include <vcl/BitmapTools.hxx>
#include <vcl/graphicfilter.hxx>
#include <tools/LintImageCompressor.hxx>
#include <tools/LintMeasureCache.hxx>
#include <tools/PresentationLint.hxx>
#include <vcl/gfxlink.hxx>
#include <vcl/mapmod.hxx>
#include <xmloff/autolayout.hxx>

#include <boost/property_tree/json_parser.hpp>

using namespace ::com::sun::star;
using namespace ::cpo;

/// Impress UI tests.
class SdUiImpressTest : public SdModelTestBase
{
public:
    SdUiImpressTest()
        : SdModelTestBase(u"/sd/qa/unit/data/"_ustr)
    {
    }

    void checkCurrentPageNumber(sal_uInt16 nNum);
    void insertStringToObject(sal_uInt16 nObj, std::u16string_view rStr, bool bUseEscape);
    sd::slidesorter::SlideSorterViewShell*
    getSlideSorterViewShell(const cpo::uno::Reference<css::lang::XComponent>& xComp = nullptr);
    void lcl_search(const OUString& rKey, bool bFindAll = false, bool bBackwards = false);
    // Opens a new presentation in Outline view, with one slide per title.
    OutlinerView* createOutlineView(std::initializer_list<std::u16string_view> aTitles);
    // Sends keys to the Outline view, where postKeyEvent() does not reach.
    void typeOutlineKey(sal_uInt16 nKey);
    void typeOutlineString(std::u16string_view aStr);
};

void SdUiImpressTest::typeOutlineKey(sal_uInt16 nKey)
{
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();
    pViewShell->KeyInput(KeyEvent(0, vcl::KeyCode(nKey)), pViewShell->GetActiveWindow());
    Scheduler::ProcessEventsToIdle();
}

void SdUiImpressTest::typeOutlineString(std::u16string_view aStr)
{
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();
    for (const char16_t c : aStr)
        pViewShell->KeyInput(KeyEvent(c, vcl::KeyCode()), pViewShell->GetActiveWindow());
    Scheduler::ProcessEventsToIdle();
}

OutlinerView* SdUiImpressTest::createOutlineView(std::initializer_list<std::u16string_view> aTitles)
{
    createSdImpressDoc();
    dispatchCommand(mxComponent, u".uno:OutlineMode"_ustr, {});
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT_EQUAL(sd::ViewShell::ST_OUTLINE, pViewShell->GetShellType());
    auto pView = static_cast<sd::SimpleOutlinerView*>(pViewShell->GetView());
    OutlinerView* pOutlinerView = pView->GetViewByWindow(pViewShell->GetActiveWindow());
    CPPUNIT_ASSERT(pOutlinerView);

    bool bFirst = true;
    for (const std::u16string_view & aTitle : aTitles)
    {
        if (!std::exchange(bFirst, false))
            typeOutlineKey(KEY_RETURN);
        typeOutlineString(aTitle);
    }
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(aTitles.size()),
                         pImpressDocument->GetDoc()->GetSdPageCount(PageKind::Standard));
    return pOutlinerView;
}

void SdUiImpressTest::checkCurrentPageNumber(sal_uInt16 nNum)
{
    uno::Reference<frame::XModel> xModel(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawView> xDrawView(xModel->getCurrentController(), uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xPage(xDrawView->getCurrentPage(), uno::UNO_SET_THROW);
    uno::Reference<beans::XPropertySet> xPropertySet(xPage, uno::UNO_QUERY);

    sal_uInt16 nPageNumber;
    xPropertySet->getPropertyValue(u"Number"_ustr) >>= nPageNumber;
    CPPUNIT_ASSERT_EQUAL(nNum, nPageNumber);
}

void SdUiImpressTest::insertStringToObject(sal_uInt16 nObj, std::u16string_view rStr,
                                           bool bUseEscape)
{
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pPage = pViewShell->GetActualPage();
    SdrObject* pShape = pPage->GetObj(nObj);
    CPPUNIT_ASSERT_MESSAGE("No Shape", pShape);
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pShape, pView->GetSdrPageView());
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT(!pView->IsTextEdit());

    typeString(pImpressDocument, rStr);

    CPPUNIT_ASSERT(pView->IsTextEdit());

    if (bUseEscape)
    {
        typeKey(pImpressDocument, KEY_ESCAPE);
        CPPUNIT_ASSERT(!pView->IsTextEdit());
    }
}

sd::slidesorter::SlideSorterViewShell*
SdUiImpressTest::getSlideSorterViewShell(const cpo::uno::Reference<css::lang::XComponent>& xComp)
{
    auto pXImpressDocument
        = dynamic_cast<SdXImpressDocument*>(xComp.is() ? xComp.get() : mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    // The slide sorter is created in the slide panel, which a unit test with the Kit does not get
    if (comphelper::COKit::isActive()
        && !sd::slidesorter::SlideSorterViewShell::GetSlideSorter(pViewShell->GetViewShellBase()))
        dispatchCommand(xComp.is() ? xComp : mxComponent, u".uno:LeftPaneImpress"_ustr, {});
    sd::slidesorter::SlideSorterViewShell* pSSVS = nullptr;
    // Same as in sd/qa/unit/misc-tests.cxx
    for (int i = 0; i < 1000; i++)
    {
        // Process all Tasks - slide sorter is created here
        Scheduler::ProcessEventsToIdle();
        if ((pSSVS = sd::slidesorter::SlideSorterViewShell::GetSlideSorter(
                 pViewShell->GetViewShellBase()))
            != nullptr)
            break;
        osl::Thread::wait(std::chrono::milliseconds(100));
    }
    CPPUNIT_ASSERT(pSSVS);
    return pSSVS;
}

void SdUiImpressTest::lcl_search(const OUString& rKey, bool bFindAll, bool bBackwards)
{
    Scheduler::ProcessEventsToIdle();
    SvxSearchCmd eSearch = bFindAll ? SvxSearchCmd::FIND_ALL : SvxSearchCmd::FIND;

    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues(comphelper::InitPropertySequence({
        { u"SearchItem.SearchString"_ustr, cpo::uno::Any(rKey) },
        { u"SearchItem.Backward"_ustr, cpo::uno::Any(bBackwards) },
        { u"SearchItem.Command"_ustr, cpo::uno::Any(sal_uInt16(eSearch)) },
    }));

    dispatchCommand(mxComponent, u".uno:ExecuteSearch"_ustr, aPropertyValues);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentStructureTransformExtractSlide)
{
    createSdImpressDoc("odp/tdf161430.odp");

    static constexpr OUString aJson = uR"json(
{
    "Transforms": {
        "SlideCommands": [
            {"JumpToSlideByName": "Slide 3"},
            {"MoveSlide": 0},
            {"RenameSlide": "Slide3-Renamed"},
            {"DeleteSlide": 2},
            {"JumpToSlide": 2},
            {"DeleteSlide": ""},
            {"JumpToSlide": 1},
            {"DuplicateSlide": ""},
            {"RenameSlide": "Slide1-Duplicated"},
            {"InsertMasterSlide": 1},
            {"RenameSlide": "SlideInserted-1"},
            {"ChangeLayout": 18},
            {"JumpToSlide": "last"},
            {"InsertMasterSlideByName": "Topic Separator white"},
            {"RenameSlide": "SlideInserted-Name"},
            {"ChangeLayoutByName": "AUTOLAYOUT_TITLE_2CONTENT"},
            {"SetText.0": "first"},
            {"SetText.1": "second"},
            {"SetText.2": "third"},
            {"DuplicateSlide": 1},
            {"MoveSlide.2": 6}
        ]
    }
}
)json"_ustr;

    //transform
    cpo::uno::Sequence<css::beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"DataJson"_ustr, aJson),
    };
    dispatchCommand(mxComponent, u".uno:TransformDocumentStructure"_ustr, aArgs);

    //extract
    tools::JsonWriter aJsonWriter;
    std::string_view aCommand(".uno:ExtractDocumentStructure?filter=slides");
    auto pXPresDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    pXPresDocument->getCommandValues(aJsonWriter, KitParsedCommand::parse(aCommand));

    OString aExpectedStr
        = "{ \"DocStructure\": { \"SlideCount\": 7, \"MasterSlideCount\": 8, \"MasterSlides\": { "
          "\"MasterSlide 0\": { \"Name\": \"Topic_Separator_Purple\", \"Theme\": \"Office Theme\""
          "}, \"MasterSlide 1\": { \"Name\": \"Content_sidebar_White\", \"Theme\": \"Office Theme"
          "\"}, \"MasterSlide 2\": { \"Name\": \"Topic Separator white\", \"Theme\": \"Office The"
          "me\"}, \"MasterSlide 3\": { \"Name\": \"Content_sidebar_White_\", \"Theme\": \"Office"
          "\"}, \"MasterSlide 4\": { \"Name\": \"Topic_Separator_Purple_\", \"Theme\": \"Office\""
          "}, \"MasterSlide 5\": { \"Name\": \"Content_White_Purple_Sidebar\", \"Theme\": \"Offic"
          "e\"}, \"MasterSlide 6\": { \"Name\": \"Default 1\", \"Theme\": \"Office\"}, \"MasterSl"
          "ide 7\": { \"Name\": \"Default 1_\", \"Theme\": \"Office\"}}, \"Slides\": { \"Slide 0"
          "\": { \"SlideName\": \"Slide3-Renamed\", \"MasterSlideName\": \"Content_White_Purple_S"
          "idebar\", \"LayoutId\": 3, \"LayoutName\": \"AUTOLAYOUT_TITLE_2CONTENT\", \"ObjectCoun"
          "t\": 4, \"Objects\": { \"Objects 0\": { \"Kind\": \"Title\", \"TextCount\": 1, \"Texts"
          "\": { \"Text 0\": { \"ParaCount\": 1, \"Paragraphs\": [ \"Friendly Open Source Project"
          "\"]}}}, \"Objects 1\": { \"Kind\": \"Graphic\"}, \"Objects 2\": { \"Kind\": \"Outline"
          "\", \"TextCount\": 1, \"Texts\": { \"Text 0\": { \"ParaCount\": 9, \"Paragraphs\": [ "
          "\"Real Open Source\", \"100% open-source code\", \"Built with LibreOffice technology\""
          ", \"Built with Free Software technology stacks: primarily C++\", \"Runs best on Linux"
          "\", \"Open Development\", \"Anyone can contribute & participate\", \"Follow commits an"
          "d tickets\", \"Public community calls - forum has details\"]}}}, \"Objects 3\": { \"Ki"
          "nd\": \"Outline\", \"TextCount\": 1, \"Texts\": { \"Text 0\": { \"ParaCount\": 5, \"Pa"
          "ragraphs\": [ \"Focus:\", \"a non-renewable resource.\", \"Office Productivity & Docum"
          "ents\", \"Excited about migrating your\\u0001documents\", \"Grateful to our partners f"
          "or solving\\u0001other problems.\"]}}}}}, \"Slide 1\": { \"SlideName\": \"Slide 2\", "
          "\"MasterSlideName\": \"Topic_Separator_Purple\", \"LayoutId\": 3, \"LayoutName\": \"AU"
          "TOLAYOUT_TITLE_2CONTENT\", \"ObjectCount\": 1, \"Objects\": { \"Objects 0\": { \"TextC"
          "ount\": 1, \"Texts\": { \"Text 0\": { \"ParaCount\": 3, \"Paragraphs\": [ \"Collabora "
          "Online\", \"\", \"Powerful Online Collaboration\"]}}}}}, \"Slide 2\": { \"SlideName\":"
          " \"Slide1-Duplicated\", \"MasterSlideName\": \"Topic_Separator_Purple\", \"LayoutId\":"
          " 3, \"LayoutName\": \"AUTOLAYOUT_TITLE_2CONTENT\", \"ObjectCount\": 1, \"Objects\": { "
          "\"Objects 0\": { \"TextCount\": 1, \"Texts\": { \"Text 0\": { \"ParaCount\": 3, \"Para"
          "graphs\": [ \"Collabora Online\", \"\", \"Powerful Online Collaboration\"]}}}}}, \"Sli"
          "de 3\": { \"SlideName\": \"SlideInserted-1\", \"MasterSlideName\": \"Content_sidebar_W"
          "hite\", \"LayoutId\": 18, \"LayoutName\": \"AUTOLAYOUT_TITLE_4CONTENT\", \"ObjectCount"
          "\": 5, \"Objects\": { \"Objects 0\": { \"Kind\": \"Title\", \"Empty\": true, \"TextCou"
          "nt\": 1, \"Texts\": { \"Text 0\": { \"ParaCount\": 1, \"Paragraphs\": [ \"Click to add"
          " Title\"]}}}, \"Objects 1\": { \"Kind\": \"Outline\", \"Empty\": true, \"TextCount\": "
          "1, \"Texts\": { \"Text 0\": { \"ParaCount\": 1, \"Paragraphs\": [ \"Click to add Text"
          "\"]}}}, \"Objects 2\": { \"Kind\": \"Outline\", \"Empty\": true, \"TextCount\": 1, \"T"
          "exts\": { \"Text 0\": { \"ParaCount\": 1, \"Paragraphs\": [ \"Click to add Text\"]}}},"
          " \"Objects 3\": { \"Kind\": \"Outline\", \"Empty\": true, \"TextCount\": 1, \"Texts\":"
          " { \"Text 0\": { \"ParaCount\": 1, \"Paragraphs\": [ \"Click to add Text\"]}}}, \"Obje"
          "cts 4\": { \"Kind\": \"Outline\", \"Empty\": true, \"TextCount\": 1, \"Texts\": { \"Te"
          "xt 0\": { \"ParaCount\": 1, \"Paragraphs\": [ \"Click to add Text\"]}}}}}, \"Slide 4\""
          ": { \"SlideName\": \"Slide 5\", \"MasterSlideName\": \"Topic_Separator_Purple\", \"Lay"
          "outId\": 3, \"LayoutName\": \"AUTOLAYOUT_TITLE_2CONTENT\", \"ObjectCount\": 1, \"Objec"
          "ts\": { \"Objects 0\": { \"TextCount\": 1, \"Texts\": { \"Text 0\": { \"ParaCount\": 1"
          ", \"Paragraphs\": [ \"With thanks to our Partners, Customers & Community !\"]}}}}}, \""
          "Slide 5\": { \"SlideName\": \"SlideInserted-Name\", \"MasterSlideName\": \"Topic Separ"
          "ator white\", \"LayoutId\": 3, \"LayoutName\": \"AUTOLAYOUT_TITLE_2CONTENT\", \"Object"
          "Count\": 3, \"Objects\": { \"Objects 0\": { \"Kind\": \"Title\", \"TextCount\": 1, \"T"
          "exts\": { \"Text 0\": { \"ParaCount\": 1, \"Paragraphs\": [ \"first\"]}}}, \"Objects 1"
          "\": { \"Kind\": \"Outline\", \"TextCount\": 1, \"Texts\": { \"Text 0\": { \"ParaCount"
          "\": 1, \"Paragraphs\": [ \"second\"]}}}, \"Objects 2\": { \"Kind\": \"Outline\", \"Tex"
          "tCount\": 1, \"Texts\": { \"Text 0\": { \"ParaCount\": 1, \"Paragraphs\": [ \"third\"]"
          "}}}}}, \"Slide 6\": { \"SlideName\": \"Slide 7\", \"MasterSlideName\": \"Topic_Separat"
          "or_Purple\", \"LayoutId\": 3, \"LayoutName\": \"AUTOLAYOUT_TITLE_2CONTENT\", \"ObjectC"
          "ount\": 1, \"Objects\": { \"Objects 0\": { \"TextCount\": 1, \"Texts\": { \"Text 0\": "
          "{ \"ParaCount\": 3, \"Paragraphs\": [ \"Collabora Online\", \"\", \"Powerful Online Co"
          "llaboration\"]}}}}}}}}"_ostr;

    CPPUNIT_ASSERT_EQUAL(aExpectedStr, aJsonWriter.finishAndGetAsOString());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentStructureExtractSlideText)
{
    // The text filter returns the slide text as markdown, read from the live
    // document so that text still being typed is included.
    createSdImpressDoc();

    // Type into the title placeholder and keep the edit session open: the
    // typed text lives only in the editing outliner at this point.
    insertStringToObject(0, u"Typed while editing", /*bUseEscape*/ false);

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    {
        tools::JsonWriter aJsonWriter;
        pImpressDocument->getCommandValues(
            aJsonWriter, KitParsedCommand::parse(".uno:ExtractDocumentStructure?filter=text"));
        const OString aJson = aJsonWriter.finishAndGetAsOString();

        CPPUNIT_ASSERT(aJson.indexOf("\"BodyText\"") >= 0);
        CPPUNIT_ASSERT(aJson.indexOf("\"format\": \"markdown\"") >= 0);
        CPPUNIT_ASSERT(aJson.indexOf("\"truncated\": false") >= 0);
        // The body has one markdown section per slide.
        CPPUNIT_ASSERT(aJson.indexOf("## Slide 1: ") >= 0);
        // The open edit session's text is included.
        CPPUNIT_ASSERT(aJson.indexOf("Typed while editing") >= 0);
        // The untouched content placeholder shows only its prompt text, which
        // is not document content.
        CPPUNIT_ASSERT(aJson.indexOf("Click to add") < 0);
    }

    // The committed text is still returned once the edit session is closed.
    typeKey(pImpressDocument, KEY_ESCAPE);
    {
        tools::JsonWriter aJsonWriter;
        pImpressDocument->getCommandValues(
            aJsonWriter, KitParsedCommand::parse(".uno:ExtractDocumentStructure?filter=text"));
        const OString aJson = aJsonWriter.finishAndGetAsOString();

        CPPUNIT_ASSERT(aJson.indexOf("Typed while editing") >= 0);
        CPPUNIT_ASSERT(aJson.indexOf("Click to add") < 0);
    }
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentStructureUndo)
{
    // The whole transform must collapse into one undo step: one undo reverts
    // it, one redo restores it.
    createSdImpressDoc();

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);

    // A fresh Impress document starts with a single slide.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), pImpressDocument->getDrawPages()->getCount());

    auto getSlide0Title = [&]() -> OUString {
        SdPage* pPage = pImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);
        SdrObject* pObj = pPage ? pPage->GetObj(0) : nullptr;
        if (pObj && pObj->IsSdrTextObj())
        {
            SdrTextObj* pTextObj = static_cast<SdrTextObj*>(pObj);
            if (pTextObj->GetOutlinerParaObject())
                return pTextObj->GetOutlinerParaObject()->GetTextObject().GetText(0);
        }
        return OUString();
    };

    static constexpr OUString aJson = uR"json(
{
    "Transforms": {
        "SlideCommands": [
            {"ChangeLayoutByName": "AUTOLAYOUT_TITLE_CONTENT"},
            {"SetText.0": "Generated title"},
            {"InsertMasterSlide": 0},
            {"SetText.0": "Second slide"},
            {"InsertMasterSlide": 0},
            {"SetText.0": "Third slide"}
        ]
    }
}
)json"_ustr;

    dispatchCommand(mxComponent, u".uno:TransformDocumentStructure"_ustr,
                    { comphelper::makePropertyValue(u"DataJson"_ustr, aJson) });

    // The transform added two slides (three total) and set the first title.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), pImpressDocument->getDrawPages()->getCount());
    CPPUNIT_ASSERT_EQUAL(u"Generated title"_ustr, getSlide0Title());

    // One undo reverts everything: back to one slide, title no longer set.
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), pImpressDocument->getDrawPages()->getCount());
    CPPUNIT_ASSERT(getSlide0Title() != u"Generated title"_ustr);

    // A single redo restores all of it.
    dispatchCommand(mxComponent, u".uno:Redo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), pImpressDocument->getDrawPages()->getCount());
    CPPUNIT_ASSERT_EQUAL(u"Generated title"_ustr, getSlide0Title());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentStructureCurrentSlideIsTheShownSlide)
{
    // After a transform, the current slide, which a paint of the current part relies on, is the
    // slide the view shows: the last slide the commands ran on.
    createSdImpressDoc();

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    auto pViewShell
        = dynamic_cast<sd::DrawViewShell*>(pImpressDocument->GetDocShell()->GetViewShell());
    CPPUNIT_ASSERT(pViewShell);

    static constexpr OUString aJson = uR"json(
{
    "Transforms": {
        "SlideCommands": [
            {"SetText.0": "First slide"},
            {"InsertMasterSlide": 0},
            {"SetText.0": "Second slide"},
            {"InsertMasterSlide": 0},
            {"SetText.0": "Third slide"}
        ]
    }
}
)json"_ustr;

    dispatchCommand(mxComponent, u".uno:TransformDocumentStructure"_ustr,
                    { comphelper::makePropertyValue(u"DataJson"_ustr, aJson) });

    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), pImpressDocument->getDrawPages()->getCount());
    SdPage* pShownPage = pDoc->GetSdPage(2, PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(static_cast<SdrPage*>(pShownPage),
                         pViewShell->GetView()->GetSdrPageView()->GetPage());
    CPPUNIT_ASSERT_EQUAL(2, pImpressDocument->getPart());
    CPPUNIT_ASSERT_EQUAL(pShownPage, pViewShell->GetActualPage());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentStructureInsertSlideNotesMaster)
{
    // An inserted slide's notes page must keep a notes master. If it instead
    // points at the standard master, the notes placeholder text leaks onto the
    // slide and the slide master after a PPTX round-trip.
    createSdImpressDoc();

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);

    static constexpr OUString aJson = uR"json(
{
    "Transforms": {
        "SlideCommands": [
            {"InsertMasterSlide": 0},
            {"SetText.0": "Second slide"}
        ]
    }
}
)json"_ustr;

    dispatchCommand(mxComponent, u".uno:TransformDocumentStructure"_ustr,
                    { comphelper::makePropertyValue(u"DataJson"_ustr, aJson) });

    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), pImpressDocument->getDrawPages()->getCount());

    SdPage* pNotesMaster
        = static_cast<SdPage*>(&(pDoc->GetSdPage(1, PageKind::Notes)->TRG_GetMasterPage()));
    CPPUNIT_ASSERT_EQUAL(PageKind::Notes, pNotesMaster->GetPageKind());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentStructureApplyTemplate)
{
    // ApplyTemplate gives a generated deck the bundled template's design. Every
    // slide is themed, including slides inserted after the ApplyTemplate command -
    // not just the first one. Each slide also gets the master that fits its
    // layout, so a title slide and a content slide use different template masters.
    createSdImpressDoc();

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);

    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    const OUString aBeforeMaster
        = static_cast<SdPage*>(&pDoc->GetSdPage(0, PageKind::Standard)->TRG_GetMasterPage())
              ->GetName();

    // A title slide, a content slide, and a section divider - three layouts that
    // the Cobalt template pairs with three different masters.
    static constexpr OUString aJson = uR"json(
{
    "Transforms": {
        "SlideCommands": [
            {"ApplyTemplate": "Cobalt"},
            {"ChangeLayoutByName": "AUTOLAYOUT_TITLE"},
            {"InsertMasterSlide": 0},
            {"ChangeLayoutByName": "AUTOLAYOUT_TITLE_CONTENT"},
            {"InsertMasterSlide": 0},
            {"ChangeLayoutByName": "AUTOLAYOUT_TITLE_ONLY"}
        ]
    }
}
)json"_ustr;

    dispatchCommand(mxComponent, u".uno:TransformDocumentStructure"_ustr,
                    { comphelper::makePropertyValue(u"DataJson"_ustr, aJson) });

    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), pImpressDocument->getDrawPages()->getCount());

    auto masterName = [&](sal_uInt16 nPage) {
        return static_cast<SdPage*>(
                   &pDoc->GetSdPage(nPage, PageKind::Standard)->TRG_GetMasterPage())
            ->GetName();
    };
    // Every slide is on a Cobalt master, not the plain default one...
    CPPUNIT_ASSERT(masterName(0).startsWith("Cobalt"));
    CPPUNIT_ASSERT(masterName(1).startsWith("Cobalt"));
    CPPUNIT_ASSERT(masterName(2).startsWith("Cobalt"));
    CPPUNIT_ASSERT(aBeforeMaster != masterName(0));
    // ...and the title, content, and divider slides each use a distinct master,
    // matching how the template's own example slides pair layouts with masters.
    CPPUNIT_ASSERT(masterName(0) != masterName(1));
    CPPUNIT_ASSERT(masterName(1) != masterName(2));
    CPPUNIT_ASSERT(masterName(0) != masterName(2));

    // The master the slides had before is used by no slide now, and the deck no longer carries
    // it.
    for (sal_uInt16 i = 0; i < pDoc->GetMasterSdPageCount(PageKind::Standard); ++i)
        CPPUNIT_ASSERT(pDoc->GetMasterSdPage(i, PageKind::Standard)->GetName() != aBeforeMaster);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentStructureIntentMasterBodyFrame)
{
    // A slide moved onto another master takes that master's style for its body text frame, not
    // only for the paragraphs in it, so the frame settings match the ones the slide has after a
    // save and reload. The quote master of the bundled Mint template centres the quote
    // vertically, where the body master it starts from puts text at the top.
    createSdImpressDoc();
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);

    static constexpr OUString aJson = uR"json(
{
    "Transforms": {
        "SlideCommands": [
            {"ApplyTemplate": "Mint"},
            {"ChangeLayoutByName": "AUTOLAYOUT_TITLE_CONTENT"},
            {"SetText.0": "Source"},
            {"SetText.1": "A quote"},
            {"SetSlidePart": "body"},
            {"SetSlideIntent": "quote"}
        ]
    }
}
)json"_ustr;

    dispatchCommand(mxComponent, u".uno:TransformDocumentStructure"_ustr,
                    { comphelper::makePropertyValue(u"DataJson"_ustr, aJson) });

    auto checkBodyFrame = [this]() {
        SdDrawDocument* pDoc
            = dynamic_cast<SdXImpressDocument*>(mxComponent.get())->GetDoc();
        SdPage* pPage = pDoc->GetSdPage(0, PageKind::Standard);
        CPPUNIT_ASSERT_EQUAL(u"MintQuote"_ustr,
                             static_cast<SdPage&>(pPage->TRG_GetMasterPage()).GetName());
        SdrObject* pBody = pPage->GetPresObj(PresObjKind::Outline);
        CPPUNIT_ASSERT(pBody);
        CPPUNIT_ASSERT(pBody->GetStyleSheet());
        CPPUNIT_ASSERT_EQUAL(OUString(pPage->GetLayoutName() + " 1"),
                             pBody->GetStyleSheet()->GetName());
        CPPUNIT_ASSERT_EQUAL(SDRTEXTVERTADJUST_CENTER,
                             pBody->GetMergedItem(SDRATTR_TEXT_VERTADJUST).GetValue());
    };
    checkBodyFrame();
    saveAndReload(TestFilter::ODP);
    checkBodyFrame();
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDesignMasterRoleFromName)
{
    // A master's part is read from role keywords in its name, so a real
    // template whose masters all share one or two layouts still themes a deck
    // by part. The names here are those a designed template carries.
    using sd::DesignMasterRole;
    using sd::DesignMasterRoleFromName;

    CPPUNIT_ASSERT_EQUAL(DesignMasterRole::Title, DesignMasterRoleFromName(u"Title_Slide"));
    CPPUNIT_ASSERT_EQUAL(DesignMasterRole::Content, DesignMasterRoleFromName(u"Content_Outline_Normal"));
    CPPUNIT_ASSERT_EQUAL(DesignMasterRole::Divider, DesignMasterRoleFromName(u"Topic_Separator_Purple"));
    CPPUNIT_ASSERT_EQUAL(DesignMasterRole::Closing, DesignMasterRoleFromName(u"Ending_Slide"));

    // The match ignores letter case.
    CPPUNIT_ASSERT_EQUAL(DesignMasterRole::Divider, DesignMasterRoleFromName(u"section break"));

    // A name that carries both a divider keyword and "title" reads as a divider,
    // because the divider group is tested before the title group.
    CPPUNIT_ASSERT_EQUAL(DesignMasterRole::Divider, DesignMasterRoleFromName(u"Section Title"));
    CPPUNIT_ASSERT_EQUAL(DesignMasterRole::Divider,
                         DesignMasterRoleFromName(u"Title & Content Divider"));

    // "title" is a substring match, so a name whose only keyword is part of a
    // longer word still reads as a title.
    CPPUNIT_ASSERT_EQUAL(DesignMasterRole::Title, DesignMasterRoleFromName(u"Subtitle"));

    // A name with no part keyword is left Unknown, so the part falls to the
    // example slide's layout instead - this is how the bundled templates, whose
    // masters are named Cobalt, Cobalt1, ..., are still placed by layout.
    CPPUNIT_ASSERT_EQUAL(DesignMasterRole::Unknown, DesignMasterRoleFromName(u"Cobalt1"));
    CPPUNIT_ASSERT_EQUAL(DesignMasterRole::Unknown, DesignMasterRoleFromName(u"Default"));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentStructureSetSlidePart)
{
    // A SetSlidePart command labels a slide's part; the engine places the slide
    // on the template's master for that part, overriding the slide's own layout.
    // An unknown part word is dropped, leaving the slide to the part-based
    // default. Cobalt's masters are Cobalt (body), Cobalt1 (opening), Cobalt2
    // (divider).
    createSdImpressDoc();

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();

    // Three content-layout slides, labelled opening, divider, and a word that is
    // not a part.
    static constexpr OUString aJson = uR"json(
{
    "Transforms": {
        "SlideCommands": [
            {"ApplyTemplate": "Cobalt"},
            {"ChangeLayoutByName": "AUTOLAYOUT_TITLE_CONTENT"},
            {"SetText.0": "One"},
            {"SetSlidePart": "opening"},
            {"InsertMasterSlide": 0},
            {"ChangeLayoutByName": "AUTOLAYOUT_TITLE_CONTENT"},
            {"SetText.0": "Two"},
            {"SetSlidePart": "divider"},
            {"InsertMasterSlide": 0},
            {"ChangeLayoutByName": "AUTOLAYOUT_TITLE_CONTENT"},
            {"SetText.0": "Three"},
            {"SetSlidePart": "bogus"}
        ]
    }
}
)json"_ustr;

    dispatchCommand(mxComponent, u".uno:TransformDocumentStructure"_ustr,
                    { comphelper::makePropertyValue(u"DataJson"_ustr, aJson) });

    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), pImpressDocument->getDrawPages()->getCount());

    auto masterName = [&](sal_uInt16 nPage) {
        return static_cast<SdPage*>(
                   &pDoc->GetSdPage(nPage, PageKind::Standard)->TRG_GetMasterPage())
            ->GetName();
    };
    // The opening label lands on the opening master and the divider label on the
    // divider master, each winning over the content layout. The unknown part is
    // dropped, so the third slide takes the body master.
    CPPUNIT_ASSERT_EQUAL(u"Cobalt1"_ustr, masterName(0));
    CPPUNIT_ASSERT_EQUAL(u"Cobalt2"_ustr, masterName(1));
    CPPUNIT_ASSERT_EQUAL(u"Cobalt"_ustr, masterName(2));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentStructureDuplicateSlideKeepsPart)
{
    // A duplicated slide plays the same part as its source, so the copy of a
    // divider slide lands on the divider master too, not on the body master
    // its content layout suggests.
    createSdImpressDoc();

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();

    static constexpr OUString aJson = uR"json(
{
    "Transforms": {
        "SlideCommands": [
            {"ApplyTemplate": "Cobalt"},
            {"ChangeLayoutByName": "AUTOLAYOUT_TITLE_CONTENT"},
            {"SetText.0": "Break"},
            {"SetSlidePart": "divider"},
            {"DuplicateSlide": 0}
        ]
    }
}
)json"_ustr;

    dispatchCommand(mxComponent, u".uno:TransformDocumentStructure"_ustr,
                    { comphelper::makePropertyValue(u"DataJson"_ustr, aJson) });

    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), pImpressDocument->getDrawPages()->getCount());

    auto masterName = [&](sal_uInt16 nPage) {
        return static_cast<SdPage*>(
                   &pDoc->GetSdPage(nPage, PageKind::Standard)->TRG_GetMasterPage())
            ->GetName();
    };
    CPPUNIT_ASSERT_EQUAL(u"Cobalt2"_ustr, masterName(0));
    CPPUNIT_ASSERT_EQUAL(u"Cobalt2"_ustr, masterName(1));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentStructureSetNotes)
{
    // A SetNotes command writes the speaker notes of the current slide, and one
    // undo reverts the whole transform including the notes.
    createSdImpressDoc();

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();

    auto notesText = [&]() -> OUString {
        SdPage* pNotes = pDoc->GetSdPage(0, PageKind::Notes);
        SdrObject* pObj = pNotes ? pNotes->GetPresObj(PresObjKind::Notes) : nullptr;
        if (pObj && pObj->IsSdrTextObj())
        {
            SdrTextObj* pTextObj = static_cast<SdrTextObj*>(pObj);
            if (pTextObj->GetOutlinerParaObject())
                return pTextObj->GetOutlinerParaObject()->GetTextObject().GetText(0);
        }
        return OUString();
    };

    static constexpr OUString aJson = uR"json(
{
    "Transforms": {
        "SlideCommands": [
            {"SetText.0": "Slide title"},
            {"SetNotes": "Speak to the roadmap here."}
        ]
    }
}
)json"_ustr;

    dispatchCommand(mxComponent, u".uno:TransformDocumentStructure"_ustr,
                    { comphelper::makePropertyValue(u"DataJson"_ustr, aJson) });

    CPPUNIT_ASSERT_EQUAL(u"Speak to the roadmap here."_ustr, notesText());

    // The text view and the slides view both show the notes.
    {
        tools::JsonWriter aJsonWriter;
        pImpressDocument->getCommandValues(
            aJsonWriter, KitParsedCommand::parse(".uno:ExtractDocumentStructure?filter=text"));
        const OString aText = aJsonWriter.finishAndGetAsOString();
        CPPUNIT_ASSERT(aText.indexOf("Speaker notes:") >= 0);
        CPPUNIT_ASSERT(aText.indexOf("Speak to the roadmap here.") >= 0);
    }
    {
        tools::JsonWriter aJsonWriter;
        pImpressDocument->getCommandValues(
            aJsonWriter, KitParsedCommand::parse(".uno:ExtractDocumentStructure?filter=slides"));
        const OString aSlides = aJsonWriter.finishAndGetAsOString();
        CPPUNIT_ASSERT(aSlides.indexOf("\"Notes\": \"Speak to the roadmap here.\"") >= 0);
    }

    // One undo clears the notes again.
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT(notesText() != u"Speak to the roadmap here."_ustr);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentStructureNotesBeingTyped)
{
    // Notes someone is typing into the empty notes placeholder are in the extracted structure
    // before the typing ends.
    createSdImpressDoc();
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);

    dispatchCommand(mxComponent, u".uno:NotesMode"_ustr, {});
    sd::ViewShell* pViewShell = getSdDocShell()->GetViewShell();
    sd::View* pView = pViewShell->GetView();
    SdPage* pNotesPage = pImpressDocument->GetDoc()->GetSdPage(0, PageKind::Notes);
    SdrObject* pNotesObj = pNotesPage->GetPresObj(PresObjKind::Notes);
    CPPUNIT_ASSERT(pNotesObj);
    CPPUNIT_ASSERT(pNotesObj->IsEmptyPresObj());

    SdrPageView* pPageView = pView->GetSdrPageView();
    pView->MarkObj(pNotesObj, pPageView);
    pView->SdrBeginTextEdit(pNotesObj, pPageView, pViewShell->GetActiveWindow());
    CPPUNIT_ASSERT(pView->GetTextEditOutlinerView());
    pView->GetTextEditOutlinerView()->GetEditView().SetSelection(ESelection::All());
    pView->GetTextEditOutlinerView()->GetEditView().InsertText(u"Typed into the notes"_ustr);

    tools::JsonWriter aJsonWriter;
    pImpressDocument->getCommandValues(
        aJsonWriter, KitParsedCommand::parse(".uno:ExtractDocumentStructure?filter=slides"));
    const OString aSlides = aJsonWriter.finishAndGetAsOString();
    CPPUNIT_ASSERT(aSlides.indexOf("\"Notes\": \"Typed into the notes\"") >= 0);

    pView->SdrEndTextEdit();
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentStructureReportsWhatItDidNotApply)
{
    // A transform that names a command the handler does not know still applies the rest, and
    // reports that it was not successful, naming the unknown command.
    createSdImpressDoc();

    static constexpr OUString aJson = uR"json(
{
    "Transforms": {
        "SlideCommands": [
            {"SetText.0": "Kept title"},
            {"NoSuchCommand": 1}
        ]
    }
}
)json"_ustr;

    css::frame::DispatchResultEvent aEvent;
    CPPUNIT_ASSERT(dispatchCommand(mxComponent, u".uno:TransformDocumentStructure"_ustr,
                                   { comphelper::makePropertyValue(u"DataJson"_ustr, aJson) })
                   >>= aEvent);
    OUString aResult;
    aEvent.Result >>= aResult;
    boost::property_tree::ptree aTree;
    std::stringstream aStream(aResult.toUtf8().getStr());
    boost::property_tree::read_json(aStream, aTree);
    CPPUNIT_ASSERT(!aTree.get<bool>("success"));
    CPPUNIT_ASSERT(aTree.get<std::string>("message").find("NoSuchCommand") != std::string::npos);

    // The title the transform set before the unknown command is in place.
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdPage* pPage = pImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);
    SdrTextObj* pTitle = DynCastSdrTextObj(pPage->GetPresObj(PresObjKind::Title));
    CPPUNIT_ASSERT(pTitle);
    CPPUNIT_ASSERT(pTitle->GetOutlinerParaObject());
    CPPUNIT_ASSERT_EQUAL(u"Kept title"_ustr,
                         pTitle->GetOutlinerParaObject()->GetTextObject().GetText(0));

    // A transform made only of known commands reports success.
    static constexpr OUString aKnownJson
        = uR"json({"Transforms": {"SlideCommands": [{"SetText.0": "Title"}]}})json"_ustr;
    CPPUNIT_ASSERT(dispatchCommand(mxComponent, u".uno:TransformDocumentStructure"_ustr,
                                   { comphelper::makePropertyValue(u"DataJson"_ustr, aKnownJson) })
                   >>= aEvent);
    aEvent.Result >>= aResult;
    std::stringstream aKnownStream(aResult.toUtf8().getStr());
    boost::property_tree::read_json(aKnownStream, aTree);
    CPPUNIT_ASSERT(aTree.get<bool>("success"));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentStructureApplyTemplateKeepsUntouchedSlides)
{
    // Re-applying an already applied template re-themes only the slides the
    // transform touches. A slide the transform leaves alone keeps the
    // geometry and the master it had, so the user's manual edits between two
    // AI turns survive the second turn.
    createSdImpressDoc();

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();

    // A themed two-slide deck: an opening slide and a body slide, on two
    // different Cobalt masters.
    static constexpr OUString aFirstJson = uR"json(
{
    "Transforms": {
        "SlideCommands": [
            {"ApplyTemplate": "Cobalt"},
            {"ChangeLayoutByName": "AUTOLAYOUT_TITLE_CONTENT"},
            {"SetText.0": "One"},
            {"SetSlidePart": "opening"},
            {"InsertMasterSlide": 0},
            {"ChangeLayoutByName": "AUTOLAYOUT_TITLE_CONTENT"},
            {"SetText.0": "Two"}
        ]
    }
}
)json"_ustr;
    dispatchCommand(mxComponent, u".uno:TransformDocumentStructure"_ustr,
                    { comphelper::makePropertyValue(u"DataJson"_ustr, aFirstJson) });

    auto masterName = [&](sal_uInt16 nPage) {
        return static_cast<SdPage*>(
                   &pDoc->GetSdPage(nPage, PageKind::Standard)->TRG_GetMasterPage())
            ->GetName();
    };
    CPPUNIT_ASSERT_EQUAL(u"Cobalt1"_ustr, masterName(0));
    CPPUNIT_ASSERT_EQUAL(u"Cobalt"_ustr, masterName(1));

    // The user moves slide 1's title by hand.
    SdPage* pFirstSlide = pDoc->GetSdPage(0, PageKind::Standard);
    SdrObject* pTitle = pFirstSlide->GetObj(0);
    tools::Rectangle aMovedRect = pTitle->GetLogicRect();
    aMovedRect.Move(1000, 1000);
    pTitle->SetLogicRect(aMovedRect);

    // The next AI turn carries the template again but only edits slide 2.
    static constexpr OUString aSecondJson = uR"json(
{
    "Transforms": {
        "SlideCommands": [
            {"ApplyTemplate": "Cobalt"},
            {"JumpToSlide": 1},
            {"SetText.0": "Two updated"}
        ]
    }
}
)json"_ustr;
    dispatchCommand(mxComponent, u".uno:TransformDocumentStructure"_ustr,
                    { comphelper::makePropertyValue(u"DataJson"_ustr, aSecondJson) });

    // Slide 1 keeps the moved title and the opening master, even though this
    // turn named no part for it; slide 2 stays on a template master.
    CPPUNIT_ASSERT_EQUAL(aMovedRect, pFirstSlide->GetObj(0)->GetLogicRect());
    CPPUNIT_ASSERT_EQUAL(u"Cobalt1"_ustr, masterName(0));
    CPPUNIT_ASSERT(masterName(1).startsWith("Cobalt"));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentStructureApplyTemplateUnknownName)
{
    // A name that matches no template file is rejected: the deck keeps its
    // original master rather than the command reaching for an arbitrary file.
    createSdImpressDoc();

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);

    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    const OUString aBeforeMaster
        = static_cast<SdPage*>(&pDoc->GetSdPage(0, PageKind::Standard)->TRG_GetMasterPage())
              ->GetName();

    static constexpr OUString aJson = uR"json(
{
    "Transforms": {
        "SlideCommands": [
            {"ApplyTemplate": "NoSuchTemplate"},
            {"ChangeLayoutByName": "AUTOLAYOUT_TITLE"}
        ]
    }
}
)json"_ustr;

    dispatchCommand(mxComponent, u".uno:TransformDocumentStructure"_ustr,
                    { comphelper::makePropertyValue(u"DataJson"_ustr, aJson) });

    const OUString aAfterMaster
        = static_cast<SdPage*>(&pDoc->GetSdPage(0, PageKind::Standard)->TRG_GetMasterPage())
              ->GetName();
    CPPUNIT_ASSERT_EQUAL(aBeforeMaster, aAfterMaster);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDesignTemplateCatalog)
{
    // The catalog the picker is built from lists the bundled design templates,
    // each with a thumbnail the picker can show.
    createSdImpressDoc();

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);

    tools::JsonWriter aJsonWriter;
    pImpressDocument->getCommandValues(aJsonWriter,
                                       KitParsedCommand::parse(".uno:GetDesignTemplates"));
    const OString aJson = aJsonWriter.finishAndGetAsOString();

    // The client's commandvalues handler reads commandName and commandValues, so
    // the response must carry both - returning the templates bare would be dropped.
    CPPUNIT_ASSERT(aJson.indexOf(".uno:GetDesignTemplates") >= 0);
    CPPUNIT_ASSERT(aJson.indexOf("commandValues") >= 0);
    // Bundled templates appear by name...
    CPPUNIT_ASSERT(aJson.indexOf("Cobalt") >= 0);
    CPPUNIT_ASSERT(aJson.indexOf("Ivory") >= 0);
    // ...and carry a base64 PNG thumbnail data URL the picker shows. The JSON
    // writer escapes the slash in the media type, so match a slash-free prefix.
    CPPUNIT_ASSERT(aJson.indexOf("data:image") >= 0);
    CPPUNIT_ASSERT(aJson.indexOf("base64") >= 0);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDesignTemplateCatalogSkipsInvalidNames)
{
    // A template whose file name breaks the naming contract (at most 64 plain
    // letters, digits, spaces, hyphens, or underscores - here a '!') is not
    // offered: the server drops such a pick, so listing it would put a dead
    // entry in the picker.
    createSdImpressDoc();

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);

    OUString aDirUrl = u"$BRAND_BASE_DIR/" LIBO_SHARE_FOLDER "/cool-ai-templates/"_ustr;
    rtl::Bootstrap::expandMacros(aDirUrl);
    const OUString aBadUrl = aDirUrl + "Bad!name.otp";
    CPPUNIT_ASSERT_EQUAL(osl::FileBase::E_None,
                         osl::File::copy(aDirUrl + "Cobalt.otp", aBadUrl));
    comphelper::ScopeGuard aCleanup([&aBadUrl] { osl::File::remove(aBadUrl); });

    tools::JsonWriter aJsonWriter;
    pImpressDocument->getCommandValues(aJsonWriter,
                                       KitParsedCommand::parse(".uno:GetDesignTemplates"));
    const OString aJson = aJsonWriter.finishAndGetAsOString();

    CPPUNIT_ASSERT(aJson.indexOf("Cobalt") >= 0);
    CPPUNIT_ASSERT(aJson.indexOf("Bad!name") < 0);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDesignTemplateLayouts)
{
    // The per-name design query reports the slide layouts the template's
    // example slides cover. It is a separate command from the template list, so
    // the reply is told apart from the list reply by its command name. The
    // reply echoes the full command, parameters included.
    createSdImpressDoc();

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);

    tools::JsonWriter aJsonWriter;
    // The lowercase name must match too - names resolve ignoring letter case.
    pImpressDocument->getCommandValues(
        aJsonWriter, KitParsedCommand::parse(".uno:GetDesignTemplateDesigns?name=cobalt"));
    const OString aJson = aJsonWriter.finishAndGetAsOString();

    CPPUNIT_ASSERT(aJson.indexOf("name=cobalt") >= 0);
    CPPUNIT_ASSERT(aJson.indexOf("layouts") >= 0);
    // Cobalt ships example slides, so at least one layout must be reported.
    CPPUNIT_ASSERT(aJson.indexOf("AUTOLAYOUT_") >= 0);

    // The same reply lists the template's design masters with the part each
    // plays, so the model can put each slide on the design that fits its role.
    CPPUNIT_ASSERT(aJson.indexOf("masters") >= 0);
    CPPUNIT_ASSERT(aJson.indexOf("Cobalt") >= 0);
    CPPUNIT_ASSERT(aJson.indexOf("role") >= 0);
}

namespace
{
// Stores a design manifest JSON string in the document's AIDesignManifest
// user-defined property, the standard ODF carrier a template declares its
// manifest in.
void lcl_SetDesignManifest(const uno::Reference<lang::XComponent>& xComponent,
                           const OUString& rJson)
{
    uno::Reference<document::XDocumentPropertiesSupplier> xSupplier(xComponent, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xSupplier.is());
    uno::Reference<beans::XPropertyContainer> xUserProps
        = xSupplier->getDocumentProperties()->getUserDefinedProperties();
    CPPUNIT_ASSERT(xUserProps.is());
    try
    {
        xUserProps->removeProperty(u"AIDesignManifest"_ustr);
    }
    catch (const cpo::uno::Exception&)
    {
    }
    xUserProps->addProperty(u"AIDesignManifest"_ustr, beans::PropertyAttribute::REMOVABLE,
                            cpo::uno::Any(rJson));
}
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDesignManifestDeclaredRoles)
{
    // A master a manifest declares takes the declared part and skips the
    // name-and-example heuristic, so the manifest wins even when the example
    // layout would suggest a different part.
    createSdImpressDoc();

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();

    const OUString aMasterName
        = pDoc->GetMasterSdPage(0, PageKind::Standard)->GetName();

    auto roleOf = [&](const OUString& rName) -> sd::DesignTemplateMaster {
        for (const auto& rMaster : sd::CollectDesignTemplateMasters(*pDoc))
            if (rMaster.maName == rName)
                return rMaster;
        return {};
    };

    // Without a manifest the part is inferred, not declared. A closing part can
    // only come from a name keyword, never from an example layout, so the fresh
    // document does not infer one.
    CPPUNIT_ASSERT(!roleOf(aMasterName).mbDeclared);
    CPPUNIT_ASSERT(sd::DesignMasterRole::Closing != roleOf(aMasterName).meRole);

    // Declaring the master a closing overrides whatever the heuristic inferred.
    lcl_SetDesignManifest(mxComponent, "{\"schemaVersion\":1,\"masters\":{\"" + aMasterName
                                           + "\":\"closing\"}}");
    CPPUNIT_ASSERT_EQUAL(sd::DesignMasterRole::Closing, roleOf(aMasterName).meRole);
    CPPUNIT_ASSERT(roleOf(aMasterName).mbDeclared);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDesignManifestUnreadable)
{
    // A manifest that cannot be parsed, or whose schema version is not
    // recognised, reads as no manifest at all, so the heuristic runs as before.
    createSdImpressDoc();

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();

    lcl_SetDesignManifest(mxComponent, u"this is not json {{{"_ustr);
    CPPUNIT_ASSERT(!sd::ReadAIDesignManifest(*pDoc).has_value());

    // A version below 1 is not a schema the reader knows.
    lcl_SetDesignManifest(mxComponent, u"{\"schemaVersion\":0,\"masters\":{}}"_ustr);
    CPPUNIT_ASSERT(!sd::ReadAIDesignManifest(*pDoc).has_value());

    // A well-formed version-1 manifest reads back as a manifest.
    lcl_SetDesignManifest(mxComponent, u"{\"schemaVersion\":1}"_ustr);
    CPPUNIT_ASSERT(sd::ReadAIDesignManifest(*pDoc).has_value());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentStructureSetSlideIntent)
{
    // A manifest can map a slide intent word straight to a master. A slide the
    // model gives that intent lands on the mapped master, winning over the
    // part-and-layout choice. An intent the manifest maps nothing for falls back
    // to the ordinary choice.
    OUString aDirUrl = u"$BRAND_BASE_DIR/" LIBO_SHARE_FOLDER "/cool-ai-templates/"_ustr;
    rtl::Bootstrap::expandMacros(aDirUrl);

    // Build a template that carries an intent manifest: start from the bundled
    // Cobalt template, add a manifest mapping the intent "quote" to Cobalt's
    // opening master, and save it under a fresh name in the template directory.
    const OUString aIntentTemplateUrl = aDirUrl + "IntentDeck.otp";
    comphelper::ScopeGuard aCleanup(
        [&aIntentTemplateUrl] { osl::File::remove(aIntentTemplateUrl); });
    {
        loadFromURL(aDirUrl + "Cobalt.otp");
        lcl_SetDesignManifest(
            mxComponent, u"{\"schemaVersion\":1,\"intents\":{\"quote\":\"Cobalt1\"}}"_ustr);
        uno::Reference<frame::XStorable> xStorable(mxComponent, uno::UNO_QUERY);
        CPPUNIT_ASSERT(xStorable.is());
        xStorable->storeToURL(aIntentTemplateUrl,
                              { comphelper::makePropertyValue(u"FilterName"_ustr,
                                                              u"impress8_template"_ustr) });
    }

    createSdImpressDoc();
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();

    // Both slides use the body content layout. The first carries the mapped
    // intent, the second an intent the manifest maps nothing for.
    static constexpr OUString aJson = uR"json(
{
    "Transforms": {
        "SlideCommands": [
            {"ApplyTemplate": "IntentDeck"},
            {"ChangeLayoutByName": "AUTOLAYOUT_TITLE_CONTENT"},
            {"SetText.0": "Quote"},
            {"SetSlideIntent": "quote"},
            {"InsertMasterSlide": 0},
            {"ChangeLayoutByName": "AUTOLAYOUT_TITLE_CONTENT"},
            {"SetText.0": "Body"},
            {"SetSlideIntent": "mystery"}
        ]
    }
}
)json"_ustr;

    dispatchCommand(mxComponent, u".uno:TransformDocumentStructure"_ustr,
                    { comphelper::makePropertyValue(u"DataJson"_ustr, aJson) });

    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), pImpressDocument->getDrawPages()->getCount());

    auto masterName = [&](sal_uInt16 nPage) {
        return static_cast<SdPage*>(
                   &pDoc->GetSdPage(nPage, PageKind::Standard)->TRG_GetMasterPage())
            ->GetName();
    };
    // The mapped intent lands on the opening master; the unknown intent falls
    // back to the body master its content layout suggests.
    CPPUNIT_ASSERT_EQUAL(u"Cobalt1"_ustr, masterName(0));
    CPPUNIT_ASSERT_EQUAL(u"Cobalt"_ustr, masterName(1));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDesignTemplateDesignsDeclared)
{
    // When a template declares a manifest, the per-name design query reports
    // each master's part as declared, and adds the manifest's image art
    // direction and content budgets. A template with no manifest leaves those
    // out.
    OUString aDirUrl = u"$BRAND_BASE_DIR/" LIBO_SHARE_FOLDER "/cool-ai-templates/"_ustr;
    rtl::Bootstrap::expandMacros(aDirUrl);

    const OUString aDesignedTemplateUrl = aDirUrl + "DesignedDeck.otp";
    comphelper::ScopeGuard aCleanup(
        [&aDesignedTemplateUrl] { osl::File::remove(aDesignedTemplateUrl); });
    {
        loadFromURL(aDirUrl + "Cobalt.otp");
        lcl_SetDesignManifest(
            mxComponent,
            u"{\"schemaVersion\":1,\"masters\":{\"Cobalt1\":\"opening\"},"
            "\"artDirection\":\"Flat vector deep cobalt blue.\","
            "\"budgets\":{\"maxSlides\":12,\"maxTitleLength\":80}}"_ustr);
        uno::Reference<frame::XStorable> xStorable(mxComponent, uno::UNO_QUERY);
        CPPUNIT_ASSERT(xStorable.is());
        xStorable->storeToURL(aDesignedTemplateUrl,
                              { comphelper::makePropertyValue(u"FilterName"_ustr,
                                                              u"impress8_template"_ustr) });
    }

    createSdImpressDoc();
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);

    tools::JsonWriter aJsonWriter;
    pImpressDocument->getCommandValues(
        aJsonWriter, KitParsedCommand::parse(".uno:GetDesignTemplateDesigns?name=DesignedDeck"));
    const OString aJson = aJsonWriter.finishAndGetAsOString();

    // The declared master reports its part as declared rather than inferred.
    CPPUNIT_ASSERT(aJson.indexOf("declared") >= 0);
    // The art-direction sentence rides the reply.
    CPPUNIT_ASSERT(aJson.indexOf("artDirection") >= 0);
    CPPUNIT_ASSERT(aJson.indexOf("Flat vector deep cobalt blue") >= 0);
    // The declared budgets ride it too, under the exact key names.
    CPPUNIT_ASSERT(aJson.indexOf("budgets") >= 0);
    CPPUNIT_ASSERT(aJson.indexOf("maxSlides") >= 0);
    CPPUNIT_ASSERT(aJson.indexOf("maxTitleLength") >= 0);
    // A budget the manifest did not state is left out.
    CPPUNIT_ASSERT(aJson.indexOf("maxItemLength") < 0);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentStructureUndoImage)
{
    // Inserting an image replaces a placeholder object; undoing the transform
    // must revert that replace without crashing.
    createSdImpressDoc();

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);

    auto isObj1Graphic = [&]() {
        SdPage* pPage = pImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);
        SdrObject* pObj = pPage ? pPage->GetObj(1) : nullptr;
        return pObj && pObj->GetObjIdentifier() == SdrObjKind::Graphic;
    };

    OUString aImageURL = createFileURL(u"TestImage1.png");
    OUString aJson = "{ \"Transforms\": { \"SlideCommands\": ["
                     "{ \"ChangeLayoutByName\": \"AUTOLAYOUT_TITLE_CONTENT\" },"
                     "{ \"InsertImage.1\": \""
                     + aImageURL + "\" } ] } }";

    dispatchCommand(mxComponent, u".uno:TransformDocumentStructure"_ustr,
                    { comphelper::makePropertyValue(u"DataJson"_ustr, aJson) });
    CPPUNIT_ASSERT(isObj1Graphic());

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT(!isObj1Graphic());

    dispatchCommand(mxComponent, u".uno:Redo"_ustr, {});
    CPPUNIT_ASSERT(isObj1Graphic());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentStructureInsertImageAtAlt)
{
    // InsertImageAt takes either a plain URL string or an object carrying the
    // URL and a text alternative. The object form sets the graphic and stores
    // the alt text as the object title, which is the accessibility text
    // alternative for an image. The string form still sets the graphic.
    createSdImpressDoc();

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();

    auto obj1 = [&]() {
        SdPage* pPage = pDoc->GetSdPage(0, PageKind::Standard);
        return pPage ? pPage->GetObj(1) : nullptr;
    };

    OUString aImageURL = createFileURL(u"TestImage1.png");

    OUString aObjectJson = "{ \"Transforms\": { \"SlideCommands\": ["
                           "{ \"ChangeLayoutByName\": \"AUTOLAYOUT_TITLE_CONTENT\" },"
                           "{ \"InsertImageAt.0.1\": { \"url\": \""
                           + aImageURL + "\", \"alt\": \"A blue mountain at dawn\" } } ] } }";
    dispatchCommand(mxComponent, u".uno:TransformDocumentStructure"_ustr,
                    { comphelper::makePropertyValue(u"DataJson"_ustr, aObjectJson) });

    CPPUNIT_ASSERT(obj1());
    CPPUNIT_ASSERT_EQUAL(SdrObjKind::Graphic, obj1()->GetObjIdentifier());
    CPPUNIT_ASSERT_EQUAL(u"A blue mountain at dawn"_ustr, obj1()->GetTitle());

    // The plain string form still replaces the placeholder with the graphic; it
    // carries no alt text.
    createSdImpressDoc();
    pDoc = dynamic_cast<SdXImpressDocument*>(mxComponent.get())->GetDoc();
    OUString aStringJson = "{ \"Transforms\": { \"SlideCommands\": ["
                           "{ \"ChangeLayoutByName\": \"AUTOLAYOUT_TITLE_CONTENT\" },"
                           "{ \"InsertImageAt.0.1\": \""
                           + aImageURL + "\" } ] } }";
    dispatchCommand(mxComponent, u".uno:TransformDocumentStructure"_ustr,
                    { comphelper::makePropertyValue(u"DataJson"_ustr, aStringJson) });

    CPPUNIT_ASSERT(obj1());
    CPPUNIT_ASSERT_EQUAL(SdrObjKind::Graphic, obj1()->GetObjIdentifier());
    CPPUNIT_ASSERT(obj1()->GetTitle().isEmpty());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentStructureUnoCommand)
{
    // 1. Create a document;
    // 2. Check that its first slide has two objects (the default title + content placeholders);
    // 3. Perform a "TransformDocumentStructure" with a "UnoCommand" calling ".uno:SelectAll" and
    //    ".uno:Cut";
    // 4. Check that the first slide has no objects now.

    createSdImpressDoc();

    // Let comphelper::dispatchCommand (in KitHelper::dispatchUnoCommand) find the frame
    auto xDesktop = frame::Desktop::create(comphelper::getProcessComponentContext());
    auto pImpressDocument = static_cast<SdXImpressDocument*>(mxComponent.get());
    auto pFrame = pImpressDocument->GetDocShell()->GetFrame();
    CPPUNIT_ASSERT(pFrame);
    xDesktop->setActiveFrame(pFrame->GetFrame().GetFrameInterface());

    CPPUNIT_ASSERT_EQUAL(sal_Int32(2),
                         pImpressDocument->getSdDrawPages()->getDrawPageByIndex(0)->getCount());

    static constexpr OUString aJson = uR"json(
{
    "UnoCommand": {
        "name": ".uno:SelectAll"
    },
    "UnoCommand": {
        "name": ".uno:Cut"
    }
}
)json"_ustr;

    dispatchCommand(mxComponent, u".uno:TransformDocumentStructure"_ustr,
                    { comphelper::makePropertyValue(u"DataJson"_ustr, aJson) });

    CPPUNIT_ASSERT_EQUAL(sal_Int32(0),
                         pImpressDocument->getSdDrawPages()->getDrawPageByIndex(0)->getCount());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testSlideCommandJumpToSlideClamps)
{
    // JumpToSlide accepts "last" for the final slide, and an index past the
    // end is clamped to it, so the commands that follow still land on a real
    // slide.
    createSdImpressDoc();

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);

    auto getSlideTitle = [&](sal_uInt16 nPage) -> OUString {
        SdPage* pPage = pImpressDocument->GetDoc()->GetSdPage(nPage, PageKind::Standard);
        SdrObject* pObj = pPage ? pPage->GetObj(0) : nullptr;
        if (pObj && pObj->IsSdrTextObj())
        {
            SdrTextObj* pTextObj = static_cast<SdrTextObj*>(pObj);
            if (pTextObj->GetOutlinerParaObject())
                return pTextObj->GetOutlinerParaObject()->GetTextObject().GetText(0);
        }
        return OUString();
    };

    static constexpr OUString aJson = uR"json(
{
    "Transforms": {
        "SlideCommands": [
            {"InsertMasterSlide": 0},
            {"InsertMasterSlide": 0},
            {"JumpToSlide": 0},
            {"SetText.0": "first"},
            {"JumpToSlide": "last"},
            {"SetText.0": "third"}
        ]
    }
}
)json"_ustr;

    dispatchCommand(mxComponent, u".uno:TransformDocumentStructure"_ustr,
                    { comphelper::makePropertyValue(u"DataJson"_ustr, aJson) });

    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), pImpressDocument->getDrawPages()->getCount());
    CPPUNIT_ASSERT_EQUAL(u"first"_ustr, getSlideTitle(0));
    CPPUNIT_ASSERT_EQUAL(u"third"_ustr, getSlideTitle(2));

    // An index past the end addresses the last slide instead of being dropped.
    static constexpr OUString aJsonClamp = uR"json(
{
    "Transforms": {
        "SlideCommands": [
            {"JumpToSlide": 99},
            {"SetText.0": "clamped"}
        ]
    }
}
)json"_ustr;

    dispatchCommand(mxComponent, u".uno:TransformDocumentStructure"_ustr,
                    { comphelper::makePropertyValue(u"DataJson"_ustr, aJsonClamp) });

    CPPUNIT_ASSERT_EQUAL(u"clamped"_ustr, getSlideTitle(2));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testSlideCommandDeleteSlideKeepsOnlySlide)
{
    // Deleting is refused when the deck has a single slide, so a transform
    // cannot leave an empty document behind.
    createSdImpressDoc();

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), pImpressDocument->getDrawPages()->getCount());

    static constexpr OUString aJson = uR"json(
{
    "Transforms": {
        "SlideCommands": [
            {"DeleteSlide": 0}
        ]
    }
}
)json"_ustr;

    dispatchCommand(mxComponent, u".uno:TransformDocumentStructure"_ustr,
                    { comphelper::makePropertyValue(u"DataJson"_ustr, aJson) });

    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), pImpressDocument->getDrawPages()->getCount());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testSlideCommandMarkObject)
{
    // MarkObject selects a shape on the current slide and UnMarkObject
    // releases it again.
    createSdImpressDoc();

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();

    static constexpr OUString aJsonMark = uR"json(
{
    "Transforms": {
        "SlideCommands": [
            {"MarkObject": 0}
        ]
    }
}
)json"_ustr;

    dispatchCommand(mxComponent, u".uno:TransformDocumentStructure"_ustr,
                    { comphelper::makePropertyValue(u"DataJson"_ustr, aJsonMark) });

    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1),
                         pView->GetMarkedObjectList().GetMarkCount());

    static constexpr OUString aJsonUnMark = uR"json(
{
    "Transforms": {
        "SlideCommands": [
            {"UnMarkObject": 0}
        ]
    }
}
)json"_ustr;

    dispatchCommand(mxComponent, u".uno:TransformDocumentStructure"_ustr,
                    { comphelper::makePropertyValue(u"DataJson"_ustr, aJsonUnMark) });

    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0),
                         pView->GetMarkedObjectList().GetMarkCount());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testSlideCommandEditTextObject)
{
    // EditTextObject edits inside a shape's existing text: SelectText picks a
    // slice and an insert overwrites just that slice, leaving the rest alone.
    createSdImpressDoc();

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);

    static constexpr OUString aJson = uR"json(
{
    "Transforms": {
        "SlideCommands": [
            {"ChangeLayoutByName": "AUTOLAYOUT_TITLE_CONTENT"},
            {"SetText.0": "Hello World"},
            {"EditTextObject.0": [
                {"SelectText": [0, 0, 0, 5]},
                {"InsertText": "Howdy"}
            ]}
        ]
    }
}
)json"_ustr;

    dispatchCommand(mxComponent, u".uno:TransformDocumentStructure"_ustr,
                    { comphelper::makePropertyValue(u"DataJson"_ustr, aJson) });

    SdPage* pPage = pImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);
    SdrObject* pObj = pPage->GetObj(0);
    CPPUNIT_ASSERT(pObj);
    CPPUNIT_ASSERT(pObj->IsSdrTextObj());
    SdrTextObj* pTextObj = static_cast<SdrTextObj*>(pObj);
    CPPUNIT_ASSERT(pTextObj->GetOutlinerParaObject());
    // The insert replaces the selected "Hello", not the whole text.
    CPPUNIT_ASSERT_EQUAL(u"Howdy World"_ustr,
                         pTextObj->GetOutlinerParaObject()->GetTextObject().GetText(0));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testSlideCommandInsertImageAtKeepsView)
{
    // InsertImageAt addresses slide and object in the command key itself: the
    // image lands on that slide while the view keeps showing the slide it was
    // on.
    createSdImpressDoc();

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);

    // A second slide whose content placeholder the image will replace. The
    // view stays on the first slide because no command after the insert moves
    // it.
    static constexpr OUString aJsonInsert = uR"json(
{
    "Transforms": {
        "SlideCommands": [
            {"InsertMasterSlide": 0}
        ]
    }
}
)json"_ustr;

    dispatchCommand(mxComponent, u".uno:TransformDocumentStructure"_ustr,
                    { comphelper::makePropertyValue(u"DataJson"_ustr, aJsonInsert) });
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), pImpressDocument->getDrawPages()->getCount());

    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    const SdrPage* pShownBefore = pView->GetSdrPageView()->GetPage();

    OUString aImageURL = createFileURL(u"TestImage1.png");
    OUString aJson = "{ \"Transforms\": { \"SlideCommands\": ["
                     "{ \"InsertImageAt.1.1\": \""
                     + aImageURL + "\" } ] } }";

    dispatchCommand(mxComponent, u".uno:TransformDocumentStructure"_ustr,
                    { comphelper::makePropertyValue(u"DataJson"_ustr, aJson) });

    SdPage* pPage1 = pImpressDocument->GetDoc()->GetSdPage(1, PageKind::Standard);
    SdrObject* pObj = pPage1->GetObj(1);
    CPPUNIT_ASSERT(pObj);
    CPPUNIT_ASSERT_EQUAL(SdrObjKind::Graphic, pObj->GetObjIdentifier());
    // The view did not navigate to the slide the image was placed on.
    CPPUNIT_ASSERT_EQUAL(pShownBefore, static_cast<const SdrPage*>(pView->GetSdrPageView()->GetPage()));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf111522)
{
    // Load the document and create two new windows.
    createSdImpressDoc("tdf111522.odp");
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();
    pViewShell->GetViewFrame()->GetDispatcher()->Execute(SID_NEWWINDOW, SfxCallMode::SYNCHRON);
    sd::ViewShell* pViewShell1 = pImpressDocument->GetDocShell()->GetViewShell();
    pViewShell->GetViewFrame()->GetDispatcher()->Execute(SID_NEWWINDOW, SfxCallMode::SYNCHRON);
    sd::ViewShell* pViewShell2 = pImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT(pViewShell1 != pViewShell2);

    // Have slide 1 in window 1, slide 2 in window 2.
    SfxRequest aRequest(*pViewShell2->GetViewFrame(), SID_SWITCHPAGE);
    aRequest.AppendItem(SfxUInt32Item(ID_VAL_WHATPAGE, 1));
    aRequest.AppendItem(
        SfxUInt32Item(ID_VAL_WHATKIND, static_cast<sal_uInt32>(PageKind::Standard)));
    pViewShell2->ExecuteSlot(aRequest);

    // Start text edit in window 1.
    SdPage* pPage1 = pViewShell1->GetActualPage();
    SdrObject* pShape1 = pPage1->GetObj(0);
    SdrView* pView1 = pViewShell1->GetView();
    pView1->MarkObj(pShape1, pView1->GetSdrPageView());
    pView1->SdrBeginTextEdit(pShape1);
    CPPUNIT_ASSERT(pView1->IsTextEdit());

    // Move the shape in window 2 & undo.
    SdPage* pPage2 = pViewShell2->GetActualPage();
    CPPUNIT_ASSERT(pPage1 != pPage2);
    SdrObject* pShape2 = pPage2->GetObj(0);
    SdrView* pView2 = pViewShell2->GetView();
    pView2->MarkObj(pShape2, pView2->GetSdrPageView());
    pView2->MoveMarkedObj(Size(1, 1), /*bCopy=*/false);
    // Without the accompanying fix in place, this test would have failed with an assertion failure
    // in SdrObjEditView::SdrEndTextEdit() as mpOldTextEditUndoManager was not nullptr.
    pViewShell2->GetViewFrame()->GetDispatcher()->Execute(SID_UNDO, SfxCallMode::SYNCHRON);

    // Rotate the shape in window 2 & undo.
    pView2->MarkObj(pShape2, pView2->GetSdrPageView());
    pView2->RotateMarkedObj(pShape2->GetLastBoundRect().Center(), /*nAngle=*/45_deg100);
    // Without the accompanying fix in place, this test would have failed with an assertion failure
    // in SdrObjEditView::SdrEndTextEdit() as mpOldTextEditUndoManager was not nullptr.
    pViewShell2->GetViewFrame()->GetDispatcher()->Execute(SID_UNDO, SfxCallMode::SYNCHRON);

    // Start text edit in window 2.
    // tdf#125824
    pView2->MarkObj(pShape2, pView2->GetSdrPageView());
    pView2->SdrBeginTextEdit(pShape2);
    CPPUNIT_ASSERT(pView2->IsTextEdit());
    // Write 'test' inside the shape
    SfxStringItem aInputString(SID_ATTR_CHAR, u"test"_ustr);
    pViewShell2->GetViewFrame()->GetDispatcher()->ExecuteList(SID_ATTR_CHAR, SfxCallMode::SYNCHRON,
                                                              { &aInputString });
    CPPUNIT_ASSERT(pView2->GetTextEditObject());
    EditView& rEditView = pView2->GetTextEditOutlinerView()->GetEditView();
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(4), rEditView.GetSelection().start.nIndex);
    pView2->SdrEndTextEdit();
    // Without the accompanying fix in place, this test would have failed with an assertion failure
    // in SdrObjEditView::SdrEndTextEdit() as mpOldTextEditUndoManager was not nullptr.
    pViewShell2->GetViewFrame()->GetDispatcher()->Execute(SID_UNDO, SfxCallMode::SYNCHRON);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf126197)
{
    // Load the document and create two new windows.
    createSdImpressDoc("tdf126197.odp");
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();
    pViewShell->GetViewFrame()->GetDispatcher()->Execute(SID_NEWWINDOW, SfxCallMode::SYNCHRON);
    sd::ViewShell* pViewShell1 = pImpressDocument->GetDocShell()->GetViewShell();
    pViewShell->GetViewFrame()->GetDispatcher()->Execute(SID_NEWWINDOW, SfxCallMode::SYNCHRON);
    sd::ViewShell* pViewShell2 = pImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT(pViewShell1 != pViewShell2);

    // Start text edit in window 1.
    SdPage* pPage1 = pViewShell1->GetActualPage();
    SdrObject* pShape1 = pPage1->GetObj(0);
    SdrView* pView1 = pViewShell1->GetView();
    pView1->MarkObj(pShape1, pView1->GetSdrPageView());
    pView1->SdrBeginTextEdit(pShape1);
    CPPUNIT_ASSERT(pView1->IsTextEdit());

    SdPage* pPage2 = pViewShell2->GetActualPage();
    CPPUNIT_ASSERT_EQUAL(pPage1, pPage2);
    SdrObject* pShape2 = pPage2->GetObj(0);
    CPPUNIT_ASSERT_EQUAL(pShape1, pShape2);
    SdrView* pView2 = pViewShell2->GetView();
    pView2->MarkObj(pShape2, pView2->GetSdrPageView());

    // Without the accompanying fix in place, this test would have failed with an assertion failure
    // in SdrObjEditView::SdrEndTextEdit()
    pViewShell2->GetViewFrame()->GetDispatcher()->Execute(SID_DELETE, SfxCallMode::SYNCHRON);
}

// One window edits a text on the first slide. A second window copies the second slide, and the
// first window keeps editing its text. When the second window copies the first slide, the first
// window ends its text edit, so the copy has the text typed so far.
CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testSlideCopyEndsTextEditOnlyOnCopiedSlide)
{
    createSdImpressDoc("tdf126197.odp");
    dispatchCommand(mxComponent, u".uno:DuplicatePage"_ustr, {});
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(2), pDoc->GetSdPageCount(PageKind::Standard));
    SdPage* pPage1 = pDoc->GetSdPage(0, PageKind::Standard);
    SdPage* pPage2 = pDoc->GetSdPage(1, PageKind::Standard);

    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();
    pViewShell->GetViewFrame()->GetDispatcher()->Execute(SID_NEWWINDOW, SfxCallMode::SYNCHRON);
    sd::ViewShell* pViewShell1 = pImpressDocument->GetDocShell()->GetViewShell();
    pViewShell->GetViewFrame()->GetDispatcher()->Execute(SID_NEWWINDOW, SfxCallMode::SYNCHRON);
    sd::ViewShell* pViewShell2 = pImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT(pViewShell1 != pViewShell2);

    // The first window edits the text of the shape on the first slide.
    static_cast<sd::DrawViewShell*>(pViewShell1)->SwitchPage(0);
    CPPUNIT_ASSERT_EQUAL(pPage1, pViewShell1->GetActualPage());
    SdrView* pView1 = pViewShell1->GetView();
    SdrObject* pShape1 = pPage1->GetObj(0);
    pView1->MarkObj(pShape1, pView1->GetSdrPageView());
    pView1->SdrBeginTextEdit(pShape1);
    CPPUNIT_ASSERT(pView1->IsTextEdit());

    // The second window copies the second slide.
    sd::slidesorter::SlideSorterViewShell* pSlideSorterViewShell2 = getSlideSorterViewShell();
    CPPUNIT_ASSERT(pView1->IsTextEdit());
    sd::slidesorter::controller::PageSelector& rSelector2
        = pSlideSorterViewShell2->GetSlideSorter().GetController().GetPageSelector();
    rSelector2.DeselectAllPages();
    rSelector2.SelectPage(pPage2);
    pViewShell2->GetViewFrame()->GetDispatcher()->Execute(SID_COPY_SLIDE, SfxCallMode::SYNCHRON);

    // This failed: the first window left text edit.
    CPPUNIT_ASSERT(pView1->IsTextEdit());

    // The second window copies the first slide.
    rSelector2.DeselectAllPages();
    rSelector2.SelectPage(pPage1);
    pViewShell2->GetViewFrame()->GetDispatcher()->Execute(SID_COPY_SLIDE, SfxCallMode::SYNCHRON);
    CPPUNIT_ASSERT(!pView1->IsTextEdit());
}

// One window edits the notes of the first slide in the Notes view. A second window copies the
// second slide, and the first window keeps editing. When the second window copies or deletes the
// first slide, the first window ends its text edit, because its notes page goes with the slide.
CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testSlideCopyAndDeleteEndTextEditOnNotesOfSelectedSlide)
{
    createSdImpressDoc();
    dispatchCommand(mxComponent, u".uno:DuplicatePage"_ustr, {});
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(2), pDoc->GetSdPageCount(PageKind::Standard));
    SdPage* pPage1 = pDoc->GetSdPage(0, PageKind::Standard);
    SdPage* pPage2 = pDoc->GetSdPage(1, PageKind::Standard);
    SdPage* pNotesPage1 = pDoc->GetSdPage(0, PageKind::Notes);
    SdrObject* pNotesObject1 = pNotesPage1->GetPresObj(PresObjKind::Notes);
    CPPUNIT_ASSERT(pNotesObject1);

    // The first window edits the notes of the first slide.
    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();
    pViewShell->GetViewFrame()->GetDispatcher()->Execute(SID_NEWWINDOW, SfxCallMode::SYNCHRON);
    pImpressDocument->GetDocShell()->GetViewShell()->GetViewFrame()->GetDispatcher()->Execute(
        SID_NOTES_MODE, SfxCallMode::SYNCHRON);
    Scheduler::ProcessEventsToIdle();
    auto pViewShell1
        = dynamic_cast<sd::DrawViewShell*>(pImpressDocument->GetDocShell()->GetViewShell());
    CPPUNIT_ASSERT(pViewShell1);
    CPPUNIT_ASSERT_EQUAL(PageKind::Notes, pViewShell1->GetPageKind());
    pViewShell1->SwitchPage(0);
    CPPUNIT_ASSERT_EQUAL(pNotesPage1, pViewShell1->GetActualPage());
    SdrView* pView1 = pViewShell1->GetView();
    pView1->MarkObj(pNotesObject1, pView1->GetSdrPageView());
    pView1->SdrBeginTextEdit(pNotesObject1);
    CPPUNIT_ASSERT(pView1->IsTextEdit());

    // The second window copies the second slide.
    pViewShell->GetViewFrame()->GetDispatcher()->Execute(SID_NEWWINDOW, SfxCallMode::SYNCHRON);
    sd::ViewShell* pViewShell2 = pImpressDocument->GetDocShell()->GetViewShell();
    sd::slidesorter::SlideSorterViewShell* pSlideSorterViewShell2 = getSlideSorterViewShell();
    CPPUNIT_ASSERT(pView1->IsTextEdit());
    sd::slidesorter::controller::PageSelector& rSelector2
        = pSlideSorterViewShell2->GetSlideSorter().GetController().GetPageSelector();
    rSelector2.DeselectAllPages();
    rSelector2.SelectPage(pPage2);
    pViewShell2->GetViewFrame()->GetDispatcher()->Execute(SID_COPY_SLIDE, SfxCallMode::SYNCHRON);
    CPPUNIT_ASSERT(pView1->IsTextEdit());

    // The second window copies the first slide.
    rSelector2.DeselectAllPages();
    rSelector2.SelectPage(pPage1);
    pViewShell2->GetViewFrame()->GetDispatcher()->Execute(SID_COPY_SLIDE, SfxCallMode::SYNCHRON);
    // This failed: the first window stayed in text edit on the notes of the copied slide.
    CPPUNIT_ASSERT(!pView1->IsTextEdit());

    // The first window edits the notes again, and the second window deletes the first slide.
    pView1->MarkObj(pNotesObject1, pView1->GetSdrPageView());
    pView1->SdrBeginTextEdit(pNotesObject1);
    CPPUNIT_ASSERT(pView1->IsTextEdit());
    rSelector2.DeselectAllPages();
    rSelector2.SelectPage(pPage1);
    SfxRequest aDeleteRequest(*pViewShell2->GetViewFrame(), SID_DELETE_PAGE);
    pSlideSorterViewShell2->ExecuteSlot(aDeleteRequest);
    CPPUNIT_ASSERT(!pView1->IsTextEdit());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf124708)
{
    createSdImpressDoc("tdf124708.ppt");

    dispatchCommand(mxComponent, u".uno:NextPage"_ustr, {});

    checkCurrentPageNumber(2);

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(16), pActualPage->GetObjCount());

    dispatchCommand(mxComponent, u".uno:SelectAll"_ustr, {});

    // Without the fix in place, this test would have crashed here
    dispatchCommand(mxComponent, u".uno:Delete"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0), pActualPage->GetObjCount());

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(16), pActualPage->GetObjCount());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf159666)
{
    createSdDrawDoc("tdf159666.odg");

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(12), pActualPage->GetObjCount());

    // Without the fix in place, this test would have crashed here
    dispatchCommand(mxComponent, u".uno:SelectAll"_ustr, {});

    dispatchCommand(mxComponent, u".uno:Delete"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0), pActualPage->GetObjCount());

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(12), pActualPage->GetObjCount());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf143412)
{
    createSdImpressDoc();

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();

    SdPage* pActualPage = pViewShell->GetActualPage();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), pActualPage->GetObjCount());

    OUString aImageURL = createFileURL(u"tdf143412.svg");
    cpo::uno::Sequence<beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"FileName"_ustr, cpo::uno::Any(aImageURL) },
    }));
    dispatchCommand(mxComponent, u".uno:InsertGraphic"_ustr, aArgs);

    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), pActualPage->GetObjCount());

    // Without the fix in place, this test would have crashed
    // Check that converting an image to the different options doesn't crash

    dispatchCommand(mxComponent, u".uno:ChangeBezier"_ustr, {});

    dispatchCommand(mxComponent, u".uno:ChangePolygon"_ustr, {});

    dispatchCommand(mxComponent, u".uno:convert_to_contour"_ustr, {});

    dispatchCommand(mxComponent, u".uno:ConvertInto3D"_ustr, {});

    dispatchCommand(mxComponent, u".uno:ConvertInto3DLatheFast"_ustr, {});

    dispatchCommand(mxComponent, u".uno:ConvertIntoBitmap"_ustr, {});

    dispatchCommand(mxComponent, u".uno:ConvertIntoMetaFile"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), pActualPage->GetObjCount());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf155211_dashed_line)
{
    createSdImpressDoc();

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();

    SdPage* pActualPage = pViewShell->GetActualPage();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), pActualPage->GetObjCount());

    OUString aImageURL = createFileURL(u"tdf155211_dashed_line.svg");
    cpo::uno::Sequence<beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"FileName"_ustr, cpo::uno::Any(aImageURL) },
    }));
    dispatchCommand(mxComponent, u".uno:InsertGraphic"_ustr, aArgs);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), pActualPage->GetObjCount());

    // split the (auto-selected) svg
    dispatchCommand(mxComponent, u".uno:Break"_ustr, {});

    SdrObject* pObject = pActualPage->GetObj(2);
    const XLineStyleItem& rStyleItem = pObject->GetMergedItem(XATTR_LINESTYLE);
    // tdf#115162: Without the fix in place, this test would have failed with
    // - Expected: 2 (LineStyle_DASH)
    // - Actual  : 1 (LineStyle_SOLID)
    CPPUNIT_ASSERT_EQUAL(drawing::LineStyle_DASH, rStyleItem.GetValue());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf169813_prevent_unintended_dashed_line)
{
    createSdImpressDoc();

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();

    SdPage* pActualPage = pViewShell->GetActualPage();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), pActualPage->GetObjCount());

    OUString aImageURL = createFileURL(u"tdf169813_prevent_unintended_dashed_line.svg");
    cpo::uno::Sequence<beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"FileName"_ustr, cpo::uno::Any(aImageURL) },
    }));
    dispatchCommand(mxComponent, u".uno:InsertGraphic"_ustr, aArgs);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), pActualPage->GetObjCount());

    // split the (auto-selected) svg
    dispatchCommand(mxComponent, u".uno:Break"_ustr, {});

    SdrObject* pObject = pActualPage->GetObj(3);
    const XLineStyleItem& rStyleItem = pObject->GetMergedItem(XATTR_LINESTYLE);
    // tdf#169813: Without the fix in place, this test would have failed with
    // - Expected: 0 (LineStyle_NONE)
    // - Actual  : 2 (LineStyle_DASH)
    CPPUNIT_ASSERT_EQUAL(drawing::LineStyle_NONE, rStyleItem.GetValue());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf162455)
{
    createSdImpressDoc();

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();

    SdPage* pActualPage = pViewShell->GetActualPage();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), pActualPage->GetObjCount());

    OUString aImageURL = createFileURL(u"tdf162455.svg");
    cpo::uno::Sequence<beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"FileName"_ustr, cpo::uno::Any(aImageURL) },
    }));
    dispatchCommand(mxComponent, u".uno:InsertGraphic"_ustr, aArgs);

    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), pActualPage->GetObjCount());

    // split the (auto-selected) svg up

    dispatchCommand(mxComponent, u".uno:Break"_ustr, {});

    // Get the newly created shape that has the text '100' in it
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(4, 0));
    uno::Reference<text::XTextRange> xParagraph1(getParagraphFromShape(0, xShape));
    uno::Reference<text::XTextRange> xRun(getRunFromParagraph(0, xParagraph1));
    CPPUNIT_ASSERT_EQUAL(u"100"_ustr, xRun->getString());

    uno::Reference<beans::XPropertySet> xPropSet1(xRun, uno::UNO_QUERY);
    double fFontSize1 = xPropSet1->getPropertyValue(u"CharHeight"_ustr).get<double>();

    /* before this fix the font sizes were way too small
      - Expected: 7.5
      - Actual  : 0.300000011920929 */
    CPPUNIT_ASSERT_DOUBLES_EQUAL(7.5, fFontSize1, 0.01);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testIncrementIndentCursorParagraphOnly)
{
    // Given a text box with three paragraphs and the cursor in the second one, with no
    // selection:
    createSdImpressDoc();
    auto* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    SdPage* pPage = pViewShell->GetActualPage();

    rtl::Reference<SdrRectObj> pRect
        = new SdrRectObj(pView->getSdrModelFromSdrView(), tools::Rectangle(1000, 1000, 9000, 9000));
    pPage->NbcInsertObject(pRect.get());

    pView->MarkObj(pRect.get(), pView->GetSdrPageView());
    Scheduler::ProcessEventsToIdle();
    typeString(pXImpressDocument, u"first");
    typeKey(pXImpressDocument, KEY_RETURN);
    typeString(pXImpressDocument, u"second");
    typeKey(pXImpressDocument, KEY_RETURN);
    typeString(pXImpressDocument, u"third");
    CPPUNIT_ASSERT(pView->IsTextEdit());

    OutlinerView* pOlView = pView->GetTextEditOutlinerView();
    CPPUNIT_ASSERT(pOlView);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), pOlView->GetOutliner().GetParagraphCount());
    pOlView->SetSelection(ESelection(1, 2));
    CPPUNIT_ASSERT(!pOlView->HasSelection());

    // When increasing the indent:
    dispatchCommand(mxComponent, u".uno:IncrementIndent"_ustr, {});

    // Then only the paragraph with the cursor is indented:
    pView->SdrEndTextEdit();
    const OutlinerParaObject* pOPO = pRect->GetOutlinerParaObject();
    CPPUNIT_ASSERT(pOPO);
    const EditTextObject& rText = pOPO->GetTextObject();
    auto getLeft = [&rText](sal_Int32 nPara) {
        const SvxLRSpaceItem* pItem = rText.GetParaAttribs(nPara).GetItem(EE_PARA_LRSPACE);
        return pItem ? pItem->ResolveLeft({}) : 0;
    };
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 0
    // - Actual  : 1000
    // i.e. every paragraph of the text box was indented.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), getLeft(0));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1000), getLeft(1));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), getLeft(2));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testParaspaceIncreaseCursorParagraphOnly)
{
    // Given a text box with three paragraphs and the cursor in the second one, with no
    // selection:
    createSdImpressDoc();
    auto* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    SdPage* pPage = pViewShell->GetActualPage();

    rtl::Reference<SdrRectObj> pRect
        = new SdrRectObj(pView->getSdrModelFromSdrView(), tools::Rectangle(1000, 1000, 9000, 9000));
    pPage->NbcInsertObject(pRect.get());

    pView->MarkObj(pRect.get(), pView->GetSdrPageView());
    Scheduler::ProcessEventsToIdle();
    typeString(pXImpressDocument, u"first");
    typeKey(pXImpressDocument, KEY_RETURN);
    typeString(pXImpressDocument, u"second");
    typeKey(pXImpressDocument, KEY_RETURN);
    typeString(pXImpressDocument, u"third");
    CPPUNIT_ASSERT(pView->IsTextEdit());

    OutlinerView* pOlView = pView->GetTextEditOutlinerView();
    CPPUNIT_ASSERT(pOlView);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), pOlView->GetOutliner().GetParagraphCount());
    pOlView->SetSelection(ESelection(1, 2));
    CPPUNIT_ASSERT(!pOlView->HasSelection());

    // When increasing the paragraph spacing:
    dispatchCommand(mxComponent, u".uno:ParaspaceIncrease"_ustr, {});

    // Then only the paragraph with the cursor gets more spacing:
    pView->SdrEndTextEdit();
    const OutlinerParaObject* pOPO = pRect->GetOutlinerParaObject();
    CPPUNIT_ASSERT(pOPO);
    const EditTextObject& rText = pOPO->GetTextObject();
    auto getUpper = [&rText](sal_Int32 nPara) -> sal_uInt16 {
        const SvxULSpaceItem* pItem = rText.GetParaAttribs(nPara).GetItem(EE_PARA_ULSPACE);
        return pItem ? pItem->GetUpper() : 0;
    };
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 0
    // - Actual  : 100
    // i.e. every paragraph of the text box got more spacing.
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(0), getUpper(0));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(100), getUpper(1));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(0), getUpper(2));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testSetHyperlinkKeepSelection)
{
    // Given an Impress doc with a rectangle shape, in text edit mode, with "f" typed and
    // selected:
    createSdImpressDoc();
    auto* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    SdPage* pPage = pViewShell->GetActualPage();

    rtl::Reference<SdrRectObj> pRect
        = new SdrRectObj(pView->getSdrModelFromSdrView(), tools::Rectangle(1000, 1000, 5000, 5000));
    pPage->NbcInsertObject(pRect.get());

    pView->MarkObj(pRect.get(), pView->GetSdrPageView());
    pView->SdrBeginTextEdit(pRect.get());
    CPPUNIT_ASSERT(pView->IsTextEdit());

    SfxStringItem aInputString(SID_ATTR_CHAR, u"f"_ustr);
    pViewShell->GetViewFrame()->GetDispatcher()->ExecuteList(SID_ATTR_CHAR, SfxCallMode::SYNCHRON,
                                                             { &aInputString });

    OutlinerView* pOlView = pView->GetTextEditOutlinerView();
    CPPUNIT_ASSERT(pOlView);
    pOlView->SetSelection(ESelection(0, 0, 0, 1));
    CPPUNIT_ASSERT(pOlView->HasSelection());

    // When dispatching .uno:SetHyperlink with Hyperlink.Text differing from the selection,
    // but marked as a hint:
    cpo::uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"Hyperlink.Text"_ustr, cpo::uno::Any(u"mytext"_ustr)),
        comphelper::makePropertyValue(u"Hyperlink.TextIsHint"_ustr, cpo::uno::Any(true)),
        comphelper::makePropertyValue(u"Hyperlink.URL"_ustr,
                                      cpo::uno::Any(u"http://www.example.com"_ustr)),
    };
    dispatchCommand(mxComponent, u".uno:SetHyperlink"_ustr, aArgs);

    // Then make sure the previously-selected character is preserved as the URL field's
    // displayed text, not replaced by Hyperlink.Text:
    pView->SdrEndTextEdit();
    const OutlinerParaObject* pOPO = pRect->GetOutlinerParaObject();
    CPPUNIT_ASSERT(pOPO);
    const SvxFieldData* pField
        = pOPO->GetTextObject().GetFieldData(0, 0, css::text::textfield::Type::URL);
    auto* pURLField = dynamic_cast<const SvxURLField*>(pField);
    CPPUNIT_ASSERT(pURLField);
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: f
    // - Actual  : mytext
    // i.e. the selected character was lost, the provided text hint was used.
    CPPUNIT_ASSERT_EQUAL(u"f"_ustr, pURLField->GetRepresentation());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf173709HyperlinkTitle)
{
    // Given a text box with a selected character:
    createSdImpressDoc();
    auto* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    SdPage* pPage = pViewShell->GetActualPage();
    rtl::Reference<SdrRectObj> pRect
        = new SdrRectObj(pView->getSdrModelFromSdrView(), tools::Rectangle(1000, 1000, 5000, 5000));
    pPage->NbcInsertObject(pRect.get());
    pView->MarkObj(pRect.get(), pView->GetSdrPageView());
    pView->SdrBeginTextEdit(pRect.get());
    SfxStringItem aInputString(SID_ATTR_CHAR, u"f"_ustr);
    SfxDispatcher* pDispatcher = pViewShell->GetViewFrame()->GetDispatcher();
    pDispatcher->ExecuteList(SID_ATTR_CHAR, SfxCallMode::SYNCHRON, { &aInputString });
    OutlinerView* pOlView = pView->GetTextEditOutlinerView();
    CPPUNIT_ASSERT(pOlView);
    pOlView->SetSelection(ESelection(0, 0, 0, 1));

    // When the Hyperlink dialog sets a link with a title:
    SvxHyperlinkItem aItem(SID_HYPERLINK_SETLINK);
    aItem.SetURL(u"https://example.org/"_ustr);
    aItem.SetName(u"f"_ustr);
    aItem.SetTitle(u"Example site"_ustr);
    aItem.SetInsertMode(HLINK_FIELD);
    pDispatcher->ExecuteList(SID_HYPERLINK_SETLINK, SfxCallMode::SYNCHRON, { &aItem });

    // Then the dialog shows the title when the link is edited again:
    pOlView->SetSelection(ESelection(0, 0, 0, 1));
    std::unique_ptr<SvxHyperlinkItem> pState;
    pViewShell->GetViewFrame()->GetBindings().QueryState(SID_HYPERLINK_GETLINK, pState);
    CPPUNIT_ASSERT(pState);
    // Without the accompanying fix in place, this test would have failed, the title was lost.
    CPPUNIT_ASSERT_EQUAL(u"Example site"_ustr, pState->GetTitle());
    CPPUNIT_ASSERT(pState->GetShowTitle());

    // And the URL field has the title:
    pView->SdrEndTextEdit();
    const OutlinerParaObject* pOPO = pRect->GetOutlinerParaObject();
    CPPUNIT_ASSERT(pOPO);
    auto* pURLField = dynamic_cast<const SvxURLField*>(
        pOPO->GetTextObject().GetFieldData(0, 0, css::text::textfield::Type::URL));
    CPPUNIT_ASSERT(pURLField);
    CPPUNIT_ASSERT_EQUAL(u"Example site"_ustr, pURLField->GetTitle());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf173709HyperlinkTitleOutline)
{
    // Given the outline view with a selected character:
    OutlinerView* pOutlinerView = createOutlineView({ u"f" });
    pOutlinerView->SetSelection(ESelection(0, 0, 0, 1));
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();

    // When the Hyperlink dialog sets a link with a title:
    SvxHyperlinkItem aItem(SID_HYPERLINK_SETLINK);
    aItem.SetURL(u"https://example.org/"_ustr);
    aItem.SetName(u"f"_ustr);
    aItem.SetTitle(u"Example site"_ustr);
    aItem.SetInsertMode(HLINK_FIELD);
    pViewShell->GetViewFrame()->GetDispatcher()->ExecuteList(SID_HYPERLINK_SETLINK,
                                                             SfxCallMode::SYNCHRON, { &aItem });

    // Then the URL field has the title:
    const std::optional<SvxFieldItem> oFieldItem = pOutlinerView->GetFieldAtSelection();
    CPPUNIT_ASSERT(oFieldItem);
    auto* pURLField = dynamic_cast<const SvxURLField*>(oFieldItem->GetField());
    CPPUNIT_ASSERT(pURLField);
    // Without the accompanying fix in place, this test would have failed, the title was lost.
    CPPUNIT_ASSERT_EQUAL(u"Example site"_ustr, pURLField->GetTitle());

    // And the dialog shows the title when the link is edited again:
    std::unique_ptr<SvxHyperlinkItem> pState;
    pViewShell->GetViewFrame()->GetBindings().QueryState(SID_HYPERLINK_GETLINK, pState);
    CPPUNIT_ASSERT(pState);
    CPPUNIT_ASSERT_EQUAL(u"Example site"_ustr, pState->GetTitle());
    CPPUNIT_ASSERT(pState->GetShowTitle());
}

static SdrObject* lcl_findTextBoxByText(const SdPage* pPage, std::u16string_view rText)
{
    for (size_t i = 0; i < pPage->GetObjCount(); ++i)
    {
        SdrObject* pObj = pPage->GetObj(i);
        const SdrTextObj* pTextObj = DynCastSdrTextObj(pObj);
        if (!pTextObj || !pTextObj->HasText())
            continue;
        const OutlinerParaObject* pOPO = pTextObj->GetOutlinerParaObject();
        if (pOPO && pOPO->GetTextObject().GetText(0) == rText)
            return pObj;
    }
    return nullptr;
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPasteTextboxBackground)
{
    // The textbox 'xxx' in the source has draw:fill="none" inherited from a
    // layout-specific named style ("Content_Outline_Normal-outline1") on its
    // master page, not from the auto-style on the frame itself. Copying it
    // into a different document used to drop the inherited fill: the
    // destination's style pool had no "Content_Outline_Normal-outline1", so
    // AttributeProperties' by-name lookup returned null and the clone fell
    // through to applyDefaultStyleSheetFromSdrModel(), giving the pasted
    // shape a solid (white) background.
    //
    // Hold the source via mxComponent2 so it stays alive while we open the
    // destination via mxComponent.
    mxComponent2 = loadFromDesktop(createFileURL(u"odp/paste-textbox-background.odp"),
                                   u"com.sun.star.presentation.PresentationDocument"_ustr);
    CPPUNIT_ASSERT(mxComponent2.is());

    auto* pSrcImpress = dynamic_cast<SdXImpressDocument*>(mxComponent2.get());
    CPPUNIT_ASSERT(pSrcImpress);
    sd::ViewShell* pSrcViewShell = pSrcImpress->GetDocShell()->GetViewShell();
    SdPage* pSrcPage = pSrcViewShell->GetActualPage();

    SdrObject* pSrcTextBox = lcl_findTextBoxByText(pSrcPage, u"xxx");
    CPPUNIT_ASSERT_MESSAGE("source textbox 'xxx' not found", pSrcTextBox);

    // The source's effective fill is none, courtesy of the layout parent.
    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_NONE,
                         pSrcTextBox->GetMergedItem(XATTR_FILLSTYLE).GetValue());

    // Mark the textbox and copy via .uno:Copy. This goes through the
    // standard same-process clipboard path: View::DoCopy ->
    // CreateClipboardDataObject sets SdModule::pTransferClip and puts the
    // data on the system clipboard.
    SdrView* pSrcView = pSrcViewShell->GetView();
    pSrcView->UnmarkAllObj();
    pSrcView->MarkObj(pSrcTextBox, pSrcView->GetSdrPageView());
    dispatchCommand(mxComponent2, u".uno:Copy"_ustr, {});

    // Open a fresh destination - mxComponent2 stays untouched.
    createSdImpressDoc();
    auto* pDstImpress = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pDstImpress);
    sd::ViewShell* pDstViewShell = pDstImpress->GetDocShell()->GetViewShell();
    SdPage* pDstPage = pDstViewShell->GetActualPage();
    const size_t nDstObjsBefore = pDstPage->GetObjCount();

    // Paste in the destination. The destination's InsertData recognises
    // SdModule::pTransferClip as own data and goes through the same-process
    // branch, calling our View::Paste(SdrModel) override on the source's
    // intermediate model.
    shareClipboard(mxComponent2, mxComponent); // for Kit case
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(nDstObjsBefore + 1, pDstPage->GetObjCount());
    SdrObject* pDstShape = pDstPage->GetObj(nDstObjsBefore);

    // Without the fix in sd::View::Paste(const SdrModel&, ...) this would
    // be FillStyle_SOLID and the pasted shape would have a different
    // background.
    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_NONE,
                         pDstShape->GetMergedItem(XATTR_FILLSTYLE).GetValue());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPasteTextboxBackgroundCrossProcess)
{
    // Same scenario as testPasteTextboxBackground, but exercising the
    // cross-process path that online (coolwsd) uses. There the source kit
    // and the destination kit are different processes, so the destination
    // sees the clipboard data as a generic non-SdTransferable and goes
    // through InsertData's DRAWING import branch: SvxDrawingLayerImport
    // into a fresh SdDrawDocument, then Paste(rMod).
    //
    // Simulate that here by clearing SdModule::pTransferClip after the
    // copy, so the destination's InsertData no longer recognises the
    // transferable as own data.
    mxComponent2 = loadFromDesktop(createFileURL(u"odp/paste-textbox-background.odp"),
                                   u"com.sun.star.presentation.PresentationDocument"_ustr);
    CPPUNIT_ASSERT(mxComponent2.is());

    auto* pSrcImpress = dynamic_cast<SdXImpressDocument*>(mxComponent2.get());
    CPPUNIT_ASSERT(pSrcImpress);
    sd::ViewShell* pSrcViewShell = pSrcImpress->GetDocShell()->GetViewShell();
    SdPage* pSrcPage = pSrcViewShell->GetActualPage();

    SdrObject* pSrcTextBox = lcl_findTextBoxByText(pSrcPage, u"xxx");
    CPPUNIT_ASSERT_MESSAGE("source textbox 'xxx' not found", pSrcTextBox);
    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_NONE,
                         pSrcTextBox->GetMergedItem(XATTR_FILLSTYLE).GetValue());

    SdrView* pSrcView = pSrcViewShell->GetView();
    pSrcView->UnmarkAllObj();
    pSrcView->MarkObj(pSrcTextBox, pSrcView->GetSdrPageView());
    dispatchCommand(mxComponent2, u".uno:Copy"_ustr, {});

    // Make the destination see the transferable as foreign: this drops it
    // into the DRAWING-import branch of InsertData, the same one online
    // takes when the source kit is a different process.
    SdModule::get()->pTransferClip = nullptr;

    createSdImpressDoc();
    auto* pDstImpress = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pDstImpress);
    sd::ViewShell* pDstViewShell = pDstImpress->GetDocShell()->GetViewShell();
    SdPage* pDstPage = pDstViewShell->GetActualPage();
    const size_t nDstObjsBefore = pDstPage->GetObjCount();

    shareClipboard(mxComponent2, mxComponent); // for Kit case
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(nDstObjsBefore + 1, pDstPage->GetObjCount());
    SdrObject* pDstShape = pDstPage->GetObj(nDstObjsBefore);

    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_NONE,
                         pDstShape->GetMergedItem(XATTR_FILLSTYLE).GetValue());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPasteSpreadsheetRangeFitsOnSlide)
{
    // Given a clipboard with a cell range as a spreadsheet copies it into RTF: 12 columns of 4 cm
    // and 40 rows of 10pt text, much wider and taller than a slide.
    OStringBuffer aRtf("{\\rtf\\ansi{\\fonttbl{\\f0\\fswiss Liberation Sans;}}{\n");
    for (int nRow = 0; nRow < 40; ++nRow)
    {
        aRtf.append("\\trowd\\trgaph30\\trleft-30\\trrh256");
        for (int nColumn = 1; nColumn <= 12; ++nColumn)
            aRtf.append("\\clvertalb\\cellx" + OString::number(nColumn * 2268));
        aRtf.append("\\pard\\plain\\intbl\n");
        for (int nColumn = 0; nColumn < 12; ++nColumn)
            aRtf.append("\\f0\\fs20\\ql Cell " + OString::number(nRow * 12 + nColumn) + "\\cell");
        aRtf.append("\\row\n");
    }
    aRtf.append("}\n}");
    rtl::Reference<TransferDataContainer> xTransferable(new TransferDataContainer);
    xTransferable->CopyByteString(SotClipboardFormatId::RTF, aRtf.makeStringAndClear());

    createSdImpressDoc();
    sd::ViewShell* pViewShell = getSdDocShell()->GetViewShell();
    if (comphelper::COKit::isActive())
        pViewShell->GetActiveWindow()->SetClipboard(GetSystemClipboard());
    xTransferable->CopyToClipboard(pViewShell->GetActiveWindow()->GetClipboard());
    SdPage* pPage = pViewShell->GetActualPage();
    const size_t nObjectsBefore = pPage->GetObjCount();

    // When the range is pasted onto the slide:
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});

    // Then it becomes a table that lies entirely on the slide.
    CPPUNIT_ASSERT_EQUAL(nObjectsBefore + 1, pPage->GetObjCount());
    auto pTable = dynamic_cast<sdr::table::SdrTableObj*>(pPage->GetObj(nObjectsBefore));
    CPPUNIT_ASSERT(pTable);
    const tools::Rectangle aSlide(Point(0, 0), pPage->GetSize());
    const tools::Rectangle aTable = pTable->GetSnapRect();
    CPPUNIT_ASSERT_MESSAGE(
        OString("table " + aTable.toString() + " is outside the slide " + aSlide.toString())
            .getStr(),
        aSlide.Contains(aTable));

    // The columns keep their equal widths, and the text shrinks with the table.
    uno::Reference<table::XColumnRowRange> xTable(pTable->getTable(), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xFirstColumn(xTable->getColumns()->getByIndex(0),
                                                     uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xLastColumn(xTable->getColumns()->getByIndex(11),
                                                    uno::UNO_QUERY_THROW);
    const sal_Int32 nFirstWidth = xFirstColumn->getPropertyValue(u"Width"_ustr).get<sal_Int32>();
    CPPUNIT_ASSERT_DOUBLES_EQUAL(
        double(nFirstWidth), xLastColumn->getPropertyValue(u"Width"_ustr).get<sal_Int32>(), 2.0);
    uno::Reference<text::XTextRange> xCell(pTable->getTable()->getCellByPosition(0, 0),
                                           uno::UNO_QUERY_THROW);
    uno::Reference<container::XEnumerationAccess> xParagraphs(xCell->getText(),
                                                              uno::UNO_QUERY_THROW);
    uno::Reference<container::XEnumerationAccess> xPortions(
        xParagraphs->createEnumeration()->nextElement(), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xPortion(xPortions->createEnumeration()->nextElement(),
                                                 uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_LESS(10.0f, xPortion->getPropertyValue(u"CharHeight"_ustr).get<float>());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPasteWideSpreadsheetRangeFillsSlideWidth)
{
    // Given a slide with an even width, and a clipboard with a cell much wider than the slide:
    createSdImpressDoc();
    sd::ViewShell* pViewShell = getSdDocShell()->GetViewShell();
    SdrPage* pPage = pViewShell->GetActualPage();
    pPage->SetSize(Size(28000, 21000));

    rtl::Reference<TransferDataContainer> xTransferable(new TransferDataContainer);
    xTransferable->CopyByteString(SotClipboardFormatId::RTF,
                                  "{\\rtf\\ansi{\\fonttbl{\\f0\\fswiss Liberation Sans;}}{\n"
                                  "\\trowd\\trgaph30\\trleft0\\trrh256\\clvertalb\\cellx30000\n"
                                  "\\pard\\plain\\intbl\\f0\\fs20\\ql Cell\\cell\\row\n}\n}"_ostr);
    if (comphelper::COKit::isActive())
        pViewShell->GetActiveWindow()->SetClipboard(GetSystemClipboard());
    xTransferable->CopyToClipboard(pViewShell->GetActiveWindow()->GetClipboard());
    const size_t nObjectsBefore = pPage->GetObjCount();

    // When it is pasted onto the slide:
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});

    // Then the table spans the slide exactly from its left to its right edge.
    CPPUNIT_ASSERT_EQUAL(nObjectsBefore + 1, pPage->GetObjCount());
    auto* pTable = dynamic_cast<sdr::table::SdrTableObj*>(pPage->GetObj(nObjectsBefore));
    CPPUNIT_ASSERT(pTable);
    const tools::Rectangle aTable = pTable->GetSnapRect();
    CPPUNIT_ASSERT_EQUAL(tools::Long(28000), aTable.GetWidth());
    // Without the fix in place, this test would have failed with
    // - Expected: 0
    // - Actual  : 1
    CPPUNIT_ASSERT_EQUAL(tools::Long(0), aTable.Left());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPasteFromOtherDocumentKeepsSlidePosition)
{
    // A shape pasted from another presentation lands where it was on its own slide, the same as
    // a copy within one document does, wherever the destination view happens to look.
    mxComponent2 = loadFromDesktop(createFileURL(u"odp/paste-textbox-background.odp"),
                                   u"com.sun.star.presentation.PresentationDocument"_ustr);
    CPPUNIT_ASSERT(mxComponent2.is());

    auto* pSrcImpress = dynamic_cast<SdXImpressDocument*>(mxComponent2.get());
    CPPUNIT_ASSERT(pSrcImpress);
    sd::ViewShell* pSrcViewShell = pSrcImpress->GetDocShell()->GetViewShell();
    SdPage* pSrcPage = pSrcViewShell->GetActualPage();

    SdrObject* pSrcTextBox = lcl_findTextBoxByText(pSrcPage, u"xxx");
    CPPUNIT_ASSERT_MESSAGE("source textbox 'xxx' not found", pSrcTextBox);
    const tools::Rectangle aSrcRect = pSrcTextBox->GetSnapRect();

    SdrView* pSrcView = pSrcViewShell->GetView();
    pSrcView->UnmarkAllObj();
    pSrcView->MarkObj(pSrcTextBox, pSrcView->GetSdrPageView());
    dispatchCommand(mxComponent2, u".uno:Copy"_ustr, {});

    // Make the destination see the clipboard as foreign, the cross-process
    // path online takes, so the paste goes through View::Paste(SdrModel).
    SdModule::get()->pTransferClip = nullptr;

    createSdImpressDoc();
    auto* pDstImpress = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pDstImpress);
    sd::ViewShell* pDstViewShell = pDstImpress->GetDocShell()->GetViewShell();
    SdPage* pDstPage = pDstViewShell->GetActualPage();
    const size_t nDstObjsBefore = pDstPage->GetObjCount();

    shareClipboard(mxComponent2, mxComponent); // for Kit case
    {
        comphelper::COKit::setActive(true);
        comphelper::ScopeGuard aKitGuard([] { comphelper::COKit::setActive(false); });
        // The kit knows where the client looks, in twips. A small area at the page origin is far
        // from the source position, so a paste centred on the view would show up clearly.
        pDstViewShell->GetViewShellBase().setKitVisibleArea(
            tools::Rectangle(Point(0, 0), Size(2000, 2000)));
        dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});
    }

    CPPUNIT_ASSERT_EQUAL(nDstObjsBefore + 1, pDstPage->GetObjCount());
    SdrObject* pDstShape = pDstPage->GetObj(nDstObjsBefore);

    CPPUNIT_ASSERT_EQUAL(aSrcRect, pDstShape->GetSnapRect());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testSelectedSlideCountAfterSlideRemoval)
{
    // Given a presentation with two slides, both selected in the slide sorter:
    createSdImpressDoc();
    dispatchCommand(mxComponent, u".uno:DuplicatePage"_ustr, {});
    SdDrawDocument* pDoc = dynamic_cast<SdXImpressDocument*>(mxComponent.get())->GetDoc();
    sd::slidesorter::controller::PageSelector& rSelector
        = getSlideSorterViewShell()->GetSlideSorter().GetController().GetPageSelector();
    rSelector.SelectAllPages();
    CPPUNIT_ASSERT_EQUAL(2, rSelector.GetSelectedPageCount());

    // When the second slide is removed through the API:
    uno::Reference<drawing::XDrawPages> xPages
        = mxComponent.queryThrow<drawing::XDrawPagesSupplier>()->getDrawPages();
    xPages->remove(uno::Reference<drawing::XDrawPage>(xPages->getByIndex(1), uno::UNO_QUERY_THROW));

    // Then only the slide that is left counts as selected:
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(1), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT(rSelector.IsPageSelected(0));
    CPPUNIT_ASSERT_EQUAL(1, rSelector.GetSelectedPageCount());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPasteBesideTheOriginal)
{
    // Given a presentation with a shape on its slide:
    createSdImpressDoc("odp/4-3.odp");
    auto pImpress = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pImpress->GetDocShell()->GetViewShell();
    SdPage* pPage = pViewShell->GetActualPage();
    SdrObject* pOriginal = pPage->GetObj(0);
    const tools::Rectangle aOriginal = pOriginal->GetSnapRect();
    const size_t nBefore = pPage->GetObjCount();

    // When copying the shape and pasting it twice on the same slide:
    SdrView* pView = pViewShell->GetView();
    pView->UnmarkAllObj();
    pView->MarkObj(pOriginal, pView->GetSdrPageView());
    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});

    // Then each copy lands 2.5 mm further down and to the right, so none of them hides another.
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 250
    // - Actual  : 0
    // i.e. the copy lay exactly over the original.
    CPPUNIT_ASSERT_EQUAL(nBefore + 2, pPage->GetObjCount());
    const tools::Rectangle aFirst = pPage->GetObj(nBefore)->GetSnapRect();
    const tools::Rectangle aSecond = pPage->GetObj(nBefore + 1)->GetSnapRect();
    CPPUNIT_ASSERT_EQUAL(aOriginal.GetSize(), aFirst.GetSize());
    CPPUNIT_ASSERT_EQUAL(tools::Long(250), aFirst.Left() - aOriginal.Left());
    CPPUNIT_ASSERT_EQUAL(tools::Long(250), aFirst.Top() - aOriginal.Top());
    CPPUNIT_ASSERT_EQUAL(tools::Long(500), aSecond.Left() - aOriginal.Left());
    CPPUNIT_ASSERT_EQUAL(tools::Long(500), aSecond.Top() - aOriginal.Top());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testSlidePasteSizeMismatch)
{
    // Given a 4:3 presentation, with the first slide selected:
    createSdImpressDoc("odp/4-3.odp");
    sd::slidesorter::controller::SlideSorterController& rSrcCtl
        = getSlideSorterViewShell()->GetSlideSorter().GetController();
    auto pSrcImpress = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdPage* pSrcFirst = pSrcImpress->GetDoc()->GetSdPage(0, PageKind::Standard);
    rSrcCtl.GetPageSelector().DeselectAllPages();
    rSrcCtl.GetPageSelector().SelectPage(pSrcFirst);

    // When copying that slide and pasting it into a 16:9 presentation:
    rSrcCtl.GetClipboard().DoCopy();
    // Disable internal paste to hit the clipboard save + load code-path.
    SdModule::get()->pTransferClip = nullptr;
    mxComponent2 = loadFromDesktop(createFileURL(u"odp/16-9.odp"),
                                   u"com.sun.star.presentation.PresentationDocument"_ustr);
    auto* pDstImpress = dynamic_cast<SdXImpressDocument*>(mxComponent2.get());
    SdDrawDocument* pDstDoc = pDstImpress->GetDoc();
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(1), pDstDoc->GetSdPageCount(PageKind::Standard));
    sd::slidesorter::SlideSorterViewShell* pDstSSVS = getSlideSorterViewShell(mxComponent2);
    sd::slidesorter::controller::SlideSorterController& rDstCtl
        = pDstSSVS->GetSlideSorter().GetController();
    SdPage* pDstLast = pDstDoc->GetSdPage(0, PageKind::Standard);
    rDstCtl.GetPageSelector().DeselectAllPages();
    rDstCtl.GetPageSelector().SelectPage(pDstLast);
    shareClipboard(mxComponent, mxComponent2); // for Kit case
    rDstCtl.GetClipboard().PasteSlidesFromSystemClipboard();

    // Then make sure paste results in 2 slides:
    sal_uInt16 nActualPageCount = pDstDoc->GetSdPageCount(PageKind::Standard);
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 2
    // - Actual  : 1
    // i.e. an unexpected non-async dialog popped up, which gets cancelled in silent mode, so the
    // paste fails.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(2), nActualPageCount);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testCopiedSlidesPasteFromTheirHtml)
{
    // The Kit does not offer copied slides as HTML
    if (comphelper::COKit::isActive())
        return;

    // Given a presentation with its first slide selected in the slide sorter:
    createSdImpressDoc("odp/4-3.odp");
    sd::slidesorter::controller::SlideSorterController& rSrcCtl
        = getSlideSorterViewShell()->GetSlideSorter().GetController();
    auto pSrcImpress = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    rSrcCtl.GetPageSelector().DeselectAllPages();
    rSrcCtl.GetPageSelector().SelectPage(pSrcImpress->GetDoc()->GetSdPage(0, PageKind::Standard));

    // When copying the slide, the clipboard offers HTML that carries the slide:
    rSrcCtl.GetClipboard().DoCopy();
    uno::Reference<datatransfer::XTransferable> xCopied(SdModule::get()->pTransferClip);
    datatransfer::DataFlavor aHtmlFlavor;
    SotExchange::GetFormatDataFlavor(SotClipboardFormatId::HTML, aHtmlFlavor);
    // Without the accompanying fix in place, this test would have failed here, because a copy of
    // slides offered no HTML.
    CPPUNIT_ASSERT(xCopied->isDataFlavorSupported(aHtmlFlavor));
    uno::Sequence<sal_Int8> aHtmlBytes;
    xCopied->getTransferData(aHtmlFlavor) >>= aHtmlBytes;
    const std::string_view aHtml(reinterpret_cast<const char*>(aHtmlBytes.getConstArray()),
                                 aHtmlBytes.getLength());
    static constexpr std::string_view aPrefix = "data-coolxml=\"";
    const size_t nStart = aHtml.find(aPrefix);
    CPPUNIT_ASSERT(nStart != std::string_view::npos);
    const size_t nEnd = aHtml.find('"', nStart + aPrefix.size());
    CPPUNIT_ASSERT(nEnd != std::string_view::npos);
    uno::Sequence<sal_Int8> aPackage;
    comphelper::Base64::decode(
        aPackage, OUString::fromUtf8(aHtml.substr(nStart + aPrefix.size(),
                                                  nEnd - nStart - aPrefix.size())));
    CPPUNIT_ASSERT(aPackage.hasElements());

    // The browser gets only the package, and an object descriptor that names no more than an
    // Impress document goes with it on the clipboard:
    TransferableObjectDescriptor aObjDesc;
    aObjDesc.maClassName = SvGlobalName(SO3_SIMPRESS_CLASSID);
    aObjDesc.maTypeName = u"StarImpress 8"_ustr;
    SvMemoryStream aObjDescStream;
    WriteTransferableObjectDescriptor(aObjDescStream, aObjDesc);
    std::vector<vcl::remoteclipboard::Item> aItems;
    aItems.push_back(
        { SotExchange::GetFormatMimeType(SotClipboardFormatId::EMBED_SOURCE).toUtf8(),
          std::string(reinterpret_cast<const char*>(aPackage.getConstArray()),
                      aPackage.getLength()) });
    aItems.push_back(
        { OUString(SotExchange::GetFormatMimeType(SotClipboardFormatId::OBJECTDESCRIPTOR)
                   + ";classname=\"" + aObjDesc.maClassName.GetHexName() + "\";typename=\""
                   + aObjDesc.maTypeName + "\"")
              .toUtf8(),
          std::string(static_cast<const char*>(aObjDescStream.GetData()),
                      aObjDescStream.TellEnd()) });

    // And that, put on the clipboard of another presentation, pastes as a new slide:
    SdModule::get()->pTransferClip = nullptr;
    mxComponent2 = loadFromDesktop(createFileURL(u"odp/16-9.odp"),
                                   u"com.sun.star.presentation.PresentationDocument"_ustr);
    auto* pDstImpress = dynamic_cast<SdXImpressDocument*>(mxComponent2.get());
    SdDrawDocument* pDstDoc = pDstImpress->GetDoc();
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(1), pDstDoc->GetSdPageCount(PageKind::Standard));
    sd::ViewShell* pDstViewShell = pDstImpress->GetDocShell()->GetViewShell();
    pDstViewShell->GetActiveWindow()->GetClipboard()->setContents(
        vcl::remoteclipboard::createTransferable(std::move(aItems)), nullptr);
    sd::slidesorter::controller::SlideSorterController& rDstCtl
        = getSlideSorterViewShell(mxComponent2)->GetSlideSorter().GetController();
    rDstCtl.GetPageSelector().DeselectAllPages();
    rDstCtl.GetPageSelector().SelectPage(pDstDoc->GetSdPage(0, PageKind::Standard));
    CPPUNIT_ASSERT(rDstCtl.GetClipboard().PasteSlidesFromSystemClipboard());
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(2), pDstDoc->GetSdPageCount(PageKind::Standard));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testCopiedSlidesAreToldApartFromCopiedShapes)
{
    // Given a presentation with a shape on its slide:
    createSdImpressDoc("odp/4-3.odp");
    auto pImpress = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pImpress->GetDocShell()->GetViewShell();
    SdPage* pPage = pViewShell->GetActualPage();
    auto holdsSlides = []() {
        uno::Reference<datatransfer::XTransferable> xTransferable(SdModule::get()->pTransferClip);
        uno::Reference<lang::XServiceInfo> xInfo(xTransferable, uno::UNO_QUERY);
        return xInfo.is()
               && xInfo->supportsService(u"com.sun.star.presentation.SlideTransferable"_ustr);
    };

    // When copying the shape, the clipboard holds no slides:
    SdrView* pView = pViewShell->GetView();
    pView->UnmarkAllObj();
    pView->MarkObj(pPage->GetObj(0), pView->GetSdrPageView());
    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});
    CPPUNIT_ASSERT(SdModule::get()->pTransferClip);
    CPPUNIT_ASSERT(!holdsSlides());

    // When copying the slide in the slide sorter, the clipboard holds slides:
    sd::slidesorter::controller::SlideSorterController& rController
        = getSlideSorterViewShell()->GetSlideSorter().GetController();
    rController.GetPageSelector().DeselectAllPages();
    rController.GetPageSelector().SelectPage(pPage);
    rController.GetClipboard().DoCopy();
    // Without the accompanying fix in place, this test would have failed, because a copied slide
    // named no service, so it looked the same as copied shapes.
    CPPUNIT_ASSERT(holdsSlides());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf96206)
{
    // Copying/pasting slide referring to a non-default master with a text duplicated the master

    createSdImpressDoc("odp/tdf96206.odp");

    sd::slidesorter::SlideSorterViewShell* pSSVS = getSlideSorterViewShell();
    auto& rSSController = pSSVS->GetSlideSorter().GetController();

    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    const sal_uInt16 nMasterPageCnt1 = pDoc->GetMasterSdPageCount(PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2), nMasterPageCnt1);
    rSSController.GetClipboard().DoCopy();
    rSSController.GetClipboard().DoPaste();
    const sal_uInt16 nMasterPageCnt2 = pDoc->GetMasterSdPageCount(PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(nMasterPageCnt1, nMasterPageCnt2);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testMoveSelectedPartsInMasterView)
{
    // Given a presentation of 3 slides and 5 masters, shown in master view with the first master
    // selected in the slide sorter:
    createSdImpressDoc();
    getSlideSorterViewShell();
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    uno::Reference<drawing::XDrawPagesSupplier> xPagesSupplier(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPages> xSlides = xPagesSupplier->getDrawPages();
    while (xSlides->getCount() < 3)
        xSlides->insertNewByIndex(xSlides->getCount());
    uno::Reference<drawing::XMasterPagesSupplier> xMastersSupplier(mxComponent,
                                                                   uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPages> xMasters = xMastersSupplier->getMasterPages();
    while (xMasters->getCount() < 5)
        xMasters->insertNewByIndex(xMasters->getCount());
    std::vector<SdPage*> aSlides;
    for (sal_uInt16 nPage = 0; nPage < 3; ++nPage)
        aSlides.push_back(pDoc->GetSdPage(nPage, PageKind::Standard));
    SdPage* pFirstMaster = pDoc->GetMasterSdPage(0, PageKind::Standard);
    dispatchCommand(mxComponent, u".uno:SlideMasterPage"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(1, pXImpressDocument->getEditMode());
    // The kit selects and moves through this interface.
    vcl::ITiledRenderable* pRenderable = pXImpressDocument;
    pRenderable->setPart(0);
    pRenderable->selectPart(0, 1);

    // When the selected master is dropped after the fifth master, past the last slide, and after
    // the second master:
    pRenderable->moveSelectedParts(4, false, -1);
    pRenderable->moveSelectedParts(1, false, -1);

    // Then neither the masters nor the slides change their order. Without the accompanying fix in
    // place, this test would have crashed: the position in the master list was read as a slide
    // position, and there is no fifth slide.
    CPPUNIT_ASSERT_EQUAL(pFirstMaster, pDoc->GetMasterSdPage(0, PageKind::Standard));
    for (sal_uInt16 nPage = 0; nPage < 3; ++nPage)
        CPPUNIT_ASSERT_EQUAL(aSlides[nPage], pDoc->GetSdPage(nPage, PageKind::Standard));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testMoveSelectedPartsPastLastSlide)
{
    // Given a presentation of 3 slides with the first slide selected in the slide sorter:
    createSdImpressDoc();
    getSlideSorterViewShell();
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    uno::Reference<drawing::XDrawPagesSupplier> xPagesSupplier(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPages> xSlides = xPagesSupplier->getDrawPages();
    while (xSlides->getCount() < 3)
        xSlides->insertNewByIndex(xSlides->getCount());
    SdPage* pFirstSlide = pDoc->GetSdPage(0, PageKind::Standard);
    // The kit selects and moves through this interface.
    vcl::ITiledRenderable* pRenderable = pXImpressDocument;
    pRenderable->setPart(0);
    pRenderable->selectPart(0, 1);

    // When a client drops it after a slide that another view has removed:
    pRenderable->moveSelectedParts(3, false, -1);

    // Then the slides stay as they were. Without the accompanying fix in place, this test would
    // have crashed on the missing fourth slide.
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(3), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(pFirstSlide, pDoc->GetSdPage(0, PageKind::Standard));

    // And a drop after the last slide still moves it there.
    pRenderable->moveSelectedParts(2, false, -1);
    CPPUNIT_ASSERT_EQUAL(pFirstSlide, pDoc->GetSdPage(2, PageKind::Standard));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testMovePageDownInMasterView)
{
    // Given a presentation of 3 slides and 5 masters, shown in master view on the last master,
    // which the slide sorter selects:
    createSdImpressDoc();
    getSlideSorterViewShell();
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    uno::Reference<drawing::XDrawPagesSupplier> xPagesSupplier(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPages> xSlides = xPagesSupplier->getDrawPages();
    while (xSlides->getCount() < 3)
        xSlides->insertNewByIndex(xSlides->getCount());
    uno::Reference<drawing::XMasterPagesSupplier> xMastersSupplier(mxComponent,
                                                                   uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPages> xMasters = xMastersSupplier->getMasterPages();
    while (xMasters->getCount() < 5)
        xMasters->insertNewByIndex(xMasters->getCount());
    std::vector<SdPage*> aSlides;
    for (sal_uInt16 nPage = 0; nPage < 3; ++nPage)
        aSlides.push_back(pDoc->GetSdPage(nPage, PageKind::Standard));
    dispatchCommand(mxComponent, u".uno:SlideMasterPage"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(1, pXImpressDocument->getEditMode());
    vcl::ITiledRenderable* pRenderable = pXImpressDocument;
    pRenderable->setPart(4);

    // When the selected master is moved down:
    dispatchCommand(mxComponent, u".uno:MovePageDown"_ustr, {});

    // Then the slides keep their order. Without the accompanying fix in place, this test would
    // have crashed: the slide sorter took the position after the fifth master for a slide
    // position, and there is no sixth slide.
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(3), pDoc->GetSdPageCount(PageKind::Standard));
    for (sal_uInt16 nPage = 0; nPage < 3; ++nPage)
        CPPUNIT_ASSERT_EQUAL(aSlides[nPage], pDoc->GetSdPage(nPage, PageKind::Standard));
}

namespace
{
/// Maps every slide to the notes page that follows it.
std::map<const SdrPage*, const SdrPage*> getNotesPagesOfSlides(const SdDrawDocument* pDoc)
{
    std::map<const SdrPage*, const SdrPage*> aNotesPages;
    for (sal_uInt16 nPage = 1; nPage + 1 < pDoc->GetPageCount(); nPage += 2)
        aNotesPages[pDoc->GetPage(nPage)] = pDoc->GetPage(nPage + 1);
    return aNotesPages;
}

/// Checks that the canvas page is the first slide and every slide is followed by its notes page.
void checkSlidesWithCanvasPage(const SdDrawDocument* pDoc,
                               const std::map<const SdrPage*, const SdrPage*>& rNotesPages)
{
    CPPUNIT_ASSERT(pDoc->HasCanvasPage());
    CPPUNIT_ASSERT(pDoc->GetSdPage(0, PageKind::Standard)->IsCanvasPage());
    CPPUNIT_ASSERT_EQUAL(rNotesPages.size() * 2 + 1, size_t(pDoc->GetPageCount()));
    for (sal_uInt16 nPage = 1; nPage + 1 < pDoc->GetPageCount(); nPage += 2)
    {
        const SdrPage* pSlide = pDoc->GetPage(nPage);
        CPPUNIT_ASSERT_EQUAL(PageKind::Standard, static_cast<const SdPage*>(pSlide)->GetPageKind());
        CPPUNIT_ASSERT(rNotesPages.contains(pSlide));
        CPPUNIT_ASSERT_EQUAL(rNotesPages.at(pSlide), pDoc->GetPage(nPage + 1));
    }
}

SdXImpressDocument* addSlidesAndCanvasPage(const uno::Reference<lang::XComponent>& xComponent)
{
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(xComponent.get());
    uno::Reference<drawing::XDrawPagesSupplier> xPagesSupplier(xComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPages> xSlides = xPagesSupplier->getDrawPages();
    while (xSlides->getCount() < 3)
        xSlides->insertNewByIndex(xSlides->getCount());
    unotest::MacrosTest::dispatchCommand(xComponent, u".uno:InsertCanvasSlide"_ustr, {});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(4), pDoc->GetSdPageCount(PageKind::Standard));
    checkSlidesWithCanvasPage(pDoc, getNotesPagesOfSlides(pDoc));
    return pXImpressDocument;
}
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testSetMasterPageKeepsCanvasMaster)
{
    // Given a canvas page and 3 slides:
    createSdImpressDoc();
    SdXImpressDocument* pXImpressDocument = addSlidesAndCanvasPage(mxComponent);
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    SdPage* pCanvasPage = pDoc->GetSdPage(0, PageKind::Standard);
    SdPage* pCanvasMaster = static_cast<SdPage*>(&pCanvasPage->TRG_GetMasterPage());
    CPPUNIT_ASSERT(pCanvasMaster->IsCanvasMasterPage());

    // When the master page of the slides is assigned to the canvas page, the way the slide sidebar
    // assigns it to the selected slides:
    const OUString aSlideLayout = pDoc->GetSdPage(1, PageKind::Standard)->GetLayoutName();
    pDoc->SetMasterPage(0, aSlideLayout.subView(0, aSlideLayout.indexOf(SD_LT_SEPARATOR)), pDoc,
                        false, false);

    // Then the canvas page keeps its own master page. Without the fix it took the master page of
    // the slides, and removing the canvas page later removed the master page of the slides.
    CPPUNIT_ASSERT_EQUAL(pCanvasMaster, static_cast<SdPage*>(&pCanvasPage->TRG_GetMasterPage()));
    CPPUNIT_ASSERT(pCanvasMaster->IsInserted());

    // Nor when all the slides of the layout get a new master page, from the standard template.
    // The canvas page was made from a slide and has the layout name of the slides.
    SdrPage* pSlideMaster = &pDoc->GetSdPage(1, PageKind::Standard)->TRG_GetMasterPage();
    pDoc->SetMasterPage(1, u"", nullptr, true, true);
    CPPUNIT_ASSERT(pSlideMaster != &pDoc->GetSdPage(1, PageKind::Standard)->TRG_GetMasterPage());
    CPPUNIT_ASSERT_EQUAL(pCanvasMaster, static_cast<SdPage*>(&pCanvasPage->TRG_GetMasterPage()));
    CPPUNIT_ASSERT(pCanvasMaster->IsInserted());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testRemoveCanvasPageOnSlideMaster)
{
    // Given a canvas page on the master page of the slides, as a document can have it, marked as
    // the master page of the canvas page as a reload marks it:
    createSdImpressDoc();
    SdXImpressDocument* pXImpressDocument = addSlidesAndCanvasPage(mxComponent);
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    SdPage* pCanvasPage = pDoc->GetSdPage(0, PageKind::Standard);
    SdPage& rSlideMaster
        = static_cast<SdPage&>(pDoc->GetSdPage(1, PageKind::Standard)->TRG_GetMasterPage());
    pCanvasPage->TRG_SetMasterPage(rSlideMaster);
    rSlideMaster.SetCanvasMasterPage();

    // When the canvas page is deleted:
    pXImpressDocument->setPart(0);
    Scheduler::ProcessEventsToIdle();
    dispatchCommand(mxComponent, u".uno:DeleteCanvasSlide"_ustr, {});

    // Then the slides keep their master page. Without the fix the master page of the canvas page
    // went with it, and the slides were left without a master page.
    auto checkSlides = [pDoc, &rSlideMaster](sal_uInt16 nFirstSlide) {
        CPPUNIT_ASSERT_EQUAL(sal_uInt16(nFirstSlide + 3), pDoc->GetSdPageCount(PageKind::Standard));
        for (sal_uInt16 nPage = nFirstSlide; nPage < nFirstSlide + 3; ++nPage)
        {
            SdPage* pSlide = pDoc->GetSdPage(nPage, PageKind::Standard);
            CPPUNIT_ASSERT(pSlide->TRG_HasMasterPage());
            CPPUNIT_ASSERT_EQUAL(static_cast<SdrPage*>(&rSlideMaster),
                                 &pSlide->TRG_GetMasterPage());
        }
    };
    CPPUNIT_ASSERT(!pDoc->HasCanvasPage());
    checkSlides(0);

    // Undo brings the canvas page back on the same master page, and redo deletes it again.
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT(pDoc->HasCanvasPage());
    CPPUNIT_ASSERT_EQUAL(pCanvasPage, pDoc->GetSdPage(0, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(static_cast<SdrPage*>(&rSlideMaster), &pCanvasPage->TRG_GetMasterPage());
    checkSlides(1);
    dispatchCommand(mxComponent, u".uno:Redo"_ustr, {});
    CPPUNIT_ASSERT(!pDoc->HasCanvasPage());
    checkSlides(0);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDeleteCanvasPageRemovesItsMasterPages)
{
    // Given a presentation, before and after a canvas page is inserted:
    createSdImpressDoc();
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    const sal_uInt16 nMasterPages = pDoc->GetMasterPageCount();
    addSlidesAndCanvasPage(mxComponent);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(nMasterPages + 2), pDoc->GetMasterPageCount());
    SdPage* pCanvasPage = pDoc->GetSdPage(0, PageKind::Standard);
    SdPage* pCanvasNotesPage = static_cast<SdPage*>(pDoc->GetPage(pCanvasPage->GetPageNum() + 1));
    SdrPage* pCanvasMaster = &pCanvasPage->TRG_GetMasterPage();
    SdrPage* pCanvasNotesMaster = &pCanvasNotesPage->TRG_GetMasterPage();
    const sal_uInt16 nCanvasMasterNum = pCanvasMaster->GetPageNum();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(nCanvasMasterNum + 1), pCanvasNotesMaster->GetPageNum());

    // When the canvas page is deleted:
    pXImpressDocument->setPart(0);
    Scheduler::ProcessEventsToIdle();
    dispatchCommand(mxComponent, u".uno:DeleteCanvasSlide"_ustr, {});
    CPPUNIT_ASSERT(!pDoc->HasCanvasPage());

    // Then both master pages made for it are gone, the one of the notes page too. Without the fix
    // the notes master page stayed, with no master page of the slides to pair with.
    CPPUNIT_ASSERT_EQUAL(nMasterPages, pDoc->GetMasterPageCount());

    // Undo brings both back at their places, with the canvas page and its notes page on them, and
    // redo removes both again.
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT(pDoc->HasCanvasPage());
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(nMasterPages + 2), pDoc->GetMasterPageCount());
    CPPUNIT_ASSERT_EQUAL(pCanvasPage, pDoc->GetSdPage(0, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(static_cast<SdrPage*>(pCanvasNotesPage),
                         pDoc->GetPage(pCanvasPage->GetPageNum() + 1));
    CPPUNIT_ASSERT_EQUAL(pCanvasMaster, &pCanvasPage->TRG_GetMasterPage());
    CPPUNIT_ASSERT_EQUAL(pCanvasNotesMaster, &pCanvasNotesPage->TRG_GetMasterPage());
    CPPUNIT_ASSERT_EQUAL(nCanvasMasterNum, pCanvasMaster->GetPageNum());
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(nCanvasMasterNum + 1), pCanvasNotesMaster->GetPageNum());
    dispatchCommand(mxComponent, u".uno:Redo"_ustr, {});
    CPPUNIT_ASSERT(!pDoc->HasCanvasPage());
    CPPUNIT_ASSERT_EQUAL(nMasterPages, pDoc->GetMasterPageCount());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testLoadCanvasPageOnSlideMaster)
{
    // Given a document saved with the canvas page on the master page of the slides:
    createSdImpressDoc();
    SdXImpressDocument* pXImpressDocument = addSlidesAndCanvasPage(mxComponent);
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    SdPage* pCanvasPage = pDoc->GetSdPage(0, PageKind::Standard);
    SdPage* pSlide = pDoc->GetSdPage(1, PageKind::Standard);
    pCanvasPage->TRG_SetMasterPage(pSlide->TRG_GetMasterPage());
    SdPage* pCanvasNotesPage = static_cast<SdPage*>(pDoc->GetPage(pCanvasPage->GetPageNum() + 1));
    SdPage* pSlideNotesPage = static_cast<SdPage*>(pDoc->GetPage(pSlide->GetPageNum() + 1));
    pCanvasNotesPage->TRG_SetMasterPage(pSlideNotesPage->TRG_GetMasterPage());
    const sal_uInt16 nMasterPages = pDoc->GetMasterPageCount();

    // When it is loaded again:
    saveAndReload(TestFilter::ODP);

    // Then the canvas page gets a master page of its own, and the master page of the slides is
    // not marked as the one of the canvas page. Without the fix the master page of the slides was
    // marked, which PPTX export leaves out although the slides use it.
    pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    pDoc = pXImpressDocument->GetDoc();
    CPPUNIT_ASSERT(pDoc->HasCanvasPage());
    pCanvasPage = pDoc->GetSdPage(0, PageKind::Standard);
    CPPUNIT_ASSERT(pCanvasPage->IsCanvasPage());
    SdPage& rCanvasMaster = static_cast<SdPage&>(pCanvasPage->TRG_GetMasterPage());
    CPPUNIT_ASSERT(rCanvasMaster.IsCanvasMasterPage());
    CPPUNIT_ASSERT_EQUAL(size_t(0), rCanvasMaster.GetObjCount());
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(nMasterPages + 2), pDoc->GetMasterPageCount());
    for (sal_uInt16 nPage = 1; nPage < pDoc->GetSdPageCount(PageKind::Standard); ++nPage)
    {
        SdPage& rSlideMaster
            = static_cast<SdPage&>(pDoc->GetSdPage(nPage, PageKind::Standard)->TRG_GetMasterPage());
        CPPUNIT_ASSERT(&rSlideMaster != &rCanvasMaster);
        CPPUNIT_ASSERT(!rSlideMaster.IsCanvasMasterPage());
        CPPUNIT_ASSERT(rSlideMaster.GetObjCount() > 0);
    }

    // The notes page of the canvas page is on the notes master page that pairs with the master
    // page of the canvas page.
    pCanvasNotesPage = static_cast<SdPage*>(pDoc->GetPage(pCanvasPage->GetPageNum() + 1));
    SdPage& rCanvasNotesMaster = static_cast<SdPage&>(pCanvasNotesPage->TRG_GetMasterPage());
    CPPUNIT_ASSERT_EQUAL(PageKind::Notes, rCanvasNotesMaster.GetPageKind());
    CPPUNIT_ASSERT_EQUAL(rCanvasMaster.GetLayoutName(), rCanvasNotesMaster.GetLayoutName());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testInsertSlideAfterCanvasPage)
{
    // Given a canvas page and 3 slides:
    createSdImpressDoc();
    SdXImpressDocument* pXImpressDocument = addSlidesAndCanvasPage(mxComponent);
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    SdPage* pCanvasPage = pDoc->GetSdPage(0, PageKind::Standard);
    SdPage* pFirstSlide = pDoc->GetSdPage(1, PageKind::Standard);
    SdPage* pFirstSlideNotes = static_cast<SdPage*>(pDoc->GetPage(pFirstSlide->GetPageNum() + 1));
    CPPUNIT_ASSERT(pCanvasPage->GetSize() != pFirstSlide->GetSize());

    // When a slide is inserted after the canvas page through the API:
    uno::Reference<drawing::XDrawPagesSupplier> xPagesSupplier(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPages> xSlides = xPagesSupplier->getDrawPages();
    xSlides->insertNewByIndex(0);

    // Then it is made like the slide that follows it, not like the canvas page. Without the fix it
    // was as large as the canvas page and on the master page of the canvas page.
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(5), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(pCanvasPage, pDoc->GetSdPage(0, PageKind::Standard));
    SdPage* pNewSlide = pDoc->GetSdPage(1, PageKind::Standard);
    CPPUNIT_ASSERT(!pNewSlide->IsCanvasPage());
    CPPUNIT_ASSERT(!pNewSlide->IsExcluded());
    CPPUNIT_ASSERT_EQUAL(pFirstSlide->GetSize(), pNewSlide->GetSize());
    CPPUNIT_ASSERT_EQUAL(&pFirstSlide->TRG_GetMasterPage(), &pNewSlide->TRG_GetMasterPage());
    SdPage* pNewNotes = static_cast<SdPage*>(pDoc->GetPage(pNewSlide->GetPageNum() + 1));
    CPPUNIT_ASSERT_EQUAL(&pFirstSlideNotes->TRG_GetMasterPage(), &pNewNotes->TRG_GetMasterPage());

    // And the canvas page is not duplicated, as the slide sorter does not duplicate it either.
    uno::Reference<drawing::XDrawPageDuplicator> xDuplicator(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPage> xCanvasPage(xSlides->getByIndex(0), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT(!xDuplicator->duplicate(xCanvasPage).is());
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(5), pDoc->GetSdPageCount(PageKind::Standard));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testSetMasterPageThroughApiKeepsCanvasMaster)
{
    // Given a canvas page and 3 slides:
    createSdImpressDoc();
    SdXImpressDocument* pXImpressDocument = addSlidesAndCanvasPage(mxComponent);
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    SdPage* pCanvasPage = pDoc->GetSdPage(0, PageKind::Standard);
    SdPage* pSlide = pDoc->GetSdPage(1, PageKind::Standard);
    SdrPage* pCanvasMaster = &pCanvasPage->TRG_GetMasterPage();
    SdrPage* pSlideMaster = &pSlide->TRG_GetMasterPage();
    const Size aCanvasSize = pCanvasPage->GetSize();
    SdPage* pSlideNotesPage = static_cast<SdPage*>(pDoc->GetPage(pSlide->GetPageNum() + 1));
    SdrPage* pSlideNotesMaster = &pSlideNotesPage->TRG_GetMasterPage();

    // When the API puts the canvas page on the master page of the slides, and a slide on the
    // master page of the canvas page:
    uno::Reference<drawing::XDrawPagesSupplier> xPagesSupplier(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPages> xSlides = xPagesSupplier->getDrawPages();
    uno::Reference<drawing::XMasterPageTarget> xCanvasTarget(xSlides->getByIndex(0),
                                                             uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XMasterPageTarget> xSlideTarget(xSlides->getByIndex(1),
                                                            uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPage> xCanvasMaster = xCanvasTarget->getMasterPage();
    uno::Reference<drawing::XDrawPage> xSlideMaster = xSlideTarget->getMasterPage();
    xCanvasTarget->setMasterPage(xSlideMaster);
    xSlideTarget->setMasterPage(xCanvasMaster);

    // Then both keep their master pages. Without the fix the master page of the canvas page and
    // the one of the slides got shared.
    CPPUNIT_ASSERT_EQUAL(pCanvasMaster, &pCanvasPage->TRG_GetMasterPage());
    CPPUNIT_ASSERT_EQUAL(pSlideMaster, &pSlide->TRG_GetMasterPage());
    CPPUNIT_ASSERT_EQUAL(aCanvasSize, pCanvasPage->GetSize());
    CPPUNIT_ASSERT_EQUAL(pSlideNotesMaster, &pSlideNotesPage->TRG_GetMasterPage());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testLoadEmbeddedCanvasPage)
{
    // Given a presentation with a canvas page and 3 slides:
    createSdImpressDoc();
    SdXImpressDocument* pXImpressDocument = addSlidesAndCanvasPage(mxComponent);
    const Size aCanvasSize
        = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard)->GetSize();

    // When it is loaded as an embedded object, which reads the view settings before the pages:
    auto checkEmbeddedLoad = [this, &aCanvasSize](const OUString& rFilterName) {
        sd::DrawDocShellRef xDocShRef
            = new sd::DrawDocShell(SfxObjectCreateMode::EMBEDDED, false, DocumentType::Impress);
        SfxMedium* pMedium = new SfxMedium(maTempFile.GetURL(), StreamMode::STD_READ);
        pMedium->SetFilter(SfxFilter::GetFilterByName(rFilterName));
        CPPUNIT_ASSERT(xDocShRef->DoLoad(pMedium));

        // Then the canvas page is on its own master page, with its size. Without the fix the
        // canvas page was marked before the pages were loaded, and loading crashed when the first
        // slide was inserted.
        SdDrawDocument* pDoc = xDocShRef->GetDoc();
        CPPUNIT_ASSERT(pDoc->HasCanvasPage());
        CPPUNIT_ASSERT_EQUAL(sal_uInt16(4), pDoc->GetSdPageCount(PageKind::Standard));
        SdPage* pCanvasPage = pDoc->GetSdPage(0, PageKind::Standard);
        CPPUNIT_ASSERT(pCanvasPage->IsCanvasPage());
        CPPUNIT_ASSERT_EQUAL(aCanvasSize, pCanvasPage->GetSize());
        SdPage& rCanvasMaster = static_cast<SdPage&>(pCanvasPage->TRG_GetMasterPage());
        CPPUNIT_ASSERT(rCanvasMaster.IsCanvasMasterPage());
        SdPage* pCanvasNotesPage
            = static_cast<SdPage*>(pDoc->GetPage(pCanvasPage->GetPageNum() + 1));
        CPPUNIT_ASSERT_EQUAL(sal_uInt16(rCanvasMaster.GetPageNum() + 1),
                             pCanvasNotesPage->TRG_GetMasterPage().GetPageNum());
        for (sal_uInt16 nPage = 1; nPage < pDoc->GetSdPageCount(PageKind::Standard); ++nPage)
        {
            SdPage* pSlide = pDoc->GetSdPage(nPage, PageKind::Standard);
            CPPUNIT_ASSERT(&pSlide->TRG_GetMasterPage() != &rCanvasMaster);
            CPPUNIT_ASSERT(pSlide->GetSize() != aCanvasSize);
        }
        xDocShRef->DoClose();
    };
    save(TestFilter::ODP);
    checkEmbeddedLoad(u"impress8"_ustr);

    // And the same from flat XML, which another filter reads.
    save(TestFilter::FODP);
    checkEmbeddedLoad(u"OpenDocument Presentation Flat XML"_ustr);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testMoveSelectedPartsBeforeCanvasPage)
{
    // Given a canvas page and 3 slides, with the last slide selected in the slide sorter:
    createSdImpressDoc();
    getSlideSorterViewShell();
    SdXImpressDocument* pXImpressDocument = addSlidesAndCanvasPage(mxComponent);
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    const std::map<const SdrPage*, const SdrPage*> aNotesPages = getNotesPagesOfSlides(pDoc);
    SdPage* pLastSlide = pDoc->GetSdPage(3, PageKind::Standard);
    // The kit selects and moves through this interface.
    vcl::ITiledRenderable* pRenderable = pXImpressDocument;
    pRenderable->setPart(3);
    pRenderable->selectPart(3, 1);

    // When the slide is dropped before the first preview, the canvas page:
    pRenderable->moveSelectedParts(-1, false, -1);

    // Then it becomes the first slide after the canvas page, with its notes page. Without the
    // accompanying fix in place, this test would have failed: the canvas page kept its place, but
    // the notes page of the slide went between the canvas page and its notes page.
    checkSlidesWithCanvasPage(pDoc, aNotesPages);
    CPPUNIT_ASSERT_EQUAL(pLastSlide, pDoc->GetSdPage(1, PageKind::Standard));

    // And undo puts it back as the last slide, with its notes page.
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    checkSlidesWithCanvasPage(pDoc, aNotesPages);
    CPPUNIT_ASSERT_EQUAL(pLastSlide, pDoc->GetSdPage(3, PageKind::Standard));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testMoveSelectedPartsCanvasPage)
{
    // Given a canvas page and 3 slides, with the canvas page and the first slide selected in the
    // slide sorter:
    createSdImpressDoc();
    getSlideSorterViewShell();
    SdXImpressDocument* pXImpressDocument = addSlidesAndCanvasPage(mxComponent);
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    const std::map<const SdrPage*, const SdrPage*> aNotesPages = getNotesPagesOfSlides(pDoc);
    std::vector<SdPage*> aSlides;
    for (sal_uInt16 nPage = 0; nPage < 4; ++nPage)
        aSlides.push_back(pDoc->GetSdPage(nPage, PageKind::Standard));
    // The kit selects and moves through this interface.
    vcl::ITiledRenderable* pRenderable = pXImpressDocument;
    pRenderable->setPart(0);
    pRenderable->selectPart(0, 1);
    pRenderable->selectPart(1, 1);
    sd::slidesorter::controller::PageSelector& rSelector
        = getSlideSorterViewShell()->GetSlideSorter().GetController().GetPageSelector();
    CPPUNIT_ASSERT_EQUAL(2, rSelector.GetSelectedPageCount());
    CPPUNIT_ASSERT(rSelector.IsPageSelected(0));

    // When they are dropped after the last slide:
    pRenderable->moveSelectedParts(3, false, -1);

    // Then the slide moves there and the canvas page stays the first slide. Without the
    // accompanying fix in place, this test would have failed: the canvas page kept its place, but
    // its notes page was moved away from it.
    checkSlidesWithCanvasPage(pDoc, aNotesPages);
    CPPUNIT_ASSERT_EQUAL(aSlides[0], pDoc->GetSdPage(0, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(aSlides[2], pDoc->GetSdPage(1, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(aSlides[3], pDoc->GetSdPage(2, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(aSlides[1], pDoc->GetSdPage(3, PageKind::Standard));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testMovePageDownWithCanvasPage)
{
    // Given a canvas page and 3 slides, with the canvas page and the first slide selected in the
    // slide sorter:
    createSdImpressDoc();
    getSlideSorterViewShell();
    SdXImpressDocument* pXImpressDocument = addSlidesAndCanvasPage(mxComponent);
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    const std::map<const SdrPage*, const SdrPage*> aNotesPages = getNotesPagesOfSlides(pDoc);
    std::vector<SdPage*> aSlides;
    for (sal_uInt16 nPage = 0; nPage < 4; ++nPage)
        aSlides.push_back(pDoc->GetSdPage(nPage, PageKind::Standard));
    // The kit selects through this interface.
    vcl::ITiledRenderable* pRenderable = pXImpressDocument;
    pRenderable->setPart(0);
    pRenderable->selectPart(0, 1);
    pRenderable->selectPart(1, 1);

    // When they are moved down:
    dispatchCommand(mxComponent, u".uno:MovePageDown"_ustr, {});

    // Then the slide moves down and the canvas page stays the first slide. Without the
    // accompanying fix in place, this test would have failed: the slide sorter passed the canvas
    // page to the move, which kept the canvas page in place, but moved its notes page away from
    // it.
    checkSlidesWithCanvasPage(pDoc, aNotesPages);
    CPPUNIT_ASSERT_EQUAL(aSlides[0], pDoc->GetSdPage(0, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(aSlides[2], pDoc->GetSdPage(1, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(aSlides[1], pDoc->GetSdPage(2, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(aSlides[3], pDoc->GetSdPage(3, PageKind::Standard));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testMovePageFirstWithCanvasPage)
{
    // Given a canvas page and 3 slides, with the last slide selected in the slide sorter:
    createSdImpressDoc();
    getSlideSorterViewShell();
    SdXImpressDocument* pXImpressDocument = addSlidesAndCanvasPage(mxComponent);
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    const std::map<const SdrPage*, const SdrPage*> aNotesPages = getNotesPagesOfSlides(pDoc);
    std::vector<SdPage*> aSlides;
    for (sal_uInt16 nPage = 0; nPage < 4; ++nPage)
        aSlides.push_back(pDoc->GetSdPage(nPage, PageKind::Standard));
    vcl::ITiledRenderable* pRenderable = pXImpressDocument;
    // The kit selects through this interface.
    pRenderable->setPart(3);
    pRenderable->selectPart(3, 1);

    // When the slide is moved to the start:
    dispatchCommand(mxComponent, u".uno:MovePageFirst"_ustr, {});

    // Then it becomes the first slide after the canvas page. Without the accompanying fix in place,
    // this test would have failed: the slide went after the first slide, as the second slide.
    checkSlidesWithCanvasPage(pDoc, aNotesPages);
    CPPUNIT_ASSERT_EQUAL(aSlides[0], pDoc->GetSdPage(0, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(aSlides[3], pDoc->GetSdPage(1, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(aSlides[1], pDoc->GetSdPage(2, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(aSlides[2], pDoc->GetSdPage(3, PageKind::Standard));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentStructureTransformMoveSlideWithCanvasPage)
{
    // Given a canvas page and 3 slides:
    createSdImpressDoc();
    SdXImpressDocument* pXImpressDocument = addSlidesAndCanvasPage(mxComponent);
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    const std::map<const SdrPage*, const SdrPage*> aNotesPages = getNotesPagesOfSlides(pDoc);
    std::vector<SdPage*> aSlides;
    for (sal_uInt16 nPage = 0; nPage < 4; ++nPage)
        aSlides.push_back(pDoc->GetSdPage(nPage, PageKind::Standard));

    // When a transform moves the canvas page:
    cpo::uno::Sequence<css::beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(
            u"DataJson"_ustr,
            uR"json({ "Transforms": { "SlideCommands": [ {"MoveSlide.0": 2} ] } })json"_ustr),
    };
    dispatchCommand(mxComponent, u".uno:TransformDocumentStructure"_ustr, aArgs);

    // Then nothing moves. Without the accompanying fix in place, this test would have failed: the
    // canvas page kept its place, but its notes page was moved away from it.
    checkSlidesWithCanvasPage(pDoc, aNotesPages);
    for (sal_uInt16 nPage = 0; nPage < 4; ++nPage)
        CPPUNIT_ASSERT_EQUAL(aSlides[nPage], pDoc->GetSdPage(nPage, PageKind::Standard));

    // And a move of the first slide after the canvas page to the start moves nothing either.
    aArgs = {
        comphelper::makePropertyValue(
            u"DataJson"_ustr,
            uR"json({ "Transforms": { "SlideCommands": [ {"MoveSlide.1": 0} ] } })json"_ustr),
    };
    dispatchCommand(mxComponent, u".uno:TransformDocumentStructure"_ustr, aArgs);
    checkSlidesWithCanvasPage(pDoc, aNotesPages);
    for (sal_uInt16 nPage = 0; nPage < 4; ++nPage)
        CPPUNIT_ASSERT_EQUAL(aSlides[nPage], pDoc->GetSdPage(nPage, PageKind::Standard));

    // And when a transform moves the last slide to the start, it becomes the first slide after
    // the canvas page, with its notes page.
    aArgs = {
        comphelper::makePropertyValue(
            u"DataJson"_ustr,
            uR"json({ "Transforms": { "SlideCommands": [ {"MoveSlide.3": 0} ] } })json"_ustr),
    };
    dispatchCommand(mxComponent, u".uno:TransformDocumentStructure"_ustr, aArgs);
    checkSlidesWithCanvasPage(pDoc, aNotesPages);
    CPPUNIT_ASSERT_EQUAL(aSlides[0], pDoc->GetSdPage(0, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(aSlides[3], pDoc->GetSdPage(1, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(aSlides[1], pDoc->GetSdPage(2, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(aSlides[2], pDoc->GetSdPage(3, PageKind::Standard));

    // And undo puts it back, with its notes page.
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    checkSlidesWithCanvasPage(pDoc, aNotesPages);
    for (sal_uInt16 nPage = 0; nPage < 4; ++nPage)
        CPPUNIT_ASSERT_EQUAL(aSlides[nPage], pDoc->GetSdPage(nPage, PageKind::Standard));

    // And a move of the first slide after the canvas page to the end keeps the canvas page first.
    aArgs = {
        comphelper::makePropertyValue(
            u"DataJson"_ustr,
            uR"json({ "Transforms": { "SlideCommands": [ {"MoveSlide.1": 3} ] } })json"_ustr),
    };
    dispatchCommand(mxComponent, u".uno:TransformDocumentStructure"_ustr, aArgs);
    checkSlidesWithCanvasPage(pDoc, aNotesPages);
    CPPUNIT_ASSERT_EQUAL(aSlides[0], pDoc->GetSdPage(0, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(aSlides[2], pDoc->GetSdPage(1, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(aSlides[3], pDoc->GetSdPage(2, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(aSlides[1], pDoc->GetSdPage(3, PageKind::Standard));
}

namespace
{
/// Runs the slide commands as a transform, and returns whether it reports that it applied all.
bool transformSlides(const uno::Reference<lang::XComponent>& xComponent,
                     std::u16string_view aSlideCommands)
{
    const OUString aJson
        = OUString::Concat(u"{ \"Transforms\": { \"SlideCommands\": [ ") + aSlideCommands
          + u" ] } }";
    cpo::uno::Sequence<css::beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"DataJson"_ustr, aJson),
    };
    css::frame::DispatchResultEvent aEvent;
    CPPUNIT_ASSERT(unotest::MacrosTest::dispatchCommand(
                       xComponent, u".uno:TransformDocumentStructure"_ustr, aArgs)
                   >>= aEvent);
    OUString aResult;
    aEvent.Result >>= aResult;
    boost::property_tree::ptree aTree;
    std::stringstream aStream(aResult.toUtf8().getStr());
    boost::property_tree::read_json(aStream, aTree);
    return aTree.get<bool>("success");
}
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentStructureTransformInsertAfterCanvasPage)
{
    // Given a canvas page and 3 slides:
    createSdImpressDoc();
    SdXImpressDocument* pXImpressDocument = addSlidesAndCanvasPage(mxComponent);
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    std::map<const SdrPage*, const SdrPage*> aNotesPages = getNotesPagesOfSlides(pDoc);
    SdPage* pFirstSlide = pDoc->GetSdPage(1, PageKind::Standard);

    // When a transform inserts a slide after the first slide, which is the canvas page, and gives
    // it a title:
    const bool bApplied = transformSlides(
        mxComponent, u"{\"InsertMasterSlide\": 0}, {\"SetText.0\": \"Inserted\"}");

    // Then the slide goes first among the slides after the canvas page, with its notes page, and
    // the next command works on it. Without the accompanying fix in place, this test would have
    // crashed: the canvas page refused the insertion, and the transform used the slide it did not
    // get.
    CPPUNIT_ASSERT(bApplied);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(5), pDoc->GetSdPageCount(PageKind::Standard));
    SdPage* pInserted = pDoc->GetSdPage(1, PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(pFirstSlide, pDoc->GetSdPage(2, PageKind::Standard));
    aNotesPages[pInserted] = pDoc->GetSdPage(1, PageKind::Notes);
    checkSlidesWithCanvasPage(pDoc, aNotesPages);
    SdrTextObj* pTitle = DynCastSdrTextObj(pInserted->GetPresObj(PresObjKind::Title));
    CPPUNIT_ASSERT(pTitle);
    CPPUNIT_ASSERT(pTitle->GetOutlinerParaObject());
    CPPUNIT_ASSERT_EQUAL(u"Inserted"_ustr,
                         pTitle->GetOutlinerParaObject()->GetTextObject().GetText(0));

    // And undo takes the slide and its notes page out again.
    aNotesPages.erase(pInserted);
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(4), pDoc->GetSdPageCount(PageKind::Standard));
    checkSlidesWithCanvasPage(pDoc, aNotesPages);
    CPPUNIT_ASSERT_EQUAL(pFirstSlide, pDoc->GetSdPage(1, PageKind::Standard));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentStructureTransformDuplicateCanvasPage)
{
    // Given a canvas page and 3 slides:
    createSdImpressDoc();
    SdXImpressDocument* pXImpressDocument = addSlidesAndCanvasPage(mxComponent);
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    const std::map<const SdrPage*, const SdrPage*> aNotesPages = getNotesPagesOfSlides(pDoc);
    SfxUndoManager* pUndoManager = pXImpressDocument->GetDocShell()->GetUndoManager();
    const size_t nUndoCount = pUndoManager->GetUndoActionCount();

    // When a transform duplicates the canvas page:
    const bool bApplied = transformSlides(mxComponent, u"{\"DuplicateSlide\": 0}");

    // Then nothing is duplicated and nothing is left to undo, as in the user interface, and the
    // transform reports that it did not apply the command. Without
    // the accompanying fix in place, this test would have failed: the canvas page refused to be
    // duplicated, and the transform recorded the insertion of the first slide as a step to undo,
    // which would have removed that slide.
    CPPUNIT_ASSERT(!bApplied);
    checkSlidesWithCanvasPage(pDoc, aNotesPages);
    CPPUNIT_ASSERT_EQUAL(nUndoCount, pUndoManager->GetUndoActionCount());

    // And another slide is still duplicated.
    CPPUNIT_ASSERT(transformSlides(mxComponent, u"{\"DuplicateSlide\": 1}"));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(5), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(nUndoCount + 1, pUndoManager->GetUndoActionCount());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentStructureTransformMoveSlidePastLast)
{
    // A slide moved one place past the last slide after a canvas page becomes the last slide too,
    // with its notes page.
    {
        createSdImpressDoc();
        SdXImpressDocument* pCanvasDocument = addSlidesAndCanvasPage(mxComponent);
        SdDrawDocument* pCanvasDoc = pCanvasDocument->GetDoc();
        const std::map<const SdrPage*, const SdrPage*> aCanvasNotesPages
            = getNotesPagesOfSlides(pCanvasDoc);
        SdPage* pFirstSlide = pCanvasDoc->GetSdPage(1, PageKind::Standard);
        CPPUNIT_ASSERT(transformSlides(mxComponent, u"{\"MoveSlide.1\": 4}"));
        checkSlidesWithCanvasPage(pCanvasDoc, aCanvasNotesPages);
        CPPUNIT_ASSERT_EQUAL(pFirstSlide, pCanvasDoc->GetSdPage(3, PageKind::Standard));
    }

    // Given 3 slides:
    createSdImpressDoc();
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    uno::Reference<drawing::XDrawPagesSupplier> xPagesSupplier(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPages> xSlides = xPagesSupplier->getDrawPages();
    while (xSlides->getCount() < 3)
        xSlides->insertNewByIndex(xSlides->getCount());
    const std::map<const SdrPage*, const SdrPage*> aNotesPages = getNotesPagesOfSlides(pDoc);
    std::vector<SdPage*> aSlides;
    for (sal_uInt16 nPage = 0; nPage < 3; ++nPage)
        aSlides.push_back(pDoc->GetSdPage(nPage, PageKind::Standard));

    // When a transform moves the first slide one place past the last slide:
    transformSlides(mxComponent, u"{\"MoveSlide.0\": 3}");

    // Then it becomes the last slide, followed by its notes page. Without the accompanying fix in
    // place, this test would have failed: the notes page came before the slide.
    CPPUNIT_ASSERT_EQUAL(aSlides[1], pDoc->GetSdPage(0, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(aSlides[2], pDoc->GetSdPage(1, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(aSlides[0], pDoc->GetSdPage(2, PageKind::Standard));
    CPPUNIT_ASSERT(bool(aNotesPages == getNotesPagesOfSlides(pDoc)));

    // And undo puts it back.
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    for (sal_uInt16 nPage = 0; nPage < 3; ++nPage)
        CPPUNIT_ASSERT_EQUAL(aSlides[nPage], pDoc->GetSdPage(nPage, PageKind::Standard));
    CPPUNIT_ASSERT(bool(aNotesPages == getNotesPagesOfSlides(pDoc)));
}

namespace
{
/// Makes the document nSlides slides after a canvas page.
SdDrawDocument* makeSlidesAfterCanvasPage(const uno::Reference<lang::XComponent>& xComponent,
                                          sal_Int32 nSlides)
{
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(xComponent.get());
    uno::Reference<drawing::XDrawPagesSupplier> xPagesSupplier(xComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPages> xSlides = xPagesSupplier->getDrawPages();
    while (xSlides->getCount() < nSlides)
        xSlides->insertNewByIndex(xSlides->getCount());
    unotest::MacrosTest::dispatchCommand(xComponent, u".uno:InsertCanvasSlide"_ustr, {});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(nSlides + 1), pDoc->GetSdPageCount(PageKind::Standard));
    return pDoc;
}
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentStructureTransformDeleteSlideWithCanvasPage)
{
    // Given a canvas page and 2 slides:
    createSdImpressDoc();
    SdDrawDocument* pDoc = makeSlidesAfterCanvasPage(mxComponent, 2);
    const std::map<const SdrPage*, const SdrPage*> aNotesPagesBefore = getNotesPagesOfSlides(pDoc);
    std::map<const SdrPage*, const SdrPage*> aNotesPages = aNotesPagesBefore;
    SdPage* pFirstSlide = pDoc->GetSdPage(1, PageKind::Standard);
    SdPage* pSecondSlide = pDoc->GetSdPage(2, PageKind::Standard);

    // When a transform deletes the canvas page, then it stays, and the transform reports that it
    // did not apply the command:
    CPPUNIT_ASSERT(!transformSlides(mxComponent, u"{\"DeleteSlide\": 0}"));
    checkSlidesWithCanvasPage(pDoc, aNotesPagesBefore);

    // When a transform deletes the first slide:
    CPPUNIT_ASSERT(transformSlides(mxComponent, u"{\"DeleteSlide\": 1}"));

    // Then its notes page goes with it. Without the accompanying fix in place, this test would
    // have failed: once the slide was gone, the canvas page and one slide were left, and removing
    // the page at the place of the slide was refused as if it were that last slide, so the notes
    // page stayed.
    aNotesPages.erase(pFirstSlide);
    checkSlidesWithCanvasPage(pDoc, aNotesPages);
    CPPUNIT_ASSERT_EQUAL(pSecondSlide, pDoc->GetSdPage(1, PageKind::Standard));

    // And undo brings both pages back, and redo removes both again.
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    checkSlidesWithCanvasPage(pDoc, aNotesPagesBefore);
    dispatchCommand(mxComponent, u".uno:Redo"_ustr, {});
    checkSlidesWithCanvasPage(pDoc, aNotesPages);

    // And the last slide besides the canvas page stays, with nothing left to undo.
    SfxUndoManager* pUndoManager
        = dynamic_cast<SdXImpressDocument*>(mxComponent.get())->GetDocShell()->GetUndoManager();
    const size_t nUndoCount = pUndoManager->GetUndoActionCount();
    CPPUNIT_ASSERT(!transformSlides(mxComponent, u"{\"DeleteSlide\": 1}"));
    checkSlidesWithCanvasPage(pDoc, aNotesPages);
    CPPUNIT_ASSERT_EQUAL(nUndoCount, pUndoManager->GetUndoActionCount());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentStructureTransformDeleteFirstSlideAfterCanvas)
{
    // Given a canvas page and 3 slides:
    createSdImpressDoc();
    SdXImpressDocument* pXImpressDocument = addSlidesAndCanvasPage(mxComponent);
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    SdPage* pSecondSlide = pDoc->GetSdPage(2, PageKind::Standard);

    // When a transform deletes the first slide after the canvas page and gives the slide at its
    // place a layout and a title:
    const bool bApplied
        = transformSlides(mxComponent, u"{\"JumpToSlide\": 1}, {\"DeleteSlide\": \"\"}, "
                                       u"{\"ChangeLayoutByName\": \"AUTOLAYOUT_TITLE\"}, "
                                       u"{\"SetText.0\": \"Moved up\"}");

    // Then they go to the slide that took the place of the deleted one. Without the accompanying
    // fix in place, this test would have failed: the transform went back to the canvas page
    // instead.
    CPPUNIT_ASSERT(bApplied);
    CPPUNIT_ASSERT_EQUAL(pSecondSlide, pDoc->GetSdPage(1, PageKind::Standard));
    SdrTextObj* pTitle = DynCastSdrTextObj(pSecondSlide->GetPresObj(PresObjKind::Title));
    CPPUNIT_ASSERT(pTitle);
    CPPUNIT_ASSERT(pTitle->GetOutlinerParaObject());
    CPPUNIT_ASSERT_EQUAL(u"Moved up"_ustr,
                         pTitle->GetOutlinerParaObject()->GetTextObject().GetText(0));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testRemoveSlideWithCanvasPage)
{
    // Given a canvas page and 2 slides:
    createSdImpressDoc();
    SdDrawDocument* pDoc = makeSlidesAfterCanvasPage(mxComponent, 2);
    const std::map<const SdrPage*, const SdrPage*> aNotesPagesBefore = getNotesPagesOfSlides(pDoc);
    std::map<const SdrPage*, const SdrPage*> aNotesPages = aNotesPagesBefore;
    SdPage* pFirstSlide = pDoc->GetSdPage(1, PageKind::Standard);
    uno::Reference<drawing::XDrawPagesSupplier> xPagesSupplier(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPages> xSlides = xPagesSupplier->getDrawPages();

    // When the first slide is removed through the API:
    xSlides->remove(
        uno::Reference<drawing::XDrawPage>(xSlides->getByIndex(1), uno::UNO_QUERY_THROW));

    // Then its notes page goes with it. Without the accompanying fix in place, this test would
    // have failed: the notes page stayed.
    aNotesPages.erase(pFirstSlide);
    checkSlidesWithCanvasPage(pDoc, aNotesPages);

    // And undo brings both pages back, and redo removes both again.
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    checkSlidesWithCanvasPage(pDoc, aNotesPagesBefore);
    dispatchCommand(mxComponent, u".uno:Redo"_ustr, {});
    checkSlidesWithCanvasPage(pDoc, aNotesPages);

    // And the last slide besides the canvas page stays, with nothing left to undo.
    SfxUndoManager* pUndoManager
        = dynamic_cast<SdXImpressDocument*>(mxComponent.get())->GetDocShell()->GetUndoManager();
    const size_t nUndoCount = pUndoManager->GetUndoActionCount();
    xSlides->remove(
        uno::Reference<drawing::XDrawPage>(xSlides->getByIndex(1), uno::UNO_QUERY_THROW));
    checkSlidesWithCanvasPage(pDoc, aNotesPages);
    CPPUNIT_ASSERT_EQUAL(nUndoCount, pUndoManager->GetUndoActionCount());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testLintHiddenSlideAloneBesidesCanvasPage)
{
    // Given a canvas page and a hidden slide:
    createSdImpressDoc();
    SdDrawDocument* pDoc = makeSlidesAfterCanvasPage(mxComponent, 1);
    pDoc->GetSdPage(1, PageKind::Standard)->SetExcluded(true);

    // When the lint looks for hidden slides:
    sd::lint::PresentationLint aLint(*pDoc, sd::lint::LintOptions());
    aLint.scan();

    // Then it finds none, since the deck has no slide to spare. Without the accompanying fix in
    // place, this test would have failed: the canvas page counted as a slide, and as a hidden
    // one.
    for (const std::shared_ptr<sd::lint::LintFinding>& rpFinding : aLint.getFindings())
        CPPUNIT_ASSERT(rpFinding->getCategory() != sd::lint::LintCategory::HiddenSlide);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testLintDeleteHiddenSlideBesidesCanvasPage)
{
    // Given a canvas page and 2 hidden slides:
    createSdImpressDoc();
    SdDrawDocument* pDoc = makeSlidesAfterCanvasPage(mxComponent, 2);
    pDoc->GetSdPage(1, PageKind::Standard)->SetExcluded(true);
    pDoc->GetSdPage(2, PageKind::Standard)->SetExcluded(true);
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShellBase& rBase = pXImpressDocument->GetDocShell()->GetViewShell()->GetViewShellBase();
    SfxUndoManager* pUndoManager = pXImpressDocument->GetDocShell()->GetUndoManager();

    // When the lint fix deletes the hidden slides, one after the other:
    std::vector<std::shared_ptr<sd::lint::LintFinding>> aHiddenSlides;
    {
        sd::lint::PresentationLint aLint(*pDoc, sd::lint::LintOptions());
        aLint.scan();
        for (const std::shared_ptr<sd::lint::LintFinding>& rpFinding : aLint.getFindings())
            if (rpFinding->getCategory() == sd::lint::LintCategory::HiddenSlide)
                aHiddenSlides.push_back(rpFinding);
    }
    // The canvas page is out of the slide show too, but it is no hidden slide to delete. Without
    // the accompanying fix in place, this test would have failed: it was offered for deletion.
    CPPUNIT_ASSERT_EQUAL(size_t(2), aHiddenSlides.size());
    {
        sd::lint::LintUndoGroup aUndoGroup(rBase, aHiddenSlides[0]->getUndoLabel());
        aHiddenSlides[0]->fix(rBase);
    }
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2), pDoc->GetSdPageCount(PageKind::Standard));
    const std::map<const SdrPage*, const SdrPage*> aNotesPages = getNotesPagesOfSlides(pDoc);
    const size_t nUndoCount = pUndoManager->GetUndoActionCount();
    {
        sd::lint::LintUndoGroup aUndoGroup(rBase, aHiddenSlides[1]->getUndoLabel());
        aHiddenSlides[1]->fix(rBase);
    }

    // Then the first one goes, but the second one stays as the only slide besides the canvas page,
    // with nothing left to undo. Without the accompanying fix in place, this test would have
    // failed: the removal of the slide was refused, but recorded as a step to undo.
    checkSlidesWithCanvasPage(pDoc, aNotesPages);
    CPPUNIT_ASSERT_EQUAL(nUndoCount, pUndoManager->GetUndoActionCount());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentStructureTransformKeepsCanvasPage)
{
    // Given a canvas page and 3 slides, and a transform at the first slide, the canvas page:
    createSdImpressDoc();
    SdXImpressDocument* pXImpressDocument = addSlidesAndCanvasPage(mxComponent);
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    SdPage* pCanvasPage = pDoc->GetSdPage(0, PageKind::Standard);
    const AutoLayout eCanvasLayout = pCanvasPage->GetAutoLayout();
    const size_t nCanvasObjects = pCanvasPage->GetObjCount();
    const SdrObject* pCanvasPreview = pCanvasPage->GetObj(0);
    const OUString aCanvasName = pCanvasPage->GetName();
    const AutoLayout eTitleOnly = AUTOLAYOUT_TITLE_ONLY;
    CPPUNIT_ASSERT(eCanvasLayout != eTitleOnly);

    // When it changes the layout of the slide it is at, its objects, its notes or its name:
    const bool bLayoutApplied
        = transformSlides(mxComponent, u"{\"ChangeLayoutByName\": \"AUTOLAYOUT_TITLE_ONLY\"}");
    const bool bTextApplied = transformSlides(mxComponent, u"{\"SetText.0\": \"text\"}");
    const bool bImageApplied = transformSlides(
        mxComponent, u"{\"InsertImageAt.0.0\": \"data:image/png;base64,\"}");
    const bool bNotesApplied = transformSlides(mxComponent, u"{\"SetNotes\": \"notes\"}");
    const bool bNameApplied = transformSlides(mxComponent, u"{\"RenameSlide\": \"name\"}");

    // Then the canvas page stays as it is, and the transform reports each command as not
    // applied. Without the accompanying fix in place, this test would have failed: the canvas
    // page took the layout, with its placeholders.
    CPPUNIT_ASSERT(!bLayoutApplied);
    CPPUNIT_ASSERT(!bTextApplied);
    CPPUNIT_ASSERT(!bImageApplied);
    CPPUNIT_ASSERT(!bNotesApplied);
    CPPUNIT_ASSERT(!bNameApplied);
    CPPUNIT_ASSERT_EQUAL(int(eCanvasLayout), int(pCanvasPage->GetAutoLayout()));
    CPPUNIT_ASSERT_EQUAL(nCanvasObjects, pCanvasPage->GetObjCount());
    CPPUNIT_ASSERT_EQUAL(pCanvasPreview, const_cast<const SdrObject*>(pCanvasPage->GetObj(0)));
    CPPUNIT_ASSERT_EQUAL(aCanvasName, pCanvasPage->GetName());

    // And a slide still takes the layout.
    CPPUNIT_ASSERT(transformSlides(
        mxComponent,
        u"{\"JumpToSlide\": 1}, {\"ChangeLayoutByName\": \"AUTOLAYOUT_TITLE_ONLY\"}"));
    CPPUNIT_ASSERT_EQUAL(int(eTitleOnly),
                         int(pDoc->GetSdPage(1, PageKind::Standard)->GetAutoLayout()));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentStructureApplyTemplateWithCanvasPage)
{
    // The template masters a title slide and a content slide take in a deck without a canvas page.
    static constexpr std::u16string_view aCommands
        = u"{\"ApplyTemplate\": \"Cobalt\"}, "
          u"{\"ChangeLayoutByName\": \"AUTOLAYOUT_TITLE\"}, {\"InsertMasterSlide\": 0}, "
          u"{\"ChangeLayoutByName\": \"AUTOLAYOUT_TITLE_CONTENT\"}, "
          u"{\"InsertMasterSlide\": 0}, {\"ChangeLayoutByName\": \"AUTOLAYOUT_TITLE\"}";
    createSdImpressDoc();
    transformSlides(mxComponent, aCommands);
    SdDrawDocument* pPlainDoc = dynamic_cast<SdXImpressDocument*>(mxComponent.get())->GetDoc();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(3), pPlainDoc->GetSdPageCount(PageKind::Standard));
    std::vector<OUString> aExpectedMasters;
    for (sal_uInt16 nPage = 0; nPage < 3; ++nPage)
        aExpectedMasters.push_back(
            static_cast<SdPage&>(
                pPlainDoc->GetSdPage(nPage, PageKind::Standard)->TRG_GetMasterPage())
                .GetName());
    CPPUNIT_ASSERT(aExpectedMasters[0].startsWith("Cobalt"));
    CPPUNIT_ASSERT(aExpectedMasters[0] != aExpectedMasters[1]);

    // Given a canvas page and one slide:
    createSdImpressDoc();
    SdDrawDocument* pDoc = makeSlidesAfterCanvasPage(mxComponent, 1);
    SdPage* pCanvasPage = pDoc->GetSdPage(0, PageKind::Standard);
    SdrPage* pCanvasMaster = &pCanvasPage->TRG_GetMasterPage();
    CPPUNIT_ASSERT(static_cast<SdPage*>(pCanvasMaster)->IsCanvasMasterPage());

    // When the same transform runs, at the first slide after the canvas page:
    transformSlides(mxComponent,
                    rtl::Concat2View(OUString::Concat(u"{\"JumpToSlide\": 1}, ") + aCommands));

    // Then the canvas page keeps its own master, and the slides after it take the masters they
    // take without a canvas page, the first one that of a title slide that opens the deck.
    // Without the accompanying fix in place, this test would have failed: the canvas page took a
    // master of the template, and its own master was removed as one the slides left behind.
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(4), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(pCanvasMaster, &pCanvasPage->TRG_GetMasterPage());
    CPPUNIT_ASSERT(static_cast<SdPage*>(pCanvasMaster)->IsCanvasMasterPage());
    for (sal_uInt16 nPage = 0; nPage < 3; ++nPage)
    {
        SdPage* pSlide = pDoc->GetSdPage(nPage + 1, PageKind::Standard);
        CPPUNIT_ASSERT_EQUAL(aExpectedMasters[nPage],
                             static_cast<SdPage&>(pSlide->TRG_GetMasterPage()).GetName());
    }

    // And the notes page of the canvas page keeps a master, the notes master of the canvas page,
    // although the slides left the master the canvas page was made from.
    SdPage* pCanvasNotesPage = pDoc->GetSdPage(0, PageKind::Notes);
    CPPUNIT_ASSERT(pCanvasNotesPage->TRG_HasMasterPage());
    CPPUNIT_ASSERT_EQUAL(pDoc->GetMasterPage(pCanvasMaster->GetPageNum() + 1),
                         &pCanvasNotesPage->TRG_GetMasterPage());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentStructureTransformCanvasMaster)
{
    // Given a canvas page and 3 slides, with the master of the canvas page among the masters:
    createSdImpressDoc();
    SdXImpressDocument* pXImpressDocument = addSlidesAndCanvasPage(mxComponent);
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    sal_uInt16 nCanvasMaster = 0;
    while (!pDoc->GetMasterSdPage(nCanvasMaster, PageKind::Standard)->IsCanvasMasterPage())
        ++nCanvasMaster;
    SdPage* pCanvasMaster = pDoc->GetMasterSdPage(nCanvasMaster, PageKind::Standard);
    SdrPage* pSlideMaster = &pDoc->GetSdPage(1, PageKind::Standard)->TRG_GetMasterPage();

    // When a transform inserts slides after the first slide on the master of the canvas page, by
    // its index and by its name, and on a master past the last one:
    CPPUNIT_ASSERT(transformSlides(
        mxComponent, rtl::Concat2View(u"{\"JumpToSlide\": 1}, {\"InsertMasterSlide\": "
                                      + OUString::number(nCanvasMaster) + u"}")));
    CPPUNIT_ASSERT(transformSlides(
        mxComponent, rtl::Concat2View(u"{\"JumpToSlide\": 1}, {\"InsertMasterSlideByName\": \""
                                      + pCanvasMaster->GetName() + u"\"}")));
    CPPUNIT_ASSERT(
        transformSlides(mxComponent, u"{\"JumpToSlide\": 1}, {\"InsertMasterSlide\": 99}"));

    // Then each slide takes the master of the slide it follows, and its notes page the notes
    // master of that slide. Without the accompanying fix in place, this test would have failed:
    // the slides took the master of the canvas page, which goes with the canvas page.
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(7), pDoc->GetSdPageCount(PageKind::Standard));
    SdrPage* pNotesMaster = &pDoc->GetSdPage(1, PageKind::Notes)->TRG_GetMasterPage();
    for (sal_uInt16 nPage = 2; nPage <= 4; ++nPage)
    {
        CPPUNIT_ASSERT_EQUAL(pSlideMaster,
                             &pDoc->GetSdPage(nPage, PageKind::Standard)->TRG_GetMasterPage());
        CPPUNIT_ASSERT_EQUAL(pNotesMaster,
                             &pDoc->GetSdPage(nPage, PageKind::Notes)->TRG_GetMasterPage());
    }

    // And when the slide it follows is on the master of the canvas page itself, as an older
    // version could leave it, the new slide takes the first master for slides.
    pDoc->GetSdPage(1, PageKind::Standard)->TRG_SetMasterPage(*pCanvasMaster);
    CPPUNIT_ASSERT(
        transformSlides(mxComponent, u"{\"JumpToSlide\": 1}, {\"InsertMasterSlide\": 99}"));
    SdPage* pNewSlide = pDoc->GetSdPage(2, PageKind::Standard);
    CPPUNIT_ASSERT(!static_cast<SdPage&>(pNewSlide->TRG_GetMasterPage()).IsCanvasMasterPage());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentStructureTransformCanvasMasterFirst)
{
    // Given a canvas page and one slide with a template applied, which leaves the master of the
    // canvas page as the first master:
    createSdImpressDoc();
    SdDrawDocument* pDoc = makeSlidesAfterCanvasPage(mxComponent, 1);
    transformSlides(mxComponent, u"{\"JumpToSlide\": 1}, {\"ApplyTemplate\": \"Cobalt\"}");
    CPPUNIT_ASSERT(pDoc->GetMasterSdPage(0, PageKind::Standard)->IsCanvasMasterPage());
    SdPage* pSlide = pDoc->GetSdPage(1, PageKind::Standard);

    // When a transform inserts a slide on the first master, as the server sends it, and fills it:
    const bool bApplied = transformSlides(
        mxComponent, u"{\"JumpToSlide\": 1}, {\"InsertMasterSlide\": 0}, "
                     u"{\"ChangeLayoutByName\": \"AUTOLAYOUT_TITLE_ONLY\"}");

    // Then the slide is inserted with a master for slides, and the layout goes to it, not to the
    // slide before it. Without the accompanying fix in place, this test would have failed: the
    // slide took the master of the canvas page.
    CPPUNIT_ASSERT(bApplied);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(3), pDoc->GetSdPageCount(PageKind::Standard));
    SdPage* pInserted = pDoc->GetSdPage(2, PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(&pSlide->TRG_GetMasterPage(), &pInserted->TRG_GetMasterPage());
    CPPUNIT_ASSERT_EQUAL(&pDoc->GetSdPage(1, PageKind::Notes)->TRG_GetMasterPage(),
                         &pDoc->GetSdPage(2, PageKind::Notes)->TRG_GetMasterPage());
    CPPUNIT_ASSERT_EQUAL(int(AUTOLAYOUT_TITLE_ONLY), int(pInserted->GetAutoLayout()));
    CPPUNIT_ASSERT(int(pSlide->GetAutoLayout()) != int(AUTOLAYOUT_TITLE_ONLY));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testMoveSelectedPartsToOwnPlaceWithSections)
{
    // Given 3 slides in two sections, with the second slide selected in the slide sorter:
    createSdImpressDoc();
    getSlideSorterViewShell();
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    uno::Reference<drawing::XDrawPagesSupplier> xPagesSupplier(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPages> xSlides = xPagesSupplier->getDrawPages();
    while (xSlides->getCount() < 3)
        xSlides->insertNewByIndex(xSlides->getCount());
    sd::SlideSectionManager& rMgr = pDoc->GetSectionManager();
    rMgr.AddSection(0, u"First"_ustr);
    rMgr.AddSection(2, u"Second"_ustr);
    SdPage* pSecondSlide = pDoc->GetSdPage(1, PageKind::Standard);
    // The kit selects and moves through this interface.
    vcl::ITiledRenderable* pRenderable = pXImpressDocument;
    pRenderable->setPart(1);
    pRenderable->selectPart(1, 1);
    SfxUndoManager* pUndoManager = pXImpressDocument->GetDocShell()->GetUndoManager();
    const size_t nUndoCount = pUndoManager->GetUndoActionCount();

    // When the slide is dropped after the first slide, the place it already has:
    pRenderable->moveSelectedParts(0, false, -1);

    // Then nothing is left to undo. Without the accompanying fix in place, this test would have
    // failed: the sections of the document were recorded as a step to undo that did nothing.
    CPPUNIT_ASSERT_EQUAL(pSecondSlide, pDoc->GetSdPage(1, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(nUndoCount, pUndoManager->GetUndoActionCount());

    // And a drop on its own place that makes it the first slide of the second section changes the
    // sections alone, as one step to undo, which undo takes back.
    pRenderable->moveSelectedParts(1, false, 1);
    CPPUNIT_ASSERT_EQUAL(pSecondSlide, pDoc->GetSdPage(1, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), rMgr.GetSection(1).mnStartIndex);
    CPPUNIT_ASSERT_EQUAL(nUndoCount + 1, pUndoManager->GetUndoActionCount());
    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rMgr.GetSection(1).mnStartIndex);
    CPPUNIT_ASSERT_EQUAL(nUndoCount, pUndoManager->GetUndoActionCount());

    // And a drop after the last slide moves it, as one step to undo.
    pRenderable->moveSelectedParts(2, false, -1);
    CPPUNIT_ASSERT_EQUAL(pSecondSlide, pDoc->GetSdPage(2, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(nUndoCount + 1, pUndoManager->GetUndoActionCount());
}

namespace
{
/// Six slides in the sections First, Second and Third of two slides each, with a slide sorter.
sd::SlideSectionManager& createThreeSections(SdXImpressDocument& rXImpressDocument)
{
    uno::Reference<drawing::XDrawPagesSupplier> xPagesSupplier(
        static_cast<cppu::OWeakObject*>(&rXImpressDocument), uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPages> xSlides = xPagesSupplier->getDrawPages();
    while (xSlides->getCount() < 6)
        xSlides->insertNewByIndex(xSlides->getCount());
    sd::SlideSectionManager& rMgr = rXImpressDocument.GetDoc()->GetSectionManager();
    rMgr.AddSection(0, u"First"_ustr);
    rMgr.AddSection(2, u"Second"_ustr);
    rMgr.AddSection(4, u"Third"_ustr);
    return rMgr;
}
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testMoveSelectedPartsOfWholeSection)
{
    // A section keeps its name and its slides when all of its slides are dropped after the last
    // slide. It used to be removed, and its slides joined the section Third.
    createSdImpressDoc();
    getSlideSorterViewShell();
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    sd::SlideSectionManager& rMgr = createThreeSections(*pXImpressDocument);
    SdPage* pFirstOfSecond = pDoc->GetSdPage(2, PageKind::Standard);
    vcl::ITiledRenderable* pRenderable = pXImpressDocument;
    pRenderable->setPart(2);
    pRenderable->selectPart(2, 1);
    pRenderable->selectPart(3, 1);
    SfxUndoManager* pUndoManager = pXImpressDocument->GetDocShell()->GetUndoManager();
    const size_t nUndoCount = pUndoManager->GetUndoActionCount();

    pRenderable->moveSelectedParts(5, false, -1);

    CPPUNIT_ASSERT_EQUAL(pFirstOfSecond, pDoc->GetSdPage(4, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), rMgr.GetSectionCount());
    CPPUNIT_ASSERT_EQUAL(u"Third"_ustr, rMgr.GetSection(1).maName);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rMgr.GetSection(1).mnStartIndex);
    CPPUNIT_ASSERT_EQUAL(u"Second"_ustr, rMgr.GetSection(2).maName);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(4), rMgr.GetSection(2).mnStartIndex);

    // The pages and the sections go back in one step.
    CPPUNIT_ASSERT_EQUAL(nUndoCount + 1, pUndoManager->GetUndoActionCount());
    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(pFirstOfSecond, pDoc->GetSdPage(2, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(u"Second"_ustr, rMgr.GetSection(1).maName);
    CPPUNIT_ASSERT_EQUAL(u"Third"_ustr, rMgr.GetSection(2).maName);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testMoveSelectedPartsOfWholeSectionToStart)
{
    // Two sections of the same size change places when all slides of the second are dropped
    // above the first. Every start index stays as it was, so only the names tell the change.
    createSdImpressDoc();
    getSlideSorterViewShell();
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    sd::SlideSectionManager& rMgr = createThreeSections(*pXImpressDocument);
    SdPage* pFirstOfSecond = pDoc->GetSdPage(2, PageKind::Standard);
    vcl::ITiledRenderable* pRenderable = pXImpressDocument;
    pRenderable->setPart(2);
    pRenderable->selectPart(2, 1);
    pRenderable->selectPart(3, 1);

    pRenderable->moveSelectedParts(-1, false, -1);

    CPPUNIT_ASSERT_EQUAL(pFirstOfSecond, pDoc->GetSdPage(0, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), rMgr.GetSectionCount());
    CPPUNIT_ASSERT_EQUAL(u"Second"_ustr, rMgr.GetSection(0).maName);
    CPPUNIT_ASSERT_EQUAL(u"First"_ustr, rMgr.GetSection(1).maName);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rMgr.GetSection(1).mnStartIndex);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testMoveSelectedPartsOfWholeSectionIntoAnother)
{
    // All slides of a section dropped between the two slides of another section join that
    // section, and the section they left is gone.
    createSdImpressDoc();
    getSlideSorterViewShell();
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    sd::SlideSectionManager& rMgr = createThreeSections(*pXImpressDocument);
    SdPage* pFirstOfSecond = pDoc->GetSdPage(2, PageKind::Standard);
    vcl::ITiledRenderable* pRenderable = pXImpressDocument;
    pRenderable->setPart(2);
    pRenderable->selectPart(2, 1);
    pRenderable->selectPart(3, 1);

    pRenderable->moveSelectedParts(0, false, -1);

    CPPUNIT_ASSERT_EQUAL(pFirstOfSecond, pDoc->GetSdPage(1, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rMgr.GetSectionCount());
    CPPUNIT_ASSERT_EQUAL(u"First"_ustr, rMgr.GetSection(0).maName);
    CPPUNIT_ASSERT_EQUAL(u"Third"_ustr, rMgr.GetSection(1).maName);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(4), rMgr.GetSection(1).mnStartIndex);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testMoveSelectedPartsOfWholeSectionAfterCanvasPage)
{
    // All slides of the second section dropped right after the canvas page make it the first
    // section, which takes the canvas page from the section that held it.
    createSdImpressDoc();
    getSlideSorterViewShell();
    SdXImpressDocument* pXImpressDocument = addSlidesAndCanvasPage(mxComponent);
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    sd::SlideSectionManager& rMgr = pDoc->GetSectionManager();
    rMgr.AddSection(0, u"First"_ustr);
    rMgr.AddSection(2, u"Second"_ustr);
    SdPage* pOnlySlideOfFirst = pDoc->GetSdPage(1, PageKind::Standard);
    vcl::ITiledRenderable* pRenderable = pXImpressDocument;
    pRenderable->setPart(2);
    pRenderable->selectPart(2, 1);
    pRenderable->selectPart(3, 1);

    pRenderable->moveSelectedParts(0, false, -1);

    CPPUNIT_ASSERT(pDoc->GetSdPage(0, PageKind::Standard)->IsCanvasPage());
    CPPUNIT_ASSERT_EQUAL(pOnlySlideOfFirst, pDoc->GetSdPage(3, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rMgr.GetSectionCount());
    CPPUNIT_ASSERT_EQUAL(u"Second"_ustr, rMgr.GetSection(0).maName);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), rMgr.GetSection(0).mnStartIndex);
    CPPUNIT_ASSERT_EQUAL(u"First"_ustr, rMgr.GetSection(1).maName);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), rMgr.GetSection(1).mnStartIndex);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testMoveSlideSection)
{
    // A section moves past several others in one step, here the last of three to the first place.
    createSdImpressDoc();
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    sd::SlideSectionManager& rMgr = createThreeSections(*pXImpressDocument);
    SdPage* pFirstOfThird = pDoc->GetSdPage(4, PageKind::Standard);
    SfxUndoManager* pUndoManager = pXImpressDocument->GetDocShell()->GetUndoManager();
    const size_t nUndoCount = pUndoManager->GetUndoActionCount();

    uno::Sequence<beans::PropertyValue> aArgs(
        comphelper::InitPropertySequence({ { u"SectionIndex"_ustr, uno::Any(sal_Int32(2)) },
                                           { u"NewIndex"_ustr, uno::Any(sal_Int32(0)) } }));
    dispatchCommand(mxComponent, u".uno:MoveSlideSection"_ustr, aArgs);

    CPPUNIT_ASSERT_EQUAL(pFirstOfThird, pDoc->GetSdPage(0, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(u"Third"_ustr, rMgr.GetSection(0).maName);
    CPPUNIT_ASSERT_EQUAL(u"First"_ustr, rMgr.GetSection(1).maName);
    CPPUNIT_ASSERT_EQUAL(u"Second"_ustr, rMgr.GetSection(2).maName);

    // The pages and the sections go back in one step.
    CPPUNIT_ASSERT_EQUAL(nUndoCount + 1, pUndoManager->GetUndoActionCount());
    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(pFirstOfThird, pDoc->GetSdPage(4, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(u"First"_ustr, rMgr.GetSection(0).maName);

    // An index that names no section changes nothing and leaves nothing to undo.
    aArgs = comphelper::InitPropertySequence({ { u"SectionIndex"_ustr, uno::Any(sal_Int32(7)) },
                                               { u"NewIndex"_ustr, uno::Any(sal_Int32(0)) } });
    dispatchCommand(mxComponent, u".uno:MoveSlideSection"_ustr, aArgs);
    CPPUNIT_ASSERT_EQUAL(u"First"_ustr, rMgr.GetSection(0).maName);
    CPPUNIT_ASSERT_EQUAL(nUndoCount, pUndoManager->GetUndoActionCount());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testRedoDeleteSlideKeepsPosition)
{
    // Redoing the deletion of a slide leaves the current slide where the deleted one was, as the
    // deletion itself did, instead of going back to the first slide.
    createSdImpressDoc();
    for (int i = 0; i < 5; ++i)
        dispatchCommand(mxComponent, u".uno:InsertPage"_ustr, {});

    // The slide sorter keeps its own selection in step with undo and redo.
    getSlideSorterViewShell();

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    CPPUNIT_ASSERT_EQUAL(6, pImpressDocument->getParts());
    pImpressDocument->setPart(3);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(3, pImpressDocument->getPart());

    dispatchCommand(mxComponent, u".uno:DeletePage"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(5, pImpressDocument->getParts());
    CPPUNIT_ASSERT_EQUAL(3, pImpressDocument->getPart());

    // Undo brings the deleted slide back as the current slide.
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(6, pImpressDocument->getParts());
    CPPUNIT_ASSERT_EQUAL(3, pImpressDocument->getPart());

    dispatchCommand(mxComponent, u".uno:Redo"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(5, pImpressDocument->getParts());
    CPPUNIT_ASSERT_EQUAL(3, pImpressDocument->getPart());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testUndoDeleteSlideBeforeSectionKeepsPosition)
{
    // Undoing the deletion of a slide brings it back as the current slide when the deletion also
    // moved the start of a section, instead of going to the first slide.
    createSdImpressDoc();
    for (int i = 0; i < 5; ++i)
        dispatchCommand(mxComponent, u".uno:InsertPage"_ustr, {});

    // The slide sorter keeps its own selection in step with undo and redo.
    getSlideSorterViewShell();

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    CPPUNIT_ASSERT_EQUAL(6, pImpressDocument->getParts());

    // A section starts at the fifth slide.
    pImpressDocument->setPart(4);
    Scheduler::ProcessEventsToIdle();
    dispatchCommand(mxComponent, u".uno:AddSlideSection"_ustr, {});
    sd::SlideSectionManager& rSections = pImpressDocument->GetDoc()->GetSectionManager();
    const sal_Int32 nSection = rSections.GetSectionCount() - 1;
    CPPUNIT_ASSERT_EQUAL(sal_Int32(4), rSections.GetSection(nSection).mnStartIndex);

    // Deleting the fourth slide moves the start of the section up by one slide.
    pImpressDocument->setPart(3);
    Scheduler::ProcessEventsToIdle();
    dispatchCommand(mxComponent, u".uno:DeletePage"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(5, pImpressDocument->getParts());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), rSections.GetSection(nSection).mnStartIndex);
    CPPUNIT_ASSERT_EQUAL(3, pImpressDocument->getPart());

    // Undo brings back the slide and the start of the section, and the slide is the current one.
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(6, pImpressDocument->getParts());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(4), rSections.GetSection(nSection).mnStartIndex);
    CPPUNIT_ASSERT_EQUAL(3, pImpressDocument->getPart());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentCut)
{
    // Test cutting slides and verifying the document state afterwards
    createSdImpressDoc("odp/tdf96206.odp");

    // Get the slide sorter and controller
    sd::slidesorter::SlideSorterViewShell* pSSVS = getSlideSorterViewShell();
    auto& rSSController = pSSVS->GetSlideSorter().GetController();

    // Get document and initial page count
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    // Get initial page count
    const sal_uInt16 nInitialPageCount = pDoc->GetSdPageCount(PageKind::Standard);
    CPPUNIT_ASSERT(nInitialPageCount > 0);

    // Select all slides
    rSSController.GetPageSelector().SelectAllPages();

    // Check that slides are selected
    CPPUNIT_ASSERT(rSSController.GetPageSelector().GetSelectedPageCount() > 0);

    // Cut the selected slides
    rSSController.GetClipboard().DoCut();

    // Paste the cut slides
    rSSController.GetClipboard().DoPaste();

    // After pasting, we should have at least the initial number of pages
    const sal_uInt16 nPageCountAfterPaste = pDoc->GetSdPageCount(PageKind::Standard);
    CPPUNIT_ASSERT(nPageCountAfterPaste >= nInitialPageCount);

    // Verify that master page count remains unchanged throughout the operation
    const sal_uInt16 nMasterPageCount = pDoc->GetMasterSdPageCount(PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2), nMasterPageCount);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf96708)
{
    createSdImpressDoc("odp/tdf96708.odp");

    sd::slidesorter::SlideSorterViewShell* pSSVS = getSlideSorterViewShell();
    auto& rSSController = pSSVS->GetSlideSorter().GetController();
    auto& rPageSelector = rSSController.GetPageSelector();

    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    const sal_uInt16 nMasterPageCnt1 = pDoc->GetMasterSdPageCount(PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(4), nMasterPageCnt1);
    rSSController.GetClipboard().DoCopy();
    rPageSelector.SelectAllPages();

    // Now wait for timers to trigger creation of auto-layout
    osl::Thread::wait(std::chrono::milliseconds(100));
    Scheduler::ProcessEventsToIdle();

    rSSController.GetClipboard().DoPaste();

    // tdf#151802: pasting the pages back brought a master page along that was the same as one
    // already there, so the count grew by one
    const sal_uInt16 nMasterPageCnt2 = pDoc->GetMasterSdPageCount(PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(nMasterPageCnt1, nMasterPageCnt2);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf45617_default_master)
{
    // Copying/pasting slide referring to a master page.
    createSdImpressDoc("odp/tdf96206.odp");

    sd::slidesorter::SlideSorterViewShell* pSSVS = getSlideSorterViewShell();
    auto& rSSController = pSSVS->GetSlideSorter().GetController();

    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    const sal_uInt16 nMasterPageCnt1 = pDoc->GetMasterSdPageCount(PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2), nMasterPageCnt1);
    rSSController.GetClipboard().DoCopy(true);
    rSSController.GetClipboard().DoPaste(true);
    const sal_uInt16 nMasterPageCnt2 = pDoc->GetMasterSdPageCount(PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(nMasterPageCnt1 + 1), nMasterPageCnt2);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf45617)
{
    // Copying/pasting slide referring to a master page.
    createSdImpressDoc("odp/tdf96708.odp");

    sd::slidesorter::SlideSorterViewShell* pSSVS = getSlideSorterViewShell();
    auto& rSSController = pSSVS->GetSlideSorter().GetController();

    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    const sal_uInt16 nMasterPageCnt1 = pDoc->GetMasterSdPageCount(PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(4), nMasterPageCnt1);
    rSSController.GetClipboard().DoCopy(true);
    rSSController.GetClipboard().DoPaste(true);
    const sal_uInt16 nMasterPageCnt2 = pDoc->GetMasterSdPageCount(PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(nMasterPageCnt1 + 1), nMasterPageCnt2);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf45617_test_master_name)
{
    // Copying/pasting slide referring to a master page.
    createSdImpressDoc("odp/tdf96708.odp");

    sd::slidesorter::SlideSorterViewShell* pSSVS = getSlideSorterViewShell();
    auto& rSSController = pSSVS->GetSlideSorter().GetController();
    // Get the master page name
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    SdPage* pMasterPage = pDoc->GetMasterSdPage(0, PageKind::Standard);
    OUString aMasterPageName = pMasterPage->GetName();
    CPPUNIT_ASSERT_EQUAL(u"Master0"_ustr, aMasterPageName);
    rSSController.GetClipboard().DoCopy(true);
    rSSController.GetClipboard().DoPaste(true);
    SdPage* pNewMasterPage = pDoc->GetMasterSdPage(4, PageKind::Standard);
    OUString aNewMasterPageName = pNewMasterPage->GetName();
    CPPUNIT_ASSERT_EQUAL(u"1_Master0"_ustr, aNewMasterPageName);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf45617_test_default_master_name)
{
    // Copying/pasting slide referring to a master page.
    createSdImpressDoc();

    sd::slidesorter::SlideSorterViewShell* pSSVS = getSlideSorterViewShell();
    auto& rSSController = pSSVS->GetSlideSorter().GetController();
    // Get the master page name
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    SdPage* pMasterPage = pDoc->GetMasterSdPage(0, PageKind::Standard);
    OUString aMasterPageName = pMasterPage->GetName();
    CPPUNIT_ASSERT_EQUAL(u"Default"_ustr, aMasterPageName);

    rSSController.GetClipboard().DoCopy(true);
    rSSController.GetClipboard().DoPaste(true);

    SdPage* pNewMasterPage = pDoc->GetMasterSdPage(0, PageKind::Standard);
    OUString aNewMasterPageName = pNewMasterPage->GetName();
    CPPUNIT_ASSERT_EQUAL(u"1_Default"_ustr, aNewMasterPageName);

    rSSController.GetClipboard().DoPaste(true);

    SdPage* pNewMasterPage2 = pDoc->GetMasterSdPage(1, PageKind::Standard);
    OUString aNewMasterPageName2 = pNewMasterPage2->GetName();
    CPPUNIT_ASSERT_EQUAL(u"2_Default"_ustr, aNewMasterPageName2);
}
CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf45617_basic_master_name)
{
    // Basic test for copying/pasting slide referring to a master page
    createSdImpressDoc("odp/tdf96708.odp");

    sd::slidesorter::SlideSorterViewShell* pSSVS = getSlideSorterViewShell();
    auto& rSSController = pSSVS->GetSlideSorter().GetController();

    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    SdPage* pMasterPage = pDoc->GetMasterSdPage(0, PageKind::Standard);
    OUString aMasterPageName = pMasterPage->GetName();
    CPPUNIT_ASSERT_EQUAL(u"Master0"_ustr, aMasterPageName);

    rSSController.GetClipboard().DoCopy(true);
    rSSController.GetClipboard().DoPaste(true);

    SdPage* pNewMasterPage = pDoc->GetMasterSdPage(4, PageKind::Standard);
    OUString aNewMasterPageName = pNewMasterPage->GetName();
    CPPUNIT_ASSERT_EQUAL(u"1_Master0"_ustr, aNewMasterPageName);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf45617_leading_underscore_master_name)
{
    // Test master page name with underscore at first position
    createSdImpressDoc("odp/tdf96708.odp");

    sd::slidesorter::SlideSorterViewShell* pSSVS = getSlideSorterViewShell();
    auto& rSSController = pSSVS->GetSlideSorter().GetController();

    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    SdPage* pMasterPage = pDoc->GetMasterSdPage(0, PageKind::Standard);
    // Rename the master page with leading underscore
    pDoc->RenameLayoutTemplate(pMasterPage->GetLayoutName(), u"_Master0"_ustr);

    OUString aMasterPageName = pMasterPage->GetName();
    CPPUNIT_ASSERT_EQUAL(u"_Master0"_ustr, aMasterPageName);

    rSSController.GetClipboard().DoCopy(true);
    rSSController.GetClipboard().DoPaste(true);

    SdPage* pNewMasterPage = pDoc->GetMasterSdPage(4, PageKind::Standard);
    OUString aNewMasterPageName = pNewMasterPage->GetName();
    CPPUNIT_ASSERT_EQUAL(u"1__Master0"_ustr, aNewMasterPageName);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf45617_middle_underscore_master_name)
{
    // Test master page name with underscore in the middle
    createSdImpressDoc("odp/tdf96708.odp");

    sd::slidesorter::SlideSorterViewShell* pSSVS = getSlideSorterViewShell();
    auto& rSSController = pSSVS->GetSlideSorter().GetController();

    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    SdPage* pMasterPage = pDoc->GetMasterSdPage(0, PageKind::Standard);
    // Rename the master page with middle underscore
    pDoc->RenameLayoutTemplate(pMasterPage->GetLayoutName(), u"Master_0"_ustr);

    OUString aMasterPageName = pMasterPage->GetName();
    CPPUNIT_ASSERT_EQUAL(u"Master_0"_ustr, aMasterPageName);

    rSSController.GetClipboard().DoCopy(true);
    rSSController.GetClipboard().DoPaste(true);

    SdPage* pNewMasterPage = pDoc->GetMasterSdPage(4, PageKind::Standard);
    OUString aNewMasterPageName = pNewMasterPage->GetName();
    CPPUNIT_ASSERT_EQUAL(u"1_Master_0"_ustr, aNewMasterPageName);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf45617_trailing_underscore_master_name)
{
    // Test master page name with underscore at the end
    createSdImpressDoc("odp/tdf96708.odp");

    sd::slidesorter::SlideSorterViewShell* pSSVS = getSlideSorterViewShell();
    auto& rSSController = pSSVS->GetSlideSorter().GetController();

    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    SdPage* pMasterPage = pDoc->GetMasterSdPage(0, PageKind::Standard);
    // Rename the master page with trailing underscore
    pDoc->RenameLayoutTemplate(pMasterPage->GetLayoutName(), u"Master0_"_ustr);

    OUString aMasterPageName = pMasterPage->GetName();
    CPPUNIT_ASSERT_EQUAL(u"Master0_"_ustr, aMasterPageName);

    rSSController.GetClipboard().DoCopy(true);
    rSSController.GetClipboard().DoPaste(true);

    SdPage* pNewMasterPage = pDoc->GetMasterSdPage(4, PageKind::Standard);
    OUString aNewMasterPageName = pNewMasterPage->GetName();
    CPPUNIT_ASSERT_EQUAL(u"1_Master0_"_ustr, aNewMasterPageName);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf45617_space_in_master_name)
{
    // Test master page name with space in the middle
    createSdImpressDoc("odp/tdf96708.odp");

    sd::slidesorter::SlideSorterViewShell* pSSVS = getSlideSorterViewShell();
    auto& rSSController = pSSVS->GetSlideSorter().GetController();

    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    SdPage* pMasterPage = pDoc->GetMasterSdPage(0, PageKind::Standard);
    // Rename the master page with space in the middle
    pDoc->RenameLayoutTemplate(pMasterPage->GetLayoutName(), u"Master 0"_ustr);

    OUString aMasterPageName = pMasterPage->GetName();
    CPPUNIT_ASSERT_EQUAL(u"Master 0"_ustr, aMasterPageName);

    rSSController.GetClipboard().DoCopy(true);
    rSSController.GetClipboard().DoPaste(true);

    SdPage* pNewMasterPage = pDoc->GetMasterSdPage(4, PageKind::Standard);
    OUString aNewMasterPageName = pNewMasterPage->GetName();
    CPPUNIT_ASSERT_EQUAL(u"1_Master 0"_ustr, aNewMasterPageName);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf45617_Double_Copy)
{
    // Test master page name with double copy
    createSdImpressDoc();

    sd::slidesorter::SlideSorterViewShell* pSSVS = getSlideSorterViewShell();
    auto& rSSController = pSSVS->GetSlideSorter().GetController();
    // Set edit master page mode
    rSSController.ChangeEditMode(EditMode::MasterPage);

    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    // Get the master page name
    const sal_uInt16 nMasterPageCnt1 = pDoc->GetMasterSdPageCount(PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(1), nMasterPageCnt1);
    SdPage* pMasterPage = pDoc->GetMasterSdPage(0, PageKind::Standard);
    // Rename the master page with master name
    pDoc->RenameLayoutTemplate(pMasterPage->GetLayoutName(), u"master"_ustr);
    OUString aMasterPageName = pMasterPage->GetName();
    CPPUNIT_ASSERT_EQUAL(u"master"_ustr, aMasterPageName);

    // Reselect the master page
    rSSController.GetPageSelector().DeselectAllPages();
    rSSController.GetPageSelector().SelectPage(pMasterPage);

    // Copy and paste the master page
    rSSController.GetClipboard().DoCopy(true);
    rSSController.GetClipboard().DoPaste(true);

    const sal_uInt16 nMasterPageCnt2 = pDoc->GetMasterSdPageCount(PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2), nMasterPageCnt2);

    SdPage* pNewMasterPage = pDoc->GetMasterSdPage(1, PageKind::Standard);
    OUString aNewMasterPageName = pNewMasterPage->GetName();
    CPPUNIT_ASSERT_EQUAL(u"1_master"_ustr, aNewMasterPageName);

    // Reselect the master page
    rSSController.GetPageSelector().DeselectAllPages();
    rSSController.GetPageSelector().SelectPage(pMasterPage);

    // Copy again
    rSSController.GetClipboard().DoCopy(true);
    rSSController.GetClipboard().DoPaste(true);
    const sal_uInt16 nMasterPageCnt3 = pDoc->GetMasterSdPageCount(PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(3), nMasterPageCnt3);
    SdPage* pNewMasterPage2 = pDoc->GetMasterSdPage(2, PageKind::Standard);
    OUString aNewMasterPageName2 = pNewMasterPage2->GetName();
    CPPUNIT_ASSERT_EQUAL(u"2_master"_ustr, aNewMasterPageName2);

    // Reselect the master page
    rSSController.GetPageSelector().DeselectAllPages();
    rSSController.GetPageSelector().SelectPage(pMasterPage);

    // Copy again
    rSSController.GetClipboard().DoCopy(true);
    rSSController.GetClipboard().DoPaste(true);

    const sal_uInt16 nMasterPageCnt4 = pDoc->GetMasterSdPageCount(PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(4), nMasterPageCnt4);
    SdPage* pNewMasterPage3 = pDoc->GetMasterSdPage(3, PageKind::Standard);
    OUString aNewMasterPageName3 = pNewMasterPage3->GetName();
    CPPUNIT_ASSERT_EQUAL(u"3_master"_ustr, aNewMasterPageName3);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf45617_Double_Copy_Default)
{
    // Test master page name with double copy
    createSdImpressDoc();

    sd::slidesorter::SlideSorterViewShell* pSSVS = getSlideSorterViewShell();
    auto& rSSController = pSSVS->GetSlideSorter().GetController();
    // Set edit master page mode
    rSSController.ChangeEditMode(EditMode::MasterPage);

    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    // Get the master page name
    const sal_uInt16 nMasterPageCnt1 = pDoc->GetMasterSdPageCount(PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(1), nMasterPageCnt1);
    SdPage* pMasterPage = pDoc->GetMasterSdPage(0, PageKind::Standard);
    // Rename the master page with default name
    pDoc->RenameLayoutTemplate(pMasterPage->GetLayoutName(), u"Default"_ustr);
    OUString aMasterPageName = pMasterPage->GetName();
    CPPUNIT_ASSERT_EQUAL(u"Default"_ustr, aMasterPageName);

    // Reselect the master page
    rSSController.GetPageSelector().DeselectAllPages();
    rSSController.GetPageSelector().SelectPage(pMasterPage);

    // Copy and paste the master page
    rSSController.GetClipboard().DoCopy(true);
    rSSController.GetClipboard().DoPaste(true);

    const sal_uInt16 nMasterPageCnt2 = pDoc->GetMasterSdPageCount(PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(2), nMasterPageCnt2);

    SdPage* pNewMasterPage = pDoc->GetMasterSdPage(1, PageKind::Standard);
    OUString aNewMasterPageName = pNewMasterPage->GetName();
    CPPUNIT_ASSERT_EQUAL(u"1_Default"_ustr, aNewMasterPageName);

    // Reselect the master page
    rSSController.GetPageSelector().DeselectAllPages();
    rSSController.GetPageSelector().SelectPage(pMasterPage);
    // Copy again
    rSSController.GetClipboard().DoCopy(true);
    rSSController.GetClipboard().DoPaste(true);
    const sal_uInt16 nMasterPageCnt3 = pDoc->GetMasterSdPageCount(PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(3), nMasterPageCnt3);
    SdPage* pNewMasterPage2 = pDoc->GetMasterSdPage(2, PageKind::Standard);
    OUString aNewMasterPageName2 = pNewMasterPage2->GetName();
    CPPUNIT_ASSERT_EQUAL(u"2_Default"_ustr, aNewMasterPageName2);

    // Reselect the master page
    rSSController.GetPageSelector().DeselectAllPages();
    rSSController.GetPageSelector().SelectPage(pMasterPage);
    // Copy again
    rSSController.GetClipboard().DoCopy(true);
    rSSController.GetClipboard().DoPaste(true);
    const sal_uInt16 nMasterPageCnt4 = pDoc->GetMasterSdPageCount(PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(4), nMasterPageCnt4);
    SdPage* pNewMasterPage3 = pDoc->GetMasterSdPage(3, PageKind::Standard);
    OUString aNewMasterPageName3 = pNewMasterPage3->GetName();
    CPPUNIT_ASSERT_EQUAL(u"3_Default"_ustr, aNewMasterPageName3);
}
CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf45617_Double_Copy_CopiedPage)
{
    // Test master page name with double copy for copied page which doesn't have a normal page created
    createSdImpressDoc("odp/tdf96708.odp");
    sd::slidesorter::SlideSorterViewShell* pSSVS = getSlideSorterViewShell();
    auto& rSSController = pSSVS->GetSlideSorter().GetController();
    // Set edit master page mode
    rSSController.ChangeEditMode(EditMode::MasterPage);
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    // Get the master page name
    const sal_uInt16 nMasterPageCnt1 = pDoc->GetMasterSdPageCount(PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(4), nMasterPageCnt1);
    SdPage* pMasterPage = pDoc->GetMasterSdPage(3, PageKind::Standard);
    OUString aMasterPageName = pMasterPage->GetName();
    CPPUNIT_ASSERT_EQUAL(u"Master3"_ustr, aMasterPageName);

    // Reselect the master page
    rSSController.GetPageSelector().DeselectAllPages();
    rSSController.GetPageSelector().SelectPage(pMasterPage);
    // Copy and paste the master page
    rSSController.GetClipboard().DoCopy(true);
    rSSController.GetClipboard().DoPaste(true);

    const sal_uInt16 nMasterPageCnt2 = pDoc->GetMasterSdPageCount(PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(5), nMasterPageCnt2);
    SdPage* pNewMasterPage = pDoc->GetMasterSdPage(4, PageKind::Standard);
    OUString aNewMasterPageName = pNewMasterPage->GetName();
    CPPUNIT_ASSERT_EQUAL(u"1_Master3"_ustr, aNewMasterPageName);

    // Reselect the master page
    rSSController.GetPageSelector().DeselectAllPages();
    rSSController.GetPageSelector().SelectPage(pNewMasterPage);
    // Copy again
    rSSController.GetClipboard().DoCopy(true);
    rSSController.GetClipboard().DoPaste(true);

    const sal_uInt16 nMasterPageCnt3 = pDoc->GetMasterSdPageCount(PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(6), nMasterPageCnt3);
    SdPage* pNewMasterPage2 = pDoc->GetMasterSdPage(5, PageKind::Standard);
    OUString aNewMasterPageName2 = pNewMasterPage2->GetName();
    CPPUNIT_ASSERT_EQUAL(u"2_Master3"_ustr, aNewMasterPageName2);

    // Reselect the master page
    rSSController.GetPageSelector().DeselectAllPages();
    rSSController.GetPageSelector().SelectPage(pNewMasterPage2);
    // Copy again
    rSSController.GetClipboard().DoCopy(true);
    rSSController.GetClipboard().DoPaste(true);

    const sal_uInt16 nMasterPageCnt4 = pDoc->GetMasterSdPageCount(PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(7), nMasterPageCnt4);
    SdPage* pNewMasterPage3 = pDoc->GetMasterSdPage(6, PageKind::Standard);
    OUString aNewMasterPageName3 = pNewMasterPage3->GetName();
    CPPUNIT_ASSERT_EQUAL(u"3_Master3"_ustr, aNewMasterPageName3);

    // Reselect the master page
    rSSController.GetPageSelector().DeselectAllPages();
    rSSController.GetPageSelector().SelectPage(pNewMasterPage);
    // Copy again
    rSSController.GetClipboard().DoCopy(true);
    rSSController.GetClipboard().DoPaste(true);

    const sal_uInt16 nMasterPageCnt5 = pDoc->GetMasterSdPageCount(PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(8), nMasterPageCnt5);
    SdPage* pNewMasterPage4 = pDoc->GetMasterSdPage(7, PageKind::Standard);
    OUString aNewMasterPageName4 = pNewMasterPage4->GetName();
    CPPUNIT_ASSERT_EQUAL(u"4_Master3"_ustr, aNewMasterPageName4);
}
CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPasteMasterFromOtherPresentation)
{
    // Given a presentation in master view, with its master copied:
    createSdImpressDoc("odp/4-3.odp");
    sd::slidesorter::controller::SlideSorterController& rSrcCtl
        = getSlideSorterViewShell()->GetSlideSorter().GetController();
    rSrcCtl.ChangeEditMode(EditMode::MasterPage);
    auto pSrcImpress = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdPage* pSrcMaster = pSrcImpress->GetDoc()->GetMasterSdPage(0, PageKind::Standard);
    rSrcCtl.GetPageSelector().DeselectAllPages();
    rSrcCtl.GetPageSelector().SelectPage(pSrcMaster);
    rSrcCtl.GetClipboard().DoCopy(true);
    // The other presentation reads the copy from the clipboard.
    SdModule::get()->pTransferClip = nullptr;

    // When pasting into another presentation with two masters, which shows its first master:
    mxComponent2 = loadFromDesktop(createFileURL(u"odp/16-9.odp"),
                                   u"com.sun.star.presentation.PresentationDocument"_ustr);
    auto* pDstImpress = dynamic_cast<SdXImpressDocument*>(mxComponent2.get());
    SdDrawDocument* pDstDoc = pDstImpress->GetDoc();
    uno::Reference<drawing::XMasterPagesSupplier> xDstMasters(mxComponent2, uno::UNO_QUERY_THROW);
    xDstMasters->getMasterPages()->insertNewByIndex(1);
    SdPage* pDstFirstMaster = pDstDoc->GetMasterSdPage(0, PageKind::Standard);
    SdPage* pDstSecondMaster = pDstDoc->GetMasterSdPage(1, PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2), pDstDoc->GetMasterSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(1), pDstDoc->GetSdPageCount(PageKind::Standard));
    dispatchCommand(mxComponent2, u".uno:SlideMasterPage"_ustr, {});
    sd::slidesorter::controller::SlideSorterController& rDstCtl
        = getSlideSorterViewShell(mxComponent2)->GetSlideSorter().GetController();
    rDstCtl.ChangeEditMode(EditMode::MasterPage);
    shareClipboard(mxComponent, mxComponent2); // for Kit case
    {
        // The pages of the two presentations differ in size, and the kit pastes without asking
        // whether to scale the objects.
        comphelper::COKit::setActive(true);
        comphelper::ScopeGuard aKitGuard([] { comphelper::COKit::setActive(false); });
        CPPUNIT_ASSERT(rDstCtl.GetClipboard().PasteSlidesFromSystemClipboard());
    }

    // Then the copied master is added below the shown master, and no slide is added. Without the
    // accompanying fix in place, this test would have failed: the paste added no master.
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(3), pDstDoc->GetMasterSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(1), pDstDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(pDstFirstMaster, pDstDoc->GetMasterSdPage(0, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(pDstSecondMaster, pDstDoc->GetMasterSdPage(2, PageKind::Standard));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPasteMasterInMasterView)
{
    // Given a presentation with two masters in master view, which shows the first master, with
    // that master copied the way the kit copies it:
    createSdImpressDoc("odp/4-3.odp");
    uno::Reference<drawing::XMasterPagesSupplier> xMasters(mxComponent, uno::UNO_QUERY_THROW);
    xMasters->getMasterPages()->insertNewByIndex(1);
    dispatchCommand(mxComponent, u".uno:SlideMasterPage"_ustr, {});
    sd::slidesorter::controller::SlideSorterController& rCtl
        = getSlideSorterViewShell()->GetSlideSorter().GetController();
    rCtl.ChangeEditMode(EditMode::MasterPage);
    SdDrawDocument* pDoc = dynamic_cast<SdXImpressDocument*>(mxComponent.get())->GetDoc();
    SdPage* pFirstMaster = pDoc->GetMasterSdPage(0, PageKind::Standard);
    SdPage* pSecondMaster = pDoc->GetMasterSdPage(1, PageKind::Standard);
    rCtl.GetPageSelector().DeselectAllPages();
    rCtl.GetPageSelector().SelectPage(pFirstMaster);
    dispatchCommand(mxComponent, u".uno:CopySlide"_ustr, {});

    // When pasting into the same master view:
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});

    // Then the copy of the master is added below it, and no slide is added. Without the
    // accompanying fix in place, this test would have failed: the paste added a slide and no
    // master.
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(3), pDoc->GetMasterSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(1), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(pFirstMaster, pDoc->GetMasterSdPage(0, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(pSecondMaster, pDoc->GetMasterSdPage(2, PageKind::Standard));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testUndoMergeMasterPage)
{
    // Test undo for merging master pages only
    createSdImpressDoc("odp/tdf96708.odp");

    sd::slidesorter::SlideSorterViewShell* pSSVS = getSlideSorterViewShell();
    auto& rSSController = pSSVS->GetSlideSorter().GetController();

    // Get document and check initial master page count
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    const sal_uInt16 nInitialMasterPageCount = pDoc->GetMasterSdPageCount(PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(4), nInitialMasterPageCount);

    // Copy and paste master page only
    rSSController.GetClipboard().DoCopy(true);
    rSSController.GetClipboard().DoPaste(true);

    // Check that a master page was added
    const sal_uInt16 nAfterPasteMasterPageCount = pDoc->GetMasterSdPageCount(PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(nInitialMasterPageCount + 1),
                         nAfterPasteMasterPageCount);

    // Undo the master page merge
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    // Check that the master page count is back to the initial value
    const sal_uInt16 nAfterUndoMasterPageCount = pDoc->GetMasterSdPageCount(PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(nInitialMasterPageCount, nAfterUndoMasterPageCount);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf139996)
{
    createSdImpressDoc();

    sd::slidesorter::SlideSorterViewShell* pSSVS = getSlideSorterViewShell();
    auto& rSSController = pSSVS->GetSlideSorter().GetController();
    auto& rPageSelector = rSSController.GetPageSelector();

    CPPUNIT_ASSERT_EQUAL(1, rPageSelector.GetSelectedPageCount());

    rPageSelector.DeselectAllPages();

    CPPUNIT_ASSERT_EQUAL(0, rPageSelector.GetSelectedPageCount());

    // Without the fix in place, this test would have crashed here
    dispatchCommand(mxComponent, u".uno:MovePageUp"_ustr, {});

    dispatchCommand(mxComponent, u".uno:MovePageDown"_ustr, {});

    dispatchCommand(mxComponent, u".uno:MovePageTop"_ustr, {});

    dispatchCommand(mxComponent, u".uno:MovePageBottom"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(0, rPageSelector.GetSelectedPageCount());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf128651)
{
    // Error was, that undo and redo changes size of the shape. Affected actions were e.g.
    // extrusion on/off, shadow on/off, changes on line or fill attributes.
    // All these actions do not change the snap rectangle.
    createSdImpressDoc("tdf128651_CustomShapeUndo.odp");
    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    SdrObject* pObject = pActualPage->GetObj(0);
    auto pCustomShape = dynamic_cast<SdrObjCustomShape*>(pObject);
    CPPUNIT_ASSERT_MESSAGE("No Shape", pCustomShape);
    const sal_Int32 nOrigWidth(pCustomShape->GetSnapRect().GetWidth());

    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    sd::UndoManager* pUndoManager = pDocument->GetUndoManager();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0), pUndoManager->GetUndoActionCount());
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0), pUndoManager->GetRedoActionCount());

    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pCustomShape, pView->GetSdrPageView());
    pViewShell->GetViewFrame()->GetDispatcher()->Execute(SID_EXTRUSION_TOGGLE,
                                                         SfxCallMode::SYNCHRON);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), pUndoManager->GetUndoActionCount());

    pViewShell->GetViewFrame()->GetDispatcher()->Execute(SID_UNDO, SfxCallMode::SYNCHRON);
    const sal_Int32 nUndoWidth(pCustomShape->GetSnapRect().GetWidth());
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Undo changes width", nOrigWidth, nUndoWidth);

    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), pUndoManager->GetRedoActionCount());
    pViewShell->GetViewFrame()->GetDispatcher()->Execute(SID_REDO, SfxCallMode::SYNCHRON);
    const sal_Int32 nRedoWidth(pCustomShape->GetSnapRect().GetWidth());
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Redo changes width", nUndoWidth, nRedoWidth);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf126605)
{
    createSdImpressDoc();

    dispatchCommand(mxComponent, u".uno:InsertPage"_ustr, {});

    insertStringToObject(0, u"Test", /*bUseEscape*/ false);

    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xDrawPage(xDrawPagesSupplier->getDrawPages()->getDrawPageByIndex(1));

    uno::Reference<beans::XPropertySet> xShape(xDrawPage->getShapeByIndex(0));

    uno::Reference<text::XText> xText
        = uno::Reference<text::XTextRange>(xShape, uno::UNO_QUERY_THROW)->getText();
    CPPUNIT_ASSERT_MESSAGE("Not a text shape", xText.is());

    uno::Reference<container::XEnumerationAccess> paraEnumAccess(xText, uno::UNO_QUERY);
    uno::Reference<container::XEnumeration> paraEnum(paraEnumAccess->createEnumeration());

    // Get first paragraph
    uno::Reference<text::XTextRange> xParagraph(paraEnum->nextElement(), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xPropSet(xParagraph, uno::UNO_QUERY_THROW);

    sal_Int16 nWritingMode = 0;
    xPropSet->getPropertyValue(u"WritingMode"_ustr) >>= nWritingMode;
    CPPUNIT_ASSERT_EQUAL(text::WritingMode2::LR_TB, nWritingMode);

    // Without the fix in place, this test would have crashed here
    dispatchCommand(mxComponent, u".uno:ParaRightToLeft"_ustr, {});

    xPropSet->getPropertyValue(u"WritingMode"_ustr) >>= nWritingMode;
    CPPUNIT_ASSERT_EQUAL(text::WritingMode2::RL_TB, nWritingMode);

    dispatchCommand(mxComponent, u".uno:ParaLeftToRight"_ustr, {});

    xPropSet->getPropertyValue(u"WritingMode"_ustr) >>= nWritingMode;
    CPPUNIT_ASSERT_EQUAL(text::WritingMode2::LR_TB, nWritingMode);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf167029PasteKeepsOutlineLevel)
{
    // Copy a level-1 (depth 0) list paragraph and paste it into a level-2
    // (depth 1) paragraph in various ways. Pasting into a list paragraph must
    // keep that paragraph's own outline level, whatever the paste position and
    // whether the destination is empty. bRtf forces the RTF clipboard flavour
    // instead of the default flat-XML one, since both go through the same
    // paragraph-merge code.
    enum class PastePos
    {
        AfterBullet, // caret right after the bullet (start of the text)
        InMiddle,    // caret in the middle of the text
        AtEnd,       // caret at the end of the line
        IntoEmpty,   // caret in an empty destination paragraph
    };
    auto posName = [](PastePos ePos) -> std::string {
        switch (ePos)
        {
            case PastePos::AfterBullet: return "AfterBullet";
            case PastePos::InMiddle: return "InMiddle";
            case PastePos::AtEnd: return "AtEnd";
            case PastePos::IntoEmpty: return "IntoEmpty";
        }
        return "?";
    };
    auto checkCase = [this, &posName](PastePos ePos, bool bRtf) {
        createSdImpressDoc();
        auto pDoc = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
        sd::ViewShell* pViewShell = pDoc->GetDocShell()->GetViewShell();
        pViewShell->GetActualPage()->SetAutoLayout(AUTOLAYOUT_TITLE_CONTENT, true);
        SdrView* pView = pViewShell->GetView();

        insertStringToObject(1, u"AAA", /*bUseEscape*/ false); // para 0, depth 0
        typeKey(pDoc, KEY_RETURN);
        typeKey(pDoc, KEY_TAB);                                // demote -> depth 1
        if (ePos != PastePos::IntoEmpty)
            typeString(pDoc, u"BBB");                          // para 1, depth 1

        OutlinerView* pOlView = pView->GetTextEditOutlinerView();
        CPPUNIT_ASSERT(pOlView);
        Outliner& rOut = pOlView->GetOutliner();
        CPPUNIT_ASSERT_EQUAL(sal_Int16(0), rOut.GetDepth(0));
        CPPUNIT_ASSERT_EQUAL(sal_Int16(1), rOut.GetDepth(1));

        pOlView->SetSelection(ESelection(0, 0, 0, 3));         // select "AAA"
        pOlView->Copy();

        const sal_Int32 nLen = rOut.GetText(1).getLength();
        ESelection aDest(1, 0, 1, 0);
        switch (ePos)
        {
            case PastePos::AfterBullet: aDest = ESelection(1, 0, 1, 0); break;
            case PastePos::InMiddle: aDest = ESelection(1, nLen / 2, 1, nLen / 2); break;
            case PastePos::AtEnd: aDest = ESelection(1, nLen, 1, nLen); break;
            case PastePos::IntoEmpty: aDest = ESelection(1, 0, 1, 0); break;
        }
        pOlView->SetSelection(aDest);
        // Force the clipboard flavour: a plain OutlinerView::Paste() would paste
        // unformatted text and never exercise the paragraph-merge under test.
        pOlView->PasteSpecial(bRtf ? SotClipboardFormatId::RTF
                                   : SotClipboardFormatId::EDITENGINE_ODF_TEXT_FLAT);

        const std::string aCase = posName(ePos) + (bRtf ? " (RTF)" : " (flat-XML)");

        // Make sure the copied text was actually pasted into the paragraph, so
        // the depth check below is meaningful (and not a no-op paste).
        CPPUNIT_ASSERT_MESSAGE("copied text was not pasted; " + aCase,
                               rOut.GetText(1).indexOf(u"AAA") >= 0);

        // The destination paragraph keeps its own level 2 (depth 1). Without the
        // fix, pasting at the end of the line dropped it to depth 0 (the copied
        // paragraph's level).
        CPPUNIT_ASSERT_EQUAL_MESSAGE(aCase, sal_Int16(1), rOut.GetDepth(1));
    };
    for (bool bRtf : { false, true }) // flat-XML and RTF clipboard flavours
    {
        checkCase(PastePos::AfterBullet, bRtf);
        checkCase(PastePos::InMiddle, bRtf);
        checkCase(PastePos::AtEnd, bRtf);
        checkCase(PastePos::IntoEmpty, bRtf);
    }
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf167029PasteIntoNonOutline)
{
    // Complement to testTdf167029PasteKeepsOutlineLevel: when the destination
    // paragraph is not part of an outline (it has no outline level of its own,
    // depth -1), pasting a leveled paragraph applies the pasted (source) level
    // instead of forcing the destination's "no level" onto the merged text.
    createSdImpressDoc();
    auto pDoc = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pDoc->GetDocShell()->GetViewShell();
    SdPage* pPage = pViewShell->GetActualPage();
    pPage->SetAutoLayout(AUTOLAYOUT_TITLE_CONTENT, true);
    SdrView* pView = pViewShell->GetView();

    // Copy a level-1 (depth 0) paragraph from the outline placeholder.
    insertStringToObject(1, u"AAA", /*bUseEscape*/ false);
    OutlinerView* pOlView = pView->GetTextEditOutlinerView();
    CPPUNIT_ASSERT_EQUAL(sal_Int16(0), pOlView->GetOutliner().GetDepth(0));
    pOlView->SetSelection(ESelection(0, 0, 0, 3));
    pOlView->Copy();
    pView->SdrEndTextEdit();

    // A plain text box: its paragraph is not part of an outline (depth -1).
    rtl::Reference<SdrRectObj> pRect
        = new SdrRectObj(pView->getSdrModelFromSdrView(), tools::Rectangle(1000, 1000, 9000, 5000));
    pPage->NbcInsertObject(pRect.get());
    pView->MarkObj(pRect.get(), pView->GetSdrPageView());
    pView->SdrBeginTextEdit(pRect.get());
    typeString(pDoc, u"BBB");
    OutlinerView* pBoxView = pView->GetTextEditOutlinerView();
    Outliner& rBoxOut = pBoxView->GetOutliner();
    CPPUNIT_ASSERT_EQUAL(sal_Int16(-1), rBoxOut.GetDepth(0));

    // Paste the copied outline paragraph at the end of the text box paragraph.
    const sal_Int32 nLen = rBoxOut.GetText(0).getLength();
    pBoxView->SetSelection(ESelection(0, nLen, 0, nLen));
    pBoxView->PasteSpecial(SotClipboardFormatId::EDITENGINE_ODF_TEXT_FLAT);
    CPPUNIT_ASSERT_EQUAL(u"BBBAAA"_ustr, rBoxOut.GetText(0));

    // Without an outline level of its own, the destination takes the pasted
    // (source) level 0 rather than keeping its "no level" (-1).
    CPPUNIT_ASSERT_EQUAL(sal_Int16(0), rBoxOut.GetDepth(0));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, tdf139269_prevent_pasting_into_readonly_master_objects)
{
    createSdImpressDoc();

    insertStringToObject(0, u"Test", /*bUseEscape*/ false);

    dispatchCommand(mxComponent, u".uno:SelectAll"_ustr, {});
    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});

    dispatchCommand(mxComponent, u".uno:SlideMasterPage"_ustr, {});

    // Use tab key to select the first object and try to type something to go
    // into edit mode although it's not possible to add text to it
    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    typeKey(pXImpressDocument, KEY_TAB);
    typeString(pXImpressDocument, u"test");

    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});

    uno::Reference<drawing::XMasterPagesSupplier> xMasterPagesSupplier(mxComponent,
                                                                       uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPages> xMasterPages(xMasterPagesSupplier->getMasterPages());
    CPPUNIT_ASSERT(xMasterPages.is());
    uno::Reference<drawing::XDrawPage> xDrawPage(xMasterPages->getDrawPageByIndex(0));
    uno::Reference<text::XTextRange> xShape(xDrawPage->getShapeByIndex(0), uno::UNO_QUERY);

    // Without the fix in place, this test would have failed with
    // - Expected: Click to edit the title text format
    // - Actual  : Click to edit the title text formatTest
    CPPUNIT_ASSERT_EQUAL(u"Click to edit the title text format"_ustr, xShape->getString());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf100950)
{
    createSdImpressDoc();

    dispatchCommand(mxComponent, u".uno:InsertPage"_ustr, {});

    dispatchCommand(mxComponent, u".uno:InsertPage"_ustr, {});

    insertStringToObject(0, u"Test", /*bUseEscape*/ true);

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    sd::slidesorter::SlideSorterViewShell* pSSVS = getSlideSorterViewShell();
    auto& rSSController = pSSVS->GetSlideSorter().GetController();
    auto& rPageSelector = rSSController.GetPageSelector();

    // Without the fix in place, this test would have failed here
    CPPUNIT_ASSERT(rPageSelector.IsPageSelected(2));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf130581_undo_hide_show_slide)
{
    createSdImpressDoc();

    // Hiding and showing a slide are the slide sorter's commands
    sd::slidesorter::SlideSorterViewShell* pSSVS = getSlideSorterViewShell();

    // Hide slide and check the number of available undo actions
    dispatchCommand(mxComponent, u".uno:ShowSlide"_ustr, {});
    dispatchCommand(mxComponent, u".uno:HideSlide"_ustr, {});

    // There should be a single undo action, i.e., hide slide
    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    sd::UndoManager* pUndoManager = pDocument->GetUndoManager();
    // Check if there is the correct undo action, i.e., hide slide
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), pUndoManager->GetUndoActionCount());
    CPPUNIT_ASSERT_EQUAL(SdResId(STR_UNDO_HIDE_SLIDE), pUndoManager->GetUndoActionComment());

    // Check if the page is actually hidden
    auto& rSSController = pSSVS->GetSlideSorter().GetController();
    auto& rPageSelector = rSSController.GetPageSelector();
    CPPUNIT_ASSERT_EQUAL(true, rPageSelector.IsPageExcluded(0));

    // Undo hide slide action and check the number of available redo actions
    // including the correct undo action, i.e., hide slide
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), pUndoManager->GetRedoActionCount());
    CPPUNIT_ASSERT_EQUAL(SdResId(STR_UNDO_HIDE_SLIDE), pUndoManager->GetRedoActionComment());
    CPPUNIT_ASSERT_EQUAL(false, rPageSelector.IsPageExcluded(0));

    // Show slide and check the number of available undo actions
    dispatchCommand(mxComponent, u".uno:Redo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(true, rPageSelector.IsPageExcluded(0));
    dispatchCommand(mxComponent, u".uno:ShowSlide"_ustr, {});
    // There should be two undo actions, i.e., show and hide slide
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), pUndoManager->GetUndoActionCount());
    CPPUNIT_ASSERT_EQUAL(SdResId(STR_UNDO_SHOW_SLIDE), pUndoManager->GetUndoActionComment());
    CPPUNIT_ASSERT_EQUAL(false, rPageSelector.IsPageExcluded(0));

    // Undo show slide and check the number of available undo/redo actions
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    // There should be one undo action, i.e., hide slide, and one redo action, i.e., show slide
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), pUndoManager->GetUndoActionCount());
    CPPUNIT_ASSERT_EQUAL(SdResId(STR_UNDO_HIDE_SLIDE), pUndoManager->GetUndoActionComment());
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), pUndoManager->GetRedoActionCount());
    CPPUNIT_ASSERT_EQUAL(SdResId(STR_UNDO_SHOW_SLIDE), pUndoManager->GetRedoActionComment());
    CPPUNIT_ASSERT_EQUAL(true, rPageSelector.IsPageExcluded(0));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf129346)
{
    createSdImpressDoc();

    dispatchCommand(mxComponent, u".uno:DiaMode"_ustr, {});
    checkCurrentPageNumber(1);

    dispatchCommand(mxComponent, u".uno:InsertPage"_ustr, {});
    checkCurrentPageNumber(2);

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    checkCurrentPageNumber(1);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testmoveSlides)
{
    createSdImpressDoc();

    // Moving a slide is the slide sorter's command
    getSlideSorterViewShell();

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();

    cpo::uno::Sequence<beans::PropertyValue> aArgs(
        comphelper::InitPropertySequence({ { u"PageName"_ustr, cpo::uno::Any(u"Test 1"_ustr) },
                                           { u"WhatLayout"_ustr, cpo::uno::Any(sal_Int32(1)) },
                                           { u"IsPageBack"_ustr, cpo::uno::Any(false) },
                                           { u"IsPageObj"_ustr, cpo::uno::Any(false) } }));

    dispatchCommand(mxComponent, u".uno:InsertPage"_ustr, aArgs);
    checkCurrentPageNumber(2);

    CPPUNIT_ASSERT_EQUAL(u"Test 1"_ustr, pViewShell->GetActualPage()->GetName());

    aArgs = comphelper::InitPropertySequence({ { u"PageName"_ustr, cpo::uno::Any(u"Test 2"_ustr) },
                                               { u"WhatLayout"_ustr, cpo::uno::Any(sal_Int32(1)) },
                                               { u"IsPageBack"_ustr, cpo::uno::Any(false) },
                                               { u"IsPageObj"_ustr, cpo::uno::Any(false) } });

    dispatchCommand(mxComponent, u".uno:InsertPage"_ustr, aArgs);
    checkCurrentPageNumber(3);

    CPPUNIT_ASSERT_EQUAL(u"Test 2"_ustr, pViewShell->GetActualPage()->GetName());

    // Move slide 'Test 2' up
    for (size_t i = 2; i > 0; --i)
    {
        dispatchCommand(mxComponent, u".uno:MovePageUp"_ustr, {});
        checkCurrentPageNumber(i);
        CPPUNIT_ASSERT_EQUAL(u"Test 2"_ustr, pViewShell->GetActualPage()->GetName());
    }

    // Move slide 'Test 2' down
    for (size_t i = 2; i < 4; ++i)
    {
        dispatchCommand(mxComponent, u".uno:MovePageDown"_ustr, {});
        checkCurrentPageNumber(i);
        CPPUNIT_ASSERT_EQUAL(u"Test 2"_ustr, pViewShell->GetActualPage()->GetName());
    }

    // Move slide 'Test 2' to the top
    dispatchCommand(mxComponent, u".uno:MovePageFirst"_ustr, {});
    checkCurrentPageNumber(1);
    CPPUNIT_ASSERT_EQUAL(u"Test 2"_ustr, pViewShell->GetActualPage()->GetName());

    // Move slide 'Test 2' to the bottom
    dispatchCommand(mxComponent, u".uno:MovePageLast"_ustr, {});
    checkCurrentPageNumber(3);
    CPPUNIT_ASSERT_EQUAL(u"Test 2"_ustr, pViewShell->GetActualPage()->GetName());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf68320_hidden_pages_total_slide_count)
{
    createSdImpressDoc();

    dispatchCommand(mxComponent, u".uno:InsertPage"_ustr, {});
    dispatchCommand(mxComponent, u".uno:HideSlide"_ustr, {});
    dispatchCommand(mxComponent, u".uno:InsertPage"_ustr, {});
    checkCurrentPageNumber(3);

    insertStringToObject(0, u"Pages: ", /*bUseEscape*/ false);

    dispatchCommand(mxComponent, u".uno:InsertPagesField"_ustr, {});

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    typeString(pXImpressDocument, u"/");

    dispatchCommand(mxComponent, u".uno:InsertPageField"_ustr, {});

    dispatchCommand(mxComponent, u".uno:SelectAll"_ustr, {});
    dispatchCommand(mxComponent, u".uno:Cut"_ustr, {});

    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = comphelper::InitPropertySequence(
        { { u"SelectedFormat"_ustr, cpo::uno::Any(static_cast<sal_uInt32>(SotClipboardFormatId::STRING)) } });

    // Paste as Unformatted text in order to get the field's values
    dispatchCommand(mxComponent, u".uno:ClipboardFormatItems"_ustr, aPropertyValues);

    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xDrawPage(xDrawPagesSupplier->getDrawPages()->getDrawPageByIndex(2));
    uno::Reference<text::XTextRange> xShape(xDrawPage->getShapeByIndex(0), uno::UNO_QUERY);

    // Without the fix in place, this test would have failed with
    // - Expected: Pages: 3/3
    // - Actual  : Pages: 2/3
    CPPUNIT_ASSERT_EQUAL(u"Pages: 3/3"_ustr, xShape->getString());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf148620)
{
    createSdImpressDoc();

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());

    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xDrawPage(xDrawPagesSupplier->getDrawPages()->getDrawPageByIndex(0));
    uno::Reference<text::XTextRange> xShape(xDrawPage->getShapeByIndex(1), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u""_ustr, xShape->getString());

    insertStringToObject(1, u"one", /*bUseEscape*/ false);
    typeKey(pXImpressDocument, KEY_RETURN);
    typeString(pXImpressDocument, u"two");
    typeKey(pXImpressDocument, KEY_RETURN);
    typeString(pXImpressDocument, u"three");
    typeKey(pXImpressDocument, KEY_RETURN);
    typeString(pXImpressDocument, u"four");
    typeKey(pXImpressDocument, KEY_RETURN);
    typeString(pXImpressDocument, u"five");
    typeKey(pXImpressDocument, KEY_RETURN);
    typeString(pXImpressDocument, u"six");

    CPPUNIT_ASSERT_EQUAL(u"One\nTwo\nThree\nFour\nFive\nsix"_ustr, xShape->getString());

    cpo::uno::Sequence<beans::PropertyValue> aArgs(
        comphelper::InitPropertySequence({ { u"KeyModifier"_ustr, cpo::uno::Any(sal_Int32(0)) } }));
    dispatchCommand(mxComponent, u".uno:OutlineUp"_ustr, aArgs);

    CPPUNIT_ASSERT_EQUAL(u"One\nTwo\nThree\nFour\nsix\nFive"_ustr, xShape->getString());

    dispatchCommand(mxComponent, u".uno:OutlineUp"_ustr, aArgs);

    CPPUNIT_ASSERT_EQUAL(u"One\nTwo\nThree\nsix\nFour\nFive"_ustr, xShape->getString());

    dispatchCommand(mxComponent, u".uno:OutlineUp"_ustr, aArgs);

    CPPUNIT_ASSERT_EQUAL(u"One\nTwo\nsix\nThree\nFour\nFive"_ustr, xShape->getString());

    dispatchCommand(mxComponent, u".uno:OutlineUp"_ustr, aArgs);

    CPPUNIT_ASSERT_EQUAL(u"One\nsix\nTwo\nThree\nFour\nFive"_ustr, xShape->getString());

    dispatchCommand(mxComponent, u".uno:OutlineUp"_ustr, aArgs);

    CPPUNIT_ASSERT_EQUAL(u"six\nOne\nTwo\nThree\nFour\nFive"_ustr, xShape->getString());

    dispatchCommand(mxComponent, u".uno:OutlineDown"_ustr, aArgs);

    CPPUNIT_ASSERT_EQUAL(u"One\nsix\nTwo\nThree\nFour\nFive"_ustr, xShape->getString());

    dispatchCommand(mxComponent, u".uno:OutlineDown"_ustr, aArgs);

    CPPUNIT_ASSERT_EQUAL(u"One\nTwo\nsix\nThree\nFour\nFive"_ustr, xShape->getString());

    dispatchCommand(mxComponent, u".uno:OutlineDown"_ustr, aArgs);

    CPPUNIT_ASSERT_EQUAL(u"One\nTwo\nThree\nsix\nFour\nFive"_ustr, xShape->getString());

    dispatchCommand(mxComponent, u".uno:OutlineDown"_ustr, aArgs);

    CPPUNIT_ASSERT_EQUAL(u"One\nTwo\nThree\nFour\nsix\nFive"_ustr, xShape->getString());

    dispatchCommand(mxComponent, u".uno:OutlineDown"_ustr, aArgs);

    CPPUNIT_ASSERT_EQUAL(u"One\nTwo\nThree\nFour\nFive\nsix"_ustr, xShape->getString());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf141703)
{
    createSdImpressDoc();

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());

    cpo::uno::Sequence<beans::PropertyValue> aArgs(comphelper::InitPropertySequence(
        { { u"Rows"_ustr, cpo::uno::Any(sal_Int32(2)) }, { u"Columns"_ustr, cpo::uno::Any(sal_Int32(2)) } }));

    dispatchCommand(mxComponent, u".uno:InsertTable"_ustr, aArgs);

    // Move to A1 using Alt + Tab and write 'A'
    for (int i = 0; i < 3; i++)
    {
        pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_SHIFT | KEY_TAB);
        pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_SHIFT | KEY_TAB);
        Scheduler::ProcessEventsToIdle();
    }

    typeString(pXImpressDocument, u"A");

    // Move to A2 with Tab and write 'B'
    typeKey(pXImpressDocument, KEY_TAB);

    typeString(pXImpressDocument, u"B");

    typeKey(pXImpressDocument, KEY_ESCAPE);

    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    auto pTableObject = dynamic_cast<sdr::table::SdrTableObj*>(pActualPage->GetObj(2));
    CPPUNIT_ASSERT(pTableObject);

    uno::Reference<css::table::XTable> xTable(pTableObject->getTable(), uno::UNO_SET_THROW);
    uno::Reference<css::table::XMergeableCell> xCellA1(xTable->getCellByPosition(0, 0),
                                                       uno::UNO_QUERY_THROW);
    uno::Reference<css::table::XMergeableCell> xCellA2(xTable->getCellByPosition(1, 0),
                                                       uno::UNO_QUERY_THROW);

    uno::Reference<text::XText> xTextA1
        = uno::Reference<text::XTextRange>(xCellA1, uno::UNO_QUERY_THROW)->getText();

    // Without the fix in place, this test would have failed with
    // - Expected: A
    // - Actual  :
    CPPUNIT_ASSERT_EQUAL(u"A"_ustr, xTextA1->getString());

    uno::Reference<text::XText> xTextA2
        = uno::Reference<text::XTextRange>(xCellA2, uno::UNO_QUERY_THROW)->getText();
    CPPUNIT_ASSERT_EQUAL(u"B"_ustr, xTextA2->getString());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf164855)
{
    createSdImpressDoc();

    cpo::uno::Sequence<beans::PropertyValue> aArgs(comphelper::InitPropertySequence(
        { { u"Rows"_ustr, cpo::uno::Any(sal_Int32(2)) }, { u"Columns"_ustr, cpo::uno::Any(sal_Int32(2)) } }));

    dispatchCommand(mxComponent, u".uno:InsertTable"_ustr, aArgs);

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), pActualPage->GetObjCount());

    auto pTableObject = dynamic_cast<sdr::table::SdrTableObj*>(pActualPage->GetObj(2));
    CPPUNIT_ASSERT(pTableObject);

    const EditTextObject& rEdit
        = pTableObject->getText(0)->GetOutlinerParaObject()->GetTextObject();
    const SfxItemSet& rParaAttribs = rEdit.GetParaAttribs(0);
    auto pAdjust = rParaAttribs.GetItem(EE_PARA_JUST);
    CPPUNIT_ASSERT_EQUAL(SvxAdjust::Left, pAdjust->GetAdjust());

    // Without the fix in place, this test would have crashed here
    dispatchCommand(mxComponent, u".uno:RightPara"_ustr, {});

    const EditTextObject& rEdit2
        = pTableObject->getText(0)->GetOutlinerParaObject()->GetTextObject();
    const SfxItemSet& rParaAttribs2 = rEdit2.GetParaAttribs(0);
    pAdjust = rParaAttribs2.GetItem(EE_PARA_JUST);
    CPPUNIT_ASSERT_EQUAL(SvxAdjust::Right, pAdjust->GetAdjust());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTableCellFillColorShowsWithoutFill)
{
    // A fill color picked for selected table cells shows also in a cell that had no fill before.
    createSdImpressDoc();

    cpo::uno::Sequence<beans::PropertyValue> aArgs(comphelper::InitPropertySequence(
        { { u"Rows"_ustr, cpo::uno::Any(sal_Int32(2)) }, { u"Columns"_ustr, cpo::uno::Any(sal_Int32(2)) } }));
    dispatchCommand(mxComponent, u".uno:InsertTable"_ustr, aArgs);

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    auto pTableObject = dynamic_cast<sdr::table::SdrTableObj*>(pActualPage->GetObj(2));
    CPPUNIT_ASSERT(pTableObject);

    uno::Reference<css::table::XTable> xTable(pTableObject->getTable(), uno::UNO_SET_THROW);
    uno::Reference<beans::XPropertySet> xCellA1(xTable->getCellByPosition(0, 0),
                                                uno::UNO_QUERY_THROW);
    xCellA1->setPropertyValue(u"FillStyle"_ustr, uno::Any(drawing::FillStyle_NONE));

    SdrView* pView = pViewShell->GetView();
    auto pTableController
        = dynamic_cast<sdr::table::SvxTableController*>(pView->getSelectionController().get());
    CPPUNIT_ASSERT(pTableController);
    pTableController->selectAll();

    cpo::uno::Sequence<beans::PropertyValue> aColorArgs(comphelper::InitPropertySequence(
        { { u"FillColor"_ustr, cpo::uno::Any(sal_Int32(COL_LIGHTGREEN)) } }));
    dispatchCommand(mxComponent, u".uno:FillColor"_ustr, aColorArgs);

    // Without the fix in place, this test would have failed with
    // - Expected: 1 (SOLID)
    // - Actual  : 0 (NONE)
    // The cell kept the color but no fill, so it stayed white on screen.
    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_SOLID,
                         xCellA1->getPropertyValue(u"FillStyle"_ustr).get<drawing::FillStyle>());
    CPPUNIT_ASSERT_EQUAL(COL_LIGHTGREEN,
                         Color(ColorTransparency,
                               xCellA1->getPropertyValue(u"FillColor"_ustr).get<sal_Int32>()));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf127481)
{
    createSdImpressDoc();

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), pActualPage->GetObjCount());

    cpo::uno::Sequence<beans::PropertyValue> aArgs(comphelper::InitPropertySequence(
        { { u"Rows"_ustr, cpo::uno::Any(sal_Int32(1)) }, { u"Columns"_ustr, cpo::uno::Any(sal_Int32(1)) } }));

    dispatchCommand(mxComponent, u".uno:InsertTable"_ustr, aArgs);

    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), pActualPage->GetObjCount());

    dispatchCommand(mxComponent, u".uno:DuplicatePage"_ustr, aArgs);

    checkCurrentPageNumber(2);

    pActualPage = pViewShell->GetActualPage();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), pActualPage->GetObjCount());

    auto pTableObject = dynamic_cast<sdr::table::SdrTableObj*>(pActualPage->GetObj(2));
    CPPUNIT_ASSERT(pTableObject);

    //without the fix, it would crash here
    pViewShell->GetView()->SdrBeginTextEdit(pTableObject);

    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), pActualPage->GetObjCount());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPageFillColor)
{
    // Load the document and create two new windows.
    createSdImpressDoc("tdf126197.odp");
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();

    // Set FillPageColor

    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = {
        comphelper::makePropertyValue(u"FillColor"_ustr, static_cast<sal_Int32>(0xff0000)),
    };
    dispatchCommand(mxComponent, u".uno:FillPageColor"_ustr, aPropertyValues);

    SdPage* pPage = pViewShell->getCurrentPage();
    const SfxItemSet& rPageAttr = pPage->getSdrPageProperties().GetItemSet();

    const XFillStyleItem* pFillStyle = rPageAttr.GetItem(XATTR_FILLSTYLE);
    drawing::FillStyle eXFS = pFillStyle->GetValue();
    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_SOLID, eXFS);

    Color aColor = rPageAttr.GetItem(XATTR_FILLCOLOR)->GetColorValue();
    CPPUNIT_ASSERT_EQUAL(COL_LIGHTRED, aColor);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPageFillColorUndoRedo)
{
    createSdImpressDoc();
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pPage = pViewShell->getCurrentPage();
    const SfxItemSet& rPageAttr = pPage->getSdrPageProperties().GetItemSet();
    const drawing::FillStyle eOldFillStyle = rPageAttr.Get(XATTR_FILLSTYLE).GetValue();
    CPPUNIT_ASSERT(eOldFillStyle != drawing::FillStyle_SOLID);

    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = {
        comphelper::makePropertyValue(u"FillColor"_ustr, static_cast<sal_Int32>(0xff0000)),
    };
    dispatchCommand(mxComponent, u".uno:FillPageColor"_ustr, aPropertyValues);
    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_SOLID, rPageAttr.Get(XATTR_FILLSTYLE).GetValue());

    // Undo gives the slide its old background back.
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(eOldFillStyle, rPageAttr.Get(XATTR_FILLSTYLE).GetValue());

    // Redo gives the slide the new background again.
    dispatchCommand(mxComponent, u".uno:Redo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_SOLID, rPageAttr.Get(XATTR_FILLSTYLE).GetValue());
    CPPUNIT_ASSERT_EQUAL(COL_LIGHTRED, rPageAttr.Get(XATTR_FILLCOLOR).GetColorValue());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPageFillGradient)
{
    // Load the document and create two new windows.
    createSdImpressDoc("tdf126197.odp");
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();

    // Set FillPageColor

    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues(comphelper::InitPropertySequence({
        { u"FillPageGradientJSON"_ustr,
          cpo::uno::Any(u"{\"style\":\"LINEAR\",\"startcolor\":\"ff0000\",\"endcolor\":\"0000ff\","
                   "\"angle\":\"300\",\"border\":\"0\",\"x\":\"0\",\"y\":\"0\",\"intensstart\":"
                   "\"100\",\"intensend\":\"100\",\"stepcount\":\"0\"}"_ustr) },
    }));

    dispatchCommand(mxComponent, u".uno:FillPageGradient"_ustr, aPropertyValues);

    SdPage* pPage = pViewShell->getCurrentPage();
    const SfxItemSet& rPageAttr = pPage->getSdrPageProperties().GetItemSet();

    const XFillStyleItem* pFillStyle = rPageAttr.GetItem(XATTR_FILLSTYLE);
    drawing::FillStyle eXFS = pFillStyle->GetValue();
    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_GRADIENT, eXFS);

    basegfx::BGradient aGradient(rPageAttr.GetItem(XATTR_FILLGRADIENT)->GetGradientValue());
    const basegfx::BColorStops& rColorStops(aGradient.GetColorStops());

    CPPUNIT_ASSERT_EQUAL(size_t(2), rColorStops.size());
    CPPUNIT_ASSERT_EQUAL(0.0, rColorStops.getStopOffset(0));
    CPPUNIT_ASSERT_EQUAL(COL_LIGHTRED, Color(rColorStops.getStopColor(0)));
    CPPUNIT_ASSERT(basegfx::fTools::equal(rColorStops.getStopOffset(1), 1.0));
    CPPUNIT_ASSERT_EQUAL(COL_LIGHTBLUE, Color(rColorStops.getStopColor(1)));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testMasterPageFillColorSaved)
{
    createSdImpressDoc();

    dispatchCommand(mxComponent, u".uno:SlideMasterPage"_ustr, {});

    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = {
        comphelper::makePropertyValue(u"FillColor"_ustr, static_cast<sal_Int32>(0xff0000)),
    };
    dispatchCommand(mxComponent, u".uno:FillPageColor"_ustr, aPropertyValues);

    // The master page holds no fill of its own, and its background style sheet holds the new one.
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdPage* pMasterPage = pImpressDocument->GetDocShell()->GetViewShell()->getCurrentPage();
    CPPUNIT_ASSERT(pMasterPage->IsMasterPage());
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(0), pMasterPage->getSdrPageProperties().GetItemSet().Count());
    const SfxItemSet& rStyleSet = pMasterPage->getSdrPageProperties().GetStyleSheet()->GetItemSet();
    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_SOLID, rStyleSet.Get(XATTR_FILLSTYLE).GetValue());
    CPPUNIT_ASSERT_EQUAL(COL_LIGHTRED, rStyleSet.Get(XATTR_FILLCOLOR).GetColorValue());

    // Undo brings back the master page background with no fill.
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    {
        uno::Reference<drawing::XMasterPagesSupplier> xMasterPagesSupplier(mxComponent,
                                                                           uno::UNO_QUERY_THROW);
        uno::Reference<beans::XPropertySet> xMasterPage(
            xMasterPagesSupplier->getMasterPages()->getDrawPageByIndex(0), uno::UNO_QUERY_THROW);
        uno::Reference<beans::XPropertySet> xBackground(
            xMasterPage->getPropertyValue(u"Background"_ustr), uno::UNO_QUERY_THROW);
        CPPUNIT_ASSERT_EQUAL(
            drawing::FillStyle_NONE,
            xBackground->getPropertyValue(u"FillStyle"_ustr).get<drawing::FillStyle>());
    }

    // Redo brings the new background back.
    dispatchCommand(mxComponent, u".uno:Redo"_ustr, {});

    saveAndReload(TestFilter::ODP);

    // The new master page background is still there after the round trip.
    uno::Reference<drawing::XMasterPagesSupplier> xMasterPagesSupplier(mxComponent,
                                                                       uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xMasterPage(
        xMasterPagesSupplier->getMasterPages()->getDrawPageByIndex(0), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xBackground(
        xMasterPage->getPropertyValue(u"Background"_ustr), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_SOLID,
                         xBackground->getPropertyValue(u"FillStyle"_ustr).get<drawing::FillStyle>());
    CPPUNIT_ASSERT_EQUAL(COL_LIGHTRED,
                         Color(ColorTransparency,
                               xBackground->getPropertyValue(u"FillColor"_ustr).get<sal_Int32>()));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testMasterPageFillHatchSavedToPPTX)
{
    createSdImpressDoc();
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();

    dispatchCommand(mxComponent, u".uno:SlideMasterPage"_ustr, {});

    const XFillHatchItem aHatchItem(u"Black 0 Degrees"_ustr,
                                    XHatch(COL_BLACK, drawing::HatchStyle_SINGLE, 100, 0_deg10));
    pViewShell->GetViewFrame()->GetDispatcher()->ExecuteList(
        SID_ATTR_PAGE_HATCH, SfxCallMode::SYNCHRON, { &aHatchItem });

    saveAndReload(TestFilter::PPTX);

    // The master page background is written as a pattern fill in black.
    xmlDocUniquePtr pXmlDoc = parseExport(u"ppt/slideMasters/slideMaster1.xml"_ustr);
    assertXPath(pXmlDoc, "/p:sldMaster/p:cSld/p:bg/p:bgPr/a:pattFill/a:fgClr/a:srgbClr", "val",
                u"000000");

    // The hatch of the master page background is still there after the round trip.
    uno::Reference<drawing::XMasterPagesSupplier> xMasterPagesSupplier(mxComponent,
                                                                       uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xMasterPage(
        xMasterPagesSupplier->getMasterPages()->getDrawPageByIndex(0), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xBackground(
        xMasterPage->getPropertyValue(u"Background"_ustr), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_HATCH,
                         xBackground->getPropertyValue(u"FillStyle"_ustr).get<drawing::FillStyle>());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testMasterPageOwnFillMovedToStyleSheet)
{
    createSdImpressDoc();
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();

    dispatchCommand(mxComponent, u".uno:SlideMasterPage"_ustr, {});
    SdPage* pMasterPage = pViewShell->getCurrentPage();
    CPPUNIT_ASSERT(pMasterPage->IsMasterPage());

    // A master page with a red fill of its own, as older versions could leave behind.
    SdrPageProperties& rPageProperties = pMasterPage->getSdrPageProperties();
    rPageProperties.PutItem(XFillStyleItem(drawing::FillStyle_SOLID));
    rPageProperties.PutItem(XFillColorItem(u""_ustr, COL_LIGHTRED));

    const XFillStyleItem aFillStyleItem(drawing::FillStyle_SOLID);
    pViewShell->GetViewFrame()->GetDispatcher()->ExecuteList(
        SID_ATTR_PAGE_FILLSTYLE, SfxCallMode::SYNCHRON, { &aFillStyleItem });

    // The red fill moved to the background style sheet, so the master page looks the same.
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(0), rPageProperties.GetItemSet().Count());
    const SfxItemSet& rStyleSet = rPageProperties.GetStyleSheet()->GetItemSet();
    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_SOLID, rStyleSet.Get(XATTR_FILLSTYLE).GetValue());
    CPPUNIT_ASSERT_EQUAL(COL_LIGHTRED, rStyleSet.Get(XATTR_FILLCOLOR).GetColorValue());

    // One undo step brings back both the fill of the master page and the old style sheet.
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_SOLID,
                         rPageProperties.GetItemSet().Get(XATTR_FILLSTYLE).GetValue());
    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_NONE, rStyleSet.Get(XATTR_FILLSTYLE).GetValue());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPageFillHatchSavedToPPTX)
{
    createSdImpressDoc();
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();

    const XFillHatchItem aHatchItem(u"Black 0 Degrees"_ustr,
                                    XHatch(COL_BLACK, drawing::HatchStyle_SINGLE, 100, 0_deg10));
    pViewShell->GetViewFrame()->GetDispatcher()->ExecuteList(
        SID_ATTR_PAGE_HATCH, SfxCallMode::SYNCHRON, { &aHatchItem });

    save(TestFilter::PPTX);

    // The slide background is written as a pattern fill in black.
    xmlDocUniquePtr pXmlDoc = parseExport(u"ppt/slides/slide1.xml"_ustr);
    assertXPath(pXmlDoc, "/p:sld/p:cSld/p:bg/p:bgPr/a:pattFill/a:fgClr/a:srgbClr", "val",
                u"000000");
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf134053)
{
    // Error was, that dashes and dots were longer than in MS Office.
    createSdImpressDoc("pptx/tdf134053_dashdot.pptx");
    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    SdrObject* pShape = pActualPage->GetObj(0);
    CPPUNIT_ASSERT_MESSAGE("No Shape", pShape);

    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    sd::UndoManager* pUndoManager = pDocument->GetUndoManager();

    // tdf#114613: Without the fix in place, this test would have failed with
    // - Expected: 0
    // - Actual  : 8
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0), pUndoManager->GetUndoActionCount());
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0), pUndoManager->GetRedoActionCount());

    XDash dash = pShape->GetMergedItem(XATTR_LINEDASH).GetDashValue();

    // Because 0% is not possible as dash length (as of June 2020) 1% is used in the fix.
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Distance", 399.0, dash.GetDistance());
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Dot length", 301.0, dash.GetDotLen());
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Dash length", 1.0, dash.GetDashLen());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testAutomaticSpellCheckingIsPerApplication)
{
    SvtLinguConfig aLinguConfig;
    SvtLinguOptions aLinguOptions;
    aLinguConfig.GetOptions(aLinguOptions);
    const bool bSharedSpellAuto = aLinguOptions.bIsSpellAuto;

    // Nothing was ever chosen for Impress, so the shared linguistic option this
    // setting was split out of still answers for it
    CPPUNIT_ASSERT(!officecfg::Office::Impress::Content::Display::AutomaticSpellChecking::get()
                        .has_value());
    CPPUNIT_ASSERT_EQUAL(bSharedSpellAuto, SdModule::GetAutoSpellProperty(DocumentType::Impress));

    SdModule::SetAutoSpellProperty(false, DocumentType::Impress);

    // turning Impress off leaves Draw where it was
    CPPUNIT_ASSERT(SdModule::GetAutoSpellProperty(DocumentType::Draw));

    createSdImpressDoc();
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);

    // a new presentation takes Impress's setting
    CPPUNIT_ASSERT(!pImpressDocument->GetDoc()->GetOnlineSpell());

    // Tools - Automatic Spell Checking turns it back on, and Impress keeps that
    // choice for the next presentation
    dispatchCommand(mxComponent, u".uno:SpellOnline"_ustr, {});
    CPPUNIT_ASSERT(pImpressDocument->GetDoc()->GetOnlineSpell());
    CPPUNIT_ASSERT(SdModule::GetAutoSpellProperty(DocumentType::Impress));

    // none of which touches the shared linguistic option
    aLinguConfig.GetOptions(aLinguOptions);
    CPPUNIT_ASSERT_EQUAL(bSharedSpellAuto, aLinguOptions.bIsSpellAuto);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testSpellOnlineParameter)
{
    createSdImpressDoc();
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    bool bSet = pImpressDocument->GetDoc()->GetOnlineSpell();

    cpo::uno::Sequence<beans::PropertyValue> params(
        comphelper::InitPropertySequence({ { u"Enable"_ustr, cpo::uno::Any(!bSet) } }));
    dispatchCommand(mxComponent, u".uno:SpellOnline"_ustr, params);
    CPPUNIT_ASSERT_EQUAL(!bSet, pImpressDocument->GetDoc()->GetOnlineSpell());

    // set the same state as now and we don't expect any change (no-toggle)
    params = comphelper::InitPropertySequence({ { u"Enable"_ustr, cpo::uno::Any(!bSet) } });
    dispatchCommand(mxComponent, u".uno:SpellOnline"_ustr, params);
    CPPUNIT_ASSERT_EQUAL(!bSet, pImpressDocument->GetDoc()->GetOnlineSpell());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf38669)
{
    createSdImpressDoc();
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);

    // Insert shape with ctrl key
    cpo::uno::Sequence<beans::PropertyValue> aArgs(
        comphelper::InitPropertySequence({ { u"KeyModifier"_ustr, cpo::uno::Any(KEY_MOD1) } }));
    dispatchCommand(mxComponent, u".uno:BasicShapes.rectangle"_ustr, aArgs);

    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xDrawPage(xDrawPagesSupplier->getDrawPages()->getDrawPageByIndex(0));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), xDrawPage->getCount());

    typeString(pImpressDocument, u"°");

    uno::Reference<text::XTextRange> xShape(xDrawPage->getShapeByIndex(2), uno::UNO_QUERY);
    // Without the fix in place, this test would have failed with:
    // - Expected: °
    // - Actual  : ㅀ
    CPPUNIT_ASSERT_EQUAL(u"°"_ustr, xShape->getString());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf151417)
{
    createSdImpressDoc();
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);

    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPages> xDraws = xDrawPagesSupplier->getDrawPages();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), xDraws->getCount());

    uno::Reference<drawing::XDrawPage> xDrawPage(xDrawPagesSupplier->getDrawPages()->getDrawPageByIndex(0));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), xDrawPage->getCount());

    cpo::uno::Sequence<beans::PropertyValue> aArgs(
        comphelper::InitPropertySequence({ { u"KeyModifier"_ustr, cpo::uno::Any(KEY_MOD1) } }));

    // Without the fix in place, this test would have crashed here
    dispatchCommand(mxComponent, u".uno:Edit"_ustr, aArgs);

    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), xDrawPage->getCount());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf123841)
{
    // To check if selecting unfilled rectangle produces unfilled rectangle
    createSdImpressDoc();
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);

    cpo::uno::Sequence<beans::PropertyValue> aArgs(
        comphelper::InitPropertySequence({ { u"KeyModifier"_ustr, cpo::uno::Any(KEY_MOD1) } }));
    dispatchCommand(mxComponent, u".uno:Rect_Unfilled"_ustr, aArgs);

    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xDrawPage(xDrawPagesSupplier->getDrawPages()->getDrawPageByIndex(0));

    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), xDrawPage->getCount());

    for (int i = 0; i < 3; i++)
    {
        uno::Reference<beans::XPropertySet> XPropSet(xDrawPage->getShapeByIndex(i));
        drawing::FillStyle eFillStyle = drawing::FillStyle_NONE;
        XPropSet->getPropertyValue(u"FillStyle"_ustr) >>= eFillStyle;

        // Without the fix in place, this test would have failed with
        // with drawing::FillStyle_NONE != drawing::FillStyle_SOLID
        CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_NONE, eFillStyle);
    }
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testSearchAllInDocumentAndNotes)
{
    // tdf#142478
    // "find all" produces a crash when the search string exists in notes
    // and the document

    createSdImpressDoc("odp/search-all-notes.odp");

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT(pViewShell);

    lcl_search(u"Crash"_ustr, /*bFindAll=*/true, /*bBackwards=*/true);
}

#if !defined(_WIN32) && !defined(MACOSX)
// for some reason, the search for "second" (or "Second") didn't return page 2 in WIN and MACOS
CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf123658_SearchAfterSlideChange)
{
    createSdImpressDoc("odp/tdf123658_SearchAfterSlideChange.odp");

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());

    lcl_search(u"second"_ustr);
    checkCurrentPageNumber(2);

    pXImpressDocument->setPart(0); // Switch to 1st page

    lcl_search(u"of"_ustr);
    // Instead of finding this on the 1st page (or on the 2nd page would be acceptable too)
    // it was going to the third page.
    checkCurrentPageNumber(1);
}
#endif

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testCharColorTheme)
{
    // Given an Impress document with a shape, with its text selected:
    createSdImpressDoc();
    uno::Reference<drawing::XDrawPagesSupplier> xPagesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xPage(xPagesSupplier->getDrawPages()->getDrawPageByIndex(0));
    uno::Reference<text::XTextRange> xShape(xPage->getShapeByIndex(0), uno::UNO_QUERY);
    {
        uno::Reference<text::XSimpleText> xText = xShape->getText();
        xText->insertString(xText->getStart(), u"test"_ustr, false);
    }
    uno::Reference<frame::XModel> xModel(mxComponent, uno::UNO_QUERY);
    uno::Reference<view::XSelectionSupplier> xController(xModel->getCurrentController(),
                                                         uno::UNO_QUERY);
    xController->select(cpo::uno::Any(xShape));
    Scheduler::ProcessEventsToIdle();
    dispatchCommand(mxComponent, u".uno:Text"_ustr, {});
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    CPPUNIT_ASSERT(pView->IsTextEdit());
    dispatchCommand(mxComponent, u".uno:SelectAll"_ustr, {});

    // When picking a theme color on the sidebar:
    {
        model::ComplexColor aComplexColor;
        aComplexColor.setThemeColor(model::ThemeColorType::Accent1);
        aComplexColor.addTransformation({ model::TransformationType::LumMod, 2000 });
        aComplexColor.addTransformation({ model::TransformationType::LumOff, 8000 });

        OUString aJSON
            = OStringToOUString(model::color::convertToJSON(aComplexColor), RTL_TEXTENCODING_UTF8);

        // When setting the fill color of that shape, with theme metadata & effects:
        cpo::uno::Sequence<beans::PropertyValue> aColorArgs = {
            comphelper::makePropertyValue(u"Color.Color"_ustr,
                                          sal_Int32(0xdae3f3)), // 80% light blue
            comphelper::makePropertyValue(u"Color.ComplexColorJSON"_ustr, cpo::uno::Any(aJSON)),
        };
        dispatchCommand(mxComponent, u".uno:Color"_ustr, aColorArgs);
    }

    // Then make sure the theme "metadata" is set in the document model:
    pView->EndTextEditCurrentView();
    CPPUNIT_ASSERT(!pView->IsTextEdit());
    uno::Reference<container::XEnumerationAccess> xShapeParaAccess(xShape, uno::UNO_QUERY);
    uno::Reference<container::XEnumerationAccess> xPara(
        xShapeParaAccess->createEnumeration()->nextElement(), uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xPortion(xPara->createEnumeration()->nextElement(),
                                                 uno::UNO_QUERY);
    {
        uno::Reference<util::XComplexColor> xComplexColor;
        CPPUNIT_ASSERT(xPortion->getPropertyValue(u"CharComplexColor"_ustr) >>= xComplexColor);
        CPPUNIT_ASSERT(xComplexColor.is());
        auto aComplexColor = model::color::getFromXComplexColor(xComplexColor);
        CPPUNIT_ASSERT_EQUAL(model::ThemeColorType::Accent1, aComplexColor.getThemeColorType());
        CPPUNIT_ASSERT_EQUAL(model::TransformationType::LumMod,
                             aComplexColor.getTransformations()[0].meType);
        CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(2000),
                             aComplexColor.getTransformations()[0].mnValue);
        CPPUNIT_ASSERT_EQUAL(model::TransformationType::LumOff,
                             aComplexColor.getTransformations()[1].meType);
        CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(8000),
                             aComplexColor.getTransformations()[1].mnValue);
    }
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testFillColorTheme)
{
    // Given an Impress document with a selected shape:
    createSdImpressDoc();
    uno::Reference<drawing::XDrawPagesSupplier> xPagesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xPage(xPagesSupplier->getDrawPages()->getDrawPageByIndex(0));
    uno::Reference<beans::XPropertySet> xShape(xPage->getShapeByIndex(0));
    uno::Reference<frame::XModel> xModel(mxComponent, uno::UNO_QUERY);
    uno::Reference<view::XSelectionSupplier> xController(xModel->getCurrentController(),
                                                         uno::UNO_QUERY);
    xController->select(cpo::uno::Any(xShape));

    // Change fill color
    {
        model::ComplexColor aComplexColor;
        aComplexColor.setThemeColor(model::ThemeColorType::Accent1);
        aComplexColor.addTransformation({ model::TransformationType::LumMod, 4000 });
        aComplexColor.addTransformation({ model::TransformationType::LumOff, 6000 });

        OUString aJSON
            = OStringToOUString(model::color::convertToJSON(aComplexColor), RTL_TEXTENCODING_UTF8);

        // When setting the fill color of that shape, with theme metadata & effects:
        cpo::uno::Sequence<beans::PropertyValue> aColorArgs = {
            comphelper::makePropertyValue(u"FillColor.Color"_ustr, sal_Int32(0xed7d31)), // orange
            comphelper::makePropertyValue(u"FillColor.ComplexColorJSON"_ustr,
                                          cpo::uno::Any(aJSON)), // accent 1
        };
        dispatchCommand(mxComponent, u".uno:FillColor"_ustr, aColorArgs);
    }

    // Then make sure the theme index is not lost when the sidebar sets it:
    {
        uno::Reference<util::XComplexColor> xComplexColor;
        CPPUNIT_ASSERT(xShape->getPropertyValue(u"FillComplexColor"_ustr) >>= xComplexColor);
        CPPUNIT_ASSERT(xComplexColor.is());
        auto aComplexColor = model::color::getFromXComplexColor(xComplexColor);
        CPPUNIT_ASSERT_EQUAL(model::ThemeColorType::Accent1, aComplexColor.getThemeColorType());
        CPPUNIT_ASSERT_EQUAL(model::TransformationType::LumMod,
                             aComplexColor.getTransformations()[0].meType);
        CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(4000),
                             aComplexColor.getTransformations()[0].mnValue);
        CPPUNIT_ASSERT_EQUAL(model::TransformationType::LumOff,
                             aComplexColor.getTransformations()[1].meType);
        CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(6000),
                             aComplexColor.getTransformations()[1].mnValue);
    }
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf163805)
{
    createSdImpressDoc();

    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));

    drawing::FillStyle eFillStyle;
    Color aColor;
    CPPUNIT_ASSERT(xShape->getPropertyValue(u"FillStyle"_ustr) >>= eFillStyle);
    CPPUNIT_ASSERT_EQUAL(int(drawing::FillStyle_NONE), static_cast<int>(eFillStyle));
    CPPUNIT_ASSERT(xShape->getPropertyValue(u"FillColor"_ustr) >>= aColor);
    CPPUNIT_ASSERT_EQUAL(Color(0x729fcf), aColor);

    uno::Reference<frame::XModel> xModel(mxComponent, uno::UNO_QUERY);
    uno::Reference<view::XSelectionSupplier> xController(xModel->getCurrentController(),
                                                         uno::UNO_QUERY);
    xController->select(cpo::uno::Any(xShape));

    cpo::uno::Sequence<beans::PropertyValue> aColorArgs
        = { comphelper::makePropertyValue(u"FillColor.Color"_ustr, sal_Int32(0x800000)) };
    dispatchCommand(mxComponent, u".uno:FillColor"_ustr, aColorArgs);

    CPPUNIT_ASSERT(xShape->getPropertyValue(u"FillStyle"_ustr) >>= eFillStyle);

    // Without the fix in place, this test would have failed with
    // - Expected: 1
    // - Actual  : 0
    CPPUNIT_ASSERT_EQUAL(int(drawing::FillStyle_SOLID), static_cast<int>(eFillStyle));
    CPPUNIT_ASSERT(xShape->getPropertyValue(u"FillColor"_ustr) >>= aColor);
    CPPUNIT_ASSERT_EQUAL(COL_RED, aColor);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testFillColorNoColor)
{
    // Given an empty Impress document:
    createSdImpressDoc();
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();
    SfxDispatcher* pDispatcher = pViewShell->GetViewFrame()->GetDispatcher();

    // When dispatching a fill color that only has a fill style (no color), then make sure we don't
    // crash:
    XFillStyleItem aXFillStyleItem(drawing::FillStyle_NONE);
    pDispatcher->ExecuteList(SID_ATTR_FILL_COLOR, SfxCallMode::SLOT, { &aXFillStyleItem });
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf153161)
{
    createSdImpressDoc("odp/tdf153161_FlushToSave.odp");

    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xDrawPage(xDrawPagesSupplier->getDrawPages()->getDrawPageByIndex(0));
    uno::Reference<text::XTextRange> xShape(xDrawPage->getShapeByIndex(1), uno::UNO_QUERY);
    OUString sOldText(xShape->getString());
    CPPUNIT_ASSERT(sOldText.startsWith(u"在没有版本控制系统的时期"));

    // Type something, getting into text editing mode (appending) automatically
    insertStringToObject(1, u"Foo Bar", /*bUseEscape*/ false);

    saveAndReload(TestFilter::ODP);

    xDrawPagesSupplier.set(mxComponent, uno::UNO_QUERY);
    xDrawPage = xDrawPagesSupplier->getDrawPages()->getDrawPageByIndex(0);
    xShape.set(xDrawPage->getShapeByIndex(1), uno::UNO_QUERY);
    OUString sExpectedText = sOldText + "Foo Bar";
    CPPUNIT_ASSERT_EQUAL(sExpectedText, xShape->getString());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf148810)
{
    createSdImpressDoc("pptx/tdf148810_PARA_OUTLLEVEL.pptx");

    // type something to get into text editing mode (instead of shape selection).
    insertStringToObject(1, u"x", /*bUseEscape*/ false);

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    typeKey(pXImpressDocument, KEY_HOME);

    typeKey(pXImpressDocument, KEY_BACKSPACE);

    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(1, 0));
    uno::Reference<text::XTextRange> xParagraph(getParagraphFromShape(0, xShape));
    uno::Reference<beans::XPropertySet> xPropSet(xParagraph, uno::UNO_QUERY_THROW);
    sal_Int16 nNumberingLevel = -1;
    xPropSet->getPropertyValue(u"NumberingLevel"_ustr) >>= nNumberingLevel;
    CPPUNIT_ASSERT_EQUAL(sal_Int16(0), nNumberingLevel);

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    nNumberingLevel = -1;
    xPropSet->getPropertyValue(u"NumberingLevel"_ustr) >>= nNumberingLevel;

    // Without the fix in place, this test would have failed with
    // - Expected: 0
    // - Actual  : -1
    CPPUNIT_ASSERT_EQUAL(sal_Int16(0), nNumberingLevel);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf127696)
{
    createSdImpressDoc();

    dispatchCommand(mxComponent, u".uno:InsertPage"_ustr, {});

    insertStringToObject(0, u"Test", /*bUseEscape*/ false);
    dispatchCommand(mxComponent, u".uno:SelectAll"_ustr, {});
    dispatchCommand(mxComponent, u".uno:OutlineFont"_ustr, {});

    // Save it as PPTX and load it again.
    saveAndReload(TestFilter::PPTX);

    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xDrawPage(xDrawPagesSupplier->getDrawPages()->getDrawPageByIndex(1));

    uno::Reference<beans::XPropertySet> xShape(xDrawPage->getShapeByIndex(0));

    uno::Reference<text::XText> xText
        = uno::Reference<text::XTextRange>(xShape, uno::UNO_QUERY_THROW)->getText();
    CPPUNIT_ASSERT_MESSAGE("Not a text shape", xText.is());

    uno::Reference<container::XEnumerationAccess> paraEnumAccess(xText, uno::UNO_QUERY);
    uno::Reference<container::XEnumeration> paraEnum(paraEnumAccess->createEnumeration());

    uno::Reference<text::XTextRange> xParagraph(paraEnum->nextElement(), uno::UNO_QUERY_THROW);

    uno::Reference<container::XEnumerationAccess> runEnumAccess(xParagraph, uno::UNO_QUERY);
    uno::Reference<container::XEnumeration> runEnum = runEnumAccess->createEnumeration();

    uno::Reference<text::XTextRange> xRun(runEnum->nextElement(), uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xPropSet(xRun, uno::UNO_QUERY_THROW);

    bool bContoured = false;
    xPropSet->getPropertyValue(u"CharContoured"_ustr) >>= bContoured;
    CPPUNIT_ASSERT(bContoured);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testThemeShapeInsert)
{
    // Given a document with a theme, accent1 color is set to 0x000004:
    createSdImpressDoc();
    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xDrawPage(xDrawPagesSupplier->getDrawPages()->getDrawPageByIndex(0));
    uno::Reference<drawing::XMasterPageTarget> xMasterPageTarget(xDrawPage, uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xMasterPage(xMasterPageTarget->getMasterPage(),
                                                    uno::UNO_QUERY);

    auto pTheme = std::make_shared<model::Theme>(u"mytheme"_ustr);
    auto pColorSet = std::make_shared<model::ColorSet>(u"mycolorscheme"_ustr);
    pColorSet->add(model::ThemeColorType::Dark1, 0x0);
    pColorSet->add(model::ThemeColorType::Light1, 0x1);
    pColorSet->add(model::ThemeColorType::Dark2, 0x2);
    pColorSet->add(model::ThemeColorType::Light2, 0x3);
    pColorSet->add(model::ThemeColorType::Accent1, 0x4);
    pColorSet->add(model::ThemeColorType::Accent2, 0x5);
    pColorSet->add(model::ThemeColorType::Accent3, 0x6);
    pColorSet->add(model::ThemeColorType::Accent4, 0x7);
    pColorSet->add(model::ThemeColorType::Accent5, 0x8);
    pColorSet->add(model::ThemeColorType::Accent6, 0x9);
    pColorSet->add(model::ThemeColorType::Hyperlink, 0xa);
    pColorSet->add(model::ThemeColorType::FollowedHyperlink, 0xb);
    pTheme->setColorSet(pColorSet);

    xMasterPage->setPropertyValue(u"Theme"_ustr, cpo::uno::Any(model::theme::createXTheme(pTheme)));

    // When inserting a shape:
    cpo::uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"CreateDirectly"_ustr, true),
    };

    dispatchCommand(mxComponent, u".uno:BasicShapes.round-rectangle"_ustr, aArgs);

    // Then make sure the that fill color of the last shape is the accent1 color:
    sal_Int32 nShapeIndex = xDrawPage->getCount() - 1;
    uno::Reference<beans::XPropertySet> xShape(xDrawPage->getShapeByIndex(nShapeIndex));
    sal_Int32 nFillColor{};
    xShape->getPropertyValue(u"FillColor"_ustr) >>= nFillColor;

    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(0x4), nFillColor);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf168835)
{
    createSdImpressDoc("pptx/tdf168835.pptx");
    checkCurrentPageNumber(1);

    dispatchCommand(mxComponent, u".uno:InsertPage"_ustr, {});
    checkCurrentPageNumber(2);

    insertStringToObject(0, u"Title of the second slide", /*bUseEscape*/ true);

    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xDrawPage(xDrawPagesSupplier->getDrawPages()->getDrawPageByIndex(1));

    uno::Reference<beans::XPropertySet> xShape(xDrawPage->getShapeByIndex(0));
    uno::Reference<text::XTextRange> xParagraph(getParagraphFromShape(0, xShape));

    CPPUNIT_ASSERT_EQUAL(u"Title of the second slide"_ustr, xParagraph->getString());
    CPPUNIT_ASSERT_EQUAL(44.0f, xShape->getPropertyValue(u"CharHeight"_ustr).get<float>());
    CPPUNIT_ASSERT_EQUAL(sal_Int16(style::ParagraphAdjust_LEFT),
                         xShape->getPropertyValue(u"ParaAdjust"_ustr).get<sal_Int16>());
    CPPUNIT_ASSERT_EQUAL(u"Arial"_ustr,
                         xShape->getPropertyValue(u"CharFontName"_ustr).get<OUString>());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testNumToBullet)
{
    // Given a document with a shape, 2nd paragraph is a numbering:
    createSdImpressDoc("odp/num-to-bullet.odp");
    sd::ViewShell* pViewShell = getSdDocShell()->GetViewShell();
    SdPage* pPage = pViewShell->GetActualPage();
    SdrObject* pShape = pPage->GetObj(0);
    CPPUNIT_ASSERT(pShape);
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pShape, pView->GetSdrPageView());
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!pView->IsTextEdit());

    // When turning the numbering to a bullet:
    // Start text edit:
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    typeString(pImpressDocument, u"x");
    CPPUNIT_ASSERT(pView->IsTextEdit());
    // Do the switch:
    dispatchCommand(mxComponent, u".uno:DefaultBullet"_ustr, {});
    // End text edit:
    typeKey(pImpressDocument, KEY_ESCAPE);

    // Then make sure we switch to a bullet and not toggle off the numbering:
    CPPUNIT_ASSERT(!pView->IsTextEdit());
    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xDrawPage(xDrawPagesSupplier->getDrawPages()->getDrawPageByIndex(0));
    uno::Reference<beans::XPropertySet> xShape(xDrawPage->getShapeByIndex(0));
    uno::Reference<beans::XPropertySet> xParagraph(getParagraphFromShape(1, xShape),
                                                   uno::UNO_QUERY);
    // Check that list level is 1 & level 1 numbering type is a bullet:
    sal_Int16 nNumberingLevel{};
    xParagraph->getPropertyValue(u"NumberingLevel"_ustr) >>= nNumberingLevel;
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 0
    // i.e. list level was -1 (toggle off) instead of switch to bullet.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int16>(1), nNumberingLevel);
    uno::Reference<container::XIndexAccess> xNumberingRules;
    xParagraph->getPropertyValue(u"NumberingRules"_ustr) >>= xNumberingRules;
    comphelper::SequenceAsHashMap aNumberingRule(xNumberingRules->getByIndex(1));
    sal_Int16 nNumberingType = 0;
    aNumberingRule[u"NumberingType"_ustr] >>= nNumberingType;
    // Bullet and not numbering (ARABIC):
    CPPUNIT_ASSERT_EQUAL(style::NumberingType::CHAR_SPECIAL, nNumberingType);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testBulletOffOn)
{
    // Given a document with a shape, last paragraph is has a bullet:
    createSdImpressDoc("odp/bullet-off-on.odp");
    sd::ViewShell* pViewShell = getSdDocShell()->GetViewShell();
    SdPage* pPage = pViewShell->GetActualPage();
    SdrObject* pShape = pPage->GetObj(0);
    CPPUNIT_ASSERT(pShape);
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pShape, pView->GetSdrPageView());
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!pView->IsTextEdit());

    // When turning the bullet off & then back on again:
    // Start text edit:
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    typeString(pImpressDocument, u"x");
    CPPUNIT_ASSERT(pView->IsTextEdit());
    // Toggle off:
    dispatchCommand(mxComponent, u".uno:DefaultBullet"_ustr, {});
    // Toggle on:
    dispatchCommand(mxComponent, u".uno:DefaultBullet"_ustr, {});
    // End text edit:
    typeKey(pImpressDocument, KEY_ESCAPE);

    // Then make sure the result is Level 1 from the master page:
    CPPUNIT_ASSERT(!pView->IsTextEdit());
    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xDrawPage(xDrawPagesSupplier->getDrawPages()->getDrawPageByIndex(0));
    uno::Reference<beans::XPropertySet> xShape(xDrawPage->getShapeByIndex(0));
    // 5th, last paragraph.
    uno::Reference<beans::XPropertySet> xParagraph(getParagraphFromShape(4, xShape),
                                                   uno::UNO_QUERY);
    uno::Reference<container::XIndexAccess> xNumberingRules;
    xParagraph->getPropertyValue(u"NumberingRules"_ustr) >>= xNumberingRules;
    // Level 1.
    comphelper::SequenceAsHashMap aNumberingRule(xNumberingRules->getByIndex(0));
    sal_Int32 nLeftMargin = 0;
    aNumberingRule[u"LeftMargin"_ustr] >>= nLeftMargin;
    sal_Int32 nFirstLineOffset = 0;
    aNumberingRule[u"FirstLineOffset"_ustr] >>= nFirstLineOffset;
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 300
    // - Actual  : 0
    // i.e. the indent was 0cm, even if Level1 and Level2 had other values.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(300), nLeftMargin + nFirstLineOffset);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPasteInTextEditWithAnimationNode)
{
    createSdImpressDoc();

    // Give the slide an (empty) animation node, so the paragraph removal that the
    // paste below performs is reported to the animation sequence.
    uno::Reference<frame::XModel> xModel(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawView> xDrawView(xModel->getCurrentController(), uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xDrawPage(xDrawView->getCurrentPage(), uno::UNO_SET_THROW);
    uno::Reference<animations::XAnimationNodeSupplier> xAnimNodeSupplier(xDrawPage,
                                                                         uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT(xAnimNodeSupplier->getAnimationNode().is());

    // Type a word into the title placeholder, staying in text edit.
    insertStringToObject(0, u"blah", /*bUseEscape*/ false);

    // Select and copy it, then put the caret at the end so the paste appends.
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    dispatchCommand(mxComponent, u".uno:SelectAll"_ustr, {});
    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});
    typeKey(pImpressDocument, KEY_END);

    // Without the accompanying fix, this paste asserts in a dbgutil build: the
    // paragraph removal probes the shape text through the UNO forwarder, forcing
    // a text frame layout recompute while the EditEngine layout is suspended.
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});

    // The word got appended to itself.
    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    dispatchCommand(mxComponent, u".uno:SelectAll"_ustr, {});
    EditView& rEditView = pView->GetTextEditOutlinerView()->GetEditView();
    CPPUNIT_ASSERT_EQUAL(u"blahblah"_ustr, rEditView.GetSelected());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testMultiSelectionResize)
{
    // Two separate rectangles, wireframe (non-solid) dragging so the per-object
    // drag origins are exercised.
    createSdImpressDoc();
    auto* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    SdPage* pPage = pViewShell->GetActualPage();

    pView->SetSolidDragging(false);
    pView->SetSnapEnabled(false);

    rtl::Reference<SdrRectObj> pRect1
        = new SdrRectObj(pView->getSdrModelFromSdrView(), tools::Rectangle(0, 0, 1000, 1000));
    rtl::Reference<SdrRectObj> pRect2
        = new SdrRectObj(pView->getSdrModelFromSdrView(), tools::Rectangle(5000, 5000, 6000, 6000));
    pPage->NbcInsertObject(pRect1.get());
    pPage->NbcInsertObject(pRect2.get());

    // A single selection keeps the standard group frame handles, a second object
    // switches to individual handles automatically.
    pView->MarkObj(pRect1.get(), pView->GetSdrPageView());
    CPPUNIT_ASSERT(pView->IsFrameDragSingles());
    pView->MarkObj(pRect2.get(), pView->GetSdrPageView());
    CPPUNIT_ASSERT(!pView->IsFrameDragSingles());

    // Find the lower-right resize handle that belongs to the first rectangle.
    const SdrHdlList& rHdlList = pView->GetHdlList();
    SdrHdl* pDragHdl = nullptr;
    for (size_t i = 0; i < rHdlList.GetHdlCount(); ++i)
    {
        SdrHdl* pHdl = rHdlList.GetHdl(i);
        if (pHdl->GetKind() == SdrHdlKind::LowerRight && pHdl->GetObj() == pRect1.get())
        {
            pDragHdl = pHdl;
            break;
        }
    }
    CPPUNIT_ASSERT(pDragHdl);

    const tools::Rectangle aOrig1(pRect1->GetSnapRect());
    const tools::Rectangle aOrig2(pRect2->GetSnapRect());

    // Dragging that single handle must drive an all-objects resize, not the
    // single-object special drag, with each object anchored at its own origin
    // (top-left for a lower-right drag).
    CPPUNIT_ASSERT(pView->BegDragObj(pDragHdl->GetPos(), nullptr, pDragHdl, 0));
    SdrDragMethod* pDragMethod = pView->GetDragMethod();
    CPPUNIT_ASSERT(dynamic_cast<SdrDragResize*>(pDragMethod));
    std::optional<Point> oOrigin1 = pDragMethod->getIndividualDragOrigin(*pRect1);
    std::optional<Point> oOrigin2 = pDragMethod->getIndividualDragOrigin(*pRect2);
    CPPUNIT_ASSERT(oOrigin1.has_value());
    CPPUNIT_ASSERT(oOrigin2.has_value());
    CPPUNIT_ASSERT_EQUAL(aOrig1.TopLeft(), *oOrigin1);
    CPPUNIT_ASSERT_EQUAL(aOrig2.TopLeft(), *oOrigin2);

    // Double the first rectangle by moving its handle, then commit.
    pView->MovDragObj(Point(2000, 2000));
    pView->EndDragObj();

    const tools::Rectangle aNew1(pRect1->GetSnapRect());
    const tools::Rectangle aNew2(pRect2->GetSnapRect());

    // Both rectangles kept their own top-left origin and doubled in size. The
    // second rectangle did not move, unlike a shared-pivot group resize.
    CPPUNIT_ASSERT_EQUAL(aOrig1.TopLeft(), aNew1.TopLeft());
    CPPUNIT_ASSERT_EQUAL(aOrig1.Left() + 2 * (aOrig1.Right() - aOrig1.Left()), aNew1.Right());
    CPPUNIT_ASSERT_EQUAL(aOrig1.Top() + 2 * (aOrig1.Bottom() - aOrig1.Top()), aNew1.Bottom());
    CPPUNIT_ASSERT_EQUAL(aOrig2.TopLeft(), aNew2.TopLeft());
    CPPUNIT_ASSERT_EQUAL(aOrig2.Left() + 2 * (aOrig2.Right() - aOrig2.Left()), aNew2.Right());
    CPPUNIT_ASSERT_EQUAL(aOrig2.Top() + 2 * (aOrig2.Bottom() - aOrig2.Top()), aNew2.Bottom());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testRotateHandleOfAPolygonIsNotOneOfItsPoints)
{
    // A polygon has points that the user can select, and its rotate handle is not one of them.
    // Counting it as a point selects the first point of the polygon and shows the wrong mouse
    // pointer.
    createSdImpressDoc();
    auto* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    SdPage* pPage = pViewShell->GetActualPage();

    rtl::Reference<SdrRectObj> pRectangle
        = new SdrRectObj(pView->getSdrModelFromSdrView(), tools::Rectangle(0, 3000, 2000, 4000));
    basegfx::B2DPolygon aTriangle;
    aTriangle.append(basegfx::B2DPoint(5000, 3000));
    aTriangle.append(basegfx::B2DPoint(7000, 3000));
    aTriangle.append(basegfx::B2DPoint(6000, 5000));
    aTriangle.setClosed(true);
    rtl::Reference<SdrPathObj> pPolygon
        = new SdrPathObj(pView->getSdrModelFromSdrView(), SdrObjKind::Polygon,
                         basegfx::B2DPolyPolygon(aTriangle));
    pPage->NbcInsertObject(pRectangle.get());
    pPage->NbcInsertObject(pPolygon.get());

    // Two selected objects give each of them its own rotate handle.
    pView->MarkObj(pRectangle.get(), pView->GetSdrPageView());
    pView->MarkObj(pPolygon.get(), pView->GetSdrPageView());
    CPPUNIT_ASSERT(!pView->IsFrameDragSingles());

    SdrHdl* pRotateHandle = nullptr;
    const SdrHdlList& rHdlList = pView->GetHdlList();
    for (size_t i = 0; i < rHdlList.GetHdlCount(); ++i)
    {
        SdrHdl* pHdl = rHdlList.GetHdl(i);
        if (pHdl->GetKind() == SdrHdlKind::Rotate && pHdl->GetObj() == pPolygon.get())
            pRotateHandle = pHdl;
    }
    CPPUNIT_ASSERT_MESSAGE("the polygon has no rotate handle", pRotateHandle);

    CPPUNIT_ASSERT(!pView->IsPointMarkable(*pRotateHandle));
    CPPUNIT_ASSERT(!pView->MarkPoint(*pRotateHandle));
    CPPUNIT_ASSERT(!pView->HasMarkedPoints());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testMultiSelectionRotate)
{
    // Two separate, non-square rectangles, wireframe (non-solid) dragging.
    createSdImpressDoc();
    auto* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    SdPage* pPage = pViewShell->GetActualPage();

    pView->SetSolidDragging(false);
    pView->SetSnapEnabled(false);

    rtl::Reference<SdrRectObj> pRect1
        = new SdrRectObj(pView->getSdrModelFromSdrView(), tools::Rectangle(0, 0, 2000, 1000));
    rtl::Reference<SdrRectObj> pRect2
        = new SdrRectObj(pView->getSdrModelFromSdrView(), tools::Rectangle(5000, 5000, 7000, 6000));
    pPage->NbcInsertObject(pRect1.get());
    pPage->NbcInsertObject(pRect2.get());

    pView->MarkObj(pRect1.get(), pView->GetSdrPageView());
    pView->MarkObj(pRect2.get(), pView->GetSdrPageView());
    CPPUNIT_ASSERT(!pView->IsFrameDragSingles());

    // Each object gets exactly one rotate handle in the individual handle set.
    const SdrHdlList& rHdlList = pView->GetHdlList();
    int nRotateHandles = 0;
    SdrHdl* pRotateHdl = nullptr;
    for (size_t i = 0; i < rHdlList.GetHdlCount(); ++i)
    {
        SdrHdl* pHdl = rHdlList.GetHdl(i);
        if (pHdl->GetKind() == SdrHdlKind::Rotate)
        {
            ++nRotateHandles;
            if (pHdl->GetObj() == pRect1.get())
                pRotateHdl = pHdl;
        }
    }
    CPPUNIT_ASSERT_EQUAL(2, nRotateHandles);
    CPPUNIT_ASSERT(pRotateHdl);

    const Point aCenter1(pRect1->GetSnapRect().Center());
    const Point aCenter2(pRect2->GetSnapRect().Center());

    // Dragging rect1's rotate handle must drive an all-objects rotate, not the
    // single-object special drag, with each object turning around its own centre.
    CPPUNIT_ASSERT(pView->BegDragObj(pRotateHdl->GetPos(), nullptr, pRotateHdl, 0));
    SdrDragMethod* pDragMethod = pView->GetDragMethod();
    CPPUNIT_ASSERT(pDragMethod);
    CPPUNIT_ASSERT_EQUAL(PointerStyle::Rotate, pDragMethod->GetSdrDragPointer());
    std::optional<Point> oOrigin1 = pDragMethod->getIndividualDragOrigin(*pRect1);
    std::optional<Point> oOrigin2 = pDragMethod->getIndividualDragOrigin(*pRect2);
    CPPUNIT_ASSERT(oOrigin1.has_value());
    CPPUNIT_ASSERT(oOrigin2.has_value());
    CPPUNIT_ASSERT_EQUAL(aCenter1, *oOrigin1);
    CPPUNIT_ASSERT_EQUAL(aCenter2, *oOrigin2);

    // Drag the handle a quarter turn around rect1's centre, then commit.
    pView->MovDragObj(Point(aCenter1.X() + 2000, aCenter1.Y()));
    pView->EndDragObj();

    // Both rectangles rotated by the same angle and each kept its own centre. A
    // shared-pivot group rotate would instead have swung rect2's centre around
    // rect1.
    CPPUNIT_ASSERT_EQUAL(aCenter1, pRect1->GetSnapRect().Center());
    CPPUNIT_ASSERT_EQUAL(aCenter2, pRect2->GetSnapRect().Center());
    CPPUNIT_ASSERT(pRect1->GetRotateAngle() != 0_deg100);
    CPPUNIT_ASSERT_EQUAL(pRect1->GetRotateAngle().get(), pRect2->GetRotateAngle().get());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testMultiSelectionPointEditToggle)
{
    // Selecting multiple objects auto-enables Point Edit Mode (individual
    // handles). Pressing F8 / the toolbar button (.uno:ToggleObjectBezierMode)
    // must still toggle it as before, and the manual choice must persist while
    // the multi-selection is held.
    createSdImpressDoc();
    auto* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());

    // dispatchCommand needs an active frame to find the view.
    auto xDesktop = frame::Desktop::create(comphelper::getProcessComponentContext());
    auto pFrame = pXImpressDocument->GetDocShell()->GetFrame();
    CPPUNIT_ASSERT(pFrame);
    xDesktop->setActiveFrame(pFrame->GetFrame().GetFrameInterface());

    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    SdPage* pPage = pViewShell->GetActualPage();

    rtl::Reference<SdrRectObj> pRect1
        = new SdrRectObj(pView->getSdrModelFromSdrView(), tools::Rectangle(0, 0, 1000, 1000));
    rtl::Reference<SdrRectObj> pRect2
        = new SdrRectObj(pView->getSdrModelFromSdrView(), tools::Rectangle(2000, 0, 3000, 1000));
    rtl::Reference<SdrRectObj> pRect3
        = new SdrRectObj(pView->getSdrModelFromSdrView(), tools::Rectangle(4000, 0, 5000, 1000));
    pPage->NbcInsertObject(pRect1.get());
    pPage->NbcInsertObject(pRect2.get());
    pPage->NbcInsertObject(pRect3.get());

    // A single selection keeps the standard frame handles, a second object
    // auto-enables Point Edit Mode.
    pView->MarkObj(pRect1.get(), pView->GetSdrPageView());
    CPPUNIT_ASSERT(pView->IsFrameDragSingles());
    pView->MarkObj(pRect2.get(), pView->GetSdrPageView());
    CPPUNIT_ASSERT(!pView->IsFrameDragSingles());

    // Pressing F8 / the button turns Point Edit Mode off, as it did before.
    dispatchCommand(mxComponent, u".uno:ToggleObjectBezierMode"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pView->IsFrameDragSingles());

    // Pressing it again turns it back on, so the old toggle is not broken.
    dispatchCommand(mxComponent, u".uno:ToggleObjectBezierMode"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!pView->IsFrameDragSingles());

    // Turn it off, then extend the selection: the manual choice must persist and
    // not be re-forced back on while the selection stays multi.
    dispatchCommand(mxComponent, u".uno:ToggleObjectBezierMode"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pView->IsFrameDragSingles());
    pView->MarkObj(pRect3.get(), pView->GetSdrPageView());
    CPPUNIT_ASSERT(pView->IsFrameDragSingles());

    // Dropping back to a single selection restores the standard frame handles and
    // re-arms the auto default, so a fresh multi-selection enables it again.
    pView->UnmarkAllObj(pView->GetSdrPageView());
    pView->MarkObj(pRect1.get(), pView->GetSdrPageView());
    CPPUNIT_ASSERT(pView->IsFrameDragSingles());
    pView->MarkObj(pRect2.get(), pView->GetSdrPageView());
    CPPUNIT_ASSERT(!pView->IsFrameDragSingles());

    // Turning it off and then picking several objects again brings it back. Select All marks
    // every object in one step, without passing through a selection of one.
    dispatchCommand(mxComponent, u".uno:ToggleObjectBezierMode"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pView->IsFrameDragSingles());
    pView->UnmarkAllObj(pView->GetSdrPageView());
    pView->MarkAllObj(pView->GetSdrPageView());
    CPPUNIT_ASSERT(!pView->IsFrameDragSingles());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testUndoRestoresDeletedPlaceholderText)
{
    // Given a slide whose title placeholder was typed into:
    createSdImpressDoc();
    auto* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    sd::View* pView = pViewShell->GetView();
    SdrObject* pTitle = pViewShell->GetActualPage()->GetObj(0);
    CPPUNIT_ASSERT(pTitle);
    pView->MarkObj(pTitle, pView->GetSdrPageView());

    pView->SdrBeginTextEdit(pTitle);
    pView->GetTextEditOutlinerView()->GetEditView().SetSelection(ESelection::All());
    pView->GetTextEditOutlinerView()->GetEditView().InsertText(u"Typed"_ustr);
    pView->SdrEndTextEdit();
    CPPUNIT_ASSERT_EQUAL(u"Typed"_ustr,
                         pTitle->GetOutlinerParaObject()->GetTextObject().GetText(0));

    // When deleting all of that text, which puts the placeholder's prompt back:
    pView->SdrBeginTextEdit(pTitle);
    pView->GetTextEditOutlinerView()->GetEditView().SetSelection(ESelection::All());
    pView->GetTextEditOutlinerView()->GetEditView().InsertText(OUString());
    pView->SdrEndTextEdit();
    CPPUNIT_ASSERT(pTitle->IsEmptyPresObj());

    // Then one undo brings the text back. Without the fix the deletion was not undoable at all: the
    // prompt goes in before svx captures the text change, which then looks like no change.
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(u"Typed"_ustr,
                         pTitle->GetOutlinerParaObject()->GetTextObject().GetText(0));
    CPPUNIT_ASSERT(!pTitle->IsEmptyPresObj());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf166401_imageFillsAPlaceholderHoldingText)
{
    // Given a slide whose picture placeholder holds text, so an outliner object represents it:
    createSdImpressDoc("pptx/pic-placeholder-with-text.pptx");
    auto* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    sd::View* pView = pViewShell->GetView();
    SdrObject* pText = pViewShell->GetActualPage()->GetObj(0);
    CPPUNIT_ASSERT_EQUAL(SdrObjKind::OutlineText, pText->GetObjIdentifier());

    // When an image is put into it, which is what it is a placeholder for:
    pView->MarkObj(pText, pView->GetSdrPageView());
    Graphic aGraphic(Bitmap(Size(16, 16), vcl::PixelFormat::N24_BPP));
    sal_Int8 nAction = DND_ACTION_LINK;
    pView->InsertGraphic(aGraphic, nAction, pText->GetSnapRect().Center(), pText, nullptr);

    // Then a graphic object represents it, still as the picture placeholder, and the text it held
    // has given way to the image.
    SdrObject* pFilled = pViewShell->GetActualPage()->GetObj(0);
    CPPUNIT_ASSERT_EQUAL(SdrObjKind::Graphic, pFilled->GetObjIdentifier());
    CPPUNIT_ASSERT(!pFilled->HasText());

    // The shape type is what the page answers for the object, so it states the identity.
    auto xPage = mxComponent.queryThrow<drawing::XDrawPagesSupplier>()
                     ->getDrawPages()
                     ->getDrawPageByIndex(0);
    auto xShape = xPage->getShapeByIndex(0);
    CPPUNIT_ASSERT_EQUAL(u"com.sun.star.presentation.GraphicObjectShape"_ustr,
                         xShape->getShapeType());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf166401_textGivenThroughTheApi)
{
    // Given a slide with an empty picture placeholder:
    createSdImpressDoc("pptx/picture-placeholder-custom-prompt.pptx");
    auto xPage = mxComponent.queryThrow<drawing::XDrawPagesSupplier>()
                     ->getDrawPages()
                     ->getDrawPageByIndex(0);

    // When text reaches it without any editing, which is the route a script takes:
    xPage->getShapeByIndex(0).queryThrow<text::XTextRange>()->setString(
        u"Given through the API"_ustr);
    Scheduler::ProcessEventsToIdle();

    // Then an outliner object represents it, as it does for text that arrives by any other route,
    // and the placeholder is still the picture one. Without the fix the placeholder went on
    // standing for itself, and the text was painted the way a prompt is - unwrapped.
    auto xShape = xPage->getShapeByIndex(0);
    CPPUNIT_ASSERT_EQUAL(u"com.sun.star.presentation.OutlinerShape"_ustr, xShape->getShapeType());
    CPPUNIT_ASSERT_EQUAL(u"com.sun.star.presentation.GraphicObjectShape"_ustr,
                         xShape.queryThrow<beans::XPropertySet>()
                             ->getPropertyValue(u"PlaceholderShapeType"_ustr)
                             .get<OUString>());
    CPPUNIT_ASSERT_EQUAL(u"Given through the API"_ustr,
                         xShape.queryThrow<text::XTextRange>()->getString());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf166401_theEditedObjectStaysWhileEditing)
{
    // Given an empty picture placeholder in text edit, with text typed into it:
    createSdImpressDoc("pptx/picture-placeholder-custom-prompt.pptx");
    auto* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    sd::View* pView = pViewShell->GetView();
    SdrObject* pEdited = pViewShell->GetActualPage()->GetObj(0);
    pView->MarkObj(pEdited, pView->GetSdrPageView());
    pView->SdrBeginTextEdit(pEdited);
    CPPUNIT_ASSERT(pView->IsTextEdit());
    pView->GetTextEditOutlinerView()->GetEditView().SetSelection(ESelection::All());
    pView->GetTextEditOutlinerView()->GetEditView().InsertText(u"While editing"_ustr);

    // When something asks that shape for its text through UNO, which is what another view does and
    // which marks the object as no longer empty while the edit is still open:
    auto xPage = mxComponent.queryThrow<drawing::XDrawPagesSupplier>()
                     ->getDrawPages()
                     ->getDrawPageByIndex(0);
    xPage->getShapeByIndex(0).queryThrow<text::XTextRange>()->getString();
    Scheduler::ProcessEventsToIdle();

    // Then the object the edit view is working on is still the one on the page. Switching what
    // represents the placeholder here took it away mid-typing: the edit was lost and editeng
    // aborted on its undo manager.
    CPPUNIT_ASSERT_EQUAL(pEdited, pViewShell->GetActualPage()->GetObj(0));
    if (pView->IsTextEdit())
        pView->SdrEndTextEdit();
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTdf166401_anEditElsewhereIsLeftAlone)
{
    // Given two slides with a picture placeholder each, one of them in text edit with text typed
    // into it:
    createSdImpressDoc("pptx/picture-placeholder-custom-prompt.pptx");
    dispatchCommand(mxComponent, u".uno:DuplicatePage"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    auto* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    sd::View* pView = pViewShell->GetView();
    SdrPage* pEditedPage = pViewShell->GetActualPage();
    SdrObject* pEdited = pEditedPage->GetObj(0);
    pView->MarkObj(pEdited, pView->GetSdrPageView());
    pView->SdrBeginTextEdit(pEdited);
    CPPUNIT_ASSERT(pView->IsTextEdit());
    pView->GetTextEditOutlinerView()->GetEditView().SetSelection(ESelection::All());
    pView->GetTextEditOutlinerView()->GetEditView().InsertText(u"While editing"_ustr);

    // When another view asks that object for its text, which writes the typing back and marks it
    // no longer empty while the edit is still open:
    auto xPages = mxComponent.queryThrow<drawing::XDrawPagesSupplier>()->getDrawPages();
    xPages->getDrawPageByIndex(pEditedPage->GetPageNum() / 2)
        ->getShapeByIndex(0)
        .queryThrow<text::XTextRange>()
        ->getString();

    // and text then reaches the placeholder on the other slide, the pass that switches what
    // represents a placeholder runs over every page - and the object in text edit is not the one
    // that asked for it. That is what two views editing one document look like from here.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), xPages->getCount());
    const sal_Int32 nElsewhere = pEditedPage->GetPageNum() / 2 == 0 ? 1 : 0;
    auto xElsewherePage = xPages->getDrawPageByIndex(nElsewhere);
    xElsewherePage->getShapeByIndex(0)
        .queryThrow<text::XTextRange>()
        ->setString(u"Given elsewhere"_ustr);
    Scheduler::ProcessEventsToIdle();

    // Then that one is switched, so the pass did run - and the one being edited is still the object
    // the edit view holds. Taking it away mid-typing lost the edit and aborted editeng on its undo
    // manager, and the pass had only the object that asked for it to go by. The shape is asked
    // again, since a UNO shape keeps the type it was made with.
    CPPUNIT_ASSERT_EQUAL(u"com.sun.star.presentation.OutlinerShape"_ustr,
                         xElsewherePage->getShapeByIndex(0)
                             ->getShapeType());
    CPPUNIT_ASSERT_EQUAL(pEdited, pEditedPage->GetObj(0));
    if (pView->IsTextEdit())
        pView->SdrEndTextEdit();
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPresentationLintScan)
{
    // The lint scan lists an image stored at a far higher resolution than it is drawn at, a hidden
    // slide and a master slide no slide uses, and keeps the speaker notes out of the list until the
    // deck is being prepared to hand out.
    createSdImpressDoc("presentation-lint.fodp");

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    CPPUNIT_ASSERT(pDoc);

    auto scanFor = [pDoc](const sd::lint::LintOptions& rOptions, sd::lint::LintCategory eCategory) {
        sd::lint::PresentationLint aLint(*pDoc, rOptions);
        aLint.scan();

        std::vector<std::shared_ptr<sd::lint::LintFinding>> aMatches;
        for (const auto& rpFinding : aLint.getFindings())
        {
            if (rpFinding->getCategory() == eCategory)
                aMatches.push_back(rpFinding);
        }
        return aMatches;
    };

    sd::lint::LintOptions aOptions;

    // The first slide carries two images: the large JPEG the deck draws twice, and a small one
    // that is also stored at far more pixels than it is drawn at.
    CPPUNIT_ASSERT_EQUAL(size_t(2), pDoc->GetSdPage(0, PageKind::Standard)->GetObjCount());

    // The deck draws one JPEG twice, on the first slide at 4 cm across and on the third at 8 cm.
    // The two drawings share a single row, which speaks for the 4 cm drawing because that is the
    // more oversized of the two. Re-encoding the small image would free up a few kilobytes, which
    // is under the floor the scan lists, so it gets no row.
    auto aLargeImages = scanFor(aOptions, sd::lint::LintCategory::LargeImage);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aLargeImages.size());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), aLargeImages[0]->getSlideIndex());
    // The document still holds the encoded JPEG the slide was loaded from, so the row quotes
    // its size.
    CPPUNIT_ASSERT(aLargeImages[0]->getCurrentBytes() > 0);

    // The row carries no image number, because it is the only image the first slide has a row
    // for, and it says what the image is stored at so the client can write that under the line.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), aLargeImages[0]->getFacts().mnImageNumber);
    CPPUNIT_ASSERT(aLargeImages[0]->getFacts().mnEffectiveDPI > 0);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), aLargeImages[0]->getFacts().mnHiddenPercent);

    CPPUNIT_ASSERT_EQUAL(size_t(1), scanFor(aOptions, sd::lint::LintCategory::HiddenSlide).size());
    CPPUNIT_ASSERT_EQUAL(size_t(1), scanFor(aOptions, sd::lint::LintCategory::UnusedMaster).size());
    CPPUNIT_ASSERT_EQUAL(size_t(0), scanFor(aOptions, sd::lint::LintCategory::NotesContent).size());

    // Preparing the deck to hand out brings in the speaker notes of the third slide.
    aOptions.mbForPublication = true;
    auto aNotes = scanFor(aOptions, sd::lint::LintCategory::NotesContent);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aNotes.size());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), aNotes[0]->getSlideIndex());

    // At a target of 300 DPI the 8 cm drawing wants about as many pixels as the JPEG already
    // holds, so the image is left alone rather than encoded again for a fraction of its detail.
    aOptions.mnImageResolution = 300;
    CPPUNIT_ASSERT_EQUAL(size_t(0), scanFor(aOptions, sd::lint::LintCategory::LargeImage).size());

    // A target resolution of zero leaves every image alone whatever it is stored at.
    aOptions.mnImageResolution = 0;
    CPPUNIT_ASSERT_EQUAL(size_t(0), scanFor(aOptions, sd::lint::LintCategory::LargeImage).size());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPresentationLintScanReportsProgressAsItRuns)
{
    // The scan lists what it found before it has worked out a single saving, and the measurement
    // that fills the figures in afterwards runs one finding at a time.
    createSdImpressDoc("presentation-lint.fodp");

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    CPPUNIT_ASSERT(pDoc);

    auto imagesOf = [](const sd::lint::PresentationLint& rLint) {
        std::vector<std::shared_ptr<sd::lint::LintFinding>> aMatches;
        for (const auto& rpFinding : rLint.getFindings())
        {
            if (rpFinding->getCategory() == sd::lint::LintCategory::LargeImage)
                aMatches.push_back(rpFinding);
        }
        return aMatches;
    };

    const sd::lint::LintOptions aOptions;

    sd::lint::PresentationLint aLint(*pDoc, aOptions);
    aLint.scanStructure();

    // Both images of the first slide are listed straight away, told apart by their number, because
    // nothing has yet found out that one of them has too little to offer.
    auto aListed = imagesOf(aLint);
    CPPUNIT_ASSERT_EQUAL(size_t(2), aListed.size());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), aListed[0]->getFacts().mnImageNumber);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), aListed[1]->getFacts().mnImageNumber);

    CPPUNIT_ASSERT_EQUAL(size_t(2), aLint.getMeasureCount());
    CPPUNIT_ASSERT_EQUAL(size_t(0), aLint.getMeasuredCount());

    auto sumOfListedSavings = [&aLint] {
        sal_uInt64 nSum = 0;
        for (const auto& rpFinding : aLint.getFindings())
            nSum += rpFinding->getSavingBytes();
        return nSum;
    };

    // Every step leaves the running total equal to a fresh sum over the list. The figures tracked
    // here are the saving each finding is counted at, and the sum of those figures.
    std::vector<std::pair<const sd::lint::LintFinding*, sal_uInt64>> aCountedSavings;
    sal_uInt64 nRunningTotal = 0;
    for (const auto& rpFinding : aLint.getFindings())
    {
        aCountedSavings.emplace_back(rpFinding.get(), rpFinding->getSavingBytes());
        nRunningTotal += rpFinding->getSavingBytes();
    }

    // Every step measures exactly one finding, and the step that meets the image with too little to
    // offer says that the row is gone.
    size_t nSteps = 0;
    size_t nDropped = 0;
    while (aLint.hasPendingMeasurement())
    {
        const sd::lint::LintMeasureStep aStep = aLint.measureNextFinding();
        CPPUNIT_ASSERT(aStep.mpFinding);
        ++nSteps;
        if (aStep.mbDropped)
            ++nDropped;

        CPPUNIT_ASSERT_EQUAL(nSteps, aLint.getMeasuredCount());

        // The figure the finding was counted at is replaced by the one it carries now, and a
        // finding the step took off the list counts for nothing from here on.
        for (auto& rCounted : aCountedSavings)
        {
            if (rCounted.first != aStep.mpFinding.get())
                continue;

            nRunningTotal -= rCounted.second;
            rCounted.second = aStep.mbDropped ? 0 : aStep.mpFinding->getSavingBytes();
            nRunningTotal += rCounted.second;
        }

        CPPUNIT_ASSERT_EQUAL(sumOfListedSavings(), nRunningTotal);
    }

    CPPUNIT_ASSERT_EQUAL(size_t(2), nSteps);
    CPPUNIT_ASSERT_EQUAL(size_t(1), nDropped);

    aLint.finishMeasurement();

    // What stepping through the measurement leaves behind is what a scan in one go produces: the
    // one image worth a row, with its figure, and with no number now that it stands alone for its
    // slide.
    sd::lint::PresentationLint aWholeLint(*pDoc, aOptions);
    aWholeLint.scan();

    auto aStepped = imagesOf(aLint);
    auto aWhole = imagesOf(aWholeLint);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aWhole.size());
    CPPUNIT_ASSERT_EQUAL(aWhole.size(), aStepped.size());
    CPPUNIT_ASSERT_EQUAL(aWhole[0]->getFacts().mnImageNumber,
                         aStepped[0]->getFacts().mnImageNumber);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), aStepped[0]->getFacts().mnImageNumber);
    CPPUNIT_ASSERT_EQUAL(aWhole[0]->getFacts().mnEffectiveDPI,
                         aStepped[0]->getFacts().mnEffectiveDPI);
    CPPUNIT_ASSERT(aStepped[0]->getSavingBytes() > 0);
    CPPUNIT_ASSERT_EQUAL(aWhole[0]->getSavingBytes(), aStepped[0]->getSavingBytes());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPresentationLintRescanKeepsWhatItMeasured)
{
    // A deck scanned a second time at the same settings reports the savings the first scan
    // reported, out of the encodings the first scan kept.
    createSdImpressDoc("presentation-lint.fodp");

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    CPPUNIT_ASSERT(pDoc);

    auto imagesOf = [](const sd::lint::PresentationLint& rLint) {
        std::vector<std::shared_ptr<sd::lint::LintFinding>> aMatches;
        for (const auto& rpFinding : rLint.getFindings())
        {
            if (rpFinding->getCategory() == sd::lint::LintCategory::LargeImage)
                aMatches.push_back(rpFinding);
        }
        return aMatches;
    };

    const sd::lint::LintOptions aOptions;
    auto pCache = std::make_shared<sd::lint::LintMeasureCache>();

    // The cache starts out with nothing in it, so the first scan has no measurement to work from
    // and both images of the deck are encoded.
    CPPUNIT_ASSERT_EQUAL(size_t(0), pCache->getCount());

    sd::lint::PresentationLint aFirstLint(*pDoc, aOptions, pCache);
    aFirstLint.scanStructure();
    CPPUNIT_ASSERT_EQUAL(size_t(2), aFirstLint.getMeasureCount());

    while (aFirstLint.hasPendingMeasurement())
        CPPUNIT_ASSERT(aFirstLint.measureNextFinding().mpFinding);

    aFirstLint.finishMeasurement();

    // What the first scan encoded is in the cache, ready for a second scan to read.
    const size_t nCachedAfterFirst = pCache->getCount();
    CPPUNIT_ASSERT(nCachedAfterFirst > 0);

    // The second scan lines the same two images up and finds every figure among the encodings the
    // first scan left behind.
    sd::lint::PresentationLint aSecondLint(*pDoc, aOptions, pCache);
    aSecondLint.scanStructure();
    CPPUNIT_ASSERT_EQUAL(size_t(2), aSecondLint.getMeasureCount());

    while (aSecondLint.hasPendingMeasurement())
        CPPUNIT_ASSERT(aSecondLint.measureNextFinding().mpFinding);

    aSecondLint.finishMeasurement();

    // The second scan read the figures it reports and put no encoding of its own in the cache.
    CPPUNIT_ASSERT_EQUAL(nCachedAfterFirst, pCache->getCount());

    auto aFirst = imagesOf(aFirstLint);
    auto aSecond = imagesOf(aSecondLint);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aFirst.size());
    CPPUNIT_ASSERT_EQUAL(aFirst.size(), aSecond.size());
    CPPUNIT_ASSERT(aSecond[0]->getSavingBytes() > 0);
    CPPUNIT_ASSERT_EQUAL(aFirst[0]->getSavingBytes(), aSecond[0]->getSavingBytes());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPresentationLintMeasurementsBelongToTheDocument)
{
    // The measurement cache belongs to the document rather than to one view of it, so a second
    // holder is handed the encodings the first one worked out. It goes once no holder is left.
    createSdImpressDoc("presentation-lint.fodp");

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    CPPUNIT_ASSERT(pDoc);

    sd::DrawDocShell* pDocShell = pImpressDocument->GetDocShell();
    CPPUNIT_ASSERT(pDocShell);

    const sd::lint::LintOptions aOptions;
    {
        auto pFirstCache = pDocShell->getLintMeasureCache();
        CPPUNIT_ASSERT_EQUAL(size_t(0), pFirstCache->getCount());

        sd::lint::PresentationLint aFirstLint(*pDoc, aOptions, pFirstCache);
        aFirstLint.scan();

        const size_t nCachedAfterFirstScan = pFirstCache->getCount();
        CPPUNIT_ASSERT(nCachedAfterFirstScan > 0);
        const size_t nHandedInAfterFirstScan = pFirstCache->getHandedInCount();

        // Whoever asks the document next is handed the very same cache.
        auto pSecondCache = pDocShell->getLintMeasureCache();
        CPPUNIT_ASSERT_EQUAL(pFirstCache.get(), pSecondCache.get());

        // So a scan run from it reads every figure out and encodes none of the images again. Every
        // encoding a scan makes is handed to the cache, so the cache has been handed no more.
        sd::lint::PresentationLint aSecondLint(*pDoc, aOptions, pSecondCache);
        aSecondLint.scan();

        CPPUNIT_ASSERT_EQUAL(nCachedAfterFirstScan, pSecondCache->getCount());
        CPPUNIT_ASSERT_EQUAL(nHandedInAfterFirstScan, pSecondCache->getHandedInCount());
    }

    // Nothing holds the encodings any more, so the document has an empty cache to hand out again.
    auto pLaterCache = pDocShell->getLintMeasureCache();
    CPPUNIT_ASSERT_EQUAL(size_t(0), pLaterCache->getCount());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPresentationLintFix)
{
    // Every cleanup the scan offers changes the document and can be taken back again with a single
    // undo, under the name of the cleanup.
    createSdImpressDoc("presentation-lint.fodp");

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    CPPUNIT_ASSERT(pDoc);

    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT(pViewShell);
    sd::ViewShellBase& rBase = pViewShell->GetViewShellBase();

    SfxUndoManager* pUndoManager = pImpressDocument->GetDocShell()->GetUndoManager();
    CPPUNIT_ASSERT(pUndoManager);

    auto scanFor = [pDoc](sd::lint::LintCategory eCategory, bool bForPublication = false) {
        sd::lint::LintOptions aOptions;
        aOptions.mbForPublication = bForPublication;

        sd::lint::PresentationLint aLint(*pDoc, aOptions);
        aLint.scan();

        std::vector<std::shared_ptr<sd::lint::LintFinding>> aMatches;
        for (const auto& rpFinding : aLint.getFindings())
        {
            if (rpFinding->getCategory() == eCategory)
                aMatches.push_back(rpFinding);
        }
        return aMatches;
    };

    auto applyFix = [&rBase](const std::shared_ptr<sd::lint::LintFinding>& rpFinding) {
        sd::lint::LintUndoGroup aUndoGroup(rBase, rpFinding->getUndoLabel());
        rpFinding->fix(rBase);
    };

    auto getGraphicOf = [](const SdrObject* pObject) -> const Graphic& {
        auto* pGraphicObject = dynamic_cast<const SdrGrafObj*>(pObject);
        CPPUNIT_ASSERT(pGraphicObject);
        const Graphic& rGraphic = pGraphicObject->GetGraphic();
        CPPUNIT_ASSERT(rGraphic.IsGfxLink());
        return rGraphic;
    };

    auto getGraphicBytes = [&getGraphicOf](const SdrObject* pObject) {
        return sal_uInt64(getGraphicOf(pObject).GetGfxLink().GetDataSize());
    };

    // The first slide draws the JPEG at 4 cm across and the third draws the very same JPEG at 8 cm.
    // The second object of the first slide is the small image, which the scan leaves alone.
    SdPage* pFirstSlide = pDoc->GetSdPage(0, PageKind::Standard);
    SdPage* pThirdSlide = pDoc->GetSdPage(2, PageKind::Standard);
    CPPUNIT_ASSERT(pFirstSlide);
    CPPUNIT_ASSERT(pThirdSlide);
    CPPUNIT_ASSERT_EQUAL(size_t(2), pFirstSlide->GetObjCount());
    CPPUNIT_ASSERT_EQUAL(size_t(1), pThirdSlide->GetObjCount());

    const sal_uInt64 nImageBytes = getGraphicBytes(pFirstSlide->GetObj(0));
    const BitmapChecksum nImageChecksum = getGraphicOf(pFirstSlide->GetObj(0)).GetChecksum();
    CPPUNIT_ASSERT_EQUAL(nImageBytes, getGraphicBytes(pThirdSlide->GetObj(0)));
    CPPUNIT_ASSERT_EQUAL(nImageChecksum, getGraphicOf(pThirdSlide->GetObj(0)).GetChecksum());

    // One row stands for both drawings of the image, so a single cleanup deals with the two of
    // them and the document keeps one encoding of that image throughout.
    auto aLargeImages = scanFor(sd::lint::LintCategory::LargeImage);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aLargeImages.size());
    CPPUNIT_ASSERT(aLargeImages[0]->canFix());
    applyFix(aLargeImages[0]);

    CPPUNIT_ASSERT_EQUAL(SdResId(STR_LINT_UNDO_COMPRESS_IMAGE),
                         pUndoManager->GetUndoActionComment(0));

    const sal_uInt64 nFixedBytes = getGraphicBytes(pFirstSlide->GetObj(0));
    CPPUNIT_ASSERT(nFixedBytes < nImageBytes);
    CPPUNIT_ASSERT_EQUAL(nFixedBytes, getGraphicBytes(pThirdSlide->GetObj(0)));
    CPPUNIT_ASSERT_EQUAL(getGraphicOf(pFirstSlide->GetObj(0)).GetChecksum(),
                         getGraphicOf(pThirdSlide->GetObj(0)).GetChecksum());

    // Eight centimetres at the target of 150 DPI comes to 472 pixels across.
    CPPUNIT_ASSERT_EQUAL(tools::Long(472),
                         getGraphicOf(pFirstSlide->GetObj(0)).GetSizePixel().Width());

    // The image now holds the pixels the 8 cm drawing asks for, so a fresh scan does not offer it
    // again. The 4 cm drawing shows those same pixels at twice the target resolution, which is not
    // what decides whether an image is worth a row.
    CPPUNIT_ASSERT_EQUAL(size_t(0), scanFor(sd::lint::LintCategory::LargeImage).size());

    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(nImageBytes, getGraphicBytes(pFirstSlide->GetObj(0)));
    CPPUNIT_ASSERT_EQUAL(nImageBytes, getGraphicBytes(pThirdSlide->GetObj(0)));
    CPPUNIT_ASSERT_EQUAL(nImageChecksum, getGraphicOf(pFirstSlide->GetObj(0)).GetChecksum());
    CPPUNIT_ASSERT_EQUAL(nImageChecksum, getGraphicOf(pThirdSlide->GetObj(0)).GetChecksum());
    CPPUNIT_ASSERT_EQUAL(size_t(1), scanFor(sd::lint::LintCategory::LargeImage).size());

    auto aHiddenSlides = scanFor(sd::lint::LintCategory::HiddenSlide);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aHiddenSlides.size());
    applyFix(aHiddenSlides[0]);

    CPPUNIT_ASSERT_EQUAL(SdResId(STR_LINT_UNDO_DELETE_HIDDEN_SLIDE),
                         pUndoManager->GetUndoActionComment(0));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2), pDoc->GetSdPageCount(PageKind::Standard));

    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(3), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT(pDoc->GetSdPage(1, PageKind::Standard)->IsExcluded());

    const sal_uInt16 nMasterCount = pDoc->GetMasterSdPageCount(PageKind::Standard);
    auto aUnusedMasters = scanFor(sd::lint::LintCategory::UnusedMaster);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aUnusedMasters.size());
    applyFix(aUnusedMasters[0]);

    CPPUNIT_ASSERT_EQUAL(SdResId(STR_LINT_UNDO_DELETE_UNUSED_MASTER),
                         pUndoManager->GetUndoActionComment(0));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(nMasterCount - 1),
                         pDoc->GetMasterSdPageCount(PageKind::Standard));

    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(nMasterCount, pDoc->GetMasterSdPageCount(PageKind::Standard));

    // The speaker notes of the third slide only come up when the deck is being prepared to hand
    // out, and clearing them leaves the placeholder waiting to be typed into again.
    auto aNotes = scanFor(sd::lint::LintCategory::NotesContent, true);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aNotes.size());
    applyFix(aNotes[0]);

    CPPUNIT_ASSERT_EQUAL(SdResId(STR_LINT_UNDO_CLEAR_NOTES),
                         pUndoManager->GetUndoActionComment(0));
    CPPUNIT_ASSERT_EQUAL(size_t(0), scanFor(sd::lint::LintCategory::NotesContent, true).size());

    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(size_t(1), scanFor(sd::lint::LintCategory::NotesContent, true).size());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPresentationLintFixAll)
{
    // Dealing with every finding in one go leaves a single undo entry, and taking that one entry
    // back restores the whole document.
    createSdImpressDoc("presentation-lint.fodp");

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    CPPUNIT_ASSERT(pDoc);

    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT(pViewShell);
    sd::ViewShellBase& rBase = pViewShell->GetViewShellBase();

    SfxUndoManager* pUndoManager = pImpressDocument->GetDocShell()->GetUndoManager();
    CPPUNIT_ASSERT(pUndoManager);

    auto countNotesFindings = [pDoc] {
        sd::lint::LintOptions aOptions;
        aOptions.mbForPublication = true;

        sd::lint::PresentationLint aLint(*pDoc, aOptions);
        aLint.scan();

        size_t nCount = 0;
        for (const auto& rpFinding : aLint.getFindings())
        {
            if (rpFinding->getCategory() == sd::lint::LintCategory::NotesContent)
                ++nCount;
        }
        return nCount;
    };

    auto getImageBytes = [pDoc] {
        SdPage* pSlide = pDoc->GetSdPage(0, PageKind::Standard);
        CPPUNIT_ASSERT(pSlide);
        auto* pGraphicObject = dynamic_cast<SdrGrafObj*>(pSlide->GetObj(0));
        CPPUNIT_ASSERT(pGraphicObject);
        const Graphic& rGraphic = pGraphicObject->GetGraphic();
        CPPUNIT_ASSERT(rGraphic.IsGfxLink());
        return sal_uInt64(rGraphic.GetGfxLink().GetDataSize());
    };

    const sal_uInt16 nPageCount = pDoc->GetSdPageCount(PageKind::Standard);
    const sal_uInt16 nMasterCount = pDoc->GetMasterSdPageCount(PageKind::Standard);
    const sal_uInt64 nImageBytes = getImageBytes();
    CPPUNIT_ASSERT_EQUAL(size_t(1), countNotesFindings());

    sd::lint::LintOptions aOptions;
    aOptions.mbForPublication = true;

    sd::lint::PresentationLint aLint(*pDoc, aOptions);
    aLint.scan();

    // The scan measures what encoding the image again would free up, which is the figure the row
    // carries.
    sal_uInt64 nEstimatedBytes = 0;
    for (const auto& rpFinding : aLint.getFindings())
    {
        if (rpFinding->getCategory() == sd::lint::LintCategory::LargeImage)
            nEstimatedBytes += rpFinding->getSavingBytes();
    }
    CPPUNIT_ASSERT(nEstimatedBytes > 0);

    sal_uInt64 nSavedBytes = 0;
    {
        sd::lint::LintUndoGroup aUndoGroup(rBase, SdResId(STR_LINT_UNDO_FIX_ALL));
        for (const auto& rpFinding : aLint.getFindings())
        {
            if (!rpFinding->canFix())
                continue;

            rpFinding->fix(rBase);
            nSavedBytes += rpFinding->getRealizedSavingBytes();
        }
    }

    // The image is stored once however many slides draw it, so the batch reports the estimate for
    // that one image rather than a multiple of it.
    CPPUNIT_ASSERT_EQUAL(nEstimatedBytes, nSavedBytes);

    CPPUNIT_ASSERT_EQUAL(SdResId(STR_LINT_UNDO_FIX_ALL),
                         pUndoManager->GetUndoActionComment(0));
    CPPUNIT_ASSERT_EQUAL(size_t(1), pUndoManager->GetUndoActionCount());

    CPPUNIT_ASSERT_EQUAL(sal_uInt16(nPageCount - 1), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(nMasterCount - 1),
                         pDoc->GetMasterSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT(getImageBytes() < nImageBytes);
    CPPUNIT_ASSERT_EQUAL(size_t(0), countNotesFindings());

    pUndoManager->Undo();

    CPPUNIT_ASSERT_EQUAL(nPageCount, pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(nMasterCount, pDoc->GetMasterSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(nImageBytes, getImageBytes());
    CPPUNIT_ASSERT_EQUAL(size_t(1), countNotesFindings());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPresentationLintFixAllPrepared)
{
    // Working every cleanup out before any of them changes anything is what keeps the document
    // usable while a cleanup is prepared. Preparing first leaves the same single undo entry, frees
    // up the same bytes and leaves the document in the same state as dealing with the findings one
    // after another does.
    createSdImpressDoc("presentation-lint.fodp");

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    CPPUNIT_ASSERT(pDoc);

    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT(pViewShell);
    sd::ViewShellBase& rBase = pViewShell->GetViewShellBase();

    SfxUndoManager* pUndoManager = pImpressDocument->GetDocShell()->GetUndoManager();
    CPPUNIT_ASSERT(pUndoManager);

    const sal_uInt16 nPageCount = pDoc->GetSdPageCount(PageKind::Standard);
    const sal_uInt16 nMasterCount = pDoc->GetMasterSdPageCount(PageKind::Standard);

    sd::lint::LintOptions aOptions;
    aOptions.mbForPublication = true;

    sd::lint::PresentationLint aLint(*pDoc, aOptions);
    aLint.scan();

    sal_uInt64 nEstimatedBytes = 0;
    std::vector<std::shared_ptr<sd::lint::LintFinding>> aFixable;
    for (const auto& rpFinding : aLint.getFindings())
    {
        if (!rpFinding->canFix())
            continue;

        aFixable.push_back(rpFinding);
        if (rpFinding->getCategory() == sd::lint::LintCategory::LargeImage)
            nEstimatedBytes += rpFinding->getSavingBytes();
    }
    CPPUNIT_ASSERT(!aFixable.empty());
    CPPUNIT_ASSERT(nEstimatedBytes > 0);

    // Every cleanup is worked out first. The document is untouched by this, so the undo stack is
    // still empty afterwards and a cleanup cancelled here leaves no trace.
    for (const auto& rpFinding : aFixable)
        rpFinding->prepareFix();

    CPPUNIT_ASSERT_EQUAL(size_t(0), pUndoManager->GetUndoActionCount());
    CPPUNIT_ASSERT_EQUAL(nPageCount, pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(nMasterCount, pDoc->GetMasterSdPageCount(PageKind::Standard));

    sal_uInt64 nSavedBytes = 0;
    {
        sd::lint::LintUndoGroup aUndoGroup(rBase, SdResId(STR_LINT_UNDO_FIX_ALL));
        for (const auto& rpFinding : aFixable)
        {
            rpFinding->fix(rBase);
            nSavedBytes += rpFinding->getRealizedSavingBytes();
        }
    }

    CPPUNIT_ASSERT_EQUAL(nEstimatedBytes, nSavedBytes);
    CPPUNIT_ASSERT_EQUAL(size_t(1), pUndoManager->GetUndoActionCount());
    CPPUNIT_ASSERT_EQUAL(SdResId(STR_LINT_UNDO_FIX_ALL),
                         pUndoManager->GetUndoActionComment(0));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(nPageCount - 1), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(nMasterCount - 1),
                         pDoc->GetMasterSdPageCount(PageKind::Standard));

    pUndoManager->Undo();

    CPPUNIT_ASSERT_EQUAL(nPageCount, pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(nMasterCount, pDoc->GetMasterSdPageCount(PageKind::Standard));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPresentationLintFixKeepsList)
{
    // A cleanup that stays within the finding it is about leaves the rest of the list standing, so
    // the one finding can be taken off the list rather than the whole deck being scanned again.
    createSdImpressDoc("presentation-lint.fodp");

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    CPPUNIT_ASSERT(pDoc);

    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT(pViewShell);
    sd::ViewShellBase& rBase = pViewShell->GetViewShellBase();

    // Preparing the deck to hand out brings in the speaker notes as well, so the scan finds
    // something of every kind the deck holds.
    sd::lint::LintOptions aOptions;
    aOptions.mbForPublication = true;

    sd::lint::PresentationLint aLint(*pDoc, aOptions);
    aLint.scan();

    auto findingOf = [&aLint](sd::lint::LintCategory eCategory) {
        std::shared_ptr<sd::lint::LintFinding> pMatch;
        for (const auto& rpFinding : aLint.getFindings())
        {
            if (rpFinding->getCategory() == eCategory)
            {
                pMatch = rpFinding;
                break;
            }
        }
        CPPUNIT_ASSERT(pMatch);
        return pMatch;
    };

    // Encoding an image again reaches the objects that draw that one bitmap, and clearing the
    // speaker notes reaches one placeholder. Taking a slide or a master out of the document moves
    // what the findings around it are about.
    const std::shared_ptr<sd::lint::LintFinding> pImage
        = findingOf(sd::lint::LintCategory::LargeImage);
    CPPUNIT_ASSERT(!pImage->invalidatesOtherFindings());
    CPPUNIT_ASSERT(!findingOf(sd::lint::LintCategory::NotesContent)->invalidatesOtherFindings());
    CPPUNIT_ASSERT(findingOf(sd::lint::LintCategory::HiddenSlide)->invalidatesOtherFindings());
    CPPUNIT_ASSERT(findingOf(sd::lint::LintCategory::UnusedMaster)->invalidatesOtherFindings());

    // A finding that goes before its saving has been worked out leaves the measurement owing
    // nothing for it, so the steps that follow never meet it again.
    sd::lint::PresentationLint aStepLint(*pDoc, aOptions);
    aStepLint.scanStructure();

    std::shared_ptr<sd::lint::LintFinding> pUnmeasured;
    for (const auto& rpFinding : aStepLint.getFindings())
    {
        if (rpFinding->needsMeasuring())
        {
            pUnmeasured = rpFinding;
            break;
        }
    }
    CPPUNIT_ASSERT(pUnmeasured);
    CPPUNIT_ASSERT_EQUAL(size_t(0), aStepLint.getMeasuredCount());

    aStepLint.dropFinding(pUnmeasured);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aStepLint.getMeasuredCount());

    // Each finding is handed out for its figure once, and the one that went out of order is not
    // handed out at all.
    std::vector<const sd::lint::LintFinding*> aHandedOut;
    while (aStepLint.hasPendingMeasurement())
    {
        const sd::lint::LintMeasureStep aStep = aStepLint.measureNextFinding();
        CPPUNIT_ASSERT(aStep.mpFinding);
        CPPUNIT_ASSERT(aStep.mpFinding != pUnmeasured);

        for (const auto* pSeen : aHandedOut)
            CPPUNIT_ASSERT(pSeen != aStep.mpFinding.get());

        aHandedOut.push_back(aStep.mpFinding.get());
    }

    // Every finding the scan lined up is accounted for: the one that went out of order, and the
    // ones the steps handed out.
    CPPUNIT_ASSERT_EQUAL(aStepLint.getMeasureCount(), aHandedOut.size() + 1);

    std::vector<std::pair<sal_Int32, sal_Int32>> aOtherRows;
    sal_uInt64 nOtherSaving = 0;
    for (const auto& rpFinding : aLint.getFindings())
    {
        if (rpFinding == pImage)
            continue;

        aOtherRows.emplace_back(rpFinding->getFacts().mnImageNumber,
                                rpFinding->getSlideIndex());
        nOtherSaving += rpFinding->getSavingBytes();
    }

    const sal_uInt64 nTotalSaving = nOtherSaving + pImage->getSavingBytes();
    CPPUNIT_ASSERT(pImage->getSavingBytes() > 0);

    {
        sd::lint::LintUndoGroup aUndoGroup(rBase, pImage->getUndoLabel());
        pImage->fix(rBase);
    }

    aLint.dropFinding(pImage);

    // What is left reads exactly as it did, figures and all, so no row has to be measured again.
    CPPUNIT_ASSERT_EQUAL(aOtherRows.size(), aLint.getFindings().size());

    size_t nRow = 0;
    sal_uInt64 nSavingLeft = 0;
    for (const auto& rpFinding : aLint.getFindings())
    {
        CPPUNIT_ASSERT(rpFinding != pImage);
        CPPUNIT_ASSERT_EQUAL(aOtherRows[nRow].first, rpFinding->getFacts().mnImageNumber);
        CPPUNIT_ASSERT_EQUAL(aOtherRows[nRow].second, rpFinding->getSlideIndex());
        ++nRow;
        nSavingLeft += rpFinding->getSavingBytes();
    }

    // The rows that are left stand for a hidden slide, an unused master slide and the speaker
    // notes, and none of those carries a byte figure. So the image was the whole of what the list
    // offered, and dealing with it leaves the list offering nothing.
    CPPUNIT_ASSERT_EQUAL(sal_uInt64(0), nOtherSaving);
    CPPUNIT_ASSERT_EQUAL(nOtherSaving, nSavingLeft);
    CPPUNIT_ASSERT(nSavingLeft < nTotalSaving);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPresentationLintUndoAsksForList)
{
    // Taking a cleanup back puts what it dealt with into the document again, so whoever started it
    // is asked for the list afresh. Making the cleanup again asks once more.
    createSdImpressDoc("presentation-lint.fodp");

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    CPPUNIT_ASSERT(pDoc);

    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT(pViewShell);
    sd::ViewShellBase& rBase = pViewShell->GetViewShellBase();

    SfxUndoManager* pUndoManager = pImpressDocument->GetDocShell()->GetUndoManager();
    CPPUNIT_ASSERT(pUndoManager);

    auto countImageFindings = [pDoc] {
        sd::lint::PresentationLint aLint(*pDoc, sd::lint::LintOptions());
        aLint.scan();

        size_t nCount = 0;
        for (const auto& rpFinding : aLint.getFindings())
        {
            if (rpFinding->getCategory() == sd::lint::LintCategory::LargeImage)
                ++nCount;
        }
        return nCount;
    };

    int nListRequests = 0;
    auto pNotifier
        = std::make_shared<sd::lint::LintUndoNotifier>([&nListRequests] { ++nListRequests; });

    sd::lint::LintOptions aOptions;
    sd::lint::PresentationLint aLint(*pDoc, aOptions);
    aLint.scan();

    std::shared_ptr<sd::lint::LintFinding> pImage;
    for (const auto& rpFinding : aLint.getFindings())
    {
        if (rpFinding->getCategory() == sd::lint::LintCategory::LargeImage)
            pImage = rpFinding;
    }
    CPPUNIT_ASSERT(pImage);

    const size_t nUndoCountBefore = pUndoManager->GetUndoActionCount();

    {
        sd::lint::LintUndoGroup aUndoGroup(rBase, pImage->getUndoLabel(), pNotifier);
        pImage->fix(rBase);
    }

    // The list is asked for when a cleanup is taken back or made again, and the request travels
    // inside the one entry the cleanup leaves behind rather than adding an entry of its own.
    CPPUNIT_ASSERT_EQUAL(0, nListRequests);
    CPPUNIT_ASSERT_EQUAL(nUndoCountBefore + 1, pUndoManager->GetUndoActionCount());
    CPPUNIT_ASSERT_EQUAL(SdResId(STR_LINT_UNDO_COMPRESS_IMAGE),
                         pUndoManager->GetUndoActionComment(0));
    CPPUNIT_ASSERT_EQUAL(size_t(0), countImageFindings());

    // A cleanup that changes nothing is dropped off the undo stack, and the request for the list
    // that goes with it is dropped along with it.
    {
        sd::lint::LintUndoGroup aEmptyGroup(rBase, u"nothing to take back"_ustr, pNotifier);
    }
    CPPUNIT_ASSERT_EQUAL(nUndoCountBefore + 1, pUndoManager->GetUndoActionCount());

    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(1, nListRequests);
    CPPUNIT_ASSERT_EQUAL(size_t(1), countImageFindings());

    pUndoManager->Redo();
    CPPUNIT_ASSERT_EQUAL(2, nListRequests);
    CPPUNIT_ASSERT_EQUAL(size_t(0), countImageFindings());

    // The undo stack outlives whoever filled it, and an entry left over from a holder that has
    // gone asks nobody for anything.
    pNotifier.reset();
    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(2, nListRequests);
    CPPUNIT_ASSERT_EQUAL(size_t(1), countImageFindings());
}

namespace
{
/** The encoded bytes of the given bitmap, the way an image read from a document carries them. */
BinaryDataContainer encodeTestImage(const Bitmap& rBitmap)
{
    SvMemoryStream aStream;
    GraphicFilter& rFilter = GraphicFilter::GetGraphicFilter();
    const sal_uInt16 nFormat = rFilter.GetExportFormatNumberForShortName(u"jpg");
    CPPUNIT_ASSERT_EQUAL(ERRCODE_NONE,
                         rFilter.ExportGraphic(Graphic(rBitmap), u"none", aStream, nFormat));

    const sal_uInt64 nBytes = aStream.TellEnd();
    CPPUNIT_ASSERT(nBytes > 0);

    aStream.Seek(STREAM_SEEK_TO_BEGIN);
    return BinaryDataContainer(aStream, std::size_t(nBytes));
}

/** The encoded bytes of a plain bitmap of the given size in the given colour. */
BinaryDataContainer encodePlainImage(const Size& rPixelSize, Color aColour)
{
    Bitmap aBitmap(rPixelSize, vcl::PixelFormat::N24_BPP);
    aBitmap.Erase(aColour);

    return encodeTestImage(aBitmap);
}

/** A graphic read back from encoded bytes, which holds those bytes alongside its pixels. */
Graphic importTestImage(const BinaryDataContainer& rData)
{
    SvMemoryStream aStream(const_cast<sal_uInt8*>(rData.getData()), rData.getSize(),
                           StreamMode::READ);

    Graphic aGraphic;
    GraphicFilter& rFilter = GraphicFilter::GetGraphicFilter();
    CPPUNIT_ASSERT_EQUAL(ERRCODE_NONE, rFilter.ImportGraphic(aGraphic, u"", aStream));
    return aGraphic;
}

/** A bitmap of scattered colours, which no encoding shrinks to very little, so an image made from
    it is worth a row of its own. The number picks the pattern, so two bitmaps made under different
    numbers hold different pixels. */
Bitmap makeNoisyBitmap(const Size& rPixelSize, sal_Int32 nPattern)
{
    const sal_Int32 nWidth = rPixelSize.Width();
    const sal_Int32 nHeight = rPixelSize.Height();
    std::vector<sal_uInt8> aPixels(std::size_t(nWidth) * std::size_t(nHeight) * 3);

    // A run of numbers that jumps about within the byte range, so neighbouring pixels have little
    // in common and the encoded image stays large.
    sal_uInt32 nValue = sal_uInt32(nPattern) * 7919 + 12345;
    for (sal_uInt8& rByte : aPixels)
    {
        nValue = nValue * 1103515245 + 12345;
        rByte = sal_uInt8((nValue >> 16) & 0xFF);
    }

    return vcl::bitmap::CreateFromData(aPixels.data(), nWidth, nHeight, nWidth * 3, 24);
}

/** A graphic of its own, told from every other by the pixels the number picks, holding the bytes it
    was read from the way an image of a document does. */
Graphic makeLinkedTestImage(sal_Int32 nPattern)
{
    return importTestImage(encodeTestImage(makeNoisyBitmap(Size(900, 900), nPattern)));
}

/** Draws the graphic on the given slide of the deck, 2 cm across, which is small enough for the
    scan to find an 800 pixel image stored at more pixels than the deck needs. Answers the object
    that draws it. */
SdrGrafObj& addImageToSlide(SdDrawDocument& rDoc, sal_uInt16 nSlide, const Graphic& rGraphic,
                            sal_Int32 nIndex)
{
    SdPage* pPage = rDoc.GetSdPage(nSlide, PageKind::Standard);
    CPPUNIT_ASSERT(pPage);

    const tools::Rectangle aRectangle(Point(500 + nIndex * 200, 8000), Size(2000, 2000));
    rtl::Reference<SdrGrafObj> pObject = new SdrGrafObj(rDoc, rGraphic, aRectangle);
    pPage->InsertObject(pObject.get());

    return *pObject;
}

/** The same, on the first slide of the deck. */
SdrGrafObj& addImageToFirstSlide(SdDrawDocument& rDoc, const Graphic& rGraphic, sal_Int32 nIndex)
{
    return addImageToSlide(rDoc, 0, rGraphic, nIndex);
}

/** The findings of the given kind, in the order the list holds them. */
std::vector<std::shared_ptr<sd::lint::LintFinding>>
findingsOfCategory(const sd::lint::PresentationLint& rLint, sd::lint::LintCategory eCategory)
{
    std::vector<std::shared_ptr<sd::lint::LintFinding>> aMatches;
    for (const auto& rpFinding : rLint.getFindings())
    {
        if (rpFinding->getCategory() == eCategory)
            aMatches.push_back(rpFinding);
    }

    return aMatches;
}

/** Which of the red, green and blue channels are strong in each quarter of a quadrant picture: red
    at the top left, green at the top right, blue at the bottom left and yellow at the bottom
    right. */
constexpr bool gaQuadrantChannels[4][3] = {
    { true, false, false }, { false, true, false }, { false, false, true }, { true, true, false }
};

/** The quarter of a quadrant picture a colour belongs to, or -1 for a colour none of them holds. */
sal_Int32 quadrantOfColour(const Color& rColour)
{
    for (sal_Int32 nQuadrant = 0; nQuadrant < 4; ++nQuadrant)
    {
        if (gaQuadrantChannels[nQuadrant][0] == (rColour.GetRed() >= 128)
            && gaQuadrantChannels[nQuadrant][1] == (rColour.GetGreen() >= 128)
            && gaQuadrantChannels[nQuadrant][2] == (rColour.GetBlue() >= 128))
            return nQuadrant;
    }

    return -1;
}

/** A bitmap whose four quarters each carry one of the quadrant colours, with every channel jumping
    about within its own end of the range. The noise keeps the encoded picture large, so trimming
    the picture down frees up real bytes, and every channel still reads as strong or weak wherever
    a pixel is taken from. The number picks the run of noise, so two bitmaps made under different
    numbers hold different pixels. */
Bitmap makeQuadrantBitmap(const Size& rPixelSize, sal_Int32 nPattern)
{
    const sal_Int32 nWidth = rPixelSize.Width();
    const sal_Int32 nHeight = rPixelSize.Height();
    std::vector<sal_uInt8> aPixels(std::size_t(nWidth) * std::size_t(nHeight) * 3);

    sal_uInt32 nValue = sal_uInt32(nPattern) * 7919 + 12345;
    for (sal_Int32 nRow = 0; nRow < nHeight; ++nRow)
    {
        for (sal_Int32 nColumn = 0; nColumn < nWidth; ++nColumn)
        {
            const sal_Int32 nQuadrant
                = (nRow < nHeight / 2 ? 0 : 2) + (nColumn < nWidth / 2 ? 0 : 1);
            sal_uInt8* pPixel = aPixels.data() + (std::size_t(nRow) * nWidth + nColumn) * 3;

            for (sal_Int32 nChannel = 0; nChannel < 3; ++nChannel)
            {
                nValue = nValue * 1103515245 + 12345;

                // A quarter of the range keeps every value clear of the middle, so an encoding
                // that shifts the colours a little still leaves each channel on its own side.
                const sal_uInt8 nNoise = sal_uInt8((nValue >> 16) % 64);
                pPixel[nChannel] = gaQuadrantChannels[nQuadrant][nChannel] ? 255 - nNoise : nNoise;
            }
        }
    }

    return vcl::bitmap::CreateFromData(aPixels.data(), nWidth, nHeight, nWidth * 3, 24);
}

/** A quadrant picture of its own, holding the bytes it was read from the way an image of a document
    does. It carries enough pixels that hiding part of it is worth well over the few kilobytes the
    list keeps as its floor. */
Graphic makeQuadrantImage(sal_Int32 nPattern)
{
    return importTestImage(encodeTestImage(makeQuadrantBitmap(Size(1200, 1200), nPattern)));
}

/** The size of the whole picture in hundredths of a millimetre, which is the unit a crop is written
    in. A picture read back from encoded bytes carries the resolution it was written at, so it
    already knows itself in that unit. */
Size pictureLogicSize(const Graphic& rGraphic)
{
    CPPUNIT_ASSERT_EQUAL(MapUnit::Map100thMM, rGraphic.GetPrefMapMode().GetMapUnit());

    return rGraphic.GetPrefSize();
}

/** Keeps the given share of the picture off each edge of the object, the way the crop of a picture
    on a slide does. A negative share pads the picture out instead of trimming it. */
void setCropShares(SdrGrafObj& rObject, double fLeft, double fTop, double fRight, double fBottom)
{
    const Size aLogicSize = pictureLogicSize(rObject.GetGraphic());
    const text::GraphicCrop aCrop(
        sal_Int32(aLogicSize.Height() * fTop), sal_Int32(aLogicSize.Height() * fBottom),
        sal_Int32(aLogicSize.Width() * fLeft), sal_Int32(aLogicSize.Width() * fRight));

    uno::Reference<beans::XPropertySet> xShape(rObject.getUnoShape());
    CPPUNIT_ASSERT(xShape.is());
    xShape->setPropertyValue(u"GraphicCrop"_ustr, cpo::uno::Any(aCrop));
}

/** The crop the object carries, in hundredths of a millimetre. */
const SdrGrafCropItem& cropOf(const SdrGrafObj& rObject)
{
    return rObject.GetMergedItem(SDRATTR_GRAFCROP);
}

/** Draws the graphic on the first slide of the deck as a square of the given side in hundredths of
    a millimetre. Answers the object that draws it. */
SdrGrafObj& addSquareImageToFirstSlide(SdDrawDocument& rDoc, const Graphic& rGraphic,
                                       tools::Long nSide)
{
    SdPage* pPage = rDoc.GetSdPage(0, PageKind::Standard);
    CPPUNIT_ASSERT(pPage);

    rtl::Reference<SdrGrafObj> pObject
        = new SdrGrafObj(rDoc, rGraphic, tools::Rectangle(Point(500, 500), Size(nSide, nSide)));
    pPage->InsertObject(pObject.get());

    return *pObject;
}

/** The image the first slide of the deck holds at the given place in its object list. A cleanup
    puts a new object in the place of the one it changes, so the object is looked up again after
    every step. */
SdrGrafObj& imageOnFirstSlide(SdDrawDocument& rDoc, sal_uInt32 nIndex)
{
    SdPage* pPage = rDoc.GetSdPage(0, PageKind::Standard);
    CPPUNIT_ASSERT(pPage);

    auto* pObject = dynamic_cast<SdrGrafObj*>(pPage->GetObj(nIndex));
    CPPUNIT_ASSERT(pObject);

    return *pObject;
}

/** The colour of the picture the object draws, at the given share of its width and height. */
Color colourAtShare(const SdrGrafObj& rObject, double fX, double fY)
{
    Bitmap aBitmap = rObject.GetGraphic().GetBitmap();
    const Size aPixelSize = aBitmap.GetSizePixel();

    return aBitmap.GetPixelColor(sal_Int32(aPixelSize.Width() * fX),
                                 sal_Int32(aPixelSize.Height() * fY));
}

/** How many bytes the document spends on the picture the object draws. */
sal_uInt64 storedBytesOf(const SdrGrafObj& rObject)
{
    const Graphic& rGraphic = rObject.GetGraphic();
    CPPUNIT_ASSERT(rGraphic.IsGfxLink());

    return sal_uInt64(rGraphic.GetGfxLink().GetDataSize());
}
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPresentationLintEncodesATransparentImageAsPng)
{
    // JPEG has no way to hold transparency, so a bitmap that carries any comes back as PNG.
    createSdImpressDoc();

    Bitmap aBitmap(Size(600, 600), vcl::PixelFormat::N24_BPP);
    aBitmap.Erase(COL_LIGHTRED);

    sal_uInt8 nAlphaValue = 0x80;
    AlphaMask aAlphaMask(Size(600, 600), &nAlphaValue);
    const Graphic aGraphic(Bitmap(aBitmap, aAlphaMask));

    const sd::lint::LintCompressedImage aCompressed = sd::lint::compressGraphic(
        aGraphic, sal_uInt64(aGraphic.GetSizeBytes()), Size(2000, 2000), 150, 80);

    CPPUNIT_ASSERT(aCompressed.getByteCount() > 8);

    // The first eight bytes of a PNG are the signature the format begins with.
    const sal_uInt8 aPngSignature[] = { 0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A };
    for (std::size_t nByte = 0; nByte < 8; ++nByte)
        CPPUNIT_ASSERT_EQUAL(aPngSignature[nByte], aCompressed.maData.getData()[nByte]);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testLintMeasureCacheKeepsWhatFitsAndDropsTheOldest)
{
    // The cache answers with the encoding it was given for a key, keeps the first encoding stored
    // under a key it already holds, and lets the oldest go once the kept bytes are over its limit.
    createSdImpressDoc();

    sd::lint::LintMeasureCache aCache;

    const sd::lint::LintMeasureKey aFirstKey{ 111, 2000, 2000, 150, 80 };
    const sd::lint::LintMeasureKey aSecondKey{ 222, 2000, 2000, 150, 80 };

    sd::lint::LintCompressedImage aSmall;
    aSmall.maData = encodePlainImage(Size(200, 200), COL_LIGHTRED);
    CPPUNIT_ASSERT(!aSmall.maData.isEmpty());

    aCache.store(aFirstKey, aSmall);

    const auto oFound = aCache.find(aFirstKey, aSmall.getByteCount() * 4);
    CPPUNIT_ASSERT(oFound);
    CPPUNIT_ASSERT_EQUAL(aSmall.getByteCount(), oFound->getByteCount());

    // Whether the encoding is smaller is about the image that was asked after, so the same bytes
    // answer differently for a document that spends less on the image than they take.
    CPPUNIT_ASSERT(oFound->mbSmaller);
    CPPUNIT_ASSERT(!aCache.find(aFirstKey, 1)->mbSmaller);

    // A key that is already there keeps the bytes it has.
    sd::lint::LintCompressedImage aOther;
    aOther.maData = encodePlainImage(Size(300, 300), COL_LIGHTBLUE);
    CPPUNIT_ASSERT(aOther.getByteCount() != aSmall.getByteCount());

    aCache.store(aFirstKey, aOther);
    CPPUNIT_ASSERT_EQUAL(aSmall.getByteCount(), aCache.find(aFirstKey, 1)->getByteCount());

    // Two encodings of seventeen megabytes each are over the limit the cache keeps, so the one
    // that went in first goes and the one that has just gone in stays.
    constexpr std::size_t nHugeBytes = 17u * 1024 * 1024;
    SvMemoryStream aHugeStream;
    const std::vector<sal_uInt8> aHugeBlock(nHugeBytes, 0x5A);
    aHugeStream.WriteBytes(aHugeBlock.data(), nHugeBytes);
    aHugeStream.Seek(STREAM_SEEK_TO_BEGIN);

    sd::lint::LintCompressedImage aHuge;
    aHuge.maData = BinaryDataContainer(aHugeStream, nHugeBytes);

    aCache.store(aSecondKey, aHuge);

    const sd::lint::LintMeasureKey aThirdKey{ 333, 2000, 2000, 150, 80 };
    aCache.store(aThirdKey, aHuge);

    CPPUNIT_ASSERT(!aCache.find(aFirstKey, 1));
    CPPUNIT_ASSERT(!aCache.find(aSecondKey, 1));
    CPPUNIT_ASSERT(aCache.find(aThirdKey, 1));

    // Everything goes when the cache is emptied.
    aCache.clear();
    CPPUNIT_ASSERT(!aCache.find(aThirdKey, 1));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPresentationLintListsTheCostliestImageOfAGroupFirst)
{
    // The list groups the findings by the kind of problem they describe, and inside a group the
    // one the document spends the most bytes on comes first.
    createSdImpressDoc("presentation-lint.fodp");

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    CPPUNIT_ASSERT(pDoc);

    // A third image, larger than the small one of the deck and smaller than its large one.
    addImageToFirstSlide(*pDoc, makeLinkedTestImage(3), 0);

    sd::lint::LintOptions aOptions;
    aOptions.mbForPublication = true;

    sd::lint::PresentationLint aLint(*pDoc, aOptions);
    aLint.scanStructure();

    std::vector<sd::lint::LintCategory> aCategoryOrder;
    for (const auto& rpFinding : aLint.getFindings())
    {
        if (aCategoryOrder.empty() || aCategoryOrder.back() != rpFinding->getCategory())
            aCategoryOrder.push_back(rpFinding->getCategory());
    }

    // Every finding of one kind stands together, so no kind turns up twice in the list.
    std::set<sd::lint::LintCategory> aSeenCategories(aCategoryOrder.begin(), aCategoryOrder.end());
    CPPUNIT_ASSERT_EQUAL(aCategoryOrder.size(), aSeenCategories.size());
    CPPUNIT_ASSERT_EQUAL(sd::lint::LintCategory::LargeImage, aCategoryOrder.front());

    const auto aImages = findingsOfCategory(aLint, sd::lint::LintCategory::LargeImage);
    CPPUNIT_ASSERT_EQUAL(size_t(3), aImages.size());
    CPPUNIT_ASSERT(aImages[0]->getCurrentBytes() > aImages[1]->getCurrentBytes());
    CPPUNIT_ASSERT(aImages[1]->getCurrentBytes() > aImages[2]->getCurrentBytes());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPresentationLintLeavesAnAnimatedImageAlone)
{
    // An animation is a series of frames, and the size in pixels of one frame says nothing about
    // what the whole of it takes, so an animated image gets no row.
    createSdImpressDoc("presentation-lint.fodp");

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    CPPUNIT_ASSERT(pDoc);

    const sd::lint::LintOptions aOptions;
    sd::lint::PresentationLint aBeforeLint(*pDoc, aOptions);
    aBeforeLint.scanStructure();
    const size_t nImagesBefore
        = findingsOfCategory(aBeforeLint, sd::lint::LintCategory::LargeImage).size();

    SvFileStream aFileStream(m_directories.getURLFromSrc(u"/sd/qa/unit/data/") + "animated.gif",
                             StreamMode::READ);
    Graphic aAnimation;
    GraphicFilter& rFilter = GraphicFilter::GetGraphicFilter();
    CPPUNIT_ASSERT_EQUAL(ERRCODE_NONE, rFilter.ImportGraphic(aAnimation, u"", aFileStream));
    CPPUNIT_ASSERT(aAnimation.IsAnimated());

    // Drawn at one centimetre the animation carries far more pixels than the deck needs, so only
    // its being an animation keeps it off the list.
    SdPage* pPage = pDoc->GetSdPage(0, PageKind::Standard);
    CPPUNIT_ASSERT(pPage);
    rtl::Reference<SdrGrafObj> pObject
        = new SdrGrafObj(*pDoc, aAnimation, tools::Rectangle(Point(500, 11000), Size(1000, 1000)));
    pPage->InsertObject(pObject.get());

    sd::lint::PresentationLint aLint(*pDoc, aOptions);
    aLint.scanStructure();

    CPPUNIT_ASSERT_EQUAL(nImagesBefore,
                         findingsOfCategory(aLint, sd::lint::LintCategory::LargeImage).size());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPresentationLintListsAHeavilyCroppedImage)
{
    // An image most of which a crop keeps off the slide is listed as a cropped image, whatever
    // resolution the part that is shown is stored at.
    createSdImpressDoc("presentation-lint.fodp");

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    CPPUNIT_ASSERT(pDoc);

    const sd::lint::LintOptions aOptions;
    sd::lint::PresentationLint aBeforeLint(*pDoc, aOptions);
    aBeforeLint.scan();
    const size_t nImagesBefore
        = findingsOfCategory(aBeforeLint, sd::lint::LintCategory::LargeImage).size();

    // Twelve centimetres across is wide enough for the quarter that is left to carry no more
    // pixels than the target resolution asks for, so the crop alone is what earns the row.
    SdrGrafObj& rObject = addSquareImageToFirstSlide(*pDoc, makeQuadrantImage(5), 12000);
    setCropShares(rObject, 0.0, 0.0, 0.5, 0.5);

    sd::lint::PresentationLint aLint(*pDoc, aOptions);
    aLint.scan();

    CPPUNIT_ASSERT_EQUAL(nImagesBefore,
                         findingsOfCategory(aLint, sd::lint::LintCategory::LargeImage).size());

    const auto aCropped = findingsOfCategory(aLint, sd::lint::LintCategory::CroppedImage);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aCropped.size());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), aCropped[0]->getSlideIndex());
    CPPUNIT_ASSERT(aCropped[0]->getSavingBytes() > 0);

    // Half the width and half the height are kept off, which leaves three quarters of the area
    // hidden. The row says that share and what the document spends on the whole picture.
    CPPUNIT_ASSERT_EQUAL(storedBytesOf(rObject), aCropped[0]->getCurrentBytes());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(75), aCropped[0]->getFacts().mnHiddenPercent);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPresentationLintFixBakesTheCrop)
{
    // Cleaning up a cropped image leaves the slide showing the same picture out of a bitmap that
    // holds only the part of it that is shown.
    createSdImpressDoc("presentation-lint.fodp");

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    CPPUNIT_ASSERT(pDoc);

    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT(pViewShell);
    sd::ViewShellBase& rBase = pViewShell->GetViewShellBase();

    SfxUndoManager* pUndoManager = pImpressDocument->GetDocShell()->GetUndoManager();
    CPPUNIT_ASSERT(pUndoManager);

    SdrGrafObj& rObject = addSquareImageToFirstSlide(*pDoc, makeQuadrantImage(5), 12000);
    const sal_uInt32 nIndex = rObject.GetOrdNum();
    setCropShares(rObject, 0.0, 0.0, 0.5, 0.5);

    const tools::Rectangle aRectangleBefore = rObject.GetLogicRect();
    const sal_uInt64 nBytesBefore = storedBytesOf(rObject);
    const Size aPixelsBefore = rObject.GetGraphic().GetSizePixel();

    const sd::lint::LintOptions aOptions;
    sd::lint::PresentationLint aLint(*pDoc, aOptions);
    aLint.scan();

    const auto aCropped = findingsOfCategory(aLint, sd::lint::LintCategory::CroppedImage);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aCropped.size());

    {
        sd::lint::LintUndoGroup aUndoGroup(rBase, aCropped[0]->getUndoLabel());
        aCropped[0]->fix(rBase);
    }

    CPPUNIT_ASSERT_EQUAL(SdResId(STR_LINT_UNDO_TRIM_IMAGE), pUndoManager->GetUndoActionComment(0));
    CPPUNIT_ASSERT(aCropped[0]->getRealizedSavingBytes() > 0);

    const SdrGrafObj& rFixed = imageOnFirstSlide(*pDoc, nIndex);

    // Nothing is kept off the picture any more, and the slide gives it the room it already had.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), cropOf(rFixed).GetLeft());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), cropOf(rFixed).GetTop());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), cropOf(rFixed).GetRight());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), cropOf(rFixed).GetBottom());
    CPPUNIT_ASSERT_EQUAL(aRectangleBefore, rFixed.GetLogicRect());

    // Only the quarter the crop left showing is still there. Trimming a bitmap takes the row and
    // the column the crop lands on as well, so the result can come out a pixel longer per side.
    const Size aPixelsAfter = rFixed.GetGraphic().GetSizePixel();
    CPPUNIT_ASSERT(aPixelsAfter.Width() >= aPixelsBefore.Width() / 2);
    CPPUNIT_ASSERT(aPixelsAfter.Width() <= aPixelsBefore.Width() / 2 + 1);
    CPPUNIT_ASSERT(aPixelsAfter.Height() >= aPixelsBefore.Height() / 2);
    CPPUNIT_ASSERT(aPixelsAfter.Height() <= aPixelsBefore.Height() / 2 + 1);

    // The crop kept the top left quarter, which is the red one.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), quadrantOfColour(colourAtShare(rFixed, 0.5, 0.5)));

    CPPUNIT_ASSERT(storedBytesOf(rFixed) < nBytesBefore);

    // The picture now holds what the slide shows, so a fresh scan offers it under neither kind.
    sd::lint::PresentationLint aAfterLint(*pDoc, aOptions);
    aAfterLint.scan();
    CPPUNIT_ASSERT_EQUAL(
        size_t(0), findingsOfCategory(aAfterLint, sd::lint::LintCategory::CroppedImage).size());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPresentationLintUndoRestoresTheCrop)
{
    // Taking back the cleanup of a cropped image brings the whole picture and its crop back, and
    // making the cleanup again trims the picture once more.
    createSdImpressDoc("presentation-lint.fodp");

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    CPPUNIT_ASSERT(pDoc);

    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT(pViewShell);
    sd::ViewShellBase& rBase = pViewShell->GetViewShellBase();

    SfxUndoManager* pUndoManager = pImpressDocument->GetDocShell()->GetUndoManager();
    CPPUNIT_ASSERT(pUndoManager);

    SdrGrafObj& rObject = addSquareImageToFirstSlide(*pDoc, makeQuadrantImage(5), 12000);
    const sal_uInt32 nIndex = rObject.GetOrdNum();
    setCropShares(rObject, 0.0, 0.0, 0.5, 0.5);

    const sal_Int32 nCropRightBefore = cropOf(rObject).GetRight();
    const sal_uInt64 nBytesBefore = storedBytesOf(rObject);
    CPPUNIT_ASSERT(nCropRightBefore > 0);

    const sd::lint::LintOptions aOptions;
    sd::lint::PresentationLint aLint(*pDoc, aOptions);
    aLint.scan();

    const auto aCropped = findingsOfCategory(aLint, sd::lint::LintCategory::CroppedImage);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aCropped.size());

    {
        sd::lint::LintUndoGroup aUndoGroup(rBase, aCropped[0]->getUndoLabel());
        aCropped[0]->fix(rBase);
    }

    const sal_uInt64 nBytesFixed = storedBytesOf(imageOnFirstSlide(*pDoc, nIndex));
    CPPUNIT_ASSERT(nBytesFixed < nBytesBefore);

    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(nCropRightBefore, cropOf(imageOnFirstSlide(*pDoc, nIndex)).GetRight());
    CPPUNIT_ASSERT_EQUAL(nBytesBefore, storedBytesOf(imageOnFirstSlide(*pDoc, nIndex)));

    pUndoManager->Redo();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), cropOf(imageOnFirstSlide(*pDoc, nIndex)).GetRight());
    CPPUNIT_ASSERT_EQUAL(nBytesFixed, storedBytesOf(imageOnFirstSlide(*pDoc, nIndex)));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPresentationLintLeavesAMixedCropImageAlone)
{
    // The document keeps one copy of a bitmap however many slides draw it, so a bitmap whose users
    // show different parts of it gets no row: trimming it would need a copy per user.
    createSdImpressDoc("presentation-lint.fodp");

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    CPPUNIT_ASSERT(pDoc);

    const sd::lint::LintOptions aOptions;
    sd::lint::PresentationLint aBeforeLint(*pDoc, aOptions);
    aBeforeLint.scanStructure();
    const size_t nImagesBefore
        = findingsOfCategory(aBeforeLint, sd::lint::LintCategory::LargeImage).size();

    const Graphic aGraphic = makeQuadrantImage(5);
    SdrGrafObj& rFirstObject = addSquareImageToFirstSlide(*pDoc, aGraphic, 2000);
    SdrGrafObj& rSecondObject = addSquareImageToFirstSlide(*pDoc, aGraphic, 2000);

    sd::lint::PresentationLint aListedLint(*pDoc, aOptions);
    aListedLint.scanStructure();
    CPPUNIT_ASSERT_EQUAL(
        nImagesBefore + 1,
        findingsOfCategory(aListedLint, sd::lint::LintCategory::LargeImage).size());

    // One slide shows the left half of the picture and the other the right half.
    setCropShares(rFirstObject, 0.0, 0.0, 0.5, 0.0);
    setCropShares(rSecondObject, 0.5, 0.0, 0.0, 0.0);

    sd::lint::PresentationLint aLint(*pDoc, aOptions);
    aLint.scanStructure();
    CPPUNIT_ASSERT_EQUAL(nImagesBefore,
                         findingsOfCategory(aLint, sd::lint::LintCategory::LargeImage).size());
    CPPUNIT_ASSERT_EQUAL(size_t(0),
                         findingsOfCategory(aLint, sd::lint::LintCategory::CroppedImage).size());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPresentationLintLeavesANegativeCropImageAlone)
{
    // A negative crop pads the picture out rather than trimming it, so there is nothing to bake in
    // and the image gets no row.
    createSdImpressDoc("presentation-lint.fodp");

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    CPPUNIT_ASSERT(pDoc);

    const sd::lint::LintOptions aOptions;
    sd::lint::PresentationLint aBeforeLint(*pDoc, aOptions);
    aBeforeLint.scanStructure();
    const size_t nImagesBefore
        = findingsOfCategory(aBeforeLint, sd::lint::LintCategory::LargeImage).size();

    SdrGrafObj& rObject = addSquareImageToFirstSlide(*pDoc, makeQuadrantImage(5), 2000);

    sd::lint::PresentationLint aListedLint(*pDoc, aOptions);
    aListedLint.scanStructure();
    CPPUNIT_ASSERT_EQUAL(
        nImagesBefore + 1,
        findingsOfCategory(aListedLint, sd::lint::LintCategory::LargeImage).size());

    setCropShares(rObject, -0.2, 0.0, 0.0, 0.0);

    sd::lint::PresentationLint aLint(*pDoc, aOptions);
    aLint.scanStructure();
    CPPUNIT_ASSERT_EQUAL(nImagesBefore,
                         findingsOfCategory(aLint, sd::lint::LintCategory::LargeImage).size());
    CPPUNIT_ASSERT_EQUAL(size_t(0),
                         findingsOfCategory(aLint, sd::lint::LintCategory::CroppedImage).size());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPresentationLintBakesTheCropOfAMirroredImage)
{
    // A crop names a part of the picture as the picture itself is stored, before the slide flips
    // it, so trimming a mirrored image keeps the part the crop names and the flip along with it.
    createSdImpressDoc("presentation-lint.fodp");

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    CPPUNIT_ASSERT(pDoc);

    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT(pViewShell);
    sd::ViewShellBase& rBase = pViewShell->GetViewShellBase();

    SdrGrafObj& rObject = addSquareImageToFirstSlide(*pDoc, makeQuadrantImage(5), 12000);
    const sal_uInt32 nIndex = rObject.GetOrdNum();

    const tools::Rectangle aRectangle = rObject.GetLogicRect();
    const tools::Long nCentreX = aRectangle.Left() + aRectangle.GetWidth() / 2;
    rObject.Mirror(Point(nCentreX, aRectangle.Top()), Point(nCentreX, aRectangle.Bottom()));
    CPPUNIT_ASSERT(rObject.IsMirrored());

    setCropShares(rObject, 0.0, 0.0, 0.5, 0.5);

    const sd::lint::LintOptions aOptions;
    sd::lint::PresentationLint aLint(*pDoc, aOptions);
    aLint.scan();

    const auto aCropped = findingsOfCategory(aLint, sd::lint::LintCategory::CroppedImage);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aCropped.size());

    {
        sd::lint::LintUndoGroup aUndoGroup(rBase, aCropped[0]->getUndoLabel());
        aCropped[0]->fix(rBase);
    }

    const SdrGrafObj& rFixed = imageOnFirstSlide(*pDoc, nIndex);

    // The crop kept the top left quarter of the stored picture, which is the red one, and the
    // slide goes on showing that quarter the other way round.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), quadrantOfColour(colourAtShare(rFixed, 0.5, 0.5)));
    CPPUNIT_ASSERT(rFixed.IsMirrored());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), cropOf(rFixed).GetRight());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPresentationLintLeavesASmallCropAlone)
{
    // Trimming a sliver off a picture frees up too little to be worth reading, so a small crop
    // earns no row of its own.
    createSdImpressDoc("presentation-lint.fodp");

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    CPPUNIT_ASSERT(pDoc);

    const sd::lint::LintOptions aOptions;
    sd::lint::PresentationLint aBeforeLint(*pDoc, aOptions);
    aBeforeLint.scanStructure();
    const size_t nImagesBefore
        = findingsOfCategory(aBeforeLint, sd::lint::LintCategory::LargeImage).size();

    // Fourteen centimetres across is wide enough for the picture to carry no more pixels than the
    // target resolution asks for, so the crop is the only thing that could earn it a row.
    SdrGrafObj& rObject = addSquareImageToFirstSlide(*pDoc, makeQuadrantImage(5), 14000);
    setCropShares(rObject, 0.0, 0.0, 0.02, 0.02);

    sd::lint::PresentationLint aSmallCropLint(*pDoc, aOptions);
    aSmallCropLint.scanStructure();
    CPPUNIT_ASSERT_EQUAL(
        nImagesBefore,
        findingsOfCategory(aSmallCropLint, sd::lint::LintCategory::LargeImage).size());
    CPPUNIT_ASSERT_EQUAL(
        size_t(0), findingsOfCategory(aSmallCropLint, sd::lint::LintCategory::CroppedImage).size());

    // Hiding three quarters of the same picture is worth a row.
    setCropShares(rObject, 0.0, 0.0, 0.5, 0.5);

    sd::lint::PresentationLint aLargeCropLint(*pDoc, aOptions);
    aLargeCropLint.scanStructure();
    CPPUNIT_ASSERT_EQUAL(
        size_t(1), findingsOfCategory(aLargeCropLint, sd::lint::LintCategory::CroppedImage).size());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPresentationLintBakesTheCropOfALargeImageRow)
{
    // An image that keeps a sliver off and is stored at far more pixels than it is drawn at is
    // listed for its pixels, and its cleanup trims the sliver away as it encodes the image again.
    createSdImpressDoc("presentation-lint.fodp");

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    CPPUNIT_ASSERT(pDoc);

    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT(pViewShell);
    sd::ViewShellBase& rBase = pViewShell->GetViewShellBase();

    SdrGrafObj& rObject = addSquareImageToFirstSlide(*pDoc, makeQuadrantImage(5), 2000);
    const sal_uInt32 nIndex = rObject.GetOrdNum();
    setCropShares(rObject, 0.02, 0.02, 0.02, 0.02);

    const sd::lint::LintOptions aOptions;
    sd::lint::PresentationLint aLint(*pDoc, aOptions);
    aLint.scan();

    CPPUNIT_ASSERT_EQUAL(size_t(0),
                         findingsOfCategory(aLint, sd::lint::LintCategory::CroppedImage).size());

    std::shared_ptr<sd::lint::LintFinding> pImage;
    for (const auto& rpFinding : findingsOfCategory(aLint, sd::lint::LintCategory::LargeImage))
    {
        if (rpFinding->getCurrentBytes() == storedBytesOf(rObject))
            pImage = rpFinding;
    }
    CPPUNIT_ASSERT(pImage);
    CPPUNIT_ASSERT_EQUAL(SdResId(STR_LINT_UNDO_COMPRESS_IMAGE), pImage->getUndoLabel());

    {
        sd::lint::LintUndoGroup aUndoGroup(rBase, pImage->getUndoLabel());
        pImage->fix(rBase);
    }

    const SdrGrafObj& rFixed = imageOnFirstSlide(*pDoc, nIndex);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), cropOf(rFixed).GetLeft());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), cropOf(rFixed).GetBottom());

    // All four quarters of the picture survive the cleanup, each where it was.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), quadrantOfColour(colourAtShare(rFixed, 0.25, 0.25)));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), quadrantOfColour(colourAtShare(rFixed, 0.75, 0.25)));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), quadrantOfColour(colourAtShare(rFixed, 0.25, 0.75)));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), quadrantOfColour(colourAtShare(rFixed, 0.75, 0.75)));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPresentationLintMeasuresTheCropOfItsOwn)
{
    // What an encoding comes to depends on the part of the picture that is shown, so a measurement
    // taken of the whole picture is never read for a crop of it.
    createSdImpressDoc("presentation-lint.fodp");

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    CPPUNIT_ASSERT(pDoc);

    auto pCache = std::make_shared<sd::lint::LintMeasureCache>();
    SdrGrafObj& rObject = addSquareImageToFirstSlide(*pDoc, makeQuadrantImage(5), 12000);

    const sd::lint::LintOptions aOptions;
    sd::lint::PresentationLint aWholeLint(*pDoc, aOptions, pCache);
    aWholeLint.scan();

    const std::size_t nKeysOfWholePicture = pCache->getCount();
    CPPUNIT_ASSERT(nKeysOfWholePicture > 0);

    setCropShares(rObject, 0.0, 0.0, 0.5, 0.5);

    sd::lint::PresentationLint aCroppedLint(*pDoc, aOptions, pCache);
    aCroppedLint.scan();

    CPPUNIT_ASSERT_EQUAL(nKeysOfWholePicture + 1, pCache->getCount());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPresentationLintFixOfAnImageOnADeletedSlideChangesNothing)
{
    // A slide that goes between the scan and the cleanup takes its images with it, so the cleanup
    // finds nothing left to replace, frees nothing up and leaves no undo entry behind.
    createSdImpressDoc("presentation-lint.fodp");

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    CPPUNIT_ASSERT(pDoc);

    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT(pViewShell);
    sd::ViewShellBase& rBase = pViewShell->GetViewShellBase();

    SfxUndoManager* pUndoManager = pImpressDocument->GetDocShell()->GetUndoManager();
    CPPUNIT_ASSERT(pUndoManager);

    // The hidden slide of the deck carries nothing, so an image of its own goes on it and goes
    // with it when the slide is taken out.
    const Graphic aGraphic = makeLinkedTestImage(4);
    SdrGrafObj& rObject = addImageToSlide(*pDoc, 1, aGraphic, 0);
    const BitmapChecksum nChecksum = aGraphic.GetChecksum();

    sd::lint::LintOptions aOptions;
    sd::lint::PresentationLint aLint(*pDoc, aOptions);
    aLint.scan();

    std::shared_ptr<sd::lint::LintFinding> pImage;
    for (const auto& rpFinding : findingsOfCategory(aLint, sd::lint::LintCategory::LargeImage))
    {
        if (rpFinding->getSlideIndex() == 1)
            pImage = rpFinding;
    }
    CPPUNIT_ASSERT(pImage);
    CPPUNIT_ASSERT(pImage->getSavingBytes() > 0);

    const auto aHiddenSlides = findingsOfCategory(aLint, sd::lint::LintCategory::HiddenSlide);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aHiddenSlides.size());

    {
        sd::lint::LintUndoGroup aUndoGroup(rBase, aHiddenSlides[0]->getUndoLabel());
        aHiddenSlides[0]->fix(rBase);
    }

    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2), pDoc->GetSdPageCount(PageKind::Standard));

    const size_t nUndoCountBefore = pUndoManager->GetUndoActionCount();

    {
        sd::lint::LintUndoGroup aUndoGroup(rBase, pImage->getUndoLabel());
        pImage->fix(rBase);
    }

    CPPUNIT_ASSERT_EQUAL(sal_uInt64(0), pImage->getRealizedSavingBytes());
    CPPUNIT_ASSERT_EQUAL(nUndoCountBefore, pUndoManager->GetUndoActionCount());

    // The image the slide took with it is the one it was.
    CPPUNIT_ASSERT_EQUAL(nChecksum, rObject.GetGraphic().GetChecksum());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPresentationLintUndoMakesAMasterPreciousAgain)
{
    // Every master a document is loaded with is marked precious, which is what keeps it from being
    // dropped automatically. Taking the cleanup back puts that mark on again, and making the
    // cleanup again takes it off.
    createSdImpressDoc("presentation-lint.fodp");

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    CPPUNIT_ASSERT(pDoc);

    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT(pViewShell);
    sd::ViewShellBase& rBase = pViewShell->GetViewShellBase();

    SfxUndoManager* pUndoManager = pImpressDocument->GetDocShell()->GetUndoManager();
    CPPUNIT_ASSERT(pUndoManager);

    sd::lint::LintOptions aOptions;
    sd::lint::PresentationLint aLint(*pDoc, aOptions);
    aLint.scan();

    const auto aMasters = findingsOfCategory(aLint, sd::lint::LintCategory::UnusedMaster);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aMasters.size());

    // Every slide of the deck builds on the one master, so the other master is the unused one.
    const SdrPage& rUsedMaster = pDoc->GetSdPage(0, PageKind::Standard)->TRG_GetMasterPage();
    const sal_uInt16 nMasterCount = pDoc->GetMasterSdPageCount(PageKind::Standard);
    rtl::Reference<SdPage> xMaster;
    for (sal_uInt16 nMaster = 0; nMaster < nMasterCount; ++nMaster)
    {
        SdPage* pMaster = pDoc->GetMasterSdPage(nMaster, PageKind::Standard);
        if (pMaster && pMaster != &rUsedMaster)
            xMaster = pMaster;
    }
    CPPUNIT_ASSERT(xMaster.is());
    CPPUNIT_ASSERT(xMaster->IsPrecious());

    {
        sd::lint::LintUndoGroup aUndoGroup(rBase, aMasters[0]->getUndoLabel());
        aMasters[0]->fix(rBase);
    }

    CPPUNIT_ASSERT_EQUAL(sal_uInt16(nMasterCount - 1),
                         pDoc->GetMasterSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT(!xMaster->IsPrecious());

    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(nMasterCount, pDoc->GetMasterSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT(xMaster->IsPrecious());

    pUndoManager->Redo();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(nMasterCount - 1),
                         pDoc->GetMasterSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT(!xMaster->IsPrecious());

    pUndoManager->Undo();
    CPPUNIT_ASSERT(xMaster->IsPrecious());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testPresentationLintUndoLeavesAnUnmarkedMasterUnmarked)
{
    // A master made during the session carries no precious mark. Taking the cleanup back brings the
    // master back the way it was, still without the mark.
    createSdImpressDoc("presentation-lint.fodp");

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    CPPUNIT_ASSERT(pDoc);

    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT(pViewShell);
    sd::ViewShellBase& rBase = pViewShell->GetViewShellBase();

    SfxUndoManager* pUndoManager = pImpressDocument->GetDocShell()->GetUndoManager();
    CPPUNIT_ASSERT(pUndoManager);

    // Every slide of the deck builds on the one master, so the other master is the unused one.
    const SdrPage& rUsedMaster = pDoc->GetSdPage(0, PageKind::Standard)->TRG_GetMasterPage();
    const sal_uInt16 nMasterCount = pDoc->GetMasterSdPageCount(PageKind::Standard);
    rtl::Reference<SdPage> xMaster;
    for (sal_uInt16 nMaster = 0; nMaster < nMasterCount; ++nMaster)
    {
        SdPage* pMaster = pDoc->GetMasterSdPage(nMaster, PageKind::Standard);
        if (pMaster && pMaster != &rUsedMaster)
            xMaster = pMaster;
    }
    CPPUNIT_ASSERT(xMaster.is());

    // A master the document was loaded with comes in marked, so the mark comes off to stand for a
    // master that was made while the document was open.
    xMaster->SetPrecious(false);

    sd::lint::LintOptions aOptions;
    sd::lint::PresentationLint aLint(*pDoc, aOptions);
    aLint.scan();

    const auto aMasters = findingsOfCategory(aLint, sd::lint::LintCategory::UnusedMaster);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aMasters.size());

    {
        sd::lint::LintUndoGroup aUndoGroup(rBase, aMasters[0]->getUndoLabel());
        aMasters[0]->fix(rBase);
    }

    CPPUNIT_ASSERT_EQUAL(sal_uInt16(nMasterCount - 1),
                         pDoc->GetMasterSdPageCount(PageKind::Standard));

    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(nMasterCount, pDoc->GetMasterSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT(!xMaster->IsPrecious());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testEditingAfterSlideSectionRename)
{
    // Typing into a shape still starts a text edit after a slide section has
    // been added and then renamed.
    createSdImpressDoc();

    dispatchCommand(mxComponent, u".uno:AddSlideSection"_ustr, {});

    uno::Sequence<beans::PropertyValue> aRenameArgs(
        comphelper::InitPropertySequence({ { u"SectionIndex"_ustr, uno::Any(sal_Int32(0)) },
                                           { u"Name"_ustr, uno::Any(u"Opening"_ustr) } }));
    dispatchCommand(mxComponent, u".uno:RenameSlideSection"_ustr, aRenameArgs);

    auto* pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    sd::SlideSectionManager& rManager = pImpressDocument->GetDoc()->GetSectionManager();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), rManager.GetSectionCount());
    CPPUNIT_ASSERT_EQUAL(u"Opening"_ustr, rManager.GetSection(0).maName);

    // The keystrokes reach the slide and open a text edit on the shape.
    insertStringToObject(0, u"Test", /*bUseEscape*/ true);

    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xDrawPage(xDrawPagesSupplier->getDrawPages()->getDrawPageByIndex(0));
    CPPUNIT_ASSERT_EQUAL(u"Test"_ustr,
                         xDrawPage->getShapeByIndex(0).queryThrow<text::XTextRange>()->getString());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testAddSlideSectionStartsAtTopmostSelectedSlide)
{
    // A selection made from the bottom up keeps its first clicked slide, the lowest one, as the
    // current slide. The new section still starts at the topmost selected slide.
    createSdImpressDoc();
    dispatchCommand(mxComponent, u".uno:InsertPage"_ustr, {});
    dispatchCommand(mxComponent, u".uno:InsertPage"_ustr, {});
    dispatchCommand(mxComponent, u".uno:InsertPage"_ustr, {});

    auto* pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(4), pDoc->GetSdPageCount(PageKind::Standard));

    vcl::ITiledRenderable& rRenderable = *pImpressDocument;
    pImpressDocument->setPart(3);
    for (int nPart = 0; nPart < 4; ++nPart)
        rRenderable.selectPart(nPart, 0);
    rRenderable.selectPart(3, 1);
    rRenderable.selectPart(2, 1);
    rRenderable.selectPart(1, 1);
    CPPUNIT_ASSERT_EQUAL(3, pImpressDocument->getPart());

    dispatchCommand(mxComponent, u".uno:AddSlideSection"_ustr, {});

    sd::SlideSectionManager& rManager = pDoc->GetSectionManager();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), rManager.GetSectionCount());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), rManager.GetSection(0).mnStartIndex);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testOutlineDemoteTitle)
{
    OutlinerView* pOutlinerView = createOutlineView({ u"A", u"B" });
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());

    // Tab in front of "B" turns the title of the second slide into a paragraph of the first.
    pOutlinerView->SetSelection(ESelection(1, 0, 1, 0));
    typeOutlineKey(KEY_TAB);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(1),
                         pImpressDocument->GetDoc()->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), pOutlinerView->GetOutliner().GetParagraphCount());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testOutlineSelectedPages)
{
    createOutlineView({ u"A", u"B" });
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    pDoc->GetSdPage(0, PageKind::Standard)->SetSelected(false);
    pDoc->GetSdPage(1, PageKind::Standard)->SetSelected(false);

    // The state of the summary slide command marks the slide of the cursor as selected.
    SfxPoolItemHolder aState;
    pImpressDocument->GetDocShell()->GetViewShell()->GetViewFrame()->GetDispatcher()->QueryState(
        SID_SUMMARY_PAGE, aState);
    CPPUNIT_ASSERT(!pDoc->GetSdPage(0, PageKind::Standard)->IsSelected());
    CPPUNIT_ASSERT(pDoc->GetSdPage(1, PageKind::Standard)->IsSelected());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testOutlineDeleteAcrossSlides)
{
    // Slides "A" with the body paragraph "x", "B" and "C".
    createSdImpressDoc();
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    auto xDrawPages = mxComponent.queryThrow<drawing::XDrawPagesSupplier>()->getDrawPages();
    xDrawPages->insertNewByIndex(0);
    xDrawPages->insertNewByIndex(1);
    const std::u16string_view aTitles[] = { u"A", u"B", u"C" };
    for (sal_uInt16 i = 0; i < std::size(aTitles); ++i)
    {
        SdPage* pPage = pDoc->GetSdPage(i, PageKind::Standard);
        pPage->SetAutoLayout(AUTOLAYOUT_TITLE_CONTENT, true);
        auto pTitle = static_cast<SdrTextObj*>(pPage->GetPresObj(PresObjKind::Title));
        pTitle->SetText(OUString(aTitles[i]));
        pTitle->SetEmptyPresObj(false);
    }
    auto pBody = static_cast<SdrTextObj*>(
        pDoc->GetSdPage(0, PageKind::Standard)->GetPresObj(PresObjKind::Outline));
    pBody->SetText(u"x"_ustr);
    pBody->SetEmptyPresObj(false);

    dispatchCommand(mxComponent, u".uno:OutlineMode"_ustr, {});
    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT_EQUAL(sd::ViewShell::ST_OUTLINE, pViewShell->GetShellType());
    auto pView = static_cast<sd::SimpleOutlinerView*>(pViewShell->GetView());
    OutlinerView* pOutlinerView = pView->GetViewByWindow(pViewShell->GetActiveWindow());
    CPPUNIT_ASSERT(pOutlinerView);
    Outliner& rOutliner = pOutlinerView->GetOutliner();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(4), rOutliner.GetParagraphCount());

    // Deleting from the end of "A" to the end of "B" removes the second slide only.
    pOutlinerView->SetSelection(ESelection(0, 1, 2, 1));
    typeOutlineKey(KEY_DELETE);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rOutliner.GetParagraphCount());
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2), pDoc->GetSdPageCount(PageKind::Standard));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testOutlineBackspaceMergesTitle)
{
    OutlinerView* pOutlinerView = createOutlineView({ u"A", u"B", u"C" });
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    SdPage* pPageA = pDoc->GetSdPage(0, PageKind::Standard);
    SdPage* pPageC = pDoc->GetSdPage(2, PageKind::Standard);

    // Backspace in front of "B" merges it into "A" and removes the slide of "B".
    pOutlinerView->SetSelection(ESelection(1, 0, 1, 0));
    typeOutlineKey(KEY_BACKSPACE);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), pOutlinerView->GetOutliner().GetParagraphCount());
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(pPageA, pDoc->GetSdPage(0, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(pPageC, pDoc->GetSdPage(1, PageKind::Standard));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testOutlineDeleteWholeTitle)
{
    OutlinerView* pOutlinerView = createOutlineView({ u"A", u"B", u"C", u"D" });
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    SdPage* pPageA = pDoc->GetSdPage(0, PageKind::Standard);
    SdPage* pPageD = pDoc->GetSdPage(3, PageKind::Standard);

    // Deleting from the end of "A" to the end of "C" removes the slides of "B" and "C".
    pOutlinerView->SetSelection(ESelection(0, 1, 2, 1));
    typeOutlineKey(KEY_DELETE);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), pOutlinerView->GetOutliner().GetParagraphCount());
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(pPageA, pDoc->GetSdPage(0, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(pPageD, pDoc->GetSdPage(1, PageKind::Standard));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testOutlineMoveTitleUp)
{
    OutlinerView* pOutlinerView = createOutlineView({ u"A", u"B", u"C" });
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    SdPage* pPageA = pDoc->GetSdPage(0, PageKind::Standard);
    SdPage* pPageB = pDoc->GetSdPage(1, PageKind::Standard);
    SdPage* pPageC = pDoc->GetSdPage(2, PageKind::Standard);

    // Moving "C" up moves its slide in front of the slide of "B".
    // Order will be A C B
    pOutlinerView->SetSelection(ESelection(2, 0, 2, 1));
    dispatchCommand(mxComponent, u".uno:OutlineUp"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(u"C"_ustr, pOutlinerView->GetOutliner().GetText(1));
    CPPUNIT_ASSERT_EQUAL(pPageC, pDoc->GetSdPage(1, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(pPageB, pDoc->GetSdPage(2, PageKind::Standard));

    // Moving "C" up again moves its slide in front of the slide of "A".
    // Order will be C A B
    pOutlinerView->SetSelection(ESelection(1, 0, 1, 1));
    dispatchCommand(mxComponent, u".uno:OutlineUp"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(u"C"_ustr, pOutlinerView->GetOutliner().GetText(0));
    CPPUNIT_ASSERT_EQUAL(pPageC, pDoc->GetSdPage(0, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(pPageA, pDoc->GetSdPage(1, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(pPageB, pDoc->GetSdPage(2, PageKind::Standard));

    // Moving "A" down, to test moving to the end.
    // Order will be C B A
    pOutlinerView->SetSelection(ESelection(1, 0, 1, 1));
    dispatchCommand(mxComponent, u".uno:OutlineDown"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(u"A"_ustr, pOutlinerView->GetOutliner().GetText(2));
    CPPUNIT_ASSERT_EQUAL(pPageC, pDoc->GetSdPage(0, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(pPageB, pDoc->GetSdPage(1, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(pPageA, pDoc->GetSdPage(2, PageKind::Standard));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testOutlineDropSlideDownIntoBody)
{
    // Slides "A", "B" with the body paragraphs "y1" and "y2", and "C".
    createSdImpressDoc();
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    auto xDrawPages = mxComponent.queryThrow<drawing::XDrawPagesSupplier>()->getDrawPages();
    xDrawPages->insertNewByIndex(0);
    xDrawPages->insertNewByIndex(1);
    const std::u16string_view aTitles[] = { u"A", u"B", u"C" };
    for (sal_uInt16 i = 0; i < std::size(aTitles); ++i)
    {
        SdPage* pPage = pDoc->GetSdPage(i, PageKind::Standard);
        pPage->SetAutoLayout(AUTOLAYOUT_TITLE_CONTENT, true);
        auto pTitle = static_cast<SdrTextObj*>(pPage->GetPresObj(PresObjKind::Title));
        pTitle->SetText(OUString(aTitles[i]));
        pTitle->SetEmptyPresObj(false);
    }
    auto pBody = static_cast<SdrTextObj*>(
        pDoc->GetSdPage(1, PageKind::Standard)->GetPresObj(PresObjKind::Outline));
    pBody->SetText(u"y1\ny2"_ustr);
    pBody->SetEmptyPresObj(false);
    SdPage* pPageA = pDoc->GetSdPage(0, PageKind::Standard);
    SdPage* pPageB = pDoc->GetSdPage(1, PageKind::Standard);
    SdPage* pPageC = pDoc->GetSdPage(2, PageKind::Standard);

    dispatchCommand(mxComponent, u".uno:OutlineMode"_ustr, {});
    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT_EQUAL(sd::ViewShell::ST_OUTLINE, pViewShell->GetShellType());
    auto pView = static_cast<sd::SimpleOutlinerView*>(pViewShell->GetView());
    OutlinerView* pOutlinerView = pView->GetViewByWindow(pViewShell->GetActiveWindow());
    CPPUNIT_ASSERT(pOutlinerView);
    Outliner& rOutliner = pOutlinerView->GetOutliner();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(5), rOutliner.GetParagraphCount());
    CPPUNIT_ASSERT_EQUAL(u"y2"_ustr, rOutliner.GetText(3));

    // Dropping "A" between "y1" and "y2" moves its slide between the slides of "B" and "C".
    pOutlinerView->SetSelection(ESelection(0, 0, 0, 1));
    rOutliner.UndoActionStart(EDITUNDO_DRAGANDDROP);
    pOutlinerView->GetEditView().MoveParagraphs(Range(0, 0), 3);
    rOutliner.UndoActionEnd();
    CPPUNIT_ASSERT_EQUAL(u"A"_ustr, rOutliner.GetText(2));
    CPPUNIT_ASSERT_EQUAL(pPageB, pDoc->GetSdPage(0, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(pPageA, pDoc->GetSdPage(1, PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(pPageC, pDoc->GetSdPage(2, PageKind::Standard));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testReflectionCommands)
{
    // The fourth shape has no reflection.
    createSdImpressDoc("pptx/shape-reflection-effect.pptx");
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pViewShell->GetActualPage()->GetObj(3), pView->GetSdrPageView());
    Scheduler::ProcessEventsToIdle();

    // The command sets the whole reflection, and the values it lacks are the defaults.
    dispatchCommand(mxComponent, u".uno:ReflectionEffect"_ustr,
                    comphelper::InitPropertySequence(
                        { { u"ReflectionEffect.Enabled"_ustr, cpo::uno::Any(true) },
                          { u"ReflectionEffect.Distance"_ustr, cpo::uno::Any(sal_Int32(500)) },
                          { u"ReflectionEffect.EndPosition"_ustr, cpo::uno::Any(sal_Int16(70)) } }));

    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(3, 0));
    CPPUNIT_ASSERT(xShape->getPropertyValue(u"ReflectionEffectEnabled"_ustr).get<bool>());
    CPPUNIT_ASSERT_EQUAL(
        sal_Int32(500),
        xShape->getPropertyValue(u"ReflectionEffectDistance"_ustr).get<sal_Int32>());
    CPPUNIT_ASSERT_EQUAL(
        sal_Int16(70),
        xShape->getPropertyValue(u"ReflectionEffectEndPosition"_ustr).get<sal_Int16>());

    // The state of the selected shape reads back through the same slot, the way the sidebar
    // sees it.
    SfxDispatcher* pDispatcher = pViewShell->GetViewFrame()->GetDispatcher();
    SfxPoolItemHolder aResult;
    CPPUNIT_ASSERT(pDispatcher->QueryState(SID_ATTR_REFLECTION, aResult) >= SfxItemState::DEFAULT);
    auto pReflection = dynamic_cast<const SdrReflectionEffectItem*>(aResult.getItem());
    CPPUNIT_ASSERT(pReflection);
    CPPUNIT_ASSERT(pReflection->isEnabled());
    CPPUNIT_ASSERT_EQUAL(sal_Int16(70), pReflection->getEndPosition());
}

namespace
{
SdrMediaObj* findMediaObject(const uno::Reference<lang::XComponent>& xComponent)
{
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(xComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdPage* pPage = pImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);
    for (const rtl::Reference<SdrObject>& pObj : *pPage)
        if (auto pMediaObj = dynamic_cast<SdrMediaObj*>(pObj.get()))
            return pMediaObj;
    return nullptr;
}
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testInsertFiles)
{
    // A picture and a media file go in as one undo step, without a media player.
    createSdImpressDoc();
    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);

    pXImpressDocument->insertFiles(
        { { createFileURL(u"TestImage1.png"), vcl::InsertFileKind::Graphic },
          { createFileURL(u"video-320x240.webm"), vcl::InsertFileKind::Media } });

    CPPUNIT_ASSERT(findMediaObject(mxComponent));
    SdPage* pPage = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);
    bool bHasGraphic = false;
    for (const rtl::Reference<SdrObject>& pObj : *pPage)
        bHasGraphic = bHasGraphic || dynamic_cast<SdrGrafObj*>(pObj.get()) != nullptr;
    CPPUNIT_ASSERT(bHasGraphic);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1),
                         pXImpressDocument->GetDoc()->GetUndoManager()->GetUndoActionCount());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testInsertMediaWithoutSize)
{
    // A media file dispatched without a size goes in at the default size, even when no media
    // player can open the file to measure it.
    createSdImpressDoc();
    dispatchCommand(mxComponent, u".uno:InsertAVMedia"_ustr,
                    { comphelper::makePropertyValue(u"URL"_ustr, createFileURL(u"silence.wav")) });

    CPPUNIT_ASSERT(findMediaObject(mxComponent));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testInsertMediaFromAppFilePicker)
{
    // Media picked with the file picker of a COKit app is embedded in the document, so the
    // slideshow has an extracted copy to play.
    createSdImpressDoc();
    // The picked file arrives as a command for the active frame.
    mxDesktop->setActiveFrame(uno::Reference<frame::XModel>(mxComponent, uno::UNO_QUERY_THROW)
                                  ->getCurrentController()
                                  ->getFrame());

    static OString aPickedUrl;
    aPickedUrl = createFileURL(u"silence.wav").toUtf8();
    COKitFilePickerProvider aProvider{};
    aProvider.pick = [](const char*, const COKitFilePickerFilter*, size_t,
                        void (*pfnPicked)(void*, const char*), void* pContext)
    { pfnPicked(pContext, aPickedUrl.getStr()); };

    comphelper::COKit::setActive(true);
    sfx2::COKitFilePicker::installProvider(&aProvider);
    comphelper::ScopeGuard aKitGuard(
        []
        {
            sfx2::COKitFilePicker::installProvider(nullptr);
            comphelper::COKit::setActive(false);
        });

    dispatchCommand(mxComponent, u".uno:InsertAVMedia"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    SdrMediaObj* pMediaObj = findMediaObject(mxComponent);
    CPPUNIT_ASSERT(pMediaObj);
    CPPUNIT_ASSERT(pMediaObj->getURL().startsWith("vnd.sun.star.Package:"));
    CPPUNIT_ASSERT(!pMediaObj->getTempURL().isEmpty());
}

namespace
{
double aspectRatio(const Size& rSize) { return rSize.Width() / double(rSize.Height()); }
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testAudioOnlyMediaIsRecognised)
{
    CPPUNIT_ASSERT(avmedia::MediaWindow::isAudioOnly(createFileURL(u"silence.wav")));
    CPPUNIT_ASSERT(avmedia::MediaWindow::isAudioOnly(createFileURL(u"audio-opus.webm")));
    CPPUNIT_ASSERT(avmedia::MediaWindow::isAudioOnly(createFileURL(u"audio-aac.m4a")));
    CPPUNIT_ASSERT(!avmedia::MediaWindow::isAudioOnly(createFileURL(u"video-320x240.webm")));
    CPPUNIT_ASSERT(!avmedia::MediaWindow::isAudioOnly(createFileURL(u"video-1920x1080.mp4")));
    // A file that cannot be read counts as audio when its MIME type says so.
    CPPUNIT_ASSERT(avmedia::MediaWindow::isAudioOnly(u"https://example.invalid/a", u"audio/ogg"));
    CPPUNIT_ASSERT(!avmedia::MediaWindow::isAudioOnly(u"https://example.invalid/a"));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testInsertAudioTakesThePlayerShape)
{
    // Audio has no picture to give it a size, so it goes in with the shape of audio controls.
    const double fPlayerAspect = aspectRatio(avmedia::MediaWindow::getAudioPlayerSize());

    createSdImpressDoc();
    dispatchCommand(mxComponent, u".uno:InsertAVMedia"_ustr,
                    { comphelper::makePropertyValue(u"URL"_ustr,
                                                    createFileURL(u"audio-opus.webm")) });
    SdrMediaObj* pMediaObj = findMediaObject(mxComponent);
    CPPUNIT_ASSERT(pMediaObj);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(fPlayerAspect, aspectRatio(pMediaObj->GetLogicRect().GetSize()),
                                 0.01);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testInsertAudioWithZeroSizeTakesThePlayerShape)
{
    // A client that measured the media and found no picture gives a size of zero.
    createSdImpressDoc();
    dispatchCommand(mxComponent, u".uno:InsertAVMedia"_ustr,
                    { comphelper::makePropertyValue(u"URL"_ustr, createFileURL(u"audio-aac.m4a")),
                      comphelper::makePropertyValue(u"Size.Width"_ustr, sal_Int32(0)),
                      comphelper::makePropertyValue(u"Size.Height"_ustr, sal_Int32(0)) });
    SdrMediaObj* pMediaObj = findMediaObject(mxComponent);
    CPPUNIT_ASSERT(pMediaObj);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(aspectRatio(avmedia::MediaWindow::getAudioPlayerSize()),
                                 aspectRatio(pMediaObj->GetLogicRect().GetSize()), 0.01);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testInsertAudioIntoPlaceholderTakesThePlayerShape)
{
    // Audio that goes into the empty content box of the layout keeps the shape of audio controls
    // and sits in the middle of the box, rather than filling it.
    createSdImpressDoc();
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    SdPage* pPage = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);
    pPage->SetAutoLayout(AUTOLAYOUT_TITLE_CONTENT, true);
    SdrObject* pContentBox = pPage->GetPresObj(PresObjKind::Outline);
    CPPUNIT_ASSERT(pContentBox);
    const ::tools::Rectangle aBoxRect = pContentBox->GetLogicRect();

    dispatchCommand(mxComponent, u".uno:InsertAVMedia"_ustr,
                    { comphelper::makePropertyValue(u"URL"_ustr,
                                                    createFileURL(u"audio-opus.webm")) });
    SdrMediaObj* pMediaObj = findMediaObject(mxComponent);
    CPPUNIT_ASSERT(pMediaObj);
    const ::tools::Rectangle aMediaRect = pMediaObj->GetLogicRect();
    CPPUNIT_ASSERT_DOUBLES_EQUAL(aspectRatio(avmedia::MediaWindow::getAudioPlayerSize()),
                                 aspectRatio(aMediaRect.GetSize()), 0.01);
    CPPUNIT_ASSERT(aMediaRect.GetWidth() < aBoxRect.GetWidth());
    CPPUNIT_ASSERT(aBoxRect.Contains(aMediaRect));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testAudioShowsTheAudioPlaceholder)
{
    // Audio is drawn as the audio bar, not as the placeholder of a video.
    createSdImpressDoc();
    dispatchCommand(mxComponent, u".uno:InsertAVMedia"_ustr,
                    { comphelper::makePropertyValue(u"URL"_ustr,
                                                    createFileURL(u"audio-opus.webm")) });
    SdrMediaObj* pMediaObj = findMediaObject(mxComponent);
    CPPUNIT_ASSERT(pMediaObj);
    Scheduler::ProcessEventsToIdle();

    const Graphic aSnapshot(pMediaObj->getSnapshot());
    const Graphic aPlaceholder(avmedia::MediaWindow::getAudioPlaceholder());
    CPPUNIT_ASSERT(!aPlaceholder.IsNone());
    CPPUNIT_ASSERT_EQUAL(aPlaceholder.GetChecksum(), aSnapshot.GetChecksum());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testInsertVideoKeepsItsShape)
{
    // With no media player to measure the video, its shape comes from the file headers.
    createSdImpressDoc();
    dispatchCommand(mxComponent, u".uno:InsertAVMedia"_ustr,
                    { comphelper::makePropertyValue(u"URL"_ustr,
                                                    createFileURL(u"video-320x240.webm")) });

    SdrMediaObj* pMediaObj = findMediaObject(mxComponent);
    CPPUNIT_ASSERT(pMediaObj);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(4.0 / 3.0, aspectRatio(pMediaObj->GetLogicRect().GetSize()), 0.01);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testInsertLargeVideoFitsTheSlide)
{
    // A full HD video is wider than the slide at its pixel size.
    createSdImpressDoc();
    dispatchCommand(mxComponent, u".uno:InsertAVMedia"_ustr,
                    { comphelper::makePropertyValue(u"URL"_ustr,
                                                    createFileURL(u"video-1920x1080.mp4")) });

    SdrMediaObj* pMediaObj = findMediaObject(mxComponent);
    CPPUNIT_ASSERT(pMediaObj);
    const Size aSize = pMediaObj->GetLogicRect().GetSize();
    const Size aPageSize = pMediaObj->getSdrPageFromSdrObject()->GetSize();
    CPPUNIT_ASSERT_LESSEQUAL(aPageSize.Width(), aSize.Width());
    CPPUNIT_ASSERT_LESSEQUAL(aPageSize.Height(), aSize.Height());
    CPPUNIT_ASSERT_DOUBLES_EQUAL(16.0 / 9.0, aspectRatio(aSize), 0.01);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testInsertRotatedVideoIsPortrait)
{
    // The file stores 640x360 frames with a quarter turn, as phones record upright video.
    createSdImpressDoc();
    dispatchCommand(mxComponent, u".uno:InsertAVMedia"_ustr,
                    { comphelper::makePropertyValue(u"URL"_ustr,
                                                    createFileURL(u"video-640x360-rotated.mp4")) });

    SdrMediaObj* pMediaObj = findMediaObject(mxComponent);
    CPPUNIT_ASSERT(pMediaObj);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(9.0 / 16.0, aspectRatio(pMediaObj->GetLogicRect().GetSize()),
                                 0.01);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testInsertVideoTakesItsDisplayShape)
{
    // The file stores 320x240 frames and asks for them to be shown at an aspect ratio of 16:9.
    createSdImpressDoc();
    dispatchCommand(mxComponent, u".uno:InsertAVMedia"_ustr,
                    { comphelper::makePropertyValue(u"URL"_ustr,
                                                    createFileURL(u"video-320x240-wide.webm")) });

    SdrMediaObj* pMediaObj = findMediaObject(mxComponent);
    CPPUNIT_ASSERT(pMediaObj);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(16.0 / 9.0, aspectRatio(pMediaObj->GetLogicRect().GetSize()),
                                 0.01);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testInsertLargeVideoFitsInsideTheMargins)
{
    // A Draw page has margins, and a full HD video is wider than the space between them.
    createSdDrawDoc();
    dispatchCommand(mxComponent, u".uno:InsertAVMedia"_ustr,
                    { comphelper::makePropertyValue(u"URL"_ustr,
                                                    createFileURL(u"video-1920x1080.mp4")) });

    SdrMediaObj* pMediaObj = findMediaObject(mxComponent);
    CPPUNIT_ASSERT(pMediaObj);
    const SdrPage* pPage = pMediaObj->getSdrPageFromSdrObject();
    CPPUNIT_ASSERT(pPage->GetLeftBorder() + pPage->GetRightBorder() > 0);
    const Size aSize = pMediaObj->GetLogicRect().GetSize();
    CPPUNIT_ASSERT_LESSEQUAL(
        pPage->GetSize().Width() - pPage->GetLeftBorder() - pPage->GetRightBorder(),
        aSize.Width());
    CPPUNIT_ASSERT_LESSEQUAL(
        pPage->GetSize().Height() - pPage->GetUpperBorder() - pPage->GetLowerBorder(),
        aSize.Height());
    CPPUNIT_ASSERT_DOUBLES_EQUAL(16.0 / 9.0, aspectRatio(aSize), 0.01);
}

namespace
{
std::vector<SdrMediaObj*> findBackgroundVideos(SdPage& rMasterPage)
{
    std::vector<SdrMediaObj*> aVideos;
    for (const rtl::Reference<SdrObject>& pObj : rMasterPage)
        if (rMasterPage.IsBackgroundVideo(*pObj))
            aVideos.push_back(static_cast<SdrMediaObj*>(pObj.get()));
    return aVideos;
}
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testVideoBackground)
{
    createSdImpressDoc();
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    SdPage& rMasterPage
        = static_cast<SdPage&>(pDoc->GetSdPage(0, PageKind::Standard)->TRG_GetMasterPage());

    // The video goes on the master page, under everything else, covering the whole page, and plays
    // muted in a loop from a copy stored in the document.
    dispatchCommand(
        mxComponent, u".uno:InsertVideoBackground"_ustr,
        { comphelper::makePropertyValue(u"FileName"_ustr, createFileURL(u"video-320x240.webm")) });
    std::vector<SdrMediaObj*> aVideos = findBackgroundVideos(rMasterPage);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aVideos.size());
    SdrMediaObj* pVideo = aVideos[0];
    CPPUNIT_ASSERT_EQUAL(static_cast<SdrObject*>(pVideo), rMasterPage.GetObj(0));
    CPPUNIT_ASSERT_EQUAL(::tools::Rectangle(Point(), rMasterPage.GetSize()),
                         pVideo->GetLogicRect());
    CPPUNIT_ASSERT(pVideo->getMediaProperties().isLoop());
    CPPUNIT_ASSERT(pVideo->getMediaProperties().isMute());
    CPPUNIT_ASSERT(pVideo->getURL().startsWith("vnd.sun.star.Package:"));
    CPPUNIT_ASSERT(!findMediaObject(mxComponent));

    // A second video replaces the first, and undo brings the first back.
    dispatchCommand(mxComponent, u".uno:InsertVideoBackground"_ustr,
                    { comphelper::makePropertyValue(u"FileName"_ustr,
                                                    createFileURL(u"video-320x240-wide.webm")) });
    aVideos = findBackgroundVideos(rMasterPage);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aVideos.size());
    CPPUNIT_ASSERT(aVideos[0] != pVideo);
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    aVideos = findBackgroundVideos(rMasterPage);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aVideos.size());
    CPPUNIT_ASSERT_EQUAL(pVideo, aVideos[0]);

    dispatchCommand(mxComponent, u".uno:RemoveVideoBackground"_ustr, {});
    CPPUNIT_ASSERT(findBackgroundVideos(rMasterPage).empty());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testVideoBackgroundStateNamesTheVideo)
{
    // The state of RemoveVideoBackground is the file name of the background video, and the
    // command is disabled while the master page has no background video.
    createSdImpressDoc();
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SfxBindings& rBindings
        = pImpressDocument->GetDocShell()->GetViewShell()->GetViewFrame()->GetBindings();
    std::unique_ptr<SfxPoolItem> pState;
    CPPUNIT_ASSERT_EQUAL(SfxItemState::DISABLED,
                         rBindings.QueryState(SID_REMOVE_VIDEO_BACKGROUND, pState));

    dispatchCommand(
        mxComponent, u".uno:InsertVideoBackground"_ustr,
        { comphelper::makePropertyValue(u"FileName"_ustr, createFileURL(u"video-320x240.webm")) });
    rBindings.QueryState(SID_REMOVE_VIDEO_BACKGROUND, pState);
    auto pFileName = dynamic_cast<const SfxStringItem*>(pState.get());
    CPPUNIT_ASSERT(pFileName);
    CPPUNIT_ASSERT_EQUAL(u"video-320x240.webm"_ustr, pFileName->GetValue());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testVideoBackgroundFromAppFilePicker)
{
    // In a COKit app the command without a file asks the app's picker, and the picked video
    // becomes the background.
    createSdImpressDoc();
    mxDesktop->setActiveFrame(uno::Reference<frame::XModel>(mxComponent, uno::UNO_QUERY_THROW)
                                  ->getCurrentController()
                                  ->getFrame());

    static OString aPickedUrl;
    aPickedUrl = createFileURL(u"video-320x240.webm").toUtf8();
    COKitFilePickerProvider aProvider{};
    aProvider.pick = [](const char*, const COKitFilePickerFilter*, size_t,
                        void (*pfnPicked)(void*, const char*), void* pContext)
    { pfnPicked(pContext, aPickedUrl.getStr()); };

    comphelper::COKit::setActive(true);
    sfx2::COKitFilePicker::installProvider(&aProvider);
    comphelper::ScopeGuard aKitGuard(
        []
        {
            sfx2::COKitFilePicker::installProvider(nullptr);
            comphelper::COKit::setActive(false);
        });

    dispatchCommand(mxComponent, u".uno:InsertVideoBackground"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SdPage& rMasterPage = static_cast<SdPage&>(
        pImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard)->TRG_GetMasterPage());
    CPPUNIT_ASSERT_EQUAL(size_t(1), findBackgroundVideos(rMasterPage).size());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testSecurityLabelFooterFitsMarking)
{
    createSdImpressDoc();
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    auto pViewShell = dynamic_cast<sd::DrawViewShell*>(pImpressDocument->GetDocShell()->GetViewShell());
    CPPUNIT_ASSERT(pViewShell);

    SdPage* pMaster = pDoc->GetMasterSdPage(0, PageKind::Standard);
    SdrObject* pFooter = pMaster->GetPresObj(PresObjKind::Footer);
    CPPUNIT_ASSERT(pFooter);
    const tools::Rectangle aOrigRect = pFooter->GetLogicRect();
    const tools::Long nMaxWidth
        = pMaster->GetSize().Width() - pMaster->GetLeftBorder() - pMaster->GetRightBorder();

    SdSecurityLabelTarget aTarget(*pViewShell);
    svx::seclabel::LabelPlacement aPlacement;

    // A short marking fits the default footer: leave the layout alone.
    aPlacement.aMarking = u"SECRET"_ustr;
    aTarget.applyMarking(aPlacement);
    CPPUNIT_ASSERT_EQUAL(aOrigRect, pFooter->GetLogicRect());

    // A longer marking widens the footer (centred, same height) instead of wrapping it.
    aPlacement.aMarking = u"GBR OFFICIAL-SENSITIVE RELEASABLE TO FVEY"_ustr;
    aTarget.applyMarking(aPlacement);
    tools::Rectangle aRect = pFooter->GetLogicRect();
    // Without the fix, this was the original width and the marking wrapped off the slide.
    CPPUNIT_ASSERT_GREATER(aOrigRect.GetWidth(), aRect.GetWidth());
    CPPUNIT_ASSERT_LESS(nMaxWidth, aRect.GetWidth());
    CPPUNIT_ASSERT_EQUAL(aOrigRect.GetHeight(), aRect.GetHeight());
    CPPUNIT_ASSERT_EQUAL(aOrigRect.Bottom(), aRect.Bottom());
    CPPUNIT_ASSERT_LESSEQUAL(tools::Long(1), std::abs(aOrigRect.Center().X() - aRect.Center().X()));

    // A marking that can't fit the page width wraps, growing upwards and staying on the page.
    for (int i = 0; i < 3; ++i)
        aPlacement.aMarking += " " + aPlacement.aMarking;
    aTarget.applyMarking(aPlacement);
    aRect = pFooter->GetLogicRect();
    CPPUNIT_ASSERT_EQUAL(nMaxWidth, aRect.GetWidth());
    CPPUNIT_ASSERT_GREATER(aOrigRect.GetHeight(), aRect.GetHeight());
    CPPUNIT_ASSERT_EQUAL(aOrigRect.Bottom(), aRect.Bottom());
    CPPUNIT_ASSERT_EQUAL(tools::Long(pMaster->GetLeftBorder()), aRect.Left());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testSecurityLabelFooterShowsMarking)
{
    // A labelled presentation with two slides; only the second one shows the marking:
    createSdImpressDoc();
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    svx::seclabel::StanagLabel aLabel;
    aLabel.aPolicyId = u"urn:oid:1.2.826.0.1310.1.2.0"_ustr;
    aLabel.aClassification = u"SECRET"_ustr;
    aLabel.aCreationDateTime = u"2026-06-21T10:00:00Z"_ustr;
    aLabel.aMarking = u"SECRET//X"_ustr;
    svx::seclabel::storeLabelPart(
        uno::Reference<frame::XModel>(mxComponent, uno::UNO_QUERY), aLabel.toBindingXml(),
        svx::seclabel::buildItemProps(u"{B6E4D8A1-1A35-4F0E-9B7A-71F4C0F5E0D3}"_ustr,
                                      svx::seclabel::STANAG_BINDING_SCHEMA));
    dispatchCommand(mxComponent, u".uno:InsertPage"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2), pDoc->GetSdPageCount(PageKind::Standard));
    SdPage* pSecond = pDoc->GetSdPage(1, PageKind::Standard);
    sd::HeaderFooterSettings aSettings = pSecond->getHeaderFooterSettings();
    aSettings.mbFooterVisible = true;
    aSettings.maFooterText = u"SECRET//X"_ustr;
    pSecond->setHeaderFooterSettings(aSettings);

    // A visible footer with the marking shows it, a hidden or different footer does not:
    CPPUNIT_ASSERT(sd::seclabel::showsMarking(*pDoc, aSettings));
    CPPUNIT_ASSERT(!sd::seclabel::showsMarking(
        *pDoc, pDoc->GetSdPage(0, PageKind::Standard)->getHeaderFooterSettings()));
    aSettings.maFooterText = u"My footer"_ustr;
    CPPUNIT_ASSERT(!sd::seclabel::showsMarking(*pDoc, aSettings));

    // The marking is found from any slide, though the first one does not show it:
    CPPUNIT_ASSERT_EQUAL(u"SECRET//X"_ustr, sd::seclabel::findMarkingFooter(*pDoc));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testFooterWithoutLabelShowsNoMarking)
{
    // Without a security label, no footer shows a marking, whatever its text:
    createSdImpressDoc();
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    SdPage* pFirst = pDoc->GetSdPage(0, PageKind::Standard);
    sd::HeaderFooterSettings aSettings = pFirst->getHeaderFooterSettings();
    aSettings.mbFooterVisible = true;
    aSettings.maFooterText = u"SECRET//X"_ustr;
    pFirst->setHeaderFooterSettings(aSettings);
    CPPUNIT_ASSERT(!sd::seclabel::showsMarking(*pDoc, aSettings));
    CPPUNIT_ASSERT(sd::seclabel::findMarkingFooter(*pDoc).isEmpty());
}

namespace
{
/// The identifiers of every bullet the document holds, so a test can talk about the set rather
/// than about positions in it.
std::set<OUString> lcl_BulletIdentifiers(const std::vector<SvxDocumentBullet>& rBullets)
{
    std::set<OUString> aIdentifiers;
    for (const SvxDocumentBullet& rBullet : rBullets)
        aIdentifiers.insert(rBullet.GetIdentifier());
    return aIdentifiers;
}

/// Gives rObject a red square as its first-level bullet, so the document holds an image bullet.
/// Sets rBullet as the bullet character of the first level of the named presentation style.
void lcl_SetOutlineStyleBulletCharacter(const uno::Reference<lang::XComponent>& xComponent,
                                        const OUString& rStyleName, const OUString& rBullet)
{
    uno::Reference<style::XStyleFamiliesSupplier> xSupplier(xComponent, uno::UNO_QUERY_THROW);
    uno::Reference<style::XStyleFamilies> xFamilies(xSupplier->getStyleFamilies(),
                                                     uno::UNO_SET_THROW);
    uno::Reference<container::XNameAccess> xFamily(xFamilies->getStyleFamilyByName(u"Default"_ustr),
                                                   uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xStyle(xFamily->getByName(rStyleName),
                                               uno::UNO_QUERY_THROW);

    uno::Reference<container::XIndexReplace> xRules(
        xStyle->getPropertyValue(u"NumberingRules"_ustr), uno::UNO_QUERY_THROW);
    uno::Sequence<beans::PropertyValue> aLevel;
    xRules->getByIndex(0) >>= aLevel;
    for (beans::PropertyValue& rValue : asNonConstRange(aLevel))
    {
        if (rValue.Name == "BulletChar")
            rValue.Value <<= rBullet;
    }
    xRules->replaceByIndex(0, uno::Any(aLevel));
    xStyle->setPropertyValue(u"NumberingRules"_ustr, uno::Any(xRules));
    Scheduler::ProcessEventsToIdle();
}

SvxDocumentBullet lcl_SetImageBullet(SdrTextObj& rObject)
{
    Bitmap aBitmap(Size(8, 8), vcl::PixelFormat::N24_BPP);
    aBitmap.Erase(COL_RED);
    const Graphic aGraphic{ aBitmap };

    const SvxNumBulletItem* pItem
        = rObject.GetMergedItemSet().GetItemIfSet(EE_PARA_NUMBULLET, false);
    SvxNumRule aRule(
        pItem ? pItem->GetNumRule()
              : SvxNumRule(SvxNumRuleFlags::BULLET_REL_SIZE | SvxNumRuleFlags::BULLET_COLOR,
                           SVX_MAX_NUM, false));

    SvxNumberFormat aFormat(aRule.GetLevel(0));
    aFormat.SetNumberingType(SVX_NUM_BITMAP);
    const SvxBrushItem aBrush(aGraphic, GPOS_AREA, SID_ATTR_BRUSH);
    Size aSize(200, 200);
    sal_Int16 eOrient = css::text::VertOrientation::LINE_CENTER;
    aFormat.SetGraphicBrush(&aBrush, &aSize, &eOrient);
    aRule.SetLevel(0, aFormat);

    SfxItemSetFixed<EE_PARA_NUMBULLET, EE_PARA_NUMBULLET> aSet(
        rObject.getSdrModelFromSdrObject().GetItemPool());
    aSet.Put(SvxNumBulletItem(aRule, EE_PARA_NUMBULLET));
    rObject.SetMergedItemSet(aSet, false);

    SvxDocumentBullet aBullet;
    aBullet.aGraphic = aGraphic;
    aBullet.aGraphicSize = aSize;
    return aBullet;
}

/// Gives rStyle a character bullet and announces the change the way sd does.
void lcl_SetStyleSheetBulletCharacter(SfxStyleSheetBase& rStyle, sal_UCS4 cBullet)
{
    vcl::Font aFont;
    aFont.SetFamilyName(u"OpenSymbol"_ustr);
    SvxNumberFormat aFormat(SVX_NUM_CHAR_SPECIAL);
    aFormat.SetBulletFont(&aFont);
    aFormat.SetBulletChar(cBullet);

    SvxNumRule aRule(SvxNumRuleFlags::NONE, SVX_MAX_NUM, false);
    aRule.SetLevel(0, aFormat);
    rStyle.GetItemSet().Put(SvxNumBulletItem(std::move(aRule), EE_PARA_NUMBULLET));
    static_cast<SfxStyleSheet&>(rStyle).Broadcast(SfxHint(SfxHintId::DataChanged));
}

/// Whether rDocument offers cBullet as a character bullet.
bool lcl_OffersBulletCharacter(SdDrawDocument& rDocument, std::u16string_view aBullet)
{
    for (const SvxDocumentBullet& rBullet : rDocument.GetUsedBullets())
    {
        if (!rBullet.IsGraphic() && rBullet.aBulletCharacter == aBullet)
            return true;
    }
    return false;
}

/// The first text object that any master slide of rDocument holds, or nullptr when there is none.
SdrTextObj* lcl_MasterSlideTextObject(SdDrawDocument& rDocument)
{
    for (sal_uInt16 nPage = 0; nPage < rDocument.GetMasterPageCount(); ++nPage)
    {
        SdrPage* pPage = rDocument.GetMasterPage(nPage);
        for (size_t nObject = 0; pPage && nObject < pPage->GetObjCount(); ++nObject)
        {
            if (SdrTextObj* pObject = DynCastSdrTextObj(pPage->GetObj(nObject)))
                return pObject;
        }
    }
    return nullptr;
}
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentBulletsAreCollected)
{
    // The outline style of the slide layout carries a bullet that no slide of the presentation
    // uses. That style is where a master slide defines its bullets, so finding it here is what
    // makes a master slide's bullet offered alongside the ones a slide uses.
    createSdImpressDoc("document-bullets.odp");

    bool bLayoutBulletFound = false;
    const std::vector<SvxDocumentBullet> aBullets = getSdDocShell()->GetDoc()->GetUsedBullets();
    for (const SvxDocumentBullet& rBullet : aBullets)
    {
        if (!rBullet.IsGraphic() && rBullet.aBulletCharacter == u"\u2726"_ustr
            && rBullet.aFontName == u"OpenSymbol"_ustr)
            bLayoutBulletFound = true;
    }

    CPPUNIT_ASSERT(bLayoutBulletFound);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentBulletsFollowTheDocument)
{
    createSdImpressDoc("document-bullets.odp");
    SdDrawDocument* pDocument = getSdDocShell()->GetDoc();

    // Asking once lets the document hold on to what the walk found.
    const size_t nBefore = pDocument->GetUsedBullets().size();

    SdrTextObj* pMasterSlideObject = lcl_MasterSlideTextObject(*pDocument);
    CPPUNIT_ASSERT(pMasterSlideObject);
    lcl_SetImageBullet(*pMasterSlideObject);

    // A bullet that arrives after that is offered as well, so the list describes the presentation
    // as it stands rather than as it stood when a dropdown was first opened.
    CPPUNIT_ASSERT_EQUAL(nBefore + 1, pDocument->GetUsedBullets().size());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentImageBulletIsCollected)
{
    createSdImpressDoc("document-bullets.odp");
    SdDrawDocument* pDocument = getSdDocShell()->GetDoc();

    SdrTextObj* pMasterSlideObject = lcl_MasterSlideTextObject(*pDocument);
    CPPUNIT_ASSERT(pMasterSlideObject);
    const SvxDocumentBullet aExpected = lcl_SetImageBullet(*pMasterSlideObject);

    std::vector<SvxDocumentBullet> aImageBullets;
    for (const SvxDocumentBullet& rBullet : pDocument->GetUsedBullets())
    {
        if (rBullet.IsGraphic())
            aImageBullets.push_back(rBullet);
    }

    CPPUNIT_ASSERT_EQUAL(size_t(1), aImageBullets.size());
    CPPUNIT_ASSERT_EQUAL(aExpected.GetIdentifier(), aImageBullets[0].GetIdentifier());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentImageBulletSurvivesReload)
{
    createSdImpressDoc("document-bullets.odp");
    SdDrawDocument* pDocument = getSdDocShell()->GetDoc();

    SdrTextObj* pMasterSlideObject = lcl_MasterSlideTextObject(*pDocument);
    CPPUNIT_ASSERT(pMasterSlideObject);
    lcl_SetImageBullet(*pMasterSlideObject);

    saveAndReload(TestFilter::ODP);

    int nImages = 0;
    for (const SvxDocumentBullet& rBullet : getSdDocShell()->GetDoc()->GetUsedBullets())
    {
        if (rBullet.IsGraphic())
            ++nImages;
    }

    // An image bullet that Impress itself put on a shape comes back when the file is reopened.
    CPPUNIT_ASSERT_EQUAL(1, nImages);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentBulletOfTextUnderEditIsCollected)
{
    createSdImpressDoc("document-bullets.odp");
    SdDrawDocument* pDocument = getSdDocShell()->GetDoc();
    sd::ViewShell* pViewShell = getSdDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();

    SdrTextObj* pShape = DynCastSdrTextObj(pViewShell->GetActualPage()->GetObj(0));
    CPPUNIT_ASSERT(pShape);
    pView->MarkObj(pShape, pView->GetSdrPageView());
    pView->SdrBeginTextEdit(pShape);
    CPPUNIT_ASSERT(pView->IsTextEdit());

    // Give the paragraph under edit an image bullet, the way applying one from a dialog does.
    Bitmap aBitmap(Size(8, 8), vcl::PixelFormat::N24_BPP);
    aBitmap.Erase(COL_GREEN);
    const Graphic aGraphic{ aBitmap };

    SdrOutliner* pOutliner = pView->GetTextEditOutliner();
    CPPUNIT_ASSERT(pOutliner);
    SfxItemSet aParagraph(pOutliner->GetParaAttribs(0));
    SvxNumRule aRule(SvxNumRuleFlags::BULLET_REL_SIZE | SvxNumRuleFlags::BULLET_COLOR, SVX_MAX_NUM,
                     false);
    SvxNumberFormat aFormat(aRule.GetLevel(0));
    aFormat.SetNumberingType(SVX_NUM_BITMAP);
    const SvxBrushItem aBrush(aGraphic, GPOS_AREA, SID_ATTR_BRUSH);
    Size aSize(200, 200);
    sal_Int16 eOrient = css::text::VertOrientation::LINE_CENTER;
    aFormat.SetGraphicBrush(&aBrush, &aSize, &eOrient);
    aRule.SetLevel(0, aFormat);
    aParagraph.Put(SvxNumBulletItem(aRule, EE_PARA_NUMBULLET));
    pOutliner->SetParaAttribs(0, aParagraph);

    SvxDocumentBullet aExpected;
    aExpected.aGraphic = aGraphic;

    // The shape still carries the text it held before the edit began, so without the outliner
    // the bullet just applied is nowhere to be found.
    std::set<OUString> aWithoutEdit = lcl_BulletIdentifiers(pDocument->GetUsedBullets());
    CPPUNIT_ASSERT(!aWithoutEdit.count(aExpected.GetIdentifier()));

    std::set<OUString> aWithEdit = lcl_BulletIdentifiers(pDocument->GetUsedBullets(pOutliner));
    CPPUNIT_ASSERT(aWithEdit.count(aExpected.GetIdentifier()));

    pView->SdrEndTextEdit();
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentBulletIsOfferedOnceWhenUsedTwice)
{
    createSdImpressDoc("document-bullets.odp");
    SdDrawDocument* pDocument = getSdDocShell()->GetDoc();

    auto nTimesOffered = [pDocument]() {
        int nFound = 0;
        for (const SvxDocumentBullet& rBullet : pDocument->GetUsedBullets())
        {
            if (!rBullet.IsGraphic() && rBullet.aBulletCharacter == u"\u2726"_ustr)
                ++nFound;
        }
        return nFound;
    };
    CPPUNIT_ASSERT_EQUAL(1, nTimesOffered());

    // The slide layout already carries this character. Putting it on a shape as well gives the
    // presentation two places that use it.
    sd::ViewShell* pViewShell = getSdDocShell()->GetViewShell();
    SdrObject* pShape = pViewShell->GetActualPage()->GetObj(0);
    CPPUNIT_ASSERT(pShape);
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pShape, pView->GetSdrPageView());
    Scheduler::ProcessEventsToIdle();
    dispatchCommand(
        mxComponent, u".uno:SetBullet"_ustr,
        comphelper::InitPropertySequence({ { u"BulletChar"_ustr, uno::Any(u"\u2726"_ustr) },
                                           { u"BulletFont"_ustr, uno::Any(u"OpenSymbol"_ustr) } }));
    Scheduler::ProcessEventsToIdle();

    // A bullet the presentation uses in two places is still one entry to pick from.
    CPPUNIT_ASSERT_EQUAL(1, nTimesOffered());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentCharacterBulletSurvivesReload)
{
    createSdImpressDoc("document-bullets.odp");

    saveAndReload(TestFilter::ODP);

    bool bFound = false;
    for (const SvxDocumentBullet& rBullet : getSdDocShell()->GetDoc()->GetUsedBullets())
    {
        if (!rBullet.IsGraphic() && rBullet.aBulletCharacter == u"\u2726"_ustr)
            bFound = true;
    }

    // The character a slide layout carries comes back when the file is reopened.
    CPPUNIT_ASSERT(bFound);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentBulletOfATableCellIsCollected)
{
    createSdImpressDoc();
    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);

    uno::Sequence<beans::PropertyValue> aArgs(comphelper::InitPropertySequence(
        { { u"Rows"_ustr, uno::Any(sal_Int32(2)) }, { u"Columns"_ustr, uno::Any(sal_Int32(2)) } }));
    dispatchCommand(mxComponent, u".uno:InsertTable"_ustr, aArgs);
    Scheduler::ProcessEventsToIdle();

    sd::ViewShell* pViewShell = getSdDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    SdrObject* pTableObject = nullptr;
    for (size_t nObject = 0; nObject < pActualPage->GetObjCount(); ++nObject)
    {
        if (dynamic_cast<sdr::table::SdrTableObj*>(pActualPage->GetObj(nObject)))
            pTableObject = pActualPage->GetObj(nObject);
    }
    CPPUNIT_ASSERT(pTableObject);

    // A table keeps one text per cell, and a bullet of a cell other than the first is reached
    // only by walking all of them.
    SdrTextObj* pAsText = DynCastSdrTextObj(pTableObject);
    CPPUNIT_ASSERT(pAsText);
    CPPUNIT_ASSERT(pAsText->getTextCount() > 1);

    const SvxDocumentBullet aExpected = lcl_SetImageBullet(*pAsText);

    bool bFound = false;
    for (const SvxDocumentBullet& rBullet : getSdDocShell()->GetDoc()->GetUsedBullets())
    {
        if (rBullet.GetIdentifier() == aExpected.GetIdentifier())
            bFound = true;
    }
    CPPUNIT_ASSERT(bFound);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDefaultLibraryCharacterIsNotOfferedAgain)
{
    // The bullet dropdown leaves out a character the fixed library already offers, so the same
    // bullet is not on the screen twice. An image is never in that library.
    SvxDocumentBullet aFromLibrary;
    aFromLibrary.aBulletCharacter = u"\u25CF"_ustr;
    aFromLibrary.aFontName = u"OpenSymbol"_ustr;
    CPPUNIT_ASSERT(aFromLibrary.IsInDefaultLibrary());

    SvxDocumentBullet aOfItsOwn;
    aOfItsOwn.aBulletCharacter = u"\u2726"_ustr;
    aOfItsOwn.aFontName = u"OpenSymbol"_ustr;
    CPPUNIT_ASSERT(!aOfItsOwn.IsInDefaultLibrary());

    SvxDocumentBullet aImage;
    aImage.aGraphic = Graphic(Bitmap(Size(8, 8), vcl::PixelFormat::N24_BPP));
    CPPUNIT_ASSERT(aImage.IsGraphic());
    CPPUNIT_ASSERT(!aImage.IsInDefaultLibrary());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentBulletsAreWalkedOnceUntilAChange)
{
    createSdImpressDoc("document-bullets.odp");
    SdDrawDocument* pDocument = getSdDocShell()->GetDoc();

    pDocument->GetUsedBullets();
    const sal_uInt32 nAfterFirst = pDocument->GetUsedBulletWalkCount();
    CPPUNIT_ASSERT(nAfterFirst > 0);

    // Asking again while nothing has changed is answered from what the document already holds,
    // which is what keeps the bullet dropdown from walking a large presentation over and over.
    pDocument->GetUsedBullets();
    pDocument->GetUsedBullets();
    CPPUNIT_ASSERT_EQUAL(nAfterFirst, pDocument->GetUsedBulletWalkCount());

    SdrTextObj* pMasterSlideObject = lcl_MasterSlideTextObject(*pDocument);
    CPPUNIT_ASSERT(pMasterSlideObject);
    lcl_SetImageBullet(*pMasterSlideObject);

    pDocument->GetUsedBullets();
    CPPUNIT_ASSERT_EQUAL(nAfterFirst + 1, pDocument->GetUsedBulletWalkCount());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentBulletsSurviveASave)
{
    createSdImpressDoc("document-bullets.odp");
    SdDrawDocument* pDocument = getSdDocShell()->GetDoc();

    pDocument->GetUsedBullets();
    const sal_uInt32 nAfterFirst = pDocument->GetUsedBulletWalkCount();
    CPPUNIT_ASSERT(nAfterFirst > 0);

    save(TestFilter::ODP);

    // Saving does not change which bullets the presentation holds, so the list is kept.
    pDocument->GetUsedBullets();
    CPPUNIT_ASSERT_EQUAL(nAfterFirst, pDocument->GetUsedBulletWalkCount());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentBulletSurvivesTheStatusString)
{
    // A character bullet reaches the bullet dropdown as one string holding the character and then
    // the font name, and both ends read it the same way.
    SvxDocumentBullet aPlain;
    aPlain.aBulletCharacter = u"\u2726"_ustr;
    aPlain.aFontName = u"OpenSymbol"_ustr;
    const SvxDocumentBullet aPlainBack
        = SvxDocumentBullet::FromStatusString(aPlain.ToStatusString());
    CPPUNIT_ASSERT_EQUAL(aPlain.aBulletCharacter, aPlainBack.aBulletCharacter);
    CPPUNIT_ASSERT_EQUAL(aPlain.aFontName, aPlainBack.aFontName);

    // A character of a symbol font sits in the private use area and travels whole.
    SvxDocumentBullet aSymbol;
    aSymbol.aBulletCharacter = u"\uF04A"_ustr;
    aSymbol.aFontName = u"Wingdings"_ustr;
    const SvxDocumentBullet aSymbolBack
        = SvxDocumentBullet::FromStatusString(aSymbol.ToStatusString());
    CPPUNIT_ASSERT_EQUAL(aSymbol.aBulletCharacter, aSymbolBack.aBulletCharacter);
    CPPUNIT_ASSERT_EQUAL(aSymbol.aFontName, aSymbolBack.aFontName);

    // A character outside the Basic Multilingual Plane takes two units of the string, and the
    // font name starts after the whole character rather than after the first unit.
    SvxDocumentBullet aAstral;
    aAstral.aBulletCharacter = u"\U0001F600"_ustr;
    aAstral.aFontName = u"OpenSymbol"_ustr;
    const SvxDocumentBullet aAstralBack
        = SvxDocumentBullet::FromStatusString(aAstral.ToStatusString());
    CPPUNIT_ASSERT_EQUAL(aAstral.aBulletCharacter, aAstralBack.aBulletCharacter);
    CPPUNIT_ASSERT_EQUAL(aAstral.aFontName, aAstralBack.aFontName);

    // A font name of its own is not required.
    SvxDocumentBullet aNoFont;
    aNoFont.aBulletCharacter = u"\u2726"_ustr;
    const SvxDocumentBullet aNoFontBack
        = SvxDocumentBullet::FromStatusString(aNoFont.ToStatusString());
    CPPUNIT_ASSERT_EQUAL(aNoFont.aBulletCharacter, aNoFontBack.aBulletCharacter);
    CPPUNIT_ASSERT(aNoFontBack.aFontName.isEmpty());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentBulletFollowsAStyleSheetChange)
{
    createSdImpressDoc("document-bullets.odp");
    SdDrawDocument* pDocument = getSdDocShell()->GetDoc();
    pDocument->GetUsedBullets();

    // A master slide keeps its bullets on an outline style, so a bullet set there is one the
    // presentation offers.
    lcl_SetOutlineStyleBulletCharacter(mxComponent, u"outline1"_ustr, u"\u2756"_ustr);

    CPPUNIT_ASSERT_EQUAL(true, lcl_OffersBulletCharacter(*pDocument, u"\u2756"));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentStyleBulletsAreWalkedOnceUntilAStyleChanges)
{
    createSdImpressDoc("document-bullets.odp");
    SdDrawDocument* pDocument = getSdDocShell()->GetDoc();

    pDocument->GetUsedBullets();
    const sal_uInt32 nAfterFirst = pDocument->GetStyleSheetBulletWalkCount();
    CPPUNIT_ASSERT(nAfterFirst > 0);

    // While no style sheet has changed the document answers from what it holds, so the toolbar
    // can ask on every update.
    pDocument->GetUsedBullets();
    pDocument->GetUsedBullets();
    CPPUNIT_ASSERT_EQUAL(nAfterFirst, pDocument->GetStyleSheetBulletWalkCount());

    lcl_SetOutlineStyleBulletCharacter(mxComponent, u"outline1"_ustr, u"\u2756"_ustr);

    // A style sheet change is heard, so the next caller gets a new walk.
    pDocument->GetUsedBullets();
    CPPUNIT_ASSERT_EQUAL(nAfterFirst + 1, pDocument->GetStyleSheetBulletWalkCount());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentBulletFollowsAStyleNoShapeFollows)
{
    createSdImpressDoc("document-bullets.odp");
    SdDrawDocument* pDocument = getSdDocShell()->GetDoc();

    SdStyleSheetPool* pStyleSheetPool = pDocument->GetSdStyleSheetPool();
    CPPUNIT_ASSERT(pStyleSheetPool);
    SfxStyleSheetBase& rStyle = pStyleSheetPool->Make(u"bullet holder"_ustr, SfxStyleFamily::Para);

    pDocument->GetUsedBullets();

    // A style sheet carries its bullet whether or not a shape follows it. The style sheet
    // announces the change itself, which is what the presentation style dialog relies on.
    lcl_SetStyleSheetBulletCharacter(rStyle, 0x2767);

    CPPUNIT_ASSERT_EQUAL(true, lcl_OffersBulletCharacter(*pDocument, u"\u2767"));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentBulletFollowsAStyleMadeAfterTheFirstWalk)
{
    createSdImpressDoc("document-bullets.odp");
    SdDrawDocument* pDocument = getSdDocShell()->GetDoc();

    pDocument->GetUsedBullets();

    SdStyleSheetPool* pStyleSheetPool = pDocument->GetSdStyleSheetPool();
    CPPUNIT_ASSERT(pStyleSheetPool);
    SfxStyleSheetBase& rStyle = pStyleSheetPool->Make(u"bullet holder"_ustr, SfxStyleFamily::Para);

    // A style sheet made after the presentation was read for its bullets carries its own, so the
    // presentation offers them from the moment the sheet is given them.
    lcl_SetStyleSheetBulletCharacter(rStyle, 0x2767);

    CPPUNIT_ASSERT_EQUAL(true, lcl_OffersBulletCharacter(*pDocument, u"\u2767"));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentBulletLeavesOutABlankCharacter)
{
    createSdImpressDoc("document-bullets.odp");
    SdDrawDocument* pDocument = getSdDocShell()->GetDoc();

    SdStyleSheetPool* pStyleSheetPool = pDocument->GetSdStyleSheetPool();
    CPPUNIT_ASSERT(pStyleSheetPool);
    SfxStyleSheetBase& rStyle = pStyleSheetPool->Make(u"blank bullet"_ustr, SfxStyleFamily::Para);

    // A space in front of a paragraph is a bullet the reader cannot see, so the presentation
    // offers the characters that draw a mark and leaves the blank one out.
    lcl_SetStyleSheetBulletCharacter(rStyle, u' ');

    CPPUNIT_ASSERT_EQUAL(false, lcl_OffersBulletCharacter(*pDocument, u" "));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDocumentStyleBulletsSurviveASlideChange)
{
    createSdImpressDoc("document-bullets.odp");
    SdDrawDocument* pDocument = getSdDocShell()->GetDoc();

    pDocument->GetUsedBullets();
    const sal_uInt32 nStyleWalks = pDocument->GetStyleSheetBulletWalkCount();
    const sal_uInt32 nPageWalks = pDocument->GetUsedBulletWalkCount();
    CPPUNIT_ASSERT(nStyleWalks > 0);

    SdrTextObj* pMasterSlideObject = lcl_MasterSlideTextObject(*pDocument);
    CPPUNIT_ASSERT(pMasterSlideObject);
    lcl_SetImageBullet(*pMasterSlideObject);

    // A shape carries its bullets itself, so changing one leaves the style sheets as they were
    // and the walk over them is not repeated.
    pDocument->GetUsedBullets();
    CPPUNIT_ASSERT_EQUAL(nStyleWalks, pDocument->GetStyleSheetBulletWalkCount());
    CPPUNIT_ASSERT_EQUAL(nPageWalks + 1, pDocument->GetUsedBulletWalkCount());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testSetBulletToDocumentCharacter)
{
    createSdImpressDoc("document-bullets.odp");
    sd::ViewShell* pViewShell = getSdDocShell()->GetViewShell();
    SdrObject* pShape = pViewShell->GetActualPage()->GetObj(0);
    CPPUNIT_ASSERT(pShape);
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pShape, pView->GetSdrPageView());
    Scheduler::ProcessEventsToIdle();

    // Picking a character bullet out of the document's own bullets sends the character and its
    // font rather than a position in the fixed bullet library.
    dispatchCommand(
        mxComponent, u".uno:SetBullet"_ustr,
        comphelper::InitPropertySequence({ { u"BulletChar"_ustr, uno::Any(u"\u2726"_ustr) },
                                           { u"BulletFont"_ustr, uno::Any(u"OpenSymbol"_ustr) } }));
    Scheduler::ProcessEventsToIdle();

    const SdrTextObj* pTextObject = DynCastSdrTextObj(pShape);
    CPPUNIT_ASSERT(pTextObject);
    const SvxNumBulletItem* pNumbering
        = pTextObject->GetOutlinerParaObject()->GetTextObject().GetParaAttribs(0).GetItemIfSet(
            EE_PARA_NUMBULLET, false);
    CPPUNIT_ASSERT(pNumbering);
    const SvxNumberFormat& rFormat = pNumbering->GetNumRule().GetLevel(0);
    CPPUNIT_ASSERT_EQUAL(SVX_NUM_CHAR_SPECIAL, rFormat.GetNumberingType());
    CPPUNIT_ASSERT_EQUAL(sal_UCS4(0x2726), rFormat.GetBulletChar());

    // The bullet is drawn in the font it was picked under.
    CPPUNIT_ASSERT(rFormat.GetBulletFont());
    CPPUNIT_ASSERT_EQUAL(u"OpenSymbol"_ustr, rFormat.GetBulletFont()->GetFamilyName());

    // U+2726 stands on its own, so the bullet keeps the encoding of the font it names rather than
    // the symbol encoding, which OpenSymbol is not written with.
    CPPUNIT_ASSERT_EQUAL(RTL_TEXTENCODING_DONTKNOW, rFormat.GetBulletFont()->GetCharSet());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testSetBulletToCharacterAboveTheBasicPlane)
{
    createSdImpressDoc("document-bullets.odp");
    sd::ViewShell* pViewShell = getSdDocShell()->GetViewShell();
    SdrObject* pShape = pViewShell->GetActualPage()->GetObj(0);
    CPPUNIT_ASSERT(pShape);
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pShape, pView->GetSdrPageView());
    Scheduler::ProcessEventsToIdle();

    // U+1F600 takes two units of a string, so a bullet that keeps only the first unit keeps half
    // of a surrogate pair and names a character that does not exist.
    dispatchCommand(
        mxComponent, u".uno:SetBullet"_ustr,
        comphelper::InitPropertySequence({ { u"BulletChar"_ustr, uno::Any(u"\U0001F600"_ustr) },
                                           { u"BulletFont"_ustr, uno::Any(u"OpenSymbol"_ustr) } }));
    Scheduler::ProcessEventsToIdle();

    const SdrTextObj* pTextObject = DynCastSdrTextObj(pShape);
    CPPUNIT_ASSERT(pTextObject);
    const SvxNumBulletItem* pNumbering
        = pTextObject->GetOutlinerParaObject()->GetTextObject().GetParaAttribs(0).GetItemIfSet(
            EE_PARA_NUMBULLET, false);
    CPPUNIT_ASSERT(pNumbering);
    const SvxNumberFormat& rFormat = pNumbering->GetNumRule().GetLevel(0);
    CPPUNIT_ASSERT_EQUAL(sal_UCS4(0x1F600), rFormat.GetBulletChar());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testSetBulletToOrdinaryFontCharacter)
{
    createSdImpressDoc("document-bullets.odp");
    sd::ViewShell* pViewShell = getSdDocShell()->GetViewShell();
    SdrObject* pShape = pViewShell->GetActualPage()->GetObj(0);
    CPPUNIT_ASSERT(pShape);
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pShape, pView->GetSdrPageView());
    Scheduler::ProcessEventsToIdle();

    // A presentation that came from OOXML can carry a bullet of an ordinary text font, where the
    // second level is often a small letter o in Courier New.
    dispatchCommand(mxComponent, u".uno:SetBullet"_ustr,
                    comphelper::InitPropertySequence(
                        { { u"BulletChar"_ustr, uno::Any(u"o"_ustr) },
                          { u"BulletFont"_ustr, uno::Any(u"Courier New"_ustr) } }));
    Scheduler::ProcessEventsToIdle();

    const SdrTextObj* pTextObject = DynCastSdrTextObj(pShape);
    CPPUNIT_ASSERT(pTextObject);
    const SvxNumBulletItem* pNumbering
        = pTextObject->GetOutlinerParaObject()->GetTextObject().GetParaAttribs(0).GetItemIfSet(
            EE_PARA_NUMBULLET, false);
    CPPUNIT_ASSERT(pNumbering);
    const SvxNumberFormat& rFormat = pNumbering->GetNumRule().GetLevel(0);
    CPPUNIT_ASSERT_EQUAL(sal_UCS4('o'), rFormat.GetBulletChar());
    CPPUNIT_ASSERT(rFormat.GetBulletFont());
    CPPUNIT_ASSERT_EQUAL(u"Courier New"_ustr, rFormat.GetBulletFont()->GetFamilyName());

    // The character stands on its own, so marking the font as symbol encoded would change which
    // font is matched and how the bullet is written out.
    CPPUNIT_ASSERT_EQUAL(RTL_TEXTENCODING_DONTKNOW, rFormat.GetBulletFont()->GetCharSet());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testSetBulletToSymbolFontCharacter)
{
    createSdImpressDoc("document-bullets.odp");
    sd::ViewShell* pViewShell = getSdDocShell()->GetViewShell();
    SdrObject* pShape = pViewShell->GetActualPage()->GetObj(0);
    CPPUNIT_ASSERT(pShape);
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pShape, pView->GetSdrPageView());
    Scheduler::ProcessEventsToIdle();

    // A presentation that came from OOXML carries bullets of a symbol font, whose characters sit
    // in the private use area and have a glyph in that font alone.
    dispatchCommand(
        mxComponent, u".uno:SetBullet"_ustr,
        comphelper::InitPropertySequence({ { u"BulletChar"_ustr, uno::Any(u"\uF04A"_ustr) },
                                           { u"BulletFont"_ustr, uno::Any(u"Wingdings"_ustr) } }));
    Scheduler::ProcessEventsToIdle();

    const SdrTextObj* pTextObject = DynCastSdrTextObj(pShape);
    CPPUNIT_ASSERT(pTextObject);
    const SvxNumBulletItem* pNumbering
        = pTextObject->GetOutlinerParaObject()->GetTextObject().GetParaAttribs(0).GetItemIfSet(
            EE_PARA_NUMBULLET, false);
    CPPUNIT_ASSERT(pNumbering);
    const SvxNumberFormat& rFormat = pNumbering->GetNumRule().GetLevel(0);
    CPPUNIT_ASSERT_EQUAL(sal_UCS4(0xF04A), rFormat.GetBulletChar());
    CPPUNIT_ASSERT(rFormat.GetBulletFont());
    CPPUNIT_ASSERT_EQUAL(u"Wingdings"_ustr, rFormat.GetBulletFont()->GetFamilyName());

    // The symbol encoding comes with it, so the character keeps the glyph the dropdown showed
    // instead of falling back to an empty box.
    CPPUNIT_ASSERT_EQUAL(RTL_TEXTENCODING_SYMBOL, rFormat.GetBulletFont()->GetCharSet());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testSetBulletToDocumentImage)
{
    createSdImpressDoc("document-bullets.odp");
    SdDrawDocument* pDocument = getSdDocShell()->GetDoc();

    // The image lives on the master slide only. A slide can still pick it, which is the point of
    // offering the document's own bullets.
    SdrTextObj* pMasterSlideObject = lcl_MasterSlideTextObject(*pDocument);
    CPPUNIT_ASSERT(pMasterSlideObject);
    const SvxDocumentBullet aOnMasterSlide = lcl_SetImageBullet(*pMasterSlideObject);

    sd::ViewShell* pViewShell = getSdDocShell()->GetViewShell();
    SdrObject* pShape = pViewShell->GetActualPage()->GetObj(0);
    CPPUNIT_ASSERT(pShape);
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pShape, pView->GetSdrPageView());
    Scheduler::ProcessEventsToIdle();

    // An image bullet travels by name, and the document looks the image up again by that name.
    dispatchCommand(mxComponent, u".uno:SetBullet"_ustr,
                    comphelper::InitPropertySequence(
                        { { u"BulletGraphic"_ustr, uno::Any(aOnMasterSlide.GetIdentifier()) } }));
    Scheduler::ProcessEventsToIdle();

    const SdrTextObj* pTextObject = DynCastSdrTextObj(pShape);
    CPPUNIT_ASSERT(pTextObject);
    const SvxNumBulletItem* pNumbering
        = pTextObject->GetOutlinerParaObject()->GetTextObject().GetParaAttribs(0).GetItemIfSet(
            EE_PARA_NUMBULLET, false);
    CPPUNIT_ASSERT(pNumbering);
    const SvxNumberFormat& rFormat = pNumbering->GetNumRule().GetLevel(0);
    CPPUNIT_ASSERT_EQUAL(SVX_NUM_BITMAP, rFormat.GetNumberingType());
    CPPUNIT_ASSERT(rFormat.GetBrush());
    CPPUNIT_ASSERT(rFormat.GetBrush()->GetGraphic());

    // The image is drawn at the size the bullet it came from records, rather than at the size of
    // the picture itself.
    CPPUNIT_ASSERT_EQUAL(aOnMasterSlide.GetGraphicSizeMM100(), rFormat.GetGraphicSize());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testRenameDeletedSlide)
{
    createSdImpressDoc();
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pImpressDocument->GetDoc();
    auto pViewShell
        = dynamic_cast<sd::DrawViewShell*>(pImpressDocument->GetDocShell()->GetViewShell());
    CPPUNIT_ASSERT(pViewShell);

    dispatchCommand(mxComponent, u".uno:InsertPage"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2), pDoc->GetSdPageCount(PageKind::Standard));
    const sal_uInt16 nPageId = pDoc->GetSdPage(1, PageKind::Standard)->getPageId();

    // The inserted slide is the current one, so it is the one deleted.
    dispatchCommand(mxComponent, u".uno:DeletePage"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(1), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT(pDoc->GetSdPage(0, PageKind::Standard)->getPageId() != nPageId);

    // A rename that arrives after its slide was deleted renames nothing.
    CPPUNIT_ASSERT(!pViewShell->RenameSlide(nPageId, u"Renamed"_ustr));
    CPPUNIT_ASSERT(pDoc->GetSdPage(0, PageKind::Standard)->GetRealName().isEmpty());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testConvertToEditableShape)
{
    // Given a selected rectangle with rounded corners and a wide line:
    createSdDrawDoc();
    auto* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    SdPage* pPage = pViewShell->GetActualPage();

    rtl::Reference<SdrRectObj> pRect
        = new SdrRectObj(pView->getSdrModelFromSdrView(), tools::Rectangle(1000, 1000, 9000, 5000));
    pRect->SetMergedItem(makeSdrEckenradiusItem(1000));
    pRect->SetMergedItem(XLineStyleItem(drawing::LineStyle_SOLID));
    pRect->SetMergedItem(XLineWidthItem(500));
    pPage->NbcInsertObject(pRect.get());
    pView->MarkObj(pRect.get(), pView->GetSdrPageView());

    // When it is converted to a polygon whose points can be edited:
    dispatchCommand(mxComponent, u".uno:ConvertToEditableShape"_ustr, {});

    // Then it is one path, and its line is still a line of the same width:
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), pPage->GetObjCount());
    auto* pPath = dynamic_cast<SdrPathObj*>(pPage->GetObj(0));
    CPPUNIT_ASSERT(pPath);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(500), pPath->GetMergedItem(XATTR_LINEWIDTH).GetValue());

    // And its four sides are straight lines while its corners are curves:
    const basegfx::B2DPolyPolygon& rPolyPolygon = pPath->GetPathPoly();
    CPPUNIT_ASSERT_EQUAL(sal_uInt32(1), rPolyPolygon.count());
    const basegfx::B2DPolygon aPolygon = rPolyPolygon.getB2DPolygon(0);
    CPPUNIT_ASSERT(aPolygon.isClosed());
    sal_uInt32 nLines = 0;
    sal_uInt32 nCurves = 0;
    for (sal_uInt32 nEdge = 0; nEdge < aPolygon.count(); ++nEdge)
    {
        const sal_uInt32 nNext = (nEdge + 1) % aPolygon.count();
        if (aPolygon.isNextControlPointUsed(nEdge) || aPolygon.isPrevControlPointUsed(nNext))
            ++nCurves;
        else
            ++nLines;
    }
    CPPUNIT_ASSERT_EQUAL(sal_uInt32(4), nLines);
    CPPUNIT_ASSERT(nCurves > 0);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testCurveWithLinesConvertsToOnlyCurves)
{
    // Given a selected path whose sides are lines and whose corners are curves:
    createSdDrawDoc();
    auto* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    SdPage* pPage = pViewShell->GetActualPage();

    rtl::Reference<SdrRectObj> pRect
        = new SdrRectObj(pView->getSdrModelFromSdrView(), tools::Rectangle(1000, 1000, 9000, 5000));
    pRect->SetMergedItem(makeSdrEckenradiusItem(1000));
    pPage->NbcInsertObject(pRect.get());
    pView->MarkObj(pRect.get(), pView->GetSdrPageView());
    dispatchCommand(mxComponent, u".uno:ConvertToEditableShape"_ustr, {});
    auto* pPath = dynamic_cast<SdrPathObj*>(pPage->GetObj(0));
    CPPUNIT_ASSERT(pPath);
    CPPUNIT_ASSERT(pPath->HasALineAmongItsEdges());

    // When it is changed to curves:
    dispatchCommand(mxComponent, u".uno:ChangeBezier"_ustr, {});

    // Then every edge of it is a curve:
    pPath = dynamic_cast<SdrPathObj*>(pPage->GetObj(0));
    CPPUNIT_ASSERT(pPath);
    CPPUNIT_ASSERT(!pPath->HasALineAmongItsEdges());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testConvertObjectsKeepsTheirIds)
{
    // Given a selected rectangle, and a group that holds another rectangle:
    createSdDrawDoc();
    auto* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    SdPage* pPage = pViewShell->GetActualPage();
    SdrModel& rModel = pView->getSdrModelFromSdrView();

    rtl::Reference<SdrRectObj> pRect
        = new SdrRectObj(rModel, tools::Rectangle(1000, 1000, 5000, 5000));
    pPage->NbcInsertObject(pRect.get());
    rtl::Reference<SdrRectObj> pMember
        = new SdrRectObj(rModel, tools::Rectangle(6000, 1000, 9000, 5000));
    rtl::Reference<SdrObjGroup> pGroup = new SdrObjGroup(rModel);
    pGroup->GetSubList()->NbcInsertObject(pMember.get());
    pPage->NbcInsertObject(pGroup.get());
    pView->MarkObj(pRect.get(), pView->GetSdrPageView());
    const sal_uInt64 nRectId = pRect->GetUniqueID();
    const sal_uInt64 nGroupId = pGroup->GetUniqueID();
    const sal_uInt64 nMemberId = pMember->GetUniqueID();

    // When both are converted to curves by their objects:
    pView->ConvertObjects({ pPage->GetObj(0), pPage->GetObj(1) }, true, false, false);

    // Then the rectangle is a path under its own id, and it is the object selected:
    auto* pPath = dynamic_cast<SdrPathObj*>(pPage->GetObj(0));
    CPPUNIT_ASSERT(pPath);
    CPPUNIT_ASSERT_EQUAL(nRectId, pPath->GetUniqueID());
    const SdrMarkList& rMarks = pView->GetMarkedObjectList();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rMarks.GetMarkCount());
    CPPUNIT_ASSERT_EQUAL(static_cast<SdrObject*>(pPath), rMarks.GetMark(0)->GetMarkedSdrObj());

    // And the group stays, and its member is a path under the member's id:
    CPPUNIT_ASSERT_EQUAL(static_cast<SdrObject*>(pGroup.get()), pPage->GetObj(1));
    CPPUNIT_ASSERT_EQUAL(nGroupId, pGroup->GetUniqueID());
    auto* pMemberPath = dynamic_cast<SdrPathObj*>(pGroup->GetSubList()->GetObj(0));
    CPPUNIT_ASSERT(pMemberPath);
    CPPUNIT_ASSERT_EQUAL(nMemberId, pMemberPath->GetUniqueID());

    // And one undo brings both rectangles back under their ids:
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(static_cast<SdrObject*>(pRect.get()), pPage->GetObj(0));
    CPPUNIT_ASSERT_EQUAL(nRectId, pPage->GetObj(0)->GetUniqueID());
    CPPUNIT_ASSERT_EQUAL(static_cast<SdrObject*>(pMember.get()), pGroup->GetSubList()->GetObj(0));

    // A conversion of the selected objects gives the new object an id of its own:
    pView->UnmarkAllObj();
    pView->MarkObj(pRect.get(), pView->GetSdrPageView());
    pView->ConvertMarkedToPathObj(false);
    CPPUNIT_ASSERT(dynamic_cast<SdrPathObj*>(pPage->GetObj(0)));
    CPPUNIT_ASSERT(nRectId != pPage->GetObj(0)->GetUniqueID());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTextBoxTakesALineColor)
{
    // a text box has no InteropGrabBag, and its line takes the new color all the same
    createSdImpressDoc();
    auto* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    SdPage* pPage = pViewShell->GetActualPage();
    rtl::Reference<SdrRectObj> pTextBox = new SdrRectObj(pView->getSdrModelFromSdrView(),
                                                         tools::Rectangle(1000, 1000, 9000, 4000),
                                                         SdrObjKind::Text);
    pPage->NbcInsertObject(pTextBox.get());
    pView->MarkObj(pTextBox.get(), pView->GetSdrPageView());

    SfxItemSet aSet(pView->getSdrModelFromSdrView().GetItemPool(),
                    svl::Items<XATTR_LINESTYLE, XATTR_LINECOLOR>);
    aSet.Put(XLineStyleItem(css::drawing::LineStyle_SOLID));
    aSet.Put(XLineColorItem(OUString(), COL_LIGHTRED));
    pView->SetAttributes(aSet);

    CPPUNIT_ASSERT_EQUAL(COL_LIGHTRED, pTextBox->GetMergedItem(XATTR_LINECOLOR).GetColorValue());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDeletedColumnOfSelectedCellsCanBeUndone)
{
    // a column deleted from selected cells leaves no text edit behind, so undo takes it back
    createSdImpressDoc();
    cpo::uno::Sequence<beans::PropertyValue> aArgs(
        comphelper::InitPropertySequence({ { u"Rows"_ustr, cpo::uno::Any(sal_Int32(3)) },
                                           { u"Columns"_ustr, cpo::uno::Any(sal_Int32(3)) } }));
    dispatchCommand(mxComponent, u".uno:InsertTable"_ustr, aArgs);

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    auto pTableObject
        = dynamic_cast<sdr::table::SdrTableObj*>(pViewShell->GetActualPage()->GetObj(2));
    CPPUNIT_ASSERT(pTableObject);
    SdrView* pView = pViewShell->GetView();
    auto pTableController
        = dynamic_cast<sdr::table::SvxTableController*>(pView->getSelectionController().get());
    CPPUNIT_ASSERT(pTableController);

    // the first column, as its select square selects it
    pTableController->setSelectedCells(sdr::table::CellPos(0, 0), sdr::table::CellPos(0, 2));
    dispatchCommand(mxComponent, u".uno:DeleteColumns"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), pTableObject->getColumnCount());
    CPPUNIT_ASSERT(!pView->IsTextEdit());

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), pTableObject->getColumnCount());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testDeletedRowKeepsTheTyping)
{
    // one typing in a cell is still typing after the row of that cell is deleted
    createSdImpressDoc();
    cpo::uno::Sequence<beans::PropertyValue> aArgs(
        comphelper::InitPropertySequence({ { u"Rows"_ustr, cpo::uno::Any(sal_Int32(3)) },
                                           { u"Columns"_ustr, cpo::uno::Any(sal_Int32(3)) } }));
    dispatchCommand(mxComponent, u".uno:InsertTable"_ustr, aArgs);

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    auto pTableObject
        = dynamic_cast<sdr::table::SdrTableObj*>(pViewShell->GetActualPage()->GetObj(2));
    CPPUNIT_ASSERT(pTableObject);
    SdrView* pView = pViewShell->GetView();
    pView->SdrBeginTextEdit(pTableObject);
    CPPUNIT_ASSERT(pView->IsTextEdit());

    dispatchCommand(mxComponent, u".uno:DeleteRows"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), pTableObject->getRowCount());
    CPPUNIT_ASSERT(pView->IsTextEdit());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testSceneEmptiedAtOnceComesBackAtItsSize)
{
    // a 3D scene emptied by one delete of all it holds is deleted with it, and undo brings it
    // back as big as it was
    createSdImpressDoc("vector-3d-scene.fodp");
    auto* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    SdPage* pPage = pViewShell->GetActualPage();

    E3dScene* pScene = DynCastE3dScene(pPage->GetObj(0));
    CPPUNIT_ASSERT(pScene);
    const tools::Rectangle aBefore = pScene->GetSnapRect();

    // the sphere and the scene inside, both at once
    pView->MarkObj(pScene, pView->GetSdrPageView());
    pView->EnterMarkedGroup();
    pView->MarkAllObj();
    CPPUNIT_ASSERT_EQUAL(size_t(2), pView->GetMarkedObjectList().GetMarkCount());
    pView->DeleteMarked();
    CPPUNIT_ASSERT_EQUAL(size_t(0), pPage->GetObjCount());

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(size_t(1), pPage->GetObjCount());
    CPPUNIT_ASSERT_EQUAL(aBefore, pPage->GetObj(0)->GetSnapRect());
}

namespace
{
/// Adds a text shape holding rText to the first slide, hidden on screen. rLocale is the language
/// of the text itself, set through the character property named rLocaleProperty.
uno::Reference<beans::XPropertySet>
lclAddHiddenTextShape(const uno::Reference<lang::XComponent>& xComponent, const OUString& rText,
                      const OUString& rLocaleProperty, const lang::Locale& rLocale)
{
    uno::Reference<drawing::XDrawPagesSupplier> xPages(xComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPage> xPage(xPages->getDrawPages()->getByIndex(0),
                                             uno::UNO_QUERY_THROW);
    uno::Reference<lang::XMultiServiceFactory> xFactory(xComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XShape> xShape(
        xFactory->createInstance(u"com.sun.star.drawing.TextShape"_ustr), uno::UNO_QUERY_THROW);
    xPage->add(xShape);
    xShape->setPosition(awt::Point(1000, 1000));
    xShape->setSize(awt::Size(10000, 2000));
    uno::Reference<text::XText> xText(xShape, uno::UNO_QUERY_THROW);
    xText->setString(rText);
    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();
    xCursor->gotoStart(false);
    xCursor->gotoEnd(true);
    uno::Reference<beans::XPropertySet>(xCursor, uno::UNO_QUERY_THROW)
        ->setPropertyValue(rLocaleProperty, uno::Any(rLocale));

    uno::Reference<beans::XPropertySet> xProperties(xShape, uno::UNO_QUERY_THROW);
    xProperties->setPropertyValue(u"Visible"_ustr, uno::Any(false));
    return xProperties;
}

/// Runs a spell check over the whole document and returns the text of every sentence it stops
/// at, one after the other.
OUString lclSpellCheckDocument(SdDrawDocument& rDocument)
{
    SdOutliner aOutliner(rDocument, OutlinerMode::TextObject);
    aOutliner.PrepareSpelling();
    aOutliner.StartSpelling();

    OUStringBuffer aStopped;
    for (int nSentence = 0; nSentence < 100; ++nSentence)
    {
        const svx::SpellPortions aPortions = aOutliner.GetNextSpellSentence();
        if (aPortions.empty())
            break;
        for (const svx::SpellPortion& rPortion : aPortions)
            aStopped.append(rPortion.sText);
        aStopped.append("\n");
    }
    aOutliner.EndSpelling();
    return aStopped.makeStringAndClear();
}
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testSpellCheckPassesByHiddenObjects)
{
    // The spell check does not stop at a misspelled word in a shape hidden on screen. Once the
    // shape is shown, the check stops at the word.
    uno::Reference<linguistic2::XLinguServiceManager2> xLinguServices
        = linguistic2::LinguServiceManager::create(comphelper::getProcessComponentContext());
    uno::Reference<linguistic2::XSpellChecker> xSpellChecker = xLinguServices->getSpellChecker();
    const lang::Locale aLocale(u"en"_ustr, u"US"_ustr, OUString());
    if (!xSpellChecker.is() || !xSpellChecker->hasLocale(aLocale))
        return;

    createSdImpressDoc();
    uno::Reference<beans::XPropertySet> xShape
        = lclAddHiddenTextShape(mxComponent, u"Aaa qwertzuiopx."_ustr, u"CharLocale"_ustr, aLocale);

    SdDrawDocument& rDocument = *getSdDocShell()->GetDoc();
    CPPUNIT_ASSERT(lclSpellCheckDocument(rDocument).indexOf("qwertzuiopx") < 0);
    CPPUNIT_ASSERT(!getSdDocShell()->GetViewShell()->GetView()->IsTextEdit());

    xShape->setPropertyValue(u"Visible"_ustr, uno::Any(true));
    CPPUNIT_ASSERT(lclSpellCheckDocument(rDocument).indexOf("qwertzuiopx") >= 0);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testEffects3DDockOnTheDesktop)
{
    // The Kit shows the 3D effects in a dialog
    if (comphelper::COKit::isActive())
        return;

    // on the desktop the 3D effects are a docking window, and the view reaches its controls
    createSdImpressDoc();
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    SfxViewFrame* pFrame = pImpressDocument->GetDocShell()->GetViewShell()->GetViewFrame();
    const sal_uInt16 nId = Svx3DChildWindow::GetChildWindowId();

    dispatchCommand(mxComponent, u".uno:Window3D"_ustr, {});
    SfxChildWindow* pChildWindow = pFrame->GetChildWindow(nId);
    CPPUNIT_ASSERT(pChildWindow);
    CPPUNIT_ASSERT(pChildWindow->GetWindow());
    CPPUNIT_ASSERT(!pChildWindow->GetController());
    CPPUNIT_ASSERT(Svx3DChildWindow::GetEffects(pChildWindow));

    dispatchCommand(mxComponent, u".uno:Window3D"_ustr, {});
    CPPUNIT_ASSERT(!pFrame->GetChildWindow(nId));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testMergeKeepsTheLineAndJoinsTheTexts)
{
    // two overlapping shapes with a fat line and a text each merge into their outline, which
    // keeps the line of the lower one and both texts
    createSdImpressDoc();
    auto* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    SdPage* pPage = pViewShell->GetActualPage();
    const auto aShape = [&](const tools::Rectangle& rWhere, const OUString& rText) {
        rtl::Reference<SdrRectObj> xShape = new SdrRectObj(pView->getSdrModelFromSdrView(), rWhere);
        xShape->SetMergedItem(XLineStyleItem(drawing::LineStyle_SOLID));
        xShape->SetMergedItem(XLineWidthItem(200));
        pPage->NbcInsertObject(xShape.get());
        xShape->SetText(rText);
        pView->MarkObj(xShape.get(), pView->GetSdrPageView());
    };
    const size_t nCountBefore = pPage->GetObjCount();
    aShape(tools::Rectangle(1000, 1000, 5000, 5000), u"lower"_ustr);
    aShape(tools::Rectangle(3000, 3000, 8000, 8000), u"upper"_ustr);

    dispatchCommand(mxComponent, u".uno:Merge"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(nCountBefore + 1, pPage->GetObjCount());
    SdrObject* pMerged = pPage->GetObj(pPage->GetObjCount() - 1);
    CPPUNIT_ASSERT_EQUAL(drawing::LineStyle_SOLID,
                         pMerged->GetMergedItem(XATTR_LINESTYLE).GetValue());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(200), pMerged->GetMergedItem(XATTR_LINEWIDTH).GetValue());
    // the outline is the shapes' own, not grown by the line
    const tools::Rectangle aBounds(pMerged->GetSnapRect());
    CPPUNIT_ASSERT_DOUBLES_EQUAL(1000.0, double(aBounds.Left()), 2.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(8000.0, double(aBounds.Right()), 2.0);
    const OutlinerParaObject* pText = pMerged->GetOutlinerParaObject();
    CPPUNIT_ASSERT(pText);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), pText->GetTextObject().GetParagraphCount());
    CPPUNIT_ASSERT_EQUAL(u"lower"_ustr, pText->GetTextObject().GetText(0));
    CPPUNIT_ASSERT_EQUAL(u"upper"_ustr, pText->GetTextObject().GetText(1));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testGrowFontSizeUndoInOneStep)
{
    // Given a text box with three portions of text, the middle one bold:
    createSdImpressDoc();
    auto* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    SdPage* pPage = pViewShell->GetActualPage();

    rtl::Reference<SdrRectObj> pRect = new SdrRectObj(pView->getSdrModelFromSdrView(),
                                                      tools::Rectangle(1000, 1000, 10000, 5000));
    pPage->NbcInsertObject(pRect.get());
    pView->MarkObj(pRect.get(), pView->GetSdrPageView());
    Scheduler::ProcessEventsToIdle();
    typeString(pXImpressDocument, u"one two three");
    CPPUNIT_ASSERT(pView->IsTextEdit());
    OutlinerView* pOlView = pView->GetTextEditOutlinerView();
    CPPUNIT_ASSERT(pOlView);
    pOlView->SetSelection(ESelection(0, 4, 0, 7));
    SfxItemSet aBold(pOlView->GetEditView().GetEmptyItemSet());
    aBold.Put(SvxWeightItem(WEIGHT_BOLD, EE_CHAR_WEIGHT));
    pOlView->SetAttribs(aBold);

    const std::vector<ESelection> aPortions
        = { ESelection(0, 0, 0, 4), ESelection(0, 4, 0, 7), ESelection(0, 7, 0, 13) };
    auto getFontHeights = [pView, &aPortions]() {
        OutlinerView* pCurrentOlView = pView->GetTextEditOutlinerView();
        CPPUNIT_ASSERT(pCurrentOlView);
        std::vector<sal_uInt32> aHeights;
        for (const ESelection& rPortion : aPortions)
        {
            pCurrentOlView->SetSelection(rPortion);
            aHeights.push_back(
                pCurrentOlView->GetEditView().GetAttribs().Get(EE_CHAR_FONTHEIGHT).GetHeight());
        }
        return aHeights;
    };
    const std::vector<sal_uInt32> aOriginalHeights = getFontHeights();

    // When the whole text is selected, its font size is increased, and the change is undone once:
    dispatchCommand(mxComponent, u".uno:SelectAll"_ustr, {});
    dispatchCommand(mxComponent, u".uno:Grow"_ustr, {});
    const std::vector<sal_uInt32> aGrownHeights = getFontHeights();
    for (size_t i = 0; i < aPortions.size(); ++i)
        CPPUNIT_ASSERT_GREATER(aOriginalHeights[i], aGrownHeights[i]);
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    // Then every portion has its original font size again. Without the accompanying fix in place,
    // this test would have failed with:
    // - Expected: 635
    // - Actual  : 705
    // i.e. the size change of each portion was a separate undo step.
    CPPUNIT_ASSERT(pView->IsTextEdit());
    const std::vector<sal_uInt32> aUndoneHeights = getFontHeights();
    for (size_t i = 0; i < aPortions.size(); ++i)
        CPPUNIT_ASSERT_EQUAL(aOriginalHeights[i], aUndoneHeights[i]);
}

namespace
{
// The pressed state the toolbar draws for one of the list buttons.
bool lcl_IsButtonPressed(SfxBindings& rBindings, sal_uInt16 nSlot)
{
    std::unique_ptr<SfxPoolItem> pState;
    rBindings.Invalidate(nSlot);
    rBindings.Update(nSlot);
    rBindings.QueryState(nSlot, pState);
    CPPUNIT_ASSERT(pState);
    return static_cast<SfxBoolItem*>(pState.get())->GetValue();
}
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testOutlineFormatPresetReachesTheText)
{
    // A preset picked from the outline format gallery is applied to the text being edited.
    createSdImpressDoc();
    auto pDoc = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pDoc->GetDocShell()->GetViewShell();
    pViewShell->GetActualPage()->SetAutoLayout(AUTOLAYOUT_TITLE_CONTENT, true);
    SdrView* pView = pViewShell->GetView();

    insertStringToObject(1, u"Item", /*bUseEscape*/ false);
    OutlinerView* pOlView = pView->GetTextEditOutlinerView();
    CPPUNIT_ASSERT(pOlView);

    // The seventh preset of the gallery numbers every level and puts the numbers of the levels
    // above a level in front of its own.
    dispatchCommand(mxComponent, u".uno:SetOutline"_ustr,
                    { comphelper::makePropertyValue(u"SetOutline"_ustr, sal_Int32(7)) });

    const SvxNumRule& rNumRule
        = pOlView->GetOutliner().GetParaAttribs(0).Get(EE_PARA_NUMBULLET).GetNumRule();
    CPPUNIT_ASSERT_EQUAL(sal_uInt8(1), rNumRule.GetLevel(0).GetIncludeUpperLevels());
    CPPUNIT_ASSERT(rNumRule.GetLevel(1).GetIncludeUpperLevels() > 1);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testOutlineButtonAppliesAndRemovesTheDefaultPreset)
{
    // The outline button names no preset, so it applies the default one, and a second press
    // takes the numbering away again.
    createSdImpressDoc();
    auto pDoc = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pDoc->GetDocShell()->GetViewShell();
    pViewShell->GetActualPage()->SetAutoLayout(AUTOLAYOUT_TITLE_CONTENT, true);
    SdrView* pView = pViewShell->GetView();

    insertStringToObject(1, u"Item", /*bUseEscape*/ false);
    OutlinerView* pOlView = pView->GetTextEditOutlinerView();
    CPPUNIT_ASSERT(pOlView);
    Outliner& rOutliner = pOlView->GetOutliner();

    // The outermost level of a presentation starts out drawing a bullet.
    CPPUNIT_ASSERT_EQUAL(SVX_NUM_CHAR_SPECIAL,
                         rOutliner.GetParaAttribs(0)
                             .Get(EE_PARA_NUMBULLET)
                             .GetNumRule()
                             .GetLevel(0)
                             .GetNumberingType());

    dispatchCommand(mxComponent, u".uno:SetOutline"_ustr, {});
    CPPUNIT_ASSERT(SVX_NUM_CHAR_SPECIAL
                   != rOutliner.GetParaAttribs(0)
                          .Get(EE_PARA_NUMBULLET)
                          .GetNumRule()
                          .GetLevel(0)
                          .GetNumberingType());

    dispatchCommand(mxComponent, u".uno:SetOutline"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(sal_Int16(-1), rOutliner.GetDepth(0));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testOutlineButtonStaysPressedWhileThePresetIsOn)
{
    // The outline button is pressed while the text carries an outline preset, in the same way
    // as the bullet and the number buttons beside it.
    createSdImpressDoc();
    auto pDoc = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pDoc->GetDocShell()->GetViewShell();
    pViewShell->GetActualPage()->SetAutoLayout(AUTOLAYOUT_TITLE_CONTENT, true);

    insertStringToObject(1, u"Item", /*bUseEscape*/ false);
    SfxBindings& rBindings = pViewShell->GetViewFrame()->GetBindings();

    // Plain bullet text carries no preset, so the button is not pressed.
    CPPUNIT_ASSERT(!lcl_IsButtonPressed(rBindings, FN_SVX_SET_OUTLINE));

    dispatchCommand(mxComponent, u".uno:SetOutline"_ustr,
                    { comphelper::makePropertyValue(u"SetOutline"_ustr, sal_Int32(7)) });

    CPPUNIT_ASSERT(lcl_IsButtonPressed(rBindings, FN_SVX_SET_OUTLINE));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTheOutlineAndNumberButtonsAreBothPressed)
{
    // The first preset draws a number on its upper levels and a bullet on its lowest one. The
    // number button reports the number the paragraph at the cursor carries, and the outline
    // button is pressed beside it, because the rule as a whole is an outline.
    createSdImpressDoc();
    auto pDoc = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pDoc->GetDocShell()->GetViewShell();
    pViewShell->GetActualPage()->SetAutoLayout(AUTOLAYOUT_TITLE_CONTENT, true);

    insertStringToObject(1, u"Item", /*bUseEscape*/ false);
    SfxBindings& rBindings = pViewShell->GetViewFrame()->GetBindings();

    dispatchCommand(mxComponent, u".uno:SetOutline"_ustr,
                    { comphelper::makePropertyValue(u"SetOutline"_ustr, sal_Int32(1)) });

    CPPUNIT_ASSERT(lcl_IsButtonPressed(rBindings, FN_SVX_SET_OUTLINE));
    CPPUNIT_ASSERT(lcl_IsButtonPressed(rBindings, FN_NUM_NUMBERING_ON));
    CPPUNIT_ASSERT(!lcl_IsButtonPressed(rBindings, FN_NUM_BULLET_ON));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTheOutlineButtonIsPressedForAMixedRuleWithNoPreset)
{
    // A rule that numbers one level and draws bullets on the rest is an outline, even when it
    // matches none of the presets, which is what a presentation from another program brings in.
    createSdImpressDoc();
    auto pDoc = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pDoc->GetDocShell()->GetViewShell();
    pViewShell->GetActualPage()->SetAutoLayout(AUTOLAYOUT_TITLE_CONTENT, true);

    uno::Reference<style::XStyleFamiliesSupplier> xSupplier(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<container::XNameAccess> xFamilies(xSupplier->getStyleFamilies());
    uno::Reference<container::XNameAccess> xDefault(xFamilies->getByName(u"Default"_ustr),
                                                    uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xOutline1(xDefault->getByName(u"outline1"_ustr),
                                                  uno::UNO_QUERY_THROW);
    uno::Reference<container::XIndexReplace> xRules(
        xOutline1->getPropertyValue(u"NumberingRules"_ustr), uno::UNO_QUERY_THROW);

    uno::Sequence<beans::PropertyValue> aLevel;
    xRules->getByIndex(0) >>= aLevel;
    comphelper::SequenceAsHashMap aMap(aLevel);
    aMap[u"NumberingType"_ustr] <<= sal_Int16(style::NumberingType::ARABIC);
    xRules->replaceByIndex(0, uno::Any(aMap.getAsConstPropertyValueList()));
    xOutline1->setPropertyValue(u"NumberingRules"_ustr, uno::Any(xRules));

    insertStringToObject(1, u"Item", /*bUseEscape*/ false);
    SfxBindings& rBindings = pViewShell->GetViewFrame()->GetBindings();

    CPPUNIT_ASSERT(lcl_IsButtonPressed(rBindings, FN_SVX_SET_OUTLINE));
    CPPUNIT_ASSERT(lcl_IsButtonPressed(rBindings, FN_NUM_NUMBERING_ON));
    CPPUNIT_ASSERT(!lcl_IsButtonPressed(rBindings, FN_NUM_BULLET_ON));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testOutlineComesOffFromALevelThatDrawsABullet)
{
    // The first preset draws a bullet on its lowest level. A second press takes the numbering
    // away from there too, not only from a level that shows a number.
    createSdImpressDoc();
    auto pDoc = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pDoc->GetDocShell()->GetViewShell();
    pViewShell->GetActualPage()->SetAutoLayout(AUTOLAYOUT_TITLE_CONTENT, true);
    SdrView* pView = pViewShell->GetView();

    insertStringToObject(1, u"Item", /*bUseEscape*/ false);
    dispatchCommand(mxComponent, u".uno:SetOutline"_ustr, {});

    OutlinerView* pOlView = pView->GetTextEditOutlinerView();
    CPPUNIT_ASSERT(pOlView);
    Outliner& rOutliner = pOlView->GetOutliner();

    // Walk in until the cursor sits on a level the preset draws a bullet on.
    const SvxNumRule& rRule = rOutliner.GetParaAttribs(0).Get(EE_PARA_NUMBULLET).GetNumRule();
    sal_Int16 nBulletLevel = -1;
    for (sal_uInt16 nLevel = 0; nLevel < rRule.GetLevelCount(); ++nLevel)
    {
        if (rRule.GetLevel(nLevel).GetNumberingType() == SVX_NUM_CHAR_SPECIAL)
        {
            nBulletLevel = nLevel;
            break;
        }
    }
    CPPUNIT_ASSERT_MESSAGE("the first preset should draw a bullet somewhere", nBulletLevel > 0);

    // A fresh paragraph, because Tab moves a paragraph in only from its start.
    typeKey(pDoc, KEY_RETURN);
    for (sal_Int16 nStep = 0; nStep < nBulletLevel; ++nStep)
        typeKey(pDoc, KEY_TAB);
    typeString(pDoc, u"Deep");
    CPPUNIT_ASSERT_EQUAL(nBulletLevel, rOutliner.GetDepth(1));

    dispatchCommand(mxComponent, u".uno:SetOutline"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(sal_Int16(-1), rOutliner.GetDepth(1));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testOutlineGoesBackOnAfterItWasTakenOff)
{
    // Taking the outline off leaves an outline rule behind, here the master's own, so the
    // press after that has to put the outline back on rather than take it away again.
    createSdImpressDoc();
    auto pDoc = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pDoc->GetDocShell()->GetViewShell();
    pViewShell->GetActualPage()->SetAutoLayout(AUTOLAYOUT_TITLE_CONTENT, true);
    SdrView* pView = pViewShell->GetView();

    // The outermost level of the master counts, and the levels below it draw bullets, which
    // makes the master's own rule an outline.
    uno::Reference<style::XStyleFamiliesSupplier> xSupplier(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<container::XNameAccess> xFamilies(xSupplier->getStyleFamilies());
    uno::Reference<container::XNameAccess> xDefault(xFamilies->getByName(u"Default"_ustr),
                                                    uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xOutline1(xDefault->getByName(u"outline1"_ustr),
                                                  uno::UNO_QUERY_THROW);
    uno::Reference<container::XIndexReplace> xRules(
        xOutline1->getPropertyValue(u"NumberingRules"_ustr), uno::UNO_QUERY_THROW);
    uno::Sequence<beans::PropertyValue> aLevel;
    xRules->getByIndex(0) >>= aLevel;
    comphelper::SequenceAsHashMap aMap(aLevel);
    aMap[u"NumberingType"_ustr] <<= sal_Int16(style::NumberingType::ARABIC);
    xRules->replaceByIndex(0, uno::Any(aMap.getAsConstPropertyValueList()));
    xOutline1->setPropertyValue(u"NumberingRules"_ustr, uno::Any(xRules));

    insertStringToObject(1, u"Item", /*bUseEscape*/ false);
    OutlinerView* pOlView = pView->GetTextEditOutlinerView();
    CPPUNIT_ASSERT(pOlView);
    Outliner& rOutliner = pOlView->GetOutliner();
    SfxBindings& rBindings = pViewShell->GetViewFrame()->GetBindings();

    // The text shows the master's outline from the start, so the button is pressed and the
    // first press is the one that takes the outline away.
    CPPUNIT_ASSERT(lcl_IsButtonPressed(rBindings, FN_SVX_SET_OUTLINE));

    dispatchCommand(mxComponent, u".uno:SetOutline"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(sal_Int16(-1), rOutliner.GetDepth(0));
    // The rule the paragraph falls back on is still an outline, and the button is not
    // pressed all the same.
    CPPUNIT_ASSERT(!lcl_IsButtonPressed(rBindings, FN_SVX_SET_OUTLINE));

    dispatchCommand(mxComponent, u".uno:SetOutline"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(sal_Int16(0), rOutliner.GetDepth(0));
    CPPUNIT_ASSERT(lcl_IsButtonPressed(rBindings, FN_SVX_SET_OUTLINE));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testThePresetIsStillKnownAfterAReload)
{
    // The gallery marks the preset the text carries, and the text of a presentation that was
    // saved and read back has to carry the same preset.
    createSdImpressDoc();
    auto pDoc = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pDoc->GetDocShell()->GetViewShell();
    pViewShell->GetActualPage()->SetAutoLayout(AUTOLAYOUT_TITLE_CONTENT, true);

    insertStringToObject(1, u"Item", /*bUseEscape*/ false);
    dispatchCommand(mxComponent, u".uno:SetOutline"_ustr,
                    { comphelper::makePropertyValue(u"SetOutline"_ustr, sal_Int32(7)) });
    typeKey(pDoc, KEY_ESCAPE);
    typeKey(pDoc, KEY_ESCAPE);

    // The index the gallery answers with is the position in it, counted from one.
    auto aPresetOfTheText = [this]() -> sal_uInt16 {
        auto pReloaded = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
        SdPage* pPage = pReloaded->GetDocShell()->GetViewShell()->GetActualPage();
        SdrTextObj* pTextObj = DynCastSdrTextObj(pPage->GetObj(1));
        CPPUNIT_ASSERT(pTextObj);
        CPPUNIT_ASSERT(pTextObj->GetOutlinerParaObject());
        SvxNumRule aRule(pTextObj->GetOutlinerParaObject()
                             ->GetTextObject()
                             .GetParaAttribs(0)
                             .Get(EE_PARA_NUMBULLET)
                             .GetNumRule());
        svx::sidebar::NBOTypeMgrBase* pOutline
            = svx::sidebar::NBOutlineTypeMgrFact::CreateInstance(svx::sidebar::NBOType::Outline);
        CPPUNIT_ASSERT(pOutline);
        return pOutline->GetNBOIndexForNumRule(aRule, 0);
    };

    CPPUNIT_ASSERT_EQUAL(sal_uInt16(7), aPresetOfTheText());
    saveAndReload(TestFilter::ODP);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(7), aPresetOfTheText());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testTheNumberButtonTakesTheListOffAnOutline)
{
    // The number button reports the paragraph at the cursor even where the rule is an outline,
    // so a press there takes the list off that paragraph, as it does on a plain numbered list.
    createSdImpressDoc();
    auto pDoc = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pDoc->GetDocShell()->GetViewShell();
    pViewShell->GetActualPage()->SetAutoLayout(AUTOLAYOUT_TITLE_CONTENT, true);
    SdrView* pView = pViewShell->GetView();

    insertStringToObject(1, u"Item", /*bUseEscape*/ false);
    OutlinerView* pOlView = pView->GetTextEditOutlinerView();
    CPPUNIT_ASSERT(pOlView);
    Outliner& rOutliner = pOlView->GetOutliner();
    SfxBindings& rBindings = pViewShell->GetViewFrame()->GetBindings();

    // The first preset numbers the upper levels and draws a bullet on the lowest one.
    dispatchCommand(mxComponent, u".uno:SetOutline"_ustr,
                    { comphelper::makePropertyValue(u"SetOutline"_ustr, sal_Int32(1)) });
    CPPUNIT_ASSERT(lcl_IsButtonPressed(rBindings, FN_SVX_SET_OUTLINE));
    CPPUNIT_ASSERT(lcl_IsButtonPressed(rBindings, FN_NUM_NUMBERING_ON));

    dispatchCommand(mxComponent, u".uno:DefaultNumbering"_ustr, {});

    // The paragraph carries no list any more, so neither button is pressed.
    CPPUNIT_ASSERT_EQUAL(sal_Int16(-1), rOutliner.GetDepth(0));
    CPPUNIT_ASSERT(!lcl_IsButtonPressed(rBindings, FN_NUM_NUMBERING_ON));
    CPPUNIT_ASSERT(!lcl_IsButtonPressed(rBindings, FN_SVX_SET_OUTLINE));
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testSublevelNumberReachesThePdf)
{
    // The number a reader sees on paper is the one the slide shows, sublevels and all.
    std::shared_ptr<vcl::pdf::PDFium> pPDFium = vcl::pdf::PDFiumLibrary::get();
    if (!pPDFium)
        return;

    createSdImpressDoc();
    auto pDoc = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pDoc->GetDocShell()->GetViewShell();
    pViewShell->GetActualPage()->SetAutoLayout(AUTOLAYOUT_TITLE_CONTENT, true);

    insertStringToObject(1, u"One", /*bUseEscape*/ false);
    // The seventh preset numbers every level and puts the levels above a level in front of it.
    dispatchCommand(mxComponent, u".uno:SetOutline"_ustr,
                    { comphelper::makePropertyValue(u"SetOutline"_ustr, sal_Int32(7)) });

    // A second item one level in, so the slide shows a number that carries its parent.
    typeKey(pDoc, KEY_RETURN);
    typeKey(pDoc, KEY_TAB);
    typeString(pDoc, u"Two");
    typeKey(pDoc, KEY_ESCAPE);
    typeKey(pDoc, KEY_ESCAPE);

    uno::Reference<frame::XStorable> xStorable(mxComponent, uno::UNO_QUERY_THROW);
    xStorable->storeToURL(maTempFile.GetURL(),
                          comphelper::InitPropertySequence(
                              { { u"FilterName"_ustr, uno::Any(u"impress_pdf_Export"_ustr) } }));

    std::unique_ptr<vcl::pdf::PDFiumDocument> pPdfDocument = parsePDFExport();
    CPPUNIT_ASSERT(pPdfDocument);
    CPPUNIT_ASSERT_EQUAL(1, pPdfDocument->getPageCount());
    std::unique_ptr<vcl::pdf::PDFiumPage> pPdfPage = pPdfDocument->openPage(/*nIndex=*/0);
    CPPUNIT_ASSERT(pPdfPage);
    std::unique_ptr<vcl::pdf::PDFiumTextPage> pPdfTextPage = pPdfPage->getTextPage();
    CPPUNIT_ASSERT(pPdfTextPage);

    OUString aAllText;
    for (int i = 0; i < pPdfPage->getObjectCount(); ++i)
        aAllText += pPdfPage->getObject(i)->getText(pPdfTextPage);

    CPPUNIT_ASSERT_MESSAGE(OUStringToOString(aAllText, RTL_TEXTENCODING_UTF8).getStr(),
                           aAllText.indexOf(u"1.1") >= 0);
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testLineDashStyleArgument)
{
    // Create a presentation, and select its title shape:
    createSdImpressDoc();
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();
    SdrObject* pTitle = pViewShell->GetActualPage()->GetObj(0);
    CPPUNIT_ASSERT(pTitle);
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pTitle, pView->GetSdrPageView());

    // When a macro sets its dash style, given as a DashStyle, and its dots:
    dispatchCommand(
        mxComponent, u".uno:LineDash"_ustr,
        { comphelper::makePropertyValue(u"LineDash.Style"_ustr, drawing::DashStyle_ROUND),
          comphelper::makePropertyValue(u"LineDash.Dots"_ustr, sal_Int16(2)) });

    // Then the shape has that style. Without the fix, the style argument was rejected, and the
    // shape got the default RECT:
    CPPUNIT_ASSERT_EQUAL(drawing::DashStyle_ROUND,
                         pTitle->GetMergedItem(XATTR_LINEDASH).GetDashValue().GetDashStyle());
}

CPPUNIT_TEST_FIXTURE(SdUiImpressTest, testFillHatchStyleArgument)
{
    // Create a presentation, and select its title shape:
    createSdImpressDoc();
    auto pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();
    SdrObject* pTitle = pViewShell->GetActualPage()->GetObj(0);
    CPPUNIT_ASSERT(pTitle);
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pTitle, pView->GetSdrPageView());

    // When a macro sets its hatch style, given as a HatchStyle, and its distance:
    dispatchCommand(
        mxComponent, u".uno:FillHatch"_ustr,
        { comphelper::makePropertyValue(u"FillHatch.Style"_ustr, drawing::HatchStyle_DOUBLE),
          comphelper::makePropertyValue(u"FillHatch.Distance"_ustr, sal_Int32(100)) });

    // Then the shape has that style. Without the fix, the style argument was rejected, and the
    // shape got the default SINGLE:
    CPPUNIT_ASSERT_EQUAL(drawing::HatchStyle_DOUBLE,
                         pTitle->GetMergedItem(XATTR_FILLHATCH).GetHatchValue().GetHatchStyle());
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
