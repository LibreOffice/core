/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <swmodeltestbase.hxx>

#include <COKit/COKit.hxx>
#include <comphelper/kit.hxx>
#include <comphelper/processfactory.hxx>
#include <osl/file.hxx>
#include <comphelper/propertyvalue.hxx>
#include <comphelper/scopeguard.hxx>
#include <vcl/scheduler.hxx>
#include <sfx2/bindings.hxx>
#include <sfx2/viewfrm.hxx>
#include <sfx2/dispatch.hxx>
#include <sfx2/kit/helper.hxx>
#include <test/kitcallback.hxx>
#include <comphelper/string.hxx>

#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/frame/XLayoutManager.hpp>
#include <com/sun/star/frame/XDispatchHelper.hpp>
#include <com/sun/star/frame/XDispatchProvider.hpp>
#include <com/sun/star/frame/XComponentLoader.hpp>
#include <com/sun/star/frame/XModel.hpp>
#include <com/sun/star/frame/XStorable2.hpp>
#include <com/sun/star/lang/XMultiServiceFactory.hpp>
#include <com/sun/star/lang/XServiceInfo.hpp>
#include <com/sun/star/packages/zip/ZipFileAccess.hpp>
#include <com/sun/star/view/XSelectionSupplier.hpp>
#include <com/sun/star/text/ControlCharacter.hpp>
#include <com/sun/star/text/TextContentAnchorType.hpp>
#include <com/sun/star/text/XParagraphCursor.hpp>
#include <com/sun/star/text/XTextDocument.hpp>
#include <com/sun/star/table/BorderLine2.hpp>
#include <com/sun/star/table/XCell.hpp>
#include <com/sun/star/table/XTableRows.hpp>
#include <com/sun/star/text/XTextTable.hpp>
#include <com/sun/star/util/XModifiable.hpp>
#include <editeng/borderline.hxx>
#include <editeng/boxitem.hxx>
#include <svx/fmshell.hxx>

#include <cmdid.h>
#include <unotxdoc.hxx>
#include <docsh.hxx>
#include <frmatr.hxx>
#include <wrtsh.hxx>
#include <swmodule.hxx>
#include <view.hxx>
#include <pview.hxx>
#include <textsh.hxx>
#include <IDocumentRedlineAccess.hxx>

using namespace css;
using namespace ::cpo;
using namespace ::cpo::uno;

/// Covers sw/source/uibase/uiview/ fixes.
class SwUibaseUiviewTest : public SwModelTestBase
{
public:
    SwUibaseUiviewTest()
        : SwModelTestBase(u"/sw/qa/uibase/uiview/data/"_ustr)
    {
    }
};

CPPUNIT_TEST_FIXTURE(SwUibaseUiviewTest, testUpdateAllObjectReplacements)
{
    // Make a temporary copy of the test document
    createTempCopy(u"updateall-objectreplacements.odt");

    /* BASIC code that exhibits the problem:

    desktop = CreateUnoService("com.sun.star.frame.Desktop")
    Dim props(0) as new com.sun.star.beans.PropertyValue
    props(0).Name = "Hidden"
    props(0).Value = true
    component = desktop.loadComponentFromURL("file://.../test.odt", "_default", 0, props)
    Wait 1000 ' workaround
    dispatcher = createUnoService("com.sun.star.frame.DispatchHelper")
    frame = component.CurrentController.Frame
    dispatcher.executeDispatch(frame, ".uno:UpdateAll", "", 0, Array())
    component.storeSelf(Array())
    component.dispose()
    */

    uno::Reference<lang::XMultiServiceFactory> xFactory(comphelper::getProcessServiceFactory());

    // Load the copy
    uno::Reference<cpo::uno::XInterface> xInterface
        = xFactory->createInstance(u"com.sun.star.frame.Desktop"_ustr);
    uno::Reference<frame::XComponentLoader> xComponentLoader(xInterface, uno::UNO_QUERY);
    cpo::uno::Sequence<beans::PropertyValue> aLoadArgs{ comphelper::makePropertyValue(u"Hidden"_ustr,
                                                                                 true) };
    mxComponent = xComponentLoader->loadComponentFromURL(maTempFile.GetURL(), u"_default"_ustr, 0,
                                                         aLoadArgs);

    // Perform the .uno:UpdateAll call and save
    xInterface = xFactory->createInstance(u"com.sun.star.frame.DispatchHelper"_ustr);
    uno::Reference<frame::XDispatchHelper> xDispatchHelper(xInterface, uno::UNO_QUERY);
    uno::Reference<frame::XModel> xModel(mxComponent, uno::UNO_QUERY);
    uno::Reference<frame::XDispatchProvider> xDispatchProvider(
        xModel->getCurrentController()->getFrame(), uno::UNO_QUERY);
    cpo::uno::Sequence<beans::PropertyValue> aNoArgs;
    xDispatchHelper->executeDispatch(xDispatchProvider, u".uno:UpdateAll"_ustr, OUString(), 0,
                                     aNoArgs);
    uno::Reference<frame::XStorable2> xStorable(mxComponent, uno::UNO_QUERY);
    xStorable->storeSelf(aNoArgs);

    // Check the contents of the updated copy and verify that ObjectReplacements are there
    uno::Reference<packages::zip::XZipFileAccess> xNameAccess
        = packages::zip::ZipFileAccess::createWithURL(comphelper::getComponentContext(xFactory),
                                                      maTempFile.GetURL());

    CPPUNIT_ASSERT(xNameAccess->hasByName(u"ObjectReplacements/Components"_ustr));
    CPPUNIT_ASSERT(xNameAccess->hasByName(u"ObjectReplacements/Components_1"_ustr));
}

CPPUNIT_TEST_FIXTURE(SwUibaseUiviewTest, testUpdateReplacementNosetting)
{
    // Load a copy of the document in hidden mode.
    OUString aSourceURL = createFileURL(u"update-replacement-nosetting.odt");
    CPPUNIT_ASSERT_EQUAL(osl::FileBase::E_None, osl::File::copy(aSourceURL, maTempFile.GetURL()));
    loadWithParams(maTempFile.GetURL(), { comphelper::makePropertyValue(u"Hidden"_ustr, true) });

    // Update "everything" (including object replacements) and save it.
    dispatchCommand(mxComponent, u".uno:UpdateAll"_ustr, {});
    uno::Reference<frame::XStorable2> xStorable(mxComponent, uno::UNO_QUERY);
    xStorable->storeSelf({});

    // Check the contents of the updated copy.
    uno::Reference<cpo::uno::XComponentContext> xContext = comphelper::getProcessComponentContext();
    uno::Reference<packages::zip::XZipFileAccess> xNameAccess
        = packages::zip::ZipFileAccess::createWithURL(xContext, maTempFile.GetURL());

    // Without the accompanying fix in place, this test would have failed, because the embedded
    // object replacement image was not generated.
    CPPUNIT_ASSERT(xNameAccess->hasByName(u"ObjectReplacements/Components"_ustr));
}

CPPUNIT_TEST_FIXTURE(SwUibaseUiviewTest, testKeepRatio)
{
    // Given a document with a custom KeepRatio:
    createSwDoc("keep-ratio.fodt");

    // Then make sure we read the custom value:
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    const SwViewOption* pViewOption = pWrtShell->GetViewOptions();
    comphelper::ScopeGuard g([pWrtShell, pViewOption] {
        SwViewOption aViewOption(*pViewOption);
        aViewOption.SetKeepRatio(false);
        SwModule::get()->ApplyUsrPref(aViewOption, &pWrtShell->GetView());
    });
    // Without the accompanying fix in place, this test would have failed, because KeepRatio was not
    // mapped to settings.xml
    CPPUNIT_ASSERT(pViewOption->IsKeepRatio());

    // Then export as well:
    save(TestFilter::ODT);
    xmlDocUniquePtr pXmlDoc = parseExport(u"settings.xml"_ustr);
    assertXPathContent(pXmlDoc, "//config:config-item[@config:name='KeepRatio']", u"true");
}

namespace
{
/// Interception implementation that disables .uno:Zoom on Image1, but not on Image2.
struct ImageInterceptor : public cppu::WeakImplHelper<frame::XDispatchProviderInterceptor>
{
    uno::Reference<view::XSelectionSupplier> m_xSelectionSupplier;
    uno::Reference<frame::XDispatchProvider> m_xMaster;
    uno::Reference<frame::XDispatchProvider> m_xSlave;
    int m_nEnabled = 0;
    int m_nDisabled = 0;

public:
    ImageInterceptor(const uno::Reference<lang::XComponent>& xComponent);

    // XDispatchProviderInterceptor
    uno::Reference<frame::XDispatchProvider> getMasterDispatchProvider() override;
    uno::Reference<frame::XDispatchProvider> getSlaveDispatchProvider() override;
    void setMasterDispatchProvider(
        const uno::Reference<frame::XDispatchProvider>& xNewSupplier) override;
    void
    setSlaveDispatchProvider(const uno::Reference<frame::XDispatchProvider>& xNewSupplier) override;

    // XDispatchProvider
    uno::Reference<frame::XDispatch> queryDispatch(const util::URL& rURL,
                                                            const OUString& rTargetFrameName,
                                                            sal_Int32 SearchFlags) override;
    cpo::uno::Sequence<uno::Reference<frame::XDispatch>>
    queryDispatches(const cpo::uno::Sequence<frame::DispatchDescriptor>& rRequests) override;
};
}

ImageInterceptor::ImageInterceptor(const uno::Reference<lang::XComponent>& xComponent)
{
    uno::Reference<frame::XModel2> xModel(xComponent, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xModel.is());
    m_xSelectionSupplier.set(xModel->getCurrentController(), uno::UNO_QUERY);
    CPPUNIT_ASSERT(m_xSelectionSupplier.is());
}

uno::Reference<frame::XDispatchProvider> ImageInterceptor::getMasterDispatchProvider()
{
    return m_xMaster;
}

uno::Reference<frame::XDispatchProvider> ImageInterceptor::getSlaveDispatchProvider()
{
    return m_xSlave;
}

void ImageInterceptor::setMasterDispatchProvider(
    const uno::Reference<frame::XDispatchProvider>& xNewSupplier)
{
    m_xMaster = xNewSupplier;
}

void ImageInterceptor::setSlaveDispatchProvider(
    const uno::Reference<frame::XDispatchProvider>& xNewSupplier)
{
    m_xSlave = xNewSupplier;
}

uno::Reference<frame::XDispatch> ImageInterceptor::queryDispatch(const util::URL& rURL,
                                                                 const OUString& rTargetFrameName,
                                                                 sal_Int32 nSearchFlags)
{
    // Disable the UNO command based on the currently selected image, i.e. this can't be cached when
    // a different image is selected. Originally this was .uno:SetBorderStyle, but let's pick a
    // command which is active when running cppunit tests:
    if (rURL.Complete == ".uno:Zoom")
    {
        uno::Reference<container::XNamed> xImage;
        m_xSelectionSupplier->getSelection() >>= xImage;
        if (xImage.is() && xImage->getName() == "Image1")
        {
            ++m_nDisabled;
            return {};
        }

        ++m_nEnabled;
    }

    return m_xSlave->queryDispatch(rURL, rTargetFrameName, nSearchFlags);
}

cpo::uno::Sequence<uno::Reference<frame::XDispatch>>
ImageInterceptor::queryDispatches(const cpo::uno::Sequence<frame::DispatchDescriptor>& /*rRequests*/)
{
    return {};
}

CPPUNIT_TEST_FIXTURE(SwUibaseUiviewTest, testSwitchBetweenImages)
{
    // Given a document with 2 images, and an interceptor catching an UNO command that specific to
    // the current selection:
    createSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    uno::Reference<lang::XMultiServiceFactory> xMSF(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XText> xText = xTextDocument->getText();
    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();
    for (int i = 0; i < 2; ++i)
    {
        uno::Reference<beans::XPropertySet> xTextGraphic(
            xMSF->createInstance(u"com.sun.star.text.TextGraphicObject"_ustr), uno::UNO_QUERY);
        xTextGraphic->setPropertyValue(u"AnchorType"_ustr,
                                       cpo::uno::Any(text::TextContentAnchorType_AS_CHARACTER));
        xTextGraphic->setPropertyValue(u"Size"_ustr, cpo::uno::Any(awt::Size(5000, 5000)));
        uno::Reference<text::XTextContent> xTextContent(xTextGraphic, uno::UNO_QUERY);
        xText->insertTextContent(xCursor, xTextContent, false);
    }
    pWrtShell->SttEndDoc(/*bStt=*/false);
    uno::Reference<frame::XModel> xModel(mxComponent, uno::UNO_QUERY);
    uno::Reference<frame::XDispatchProviderInterception> xRegistration(
        xModel->getCurrentController()->getFrame(), uno::UNO_QUERY);
    rtl::Reference pInterceptor(new ImageInterceptor(mxComponent));

    xRegistration->registerDispatchProviderInterceptor(pInterceptor);
    pInterceptor->m_nEnabled = 0;
    pInterceptor->m_nDisabled = 0;

    // When selecting the first image:
    selectShape(1);

    // Then make sure the UNO command is disabled:
    CPPUNIT_ASSERT_EQUAL(0, pInterceptor->m_nEnabled);
    CPPUNIT_ASSERT_GREATEREQUAL(1, pInterceptor->m_nDisabled);

    // Given a clean state:
    pInterceptor->m_nEnabled = 0;
    pInterceptor->m_nDisabled = 0;

    // When selecting the second image:
    selectShape(2);

    // Then make sure the UNO command is enabled:
    CPPUNIT_ASSERT_GREATEREQUAL(1, pInterceptor->m_nEnabled);
    CPPUNIT_ASSERT_EQUAL(0, pInterceptor->m_nDisabled);

    // Given a clean state:
    pInterceptor->m_nEnabled = 0;
    pInterceptor->m_nDisabled = 0;

    // When selecting the first image, again (this time not changing the selection type):
    selectShape(1);

    // Then make sure the UNO command is disabled:
    CPPUNIT_ASSERT_EQUAL(0, pInterceptor->m_nEnabled);
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected greater or equal than: 1
    // - Actual  : 0
    // i.e. selecting the first image didn't result in a disabled UNO command.
    CPPUNIT_ASSERT_GREATEREQUAL(1, pInterceptor->m_nDisabled);
}

CPPUNIT_TEST_FIXTURE(SwUibaseUiviewTest, testParentContextNames)
{
    // A 1x1 table with an image anchored in its cell, plus a second image
    // anchored in the paragraph below the table. COKit stays active for the
    // whole process: resetting it while the document is still open would
    // make the teardown broadcast contexts into a disposing view.
    comphelper::COKit::setActive(true);
    createSwDoc();
    uno::Reference<lang::XMultiServiceFactory> xMSF(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XText> xText = xTextDocument->getText();
    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();

    uno::Reference<text::XTextTable> xTable(
        xMSF->createInstance(u"com.sun.star.text.TextTable"_ustr), uno::UNO_QUERY);
    xTable->initialize(1, 1);
    xText->insertTextContent(xCursor, xTable, false);

    auto insertGraphic = [&xMSF](const uno::Reference<text::XText>& xTarget) {
        uno::Reference<beans::XPropertySet> xTextGraphic(
            xMSF->createInstance(u"com.sun.star.text.TextGraphicObject"_ustr), uno::UNO_QUERY);
        xTextGraphic->setPropertyValue(u"AnchorType"_ustr,
                                       cpo::uno::Any(text::TextContentAnchorType_AS_CHARACTER));
        xTextGraphic->setPropertyValue(u"Size"_ustr, cpo::uno::Any(awt::Size(5000, 5000)));
        uno::Reference<text::XTextContent> xTextContent(xTextGraphic, uno::UNO_QUERY);
        xTarget->insertTextContent(xTarget->createTextCursor(), xTextContent, false);
    };
    uno::Reference<text::XText> xCellText(xTable->getCellByName(u"A1"_ustr), uno::UNO_QUERY);
    insertGraphic(xCellText);
    insertGraphic(xText);

    SwView* pView = getSwDocShell()->GetView();

    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    uno::Reference<view::XSelectionSupplier> xSelectionSupplier(
        getSwTextDoc()->getCurrentController(), uno::UNO_QUERY);
    auto selectImage = [&](std::u16string_view rName) {
        xSelectionSupplier->select(cpo::uno::Any(getShapeByName(rName)));
        pView->StopShellTimer();
    };

    // The image inside the table reports the table as its enclosing
    // structure, and the table commands stay reachable.
    selectImage(u"Image1");
    std::vector<OUString> aParents = pView->GetParentContextNames();
    CPPUNIT_ASSERT_EQUAL(static_cast<std::size_t>(1), aParents.size());
    CPPUNIT_ASSERT_EQUAL(u"Table"_ustr, aParents[0]);
    std::unique_ptr<SfxPoolItem> pState;
    CPPUNIT_ASSERT(pView->GetViewFrame().GetBindings().QueryState(FN_TABLE_INSERT_ROW_BEFORE,
                                                                  pState)
                   != SfxItemState::DISABLED);

    // A border command from the table tab applies to the cell that holds the
    // image, not to the image frame. The frame shell would otherwise claim
    // the slot, since it sits above the table shell.
    {
        editeng::SvxBorderLine aLine(nullptr, SvxBorderLineWidth::Medium);
        SvxBoxItem aBox(RES_BOX);
        aBox.SetLine(&aLine, SvxBoxItemLine::TOP);
        aBox.SetLine(&aLine, SvxBoxItemLine::BOTTOM);
        aBox.SetLine(&aLine, SvxBoxItemLine::LEFT);
        aBox.SetLine(&aLine, SvxBoxItemLine::RIGHT);
        pView->GetViewFrame().GetDispatcher()->ExecuteList(SID_ATTR_BORDER,
                                                           SfxCallMode::SYNCHRON, { &aBox });
    }
    uno::Reference<table::XCell> xCell = xTable->getCellByName(u"A1"_ustr);
    uno::Reference<beans::XPropertySet> xCellProps(xCell, uno::UNO_QUERY);
    table::BorderLine2 aCellTop;
    xCellProps->getPropertyValue(u"TopBorder"_ustr) >>= aCellTop;
    CPPUNIT_ASSERT(aCellTop.LineWidth > 0);

    // The image frame keeps its empty border.
    const SwFrameFormat* pFlyFormat = pWrtShell->GetFlyFrameFormat();
    CPPUNIT_ASSERT(pFlyFormat);
    CPPUNIT_ASSERT(!pFlyFormat->GetBox().GetTop());

    // A table command with the image still selected works on the cell that
    // holds the image.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1), xTable->getRows()->getCount());
    dispatchCommand(mxComponent, u".uno:InsertRowsBefore"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(2), xTable->getRows()->getCount());

    // The image in the document body reports no enclosing structure and no
    // table commands.
    selectImage(u"Image2");
    CPPUNIT_ASSERT(pView->GetParentContextNames().empty());
    CPPUNIT_ASSERT_EQUAL(SfxItemState::DISABLED,
                         pView->GetViewFrame().GetBindings().QueryState(
                             FN_TABLE_INSERT_ROW_BEFORE, pState));
}

CPPUNIT_TEST_FIXTURE(SwUibaseUiviewTest, testPrintPreview)
{
    // Given a normal Writer view, in half-destroyed state, similar to what
    // SfxViewFrame::SwitchToViewShell_Impl() does in practice:
    createSwDoc();
    SwDocShell* pDocShell = getSwDocShell();
    SwView* pView = pDocShell->GetView();
    FmFormShell* pFormShell = pView->GetFormShell();
    pView->SetFormShell(reinterpret_cast<FmFormShell*>(-1));
    pView->SetDying();

    // When selecting a shell, similar to what happens the doc size changes:
    // Then make sure we don't crash:
    pView->SelectShell();

    // Restore the state and shut down.
    pView->SetFormShell(pFormShell);
}

CPPUNIT_TEST_FIXTURE(SwUibaseUiviewTest, TestTdf152839_Formtext)
{
    createSwDoc("tdf152839_formtext.rtf");

    xmlDocUniquePtr pXmlDoc = parseLayoutDump();
    sal_Int32 nHeight
        = getXPath(pXmlDoc, "/root/page[1]/body/tab[1]/row[2]/cell[1]/txt/infos/bounds", "height")
              .toInt32();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(723), nHeight);
}

CPPUNIT_TEST_FIXTURE(SwUibaseUiviewTest, testEditInReadonly)
{
    createSwDoc("editinsection.odt");

    SwDocShell* pDocShell = getSwDocShell();
    SwView* pView = pDocShell->GetView();

    pView->GetViewFrame().GetDispatcher()->Execute(SID_EDITDOC, SfxCallMode::SYNCHRON);

    uno::Reference<frame::XModel> xModel(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XParagraphCursor> xParaCursor(xTextDocument->getText()->createTextCursor(),
                                                       uno::UNO_QUERY);

    uno::Reference<view::XSelectionSupplier> xSelSupplier(xModel->getCurrentController(),
                                                          uno::UNO_QUERY_THROW);

    xSelSupplier->select(cpo::uno::Any(xParaCursor));
    std::unique_ptr<SfxPoolItem> pItem;
    SfxItemState eState = pView->GetViewFrame().GetBindings().QueryState(FN_INSERT_TABLE, pItem);
    //status disabled in read only content
    CPPUNIT_ASSERT_EQUAL(SfxItemState::DISABLED, eState);

    //move cursor to section
    xParaCursor->gotoNextParagraph(false);
    xSelSupplier->select(cpo::uno::Any(xParaCursor));
    eState = pView->GetViewFrame().GetBindings().QueryState(FN_INSERT_TABLE, pItem);
    //status default in editable section
    CPPUNIT_ASSERT_EQUAL(SfxItemState::DEFAULT, eState);
}

CPPUNIT_TEST_FIXTURE(SwUibaseUiviewTest, testShowTextobjectbarInReadonly)
{
    if (comphelper::COKit::isActive())
    {
        // No toolbar manager here to show or hide one (see LayoutManager::LayoutManager)
        return;
    }

    createSwDoc("tdf146549.odt");

    SwDocShell* pDocShell = getSwDocShell();
    SwView* pView = pDocShell->GetView();

    pView->GetViewFrame().GetDispatcher()->Execute(SID_EDITDOC, SfxCallMode::SYNCHRON);

    uno::Reference<frame::XModel> xModel(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XParagraphCursor> xParaCursor(xTextDocument->getText()->createTextCursor(),
                                                       uno::UNO_QUERY);

    uno::Reference<view::XSelectionSupplier> xSelSupplier(xModel->getCurrentController(),
                                                          uno::UNO_QUERY_THROW);

    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    CPPUNIT_ASSERT(pWrtShell);

    SfxViewFrame& rViewFrame = pWrtShell->GetView().GetViewFrame();
    uno::Reference<com::sun::star::frame::XLayoutManager> xLayoutManager;
    uno::Reference<beans::XPropertySet> xPropSet(rViewFrame.GetFrame().GetFrameInterface(),
                                                 uno::UNO_QUERY);
    xLayoutManager.set(xPropSet->getPropertyValue(u"LayoutManager"_ustr), uno::UNO_QUERY);

    // move the cursor to the non-editable section
    xSelSupplier->select(cpo::uno::Any(xParaCursor));

    bool bShow;
    bShow = xLayoutManager->isElementVisible(u"private:resource/toolbar/drawtextobjectbar"_ustr);
    CPPUNIT_ASSERT_EQUAL(false, bShow); // the formatting toolbar should be hidden

    // move the cursor to the editable section
    xParaCursor->gotoNextParagraph(false);
    xSelSupplier->select(cpo::uno::Any(xParaCursor));

    bShow = xLayoutManager->isElementVisible(u"private:resource/toolbar/drawtextobjectbar"_ustr);
    CPPUNIT_ASSERT_EQUAL(true, bShow); // the formatting toolbar should be shown

    // move the cursor to the non-editable section
    xParaCursor->gotoPreviousParagraph(false);
    xSelSupplier->select(cpo::uno::Any(xParaCursor));

    bShow = xLayoutManager->isElementVisible(u"private:resource/toolbar/drawtextobjectbar"_ustr);
    CPPUNIT_ASSERT_EQUAL(false, bShow); // the formatting toolbar should be hidden
}

CPPUNIT_TEST_FIXTURE(SwUibaseUiviewTest, testReinstateTrackedChangeState)
{
    // Given a document with a deletion:
    createSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"abcd"_ustr);
    RedlineFlags nMode = pWrtShell->GetRedlineFlags();
    pWrtShell->SetRedlineFlags(nMode | RedlineFlags::On);
    pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);
    pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/true, 2, /*bBasicCall=*/false);
    pWrtShell->DelRight();

    // When the cursor is inside a redline:
    pWrtShell->SttPara(/*bSelect=*/false);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 2, /*bBasicCall=*/false);

    // Then make sure that reinstate is enabled:
    SwView* pView = getSwDocShell()->GetView();
    std::unique_ptr<SfxPoolItem> pItem;
    SfxItemState eState
        = pView->GetViewFrame().GetBindings().QueryState(FN_REDLINE_REINSTATE_DIRECT, pItem);
    CPPUNIT_ASSERT_EQUAL(SfxItemState::DEFAULT, eState);

    // When the cursor is outside a redline:
    pWrtShell->SttPara(/*bSelect=*/false);

    // Then make sure that reinstate is disabled:
    eState = pView->GetViewFrame().GetBindings().QueryState(FN_REDLINE_REINSTATE_DIRECT, pItem);
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1 (DISABLED)
    // - Actual  : 32 (DEFAULT)
    // i.e. reinstate was always enabled.
    CPPUNIT_ASSERT_EQUAL(SfxItemState::DISABLED, eState);
}

CPPUNIT_TEST_FIXTURE(SwUibaseUiviewTest, testRedlineRenderModeCommand)
{
    // Given a document with default view options:
    createSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SwRedlineRenderMode eActual = pWrtShell->GetViewOptions()->GetRedlineRenderMode();
    CPPUNIT_ASSERT_EQUAL(SwRedlineRenderMode::Standard, eActual);

    // When toggling redline render mode to omit deletes:
    dispatchCommand(mxComponent, u".uno:RedlineRenderMode"_ustr, {});

    // Then make sure the view option is updated:
    eActual = pWrtShell->GetViewOptions()->GetRedlineRenderMode();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 2 (OmitDeletes)
    // - Actual  : 0 (Standard)
    // i.e. the view option wasn't set.
    CPPUNIT_ASSERT_EQUAL(SwRedlineRenderMode::OmitDeletes, eActual);

    // And when toggling off:
    dispatchCommand(mxComponent, u".uno:RedlineRenderMode"_ustr, {});

    // Then make sure the view option is back to its default:
    eActual = pWrtShell->GetViewOptions()->GetRedlineRenderMode();
    CPPUNIT_ASSERT_EQUAL(SwRedlineRenderMode::Standard, eActual);
}

namespace
{
/// COKit view callback for test purposes.
struct ViewCallback
{
    std::set<SwRedlineRenderMode> m_aInvalidationModes;

    static void callback(COKitCallbackType eType, const char* pPayload, void* pData);
    void callbackImpl(COKitCallbackType eType, const char* pPayload);
};

void ViewCallback::callback(COKitCallbackType eType, const char* pPayload, void* pData)
{
    static_cast<ViewCallback*>(pData)->callbackImpl(eType, pPayload);
}

void ViewCallback::callbackImpl(COKitCallbackType eType, const char* pPayload)
{
    switch (eType)
    {
        case COKitCallbackType::INVALIDATE_TILES:
        {
            OUString aPayload = OUString::fromUtf8(pPayload);
            if (aPayload.startsWith("EMPTY"))
            {
                break;
            }
            cpo::uno::Sequence<OUString> aSeq = comphelper::string::convertCommaSeparated(aPayload);
            // x y w h part mode
            CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(6), aSeq.getLength());
            m_aInvalidationModes.insert(static_cast<SwRedlineRenderMode>(aSeq[5].toInt32()));
        }
        break;
        default:
        break;
    }
}
}

CPPUNIT_TEST_FIXTURE(SwUibaseUiviewTest, testRedlineRenderModeInvalidate)
{
    // Set up COKit:
    comphelper::COKit::setActive(true);

    // Given a document where redline render mode is set to "omit deletes":
    createSwDoc();
    getSwTextDoc()->initializeForTiledRendering({});
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    ViewCallback aCallback;
    TestKitCallbackWrapper aCallbackWrapper(&ViewCallback::callback, &aCallback);
    pWrtShell->GetSfxViewShell()->setCOKitViewCallback(&aCallbackWrapper);
    aCallbackWrapper.setKitViewId(KitHelper::getView(*pWrtShell->GetSfxViewShell()));
    SwViewOption aOpt(*pWrtShell->GetViewOptions());
    aOpt.SetRedlineRenderMode(SwRedlineRenderMode::OmitDeletes);
    pWrtShell->ApplyViewOptions(aOpt);
    Scheduler::ProcessEventsToIdle();
    aCallback.m_aInvalidationModes.clear();

    // When typing a key:
    pWrtShell->Insert(u"x"_ustr);
    pWrtShell->GetSfxViewShell()->flushPendingKitInvalidateTiles();

    // Then make sure that both the "omit inserts" and the "omit deletes" modes are invalidated:
    // Without the accompanying fix in place, this test would have failed, only the "omit deletes"
    // mode was invalidated.
    CPPUNIT_ASSERT(aCallback.m_aInvalidationModes.contains(SwRedlineRenderMode::OmitInserts));
    CPPUNIT_ASSERT(aCallback.m_aInvalidationModes.contains(SwRedlineRenderMode::OmitDeletes));

    // Tear down COKit:
    pWrtShell->GetSfxViewShell()->setCOKitViewCallback(nullptr);
}

CPPUNIT_TEST_FIXTURE(SwUibaseUiviewTest, testRedlineRenderModeInvalidateStandard)
{
    // Set up COKit:
    comphelper::COKit::setActive(true);

    // Given a document that compares changes side by side, so its redline render mode is
    // "omit deletes":
    createSwDoc();
    getSwTextDoc()->initializeForTiledRendering({});
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    ViewCallback aCallback;
    TestKitCallbackWrapper aCallbackWrapper(&ViewCallback::callback, &aCallback);
    pWrtShell->GetSfxViewShell()->setCOKitViewCallback(&aCallbackWrapper);
    aCallbackWrapper.setKitViewId(KitHelper::getView(*pWrtShell->GetSfxViewShell()));
    SwViewOption aOpt(*pWrtShell->GetViewOptions());
    aOpt.SetRedlineRenderMode(SwRedlineRenderMode::OmitDeletes);
    pWrtShell->ApplyViewOptions(aOpt);
    Scheduler::ProcessEventsToIdle();
    aCallback.m_aInvalidationModes.clear();

    // When typing a key:
    pWrtShell->Insert(u"x"_ustr);
    pWrtShell->GetSfxViewShell()->flushPendingKitInvalidateTiles();

    // Then make sure that the standard mode is invalidated too, as a side that shows the document
    // with all changes marked is drawn in that mode:
    // Without the accompanying fix in place, this test would have failed, the standard mode was
    // not invalidated.
    CPPUNIT_ASSERT(aCallback.m_aInvalidationModes.contains(SwRedlineRenderMode::Standard));

    // Tear down COKit:
    pWrtShell->GetSfxViewShell()->setCOKitViewCallback(nullptr);
}

CPPUNIT_TEST_FIXTURE(SwUibaseUiviewTest, testPrintPreviewPopsViewShells)
{
    createSwDoc();
    SwView* pView = getSwDocShell()->GetView();
    pView->StopShellTimer();
    SfxDispatcher* pDispatcher = pView->GetViewFrame().GetDispatcher();
    auto hasTextShell = [pDispatcher] {
        for (sal_uInt16 i = 0; SfxShell* pShell = pDispatcher->GetShell(i); ++i)
        {
            if (dynamic_cast<SwTextShell*>(pShell))
                return true;
        }
        return false;
    };
    CPPUNIT_ASSERT(hasTextShell());

    // Build the stack a document loaded over the UNO bridge leaves: the view shell above the shells
    // it pushed, with its cached form shell in a slot on either side of it:
    FmFormShell* pFormShell = pView->GetFormShell();
    CPPUNIT_ASSERT(pFormShell);
    pDispatcher->Pop(*pView);
    pDispatcher->Pop(*pFormShell);
    pDispatcher->Flush();
    pDispatcher->Push(*pFormShell);
    pDispatcher->Flush();
    pDispatcher->Push(*pView);
    pDispatcher->Push(*pFormShell);
    pDispatcher->Flush();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(0), pDispatcher->GetShellLevel(*pFormShell));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(1), pDispatcher->GetShellLevel(*pView));

    // When switching that view to the print preview (what .uno:PrintPreview dispatches):
    pDispatcher->Execute(SID_VIEWSHELL1, SfxCallMode::SYNCHRON);
    CPPUNIT_ASSERT(dynamic_cast<SwPagePreview*>(pDispatcher->GetShell(0)));

    // Then make sure the replaced view left no shell of its own behind: without the fix, its
    // SwTextShell stayed and a state query read a reset SwWrtShell
    CPPUNIT_ASSERT(!hasTextShell());
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(1), pDispatcher->GetShellLevel(*getSwDocShell()));
}

CPPUNIT_TEST_FIXTURE(SwUibaseUiviewTest, testChangeWhileProtectedOleIsSelected) {
    // Given a document with a formula in a protected section, with the formula selected...
    createSwDoc();
    cpo::uno::Reference<css::lang::XMultiServiceFactory> factory(
        mxComponent, cpo::uno::UNO_QUERY_THROW);
    cpo::uno::Reference<css::text::XText> text
        = cpo::uno::Reference<css::text::XTextDocument>(mxComponent, cpo::uno::UNO_QUERY_THROW)
            ->getText();
    cpo::uno::Reference<css::text::XTextContent> formula(
        factory->createInstance(u"com.sun.star.text.TextEmbeddedObject"_ustr),
        cpo::uno::UNO_QUERY_THROW);
    cpo::uno::Reference<css::beans::XPropertySet> formulaProperties(
        formula, cpo::uno::UNO_QUERY_THROW);
    formulaProperties->setPropertyValue(
        u"CLSID"_ustr, cpo::uno::Any(u"078B7ABA-54FC-457F-8551-6147e776a997"_ustr));
    formulaProperties->setPropertyValue(
        u"AnchorType"_ustr, cpo::uno::Any(css::text::TextContentAnchorType_AS_CHARACTER));
    text->insertTextContent(text->getStart(), formula, false);
    auto const cursor = text->createTextCursor();
    cursor->gotoEnd(true);
    cpo::uno::Reference<css::text::XTextContent> section(
        factory->createInstance(u"com.sun.star.text.TextSection"_ustr), cpo::uno::UNO_QUERY_THROW);
    text->insertTextContent(cursor, section, true);
    text->insertControlCharacter(
        text->getEnd(), css::text::ControlCharacter::PARAGRAPH_BREAK, false);
    cpo::uno::Reference<css::beans::XPropertySet>(section, cpo::uno::UNO_QUERY_THROW)
        ->setPropertyValue(u"IsProtected"_ustr, cpo::uno::Any(true));
    cpo::uno::Reference<css::view::XSelectionSupplier> selection(
        cpo::uno::Reference<css::frame::XModel>(mxComponent, cpo::uno::UNO_QUERY_THROW)
            ->getCurrentController(),
        cpo::uno::UNO_QUERY_THROW);
    selection->select(cpo::uno::Any(formula));
    CPPUNIT_ASSERT(
        cpo::uno::Reference<css::lang::XServiceInfo>(
            selection->getSelection(), cpo::uno::UNO_QUERY_THROW)
            ->supportsService(u"com.sun.star.text.TextEmbeddedObject"_ustr));
    cpo::uno::Reference<css::util::XModifiable> modifiable(mxComponent, cpo::uno::UNO_QUERY_THROW);
    modifiable->setModified(false);

    // ...when changing the document outside the protected section...
    text->insertString(text->getEnd(), u"Changed"_ustr, false);

    // ...then the document is modified:
    CPPUNIT_ASSERT(modifiable->isModified());
}

CPPUNIT_TEST_FIXTURE(SwUibaseUiviewTest, testInsertDocFromUnreadableUrl) {
    // Given a document with some text...
    createSwDoc();
    cpo::uno::Reference<css::text::XText> text
        = cpo::uno::Reference<css::text::XTextDocument>(mxComponent, cpo::uno::UNO_QUERY_THROW)
            ->getText();
    text->setString(u"Text"_ustr);

    // ...when inserting a document from a non-file URL that cannot be read (as the tests have no
    // UCB provider for https URLs)...
    dispatchCommand(
        mxComponent, u".uno:InsertDoc"_ustr,
        {comphelper::makePropertyValue(u"Name"_ustr, u"https://example.invalid/a.odt"_ustr)});

    // ...then the document keeps its text:
    CPPUNIT_ASSERT_EQUAL(u"Text"_ustr, text->getString());
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
