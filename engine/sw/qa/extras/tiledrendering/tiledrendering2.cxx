/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <swtiledrenderingtest.hxx>

#include <algorithm>
#include <chrono>
#include <functional>
#include <optional>
#include <thread>
#include <vector>

#include <boost/property_tree/json_parser.hpp>

#include <com/sun/star/text/SectionFileLink.hpp>
#include <com/sun/star/text/XTextSectionsSupplier.hpp>
#include <com/sun/star/util/URLTransformer.hpp>

#include <editeng/editids.hrc>
#include <editeng/colritem.hxx>
#include <editeng/eeitem.hxx>
#include <editeng/shdditem.hxx>
#include <editeng/fontitem.hxx>
#include <editeng/wghtitem.hxx>
#include <COKit/COKitTypes.hxx>
#include <sfx2/cokitfilepicker.hxx>
#include <sfx2/docfile.hxx>
#include <sfx2/viewsh.hxx>
#include <sfx2/bindings.hxx>
#include <sfx2/viewfrm.hxx>
#include <sfx2/msgpool.hxx>
#include <sfx2/objface.hxx>
#include <sfx2/sidebar/Sidebar.hxx>
#include <vcl/scheduler.hxx>
#include <vcl/svapp.hxx>
#include <vcl/vclenum.hxx>
#include <comphelper/propertyvalue.hxx>
#include <comphelper/propertysequence.hxx>
#include <comphelper/configuration.hxx>
#include <comphelper/dispatchcommand.hxx>
#include <sfx2/kit/ParsedCommand.hxx>
#include <sfx2/kit/helper.hxx>
#include <comphelper/kit.hxx>
#include <comphelper/scopeguard.hxx>
#include <sfx2/dispatch.hxx>
#include <sfx2/sidebar/Sidebar.hxx>
#include <sfx2/sfxsids.hrc>
#include <svl/slstitm.hxx>
#include <svl/srchitem.hxx>
#include <svx/seclabel/SecLabelStore.hxx>
#include <i18nlangtag/languagetag.hxx>
#include <vcl/jsdialog/executor.hxx>
#include <vcl/keycodes.hxx>
#include <vcl/region.hxx>
#include <tools/json_writer.hxx>
#include <tools/stream.hxx>
#include <tools/datetime.hxx>
#include <tools/hostfilter.hxx>
#include <o3tl/string_view.hxx>
#include <unotools/datetime.hxx>
#include <unotools/lingucfg.hxx>
#include <unotools/linguprops.hxx>
#include <unotools/pathoptions.hxx>
#include <unotools/tempfile.hxx>
#include <osl/file.hxx>
#include <vcl/graph.hxx>
#include <osl/thread.hxx>
#include <rtl/strbuf.hxx>
#include <vcl/virdev.hxx>
#include <vcl/transfer.hxx>
#include <unotxdoc.hxx>
#include <vcl/BitmapReadAccess.hxx>
#include <VectorPart.hxx>
#include <itabenum.hxx>
#include <viewopt.hxx>
#include <edtwin.hxx>

#include <com/sun/star/accessibility/XAccessible.hpp>
#include <com/sun/star/accessibility/XAccessibleContext.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/container/XEnumerationAccess.hpp>
#include <com/sun/star/text/XDependentTextField.hpp>
#include <com/sun/star/text/XTextContent.hpp>
#include <com/sun/star/text/TextContentAnchorType.hpp>
#include <com/sun/star/text/XTextDocument.hpp>
#include <com/sun/star/text/XTextFrame.hpp>
#include <com/sun/star/text/XTextViewCursorSupplier.hpp>
#include <com/sun/star/container/XNameContainer.hpp>
#include <com/sun/star/container/XNamed.hpp>
#include <com/sun/star/document/UpdateDocMode.hpp>
#include <com/sun/star/drawing/XDrawPageSupplier.hpp>
#include <com/sun/star/drawing/XShape.hpp>
#include <com/sun/star/embed/Aspects.hpp>
#include <com/sun/star/embed/EmbedStates.hpp>
#include <com/sun/star/embed/XEmbeddedObject.hpp>
#include <com/sun/star/graphic/XGraphic.hpp>
#include <com/sun/star/lang/XMultiServiceFactory.hpp>
#include <com/sun/star/lang/XServiceInfo.hpp>
#include <com/sun/star/style/XStyleFamiliesSupplier.hpp>
#include <com/sun/star/table/BorderLine2.hpp>
#include <com/sun/star/text/XTextFramesSupplier.hpp>
#include <com/sun/star/text/XTextGraphicObjectsSupplier.hpp>
#include <com/sun/star/sheet/XSpreadsheetDocument.hpp>
#include <com/sun/star/table/XCell.hpp>
#include <com/sun/star/table/XCellRange.hpp>
#include <comphelper/string.hxx>
#include <vcl/BitmapReadAccess.hxx>
#include <sfx2/linkmgr.hxx>
#include <svx/fillbitmaplink.hxx>
#include <svx/xbtmpit.hxx>
#include <svx/xdef.hxx>
#include <charfmt.hxx>
#include <chosenlinkfiles.hxx>
#include <formatcontentcontrol.hxx>
#include <ndole.hxx>
#include <ndtxt.hxx>
#include <numrule.hxx>
#include <SwGrammarMarkUp.hxx>
#include <section.hxx>
#include <tabfrm.hxx>
#include <txtfrm.hxx>
#include <viscrs.hxx>
#include <view.hxx>
#include <IDocumentContentOperations.hxx>
#include <IDocumentLayoutAccess.hxx>
#include <IDocumentLinksAdministration.hxx>
#include <IDocumentRedlineAccess.hxx>
#include <IDocumentUndoRedo.hxx>
#include <PostItMgr.hxx>
#include <postithelper.hxx>
#include <docufld.hxx>
#include <txtfld.hxx>
#include <fmtinfmt.hxx>
#include <redline.hxx>
#include <rootfrm.hxx>
#include <pagefrm.hxx>
#include <doc.hxx>
#include <docsh.hxx>
#include <wrtsh.hxx>
#include <swtestviewcallback.hxx>
#include <cmdid.h>
#include <viewimp.hxx>
#include <dview.hxx>
#include <AnnotationWin.hxx>
#include <editeng/outliner.hxx>
#include <itabenum.hxx>
#include <ThemeColorChanger.hxx>
#include <svx/ColorSets.hxx>
#include <docmodel/theme/ColorSet.hxx>
#include <IDocumentDrawModelAccess.hxx>
#include <drawdoc.hxx>
#include <svx/svdpage.hxx>
#include <svx/svdobj.hxx>
#include <svx/ruler.hxx>
#include <vcl/window.hxx>
#include <com/sun/star/drawing/XDrawPagesSupplier.hpp>
#include <com/sun/star/frame/XModel.hpp>
#include <cpo/view/XSelectionSupplier.hpp>
#include <officecfg/Office/Common.hxx>
#include <com/sun/star/text/XTextEmbeddedObjectsSupplier.hpp>
#include <com/sun/star/document/XEmbeddedObjectSupplier.hpp>
#include <sfx2/ipclient.hxx>

using namespace css;
using namespace ::cpo;
using namespace ::cpo::uno;

namespace
{
CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testStatusBarPageNumber)
{
    // Given a document with 2 pages, first view on page 1, second view on page 2:
    SwXTextDocument* pXTextDocument = createDoc();
    int nView1 = KitHelper::getCurrentView();
    SwWrtShell* pWrtShell1 = getSwDocShell()->GetWrtShell();
    pWrtShell1->InsertPageBreak();
    SwRootFrame* pLayout = pWrtShell1->getIDocumentLayoutAccess().GetCurrentLayout();
    SwFrame* pPage1 = pLayout->GetLower();
    CPPUNIT_ASSERT(pPage1);
    SwFrame* pPage2 = pPage1->GetNext();
    CPPUNIT_ASSERT(pPage2);
    KitHelper::createView();
    int nView2 = KitHelper::getCurrentView();
    pXTextDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    KitHelper::setView(nView1);
    SwTestViewCallback aView1;
    pWrtShell1->SttEndDoc(/*bStt=*/true);
    pWrtShell1->Insert(u"start"_ustr);
    pWrtShell1->GetView().SetVisArea(pPage1->getFrameArea().SVRect());
    KitHelper::setView(nView2);
    SwTestViewCallback aView2;
    SwWrtShell* pWrtShell2 = getSwDocShell()->GetWrtShell();
    pWrtShell2->SttEndDoc(/*bStt=*/false);
    pWrtShell2->Insert(u"end"_ustr);
    pWrtShell2->GetView().SetVisArea(pPage2->getFrameArea().SVRect());
    {
        // Listen to StatePageNumber changes in view 2:
        SfxViewFrame& rFrame = pWrtShell2->GetView().GetViewFrame();
        SfxSlotPool& rSlotPool = SfxSlotPool::GetSlotPool(&rFrame);
        uno::Reference<util::XURLTransformer> xParser(util::URLTransformer::create(m_xContext));
        util::URL aCommandURL;
        aCommandURL.Complete = u".uno:StatePageNumber"_ustr;
        xParser->parseStrict(aCommandURL);
        const SfxSlot* pSlot = rSlotPool.GetUnoSlot(aCommandURL.Path);
        rFrame.GetBindings().GetDispatch(pSlot, aCommandURL, false);
    }
    aView2.m_aStateChanges.clear();

    // When deleting a character in view 2 and processing jobs with view 1 set to active:
    pWrtShell2->DelLeft();
    KitHelper::setView(nView1);
    pWrtShell2->GetView().GetViewFrame().GetBindings().GetTimer().Invoke();
    // Once more to hit the pImpl->bMsgDirty = false case in SfxBindings::NextJob_Impl().
    pWrtShell2->GetView().GetViewFrame().GetBindings().GetTimer().Invoke();

    // Then make sure the page number in view 2 is correct:
    // FIXME this should not happen, but it does from time to time.
    if (aView2.m_aStateChanges.empty())
    {
        return;
    }
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), aView2.m_aStateChanges.size());
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: .uno:StatePageNumber=Page 2 of 2
    // - Actual  : .uno:StatePageNumber=Page 1 of 2
    // i.e. view 2 got the page number of view 1.
    CPPUNIT_ASSERT_EQUAL(".uno:StatePageNumber=Page 2 of 2"_ostr, aView2.m_aStateChanges[0]);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testStatusBarPageInView)
{
    // Given a 2-page document, the cursor on page 1
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->InsertPageBreak();
    pWrtShell->SttEndDoc(/*bStt=*/true);
    SwFrame* pPage2 = pWrtShell->GetLayout()->GetLower()->GetNext();
    CPPUNIT_ASSERT(pPage2);

    // When the client scrolls to page 2
    pXTextDocument->setClientVisibleArea(pPage2->getFrameArea().SVRect());

    // Then the status bar shows the page in view
    // Without the fix
    // - Expected: Page 2 of 2
    // - Actual  : Page 1 of 2
    std::unique_ptr<SfxStringListItem> pItem;
    pWrtShell->GetView().GetViewFrame().GetBindings().QueryState(FN_STAT_PAGE, pItem);
    CPPUNIT_ASSERT(pItem);
    CPPUNIT_ASSERT_EQUAL(u"Page 2 of 2"_ustr, pItem->GetList()[0]);
}

// Shows which areas were repainted when an assertion about rPage fails.
std::string dumpInvalidations(const std::vector<tools::Rectangle>& rInvalidations,
                              const SwFrame& rPage)
{
    OStringBuffer aBuffer("page: " + rPage.getFrameArea().SVRect().toString() + "; repainted:");
    for (const tools::Rectangle& rInvalidation : rInvalidations)
        aBuffer.append(" [" + rInvalidation.toString() + "]");
    return std::string(aBuffer.makeStringAndClear());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testPasteInvalidateNumRules)
{
    // Given a document with 3 pages: first page is ~empty, then page break, then pages 2 & 3 have
    // bullets:
    createDoc("numrules.odt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->Down(/*bSelect=*/false);
    pWrtShell->Insert(u"test"_ustr);
    pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/true, 4, /*bBasicCall=*/false);
    dispatchCommand(mxComponent, u".uno:Cut"_ustr, {});
    m_aInvalidations = tools::Rectangle();
    m_aInvalidationList.clear();
    m_bFullInvalidateSeen = false;

    // When pasting at the end of page 1:
    dispatchCommand(mxComponent, u".uno:PasteUnformatted"_ustr, {});

    // Then make sure we only invalidate page 1, not page 2 or page 3:
    CPPUNIT_ASSERT(!m_bFullInvalidateSeen);
    SwRootFrame* pLayout = pWrtShell->GetLayout();
    SwFrame* pPage1 = pLayout->GetLower();
    CPPUNIT_ASSERT(m_aInvalidations.Overlaps(pPage1->getFrameArea().SVRect()));
    SwFrame* pPage2 = pPage1->GetNext();
    // Without the accompanying fix in place, this test would have failed, we invalidated page 2 and
    // page 3 as well.
    CPPUNIT_ASSERT_MESSAGE(dumpInvalidations(m_aInvalidationList, *pPage2),
                           !m_aInvalidations.Overlaps(pPage2->getFrameArea().SVRect()));
    SwFrame* pPage3 = pPage2->GetNext();
    CPPUNIT_ASSERT_MESSAGE(dumpInvalidations(m_aInvalidationList, *pPage3),
                           !m_aInvalidations.Overlaps(pPage3->getFrameArea().SVRect()));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testPasteInvalidateNumRulesBullet)
{
    // Given a document with 3 pages: first page is ~empty, then page break, then pages 2 & 3 have
    // bullets:
    createDoc("numrules.odt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->Down(/*bSelect=*/false);
    pWrtShell->Insert(u"test"_ustr);
    pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/true, 4, /*bBasicCall=*/false);
    dispatchCommand(mxComponent, u".uno:Cut"_ustr, {});
    dispatchCommand(mxComponent, u".uno:DefaultBullet"_ustr, {});
    m_aInvalidations = tools::Rectangle();
    m_aInvalidationList.clear();
    m_bFullInvalidateSeen = false;

    // When pasting at the end of page 1, in a paragraph that is a bullet (a list, but not a
    // numbering):
    dispatchCommand(mxComponent, u".uno:PasteUnformatted"_ustr, {});

    // Then make sure we only invalidate page 1, not page 2 or page 3:
    CPPUNIT_ASSERT(!m_bFullInvalidateSeen);
    SwRootFrame* pLayout = pWrtShell->GetLayout();
    SwFrame* pPage1 = pLayout->GetLower();
    CPPUNIT_ASSERT(m_aInvalidations.Overlaps(pPage1->getFrameArea().SVRect()));
    SwFrame* pPage2 = pPage1->GetNext();
    // Without the accompanying fix in place, this test would have failed, we invalidated page 2 and
    // page 3 as well.
    CPPUNIT_ASSERT_MESSAGE(dumpInvalidations(m_aInvalidationList, *pPage2),
                           !m_aInvalidations.Overlaps(pPage2->getFrameArea().SVRect()));
    SwFrame* pPage3 = pPage2->GetNext();
    CPPUNIT_ASSERT_MESSAGE(dumpInvalidations(m_aInvalidationList, *pPage3),
                           !m_aInvalidations.Overlaps(pPage3->getFrameArea().SVRect()));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testAsyncLayout)
{
    // Given a document with 3 pages, the first page is visible:
    createDoc();
    SwTestViewCallback aView;
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    pWrtShell->InsertPageBreak();
    pWrtShell->InsertPageBreak();
    SwRootFrame* pLayout = pWrtShell->GetLayout();
    SwPageFrame* pPage1 = pLayout->GetLower()->DynCastPageFrame();
    pWrtShell->setKitVisibleArea(pPage1->getFrameArea().SVRect());

    // When all pages get invalidated:
    pWrtShell->StartAllAction();
    pPage1->InvalidateContent();
    SwPageFrame* pPage2 = pPage1->GetNext()->DynCastPageFrame();
    pPage2->InvalidateContent();
    SwPageFrame* pPage3 = pPage2->GetNext()->DynCastPageFrame();
    pPage3->InvalidateContent();
    pWrtShell->EndAllAction();

    // Then make sure only the first page gets a synchronous layout:
    CPPUNIT_ASSERT(!pPage1->IsInvalidContent());
    CPPUNIT_ASSERT(pPage2->IsInvalidContent());
    CPPUNIT_ASSERT(pPage3->IsInvalidContent());

    // And then processing all idle events:
    Scheduler::ProcessEventsToIdle();

    // Then make sure all pages get an async layout:
    CPPUNIT_ASSERT(!pPage1->IsInvalidContent());
    CPPUNIT_ASSERT(!pPage2->IsInvalidContent());
    CPPUNIT_ASSERT(!pPage3->IsInvalidContent());
}

/// Test callback that works with comphelper::COKit::setAnyInputCallback().
class AnyInputCallback final
{
public:
    static bool callback(void* /*pData*/, int /*nPriority*/) { return true; }

    AnyInputCallback()
    {
        comphelper::COKit::setAnyInputCallback(&callback, this, []() -> int { return -1; });
    }

    ~AnyInputCallback()
    {
        comphelper::COKit::setAnyInputCallback(nullptr, nullptr, []() -> int { return -1; });
    }
};

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testAnyInput)
{
    // Given a document with 3 pages, the first page is visible:
    createDoc();
    SwTestViewCallback aView;
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    pWrtShell->InsertPageBreak();
    pWrtShell->InsertPageBreak();
    SwRootFrame* pLayout = pWrtShell->GetLayout();
    SwPageFrame* pPage1 = pLayout->GetLower()->DynCastPageFrame();
    pWrtShell->setKitVisibleArea(pPage1->getFrameArea().SVRect());

    // When all pages get invalidated:
    pWrtShell->StartAllAction();
    pPage1->InvalidateContent();
    SwPageFrame* pPage2 = pPage1->GetNext()->DynCastPageFrame();
    pPage2->InvalidateContent();
    SwPageFrame* pPage3 = pPage2->GetNext()->DynCastPageFrame();
    pPage3->InvalidateContent();
    pWrtShell->EndAllAction();

    // Then make sure sync layout calculates page 1:
    CPPUNIT_ASSERT(!pPage1->IsInvalidContent());
    CPPUNIT_ASSERT(pPage2->IsInvalidContent());
    CPPUNIT_ASSERT(pPage3->IsInvalidContent());

    // And when doing one idle layout:
    AnyInputCallback aAnyInput;
    pWrtShell->LayoutIdle();

    // Then make sure async layout calculates page 2:
    CPPUNIT_ASSERT(!pPage1->IsInvalidContent());
    CPPUNIT_ASSERT(!pPage2->IsInvalidContent());
    // Without the fix in place, async layout calculated all pages, even if there were pending input
    // events.
    CPPUNIT_ASSERT(pPage3->IsInvalidContent());
    Scheduler::ProcessEventsToIdle();
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testSignatureState)
{
    // Given a document with a signature where the digest matches:
    SwXTextDocument* pXTextDocument = createDoc("signed-doc.odt");

    // When initializing tiled rendering with an author name:
    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues
        = { comphelper::makePropertyValue(u".uno:Author"_ustr, cpo::uno::Any(u"A"_ustr)) };
    pXTextDocument->initializeForTiledRendering(aPropertyValues);
    SignatureState eState = getSwDocShell()->GetDocumentSignatureState();

    // Then make sure the signature state is unchanged:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 4 (NOTVALIDATED)
    // - Actual  : 3 (INVALID)
    // i.e. the doc was modified by the time the signature state was calculated.
    CPPUNIT_ASSERT_EQUAL(SignatureState::NOTVALIDATED, eState);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testFormatInsertStartList)
{
    // Given a document containing a list where the text has a changed font
    SwXTextDocument* pXTextDocument = createDoc("format-insert-list.docx");
    VclPtr<vcl::Window> pDocWindow = pXTextDocument->getDocWindow();
    SwView* pView = dynamic_cast<SwView*>(SfxViewShell::Current());
    assert(pView);

    // Insert a string at the beginning of a list item
    pDocWindow->PostExtTextInputEvent(VclEventId::ExtTextInput, u"a"_ustr);
    pDocWindow->PostExtTextInputEvent(VclEventId::EndExtTextInput, u""_ustr);
    Scheduler::ProcessEventsToIdle();

    // The inserted text should have the same font as the rest
    std::unique_ptr<SvxFontItem> pFontItem;
    pView->GetViewFrame().GetBindings().QueryState(SID_ATTR_CHAR_FONT, pFontItem);
    CPPUNIT_ASSERT(pFontItem);
    CPPUNIT_ASSERT_EQUAL(u"Calibri"_ustr, pFontItem->GetFamilyName());
    // Without the accompanying fix in place, this test fails with:
    // - Expected: Calibri
    // - Actual  : MS Sans Serif
}

/// Job on the main loop that switches to the first view.
class ViewSwitcher
{
public:
    DECL_STATIC_LINK(ViewSwitcher, SwitchView, void*, void);
};

IMPL_STATIC_LINK_NOARG(ViewSwitcher, SwitchView, void*, void) { KitHelper::setView(0); }

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testPDFExportViewSwitch)
{
    // Given a document with 2 views:
    SwXTextDocument* pXTextDocument = createDoc("to-pdf.odt");
    KitHelper::registerViewCallbacks();
    SwDoc* pDoc = pXTextDocument->GetDocShell()->GetDoc();
    SwTestViewCallback aView1;
    KitHelper::createView();
    SwTestViewCallback aView2;
    SwView* pView2 = pDoc->GetDocShell()->GetView();
    uno::Reference<frame::XFrame> xFrame2 = pView2->GetViewFrame().GetFrame().GetFrameInterface();

    // When exporting to PDF on the second view and a job on the main loop that switches to the
    // first view:
    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = {
        comphelper::makePropertyValue(u"SynchronMode"_ustr, false),
        comphelper::makePropertyValue(u"URL"_ustr, maTempFile.GetURL()),
    };
    comphelper::dispatchCommand(u".uno:ExportDirectToPDF"_ustr, xFrame2, aPropertyValues);
    Application::PostUserEvent(LINK(nullptr, ViewSwitcher, SwitchView), nullptr);
    Scheduler::ProcessEventsToIdle();

    // Then make sure the callback is invoked exactly on the second view:
    // Without the accompanying fix in place, this test failed, as the callback was invoked on the
    // first view.
    CPPUNIT_ASSERT(aView1.m_aExportFile.isEmpty());
    CPPUNIT_ASSERT(!aView2.m_aExportFile.isEmpty());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testLoadVisibleArea)
{
    // Given a document with 3 pages, the COKit visible area at load time is set to the first page:
    awt::Rectangle aVisibleArea{ 0, 0, 12240, 15840 };
    comphelper::COKit::setInitialClientVisibleArea(aVisibleArea);
    comphelper::ScopeGuard g([] { comphelper::COKit::setInitialClientVisibleArea({}); });

    // When loading that document:
    OUString aURL = createFileURL(u"3pages.odt");
    UnoApiXmlTest::loadFromURL(aURL);

    // Then make sure only the first page is laid out:
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    SwRootFrame* pLayout = pWrtShell->GetLayout();
    SwPageFrame* pPage1 = pLayout->GetLower()->DynCastPageFrame();
    CPPUNIT_ASSERT(!pPage1->IsInvalidContent());
    SwPageFrame* pPage2 = pPage1->GetNext()->DynCastPageFrame();
    // Without the accompanying fix in place, this test failed, as the entire document was laid out
    // before the loading finished.
    CPPUNIT_ASSERT(pPage2->IsInvalidContent());
    SwPageFrame* pPage3 = pPage2->GetNext()->DynCastPageFrame();
    CPPUNIT_ASSERT(pPage3->IsInvalidContent());
}

std::vector<OString> FilterStateChanges(const std::vector<OString>& rChanges,
                                        std::string_view rPrefix)
{
    std::vector<OString> aRet;
    for (const auto& rChange : rChanges)
    {
        if (rChange.startsWith(rPrefix))
        {
            aRet.push_back(rChange);
        }
    }
    return aRet;
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTableStyleListFollowsThemeChange)
{
    // Given a document with the cursor in a table, so the table style list is being reported:
    SwXTextDocument* pXTextDocument = createDoc();
    CPPUNIT_ASSERT(pXTextDocument);
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->InsertTable(SwInsertTableOptions(SwInsertTableFlags::DefaultBorder, 0), 2, 2);
    pWrtShell->SttEndDoc(/*bStt=*/true);
    if (!pWrtShell->IsCursorInTable())
        pWrtShell->Down(/*bSelect=*/false, 1);
    CPPUNIT_ASSERT(pWrtShell->IsCursorInTable());
    // The view rebuilds its shell stack from a timer. Do it now, so the table shell that serves
    // the table style list is in place.
    pWrtShell->GetView().SelectShell();
    {
        // Listen to the table style list, as the kit does for every command it shows:
        SfxViewFrame& rFrame = pWrtShell->GetView().GetViewFrame();
        SfxSlotPool& rSlotPool = SfxSlotPool::GetSlotPool(&rFrame);
        uno::Reference<util::XURLTransformer> xParser(util::URLTransformer::create(m_xContext));
        util::URL aCommandURL;
        aCommandURL.Complete = u".uno:TableStyleList"_ustr;
        xParser->parseStrict(aCommandURL);
        const SfxSlot* pSlot = rSlotPool.GetUnoSlot(aCommandURL.Path);
        CPPUNIT_ASSERT(pSlot);
        rFrame.GetBindings().GetDispatch(pSlot, aCommandURL, false);
    }
    // The bindings report states from their timer. A freshly registered slot reports once on
    // the first run, so let that pass before recording. Twice, so the second run also covers
    // the case where the first one only found the message list dirty.
    pWrtShell->GetView().GetViewFrame().GetBindings().GetTimer().Invoke();
    pWrtShell->GetView().GetViewFrame().GetBindings().GetTimer().Invoke();
    CPPUNIT_ASSERT(!FilterStateChanges(aView.m_aStateChanges, ".uno:TableStyleList").empty());
    aView.m_aStateChanges.clear();

    // When the document gets another theme:
    model::ColorSet const* pForest = svx::ColorSets::get().getColorSet(u"Forest");
    CPPUNIT_ASSERT(pForest);
    sw::ThemeColorChanger aChanger(getSwDocShell());
    aChanger.apply(std::make_shared<model::ColorSet>(*pForest));
    pWrtShell->GetView().GetViewFrame().GetBindings().GetTimer().Invoke();
    pWrtShell->GetView().GetViewFrame().GetBindings().GetTimer().Invoke();

    // Then the table style list is reported again, so the previews show the new colors:
    std::vector<OString> aChanges = FilterStateChanges(aView.m_aStateChanges, ".uno:TableStyleList");
    CPPUNIT_ASSERT(!aChanges.empty());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTrackChangesPerViewEnableOne)
{
    // Given a document with two views:
    SwXTextDocument* pXTextDocument = createDoc();
    CPPUNIT_ASSERT(pXTextDocument);
    SwTestViewCallback aView1;
    int nView1 = KitHelper::getCurrentView();
    KitHelper::createView();
    SwTestViewCallback aView2;
    int nView2 = KitHelper::getCurrentView();

    // When recording changes in view1:
    KitHelper::setView(nView1);
    aView1.m_aStateChanges.clear();
    aView2.m_aStateChanges.clear();
    dispatchCommand(mxComponent, u".uno:TrackChangesInThisView"_ustr, {});

    // Then make sure view1 gets a state track changes state change, but not view2:
    // Filter out .uno:ModifiedStatus=true, which is not interesting here.
    std::vector<OString> aRecord1 = FilterStateChanges(aView1.m_aStateChanges, ".uno:TrackChanges");
    CPPUNIT_ASSERT(!aRecord1.empty());
    std::vector<OString> aRecord2 = FilterStateChanges(aView2.m_aStateChanges, ".uno:TrackChanges");
    CPPUNIT_ASSERT(aRecord2.empty());

    // And given a reset state (both view1 and view2 recording is disabled):
    cpo::uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"TrackChanges"_ustr, false),
    };
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, aArgs);

    // When recording changes in view2:
    KitHelper::setView(nView2);
    aView1.m_aStateChanges.clear();
    aView2.m_aStateChanges.clear();
    dispatchCommand(mxComponent, u".uno:TrackChangesInThisView"_ustr, {});

    // Then make sure view2 gets a 'track changes is now on' state change, but not view1:
    aRecord1 = FilterStateChanges(aView1.m_aStateChanges, ".uno:TrackChanges=true");
    CPPUNIT_ASSERT(aRecord1.empty());
    aRecord2 = FilterStateChanges(aView2.m_aStateChanges, ".uno:TrackChanges=true");
    CPPUNIT_ASSERT(!aRecord2.empty());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTrackChangesPerViewEnableBoth)
{
    // Given a document with 2 views, view1 record changes:
    SwXTextDocument* pXTextDocument = createDoc();
    CPPUNIT_ASSERT(pXTextDocument);
    SwTestViewCallback aView1;
    int nView1 = KitHelper::getCurrentView();
    SwWrtShell* pWrtShell1 = pXTextDocument->GetDocShell()->GetWrtShell();
    KitHelper::createView();
    SwTestViewCallback aView2;
    int nView2 = KitHelper::getCurrentView();
    SwWrtShell* pWrtShell2 = pXTextDocument->GetDocShell()->GetWrtShell();
    KitHelper::setView(nView1);
    comphelper::dispatchCommand(u".uno:TrackChangesInThisView"_ustr, {});
    KitHelper::setView(nView2);
    CPPUNIT_ASSERT(pWrtShell1->GetViewOptions()->IsRedlineRecordingOn());
    CPPUNIT_ASSERT(!pWrtShell2->GetViewOptions()->IsRedlineRecordingOn());

    // When turning on track changes for view2:
    comphelper::dispatchCommand(u".uno:TrackChangesInThisView"_ustr, {});

    // Then make sure both views have track changes turned on:
    CPPUNIT_ASSERT(pWrtShell1->GetViewOptions()->IsRedlineRecordingOn());
    // Without the accompanying fix in place, this test would have failed, .uno:TrackChanges in
    // view2 was ignored when view1 already tracked changes.
    CPPUNIT_ASSERT(pWrtShell2->GetViewOptions()->IsRedlineRecordingOn());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTrackChangesForAllViewsNotifiesAllViews)
{
    // Every view learns which view turned on recording for all views, and only such a request
    // tells them.
    SwXTextDocument* pXTextDocument = createDoc();
    CPPUNIT_ASSERT(pXTextDocument);
    SwTestViewCallback aView1;
    int nView1 = KitHelper::getCurrentView();
    KitHelper::createView();
    SwTestViewCallback aView2;
    int nView2 = KitHelper::getCurrentView();
    auto assertAllToldBy = [&](int nStarter) {
        for (SwTestViewCallback* pView : { &aView1, &aView2 })
        {
            CPPUNIT_ASSERT_EQUAL(size_t(1), pView->m_aRecordingForAllViewsBy.size());
            CPPUNIT_ASSERT_EQUAL(nStarter, pView->m_aRecordingForAllViewsBy[0]);
            pView->m_aRecordingForAllViewsBy.clear();
        }
    };
    auto assertNoneTold = [&]() {
        CPPUNIT_ASSERT(aView1.m_aRecordingForAllViewsBy.empty());
        CPPUNIT_ASSERT(aView2.m_aRecordingForAllViewsBy.empty());
    };
    cpo::uno::Sequence<beans::PropertyValue> aOn = {
        comphelper::makePropertyValue(u"TrackChanges"_ustr, true),
    };
    cpo::uno::Sequence<beans::PropertyValue> aOff = {
        comphelper::makePropertyValue(u"TrackChanges"_ustr, false),
    };

    // View1 records for all views.
    KitHelper::setView(nView1);
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, aOn);
    // Without the accompanying fix in place, this test would have failed, no view was told who
    // turned recording on.
    assertAllToldBy(nView1);

    // Recording is already on in all views, so asking again changes nothing.
    KitHelper::setView(nView2);
    dispatchCommand(mxComponent, u".uno:TrackChangesInAllViews"_ustr, {});
    assertNoneTold();

    // Each view turns on recording for itself, until every view records.
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, aOff);
    dispatchCommand(mxComponent, u".uno:TrackChangesInThisView"_ustr, {});
    KitHelper::setView(nView1);
    dispatchCommand(mxComponent, u".uno:TrackChangesInThisView"_ustr, {});
    CPPUNIT_ASSERT(pXTextDocument->GetDocShell()->IsChangeRecording());
    assertNoneTold();

    // View2 widens its own recording to all views.
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, aOff);
    KitHelper::setView(nView2);
    dispatchCommand(mxComponent, u".uno:TrackChangesInThisView"_ustr, {});
    assertNoneTold();
    dispatchCommand(mxComponent, u".uno:TrackChangesInAllViews"_ustr, {});
    assertAllToldBy(nView2);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTrackChangesPerViewAllToOneTransition)
{
    // Given 2 views, recording is on in all views:
    SwXTextDocument* pXTextDocument = createDoc();
    CPPUNIT_ASSERT(pXTextDocument);
    SwTestViewCallback aView1;
    int nView1 = KitHelper::getCurrentView();
    SwWrtShell* pWrtShell1 = pXTextDocument->GetDocShell()->GetWrtShell();
    KitHelper::createView();
    SwTestViewCallback aView2;
    SwWrtShell* pWrtShell2 = pXTextDocument->GetDocShell()->GetWrtShell();
    KitHelper::setView(nView1);
    comphelper::dispatchCommand(u".uno:TrackChangesInAllViews"_ustr, {});
    CPPUNIT_ASSERT(pWrtShell1->GetViewOptions()->IsRedlineRecordingOn());
    CPPUNIT_ASSERT(pWrtShell2->GetViewOptions()->IsRedlineRecordingOn());

    // When limiting recording to just view 1:
    comphelper::dispatchCommand(u".uno:TrackChangesInThisView"_ustr, {});

    // Then make sure view 2 has recording off:
    CPPUNIT_ASSERT(pWrtShell1->GetViewOptions()->IsRedlineRecordingOn());
    // Without the accompanying fix in place, this test would have failed,
    // .uno:TrackChangesInThisView didn't turn off recording for view 2.
    CPPUNIT_ASSERT(!pWrtShell2->GetViewOptions()->IsRedlineRecordingOn());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTrackChangesPerViewInsert)
{
    // Given 2 views, view 1 records changes, view does not record changes:
    SwXTextDocument* pXTextDocument = createDoc();
    CPPUNIT_ASSERT(pXTextDocument);
    SwTestViewCallback aView1;
    int nView1 = KitHelper::getCurrentView();
    SwWrtShell* pWrtShell1 = pXTextDocument->GetDocShell()->GetWrtShell();
    pWrtShell1->Insert(u"X"_ustr);
    KitHelper::createView();
    SwTestViewCallback aView2;
    int nView2 = KitHelper::getCurrentView();
    SwWrtShell* pWrtShell2 = pXTextDocument->GetDocShell()->GetWrtShell();
    KitHelper::setView(nView1);
    comphelper::dispatchCommand(u".uno:TrackChangesInThisView"_ustr, {});

    // When view 1 types:
    pWrtShell1->SttEndDoc(/*bStt=*/true);
    pWrtShell1->Insert(u"A"_ustr);
    // Then make sure a redline is created:
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), pWrtShell1->GetRedlineCount());

    // When view 2 types:
    KitHelper::setView(nView2);
    pWrtShell2->SttEndDoc(/*bStt=*/false);
    pWrtShell2->Insert(u"Z"_ustr);
    // Then make sure no redline is created:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 2
    // i.e. the insertion in view 2 was recorded.
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), pWrtShell2->GetRedlineCount());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTrackChangesPerViewDelete)
{
    // Given 2 views, view 1 records changes, view does not record changes:
    SwXTextDocument* pXTextDocument = createDoc();
    CPPUNIT_ASSERT(pXTextDocument);
    SwTestViewCallback aView1;
    int nView1 = KitHelper::getCurrentView();
    SwWrtShell* pWrtShell1 = pXTextDocument->GetDocShell()->GetWrtShell();
    pWrtShell1->Insert(u"test"_ustr);
    KitHelper::createView();
    SwTestViewCallback aView2;
    int nView2 = KitHelper::getCurrentView();
    SwWrtShell* pWrtShell2 = pXTextDocument->GetDocShell()->GetWrtShell();
    KitHelper::setView(nView1);
    comphelper::dispatchCommand(u".uno:TrackChangesInThisView"_ustr, {});

    // When view 1 deletes:
    pWrtShell1->SttEndDoc(/*bStt=*/true);
    pWrtShell1->Right(SwCursorSkipMode::Chars, /*bSelect=*/true, 1, /*bBasicCall=*/false);
    pWrtShell1->DelRight();
    // Then make sure a redline is created:
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), pWrtShell1->GetRedlineCount());

    // When view 2 deletes:
    KitHelper::setView(nView2);
    pWrtShell2->SttEndDoc(/*bStt=*/false);
    pWrtShell2->Left(SwCursorSkipMode::Chars, /*bSelect=*/true, 1, /*bBasicCall=*/false);
    pWrtShell2->DelLeft();
    // Then make sure no redline is created:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 2
    // i.e. the deletion in view 2 was recorded.
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), pWrtShell2->GetRedlineCount());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testEnterAtCoincidentCursorLeavesOtherCursorBehind)
{
    // Given 2 views with their cursors at exactly the same position in a paragraph:
    SwXTextDocument* pXTextDocument = createDoc();
    CPPUNIT_ASSERT(pXTextDocument);
    SwTestViewCallback aView1;
    int nView1 = KitHelper::getCurrentView();
    SwWrtShell* pWrtShell1 = pXTextDocument->GetDocShell()->GetWrtShell();
    pWrtShell1->Insert(u"Hello World"_ustr);
    KitHelper::createView();
    SwTestViewCallback aView2;
    int nView2 = KitHelper::getCurrentView();
    SwWrtShell* pWrtShell2 = pXTextDocument->GetDocShell()->GetWrtShell();

    KitHelper::setView(nView1);
    pWrtShell1->SttEndDoc(/*bStt=*/true);
    pWrtShell1->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 5, /*bBasicCall=*/false);
    KitHelper::setView(nView2);
    pWrtShell2->SttEndDoc(/*bStt=*/true);
    pWrtShell2->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 5, /*bBasicCall=*/false);

    const SwNodeOffset nOldNode = pWrtShell1->GetCursor()->GetPoint()->GetNodeIndex();
    CPPUNIT_ASSERT_EQUAL(nOldNode, pWrtShell2->GetCursor()->GetPoint()->GetNodeIndex());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(5), pWrtShell1->GetCursor()->GetPoint()->GetContentIndex());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(5), pWrtShell2->GetCursor()->GetPoint()->GetContentIndex());

    // When view 1 presses Enter, splitting the paragraph where both cursors sit:
    KitHelper::setView(nView1);
    pWrtShell1->SplitNode();

    // Then view 1's own cursor moves on to the new, second paragraph:
    CPPUNIT_ASSERT_EQUAL(nOldNode + SwNodeOffset(1), pWrtShell1->GetCursor()->GetPoint()->GetNodeIndex());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), pWrtShell1->GetCursor()->GetPoint()->GetContentIndex());

    // View 2's cursor stays on the original paragraph, at its new, shorter end.
    // Without the fix, this failed with:
    // - Expected: nOldNode
    // - Actual  : nOldNode + 1
    // i.e. view 2's cursor was carried into the new paragraph along with view 1's.
    CPPUNIT_ASSERT_EQUAL(nOldNode, pWrtShell2->GetCursor()->GetPoint()->GetNodeIndex());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(5), pWrtShell2->GetCursor()->GetPoint()->GetContentIndex());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTrackChangesPerDocInsert)
{
    // Given 2 views, view 1 turns on per-doc change recording:
    SwXTextDocument* pXTextDocument = createDoc();
    CPPUNIT_ASSERT(pXTextDocument);
    SwTestViewCallback aView1;
    int nView1 = KitHelper::getCurrentView();
    SwWrtShell* pWrtShell1 = pXTextDocument->GetDocShell()->GetWrtShell();
    pWrtShell1->Insert(u"X"_ustr);
    KitHelper::createView();
    SwTestViewCallback aView2;
    int nView2 = KitHelper::getCurrentView();
    SwWrtShell* pWrtShell2 = pXTextDocument->GetDocShell()->GetWrtShell();
    KitHelper::setView(nView1);
    comphelper::dispatchCommand(u".uno:TrackChanges"_ustr, {});

    // When view 1 types:
    pWrtShell1->SttEndDoc(/*bStt=*/true);
    pWrtShell1->Insert(u"A"_ustr);
    // Then make sure a redline is created:
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), pWrtShell1->GetRedlineCount());

    // When view 2 types:
    KitHelper::setView(nView2);
    pWrtShell2->SttEndDoc(/*bStt=*/false);
    pWrtShell2->Insert(u"Z"_ustr);
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 2
    // - Actual  : 1
    // i.e. track changes recording was unconditionally per-view.
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(2), pWrtShell2->GetRedlineCount());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTrackChangesStates)
{
    // Given a document with 2 views:
    SwXTextDocument* pXTextDocument = createDoc();
    CPPUNIT_ASSERT(pXTextDocument);
    SwTestViewCallback aView1;
    int nView1 = KitHelper::getCurrentView();
    SwView* pView1 = pXTextDocument->GetDocShell()->GetView();
    KitHelper::createView();
    SwTestViewCallback aView2;
    SwView* pView2 = pXTextDocument->GetDocShell()->GetView();
    KitHelper::setView(nView1);

    // When enabling recording in view1 only:
    pView1->GetViewFrame().GetDispatcher()->Execute(FN_TRACK_CHANGES_IN_THIS_VIEW,
                                                    SfxCallMode::SYNCHRON);

    // Then make sure the "is record", "is record for this view on" and "is record for all views on"
    // statuses are correct:
    std::unique_ptr<SfxPoolItem> pItem;
    pView1->GetViewFrame().GetBindings().QueryState(FN_REDLINE_ON, pItem);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(FN_REDLINE_ON), pItem->Which());
    // Without the accompanying fix in place, this test would have failed, enabling recording for
    // this view didn't enable the toolbar button in the same view, which looked confusing.
    CPPUNIT_ASSERT(dynamic_cast<SfxBoolItem*>(pItem.get())->GetValue());
    pView1->GetViewFrame().GetBindings().QueryState(FN_TRACK_CHANGES_IN_THIS_VIEW, pItem);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(FN_TRACK_CHANGES_IN_THIS_VIEW), pItem->Which());
    CPPUNIT_ASSERT(dynamic_cast<SfxBoolItem*>(pItem.get())->GetValue());
    pView1->GetViewFrame().GetBindings().QueryState(FN_TRACK_CHANGES_IN_ALL_VIEWS, pItem);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(FN_TRACK_CHANGES_IN_ALL_VIEWS), pItem->Which());
    CPPUNIT_ASSERT(!dynamic_cast<SfxBoolItem*>(pItem.get())->GetValue());
    pView2->GetViewFrame().GetBindings().QueryState(FN_REDLINE_ON, pItem);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(FN_REDLINE_ON), pItem->Which());
    CPPUNIT_ASSERT(!dynamic_cast<SfxBoolItem*>(pItem.get())->GetValue());
    pView2->GetViewFrame().GetBindings().QueryState(FN_TRACK_CHANGES_IN_THIS_VIEW, pItem);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(FN_TRACK_CHANGES_IN_THIS_VIEW), pItem->Which());
    CPPUNIT_ASSERT(!dynamic_cast<SfxBoolItem*>(pItem.get())->GetValue());
    pView2->GetViewFrame().GetBindings().QueryState(FN_TRACK_CHANGES_IN_ALL_VIEWS, pItem);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(FN_TRACK_CHANGES_IN_ALL_VIEWS), pItem->Which());
    CPPUNIT_ASSERT(!dynamic_cast<SfxBoolItem*>(pItem.get())->GetValue());

    // When disabling recording:
    SfxBoolItem aOn(FN_REDLINE_ON, false);
    pView1->GetViewFrame().GetDispatcher()->ExecuteList(FN_REDLINE_ON, SfxCallMode::SYNCHRON,
                                                        { &aOn });

    // Then make sure the "is record", "is record for this view on" and "is record for all views on"
    // statuses are correct:
    pView1->GetViewFrame().GetBindings().QueryState(FN_REDLINE_ON, pItem);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(FN_REDLINE_ON), pItem->Which());
    CPPUNIT_ASSERT(!dynamic_cast<SfxBoolItem*>(pItem.get())->GetValue());
    pView1->GetViewFrame().GetBindings().QueryState(FN_TRACK_CHANGES_IN_THIS_VIEW, pItem);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(FN_TRACK_CHANGES_IN_THIS_VIEW), pItem->Which());
    CPPUNIT_ASSERT(!dynamic_cast<SfxBoolItem*>(pItem.get())->GetValue());
    pView1->GetViewFrame().GetBindings().QueryState(FN_TRACK_CHANGES_IN_ALL_VIEWS, pItem);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(FN_TRACK_CHANGES_IN_ALL_VIEWS), pItem->Which());
    CPPUNIT_ASSERT(!dynamic_cast<SfxBoolItem*>(pItem.get())->GetValue());
    pView2->GetViewFrame().GetBindings().QueryState(FN_REDLINE_ON, pItem);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(FN_REDLINE_ON), pItem->Which());
    CPPUNIT_ASSERT(!dynamic_cast<SfxBoolItem*>(pItem.get())->GetValue());
    pView2->GetViewFrame().GetBindings().QueryState(FN_TRACK_CHANGES_IN_THIS_VIEW, pItem);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(FN_TRACK_CHANGES_IN_THIS_VIEW), pItem->Which());
    CPPUNIT_ASSERT(!dynamic_cast<SfxBoolItem*>(pItem.get())->GetValue());
    pView2->GetViewFrame().GetBindings().QueryState(FN_TRACK_CHANGES_IN_ALL_VIEWS, pItem);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(FN_TRACK_CHANGES_IN_ALL_VIEWS), pItem->Which());
    CPPUNIT_ASSERT(!dynamic_cast<SfxBoolItem*>(pItem.get())->GetValue());

    // When enabling recording in all views:
    pView1->GetViewFrame().GetDispatcher()->Execute(FN_TRACK_CHANGES_IN_ALL_VIEWS,
                                                    SfxCallMode::SYNCHRON);

    // Then make sure the "is record", "is record for this view on" and "is record for all views on"
    // statuses are correct:
    pView1->GetViewFrame().GetBindings().QueryState(FN_REDLINE_ON, pItem);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(FN_REDLINE_ON), pItem->Which());
    CPPUNIT_ASSERT(dynamic_cast<SfxBoolItem*>(pItem.get())->GetValue());
    pView1->GetViewFrame().GetBindings().QueryState(FN_TRACK_CHANGES_IN_THIS_VIEW, pItem);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(FN_TRACK_CHANGES_IN_THIS_VIEW), pItem->Which());
    CPPUNIT_ASSERT(!dynamic_cast<SfxBoolItem*>(pItem.get())->GetValue());
    pView1->GetViewFrame().GetBindings().QueryState(FN_TRACK_CHANGES_IN_ALL_VIEWS, pItem);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(FN_TRACK_CHANGES_IN_ALL_VIEWS), pItem->Which());
    CPPUNIT_ASSERT(dynamic_cast<SfxBoolItem*>(pItem.get())->GetValue());
    pView2->GetViewFrame().GetBindings().QueryState(FN_REDLINE_ON, pItem);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(FN_REDLINE_ON), pItem->Which());
    CPPUNIT_ASSERT(dynamic_cast<SfxBoolItem*>(pItem.get())->GetValue());
    pView2->GetViewFrame().GetBindings().QueryState(FN_TRACK_CHANGES_IN_THIS_VIEW, pItem);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(FN_TRACK_CHANGES_IN_THIS_VIEW), pItem->Which());
    CPPUNIT_ASSERT(!dynamic_cast<SfxBoolItem*>(pItem.get())->GetValue());
    pView2->GetViewFrame().GetBindings().QueryState(FN_TRACK_CHANGES_IN_ALL_VIEWS, pItem);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(FN_TRACK_CHANGES_IN_ALL_VIEWS), pItem->Which());
    CPPUNIT_ASSERT(dynamic_cast<SfxBoolItem*>(pItem.get())->GetValue());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testControlCodesCursor)
{
    // Given a document with hidden formatting marks:
    SwXTextDocument* pXTextDocument = createDoc();
    CPPUNIT_ASSERT(pXTextDocument);
    SwTestViewCallback aView1;
    aView1.m_bCursorVisible = false;

    // When showing formatting marks:
    dispatchCommand(mxComponent, u".uno:ControlCodes"_ustr, {});

    // Then make sure this doesn't result in a COKitCallbackType::CURSOR_VISIBLE callback:
    // Without the accompanying fix in place, this test would have failed, the view jumped to the
    // cursor when showing formatting marks.
    CPPUNIT_ASSERT(!aView1.m_bCursorVisible);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTrackChangesInsertUndo)
{
    // Given a document with 2 views, first view enables redline record for that view only:
    SwXTextDocument* pXTextDocument = createDoc();
    CPPUNIT_ASSERT(pXTextDocument);
    SwTestViewCallback aView1;
    int nView1 = KitHelper::getCurrentView();
    SwView* pView1 = pXTextDocument->GetDocShell()->GetView();
    SwWrtShell* pWrtShell1 = pXTextDocument->GetDocShell()->GetWrtShell();
    KitHelper::createView();
    SwTestViewCallback aView2;
    KitHelper::setView(nView1);
    comphelper::dispatchCommand(u".uno:TrackChangesInThisView"_ustr, {});

    // When typing and undoing:
    pWrtShell1->Insert(u"A"_ustr);
    pWrtShell1->Undo();

    // Then make sure the record mode doesn't change:
    std::unique_ptr<SfxPoolItem> pItem;
    pView1->GetViewFrame().GetBindings().QueryState(FN_TRACK_CHANGES_IN_THIS_VIEW, pItem);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(FN_TRACK_CHANGES_IN_THIS_VIEW), pItem->Which());
    // Without the accompanying fix in place, this test would have failed, undo changed "this view"
    // record mode to "all views", which is unexpected.
    CPPUNIT_ASSERT(dynamic_cast<SfxBoolItem*>(pItem.get())->GetValue());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testCommentsOnLoad)
{
    // Given a document of 3 pages, with a small enough visible area that document load doesn't lay
    // out the entire document:
    awt::Rectangle aVisibleArea{ 0, 0, 12240, 15840 };
    comphelper::COKit::setInitialClientVisibleArea(aVisibleArea);
    comphelper::ScopeGuard g([] { comphelper::COKit::setInitialClientVisibleArea({}); });
    OUString aURL = createFileURL(u"comments-on-load.docx");
    loadFromURL(aURL);
    SwXTextDocument* pXTextDocument = getSwTextDoc();
    SwTestViewCallback aView;
    tools::JsonWriter aWriter;

    // When getting the list of comments from the document + listening for notifications from idle
    // layout:
    pXTextDocument->getPostIts(aWriter);
    Scheduler::ProcessEventsToIdle();

    // Then make sure that:
    // 1) We test the interesting scenario, so getPostIts() reports 0 comments and
    // 2) A callback is emitted to notify about the comment on the last page once user events are
    // processed.
    OString aPostIts = aWriter.finishAndGetAsOString();
    std::stringstream aStream(aPostIts.getStr());
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    size_t nCommentCount = aTree.get_child("comments").size();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0), nCommentCount);
    CPPUNIT_ASSERT_EQUAL(1, aView.m_nCommentCallbackCount);
    // Without the accompanying fix in place, this test would have failed with:
    // uncaught exception of type std::exception (or derived).
    // - No such node (action)
    // i.e. there was no notification about the comment that was positioned by the user event,
    // seemingly the comment was load on load (it was there, but not visible).
    auto aAction = aView.m_aComment.get_child("action").get_value<std::string>();
    CPPUNIT_ASSERT_EQUAL(std::string("Add"), aAction);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testSpellcheckVisibleArea)
{
    // Given a document with 3 pages, the first page is visible:
    OUString aURL = createFileURL(u"3pages.odt");
    UnoApiXmlTest::loadFromURL(aURL);
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    SwRootFrame* pLayout = pWrtShell->GetLayout();
    SwPageFrame* pPage1 = pLayout->GetLower()->DynCastPageFrame();
    pWrtShell->setKitVisibleArea(pPage1->getFrameArea().SVRect());
    pPage1->InvalidateAll();
    SwPageFrame* pPage2 = pPage1->GetNext()->DynCastPageFrame();
    pPage2->InvalidateAll();
    SwPageFrame* pPage3 = pPage2->GetNext()->DynCastPageFrame();
    pPage3->InvalidateAll();

    // When doing idle layout and it's interrupted:
    AnyInputCallback aAnyInput;
    pWrtShell->LayoutIdle();

    // Then make sure the visible area is spellchecked, but not the rest:
    CPPUNIT_ASSERT(!pPage1->IsInvalidSpelling());
    CPPUNIT_ASSERT(pPage2->IsInvalidSpelling());
    CPPUNIT_ASSERT(pPage3->IsInvalidSpelling());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testSpellcheckIdle)
{
    // Given a document with 3 pages, the first page is visible, spellcheck is only done for the
    // visible page:
    OUString aURL = createFileURL(u"3pages.odt");
    UnoApiXmlTest::loadFromURL(aURL);
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    SwRootFrame* pLayout = pWrtShell->GetLayout();
    SwPageFrame* pPage1 = pLayout->GetLower()->DynCastPageFrame();
    pWrtShell->setKitVisibleArea(pPage1->getFrameArea().SVRect());
    SwPageFrame* pPage2 = pPage1->GetNext()->DynCastPageFrame();
    SwPageFrame* pPage3 = pPage2->GetNext()->DynCastPageFrame();
    pWrtShell->LayoutIdle();
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!pPage1->IsInvalidSpelling());
    CPPUNIT_ASSERT(!pPage2->IsInvalidSpelling());
    CPPUNIT_ASSERT(!pPage3->IsInvalidSpelling());
    for (SwPageFrame* pPage : { pPage2, pPage3 })
    {
        SwContentFrame* pContent = pPage->ContainsContent();
        while (pContent && pPage->IsAnLower(pContent))
        {
            if (pContent->IsTextFrame())
            {
                SwTextFrame* pTextFrame = static_cast<SwTextFrame*>(pContent);
                if (SwTextNode* pNode = pTextFrame->GetTextNodeFirst())
                    pNode->SetWrongDirty(sw::WrongState::TODO);
            }
            pContent = pContent->GetNextContentFrame();
        }
        pPage->InvalidateSpelling();
    }
    CPPUNIT_ASSERT(pPage2->IsInvalidSpelling());
    CPPUNIT_ASSERT(pPage3->IsInvalidSpelling());

    // When doing idle layout and and the anyInput callback wants to interrupt:
    AnyInputCallback aAnyInput;
    pWrtShell->LayoutIdle();

    // Then make sure spellcheck is avoided for non-visible pages:
    // Without the fix in place, async layout did spellcheck for all pages.
    CPPUNIT_ASSERT(pPage2->IsInvalidSpelling());
    CPPUNIT_ASSERT(pPage3->IsInvalidSpelling());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testIdleLayoutShape)
{
    // Given a loaded document with a defined viewport:
    awt::Rectangle aVisibleArea{ 0, 0, 12240, 15840 };
    comphelper::COKit::setInitialClientVisibleArea(aVisibleArea);
    comphelper::ScopeGuard g([] { comphelper::COKit::setInitialClientVisibleArea({}); });
    OUString aURL = createFileURL(u"3pages-shape.odt");
    UnoApiXmlTest::loadFromURL(aURL);

    // When doing idle layout:
    AnyInputCallback aAnyInput;
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    pWrtShell->LayoutIdle();

    // Then make sure that the draw task started during idle layout has no high priority, either:
    SdrPaintView* pDrawView = pWrtShell->Imp()->GetDrawView();
    CPPUNIT_ASSERT(pDrawView);
    const Idle& rDrawIdle = pDrawView->GetComeBackIdle();
    CPPUNIT_ASSERT(rDrawIdle.IsActive());
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected greater than: 4
    // - Actual  : 4
    // i.e. the priority was TaskPriority::REPAINT instead of TaskPriority::DEFAULT_IDLE.
    CPPUNIT_ASSERT_GREATER(TaskPriority::REPAINT, rDrawIdle.GetPriority());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testIdleLayoutPageDelete)
{
    // Given a document with 2 pages, cursor is after the page break:
    createSwDoc();
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    pWrtShell->Insert(u"x"_ustr);
    pWrtShell->InsertPageBreak();
    SwRootFrame* pLayout = pWrtShell->GetLayout();
    sal_uInt16 nLastPage = pLayout->GetLastPage()->GetPhyPageNum();
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(2), nLastPage);

    // When deleting the page break, mutating the page count:
    pWrtShell->DelLeft();

    // Then make sure the bindings (status bar, etc) is updated with an idle VCL task:
    nLastPage = pLayout->GetLastPage()->GetPhyPageNum();
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(1), nLastPage);
    SfxViewFrame& rFrame = pWrtShell->GetView().GetViewFrame();
    Timer& rBindingsTimer = rFrame.GetBindings().GetTimer();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected greater than: 4
    // - Actual  : 2
    // i.e. the priority was TaskPriority::HIGH_IDLE instead of TaskPriority::DEFAULT_IDLE.
    CPPUNIT_ASSERT_GREATER(TaskPriority::REPAINT, rBindingsTimer.GetPriority());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testBlockedCommandSlotState)
{
    createDoc();

    SfxViewShell* pViewShell = SfxViewShell::Current();
    CPPUNIT_ASSERT(pViewShell);
    SfxDispatcher* pDispatcher = pViewShell->GetViewFrame().GetDispatcher();
    CPPUNIT_ASSERT(pDispatcher);

    // Query the state of .uno:Bold before blocking — should be enabled
    SfxPoolItemHolder aResult;
    SfxItemState eState = pDispatcher->QueryState(SID_ATTR_CHAR_WEIGHT, aResult);
    CPPUNIT_ASSERT(eState != SfxItemState::DISABLED);

    // Block .uno:Bold
    int nViewId = KitHelper::getView(*pViewShell);
    KitHelper::setBlockedCommandList(nViewId, ".uno:Bold");

    // Query the state of .uno:Bold after blocking — should be disabled
    eState = pDispatcher->QueryState(SID_ATTR_CHAR_WEIGHT, aResult);
    CPPUNIT_ASSERT_EQUAL(SfxItemState::DISABLED, eState);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testBlockedCommandWithArguments)
{
    // Given a view where the command with arguments switches recording on and off:
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = pXTextDocument->GetDocShell()->GetWrtShell();
    cpo::uno::Reference<frame::XController> xController = pXTextDocument->getCurrentController();
    // A blocked command never reports that it finished, so these dispatches do not wait for it.
    auto dispatch = [&xController](const OUString& rCommand) {
        comphelper::dispatchCommand(rCommand, xController, {});
    };
    dispatch(u".uno:TrackChanges?TrackChanges:bool=true"_ustr);
    CPPUNIT_ASSERT(pWrtShell->GetViewOptions()->IsRedlineRecordingOn());
    dispatch(u".uno:TrackChanges?TrackChanges:bool=false"_ustr);
    CPPUNIT_ASSERT(!pWrtShell->GetViewOptions()->IsRedlineRecordingOn());

    // When .uno:TrackChanges is blocked for that view:
    KitHelper::setBlockedCommandList(KitHelper::getCurrentView(), ".uno:TrackChanges");

    // Then the command with arguments does not turn recording on:
    dispatch(u".uno:TrackChanges?TrackChanges:bool=true"_ustr);
    // Without the accompanying fix in place, this test would have failed, the arguments after '?'
    // made the command miss the blocked list.
    CPPUNIT_ASSERT(!pWrtShell->GetViewOptions()->IsRedlineRecordingOn());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testBlockedCommandEntryWithArguments)
{
    // Given a view where only the form that turns recording off is blocked:
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = pXTextDocument->GetDocShell()->GetWrtShell();
    cpo::uno::Reference<frame::XController> xController = pXTextDocument->getCurrentController();
    // A blocked command never reports that it finished, so these dispatches do not wait for it.
    auto dispatch = [&xController](const OUString& rCommand) {
        comphelper::dispatchCommand(rCommand, xController, {});
    };
    KitHelper::setBlockedCommandList(KitHelper::getCurrentView(),
                                     ".uno:TrackChanges?TrackChanges:bool=false");

    // When turning recording on and then off:
    dispatch(u".uno:TrackChanges?TrackChanges:bool=true"_ustr);
    CPPUNIT_ASSERT(pWrtShell->GetViewOptions()->IsRedlineRecordingOn());
    dispatch(u".uno:TrackChanges?TrackChanges:bool=false"_ustr);

    // Then only the listed form is blocked, so recording stays on:
    CPPUNIT_ASSERT(pWrtShell->GetViewOptions()->IsRedlineRecordingOn());
}
CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testImageBulletRemoteNotFetched)
{
    // text:list-level-style-image with a remote xlink:href must not fetch
    // the URL during paint when link updates are not allowed.
    comphelper::COKit::setActive(false);

    cpo::uno::Sequence<beans::PropertyValue> aParams = {
        comphelper::makePropertyValue(u"UpdateDocMode"_ustr,
                                      sal_Int16(css::document::UpdateDocMode::NO_UPDATE)),
    };
    loadWithParams(createFileURL(u"image-bullet-link.fodt"), aParams);

    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();

    // the bullet image link should be registered in the link manager
    sfx2::LinkManager& rLinkMgr
        = pDocShell->GetDoc()->getIDocumentLinksAdministration().GetLinkManager();
    CPPUNIT_ASSERT_MESSAGE("bullet image link should be registered", !rLinkMgr.GetLinks().empty());

    pWrtShell->CalcLayout();

    // render through SwViewShell::Paint which exercises the full text paint
    // path including SwGrfNumPortion::Paint -> DrawGraphic -> lcl_DrawGraphic.
    // The getUserAllowsLinkUpdate guard blocks the fetch.
    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetOutputSizePixel(Size(1024, 1024));
    static_cast<SwViewShell*>(pWrtShell)->Paint(
        *pDevice, tools::Rectangle(Point(0, 0), pWrtShell->GetLayout()->getFrameArea().SSize()));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testBackgroundImageRemoteNotFetched)
{
    // style:background-image with a remote xlink:href must not fetch
    // the URL during paint when link updates are not allowed.
    comphelper::COKit::setActive(false);

    cpo::uno::Sequence<beans::PropertyValue> aParams = {
        comphelper::makePropertyValue(u"UpdateDocMode"_ustr,
                                      sal_Int16(css::document::UpdateDocMode::NO_UPDATE)),
    };
    loadWithParams(createFileURL(u"background-image-link.fodt"), aParams);

    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();

    // the background image link should be registered in the link manager
    sfx2::LinkManager& rLinkMgr
        = pDocShell->GetDoc()->getIDocumentLinksAdministration().GetLinkManager();
    CPPUNIT_ASSERT_MESSAGE("background image link should be registered",
                           !rLinkMgr.GetLinks().empty());

    pWrtShell->CalcLayout();

    // render through SwViewShell::Paint which exercises the fill attribute
    // rendering path via createNewSdrFillGraphicAttribute.
    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetOutputSizePixel(Size(1024, 1024));
    static_cast<SwViewShell*>(pWrtShell)->Paint(
        *pDevice, tools::Rectangle(Point(0, 0), pWrtShell->GetLayout()->getFrameArea().SSize()));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testParagraphStyleBackgroundImageRemoteNotFetched)
{
    // style:background-image on a named paragraph style (office:styles, not
    // an autostyle) with a remote xlink:href, shared by multiple paragraphs,
    // must not fetch the URL during paint when link updates are not allowed.
    comphelper::COKit::setActive(false);

    cpo::uno::Sequence<beans::PropertyValue> aParams = {
        comphelper::makePropertyValue(u"UpdateDocMode"_ustr,
                                      sal_Int16(css::document::UpdateDocMode::NO_UPDATE)),
    };
    loadWithParams(createFileURL(u"paragraph-style-background-link.fodt"), aParams);

    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();

    sfx2::LinkManager& rLinkMgr
        = pDocShell->GetDoc()->getIDocumentLinksAdministration().GetLinkManager();
    CPPUNIT_ASSERT_MESSAGE("paragraph-style background image link should be registered",
                           !rLinkMgr.GetLinks().empty());

    pWrtShell->CalcLayout();

    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetOutputSizePixel(Size(1024, 1024));
    static_cast<SwViewShell*>(pWrtShell)->Paint(
        *pDevice, tools::Rectangle(Point(0, 0), pWrtShell->GetLayout()->getFrameArea().SSize()));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testParagraphStyleDeleteReleasesBackgroundImageLink)
{
    // Deleting the paragraph style that carries the remote background must
    // drop the style's entry from the link manager, so Edit > Links no
    // longer offers a link whose target style is gone.
    comphelper::COKit::setActive(false);

    cpo::uno::Sequence<beans::PropertyValue> aParams = {
        comphelper::makePropertyValue(u"UpdateDocMode"_ustr,
                                      sal_Int16(css::document::UpdateDocMode::NO_UPDATE)),
    };
    loadWithParams(createFileURL(u"paragraph-style-background-link.fodt"), aParams);

    SwDocShell* pDocShell = getSwDocShell();
    sfx2::LinkManager& rLinkMgr
        = pDocShell->GetDoc()->getIDocumentLinksAdministration().GetLinkManager();
    CPPUNIT_ASSERT_MESSAGE("paragraph-style background image link should be registered",
                           !rLinkMgr.GetLinks().empty());

    uno::Reference<style::XStyleFamiliesSupplier> xSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<style::XStyleFamily> xParaStyles(
        xSupplier->getStyleFamilies()->getStyleFamilyByName(u"ParagraphStyles"_ustr));
    xParaStyles->removeByName(u"LinkBackground"_ustr);

    CPPUNIT_ASSERT_MESSAGE("deleting the style should release its link",
                           rLinkMgr.GetLinks().empty());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testParagraphDeleteReleasesBackgroundImageLink)
{
    // Joining away a paragraph with its own remote background must drop that
    // paragraph's entry from the link manager once the undo history no
    // longer keeps the deleted paragraph alive.
    comphelper::COKit::setActive(false);

    cpo::uno::Sequence<beans::PropertyValue> aParams = {
        comphelper::makePropertyValue(u"UpdateDocMode"_ustr,
                                      sal_Int16(css::document::UpdateDocMode::NO_UPDATE)),
    };
    loadWithParams(createFileURL(u"two-paragraph-background-links.fodt"), aParams);

    SwDocShell* pDocShell = getSwDocShell();
    sfx2::LinkManager& rLinkMgr
        = pDocShell->GetDoc()->getIDocumentLinksAdministration().GetLinkManager();
    CPPUNIT_ASSERT_EQUAL(size_t(2), rLinkMgr.GetLinks().size());

    // forward-delete at the end of the first paragraph joins the second
    // paragraph into it
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->EndPara();
    pWrtShell->DelRight();

    // the deleted paragraph may survive in the undo history and keep its
    // link until the history lets go of it
    pDocShell->GetDoc()->GetIDocumentUndoRedo().DelAllUndoObj();

    CPPUNIT_ASSERT_EQUAL(size_t(1), rLinkMgr.GetLinks().size());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testBackgroundImageLinkSurvivesUpdate)
{
    // Resolving a paragraph's remote background must write the graphic back
    // to that paragraph and keep the link registered, like the resolved
    // drawing-layer links, so Edit > Links can still update or break it.
    comphelper::COKit::setActive(false);

    cpo::uno::Sequence<beans::PropertyValue> aParams = {
        comphelper::makePropertyValue(u"UpdateDocMode"_ustr,
                                      sal_Int16(css::document::UpdateDocMode::NO_UPDATE)),
    };
    loadWithParams(createFileURL(u"two-paragraph-background-links.fodt"), aParams);

    SwDocShell* pDocShell = getSwDocShell();
    sfx2::LinkManager& rLinkMgr
        = pDocShell->GetDoc()->getIDocumentLinksAdministration().GetLinkManager();
    CPPUNIT_ASSERT_EQUAL(size_t(2), rLinkMgr.GetLinks().size());

    // deliver a locally loadable graphic to both links, standing in for the
    // arrival of the remote data
    cpo::uno::Any aFetched(createFileURL(u"fill.png"));
    rLinkMgr.GetLinks()[0]->DataChanged(u"image/png"_ustr, aFetched);
    rLinkMgr.GetLinks()[1]->DataChanged(u"image/png"_ustr, aFetched);

    CPPUNIT_ASSERT_EQUAL(size_t(2), rLinkMgr.GetLinks().size());

    // the write-back resolved both paragraphs' items
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    pWrtShell->SttEndDoc(/*bStt=*/true);
    SwTextNode* pFirst = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    CPPUNIT_ASSERT(pFirst);
    const XFillBitmapItem* pItem = pFirst->GetSwAttrSet().GetItemIfSet(XATTR_FILLBITMAP, false);
    CPPUNIT_ASSERT(pItem);
    CPPUNIT_ASSERT(getDeferredOriginURL(*pItem).isEmpty());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testPageBackgroundImageRemoteNotFetched)
{
    // style:background-image on a page style with a remote xlink:href must
    // not fetch the URL during paint when link updates are not allowed.
    comphelper::COKit::setActive(false);

    cpo::uno::Sequence<beans::PropertyValue> aParams = {
        comphelper::makePropertyValue(u"UpdateDocMode"_ustr,
                                      sal_Int16(css::document::UpdateDocMode::NO_UPDATE)),
    };
    loadWithParams(createFileURL(u"page-background-link.fodt"), aParams);

    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();

    pWrtShell->CalcLayout();

    // render through SwViewShell::Paint
    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetOutputSizePixel(Size(1024, 1024));
    static_cast<SwViewShell*>(pWrtShell)->Paint(
        *pDevice, tools::Rectangle(Point(0, 0), pWrtShell->GetLayout()->getFrameArea().SSize()));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testShapeFillRemoteNotFetched)
{
    // draw:fill-image with a remote URL on a shape must not fetch
    // the URL during paint when link updates are not allowed.
    comphelper::COKit::setActive(false);

    cpo::uno::Sequence<beans::PropertyValue> aParams = {
        comphelper::makePropertyValue(u"UpdateDocMode"_ustr,
                                      sal_Int16(css::document::UpdateDocMode::NO_UPDATE)),
    };
    loadWithParams(createFileURL(u"shape-fill-link.fodt"), aParams);

    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();

    pWrtShell->CalcLayout();

    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetOutputSizePixel(Size(1024, 1024));
    static_cast<SwViewShell*>(pWrtShell)->Paint(
        *pDevice, tools::Rectangle(Point(0, 0), pWrtShell->GetLayout()->getFrameArea().SSize()));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testFormImageRemoteNotFetched)
{
    // Form image button with a remote ImageURL must not fetch the
    // URL during import when link updates are not allowed. The
    // ImageURL property is skipped in elementimport.cxx and deferred
    // until the user allows link updates.
    comphelper::COKit::setActive(false);

    cpo::uno::Sequence<beans::PropertyValue> aParams = {
        comphelper::makePropertyValue(u"UpdateDocMode"_ustr,
                                      sal_Int16(css::document::UpdateDocMode::NO_UPDATE)),
    };
    loadWithParams(createFileURL(u"form-image-link.fodt"), aParams);

    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();

    pWrtShell->CalcLayout();

    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetOutputSizePixel(Size(1024, 1024));
    static_cast<SwViewShell*>(pWrtShell)->Paint(
        *pDevice, tools::Rectangle(Point(0, 0), pWrtShell->GetLayout()->getFrameArea().SSize()));
}

// Inserts a comment, turns on change recording and deletes the comment, so the deletion is only
// recorded as a redline. Returns the post-it id of the comment.
sal_uInt32 recordCommentDeletion(SwPostItMgr* pPostItMgr, SwTestViewCallback& rView)
{
    comphelper::dispatchCommand(u".uno:InsertAnnotation"_ustr,
                                comphelper::InitPropertySequence({
                                    { u"Text"_ustr, cpo::uno::Any(u"a comment"_ustr) },
                                    { u"Author"_ustr, cpo::uno::Any(u"Author"_ustr) },
                                }));
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(size_t(1), pPostItMgr->GetPostItFields().size());
    const SwPostItField* pPostItField = static_cast<const SwPostItField*>(
        pPostItMgr->GetPostItFields()[0]->GetFormatField().GetField());
    sal_uInt32 nPostItId = pPostItField->GetPostItId();

    comphelper::dispatchCommand(u".uno:TrackChanges"_ustr, {});
    comphelper::dispatchCommand(u".uno:DeleteComment"_ustr,
                                comphelper::InitPropertySequence({
                                    { u"Id"_ustr, cpo::uno::Any(OUString::number(nPostItId)) },
                                }));
    Scheduler::ProcessEventsToIdle();
    // The client is told to render the comment as pending deletion instead of removing it.
    CPPUNIT_ASSERT_EQUAL(std::string("Modify"),
                         rView.m_aComment.get_child("action").get_value<std::string>());
    CPPUNIT_ASSERT_EQUAL(static_cast<int>(SwPostItHelper::DELETED),
                         rView.m_aComment.get_child("layoutStatus").get_value<int>());
    return nPostItId;
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTrackedCommentDeletionAccept)
{
    // Accepting the recorded deletion of a comment removes the comment from the document and
    // tells the client to remove it.
    createDoc("dummy.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    SwTestViewCallback aView;
    pWrtShell->Insert(u"word"_ustr);
    SwPostItMgr* pPostItMgr = getSwDocShell()->GetView()->GetPostItMgr();
    CPPUNIT_ASSERT(pPostItMgr);

    sal_uInt32 nPostItId = recordCommentDeletion(pPostItMgr, aView);

    // The comment is still part of the document while the deletion is pending.
    CPPUNIT_ASSERT_EQUAL(size_t(1), pPostItMgr->GetPostItFields().size());
    CPPUNIT_ASSERT_EQUAL(SwPostItHelper::SwLayoutStatus::DELETED,
                         pPostItMgr->GetPostItFields()[0]->mLayoutStatus);

    int nCallbacks = aView.m_nCommentCallbackCount;
    comphelper::dispatchCommand(u".uno:AcceptAllTrackedChanges"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    // Without the accompanying fix in place, this test would have failed: no comment callback
    // arrived at all, so the client kept showing the removed comment.
    CPPUNIT_ASSERT_EQUAL(size_t(0), pPostItMgr->GetPostItFields().size());
    CPPUNIT_ASSERT(aView.m_nCommentCallbackCount > nCallbacks);
    CPPUNIT_ASSERT_EQUAL(std::string("Remove"),
                         aView.m_aComment.get_child("action").get_value<std::string>());
    CPPUNIT_ASSERT_EQUAL(nPostItId, aView.m_aComment.get_child("id").get_value<sal_uInt32>());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTrackedCommentDeletionReject)
{
    // Rejecting the recorded deletion of a comment keeps the comment and tells the client that
    // the comment no longer counts as deleted.
    createDoc("dummy.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    SwTestViewCallback aView;
    pWrtShell->Insert(u"word"_ustr);
    SwPostItMgr* pPostItMgr = getSwDocShell()->GetView()->GetPostItMgr();
    CPPUNIT_ASSERT(pPostItMgr);

    sal_uInt32 nPostItId = recordCommentDeletion(pPostItMgr, aView);
    CPPUNIT_ASSERT_EQUAL(size_t(1), pPostItMgr->GetPostItFields().size());

    comphelper::dispatchCommand(u".uno:RejectAllTrackedChanges"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    // The comment survives the rejection.
    CPPUNIT_ASSERT_EQUAL(size_t(1), pPostItMgr->GetPostItFields().size());
    // The client is told the comment is visible again: a Modify callback carries a layout
    // status that is no longer DELETED.
    CPPUNIT_ASSERT_EQUAL(std::string("Modify"),
                         aView.m_aComment.get_child("action").get_value<std::string>());
    CPPUNIT_ASSERT_EQUAL(nPostItId, aView.m_aComment.get_child("id").get_value<sal_uInt32>());
    CPPUNIT_ASSERT(aView.m_aComment.get_child("layoutStatus").get_value<int>()
                   != static_cast<int>(SwPostItHelper::DELETED));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testOpenComment)
{
    // Given "First paragraph", then "Before <comment>after.":
    createDoc("a11y-comment.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    SwTestViewCallback aView;
    Scheduler::ProcessEventsToIdle();

    // When opening a comment with no comment right of the caret:
    int nCallbacks = aView.m_nCommentCallbackCount;
    comphelper::dispatchCommand(u".uno:OpenComment"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    // Then no comment callback is emitted:
    CPPUNIT_ASSERT_EQUAL(nCallbacks, aView.m_nCommentCallbackCount);

    // And when opening the comment right of the caret:
    pWrtShell->Down(/*bSelect=*/false);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 7, /*bBasicCall=*/false);
    auto pPostIt = dynamic_cast<const SwPostItField*>(pWrtShell->GetCurField());
    CPPUNIT_ASSERT(pPostIt);
    comphelper::dispatchCommand(u".uno:OpenComment"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    // Then a Focus callback for that comment is emitted:
    // Without the fix, there was no such command.
    CPPUNIT_ASSERT_EQUAL(nCallbacks + 1, aView.m_nCommentCallbackCount);
    CPPUNIT_ASSERT_EQUAL(std::string("Focus"),
                         aView.m_aComment.get_child("action").get_value<std::string>());
    CPPUNIT_ASSERT_EQUAL(pPostIt->GetPostItId(),
                         aView.m_aComment.get_child("id").get_value<sal_uInt32>());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testOpenCommentKey)
{
    // Given the caret right before a comment anchor:
    SwXTextDocument* pXTextDocument = createDoc("a11y-comment.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    SwTestViewCallback aView;
    pWrtShell->Down(/*bSelect=*/false);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 7, /*bBasicCall=*/false);
    auto pPostIt = dynamic_cast<const SwPostItField*>(pWrtShell->GetCurField());
    CPPUNIT_ASSERT(pPostIt);
    Scheduler::ProcessEventsToIdle();
    int nCallbacks = aView.m_nCommentCallbackCount;

    // When pressing Alt+F12:
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_F12 | KEY_MOD2);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_F12 | KEY_MOD2);
    Scheduler::ProcessEventsToIdle();

    // Then a Focus callback for that comment is emitted:
    // Without the fix, Alt+F12 had no binding.
    CPPUNIT_ASSERT_EQUAL(nCallbacks + 1, aView.m_nCommentCallbackCount);
    CPPUNIT_ASSERT_EQUAL(std::string("Focus"),
                         aView.m_aComment.get_child("action").get_value<std::string>());
    CPPUNIT_ASSERT_EQUAL(pPostIt->GetPostItId(),
                         aView.m_aComment.get_child("id").get_value<sal_uInt32>());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testCommentJumpKeys)
{
    // Given a comment by Alice, then one by Bob, after the first paragraph:
    SwXTextDocument* pXTextDocument = createDoc("a11y-comment.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    auto pressKey = [pXTextDocument](int nKey) {
        pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, nKey);
        pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, nKey);
        Scheduler::ProcessEventsToIdle();
    };
    auto getAuthor = [pWrtShell]() {
        auto pPostIt = dynamic_cast<const SwPostItField*>(pWrtShell->GetCurField());
        return pPostIt ? pPostIt->GetPar1() : OUString();
    };

    // When pressing Ctrl+Alt+PageDown:
    pressKey(KEY_PAGEDOWN | KEY_MOD1 | KEY_MOD2);

    // Then the caret goes to the first comment:
    CPPUNIT_ASSERT_EQUAL(u"Alice"_ustr, getAuthor());

    // And when pressing Ctrl+Alt+Shift+PageDown:
    pressKey(KEY_PAGEDOWN | KEY_MOD1 | KEY_MOD2 | KEY_SHIFT);

    // Then the caret stays:
    // Without the fix, it went to the next comment, as for Ctrl+Alt+PageDown.
    CPPUNIT_ASSERT_EQUAL(u"Alice"_ustr, getAuthor());

    // And Ctrl+Alt+PageDown and Ctrl+Alt+PageUp go to the next and the previous comment:
    pressKey(KEY_PAGEDOWN | KEY_MOD1 | KEY_MOD2);
    CPPUNIT_ASSERT_EQUAL(u"Bob"_ustr, getAuthor());
    pressKey(KEY_PAGEUP | KEY_MOD1 | KEY_MOD2);
    CPPUNIT_ASSERT_EQUAL(u"Alice"_ustr, getAuthor());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTrackedChangeJumpKeys)
{
    // Given "Keep fresh and lazy then warm end." after the first paragraph, with three changes:
    SwXTextDocument* pXTextDocument = createDoc("a11y-tracked-changes.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    auto pressKey = [pXTextDocument](int nKey) {
        pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, nKey);
        pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, nKey);
        Scheduler::ProcessEventsToIdle();
    };
    // the selected range of the paragraph, as "start-end"
    auto getSelection = [pWrtShell]() -> OUString {
        const SwPaM* pCursor = pWrtShell->GetCursor();
        return OUString::number(pCursor->Start()->GetContentIndex()) + "-"
               + OUString::number(pCursor->End()->GetContentIndex());
    };

    // When pressing Ctrl+Alt+Shift+PageDown:
    pressKey(KEY_PAGEDOWN | KEY_MOD1 | KEY_MOD2 | KEY_SHIFT);

    // Then the first change, the insertion of "fresh", is selected:
    // Without the fix, the key had no binding.
    CPPUNIT_ASSERT_EQUAL(u"5-10"_ustr, getSelection());

    // And Ctrl+Alt+Shift+PageDown and Ctrl+Alt+Shift+PageUp go to the next and the previous change:
    pressKey(KEY_PAGEDOWN | KEY_MOD1 | KEY_MOD2 | KEY_SHIFT);
    CPPUNIT_ASSERT_EQUAL(u"15-20"_ustr, getSelection());
    pressKey(KEY_PAGEUP | KEY_MOD1 | KEY_MOD2 | KEY_SHIFT);
    CPPUNIT_ASSERT_EQUAL(u"5-10"_ustr, getSelection());
}

// The comment field of the single comment the document is expected to have.
const SwPostItField* getOnlyPostItField(SwPostItMgr& rPostItMgr)
{
    CPPUNIT_ASSERT_EQUAL(size_t(1), rPostItMgr.GetPostItFields().size());
    return static_cast<const SwPostItField*>(
        rPostItMgr.GetPostItFields()[0]->GetFormatField().GetField());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testUndoCommentDeletionAndTextChange)
{
    // Undoing the deletion of a comment and then the text change made before it brings the
    // comment back with its earlier text and tells the client about it.
    createDoc("dummy.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    SwTestViewCallback aView;
    pWrtShell->Insert(u"word"_ustr);
    SwPostItMgr* pPostItMgr = getSwDocShell()->GetView()->GetPostItMgr();
    CPPUNIT_ASSERT(pPostItMgr);

    comphelper::dispatchCommand(u".uno:InsertAnnotation"_ustr,
                                comphelper::InitPropertySequence({
                                    { u"Text"_ustr, cpo::uno::Any(u"first text"_ustr) },
                                    { u"Author"_ustr, cpo::uno::Any(u"Author"_ustr) },
                                }));
    Scheduler::ProcessEventsToIdle();
    sal_uInt32 nPostItId = getOnlyPostItField(*pPostItMgr)->GetPostItId();

    comphelper::dispatchCommand(u".uno:EditAnnotation"_ustr,
                                comphelper::InitPropertySequence({
                                    { u"Id"_ustr, cpo::uno::Any(OUString::number(nPostItId)) },
                                    { u"Text"_ustr, cpo::uno::Any(u"second text"_ustr) },
                                }));
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(u"second text"_ustr, getOnlyPostItField(*pPostItMgr)->GetPar2());

    comphelper::dispatchCommand(u".uno:DeleteComment"_ustr,
                                comphelper::InitPropertySequence({
                                    { u"Id"_ustr, cpo::uno::Any(OUString::number(nPostItId)) },
                                }));
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(size_t(0), pPostItMgr->GetPostItFields().size());

    // A comment is given its window when the layout runs, and the layout only runs once the
    // event queue is worked through. Both undo commands are sent before that happens, which is
    // what a client does when it undoes a whole run of comment work at once.
    comphelper::dispatchCommand(u".uno:Undo"_ustr, {});
    // The comment is back in the document but has no window yet, which is the state the second
    // undo works on.
    CPPUNIT_ASSERT_EQUAL(size_t(1), pPostItMgr->GetPostItFields().size());
    CPPUNIT_ASSERT(!pPostItMgr->GetPostItFields()[0]->mpPostIt);
    comphelper::dispatchCommand(u".uno:Undo"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT_EQUAL(u"first text"_ustr, getOnlyPostItField(*pPostItMgr)->GetPar2());
    // The comment that came back keeps the id it had, so the client can match it with the one it
    // was told to remove.
    CPPUNIT_ASSERT_EQUAL(nPostItId, getOnlyPostItField(*pPostItMgr)->GetPostItId());
    CPPUNIT_ASSERT_EQUAL(std::string("Add"),
                         aView.m_aComment.get_child("action").get_value<std::string>());
    CPPUNIT_ASSERT_EQUAL(nPostItId, aView.m_aComment.get_child("id").get_value<sal_uInt32>());
}

/// The rows of the menu that the dialog message rDialog sends to the client, or none when the
/// message is not a menu.
std::vector<std::string> jsdialogMenuRows(const OString& rDialog)
{
    std::stringstream aStream{ std::string(rDialog) };
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    std::vector<std::string> aRows;
    if (aTree.get<std::string>("type", "") != "dropdown")
        return aRows;
    std::function<void(const boost::property_tree::ptree&)> findRows
        = [&aRows, &findRows](const boost::property_tree::ptree& rNode) {
              if (const boost::optional<std::string> oRow = rNode.get_optional<std::string>("row"))
                  aRows.push_back(*oRow);
              for (const std::pair<const std::string, boost::property_tree::ptree>& rChild : rNode)
                  findRows(rChild.second);
          };
    findRows(aTree);
    return aRows;
}

/// Whether the dialog message rDialog is a menu with all the rows rRows.
bool isJSDialogMenuWith(const OString& rDialog, const std::vector<std::string>& rRows)
{
    const std::vector<std::string> aRows = jsdialogMenuRows(rDialog);
    return std::all_of(rRows.begin(), rRows.end(), [&aRows](const std::string& rRow) {
        return std::find(aRows.begin(), aRows.end(), rRow) != aRows.end();
    });
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testMasterDocNavigator)
{
    // Given a master document with its Navigator open, where the first linked section has its
    // file next to the document:
    createSwGlobalDoc("master-cached-sections.odm");
    getSwTextDoc()->initializeForTiledRendering({});
    SwTestViewCallback aView;
    SwView* pView = getSwDocShell()->GetView();
    pView->GetViewFrame().SetChildWindow(SID_NAVIGATOR, true);
    Scheduler::ProcessEventsToIdle();
    const OUString sKey
        = OUString::number(reinterpret_cast<sal_uInt64>(static_cast<SfxViewShell*>(pView)))
          + "navigator";

    // When the linked section is selected in the tree of the master document and Edit is
    // clicked, the way the client sends it:
    StringMap aSelect{ { u"cmd"_ustr, u"select"_ustr },
                       { u"data"_ustr, u"1"_ustr },
                       { u"type"_ustr, u"treeview"_ustr } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sKey, u"globaltree"_ustr, aSelect));
    StringMap aEdit{ { u"cmd"_ustr, u"click"_ustr },
                     { u"data"_ustr, u"edit"_ustr },
                     { u"type"_ustr, u"toolbox"_ustr } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sKey, u"global"_ustr, aEdit));
    Scheduler::ProcessEventsToIdle();

    // Then the view is asked to open the linked file, as the engine has nowhere to show it.
    // Without the fix in place, the tree of a master document was hidden and Edit tried to open
    // the file in a new frame.
    CPPUNIT_ASSERT(!aView.m_aOpenLinkedDocument.isEmpty());
    std::stringstream aStream{ std::string(aView.m_aOpenLinkedDocument) };
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    CPPUNIT_ASSERT(o3tl::ends_with(aTree.get<std::string>("url"), "/master-chapter.odt"));
    CPPUNIT_ASSERT_EQUAL(std::string("master-chapter.odt"), aTree.get<std::string>("id"));
    CPPUNIT_ASSERT_EQUAL(std::string("Present"), aTree.get<std::string>("section"));

    // When the Update menu of the toolbar is opened, then it is sent to the client instead of
    // waiting for a choice in the engine.
    aView.m_aJSDialogs.clear();
    StringMap aOpenMenu{ { u"cmd"_ustr, u"openmenu"_ustr },
                         { u"data"_ustr, u"update"_ustr },
                         { u"type"_ustr, u"toolbox"_ustr } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sKey, u"global"_ustr, aOpenMenu));
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(std::any_of(aView.m_aJSDialogs.begin(), aView.m_aJSDialogs.end(),
                               [](const OString& rDialog) {
                                   return isJSDialogMenuWith(rDialog, { "updateall" });
                               }));

    // When All is chosen in that menu, then the choice reaches that menu and is the consent to
    // update the links: the section shows its file.
    StringMap aChoose{ { u"cmd"_ustr, u"select"_ustr },
                       { u"data"_ustr, u"updateall"_ustr },
                       { u"type"_ustr, u"menu"_ustr } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sKey, u"__MENU__"_ustr, aChoose));
    Scheduler::ProcessEventsToIdle();
    uno::Reference<text::XTextSectionsSupplier> xSupplier(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<text::XTextContent> xSection(
        xSupplier->getTextSections()->getByName(u"Present"_ustr), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"Text of the chapter file"_ustr, xSection->getAnchor()->getString());
    // And the host is asked for fresh copies of every file, where it gave copies of them.
    CPPUNIT_ASSERT_EQUAL(1, aView.m_nRefreshLinkedFiles);
    std::stringstream aRefreshAll{ std::string(aView.m_aRefreshLinkedFiles) };
    boost::property_tree::ptree aRefreshAllTree;
    boost::property_tree::read_json(aRefreshAll, aRefreshAllTree);
    CPPUNIT_ASSERT(!aRefreshAllTree.get_child_optional("ids"));

    // When the selected section is updated, then the host is asked for a fresh copy of its file
    // only.
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sKey, u"globaltree"_ustr, aSelect));
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sKey, u"global"_ustr, aOpenMenu));
    Scheduler::ProcessEventsToIdle();
    StringMap aChooseSelection{ { u"cmd"_ustr, u"select"_ustr },
                                { u"data"_ustr, u"updatesel"_ustr },
                                { u"type"_ustr, u"menu"_ustr } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sKey, u"__MENU__"_ustr, aChooseSelection));
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(2, aView.m_nRefreshLinkedFiles);
    std::stringstream aRefreshOne{ std::string(aView.m_aRefreshLinkedFiles) };
    boost::property_tree::ptree aRefreshOneTree;
    boost::property_tree::read_json(aRefreshOne, aRefreshOneTree);
    const boost::property_tree::ptree& rIds = aRefreshOneTree.get_child("ids");
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rIds.size());
    CPPUNIT_ASSERT_EQUAL(std::string("master-chapter.odt"), rIds.front().second.data());

    // When the context menu of the tree is asked for, then it is sent to the client.
    aView.m_aJSDialogs.clear();
    StringMap aContext{ { u"cmd"_ustr, u"contextmenu"_ustr },
                        { u"data"_ustr, u"1"_ustr },
                        { u"type"_ustr, u"treeview"_ustr } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sKey, u"globaltree"_ustr, aContext));
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(std::any_of(aView.m_aJSDialogs.begin(), aView.m_aJSDialogs.end(),
                               [](const OString& rDialog) {
                                   return isJSDialogMenuWith(rDialog,
                                                             { "editcontent", "deleteentry" });
                               }));

    pView->GetViewFrame().SetChildWindow(SID_NAVIGATOR, false);
    Scheduler::ProcessEventsToIdle();
}

/// Opens the context menu of a row of the tree of the master document of the view, as the client
/// asks for it, and returns the menu that is sent.
OString openMasterDocContextMenu(const SwView* pView, SwTestViewCallback& rView, int nRow)
{
    const OUString sKey
        = OUString::number(reinterpret_cast<sal_uInt64>(static_cast<const SfxViewShell*>(pView)))
          + "navigator";
    rView.m_aJSDialogs.clear();
    StringMap aContext{ { u"cmd"_ustr, u"contextmenu"_ustr },
                        { u"data"_ustr, OUString::number(nRow) },
                        { u"type"_ustr, u"treeview"_ustr } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sKey, u"globaltree"_ustr, aContext));
    Scheduler::ProcessEventsToIdle();
    std::vector<OString>::const_iterator itMenu = std::find_if(
        rView.m_aJSDialogs.begin(), rView.m_aJSDialogs.end(), [](const OString& rDialog) {
            return isJSDialogMenuWith(rDialog, { "editcontent", "deleteentry" });
        });
    CPPUNIT_ASSERT_MESSAGE("no context menu sent", itMenu != rView.m_aJSDialogs.end());
    return *itMenu;
}

/// The name of the first entry of the tree of the master document, in the last tree sent.
std::string firstMasterDocTreeEntry(const SwTestViewCallback& rView)
{
    for (std::vector<OString>::const_reverse_iterator itDialog = rView.m_aJSDialogs.rbegin();
         itDialog != rView.m_aJSDialogs.rend(); ++itDialog)
    {
        std::stringstream aStream{ std::string(*itDialog) };
        boost::property_tree::ptree aTree;
        boost::property_tree::read_json(aStream, aTree);
        boost::optional<std::string> oFirstEntry;
        std::function<void(const boost::property_tree::ptree&)> findTree
            = [&oFirstEntry, &findTree](const boost::property_tree::ptree& rNode) {
                  const boost::optional<const boost::property_tree::ptree&> oEntries
                      = rNode.get_child_optional("entries");
                  if (rNode.get<std::string>("id", "") == "globaltree" && oEntries
                      && !oEntries->empty())
                  {
                      // The first column with text names the entry, after the one with its
                      // icon.
                      for (const std::pair<const std::string, boost::property_tree::ptree>&
                               rColumn : oEntries->front().second.get_child("columns"))
                      {
                          if (!oFirstEntry)
                              oFirstEntry = rColumn.second.get_optional<std::string>("text");
                      }
                  }
                  for (const std::pair<const std::string, boost::property_tree::ptree>& rChild :
                       rNode)
                      findTree(rChild.second);
              };
        findTree(aTree);
        if (oFirstEntry)
            return *oFirstEntry;
    }
    CPPUNIT_FAIL("no tree sent");
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testMasterDocNavigatorNamesTextByItsFirstWords)
{
    // An entry of text that a master document holds itself is named by the start of its text, so
    // entries of text can be told apart. Without the fix in place, every one was named "Text".
    createSwGlobalDoc("master-cached-sections.odm");
    getSwTextDoc()->initializeForTiledRendering({});
    SwTestViewCallback aView;
    SwView* pView = getSwDocShell()->GetView();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    // The tree is sent with the names it has when the Navigator opens.
    std::function<std::string()> openNavigator = [pView, &aView]() {
        if (pView->GetViewFrame().HasChildWindow(SID_NAVIGATOR))
        {
            pView->GetViewFrame().SetChildWindow(SID_NAVIGATOR, false);
            Scheduler::ProcessEventsToIdle();
        }
        aView.m_aJSDialogs.clear();
        pView->GetViewFrame().SetChildWindow(SID_NAVIGATOR, true);
        Scheduler::ProcessEventsToIdle();
        return firstMasterDocTreeEntry(aView);
    };
    // The text before the linked sections is one paragraph.
    CPPUNIT_ASSERT_EQUAL(std::string("Master"), openNavigator());

    // A table at the start of the text, with empty cells, leaves the name to the paragraph.
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->InsertTable(SwInsertTableOptions(SwInsertTableFlags::DefaultBorder, 0), 1, 1);
    CPPUNIT_ASSERT_EQUAL(std::string("Master"), openNavigator());

    // A long paragraph gives its start, cut at a word. The paragraph is below the table.
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->Down(/*bSelect=*/false);
    pWrtShell->EndPara();
    pWrtShell->Insert(u" is a book about the water cycle, how water moves between the oceans, the "
                      "air and the land, and why that matters to us all"_ustr);
    CPPUNIT_ASSERT_EQUAL(std::string("Master is a book about the water cycle, how water moves "
                                     "between the oceans, the air and the land,"),
                         openNavigator());

    // Text with no paragraph that has text is named by the kind of entry.
    pWrtShell->SttPara();
    pWrtShell->EndPara(/*bSelect=*/true);
    pWrtShell->DelRight();
    CPPUNIT_ASSERT_EQUAL(std::string("Text"), openNavigator());

    pView->GetViewFrame().SetChildWindow(SID_NAVIGATOR, false);
    Scheduler::ProcessEventsToIdle();
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testMasterDocNavigatorContextMenuIsForClickedEntry)
{
    // A right click in the client on a row of the tree of a master document opens the menu of
    // that row, also when another row is selected.
    createSwGlobalDoc("master-cached-sections.odm");
    getSwTextDoc()->initializeForTiledRendering({});
    SwTestViewCallback aView;
    SwView* pView = getSwDocShell()->GetView();
    pView->GetViewFrame().SetChildWindow(SID_NAVIGATOR, true);
    Scheduler::ProcessEventsToIdle();
    const OUString sKey
        = OUString::number(reinterpret_cast<sal_uInt64>(static_cast<SfxViewShell*>(pView)))
          + "navigator";
    // The first row is the text of the master document, the second one a linked section.
    StringMap aSelect{ { u"cmd"_ustr, u"select"_ustr },
                       { u"data"_ustr, u"0"_ustr },
                       { u"type"_ustr, u"treeview"_ustr } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sKey, u"globaltree"_ustr, aSelect));

    const OString aMenu = openMasterDocContextMenu(pView, aView, 1);

    // The menu offers to edit the link of the section. Without the fix in place, the menu was for
    // the row that was selected before, which links to no file.
    std::stringstream aStream{ std::string(aMenu) };
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    std::optional<bool> oEditLinkEnabled;
    std::function<void(const boost::property_tree::ptree&)> findEditLink
        = [&oEditLinkEnabled, &findEditLink](const boost::property_tree::ptree& rNode) {
              if (rNode.get<std::string>("row", "") == "editlink")
                  oEditLinkEnabled = rNode.get<bool>("enabled", true);
              for (const std::pair<const std::string, boost::property_tree::ptree>& rChild : rNode)
                  findEditLink(rChild.second);
          };
    findEditLink(aTree);
    CPPUNIT_ASSERT(oEditLinkEnabled.has_value());
    CPPUNIT_ASSERT(*oEditLinkEnabled);

    pView->GetViewFrame().SetChildWindow(SID_NAVIGATOR, false);
    Scheduler::ProcessEventsToIdle();
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testMasterDocNavigatorRelinksMovedFile)
{
    // The tree of a master document offers to link a section to its file where the host said the
    // file moved, for the view that the host told.
    createSwGlobalDoc("master-cached-sections.odm");
    getSwTextDoc()->initializeForTiledRendering({});
    SwTestViewCallback aView;
    SwView* pView = getSwDocShell()->GetView();
    pView->GetViewFrame().SetChildWindow(SID_NAVIGATOR, true);
    Scheduler::ProcessEventsToIdle();
    const OUString sKey
        = OUString::number(reinterpret_cast<sal_uInt64>(static_cast<SfxViewShell*>(pView)))
          + "navigator";
    // The second row of the tree is the linked section.
    std::function<bool()> offersRelink = [pView, &aView]() {
        return isJSDialogMenuWith(openMasterDocContextMenu(pView, aView, 1), { "relink" });
    };
    CPPUNIT_ASSERT(!offersRelink());

    getSwTextDoc()->setMovedLinkedFiles(u"{\"files\":[{\"id\":\"master-chapter.odt\","
                                        "\"path\":\"chapters/master-chapter.odt\"}]}"_ustr);
    CPPUNIT_ASSERT(offersRelink());

    // Another view, whose user may see other files on the storage, was told of no moved file.
    const int nView = KitHelper::getCurrentView();
    KitHelper::createView();
    getSwTextDoc()->initializeForTiledRendering({});
    SwTestViewCallback aOtherView;
    SwView* pOtherView = getSwDocShell()->GetView();
    pOtherView->GetViewFrame().SetChildWindow(SID_NAVIGATOR, true);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(
        !isJSDialogMenuWith(openMasterDocContextMenu(pOtherView, aOtherView, 1), { "relink" }));
    pOtherView->GetViewFrame().SetChildWindow(SID_NAVIGATOR, false);
    Scheduler::ProcessEventsToIdle();
    KitHelper::setView(nView);

    // Choosing the entry asks the host to link the section to where the file is now, which only
    // the host knows.
    CPPUNIT_ASSERT(offersRelink());
    StringMap aChoose{ { u"cmd"_ustr, u"select"_ustr },
                       { u"data"_ustr, u"relink"_ustr },
                       { u"type"_ustr, u"menu"_ustr } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sKey, u"__MENU__"_ustr, aChoose));
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!aView.m_aRefreshLinkedFiles.isEmpty());
    std::stringstream aStream{ std::string(aView.m_aRefreshLinkedFiles) };
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    const boost::property_tree::ptree& rIds = aTree.get_child("ids");
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rIds.size());
    CPPUNIT_ASSERT_EQUAL(std::string("master-chapter.odt"), rIds.front().second.data());
    CPPUNIT_ASSERT(aTree.get<bool>("moved", false));

    // An empty list says that no file moved any more.
    getSwTextDoc()->setMovedLinkedFiles(u"{\"files\":[]}"_ustr);
    CPPUNIT_ASSERT(!offersRelink());

    pView->GetViewFrame().SetChildWindow(SID_NAVIGATOR, false);
    Scheduler::ProcessEventsToIdle();
}

/// Opens the Insert menu of the toolbar of the Navigator of the view and returns what is sent.
std::vector<OString> openMasterDocInsertMenu(const SwView* pView, SwTestViewCallback& rView)
{
    const OUString sKey
        = OUString::number(reinterpret_cast<sal_uInt64>(static_cast<const SfxViewShell*>(pView)))
          + "navigator";
    rView.m_aJSDialogs.clear();
    StringMap aOpenMenu{ { u"cmd"_ustr, u"openmenu"_ustr },
                         { u"data"_ustr, u"insert"_ustr },
                         { u"type"_ustr, u"toolbox"_ustr } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sKey, u"global"_ustr, aOpenMenu));
    Scheduler::ProcessEventsToIdle();
    std::vector<OString> aMenus;
    std::copy_if(rView.m_aJSDialogs.begin(), rView.m_aJSDialogs.end(), std::back_inserter(aMenus),
                 [](const OString& rDialog) {
                     return rDialog.indexOf("\"dropdown\"") >= 0
                            && rDialog.indexOf("inserttext") >= 0;
                 });
    return aMenus;
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testMasterDocNavigatorShowsBrokenLink)
{
    // Given a master document with its Navigator open, where the file of the second linked
    // section is missing:
    createSwGlobalDoc("master-cached-sections.odm");
    getSwTextDoc()->initializeForTiledRendering({});
    SwTestViewCallback aView;
    SwView* pView = getSwDocShell()->GetView();
    pView->GetViewFrame().SetChildWindow(SID_NAVIGATOR, true);
    Scheduler::ProcessEventsToIdle();
    const OUString sKey
        = OUString::number(reinterpret_cast<sal_uInt64>(static_cast<SfxViewShell*>(pView)))
          + "navigator";
    std::function<void()> updateAll = [&sKey]() {
        StringMap aOpenMenu{ { u"cmd"_ustr, u"openmenu"_ustr },
                             { u"data"_ustr, u"update"_ustr },
                             { u"type"_ustr, u"toolbox"_ustr } };
        CPPUNIT_ASSERT(jsdialog::ExecuteAction(sKey, u"global"_ustr, aOpenMenu));
        Scheduler::ProcessEventsToIdle();
        StringMap aChoose{ { u"cmd"_ustr, u"select"_ustr },
                           { u"data"_ustr, u"updateall"_ustr },
                           { u"type"_ustr, u"menu"_ustr } };
        CPPUNIT_ASSERT(jsdialog::ExecuteAction(sKey, u"__MENU__"_ustr, aChoose));
        Scheduler::ProcessEventsToIdle();
    };
    // Whether the last tree sent to the client shows an entry in the color of a broken link.
    std::function<bool()> showsBrokenLink = [&aView]() {
        std::vector<OString>::const_reverse_iterator itTree = std::find_if(
            aView.m_aJSDialogs.rbegin(), aView.m_aJSDialogs.rend(), [](const OString& rDialog) {
                return rDialog.indexOf("\"globaltree\"") >= 0 && rDialog.indexOf("Missing") >= 0;
            });
        CPPUNIT_ASSERT_MESSAGE("no tree sent", itTree != aView.m_aJSDialogs.rend());
        return itTree->indexOf("\"textcolor\": \"ff0000\"") >= 0;
    };

    // When the links are updated:
    aView.m_aJSDialogs.clear();
    updateAll();

    // Then the client is shown the section of the missing file as a broken link. Without the fix
    // in place, the section kept its content and stayed connected, and the color of an entry
    // was not sent at all.
    CPPUNIT_ASSERT(showsBrokenLink());

    // And when the host gives a copy of the file, which the section reads at once:
    aView.m_aJSDialogs.clear();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), getSwTextDoc()->setLinkedFileSource(
                                           u"master-missing-chapter.odt"_ustr,
                                           createFileURL(u"master-chapter.odt"), OUString()));
    Scheduler::ProcessEventsToIdle();

    // Then the section is no longer shown as a broken link, without the user doing anything in
    // the Navigator. Without the fix in place, the list was redrawn only by a timer that runs
    // while the document has the focus.
    CPPUNIT_ASSERT(!showsBrokenLink());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testUpdateAllLinksAllowsLinkUpdate)
{
    // Given a master document whose links the user was not asked about yet:
    createSwGlobalDoc("master-cached-sections.odm");
    getSwTextDoc()->initializeForTiledRendering({});
    SwTestViewCallback aView;
    CPPUNIT_ASSERT(!getSwDocShell()->getEmbeddedObjectContainer().getUserAllowsLinkUpdate());

    // When the links are updated from the menu:
    dispatchCommand(mxComponent, u".uno:UpdateAllLinks"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    // Then that is the consent to update them, so the fresh copies the host is asked for show.
    // Without the fix in place, the copies were taken and not shown.
    CPPUNIT_ASSERT(getSwDocShell()->getEmbeddedObjectContainer().getUserAllowsLinkUpdate());
    CPPUNIT_ASSERT_EQUAL(1, aView.m_nRefreshLinkedFiles);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testMasterDocNavigatorHidesInsertFile)
{
    // Given a master document with its Navigator open, where no file picker gives the picked
    // file itself, as the server and the mobile apps have:
    createSwGlobalDoc("master-cached-sections.odm");
    getSwTextDoc()->initializeForTiledRendering({});
    SwTestViewCallback aView;
    SwView* pView = getSwDocShell()->GetView();
    pView->GetViewFrame().SetChildWindow(SID_NAVIGATOR, true);
    Scheduler::ProcessEventsToIdle();

    // When the Insert menu of the toolbar is opened, then it offers no file to link to, as a
    // copy of the picked file goes away. Without the fix in place, the hidden entry was sent.
    std::vector<OString> aMenus = openMasterDocInsertMenu(pView, aView);
    CPPUNIT_ASSERT(!aMenus.empty());
    CPPUNIT_ASSERT(std::none_of(aMenus.begin(), aMenus.end(), [](const OString& rMenu) {
        return rMenu.indexOf("insertfile") >= 0 || rMenu.indexOf("insertnewfile") >= 0;
    }));

    pView->GetViewFrame().SetChildWindow(SID_NAVIGATOR, false);
    Scheduler::ProcessEventsToIdle();
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testMasterDocNavigatorInsertFile)
{
    // Given a master document with its Navigator open, in an app whose file picker gives the
    // picked file itself (and with the links of the document not allowed to be updated):
    createSwGlobalDoc("master-cached-sections.odm");
    getSwTextDoc()->initializeForTiledRendering({});
    SwTestViewCallback aView;
    SwView* pView = getSwDocShell()->GetView();
    getSwDocShell()->getEmbeddedObjectContainer().setUserAllowsLinkUpdate(false);

    static OString aPickedUrl;
    aPickedUrl = createFileURL(u"master-chapter.odt").toUtf8();
    COKitFilePickerProvider aProvider{};
    aProvider.pick = [](const char*, const COKitFilePickerFilter*, size_t,
                        void (*pfnPicked)(void*, const char*), void* pContext)
    { pfnPicked(pContext, aPickedUrl.getStr()); };
    aProvider.picksFilesInPlace = true;
    sfx2::COKitFilePicker::installProvider(&aProvider);
    comphelper::ScopeGuard aProviderGuard([] { sfx2::COKitFilePicker::installProvider(nullptr); });

    pView->GetViewFrame().SetChildWindow(SID_NAVIGATOR, true);
    Scheduler::ProcessEventsToIdle();
    const OUString sKey
        = OUString::number(reinterpret_cast<sal_uInt64>(static_cast<SfxViewShell*>(pView)))
          + "navigator";
    StringMap aSelect{ { u"cmd"_ustr, u"select"_ustr },
                       { u"data"_ustr, u"1"_ustr },
                       { u"type"_ustr, u"treeview"_ustr } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sKey, u"globaltree"_ustr, aSelect));

    // When the Insert menu of the toolbar is opened, then it offers to insert a file:
    std::vector<OString> aMenus = openMasterDocInsertMenu(pView, aView);
    CPPUNIT_ASSERT(std::any_of(aMenus.begin(), aMenus.end(), [](const OString& rMenu) {
        return rMenu.indexOf("insertfile") >= 0;
    }));

    // And when a file is picked through it, then the document links to that file where it is.
    StringMap aChoose{ { u"cmd"_ustr, u"select"_ustr },
                       { u"data"_ustr, u"insertfile"_ustr },
                       { u"type"_ustr, u"menu"_ustr } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sKey, u"__MENU__"_ustr, aChoose));
    Scheduler::ProcessEventsToIdle();
    uno::Reference<text::XTextSectionsSupplier> xSupplier(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xSection(
        xSupplier->getTextSections()->getByName(u"master-chapter.odt"_ustr),
        uno::UNO_QUERY_THROW);
    text::SectionFileLink aLink;
    xSection->getPropertyValue(u"FileLink"_ustr) >>= aLink;
    CPPUNIT_ASSERT_EQUAL(createFileURL(u"master-chapter.odt"), aLink.FileURL);
    // And the section shows the file, which the user picked:
    uno::Reference<text::XTextContent> content(xSection, uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"Text of the chapter file"_ustr, content->getAnchor()->getString());

    pView->GetViewFrame().SetChildWindow(SID_NAVIGATOR, false);
    Scheduler::ProcessEventsToIdle();
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testMasterDocNavigatorInsertNewDocument)
{
    // Given a master document with its Navigator open, in an app that asks the user where a new
    // file goes:
    createSwGlobalDoc("master-cached-sections.odm");
    getSwTextDoc()->initializeForTiledRendering({});
    SwTestViewCallback aView;
    SwView* pView = getSwDocShell()->GetView();

    utl::TempFileNamed aFolder(nullptr, true);
    aFolder.EnableKillingFile();
    const OUString aNewUrl = aFolder.GetURL() + "/new-chapter.odt";
    static OString aPickedUrl;
    aPickedUrl = aNewUrl.toUtf8();
    static OString aSuggestedUrl;
    COKitFilePickerProvider aProvider{};
    aProvider.pick = [](const char*, const COKitFilePickerFilter*, size_t,
                        void (*pfnPicked)(void*, const char*), void* pContext)
    { pfnPicked(pContext, nullptr); };
    aProvider.pickSaveLocation = [](const char*, const char* pSuggestedUrl,
                                    const COKitFilePickerFilter*, size_t,
                                    void (*pfnPicked)(void*, const char*), void* pContext)
    {
        aSuggestedUrl = OString(pSuggestedUrl);
        pfnPicked(pContext, aPickedUrl.getStr());
    };
    sfx2::COKitFilePicker::installProvider(&aProvider);
    comphelper::ScopeGuard aProviderGuard([] { sfx2::COKitFilePicker::installProvider(nullptr); });

    pView->GetViewFrame().SetChildWindow(SID_NAVIGATOR, true);
    Scheduler::ProcessEventsToIdle();
    const OUString sKey
        = OUString::number(reinterpret_cast<sal_uInt64>(static_cast<SfxViewShell*>(pView)))
          + "navigator";

    // When the Insert menu of the toolbar is opened, then it offers a new document:
    std::vector<OString> aMenus = openMasterDocInsertMenu(pView, aView);
    CPPUNIT_ASSERT(std::any_of(aMenus.begin(), aMenus.end(), [](const OString& rMenu) {
        return rMenu.indexOf("insertnewfile") >= 0;
    }));

    // And when a new document is chosen there, and a place for it:
    StringMap aChoose{ { u"cmd"_ustr, u"select"_ustr },
                       { u"data"_ustr, u"insertnewfile"_ustr },
                       { u"type"_ustr, u"menu"_ustr } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sKey, u"__MENU__"_ustr, aChoose));
    Scheduler::ProcessEventsToIdle();

    // Then the picker starts next to the master document, with a name not taken yet:
    CPPUNIT_ASSERT(o3tl::ends_with(aSuggestedUrl, "/master-cached-sections-1.odt"));
    // And the new document is created there and linked to:
    osl::DirectoryItem aItem;
    CPPUNIT_ASSERT_EQUAL(osl::FileBase::E_None, osl::DirectoryItem::get(aNewUrl, aItem));
    uno::Reference<text::XTextSectionsSupplier> xSupplier(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xSection(
        xSupplier->getTextSections()->getByName(u"new-chapter.odt"_ustr), uno::UNO_QUERY_THROW);
    text::SectionFileLink aLink;
    xSection->getPropertyValue(u"FileLink"_ustr) >>= aLink;
    CPPUNIT_ASSERT_EQUAL(aNewUrl, aLink.FileURL);
    // And the host is asked to open it, to write the chapter:
    CPPUNIT_ASSERT(!aView.m_aOpenLinkedDocument.isEmpty());
    std::stringstream aStream{ std::string(aView.m_aOpenLinkedDocument) };
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    CPPUNIT_ASSERT(o3tl::ends_with(aTree.get<std::string>("url"), "/new-chapter.odt"));
    CPPUNIT_ASSERT_EQUAL(std::string("new-chapter.odt"), aTree.get<std::string>("section"));

    pView->GetViewFrame().SetChildWindow(SID_NAVIGATOR, false);
    Scheduler::ProcessEventsToIdle();
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testMasterDocNavigatorInsertLinkTarget)
{
    // Given a master document with its Navigator open, on a server whose storage keeps the
    // files: the host gives a copy of the picked file and the path the document links to.
    createSwGlobalDoc("master-cached-sections.odm");
    getSwTextDoc()->initializeForTiledRendering({});
    SwTestViewCallback aView;
    SwView* pView = getSwDocShell()->GetView();

    static OString aReadUrl;
    aReadUrl = createFileURL(u"master-chapter.odt").toUtf8();
    COKitFilePickerProvider aProvider{};
    aProvider.pick = [](const char*, const COKitFilePickerFilter*, size_t,
                        void (*pfnPicked)(void*, const char*), void* pContext)
    { pfnPicked(pContext, nullptr); };
    aProvider.pickLinkTarget
        = [](const char*, const COKitFilePickerFilter*, size_t,
             void (*pfnPicked)(void*, const char*, const char*), void* pContext)
    { pfnPicked(pContext, "chapters/in storage.odt", aReadUrl.getStr()); };
    sfx2::COKitFilePicker::installProvider(&aProvider);
    comphelper::ScopeGuard aProviderGuard([] { sfx2::COKitFilePicker::installProvider(nullptr); });

    pView->GetViewFrame().SetChildWindow(SID_NAVIGATOR, true);
    Scheduler::ProcessEventsToIdle();
    const OUString sKey
        = OUString::number(reinterpret_cast<sal_uInt64>(static_cast<SfxViewShell*>(pView)))
          + "navigator";

    // When the Insert menu of the toolbar is opened, then it offers to insert a file:
    std::vector<OString> aMenus = openMasterDocInsertMenu(pView, aView);
    CPPUNIT_ASSERT(std::any_of(aMenus.begin(), aMenus.end(), [](const OString& rMenu) {
        return rMenu.indexOf("insertfile") >= 0;
    }));

    // And when a file is picked through it:
    StringMap aChoose{ { u"cmd"_ustr, u"select"_ustr },
                       { u"data"_ustr, u"insertfile"_ustr },
                       { u"type"_ustr, u"menu"_ustr } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sKey, u"__MENU__"_ustr, aChoose));
    Scheduler::ProcessEventsToIdle();

    // Then the document links to the file by its path next to the document:
    uno::Reference<text::XTextSectionsSupplier> xSupplier(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xSection(
        xSupplier->getTextSections()->getByName(u"in storage.odt"_ustr), uno::UNO_QUERY_THROW);
    text::SectionFileLink aLink;
    xSection->getPropertyValue(u"FileLink"_ustr) >>= aLink;
    CPPUNIT_ASSERT(aLink.FileURL.endsWith("/chapters/in storage.odt"));
    // And the section shows the copy:
    uno::Reference<text::XTextContent> xContent(xSection, uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"Text of the chapter file"_ustr, xContent->getAnchor()->getString());
    // And the host is told that the document links to another file. Without the fix in place,
    // it was not told, so it could not tell its clients.
    CPPUNIT_ASSERT_EQUAL(1, aView.m_nLinkedFilesChanged);
    // And the host knows the file by the path it gave, as plain text, not percent-encoded as
    // "chapters/in%20storage.odt":
    tools::JsonWriter aJson;
    CPPUNIT_ASSERT(getSwTextDoc()->getLinkedFiles(aJson));
    std::stringstream aStream{ std::string(aJson.finishAndGetAsOString()) };
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    std::vector<std::string> aIds;
    for (const auto& rLink : aTree.get_child("links"))
        aIds.push_back(rLink.second.get<std::string>("id"));
    CPPUNIT_ASSERT(std::find(aIds.begin(), aIds.end(), "chapters/in storage.odt") != aIds.end());

    pView->GetViewFrame().SetChildWindow(SID_NAVIGATOR, false);
    Scheduler::ProcessEventsToIdle();
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testCreateMasterDocumentWherePicked)
{
    // Given a text document with three chapters, in an app that asks the user where a new file
    // goes:
    createDoc("master-split-source.fodt");
    SwTestViewCallback aView;

    utl::TempFileNamed aFolder(nullptr, true);
    aFolder.EnableKillingFile();
    const OUString aMasterUrl = aFolder.GetURL() + "/book.odm";
    static OString aPickedUrl;
    aPickedUrl = aMasterUrl.toUtf8();
    COKitFilePickerProvider aProvider{};
    aProvider.pick = [](const char*, const COKitFilePickerFilter*, size_t,
                        void (*pfnPicked)(void*, const char*), void* pContext)
    { pfnPicked(pContext, nullptr); };
    aProvider.pickSaveLocation = [](const char*, const char*, const COKitFilePickerFilter*, size_t,
                                    void (*pfnPicked)(void*, const char*), void* pContext)
    { pfnPicked(pContext, aPickedUrl.getStr()); };
    sfx2::COKitFilePicker::installProvider(&aProvider);
    comphelper::ScopeGuard aProviderGuard([] { sfx2::COKitFilePicker::installProvider(nullptr); });

    // When Create Master Document is chosen:
    dispatchCommand(mxComponent, u".uno:NewGlobalDoc"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    // Then the host is asked to open the master document made where the user chose. Without the
    // fix in place, the engine waited for its own save dialog.
    CPPUNIT_ASSERT(!aView.m_aOpenLinkedDocument.isEmpty());
    std::stringstream aStream{ std::string(aView.m_aOpenLinkedDocument) };
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    CPPUNIT_ASSERT_EQUAL(aMasterUrl, OUString::fromUtf8(aTree.get<std::string>("url")));

    // And the document itself stays as it was:
    CPPUNIT_ASSERT(!getSwDocShell()->IsModified());
    uno::Reference<text::XTextSectionsSupplier> xSupplier(mxComponent, uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT(!xSupplier->getTextSections()->hasElements());

    // And the master document links to a document per chapter:
    uno::Reference<lang::XComponent> xMaster = loadFromDesktop(aMasterUrl);
    comphelper::ScopeGuard aMasterGuard([xMaster] { xMaster->dispose(); });
    uno::Reference<lang::XServiceInfo> xInfo(xMaster, uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT(xInfo->supportsService(u"com.sun.star.text.GlobalDocument"_ustr));
    uno::Reference<text::XTextSectionsSupplier> xMasterSections(xMaster, uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3),
                         xMasterSections->getTextSections()->getElementNames().getLength());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testNavigatorContentTreeKeyedToOwningView)
{
    // The Navigator content tree must be keyed on the view that owns it,
    // not on view is current when the panel is built
    createDoc("navigator-headings.fodt");

    // The first view owns the Navigator built below.
    SwView* pOwningView = getSwDocShell()->GetView();

    // A second view, which becomes the current one.
    KitHelper::createView();
    Scheduler::ProcessEventsToIdle();
    int nForeignView = KitHelper::getCurrentView();
    SfxViewShell* pForeignShell = SfxViewShell::Current();
    CPPUNIT_ASSERT(static_cast<SfxViewShell*>(pOwningView) != pForeignShell);

    // Build the first view's Navigator while the second view is current.
    pOwningView->GetViewFrame().ToggleChildWindow(SID_NAVIGATOR);
    Scheduler::ProcessEventsToIdle();

    // A content-tree activation the way the client sends it.
    StringMap aActivate;
    aActivate[u"cmd"_ustr] = u"activate"_ustr;
    aActivate[u"data"_ustr] = u"0"_ustr;
    aActivate[u"type"_ustr] = u"treeview"_ustr;

    OUString sOwningKey
        = OUString::number(reinterpret_cast<sal_uInt64>(static_cast<SfxViewShell*>(pOwningView)))
          + "navigator";
    OUString sForeignKey
        = OUString::number(reinterpret_cast<sal_uInt64>(pForeignShell)) + "navigator";

    // The content tree is reachable from its owning view...
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sOwningKey, u"contenttree"_ustr, aActivate));
    // ...and was not registered under the view that was merely current at build.
    CPPUNIT_ASSERT(!jsdialog::ExecuteAction(sForeignKey, u"contenttree"_ustr, aActivate));

    Scheduler::ProcessEventsToIdle();

    // Close the Navigator and drop the extra view. A Navigator left open keeps a
    // process-wide shown-state that makes a fresh view in a later test reopen it,
    // and its page-status controller would then emit extra state changes.
    pOwningView->GetViewFrame().SetChildWindow(SID_NAVIGATOR, false);
    KitHelper::destroyView(nForeignView);
    Scheduler::ProcessEventsToIdle();
}

#ifndef _WIN32 // osl_setTimezone has no effect on Windows
CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testCommentDateTimeUsesViewTimezone)
{
    // A new comment is stamped with the clock of the timezone its author reads, so the client
    // shows the time the comment was written in the author's own zone.
    createDoc("dummy.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    SwTestViewCallback aView;
    pWrtShell->Insert(u"word"_ustr);
    SwPostItMgr* pPostItMgr = getSwDocShell()->GetView()->GetPostItMgr();
    CPPUNIT_ASSERT(pPostItMgr);

    // The server keeps time in UTC and the author reads the clock in Kolkata, which is five and a
    // half hours ahead of it the whole year round.
    const std::pair<bool, OUString> aOldDefaultTimezone = KitHelper::getDefaultTimezone();
    comphelper::ScopeGuard aRestoreTimezone(
        [aOldDefaultTimezone]()
        {
            KitHelper::setDefaultTimezone(aOldDefaultTimezone.first, aOldDefaultTimezone.second);
            comphelper::COKit::setTimezone(aOldDefaultTimezone.first, aOldDefaultTimezone.second);
        });
    KitHelper::setDefaultTimezone(true, u"UTC"_ustr);
    comphelper::COKit::setTimezone(true, u"UTC"_ustr);
    KitHelper::setViewTimezone(KitHelper::getCurrentView(), true, u"Asia/Kolkata"_ustr);
    const tools::Time aAuthorOffset(5, 30);

    // Both readings are in the server's zone, so the comment has to fall between them once the
    // author's offset is added.
    const DateTime aBefore(DateTime::SYSTEM);
    comphelper::dispatchCommand(u".uno:InsertAnnotation"_ustr,
                                comphelper::InitPropertySequence({
                                    { u"Text"_ustr, cpo::uno::Any(u"a comment"_ustr) },
                                    { u"Author"_ustr, cpo::uno::Any(u"Author"_ustr) },
                                }));
    Scheduler::ProcessEventsToIdle();
    const DateTime aAfter(DateTime::SYSTEM);

    const DateTime aExpectedFrom = aBefore + aAuthorOffset;
    const DateTime aExpectedTo = aAfter + aAuthorOffset;
    // Without the accompanying fix in place, this test would have failed: the comment carried the
    // server's own reading of the clock, five and a half hours behind the author's.
    CPPUNIT_ASSERT(
        getOnlyPostItField(*pPostItMgr)->GetDateTime().IsBetween(aExpectedFrom, aExpectedTo));

    // The client is told the same time. The string carries no zone, so the client reads it as a
    // plain wall clock in its own zone, which is the author's zone.
    const OUString aNotifiedDateTime = OUString::createFromAscii(
        aView.m_aComment.get_child("dateTime").get_value<std::string>());
    css::util::DateTime aParsed;
    CPPUNIT_ASSERT(utl::ISO8601parseDateTime(aNotifiedDateTime, aParsed));
    CPPUNIT_ASSERT(DateTime(aParsed).IsBetween(aExpectedFrom, aExpectedTo));

    // The moment goes out beside it, marked as UTC, so a client can show the comment on the
    // reader's own clock rather than the author's. Without the accompanying fix in place, this
    // test would have failed: the payload carried the wall clock alone.
    const OUString aNotifiedDateTimeUtc = OUString::createFromAscii(
        aView.m_aComment.get_child("dateTimeUtc").get_value<std::string>());
    CPPUNIT_ASSERT(aNotifiedDateTimeUtc.endsWith("Z"));
    CPPUNIT_ASSERT(utl::ISO8601parseDateTime(aNotifiedDateTimeUtc, aParsed));
    // The server keeps UTC in this test, so the moment falls between the two readings with no
    // offset added, unlike the wall clock above. It carries whole seconds, so the lower bound
    // drops its fraction.
    DateTime aFlooredBefore = aBefore;
    aFlooredBefore.SetNanoSec(0);
    CPPUNIT_ASSERT(DateTime(aParsed).IsBetween(aFlooredBefore, aAfter));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testCommentDateTimeWithoutViewTimezone)
{
    // A client that never sent a timezone gets comments stamped with the server's clock.
    createDoc("dummy.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    SwTestViewCallback aView;
    pWrtShell->Insert(u"word"_ustr);
    SwPostItMgr* pPostItMgr = getSwDocShell()->GetView()->GetPostItMgr();
    CPPUNIT_ASSERT(pPostItMgr);

    const std::pair<bool, OUString> aOldDefaultTimezone = KitHelper::getDefaultTimezone();
    comphelper::ScopeGuard aRestoreTimezone(
        [aOldDefaultTimezone]()
        {
            KitHelper::setDefaultTimezone(aOldDefaultTimezone.first, aOldDefaultTimezone.second);
            comphelper::COKit::setTimezone(aOldDefaultTimezone.first, aOldDefaultTimezone.second);
        });
    KitHelper::setDefaultTimezone(true, u"Asia/Yerevan"_ustr); // Always UTC+04
    comphelper::COKit::setTimezone(true, u"Asia/Yerevan"_ustr);
    // This is what a load without a timezone leaves on the view: marked as set, but empty.
    KitHelper::setViewTimezone(KitHelper::getCurrentView(), true, OUString());

    const DateTime aBefore(DateTime::SYSTEM);
    comphelper::dispatchCommand(u".uno:InsertAnnotation"_ustr,
                                comphelper::InitPropertySequence({
                                    { u"Text"_ustr, cpo::uno::Any(u"a comment"_ustr) },
                                    { u"Author"_ustr, cpo::uno::Any(u"Author"_ustr) },
                                }));
    Scheduler::ProcessEventsToIdle();
    const DateTime aAfter(DateTime::SYSTEM);

    // Both readings are in the server's zone, and so is the comment.
    CPPUNIT_ASSERT(getOnlyPostItField(*pPostItMgr)->GetDateTime().IsBetween(aBefore, aAfter));
}
#endif

/// Opens the QuickFind panel of rView while it lives.
class QuickFindPanelOpener
{
    SwView& m_rView;
    OUString m_sKey;

public:
    explicit QuickFindPanelOpener(SwView& rView)
        : m_rView(rView)
        , m_sKey(OUString::number(reinterpret_cast<sal_uInt64>(static_cast<SfxViewShell*>(&rView)))
                 + "quickfind")
    {
        m_rView.GetViewFrame().ToggleChildWindow(SID_QUICKFIND);
        Scheduler::ProcessEventsToIdle();
    }

    // The panel keeps positions in the document, so it is closed before the document.
    ~QuickFindPanelOpener()
    {
        m_rView.GetViewFrame().SetChildWindow(SID_QUICKFIND, false);
        Scheduler::ProcessEventsToIdle();
    }

    /// Searches rTerm the way the client does: sets the text of the search field, then
    /// activates it.
    void search(const OUString& rTerm)
    {
        StringMap aChange;
        aChange[u"cmd"_ustr] = u"change"_ustr;
        aChange[u"type"_ustr] = u"edit"_ustr;
        aChange[u"data"_ustr] = rTerm;
        CPPUNIT_ASSERT(jsdialog::ExecuteAction(m_sKey, u"Find"_ustr, aChange));
        StringMap aActivate;
        aActivate[u"cmd"_ustr] = u"activate"_ustr;
        aActivate[u"type"_ustr] = u"edit"_ustr;
        CPPUNIT_ASSERT(jsdialog::ExecuteAction(m_sKey, u"Find"_ustr, aActivate));
        Scheduler::ProcessEventsToIdle();
    }

    /// Picks row nRow of the results, counting the page divider rows too.
    void pickRow(int nRow)
    {
        StringMap aSelect;
        aSelect[u"cmd"_ustr] = u"select"_ustr;
        aSelect[u"type"_ustr] = u"treeview"_ustr;
        aSelect[u"data"_ustr] = OUString::number(nRow);
        CPPUNIT_ASSERT(jsdialog::ExecuteAction(m_sKey, u"searchfinds"_ustr, aSelect));
        Scheduler::ProcessEventsToIdle();
    }
};

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testQuickFindFindsTextInComments)
{
    // The navigator search lists a match inside a comment together with the matches in the
    // document text. Picking the comment match tells the client to select the matched text in
    // the comment, and typing afterwards still goes to the document. Picking a document match
    // selects that text in the document again.
    SwXTextDocument* pXTextDocument = createDoc("dummy.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    SwTestViewCallback aView;
    // The comment is anchored in a paragraph of its own, so the row of the match in the document
    // text shows only letters.
    pWrtShell->Insert(u"apple tree"_ustr);
    pWrtShell->SplitNode();
    SwPostItMgr* pPostItMgr = getSwDocShell()->GetView()->GetPostItMgr();
    CPPUNIT_ASSERT(pPostItMgr);

    comphelper::dispatchCommand(u".uno:InsertAnnotation"_ustr,
                                comphelper::InitPropertySequence({
                                    { u"Text"_ustr, cpo::uno::Any(u"red apple"_ustr) },
                                    { u"Author"_ustr, cpo::uno::Any(u"Author"_ustr) },
                                }));
    Scheduler::ProcessEventsToIdle();
    sal_uInt32 nPostItId = getOnlyPostItField(*pPostItMgr)->GetPostItId();

    QuickFindPanelOpener aQuickFind(*getSwDocShell()->GetView());
    aQuickFind.search(u"apple"_ustr);

    // The rows are the page 1 divider, the match in the document text, then the match in the
    // comment, which is anchored in the paragraph after it.
    aQuickFind.pickRow(2);

    // The client is told which text of the comment to select.
    CPPUNIT_ASSERT_EQUAL(std::string("SearchHighlight"),
                         aView.m_aComment.get_child("action").get_value<std::string>());
    CPPUNIT_ASSERT_EQUAL(nPostItId, aView.m_aComment.get_child("id").get_value<sal_uInt32>());
    CPPUNIT_ASSERT_EQUAL(std::string("0,4,0,9"),
                         aView.m_aComment.get_child("searchSelection").get_value<std::string>());
    CPPUNIT_ASSERT(!pPostItMgr->HasActiveSidebarWin());

    // A key typed now goes to the document and leaves the comment text as it was.
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 'X', 0);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 'X', 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(u"red apple"_ustr, getOnlyPostItField(*pPostItMgr)->GetPar2());
    CPPUNIT_ASSERT(pWrtShell->GetCursor()->GetPointNode().GetTextNode()->GetText().indexOf('X')
                   >= 0);

    aQuickFind.pickRow(1);
    CPPUNIT_ASSERT(!pPostItMgr->HasActiveSidebarWin());
    CPPUNIT_ASSERT_EQUAL(u"apple"_ustr, pWrtShell->GetSelText());

    // Text put in front of the match after the search moves the match along with it.
    comphelper::dispatchCommand(u".uno:EditAnnotation"_ustr,
                                comphelper::InitPropertySequence({
                                    { u"Id"_ustr, cpo::uno::Any(OUString::number(nPostItId)) },
                                    { u"Text"_ustr, cpo::uno::Any(u"apple red apple"_ustr) },
                                }));
    Scheduler::ProcessEventsToIdle();
    aQuickFind.pickRow(2);
    CPPUNIT_ASSERT_EQUAL(std::string("0,10,0,15"),
                         aView.m_aComment.get_child("searchSelection").get_value<std::string>());

    // When the matched text itself was changed, the match nearest to the old place is picked.
    comphelper::dispatchCommand(u".uno:EditAnnotation"_ustr,
                                comphelper::InitPropertySequence({
                                    { u"Id"_ustr, cpo::uno::Any(OUString::number(nPostItId)) },
                                    { u"Text"_ustr, cpo::uno::Any(u"apple red APPLE"_ustr) },
                                }));
    Scheduler::ProcessEventsToIdle();
    aQuickFind.pickRow(2);
    CPPUNIT_ASSERT_EQUAL(std::string("0,0,0,5"),
                         aView.m_aComment.get_child("searchSelection").get_value<std::string>());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testQuickFindFindsTextInResolvedComments)
{
    // The navigator search also lists a match in a resolved comment while resolved comments are
    // hidden. Picking the match shows the resolved comments and selects the match.
    createDoc("dummy.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    SwTestViewCallback aView;
    pWrtShell->Insert(u"tree"_ustr);
    SwPostItMgr* pPostItMgr = getSwDocShell()->GetView()->GetPostItMgr();
    CPPUNIT_ASSERT(pPostItMgr);

    comphelper::dispatchCommand(u".uno:InsertAnnotation"_ustr,
                                comphelper::InitPropertySequence({
                                    { u"Text"_ustr, cpo::uno::Any(u"red apple"_ustr) },
                                    { u"Author"_ustr, cpo::uno::Any(u"Author"_ustr) },
                                }));
    Scheduler::ProcessEventsToIdle();
    sal_uInt32 nPostItId = getOnlyPostItField(*pPostItMgr)->GetPostItId();
    comphelper::dispatchCommand(u".uno:ResolveComment"_ustr,
                                comphelper::InitPropertySequence({
                                    { u"Id"_ustr, cpo::uno::Any(OUString::number(nPostItId)) },
                                }));
    Scheduler::ProcessEventsToIdle();
    if (pWrtShell->GetViewOptions()->IsResolvedPostIts())
    {
        comphelper::dispatchCommand(u".uno:ShowResolvedAnnotations"_ustr, {});
        Scheduler::ProcessEventsToIdle();
    }
    CPPUNIT_ASSERT(!pWrtShell->GetViewOptions()->IsResolvedPostIts());
    CPPUNIT_ASSERT(!pPostItMgr->GetPostItFields()[0]->mbShow);

    QuickFindPanelOpener aQuickFind(*getSwDocShell()->GetView());
    aQuickFind.search(u"apple"_ustr);
    // The rows are the page 1 divider and the match in the resolved comment.
    aQuickFind.pickRow(1);

    CPPUNIT_ASSERT(pWrtShell->GetViewOptions()->IsResolvedPostIts());
    CPPUNIT_ASSERT(pPostItMgr->GetPostItFields()[0]->mbShow);
    CPPUNIT_ASSERT_EQUAL(std::string("SearchHighlight"),
                         aView.m_aComment.get_child("action").get_value<std::string>());
    CPPUNIT_ASSERT_EQUAL(std::string("0,4,0,9"),
                         aView.m_aComment.get_child("searchSelection").get_value<std::string>());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testQuickFindCommentMatchEditedAway)
{
    // When a resolved comment no longer has the search term, picking its match selects nothing
    // and leaves the resolved comments hidden.
    createDoc("dummy.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    SwTestViewCallback aView;
    pWrtShell->Insert(u"tree"_ustr);
    SwPostItMgr* pPostItMgr = getSwDocShell()->GetView()->GetPostItMgr();
    CPPUNIT_ASSERT(pPostItMgr);

    comphelper::dispatchCommand(u".uno:InsertAnnotation"_ustr,
                                comphelper::InitPropertySequence({
                                    { u"Text"_ustr, cpo::uno::Any(u"red apple"_ustr) },
                                    { u"Author"_ustr, cpo::uno::Any(u"Author"_ustr) },
                                }));
    Scheduler::ProcessEventsToIdle();
    sal_uInt32 nPostItId = getOnlyPostItField(*pPostItMgr)->GetPostItId();
    comphelper::dispatchCommand(u".uno:ResolveComment"_ustr,
                                comphelper::InitPropertySequence({
                                    { u"Id"_ustr, cpo::uno::Any(OUString::number(nPostItId)) },
                                }));
    Scheduler::ProcessEventsToIdle();
    if (pWrtShell->GetViewOptions()->IsResolvedPostIts())
    {
        comphelper::dispatchCommand(u".uno:ShowResolvedAnnotations"_ustr, {});
        Scheduler::ProcessEventsToIdle();
    }
    CPPUNIT_ASSERT(!pWrtShell->GetViewOptions()->IsResolvedPostIts());

    QuickFindPanelOpener aQuickFind(*getSwDocShell()->GetView());
    aQuickFind.search(u"apple"_ustr);

    comphelper::dispatchCommand(u".uno:EditAnnotation"_ustr,
                                comphelper::InitPropertySequence({
                                    { u"Id"_ustr, cpo::uno::Any(OUString::number(nPostItId)) },
                                    { u"Text"_ustr, cpo::uno::Any(u"red pear"_ustr) },
                                }));
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(u"red pear"_ustr, getOnlyPostItField(*pPostItMgr)->GetPar2());

    // The rows are the page 1 divider and the match that was in the resolved comment.
    aQuickFind.pickRow(1);

    CPPUNIT_ASSERT(!pWrtShell->GetViewOptions()->IsResolvedPostIts());
    CPPUNIT_ASSERT(aView.m_aComment.get_child("action").get_value<std::string>()
                   != "SearchHighlight");
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testQuickFindFindsTextAfterLinkInComment)
{
    // A match after a link in a comment is selected in the right place. The client also gets
    // the matched text and how many times it occurs earlier in the paragraph.
    createDoc("dummy.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    SwTestViewCallback aView;
    pWrtShell->Insert(u"tree"_ustr);

    comphelper::dispatchCommand(
        u".uno:InsertAnnotation"_ustr,
        comphelper::InitPropertySequence({
            { u"Html"_ustr, cpo::uno::Any(u"<div>A kiwi, see <a href=\"https://example.com/\">"
                                          "https://example.com/</a> for the kiwi</div>"_ustr) },
            { u"Author"_ustr, cpo::uno::Any(u"Author"_ustr) },
        }));
    Scheduler::ProcessEventsToIdle();

    QuickFindPanelOpener aQuickFind(*getSwDocShell()->GetView());
    aQuickFind.search(u"kiwi"_ustr);
    // The rows are the page 1 divider and the two matches in the comment.
    aQuickFind.pickRow(2);

    // "A kiwi, see " is 12 characters, the link text is 20 and " for the " is 9.
    CPPUNIT_ASSERT_EQUAL(std::string("0,41,0,45"),
                         aView.m_aComment.get_child("searchSelection").get_value<std::string>());
    // The client also learns the matched text and that it is the second "kiwi" of the paragraph.
    CPPUNIT_ASSERT_EQUAL(std::string("kiwi"),
                         aView.m_aComment.get_child("searchText").get_value<std::string>());
    CPPUNIT_ASSERT_EQUAL(1, aView.m_aComment.get_child("searchOccurrence").get_value<int>());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yContextParagraphInCell)
{
    // Given the cursor in the first of two paragraphs of a table cell on page 3, which is visible:
    createDoc("a11y-context-cell.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->InsertPageBreak();
    pWrtShell->InsertPageBreak();
    SwPageFrame* pPage3
        = pWrtShell->GetLayout()->GetLower()->GetNext()->GetNext()->DynCastPageFrame();
    pWrtShell->setKitVisibleArea(pPage3->getFrameArea().SVRect());
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    pWrtShell->Down(/*bSelect=*/false, 2);
    Scheduler::ProcessEventsToIdle();

    // Then the second paragraph of the cell is given with the table, not after the caret:
    const boost::property_tree::ptree& rParagraph = aView.m_aA11yFocusedCell.get_child("paragraph");
    const boost::property_tree::ptree& rCell
        = rParagraph.get_child("table.rows").begin()->second.get_child("cells").begin()->second;
    CPPUNIT_ASSERT_EQUAL(std::string("Cell, first.\nCell, second."),
                         rCell.get<std::string>("text"));
    // Without the fix, it was also the first paragraph after the caret.
    if (auto oAfter = rParagraph.get_child_optional("after"))
    {
        for (const auto& rAfter : *oAfter)
            CPPUNIT_ASSERT(rAfter.second.get_value<std::string>() != "Cell, second.");
    }
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yContextTableTyping)
{
    // Given the cursor in the first cell of a table:
    SwXTextDocument* pXTextDocument = createDoc("a11y-table-typing.fodt");
    pXTextDocument->setClientVisibleArea(tools::Rectangle(0, 0, 12240, 15840));
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();
    auto aCellTexts = [&aView]() {
        std::string aTexts;
        for (const auto& rRow : aView.m_aA11yFocusedParagraph.get_child("table.rows"))
            for (const auto& rCell : rRow.second.get_child("cells"))
                aTexts += rCell.second.get<std::string>("text") + "|";
        return aTexts;
    };
    auto aAfterTop = [&aView]() {
        const std::string aRect
            = aView.m_aA11yFocusedParagraph.get_child("afterRects").begin()->second.data();
        return std::stoi(aRect.substr(aRect.find(',') + 1));
    };

    // When typing in that cell:
    pWrtShell->Insert(u"X"_ustr);
    Scheduler::ProcessEventsToIdle();

    // Then the table given has that cell's new text, and the others as they were:
    CPPUNIT_ASSERT_EQUAL(std::string("XOne|Two|Three|Four|"), aCellTexts());
    // And the paragraph before the table is still given:
    CPPUNIT_ASSERT_EQUAL(
        std::string("Before the table."),
        aView.m_aA11yFocusedParagraph.get_child("before").begin()->second.get_value<std::string>());

    const int nAfterTop = aAfterTop();

    // And when the cell gains a paragraph:
    pWrtShell->SplitNode();
    Scheduler::ProcessEventsToIdle();

    // Then the table given has both:
    CPPUNIT_ASSERT_EQUAL(std::string("X\nOne|Two|Three|Four|"), aCellTexts());
    // And the paragraph before the table is still given, and the one after it where the taller
    // cell moved it:
    CPPUNIT_ASSERT_EQUAL(
        std::string("Before the table."),
        aView.m_aA11yFocusedParagraph.get_child("before").begin()->second.get_value<std::string>());
    CPPUNIT_ASSERT_EQUAL(
        std::string("After the table."),
        aView.m_aA11yFocusedParagraph.get_child("after").begin()->second.get_value<std::string>());
    CPPUNIT_ASSERT_GREATER(nAfterTop, aAfterTop());

    // And when a row is added below, the caret staying in the cell, and typing there:
    pWrtShell->InsertRow(1, /*bBehind=*/true);
    Scheduler::ProcessEventsToIdle();
    pWrtShell->Insert(u"Y"_ustr);
    Scheduler::ProcessEventsToIdle();

    // Then the table given has that row too:
    CPPUNIT_ASSERT_EQUAL(3, aView.m_aA11yFocusedParagraph.get<int>("table.rowCount"));
    CPPUNIT_ASSERT_EQUAL(std::string("X\nYOne|Two|||Three|Four|"), aCellTexts());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yCaretInTableCell)
{
    // Given the cursor in the first cell of a table, the table given to the client:
    SwXTextDocument* pXTextDocument = createDoc("a11y-table-typing.fodt");
    pXTextDocument->setClientVisibleArea(tools::Rectangle(0, 0, 12240, 15840));
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SfxViewShell* pViewShell = pWrtShell->GetSfxViewShell();
    pViewShell->SetKitAccessibilityState(true);
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(2, aView.m_aA11yFocusedCell.get<int>("paragraph.table.rowCount"));

    // When the client puts the caret at the start of the last cell:
    CPPUNIT_ASSERT(pViewShell->setA11yCaretInTableCell(1, 1, /*bEnd=*/false));
    Scheduler::ProcessEventsToIdle();

    // Then the caret is there, with nothing selected:
    SwShellCursor* pCursor = pWrtShell->getShellCursor(false);
    CPPUNIT_ASSERT(!pCursor->HasMark());
    CPPUNIT_ASSERT_EQUAL(u"Four"_ustr, pCursor->GetPoint()->GetNode().GetTextNode()->GetText());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), pCursor->GetPoint()->GetContentIndex());

    // And at the end of the second cell:
    CPPUNIT_ASSERT(pViewShell->setA11yCaretInTableCell(0, 1, /*bEnd=*/true));
    Scheduler::ProcessEventsToIdle();
    pCursor = pWrtShell->getShellCursor(false);
    CPPUNIT_ASSERT_EQUAL(u"Two"_ustr, pCursor->GetPoint()->GetNode().GetTextNode()->GetText());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), pCursor->GetPoint()->GetContentIndex());

    // And a cell the table does not have moves nothing:
    CPPUNIT_ASSERT(!pViewShell->setA11yCaretInTableCell(2, 0, /*bEnd=*/false));
    CPPUNIT_ASSERT_EQUAL(
        u"Two"_ustr,
        pWrtShell->getShellCursor(false)->GetPoint()->GetNode().GetTextNode()->GetText());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yLeaveNestedTableInSplitTable)
{
    // Given a table nested in the last row of a table split across two pages:
    createDoc("a11y-nested-in-split-table.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2), pWrtShell->GetPageCnt());
    pWrtShell->SttEndDoc(/*bStt=*/false);
    pWrtShell->Up(/*bSelect=*/false);
    pWrtShell->Up(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(std::string("Inner one"),
                         aView.m_aA11yFocusedCell.get<std::string>("paragraph.content"));

    // When the cursor leaves the inner table for the outer cell it is in:
    // Writer tells a paragraph it has the focus only while its window has it, lost on idle here.
    pWrtShell->GetWin()->GrabFocus();
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then the reader is told it left one table, and is not told about the outer one again:
    CPPUNIT_ASSERT_EQUAL(std::string("After the inner table."),
                         aView.m_aA11yFocusedCell.get<std::string>("paragraph.content"));
    CPPUNIT_ASSERT_EQUAL(1, aView.m_aA11yFocusedCell.get<int>("outCount"));
    CPPUNIT_ASSERT(!aView.m_aA11yFocusedCell.get_child_optional("inList"));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yContextPastBlankAndHiddenParagraphs)
{
    // Given a paragraph followed by a blank one, one with only hidden text, and one more:
    createDoc("a11y-blank-and-hidden.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);

    // When the cursor moves into the first paragraph:
    pWrtShell->Down(/*bSelect=*/false);
    pWrtShell->SttEndDoc(/*bStt=*/true);
    Scheduler::ProcessEventsToIdle();

    // Then the reader is given the paragraphs after it up to the last one:
    const boost::property_tree::ptree& rAfter = aView.m_aA11yFocusedParagraph.get_child("after");
    CPPUNIT_ASSERT(!rAfter.empty());
    CPPUNIT_ASSERT_EQUAL(std::string(), rAfter.front().second.get_value<std::string>());
    CPPUNIT_ASSERT_EQUAL(std::string("Last"), rAfter.back().second.get_value<std::string>());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yLeaveDeletedTable)
{
    // Given the caret in a table:
    createDoc("a11y-table-typing.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(std::string("One"),
                         aView.m_aA11yFocusedCell.get<std::string>("paragraph.content"));

    // When the table is deleted:
    // Writer sets the focused state of a paragraph only while its window has the focus, lost on
    // idle here.
    pWrtShell->GetWin()->GrabFocus();
    dispatchCommand(mxComponent, u".uno:DeleteTable"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    // Then the caret leaving it for the paragraph after it is reported:
    // Without the fix, asking the deleted table for its parent threw, and nothing was reported.
    CPPUNIT_ASSERT_EQUAL(std::string("After the table."),
                         aView.m_aA11yFocusedCell.get<std::string>("paragraph.content"));
    CPPUNIT_ASSERT_EQUAL(1, aView.m_aA11yFocusedCell.get<int>("outCount"));

    // And so are the caret's moves after that:
    pWrtShell->GetWin()->GrabFocus();
    pWrtShell->Up(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(std::string("Before the table."),
                         aView.m_aA11yFocusedParagraph.get<std::string>("content", ""));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yFocusedParagraphLinks)
{
    // Given a short hyperlink, then one wrapping over two lines:
    createDoc("a11y-hyperlink.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);

    // When the cursor moves into the first paragraph:
    pWrtShell->Down(/*bSelect=*/false);
    pWrtShell->Up(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then the focused paragraph reports the link's range and URL:
    boost::property_tree::ptree aLinks = aView.m_aA11yFocusedParagraph.get_child("links");
    // Without the fix, there was no "links" node.
    CPPUNIT_ASSERT_EQUAL(size_t(1), aLinks.size());
    boost::property_tree::ptree aLink = aLinks.begin()->second;
    CPPUNIT_ASSERT_EQUAL(6, aLink.get<int>("start"));
    CPPUNIT_ASSERT_EQUAL(27, aLink.get<int>("end"));
    CPPUNIT_ASSERT_EQUAL(std::string("https://www.collaboraoffice.com/"),
                         aLink.get<std::string>("url"));
    // The paragraph after it carries its link too:
    aLinks = aView.m_aA11yFocusedParagraph.get_child("afterLinks").begin()->second;
    CPPUNIT_ASSERT_EQUAL(size_t(1), aLinks.size());
    aLink = aLinks.begin()->second;
    CPPUNIT_ASSERT_EQUAL(6, aLink.get<int>("start"));
    CPPUNIT_ASSERT_EQUAL(150, aLink.get<int>("end"));
    CPPUNIT_ASSERT_EQUAL(std::string("https://www.example.com/long"),
                         aLink.get<std::string>("url"));

    // And when the cursor moves into the second paragraph:
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();
    const SwNodeOffset nParagraph = pWrtShell->GetCursor()->GetPoint()->GetNodeIndex();
    pWrtShell->Down(/*bSelect=*/false);
    CPPUNIT_ASSERT_EQUAL(nParagraph, pWrtShell->GetCursor()->GetPoint()->GetNodeIndex());

    // Then the link wrapping over two lines is still reported as one:
    aLinks = aView.m_aA11yFocusedParagraph.get_child("links");
    CPPUNIT_ASSERT_EQUAL(size_t(1), aLinks.size());
    aLink = aLinks.begin()->second;
    CPPUNIT_ASSERT_EQUAL(6, aLink.get<int>("start"));
    CPPUNIT_ASSERT_EQUAL(150, aLink.get<int>("end"));
    CPPUNIT_ASSERT_EQUAL(std::string("https://www.example.com/long"),
                         aLink.get<std::string>("url"));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yUpdateTableOfContentsWithLinks)
{
    // Given a table of contents of linked entries near the end of a page, with the caret in it, the
    // visible area around it and a screen reader on:
    SwXTextDocument* pXTextDocument = createDoc("a11y-toc-update.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->Down(/*bSelect=*/false);
    CPPUNIT_ASSERT(pWrtShell->GetCurTOX());
    const SwRect& rCaret = pWrtShell->GetCharRect();
    pXTextDocument->setClientVisibleArea(
        tools::Rectangle(0, rCaret.Top() - 2000, 12240, rCaret.Top() + 2000));
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    Scheduler::ProcessEventsToIdle();

    // When the user updates the table of contents, which leaves the entries on the next page not
    // laid out yet:
    dispatchCommand(mxComponent, u".uno:UpdateCurIndex"_ustr, {});

    // Then the reader is given the entries after the caret, each link within its paragraph:
    const boost::property_tree::ptree& rAfter = aView.m_aA11yFocusedParagraph.get_child("after");
    const boost::property_tree::ptree& rAfterLinks
        = aView.m_aA11yFocusedParagraph.get_child("afterLinks");
    CPPUNIT_ASSERT(!rAfter.empty());
    CPPUNIT_ASSERT_EQUAL(rAfter.size(), rAfterLinks.size());
    CPPUNIT_ASSERT(!rAfterLinks.begin()->second.empty());
    CPPUNIT_ASSERT(rAfter.begin()->second.get_value<std::string>().starts_with("Heading 1\t"));
    const boost::property_tree::ptree& rFirstLink = rAfterLinks.begin()->second.begin()->second;
    CPPUNIT_ASSERT_EQUAL(0, rFirstLink.get<int>("start"));
    CPPUNIT_ASSERT_EQUAL(11, rFirstLink.get<int>("end"));
    auto itParagraph = rAfter.begin();
    for (const auto& rLinks : rAfterLinks)
    {
        const OUString aText = OUString::fromUtf8(itParagraph->second.get_value<std::string>());
        for (const auto& rLink : rLinks.second)
            CPPUNIT_ASSERT_LESSEQUAL(aText.getLength(), rLink.second.get<sal_Int32>("end"));
        ++itParagraph;
    }
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yContextRowsPastTableWindow)
{
    // Given the cursor in the middle of a table with more rows than are given to the reader:
    SwXTextDocument* pXTextDocument = createDoc();
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"Before the table."_ustr);
    pWrtShell->SplitNode();
    pWrtShell->InsertTable(SwInsertTableOptions(SwInsertTableFlags::DefaultBorder, 0), 120, 1);
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->Down(/*bSelect=*/false);
    for (int i = 1; i <= 120; ++i)
    {
        pWrtShell->Insert("Row " + OUString::number(i));
        pWrtShell->GoNextCell(/*bAppendLine=*/false);
    }
    for (int i = 0; i < 60; ++i)
        pWrtShell->Up(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();
    const SwRect& rCaret = pWrtShell->GetCharRect();
    pXTextDocument->setClientVisibleArea(
        tools::Rectangle(0, rCaret.Top() - 7000, 12240, rCaret.Top() + 8840));

    // When the reader is given the paragraphs around it:
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    pWrtShell->Up(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(aView.m_aA11yFocusedCell.get_child_optional("paragraph.table.rows"));

    // Then none of them is a cell of the table, given or not:
    for (const char* pRegion : { "paragraph.before", "paragraph.after" })
    {
        if (auto oParagraphs = aView.m_aA11yFocusedCell.get_child_optional(pRegion))
        {
            for (const auto& rParagraph : *oParagraphs)
                CPPUNIT_ASSERT(!rParagraph.second.get_value<std::string>().starts_with("Row "));
        }
    }
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yContextReachesEntriesOnceLaidOut)
{
    // Given a table of contents near the end of a page, with the caret in it, the visible area
    // around it and a screen reader on:
    SwXTextDocument* pXTextDocument = createDoc("a11y-toc-update.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->Down(/*bSelect=*/false);
    const SwRect& rCaret = pWrtShell->GetCharRect();
    pXTextDocument->setClientVisibleArea(
        tools::Rectangle(0, rCaret.Top() - 2000, 12240, rCaret.Top() + 2000));
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    Scheduler::ProcessEventsToIdle();

    // When the user updates the table of contents, the entries on the next page are not laid out
    // yet, so the reader is given only the ones before them:
    comphelper::dispatchCommand(u".uno:UpdateCurIndex"_ustr, {});
    const size_t nGivenBeforeLayout = aView.m_aA11yFocusedParagraph.get_child("after").size();
    CPPUNIT_ASSERT_GREATER(size_t(0), nGivenBeforeLayout);

    // And when Writer lays out those entries:
    Scheduler::ProcessEventsToIdle();

    // Then the reader is given the paragraphs after the caret again, now with those entries, and
    // the caret paragraph as before:
    const boost::property_tree::ptree& rAfter = aView.m_aA11yFocusedParagraph.get_child("after");
    // Without the fix, the reader kept only the entries that were laid out at the update.
    CPPUNIT_ASSERT_GREATER(nGivenBeforeLayout, rAfter.size());
    CPPUNIT_ASSERT_EQUAL(1, aView.m_aA11yFocusedParagraph.get<int>("contextOnly", 0));
    CPPUNIT_ASSERT_EQUAL(std::string("Contents"),
                         aView.m_aA11yFocusedParagraph.get<std::string>("content"));
    for (const auto& rParagraph : rAfter)
    {
        const std::string aText = rParagraph.second.get_value<std::string>();
        CPPUNIT_ASSERT_MESSAGE(aText, aText.starts_with("Heading "));
    }
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yContextEndsBeforeEntriesNotLaidOut)
{
    // Given a table of contents near the end of a page, with the caret in it, the visible area
    // around it and a screen reader on:
    SwXTextDocument* pXTextDocument = createDoc("a11y-toc-update.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->Down(/*bSelect=*/false);
    const SwRect& rCaret = pWrtShell->GetCharRect();
    pXTextDocument->setClientVisibleArea(
        tools::Rectangle(0, rCaret.Top() - 2000, 12240, rCaret.Top() + 2000));
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    Scheduler::ProcessEventsToIdle();

    // When the user updates the table of contents, which leaves the entries on the next page not
    // laid out yet:
    dispatchCommand(mxComponent, u".uno:UpdateCurIndex"_ustr, {});

    // Then each paragraph given after the caret is an entry with its text and its link:
    const boost::property_tree::ptree& rAfter = aView.m_aA11yFocusedParagraph.get_child("after");
    const boost::property_tree::ptree& rAfterLinks
        = aView.m_aA11yFocusedParagraph.get_child("afterLinks");
    CPPUNIT_ASSERT(!rAfter.empty());
    CPPUNIT_ASSERT_EQUAL(rAfter.size(), rAfterLinks.size());
    boost::property_tree::ptree::const_iterator itLinks = rAfterLinks.begin();
    for (const auto& rParagraph : rAfter)
    {
        const std::string aText = rParagraph.second.get_value<std::string>();
        // Without the fix, the entries not laid out were given with no text.
        CPPUNIT_ASSERT_MESSAGE(aText, aText.starts_with("Heading "));
        CPPUNIT_ASSERT_EQUAL(size_t(1), itLinks->second.size());
        const boost::property_tree::ptree& rLink = itLinks->second.begin()->second;
        CPPUNIT_ASSERT_EQUAL(static_cast<int>(aText.size()), rLink.get<int>("end"));
        ++itLinks;
    }
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yContextEndsAtTable)
{
    // Given the cursor in the last row of a table, with a paragraph either side of the table:
    createDoc();
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"Before the table."_ustr);
    pWrtShell->SplitNode();
    pWrtShell->InsertTable(SwInsertTableOptions(SwInsertTableFlags::DefaultBorder, 0), 2, 2);
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->Down(/*bSelect=*/false);
    for (int i = 1; i <= 4; ++i)
    {
        pWrtShell->Insert("Cell " + OUString::number(i));
        pWrtShell->GoNextCell(/*bAppendLine=*/false);
    }
    pWrtShell->SttEndDoc(/*bStt=*/false);
    pWrtShell->Insert(u"After the table."_ustr);
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    pWrtShell->Up(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(std::string("Cell 3"),
                         aView.m_aA11yFocusedCell.get<std::string>("paragraph.content"));
    const boost::property_tree::ptree& rAroundTable
        = aView.m_aA11yFocusedCell.get_child("paragraph.before");
    CPPUNIT_ASSERT_EQUAL(size_t(1), rAroundTable.size());
    CPPUNIT_ASSERT_EQUAL(std::string("Before the table."),
                         rAroundTable.begin()->second.get_value<std::string>());

    // When the cursor leaves the table for the paragraph after it:
    // Writer tells a paragraph it has the focus only while its window has it, lost on idle here.
    pWrtShell->GetWin()->GrabFocus();
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then the paragraphs before it end at the table, with none of its cells:
    CPPUNIT_ASSERT_EQUAL(std::string("After the table."),
                         aView.m_aA11yFocusedCell.get<std::string>("paragraph.content"));
    const auto oBefore = aView.m_aA11yFocusedCell.get_child_optional("paragraph.before");
    CPPUNIT_ASSERT(!oBefore || oBefore->empty());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11ySplitTableWithRowAcrossPages)
{
    // Given a table whose second row is split across two pages:
    createDoc("a11y-split-row.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2), pWrtShell->GetPageCnt());

    // When the cursor goes to the row after it:
    pWrtShell->SttEndDoc(/*bStt=*/false);
    for (int i = 0; i < 8; ++i)
        pWrtShell->Up(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then the reader is given that row once, and the row count of the whole table:
    CPPUNIT_ASSERT_EQUAL(std::string("Row 3"),
                         aView.m_aA11yFocusedCell.get<std::string>("paragraph.content"));
    CPPUNIT_ASSERT_EQUAL(2, aView.m_aA11yFocusedCell.get<int>("row"));
    CPPUNIT_ASSERT_EQUAL(10, aView.m_aA11yFocusedCell.get<int>("paragraph.table.rowCount"));
    // And the split row once, with the text of both of its parts:
    int nSplitRows = 0;
    for (const auto& rRow : aView.m_aA11yFocusedCell.get_child("paragraph.table.rows"))
    {
        if (rRow.second.get<int>("row") != 1)
            continue;
        ++nSplitRows;
        const std::string aText
            = rRow.second.get_child("cells").begin()->second.get<std::string>("text");
        CPPUNIT_ASSERT(aText.starts_with("Tall 1\n"));
        CPPUNIT_ASSERT(aText.ends_with("\nTall 60"));
    }
    CPPUNIT_ASSERT_EQUAL(1, nSplitRows);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11ySplitTableWithPageHeaderAndFooter)
{
    // Given a table split across two pages that have a header and a footer:
    createDoc("a11y-split-table-header-footer.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2), pWrtShell->GetPageCnt());

    // When the cursor goes to a row on the second page:
    pWrtShell->SttEndDoc(/*bStt=*/false);
    for (int i = 0; i < 21; ++i)
        pWrtShell->Up(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2), pWrtShell->GetPhyPageNum());

    // Then the reader is given that row and the row count of the whole table:
    CPPUNIT_ASSERT_EQUAL(std::string("Row 60"),
                         aView.m_aA11yFocusedCell.get<std::string>("paragraph.content"));
    CPPUNIT_ASSERT_EQUAL(59, aView.m_aA11yFocusedCell.get<int>("row"));
    CPPUNIT_ASSERT_EQUAL(80, aView.m_aA11yFocusedCell.get<int>("paragraph.table.rowCount"));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11ySplitTableWithFloatingFrame)
{
    // Given a table split across two pages, with a frame floating at the bottom of the first:
    createDoc("a11y-split-table-frame.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2), pWrtShell->GetPageCnt());

    // When the cursor goes to a row on the second page:
    pWrtShell->SttEndDoc(/*bStt=*/false);
    for (int i = 0; i < 21; ++i)
        pWrtShell->Up(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2), pWrtShell->GetPhyPageNum());

    // Then the reader is given that row and the row count of the whole table:
    CPPUNIT_ASSERT_EQUAL(std::string("Row 60"),
                         aView.m_aA11yFocusedCell.get<std::string>("paragraph.content"));
    // Without the fix, the frame made the second page's piece a table of its own: row 7.
    CPPUNIT_ASSERT_EQUAL(59, aView.m_aA11yFocusedCell.get<int>("row"));
    CPPUNIT_ASSERT_EQUAL(80, aView.m_aA11yFocusedCell.get<int>("paragraph.table.rowCount"));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yFocusedParagraphLinkURLChangeSameText)
{
    // Given the cursor moving between two paragraphs of the same text and link:
    createDoc("a11y-hyperlink.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    pWrtShell->Down(/*bSelect=*/false);
    pWrtShell->Up(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();
    pWrtShell->EndOfSection(/*bSelect=*/false);
    pWrtShell->SttPara(/*bSelect=*/false);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 6, /*bBasicCall=*/false);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/true, 21, /*bBasicCall=*/false);
    Scheduler::ProcessEventsToIdle();

    // When only the URL of the second paragraph's link changes:
    pWrtShell->SetAttrItem(SwFormatINetFormat(u"https://www.example.org/"_ustr, OUString()));
    Scheduler::ProcessEventsToIdle();

    // Then the focused paragraph reports the new URL:
    boost::property_tree::ptree aLinks = aView.m_aA11yFocusedParagraph.get_child("links");
    CPPUNIT_ASSERT_EQUAL(size_t(1), aLinks.size());
    // Without the fix, the change was taken for one in the first paragraph and ignored.
    CPPUNIT_ASSERT_EQUAL(std::string("https://www.example.org/"),
                         aLinks.begin()->second.get<std::string>("url"));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yFocusedParagraphLinkURLChange)
{
    // Given a selected hyperlink:
    createDoc("a11y-hyperlink.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    pWrtShell->Down(/*bSelect=*/false);
    pWrtShell->Up(/*bSelect=*/false);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 6, /*bBasicCall=*/false);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/true, 21, /*bBasicCall=*/false);
    Scheduler::ProcessEventsToIdle();

    // When only its URL changes:
    pWrtShell->SetAttrItem(SwFormatINetFormat(u"https://www.example.org/"_ustr, OUString()));
    Scheduler::ProcessEventsToIdle();

    // Then the focused paragraph reports the new URL:
    boost::property_tree::ptree aLinks = aView.m_aA11yFocusedParagraph.get_child("links");
    CPPUNIT_ASSERT_EQUAL(size_t(1), aLinks.size());
    CPPUNIT_ASSERT_EQUAL(std::string("https://www.example.org/"),
                         aLinks.begin()->second.get<std::string>("url"));

    // And when the link is removed:
    dispatchCommand(mxComponent, u".uno:RemoveHyperlink"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    // Then the focused paragraph reports no link:
    CPPUNIT_ASSERT(!aView.m_aA11yFocusedParagraph.get_child_optional("links"));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yFocusedParagraphImage)
{
    // Given an image anchored as a character, in the paragraph after the first one:
    createDoc("a11y-image.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    pWrtShell->Down(/*bSelect=*/false);
    pWrtShell->Up(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then the paragraph after the caret reports the image:
    boost::property_tree::ptree aImages
        = aView.m_aA11yFocusedParagraph.get_child("afterImages").begin()->second;
    // Without the fix, there was no "afterImages" node.
    CPPUNIT_ASSERT_EQUAL(size_t(1), aImages.size());

    // And when the cursor moves into that paragraph:
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then the image is reported at the character standing for it, with its alternative text:
    CPPUNIT_ASSERT_EQUAL(std::string("Before \xef\xbf\xbc after."),
                         aView.m_aA11yFocusedParagraph.get<std::string>("content"));
    aImages = aView.m_aA11yFocusedParagraph.get_child("images");
    CPPUNIT_ASSERT_EQUAL(size_t(1), aImages.size());
    const boost::property_tree::ptree& rImage = aImages.begin()->second;
    CPPUNIT_ASSERT_EQUAL(7, rImage.get<int>("position"));
    CPPUNIT_ASSERT_EQUAL(std::string("A red square"), rImage.get<std::string>("name"));
    CPPUNIT_ASSERT_EQUAL(std::string("A small square filled with red"),
                         rImage.get<std::string>("description"));
    CPPUNIT_ASSERT(!rImage.get_child_optional("kind"));
    // Without the fix, there was no object name, which the client selects the image by.
    CPPUNIT_ASSERT_EQUAL(std::string("Image1"), rImage.get<std::string>("objectName", ""));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yFocusedParagraphAnchoredImages)
{
    // Given an image anchored to a character of the second paragraph, and one anchored to the
    // third paragraph:
    createDoc("a11y-anchored-image.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    pWrtShell->Down(/*bSelect=*/false);
    pWrtShell->Up(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // When the cursor moves into the second paragraph:
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then its image is reported at its anchor, which takes no character of the text:
    CPPUNIT_ASSERT_EQUAL(std::string("Tied here."),
                         aView.m_aA11yFocusedParagraph.get<std::string>("content"));
    auto oImages = aView.m_aA11yFocusedParagraph.get_child_optional("images");
    // Without the fix, there was no "images" node.
    CPPUNIT_ASSERT(oImages);
    CPPUNIT_ASSERT_EQUAL(size_t(1), oImages->size());
    const boost::property_tree::ptree& rImage = oImages->begin()->second;
    CPPUNIT_ASSERT_EQUAL(5, rImage.get<int>("position"));
    CPPUNIT_ASSERT_EQUAL(std::string("A blue square"), rImage.get<std::string>("name"));
    CPPUNIT_ASSERT_EQUAL(std::string("A small square filled with blue"),
                         rImage.get<std::string>("description"));
    CPPUNIT_ASSERT(rImage.get<bool>("anchored"));
    // Without the fix, there was no object name, which the client selects the image by.
    CPPUNIT_ASSERT_EQUAL(std::string("Image1"), rImage.get<std::string>("objectName", ""));

    // And the paragraph after it reports the image anchored to it, at its start:
    const boost::property_tree::ptree& rAfter
        = aView.m_aA11yFocusedParagraph.get_child("afterImages").begin()->second;
    CPPUNIT_ASSERT_EQUAL(size_t(1), rAfter.size());
    const boost::property_tree::ptree& rParaImage = rAfter.begin()->second;
    CPPUNIT_ASSERT_EQUAL(0, rParaImage.get<int>("position"));
    CPPUNIT_ASSERT_EQUAL(std::string("A green square"), rParaImage.get<std::string>("name"));
    CPPUNIT_ASSERT(rParaImage.get<bool>("anchored"));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yFocusedParagraphComments)
{
    // Given a comment without a range, a range comment, and a range over two paragraphs:
    createDoc("a11y-comment.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    pWrtShell->Down(/*bSelect=*/false);
    pWrtShell->Up(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then the paragraph after the caret reports its comment:
    boost::property_tree::ptree aComments
        = aView.m_aA11yFocusedParagraph.get_child("afterComments").begin()->second;
    // Without the fix, there was no "afterComments" node.
    CPPUNIT_ASSERT_EQUAL(size_t(1), aComments.size());

    // And when the cursor moves into that paragraph:
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then the comment is the character standing for it, with its author and text:
    CPPUNIT_ASSERT_EQUAL(std::string("Before \xef\xbf\xbc" "after."),
                         aView.m_aA11yFocusedParagraph.get<std::string>("content"));
    aComments = aView.m_aA11yFocusedParagraph.get_child("comments");
    CPPUNIT_ASSERT_EQUAL(size_t(1), aComments.size());
    boost::property_tree::ptree aComment = aComments.begin()->second;
    CPPUNIT_ASSERT_EQUAL(7, aComment.get<int>("start"));
    CPPUNIT_ASSERT_EQUAL(8, aComment.get<int>("end"));
    CPPUNIT_ASSERT_EQUAL(std::string("Alice"), aComment.get<std::string>("author"));
    CPPUNIT_ASSERT_EQUAL(std::string("Check this word."), aComment.get<std::string>("text"));

    // And when the cursor moves into the paragraph with the range comment:
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then the range ends after the character of its anchor:
    CPPUNIT_ASSERT_EQUAL(std::string("A marked range\xef\xbf\xbc here."),
                         aView.m_aA11yFocusedParagraph.get<std::string>("content"));
    aComments = aView.m_aA11yFocusedParagraph.get_child("comments");
    CPPUNIT_ASSERT_EQUAL(size_t(1), aComments.size());
    aComment = aComments.begin()->second;
    CPPUNIT_ASSERT_EQUAL(2, aComment.get<int>("start"));
    CPPUNIT_ASSERT_EQUAL(15, aComment.get<int>("end"));
    CPPUNIT_ASSERT_EQUAL(std::string("Bob"), aComment.get<std::string>("author"));

    // And when the cursor moves into the paragraph where a range starts:
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then the range runs to the end of the paragraph:
    aComments = aView.m_aA11yFocusedParagraph.get_child("comments");
    CPPUNIT_ASSERT_EQUAL(size_t(1), aComments.size());
    aComment = aComments.begin()->second;
    CPPUNIT_ASSERT_EQUAL(5, aComment.get<int>("start"));
    CPPUNIT_ASSERT_EQUAL(8, aComment.get<int>("end"));
    CPPUNIT_ASSERT_EQUAL(std::string("Carol"), aComment.get<std::string>("author"));
    const std::string aId = aComment.get<std::string>("id");

    // And in the paragraph where it ends, it starts at the start of the paragraph:
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();
    aComments = aView.m_aA11yFocusedParagraph.get_child("comments");
    CPPUNIT_ASSERT_EQUAL(size_t(1), aComments.size());
    aComment = aComments.begin()->second;
    CPPUNIT_ASSERT_EQUAL(0, aComment.get<int>("start"));
    CPPUNIT_ASSERT_EQUAL(11, aComment.get<int>("end"));
    CPPUNIT_ASSERT_EQUAL(aId, aComment.get<std::string>("id"));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yFocusedParagraphShape)
{
    // Given a shape anchored as a character, in the paragraph after the first one:
    createDoc("a11y-shape.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    Scheduler::ProcessEventsToIdle();

    // When the cursor moves into that paragraph:
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then the paragraph is reported:
    // Without the fix, no paragraph was reported: its accessible object, kept alive by the shape's,
    // existed before the cursor came, so Writer sent no CHILD event for it.
    CPPUNIT_ASSERT_EQUAL(std::string("Before \xef\xbf\xbc after."),
                         aView.m_aA11yFocusedParagraph.get<std::string>("content", ""));

    // And the shape is reported as an image, at the character standing for it:
    // Without the fix, only images were reported, and there was no "images" node.
    boost::property_tree::ptree aImages = aView.m_aA11yFocusedParagraph.get_child("images");
    CPPUNIT_ASSERT_EQUAL(size_t(1), aImages.size());
    const boost::property_tree::ptree& rImage = aImages.begin()->second;
    CPPUNIT_ASSERT_EQUAL(7, rImage.get<int>("position"));
    // a shape's name is its object name followed by its title
    CPPUNIT_ASSERT_EQUAL(std::string("Shape 1 Blue box"), rImage.get<std::string>("name"));
    CPPUNIT_ASSERT_EQUAL(std::string("A small blue square"),
                         rImage.get<std::string>("description"));
    CPPUNIT_ASSERT_EQUAL(std::string("shape"), rImage.get<std::string>("kind", ""));
    // the object name holds no type, as Writer's object names are "Shape 1" and the like
    CPPUNIT_ASSERT_EQUAL(std::string("Rectangle"), rImage.get<std::string>("shapeType", ""));
    // no object name for a shape yet
    CPPUNIT_ASSERT(!rImage.get_child_optional("objectName"));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yFocusedParagraphCustomShape)
{
    // Given a custom shape, an ellipse, anchored as a character, without a title:
    createDoc("a11y-custom-shape.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    Scheduler::ProcessEventsToIdle();

    // When the cursor moves into its paragraph:
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then the shape is reported by its object name, with its type:
    boost::property_tree::ptree aImages = aView.m_aA11yFocusedParagraph.get_child("images");
    CPPUNIT_ASSERT_EQUAL(size_t(1), aImages.size());
    const boost::property_tree::ptree& rImage = aImages.begin()->second;
    CPPUNIT_ASSERT_EQUAL(std::string("Shape 1"), rImage.get<std::string>("name"));
    CPPUNIT_ASSERT_EQUAL(std::string("shape"), rImage.get<std::string>("kind", ""));
    // Without the fix, there was no "shapeType".
    CPPUNIT_ASSERT_EQUAL(std::string("Ellipse"), rImage.get<std::string>("shapeType", ""));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yFocusedParagraphEmbeddedObject)
{
    // Given a formula anchored as a character, with a title and a description:
    createDoc("a11y-embedded.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    Scheduler::ProcessEventsToIdle();

    // When the cursor moves into its paragraph:
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then the formula is reported as an image, by the title and description of its frame:
    CPPUNIT_ASSERT_EQUAL(std::string("Before \xef\xbf\xbc after."),
                         aView.m_aA11yFocusedParagraph.get<std::string>("content"));
    // Without the fix, only images were reported, and there was no "images" node.
    boost::property_tree::ptree aImages = aView.m_aA11yFocusedParagraph.get_child("images");
    CPPUNIT_ASSERT_EQUAL(size_t(1), aImages.size());
    const boost::property_tree::ptree& rImage = aImages.begin()->second;
    CPPUNIT_ASSERT_EQUAL(7, rImage.get<int>("position"));
    CPPUNIT_ASSERT_EQUAL(std::string("Half of b"), rImage.get<std::string>("name"));
    CPPUNIT_ASSERT_EQUAL(std::string("The letter b over the number 2"),
                         rImage.get<std::string>("description"));
    CPPUNIT_ASSERT_EQUAL(std::string("formula"), rImage.get<std::string>("kind", ""));
    // Without the fix, there was no object name.
    CPPUNIT_ASSERT_EQUAL(std::string("Object1"), rImage.get<std::string>("objectName", ""));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yFocusedParagraphEmbeddedKinds)
{
    // Given a formula, a chart and a spreadsheet anchored as characters:
    createDoc("a11y-embedded-kinds.odt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    Scheduler::ProcessEventsToIdle();

    // When the cursor moves into their paragraph:
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then each is reported with what it is:
    boost::property_tree::ptree aImages = aView.m_aA11yFocusedParagraph.get_child("images");
    CPPUNIT_ASSERT_EQUAL(size_t(3), aImages.size());
    auto it = aImages.begin();
    // Without the fix, no image had a kind.
    CPPUNIT_ASSERT_EQUAL(std::string("formula"), it->second.get<std::string>("kind", ""));
    CPPUNIT_ASSERT_EQUAL(std::string("chart"), (++it)->second.get<std::string>("kind", ""));
    CPPUNIT_ASSERT_EQUAL(std::string("object"), (++it)->second.get<std::string>("kind", ""));

    // And the formula and the spreadsheet, not started at load, were not started for that:
    const SwNodes& rNodes = getSwDoc()->GetNodes();
    for (SwNodeOffset n(0); n < rNodes.Count(); ++n)
    {
        SwOLENode* pOLENode = rNodes[n]->GetOLENode();
        if (!pOLENode || pOLENode->GetOLEObj().GetCurrentPersistName() == "Object 2")
            continue;
        CPPUNIT_ASSERT_EQUAL(embed::EmbedStates::LOADED,
                             pOLENode->GetOLEObj().GetOleRef()->getCurrentState());
    }
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yFocusedParagraphTextFrame)
{
    // Given a text frame anchored as a character, with a title and a description:
    createDoc("a11y-text-frame.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    Scheduler::ProcessEventsToIdle();

    // When the cursor moves into its paragraph:
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then the frame is reported like an image, by its title and description, as a frame:
    CPPUNIT_ASSERT_EQUAL(std::string("Before \xef\xbf\xbc after."),
                         aView.m_aA11yFocusedParagraph.get<std::string>("content"));
    // Without the fix, there was no "images" node.
    boost::property_tree::ptree aImages = aView.m_aA11yFocusedParagraph.get_child("images");
    CPPUNIT_ASSERT_EQUAL(size_t(1), aImages.size());
    const boost::property_tree::ptree& rImage = aImages.begin()->second;
    CPPUNIT_ASSERT_EQUAL(7, rImage.get<int>("position"));
    CPPUNIT_ASSERT_EQUAL(std::string("Note box"), rImage.get<std::string>("name"));
    CPPUNIT_ASSERT_EQUAL(std::string("A box beside the text"),
                         rImage.get<std::string>("description"));
    CPPUNIT_ASSERT_EQUAL(std::string("frame"), rImage.get<std::string>("kind", ""));
    // Without the fix, there was no object name.
    CPPUNIT_ASSERT_EQUAL(std::string("Frame1"), rImage.get<std::string>("objectName", ""));

    // And when the cursor moves on to the paragraph holding a frame anchored to it:
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then that frame is reported at the start of the paragraph, taking no character of the text:
    CPPUNIT_ASSERT_EQUAL(std::string("Ending with a frame."),
                         aView.m_aA11yFocusedParagraph.get<std::string>("content"));
    boost::property_tree::ptree aParaImages = aView.m_aA11yFocusedParagraph.get_child("images");
    CPPUNIT_ASSERT_EQUAL(size_t(1), aParaImages.size());
    const boost::property_tree::ptree& rParaFrame = aParaImages.begin()->second;
    CPPUNIT_ASSERT_EQUAL(0, rParaFrame.get<int>("position"));
    CPPUNIT_ASSERT_EQUAL(std::string("Frame2"), rParaFrame.get<std::string>("name"));
    CPPUNIT_ASSERT_EQUAL(std::string("frame"), rParaFrame.get<std::string>("kind", ""));
    CPPUNIT_ASSERT(rParaFrame.get<bool>("anchored"));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yRenamedFrames)
{
    // Given a text frame and an image without a title, in the paragraph of the cursor:
    createDoc("a11y-renamed-frames.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // When they get new names, as from their Options dialog page, and the cursor comes back to
    // their paragraph:
    mxComponent.queryThrow<text::XTextFramesSupplier>()
        ->getTextFrames()
        ->getByName(u"Frame_One"_ustr)
        .get<Reference<container::XNamed>>()
        ->setName(u"Frame_Two"_ustr);
    mxComponent.queryThrow<text::XTextGraphicObjectsSupplier>()
        ->getGraphicObjects()
        ->getByName(u"Image_One"_ustr)
        .get<Reference<container::XNamed>>()
        ->setName(u"Image_Two"_ustr);
    pWrtShell->Down(/*bSelect=*/false);
    pWrtShell->Up(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then they are reported by their new names:
    boost::property_tree::ptree aImages = aView.m_aA11yFocusedParagraph.get_child("images");
    CPPUNIT_ASSERT_EQUAL(size_t(2), aImages.size());
    auto it = aImages.begin();
    // Without the fix, the old names were reported
    CPPUNIT_ASSERT_EQUAL(std::string("Frame_Two"), it->second.get<std::string>("name"));
    ++it;
    CPPUNIT_ASSERT_EQUAL(std::string("Image_Two"), it->second.get<std::string>("name"));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yFocusedParagraphShapeAfterScroll)
{
    // Given a shape anchored as a character, in a paragraph farther than the paragraphs given
    // around the cursor:
    SwXTextDocument* pXTextDocument = createDoc("a11y-shape-far.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // When the client asks for the paragraph after a scroll that shows them all, and the cursor
    // then moves to the last one:
    pXTextDocument->setClientVisibleArea(tools::Rectangle(0, 0, 12240, 15840));
    pWrtShell->GetSfxViewShell()->getA11yFocusedParagraph();
    pWrtShell->SttEndDoc(/*bStt=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then that paragraph is reported:
    // Without the fix, the paragraphs collected for the client were not listened to, and Writer
    // sent no CHILD event for the last one, kept alive by the accessible object of its shape.
    CPPUNIT_ASSERT_EQUAL(std::string("Before \xef\xbf\xbc after."),
                         aView.m_aA11yFocusedParagraph.get<std::string>("content", ""));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yFocusedParagraphShapeAfterTable)
{
    // Given a cell with the same text as the first paragraph, farther than the paragraphs given
    // around the cursor, and a shape in the paragraph after the table:
    createDoc("a11y-shape-after-table.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    pWrtShell->Down(/*bSelect=*/false);
    pWrtShell->Up(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // When the cursor jumps into the cell, and then leaves the table into that paragraph:
    // Writer tells a paragraph it has the focus only while its window has it, lost on idle here.
    pWrtShell->GetWin()->GrabFocus();
    pWrtShell->GotoTable(UIName(u"T1"_ustr));
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(std::string("Same text."),
                         aView.m_aA11yFocusedCell.get<std::string>("paragraph.content", ""));
    pWrtShell->GetWin()->GrabFocus();
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then that paragraph is reported:
    // Without the fix, the paragraphs collected on entering a cell with unchanged text were not
    // listened to, and Writer sent no CHILD event for the one kept alive by its shape.
    CPPUNIT_ASSERT_EQUAL(std::string("Before \xef\xbf\xbc after."),
                         aView.m_aA11yFocusedCell.get<std::string>("paragraph.content", ""));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yShapeSelection)
{
    // Given a shape anchored as a character and one anchored to the next paragraph, and the
    // cursor at the end of the paragraph of the first one:
    SwXTextDocument* pXTextDocument = createDoc("a11y-shape.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    pWrtShell->Down(/*bSelect=*/false);
    pWrtShell->EndPara();
    Scheduler::ProcessEventsToIdle();

    // When a shape is selected from the keyboard (Shift+F4):
    dispatchCommand(mxComponent, u".uno:JumpToNextFrame"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    // Then the selection of the shape is reported, by its name:
    CPPUNIT_ASSERT_EQUAL(size_t(1), pWrtShell->GetSelectedObjCount());
    // Without the fix, a shape had no selection report.
    CPPUNIT_ASSERT_EQUAL(std::string("add"), aView.m_aA11ySelection.get<std::string>("action", ""));
    CPPUNIT_ASSERT_EQUAL(std::string("Shape 2 Red circle"),
                         aView.m_aA11ySelection.get<std::string>("name", ""));

    // And when the next one is selected (Tab, as Shift+F4 works from the text only):
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_TAB);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_TAB);
    Scheduler::ProcessEventsToIdle();

    // Then its selection is reported:
    CPPUNIT_ASSERT_EQUAL(std::string("add"), aView.m_aA11ySelection.get<std::string>("action", ""));
    CPPUNIT_ASSERT_EQUAL(std::string("Shape 1 Blue box"),
                         aView.m_aA11ySelection.get<std::string>("name", ""));

    // And when the cursor goes back to the text:
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_ESCAPE);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_ESCAPE);
    Scheduler::ProcessEventsToIdle();

    // Then the end of the selection is reported, as the client blocks typing until then:
    CPPUNIT_ASSERT_EQUAL(size_t(0), pWrtShell->GetSelectedObjCount());
    CPPUNIT_ASSERT_EQUAL(std::string("remove"),
                         aView.m_aA11ySelection.get<std::string>("action", ""));
    CPPUNIT_ASSERT_EQUAL(std::string("Shape 1 Blue box"),
                         aView.m_aA11ySelection.get<std::string>("name", ""));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yShapeTextEditingName)
{
    // Given a shape anchored as a character, selected from the keyboard (Shift+F4, then Tab):
    SwXTextDocument* pXTextDocument = createDoc("a11y-shape.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    pWrtShell->Down(/*bSelect=*/false);
    pWrtShell->EndPara();
    Scheduler::ProcessEventsToIdle();
    dispatchCommand(mxComponent, u".uno:JumpToNextFrame"_ustr, {});
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_TAB);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_TAB);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(std::string("Shape 1 Blue box"),
                         aView.m_aA11ySelection.get<std::string>("name", ""));

    // When editing its text starts (Enter):
    // the shape's text has the focus only while the window has it, which it loses on idle here
    pWrtShell->GetWin()->GrabFocus();
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_RETURN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_RETURN);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pWrtShell->GetDrawView()->IsTextEdit());

    // Then the start of editing is reported with the name of the shape:
    CPPUNIT_ASSERT_EQUAL(std::string("1"),
                         aView.m_aA11yEditingInSelection.get<std::string>("enabled", ""));
    // Without the fix, the paragraph around the shape replaced it as the selected object, and the
    // paragraph's name is empty.
    CPPUNIT_ASSERT_EQUAL(std::string("Shape 1 Blue box"),
                         aView.m_aA11yEditingInSelection.get<std::string>("selection", ""));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yShapeSelectionDelete)
{
    // Shift+F4 reaches the shape anchored to a paragraph, then Tab the one anchored as a character
    for (const auto & [ nTabs, aName ] : { std::pair(0, "Shape 2 Red circle"),
                                           std::pair(1, "Shape 1 Blue box") })
    {
        // Given a shape selected from the keyboard (Shift+F4, then Tab for the second):
        SwXTextDocument* pXTextDocument = createDoc("a11y-shape.fodt");
        SwTestViewCallback aView;
        SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
        pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
        pWrtShell->Down(/*bSelect=*/false);
        pWrtShell->EndPara();
        Scheduler::ProcessEventsToIdle();
        dispatchCommand(mxComponent, u".uno:JumpToNextFrame"_ustr, {});
        Scheduler::ProcessEventsToIdle();
        for (int i = 0; i < nTabs; ++i)
        {
            pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_TAB);
            pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_TAB);
            Scheduler::ProcessEventsToIdle();
        }
        CPPUNIT_ASSERT_EQUAL(std::string(aName),
                             aView.m_aA11ySelection.get<std::string>("name", ""));
        const int nReports = aView.m_nA11ySelectionCallbackCount;

        // When it is deleted:
        pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_DELETE);
        pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_DELETE);
        Scheduler::ProcessEventsToIdle();

        // Then the end of its selection is reported once, as the client blocks typing until then:
        CPPUNIT_ASSERT_EQUAL(size_t(0), pWrtShell->GetSelectedObjCount());
        // Without the fix, the deletion of the shape anchored to a paragraph was not reported.
        CPPUNIT_ASSERT_EQUAL_MESSAGE(aName, nReports + 1, aView.m_nA11ySelectionCallbackCount);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(aName, std::string("delete"),
                                     aView.m_aA11ySelection.get<std::string>("action", ""));
        CPPUNIT_ASSERT_EQUAL_MESSAGE(aName, std::string(aName),
                                     aView.m_aA11ySelection.get<std::string>("name", ""));
    }
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yTextFrameSelection)
{
    // Given a text frame anchored to a paragraph, and the cursor at the end of the paragraph
    // before, past the frame on its line:
    SwXTextDocument* pXTextDocument = createDoc("a11y-text-frame.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    pWrtShell->Down(/*bSelect=*/false);
    pWrtShell->EndPara();
    Scheduler::ProcessEventsToIdle();

    // When the frame is selected from the keyboard (Shift+F4):
    dispatchCommand(mxComponent, u".uno:JumpToNextFrame"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    // Then its selection is reported by its name, with the start of its text:
    CPPUNIT_ASSERT(pWrtShell->IsFrameSelected());
    // Without the fix, a text frame had no selection report.
    CPPUNIT_ASSERT_EQUAL(std::string("create"),
                         aView.m_aA11ySelection.get<std::string>("action", ""));
    CPPUNIT_ASSERT_EQUAL(std::string("Frame2"), aView.m_aA11ySelection.get<std::string>("name", ""));
    const std::string aText = aView.m_aA11ySelection.get<std::string>("text", "");
    CPPUNIT_ASSERT(aText.starts_with("Beside the paragraph, this frame holds"));
    CPPUNIT_ASSERT_LESSEQUAL(size_t(100), aText.size());

    // And when Enter takes the cursor into the frame's text:
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_RETURN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_RETURN);
    Scheduler::ProcessEventsToIdle();

    // Then the end of the selection is reported, and the paragraph of the frame is the focused one:
    CPPUNIT_ASSERT(!pWrtShell->IsFrameSelected());
    CPPUNIT_ASSERT_EQUAL(std::string("remove"),
                         aView.m_aA11ySelection.get<std::string>("action", ""));
    CPPUNIT_ASSERT_EQUAL(std::string("Frame2"), aView.m_aA11ySelection.get<std::string>("name", ""));
    CPPUNIT_ASSERT(aView.m_aA11yFocusedParagraph.get<std::string>("content", "")
                       .starts_with("Beside the paragraph, this frame holds"));

    // And when Escape selects the frame again:
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_ESCAPE);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_ESCAPE);
    Scheduler::ProcessEventsToIdle();

    // Then that selection is reported too:
    CPPUNIT_ASSERT(pWrtShell->IsFrameSelected());
    CPPUNIT_ASSERT_EQUAL(std::string("create"),
                         aView.m_aA11ySelection.get<std::string>("action", ""));
    CPPUNIT_ASSERT_EQUAL(std::string("Frame2"), aView.m_aA11ySelection.get<std::string>("name", ""));

    // And when a second Escape goes back to the text, the end of the selection is reported:
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_ESCAPE);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_ESCAPE);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!pWrtShell->IsFrameSelected());
    CPPUNIT_ASSERT_EQUAL(std::string("remove"),
                         aView.m_aA11ySelection.get<std::string>("action", ""));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yTextFrameSelectionObjectNames)
{
    // Given a text frame holding a frame right after a word, and a comment right after the frame:
    createDoc("a11y-frame-in-frame.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    Scheduler::ProcessEventsToIdle();

    // When the outer frame is selected from the keyboard (Shift+F4):
    dispatchCommand(mxComponent, u".uno:JumpToNextFrame"_ustr, {});

    // Then its text has the inner frame's title set off by spaces, and no comment anchor:
    CPPUNIT_ASSERT(pWrtShell->IsFrameSelected());
    CPPUNIT_ASSERT_EQUAL(std::string("Outer"), aView.m_aA11ySelection.get<std::string>("name", ""));
    // Without the fix, the frame and the comment were U+FFFC:
    CPPUNIT_ASSERT_EQUAL(std::string("Outer text Inner box with a remark here. \n"),
                         aView.m_aA11ySelection.get<std::string>("text", ""));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yFloatingTableSelection)
{
    // Given a floating table split over two pages, A1 on the first and A2 on the second, and the
    // cursor in the paragraph before it:
    createDoc("a11y-floating-table.docx");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    Scheduler::ProcessEventsToIdle();

    // When the frame holding the table is selected from the keyboard (Shift+F4):
    dispatchCommand(mxComponent, u".uno:JumpToNextFrame"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    // Then the selection is reported as the table's, by its name and the text of its cells, as the
    // frame is no frame to the user:
    CPPUNIT_ASSERT(pWrtShell->IsFrameSelected());
    CPPUNIT_ASSERT_EQUAL(std::string("create"),
                         aView.m_aA11ySelection.get<std::string>("action", ""));
    // Without the fix, a text frame had no selection report.
    // Writer selects the first part of the table, whose accessible name carries its page number
    CPPUNIT_ASSERT_EQUAL(std::string("Table1-1"), aView.m_aA11ySelection.get<std::string>("name", ""));
    CPPUNIT_ASSERT_EQUAL(std::string("A1 \n"), aView.m_aA11ySelection.get<std::string>("text", ""));

    // And when Enter takes the cursor into the table:
    SwXTextDocument* pXTextDocument = getSwTextDoc();
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_RETURN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_RETURN);
    Scheduler::ProcessEventsToIdle();

    // Then the end of the selection is reported by the table's name too, and the cursor is in A1:
    CPPUNIT_ASSERT(!pWrtShell->IsFrameSelected());
    CPPUNIT_ASSERT_EQUAL(std::string("remove"),
                         aView.m_aA11ySelection.get<std::string>("action", ""));
    CPPUNIT_ASSERT_EQUAL(std::string("Table1-1"), aView.m_aA11ySelection.get<std::string>("name", ""));
    // a paragraph in a table comes with its cell
    CPPUNIT_ASSERT_EQUAL(std::string("A1"),
                         aView.m_aA11yFocusedCell.get<std::string>("paragraph.content", ""));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yFloatingTableDeletion)
{
    // Given a selected floating table:
    SwXTextDocument* pXTextDocument = createDoc("a11y-floating-table.docx");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    Scheduler::ProcessEventsToIdle();
    dispatchCommand(mxComponent, u".uno:JumpToNextFrame"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(std::string("Table1-1"), aView.m_aA11ySelection.get<std::string>("name", ""));

    // When it is deleted:
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_DELETE);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_DELETE);
    Scheduler::ProcessEventsToIdle();

    // Then its deletion is reported by the table's name, given while it still had its table:
    CPPUNIT_ASSERT(!pWrtShell->IsFrameSelected());
    CPPUNIT_ASSERT_EQUAL(std::string("delete"),
                         aView.m_aA11ySelection.get<std::string>("action", ""));
    // Without the fix, the frame's own name was reported.
    CPPUNIT_ASSERT_EQUAL(std::string("Table1-1"), aView.m_aA11ySelection.get<std::string>("name", ""));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yFocusedParagraphContentControl)
{
    // Given a content control in the paragraph after the first one:
    createDoc("a11y-content-control.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    Scheduler::ProcessEventsToIdle();

    // When the cursor moves into that paragraph:
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then the paragraph text holds no dummy char of the content control:
    // Without the fix, the start one was reported as U+FFFC, and the end one as U+0001.
    CPPUNIT_ASSERT_EQUAL(std::string("Notes: Some notes end."),
                         aView.m_aA11yFocusedParagraph.get<std::string>("content", ""));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yFocusedParagraphContentControls)
{
    // Given a checkbox, a drop-down and a plain text control in the paragraph after the first one:
    createDoc("a11y-content-controls.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    Scheduler::ProcessEventsToIdle();

    // When the cursor moves into that paragraph:
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then they are reported for it, each by the range of its content:
    // Without the fix, there was no "contentControls" node.
    CPPUNIT_ASSERT_EQUAL(std::string("Agree: o, colour: red, name: Type a name."),
                         aView.m_aA11yFocusedParagraph.get<std::string>("content", ""));
    const boost::property_tree::ptree& rControls
        = aView.m_aA11yFocusedParagraph.get_child("contentControls");
    CPPUNIT_ASSERT_EQUAL(size_t(3), rControls.size());
    auto it = rControls.begin();
    const boost::property_tree::ptree& rCheckbox = (it++)->second;
    CPPUNIT_ASSERT_EQUAL(7, rCheckbox.get<int>("start"));
    CPPUNIT_ASSERT_EQUAL(8, rCheckbox.get<int>("end"));
    CPPUNIT_ASSERT_EQUAL(std::string("checkbox"), rCheckbox.get<std::string>("type"));
    CPPUNIT_ASSERT_EQUAL(std::string("Agreement"), rCheckbox.get<std::string>("alias", ""));
    CPPUNIT_ASSERT_EQUAL(std::string("false"), rCheckbox.get<std::string>("checked", ""));
    const boost::property_tree::ptree& rDropDown = (it++)->second;
    CPPUNIT_ASSERT_EQUAL(18, rDropDown.get<int>("start"));
    CPPUNIT_ASSERT_EQUAL(21, rDropDown.get<int>("end"));
    CPPUNIT_ASSERT_EQUAL(std::string("dropDown"), rDropDown.get<std::string>("type"));
    CPPUNIT_ASSERT_EQUAL(std::string("Colour"), rDropDown.get<std::string>("alias", ""));
    CPPUNIT_ASSERT(!rDropDown.get_optional<std::string>("checked"));
    const boost::property_tree::ptree& rPlainText = it->second;
    CPPUNIT_ASSERT_EQUAL(29, rPlainText.get<int>("start"));
    CPPUNIT_ASSERT_EQUAL(40, rPlainText.get<int>("end"));
    CPPUNIT_ASSERT_EQUAL(std::string("plainText"), rPlainText.get<std::string>("type"));
    CPPUNIT_ASSERT(!rPlainText.get_optional<std::string>("alias"));
    // its text is the placeholder, not content
    CPPUNIT_ASSERT_EQUAL(std::string("true"), rPlainText.get<std::string>("placeholder", ""));

    // And when the cursor moves back up, they are reported for the paragraph after it:
    pWrtShell->Up(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();
    const boost::property_tree::ptree& rAfter
        = aView.m_aA11yFocusedParagraph.get_child("afterContentControls").begin()->second;
    CPPUNIT_ASSERT_EQUAL(size_t(3), rAfter.size());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yFocusedParagraphFormats)
{
    // Given a paragraph after the first one with bold text in two fonts, italic, underlined,
    // struck, superscript and subscript text:
    createDoc("a11y-formatting.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    Scheduler::ProcessEventsToIdle();

    // When the caret moves into that paragraph:
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then each formatted run is reported by its range, the bold one once across its two fonts:
    CPPUNIT_ASSERT_EQUAL(std::string("A bold italic under struck x2 H2O end."),
                         aView.m_aA11yFocusedParagraph.get<std::string>("content", ""));
    // Without the fix, there was no "formats" node.
    CPPUNIT_ASSERT(aView.m_aA11yFocusedParagraph.get_child_optional("formats"));
    const boost::property_tree::ptree& rFormats
        = aView.m_aA11yFocusedParagraph.get_child("formats");
    CPPUNIT_ASSERT_EQUAL(size_t(6), rFormats.size());
    auto it = rFormats.begin();
    auto check = [](const boost::property_tree::ptree& rFormat, int nStart, int nEnd,
                    const char* pFlag, const char* pValue) {
        CPPUNIT_ASSERT_EQUAL(nStart, rFormat.get<int>("start"));
        CPPUNIT_ASSERT_EQUAL(nEnd, rFormat.get<int>("end"));
        CPPUNIT_ASSERT_EQUAL(std::string(pValue), rFormat.get<std::string>(pFlag, ""));
        // only the flags that are set
        CPPUNIT_ASSERT_EQUAL(size_t(3), rFormat.size());
    };
    check((it++)->second, 2, 6, "bold", "true");
    check((it++)->second, 7, 13, "italic", "true");
    check((it++)->second, 14, 19, "underline", "true");
    check((it++)->second, 20, 26, "strikethrough", "true");
    check((it++)->second, 28, 29, "escapement", "super");
    check(it->second, 31, 32, "escapement", "sub");

    // And when its first character is selected (Shift+Right), and then made bold (Ctrl+B):
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/true, 1, /*bBasicCall=*/false);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(size_t(6), aView.m_aA11yFocusedParagraph.get_child("formats").size());
    dispatchCommand(mxComponent, u".uno:Bold"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    // Then the paragraph is reported again, with that run:
    const boost::property_tree::ptree& rNewFormats
        = aView.m_aA11yFocusedParagraph.get_child("formats");
    CPPUNIT_ASSERT_EQUAL(size_t(7), rNewFormats.size());
    check(rNewFormats.begin()->second, 0, 1, "bold", "true");

    // And when the caret moves back up, the runs are reported for the paragraph after it:
    pWrtShell->Up(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(
        size_t(7), aView.m_aA11yFocusedParagraph.get_child("afterFormats").begin()->second.size());
    // and none for the first paragraph, which has none
    CPPUNIT_ASSERT(!aView.m_aA11yFocusedParagraph.get_child_optional("formats"));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yFocusedParagraphFormatKinds)
{
    // Given paragraphs bold by their style, bold next to bold italic, Asian text bold by its own
    // weight next to Latin text with only that weight, and a bold run over several lines:
    createDoc("a11y-formatting.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    auto formats = [&](sal_uInt16 nDown) {
        pWrtShell->Down(/*bSelect=*/false, nDown);
        Scheduler::ProcessEventsToIdle();
        return aView.m_aA11yFocusedParagraph.get_child("formats");
    };

    // When the caret moves into each of them, then the runs are reported as displayed:
    // the paragraph style
    boost::property_tree::ptree aFormats = formats(2);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aFormats.size());
    CPPUNIT_ASSERT_EQUAL(0, aFormats.begin()->second.get<int>("start"));
    CPPUNIT_ASSERT_EQUAL(9, aFormats.begin()->second.get<int>("end"));
    CPPUNIT_ASSERT_EQUAL(std::string("true"), aFormats.begin()->second.get<std::string>("bold"));
    // two runs, as their formats differ
    aFormats = formats(1);
    CPPUNIT_ASSERT_EQUAL(size_t(2), aFormats.size());
    auto it = aFormats.begin();
    CPPUNIT_ASSERT_EQUAL(0, it->second.get<int>("start"));
    CPPUNIT_ASSERT_EQUAL(4, it->second.get<int>("end"));
    CPPUNIT_ASSERT_EQUAL(std::string("true"), it->second.get<std::string>("bold"));
    CPPUNIT_ASSERT(!it->second.get_optional<std::string>("italic"));
    ++it;
    CPPUNIT_ASSERT_EQUAL(4, it->second.get<int>("start"));
    CPPUNIT_ASSERT_EQUAL(8, it->second.get<int>("end"));
    CPPUNIT_ASSERT_EQUAL(std::string("true"), it->second.get<std::string>("bold"));
    CPPUNIT_ASSERT_EQUAL(std::string("true"), it->second.get<std::string>("italic"));
    // the weight of the script of each run
    // Without the fix, Asian text bold by its own weight was not reported as bold.
    aFormats = formats(1);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aFormats.size());
    CPPUNIT_ASSERT_EQUAL(0, aFormats.begin()->second.get<int>("start"));
    CPPUNIT_ASSERT_EQUAL(2, aFormats.begin()->second.get<int>("end"));
    // one run over the line ends
    aFormats = formats(1);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aFormats.size());
    CPPUNIT_ASSERT_EQUAL(0, aFormats.begin()->second.get<int>("start"));
    CPPUNIT_ASSERT_EQUAL(251, aFormats.begin()->second.get<int>("end"));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yFocusedParagraphFormatsTrackedChange)
{
    // Given the formatted paragraph after the first one, and changes recorded:
    createDoc("a11y-formatting.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr,
                    { comphelper::makePropertyValue(u"TrackChanges"_ustr, true) });
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // When text is typed at its start, the last of it inside that insertion:
    pWrtShell->Insert(u"XY"_ustr);
    pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);
    pWrtShell->Insert(u"Z"_ustr);
    Scheduler::ProcessEventsToIdle();

    // Then the runs are those of the character formatting alone, moved by the insertion:
    // Without the fix, the plain runs were reported as underlined, as an insertion is shown.
    CPPUNIT_ASSERT_EQUAL(std::string("XZYA bold italic under struck x2 H2O end."),
                         aView.m_aA11yFocusedParagraph.get<std::string>("content", ""));
    const boost::property_tree::ptree& rFormats
        = aView.m_aA11yFocusedParagraph.get_child("formats");
    CPPUNIT_ASSERT_EQUAL(size_t(6), rFormats.size());
    const boost::property_tree::ptree& rBold = rFormats.begin()->second;
    CPPUNIT_ASSERT_EQUAL(5, rBold.get<int>("start"));
    CPPUNIT_ASSERT_EQUAL(9, rBold.get<int>("end"));
    CPPUNIT_ASSERT(!rBold.get_optional<std::string>("underline"));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yFocusedParagraphChanges)
{
    // Given a paragraph after the first one with an insertion, a deletion and an attribute change:
    createDoc("a11y-tracked-changes.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    Scheduler::ProcessEventsToIdle();

    // When the caret moves into that paragraph:
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then each change is reported by its range and type, the deleted text in the content:
    CPPUNIT_ASSERT_EQUAL(std::string("Keep fresh and lazy then warm end."),
                         aView.m_aA11yFocusedParagraph.get<std::string>("content", ""));
    // Without the fix, there was no "changes" node.
    CPPUNIT_ASSERT(aView.m_aA11yFocusedParagraph.get_child_optional("changes"));
    auto check
        = [](const boost::property_tree::ptree& rChange, int nStart, int nEnd, const char* pType) {
              CPPUNIT_ASSERT_EQUAL(nStart, rChange.get<int>("start"));
              CPPUNIT_ASSERT_EQUAL(nEnd, rChange.get<int>("end"));
              CPPUNIT_ASSERT_EQUAL(std::string(pType), rChange.get<std::string>("type"));
          };
    {
        const boost::property_tree::ptree& rChanges
            = aView.m_aA11yFocusedParagraph.get_child("changes");
        CPPUNIT_ASSERT_EQUAL(size_t(3), rChanges.size());
        auto it = rChanges.begin();
        check((it++)->second, 5, 10, "insertion");
        check((it++)->second, 15, 20, "deletion");
        check(it->second, 25, 29, "attributes");
    }

    // And when the insertion is accepted, the text staying the same:
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 6, /*bBasicCall=*/false);
    dispatchCommand(mxComponent, u".uno:AcceptTrackedChange"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    // Then the paragraph is reported again, without it:
    {
        const boost::property_tree::ptree& rChanges
            = aView.m_aA11yFocusedParagraph.get_child("changes");
        CPPUNIT_ASSERT_EQUAL(size_t(2), rChanges.size());
        check(rChanges.begin()->second, 15, 20, "deletion");
    }

    // And when the caret moves back up, the changes are reported for the paragraph after it:
    pWrtShell->Up(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(
        size_t(2), aView.m_aA11yFocusedParagraph.get_child("afterChanges").begin()->second.size());
    CPPUNIT_ASSERT(!aView.m_aA11yFocusedParagraph.get_child_optional("changes"));

    // And a paragraph inserted whole is reported as one insertion, from its start to its end:
    pWrtShell->Down(/*bSelect=*/false, 2);
    Scheduler::ProcessEventsToIdle();
    {
        const boost::property_tree::ptree& rChanges
            = aView.m_aA11yFocusedParagraph.get_child("changes");
        CPPUNIT_ASSERT_EQUAL(size_t(1), rChanges.size());
        check(rChanges.begin()->second, 0, 13, "insertion");
    }
    pWrtShell->Up(/*bSelect=*/false, 2);

    // And when the changes are hidden, none is reported, nor the deleted text:
    dispatchCommand(mxComponent, u".uno:ShowTrackedChanges"_ustr, {});
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(std::string("Keep fresh and then warm end."),
                         aView.m_aA11yFocusedParagraph.get<std::string>("content", ""));
    CPPUNIT_ASSERT(!aView.m_aA11yFocusedParagraph.get_child_optional("changes"));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yFocusedParagraphChangeAuthors)
{
    // Given a paragraph with an insertion by Ann, a deletion by Ben and an attribute change by Ann:
    createDoc("a11y-tracked-changes.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    Scheduler::ProcessEventsToIdle();

    // When the caret moves into that paragraph:
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then each change is reported with its author and its time:
    const boost::property_tree::ptree& rChanges
        = aView.m_aA11yFocusedParagraph.get_child("changes");
    CPPUNIT_ASSERT_EQUAL(size_t(3), rChanges.size());
    auto check = [](const boost::property_tree::ptree& rChange, const char* pAuthor,
                    const char* pDateTime) {
        CPPUNIT_ASSERT_EQUAL(std::string(pAuthor), rChange.get<std::string>("author", ""));
        CPPUNIT_ASSERT_EQUAL(std::string(pDateTime), rChange.get<std::string>("dateTime", ""));
    };
    auto it = rChanges.begin();
    // Without the fix, a change had no author.
    check((it++)->second, "Ann", "2026-01-02T10:00:00");
    check((it++)->second, "Ben", "2026-01-03T11:00:00");
    check(it->second, "Ann", "2026-01-04T12:00:00");
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yFocusedParagraphChangeTimes)
{
    // Given "Keep " with an insertion by Ann at midnight, then a paragraph starting with a
    // formatting change by Ben at a time with a fraction of a second, then a deletion by Cid with
    // no date (1970-01-01, which Writer reads as no date):
    createDoc("a11y-tracked-change-times.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    Scheduler::ProcessEventsToIdle();

    // When the paragraph with the insertion is joined with the next one, changes not being
    // recorded, so that the formatting change starts where the insertion ends:
    pWrtShell->Down(/*bSelect=*/false);
    const SwTextNode* pNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    SwPaM aJoin(*pNode, pNode->Len(), *pNode->GetNodes()[pNode->GetIndex() + 1], 0);
    getSwDoc()->getIDocumentContentOperations().DeleteAndJoin(aJoin);
    // report the joined paragraph anew
    pWrtShell->Up(/*bSelect=*/false);
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then each change has its own author, and its time with the time of day in whole seconds:
    CPPUNIT_ASSERT_EQUAL(std::string("Keep freshheavy end."),
                         aView.m_aA11yFocusedParagraph.get<std::string>("content", ""));
    const boost::property_tree::ptree& rChanges
        = aView.m_aA11yFocusedParagraph.get_child("changes");
    CPPUNIT_ASSERT_EQUAL(size_t(2), rChanges.size());
    const boost::property_tree::ptree& rInsertion = rChanges.begin()->second;
    CPPUNIT_ASSERT_EQUAL(5, rInsertion.get<int>("start"));
    CPPUNIT_ASSERT_EQUAL(10, rInsertion.get<int>("end"));
    CPPUNIT_ASSERT_EQUAL(std::string("Ann"), rInsertion.get<std::string>("author", ""));
    CPPUNIT_ASSERT_EQUAL(std::string("2026-01-02T00:00:00"),
                         rInsertion.get<std::string>("dateTime", ""));
    const boost::property_tree::ptree& rFormatting = std::next(rChanges.begin())->second;
    CPPUNIT_ASSERT_EQUAL(10, rFormatting.get<int>("start"));
    CPPUNIT_ASSERT_EQUAL(15, rFormatting.get<int>("end"));
    CPPUNIT_ASSERT_EQUAL(std::string("attributes"), rFormatting.get<std::string>("type"));
    // not the author of the insertion before it
    CPPUNIT_ASSERT_EQUAL(std::string("Ben"), rFormatting.get<std::string>("author", ""));
    CPPUNIT_ASSERT_EQUAL(std::string("2026-01-03T11:00:00"),
                         rFormatting.get<std::string>("dateTime", ""));

    // And a change without a date has its author and no time:
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();
    const boost::property_tree::ptree& rDeletion
        = aView.m_aA11yFocusedParagraph.get_child("changes").begin()->second;
    CPPUNIT_ASSERT_EQUAL(std::string("Cid"), rDeletion.get<std::string>("author", ""));
    CPPUNIT_ASSERT(!rDeletion.get_optional<std::string>("dateTime"));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yFocusedParagraphStackedChanges)
{
    // Given the paragraph with changes, and changes recorded:
    createDoc("a11y-tracked-changes.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr,
                    { comphelper::makePropertyValue(u"TrackChanges"_ustr, true) });
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // When the inserted and the deleted text are made bold:
    auto makeBold = [&](sal_uInt16 nStart, sal_uInt16 nLength) {
        pWrtShell->SttPara(/*bSelect=*/false);
        pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, nStart, /*bBasicCall=*/false);
        pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/true, nLength,
                         /*bBasicCall=*/false);
        dispatchCommand(mxComponent, u".uno:Bold"_ustr, {});
        Scheduler::ProcessEventsToIdle();
    };
    makeBold(5, 5);
    makeBold(15, 5);

    // Then they are still reported as inserted and deleted, not as attribute changes:
    std::map<int, std::string> aTypes;
    for (const auto& rChange : aView.m_aA11yFocusedParagraph.get_child("changes"))
        aTypes[rChange.second.get<int>("start")] = rChange.second.get<std::string>("type");
    CPPUNIT_ASSERT_EQUAL(std::string("insertion"), aTypes[5]);
    CPPUNIT_ASSERT_EQUAL(std::string("deletion"), aTypes[15]);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yContextWithoutElements)
{
    // Given formatted paragraphs without links, images, comments or content controls:
    createDoc("a11y-formatting.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);

    // When the caret moves into the heading between them:
    pWrtShell->Down(/*bSelect=*/false, 2);
    Scheduler::ProcessEventsToIdle();

    // Then the lists of elements that no paragraph around it has are left out, and the formats
    // kept:
    const boost::property_tree::ptree& rParagraph = aView.m_aA11yFocusedParagraph;
    CPPUNIT_ASSERT_EQUAL(std::string("A heading"), rParagraph.get<std::string>("content", ""));
    // Without the fix, each list was there, with an empty entry for each paragraph
    for (const char* pName :
         { "beforeLinks", "afterLinks", "beforeImages", "afterImages", "beforeComments",
           "afterComments", "beforeContentControls", "afterContentControls" })
        CPPUNIT_ASSERT_MESSAGE(pName, !rParagraph.get_child_optional(pName));
    CPPUNIT_ASSERT(rParagraph.get_child_optional("beforeFormats"));
    CPPUNIT_ASSERT(rParagraph.get_child_optional("afterFormats"));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yLogToClientFollowsLogSelector)
{
    // Given the caret in a heading with paragraphs before and after it, and the log selector
    // a release coolwsd sets by default, which enables no engine log:
    createDoc("a11y-formatting.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    pWrtShell->Down(/*bSelect=*/false, 2);
    Scheduler::ProcessEventsToIdle();
    sal_detail_set_log_selector("-INFO-WARN");
    comphelper::ScopeGuard aSelectorGuard([] { sal_detail_set_log_selector(nullptr); });

    // When typing there:
    aView.m_nCoreLogCount = 0;
    pWrtShell->Insert(u"X"_ustr);
    Scheduler::ProcessEventsToIdle();

    // Then the paragraphs around it are given again, and no log message goes to the client:
    const boost::property_tree::ptree& rParagraph = aView.m_aA11yFocusedParagraph;
    CPPUNIT_ASSERT_EQUAL(std::string("XA heading"), rParagraph.get<std::string>("content", ""));
    CPPUNIT_ASSERT(rParagraph.get_child_optional("before"));
    CPPUNIT_ASSERT(rParagraph.get_child_optional("after"));
    // Without the fix, attaching to each of those paragraphs sent two log messages
    CPPUNIT_ASSERT_EQUAL(0, aView.m_nCoreLogCount);

    // And when the selector enables them, as a sallogoverride message can, and typing again:
    sal_detail_set_log_selector("+INFO.kit.a11y");
    pWrtShell->Insert(u"Y"_ustr);
    Scheduler::ProcessEventsToIdle();

    // Then they go to the client:
    CPPUNIT_ASSERT_GREATER(0, aView.m_nCoreLogCount);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yOffSendsNothing)
{
    // Given 121 paragraphs, the last one past the 100 children a walk of the tree visits, with
    // screen reader support on and the caret moved to the last one:
    createDoc();
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    for (int i = 1; i <= 120; ++i)
    {
        pWrtShell->Insert(OUString::number(i));
        pWrtShell->SplitNode();
    }
    pWrtShell->Insert(u"Last"_ustr);
    SfxViewShell* pViewShell = pWrtShell->GetSfxViewShell();
    pViewShell->SetKitAccessibilityState(true);
    pWrtShell->Up(/*bSelect=*/false);
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(std::string("Last"),
                         aView.m_aA11yFocusedParagraph.get<std::string>("content", ""));
    CPPUNIT_ASSERT_EQUAL(sal_Int64(121), pWrtShell->GetView()
                                             .GetEditWin()
                                             .GetAccessible()
                                             ->getAccessibleContext()
                                             ->getAccessibleChildCount());

    // When screen reader support is turned off, and the user types:
    pViewShell->SetKitAccessibilityState(false);
    aView.m_aA11yFocusedParagraph.clear();
    aView.m_nA11yCaretPosition = -1;
    pWrtShell->Insert(u"X"_ustr);
    Scheduler::ProcessEventsToIdle();

    // Then the view gets no callback about that paragraph.
    // Without the fix, it stayed attached, so its changes were sent.
    CPPUNIT_ASSERT(aView.m_aA11yFocusedParagraph.empty());
    CPPUNIT_ASSERT_EQUAL(-1, aView.m_nA11yCaretPosition);

    // And when a request for the paragraph arrives late, and the caret moves up:
    pViewShell->getA11yFocusedParagraph();
    pWrtShell->Up(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then the view gets no callback about the paragraph above either.
    // Without the fix, answering attached the paragraphs around the caret again.
    CPPUNIT_ASSERT(aView.m_aA11yFocusedParagraph.empty());
    CPPUNIT_ASSERT_EQUAL(-1, aView.m_nA11yCaretPosition);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yParagraphSplitOverPages)
{
    // Given a paragraph that continues on the second page, with screen reader support on:
    createDoc("a11y-split-paragraph.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2), pWrtShell->GetPageCnt());
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    Scheduler::ProcessEventsToIdle();

    // the text around the caret of the client is the text around the caret of the document
    auto checkCaret = [&aView, pWrtShell](const char* pStep) {
        Scheduler::ProcessEventsToIdle();
        const OUString& rText = pWrtShell->GetCursor()->GetPointNode().GetTextNode()->GetText();
        const sal_Int32 nCaret = pWrtShell->GetCursor()->GetPoint()->GetContentIndex();
        const OUString aContent
            = OUString::fromUtf8(aView.m_aA11yFocusedParagraph.get<std::string>("content"));
        const sal_Int32 nPosition = aView.m_nA11yCaretPosition;
        CPPUNIT_ASSERT_MESSAGE(pStep, nPosition >= 0);
        CPPUNIT_ASSERT_MESSAGE(pStep, nPosition <= aContent.getLength());
        const sal_Int32 nBefore = std::min<sal_Int32>(nPosition, 10);
        CPPUNIT_ASSERT_MESSAGE(pStep, nCaret >= nBefore);
        const sal_Int32 nAfter = std::min<sal_Int32>(
            { aContent.getLength() - nPosition, rText.getLength() - nCaret, 10 });
        CPPUNIT_ASSERT_EQUAL_MESSAGE(pStep, rText.copy(nCaret - nBefore, nBefore + nAfter),
                                     aContent.copy(nPosition - nBefore, nBefore + nAfter));
    };

    // When the caret moves over the page break, by lines and by characters:
    auto onFirstPage = [&aView]() {
        const std::string aContent = aView.m_aA11yFocusedParagraph.get<std::string>("content", "");
        return aContent.empty() || aContent.starts_with("word001");
    };
    for (int i = 0; i < 20 && onFirstPage(); ++i)
    {
        pWrtShell->Down(/*bSelect=*/false);
        Scheduler::ProcessEventsToIdle();
    }
    CPPUNIT_ASSERT(!onFirstPage());
    checkCaret("Down to the second page");
    pWrtShell->Up(/*bSelect=*/false);
    // Without the fix, the client kept the text of the second page, and its caret was at the
    // position in the text of the first page
    checkCaret("Up to the first page");
    pWrtShell->Down(/*bSelect=*/false);
    checkCaret("Down to the second page again");
    pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);
    // Without the fix, the client was not told that the caret moved
    checkCaret("Left to the first page");
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);
    checkCaret("Right to the second page");
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yHeaderFooterFootnote)
{
    // Given a document with a header, a footer and a footnote, with screen reader support on:
    createDoc("a11y-header-footer-footnote.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    Scheduler::ProcessEventsToIdle();

    // the client has the paragraph of the cursor
    auto checkParagraph = [&aView](const char* pStep, const char* pExpected) {
        Scheduler::ProcessEventsToIdle();
        CPPUNIT_ASSERT_EQUAL_MESSAGE(pStep, std::string(pExpected),
                                     aView.m_aA11yFocusedParagraph.get<std::string>("content", ""));
    };

    // When the cursor moves into the header, the footer and the footnote, and back:
    dispatchCommand(mxComponent, u".uno:JumpToHeader"_ustr, {});
    // Without the fix, the client received no message
    checkParagraph("Into the header", "Header text.");
    dispatchCommand(mxComponent, u".uno:JumpToHeader"_ustr, {});
    checkParagraph("Back from the header", "First paragraph.");
    dispatchCommand(mxComponent, u".uno:JumpToFooter"_ustr, {});
    checkParagraph("Into the footer", "Footer text.");
    dispatchCommand(mxComponent, u".uno:JumpToFooter"_ustr, {});
    checkParagraph("Back from the footer", "Last paragraph.");
    dispatchCommand(mxComponent, u".uno:JumpToPrevFootnote"_ustr, {});
    checkParagraph("Back to the anchor of the note", "Text with a note1 and more.");
    dispatchCommand(mxComponent, u".uno:JumpToFootnoteOrAnchor"_ustr, {});
    checkParagraph("Into the footnote", "The note text.");
    dispatchCommand(mxComponent, u".uno:JumpToFootnoteOrAnchor"_ustr, {});
    checkParagraph("Back from the footnote", "Text with a note1 and more.");
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yParagraphArea)
{
    // Given a document with a text frame in the header, a table in the footer, a footnote and an
    // endnote, with screen reader support on:
    SwXTextDocument* pXTextDocument = createDoc("a11y-paragraph-area.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    Scheduler::ProcessEventsToIdle();

    // the client has the paragraph of the cursor and the area holding it
    auto checkArea = [&aView](const char* pStep, const char* pContent, const char* pArea) {
        Scheduler::ProcessEventsToIdle();
        CPPUNIT_ASSERT_EQUAL_MESSAGE(pStep, std::string(pContent),
                                     aView.m_aA11yFocusedParagraph.get<std::string>("content", ""));
        CPPUNIT_ASSERT_EQUAL_MESSAGE(pStep, std::string(pArea),
                                     aView.m_aA11yFocusedParagraph.get<std::string>("area", ""));
    };

    // When the cursor moves into each area and back to the body text:
    const char* const pBody = "Text with a footnote1 and an endnotei.";
    dispatchCommand(mxComponent, u".uno:JumpToHeader"_ustr, {});
    // Without the fix, the message specified no area
    checkArea("Into the header", "Header text.", "header");
    dispatchCommand(mxComponent, u".uno:JumpToHeader"_ustr, {});
    checkArea("Back from the header", pBody, "");
    // Writer fires FOCUSED for a paragraph only while its window has the focus, lost on idle here
    pWrtShell->GetWin()->GrabFocus();
    dispatchCommand(mxComponent, u".uno:JumpToFooter"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    // a paragraph in a table cell is in the area holding the table
    CPPUNIT_ASSERT_EQUAL(std::string("Footer cell."),
                         aView.m_aA11yFocusedCell.get<std::string>("paragraph.content", ""));
    CPPUNIT_ASSERT_EQUAL(std::string("footer"),
                         aView.m_aA11yFocusedCell.get<std::string>("paragraph.area", ""));
    pWrtShell->GetWin()->GrabFocus();
    dispatchCommand(mxComponent, u".uno:JumpToFooter"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    // leaving the table is reported as a cell change
    CPPUNIT_ASSERT_EQUAL(std::string(pBody),
                         aView.m_aA11yFocusedCell.get<std::string>("paragraph.content", ""));
    CPPUNIT_ASSERT_EQUAL(std::string(""),
                         aView.m_aA11yFocusedCell.get<std::string>("paragraph.area", ""));
    pWrtShell->EndOfSection();
    dispatchCommand(mxComponent, u".uno:JumpToPrevFootnote"_ustr, {});
    dispatchCommand(mxComponent, u".uno:JumpToFootnoteOrAnchor"_ustr, {});
    checkArea("Into the endnote", "The endnote text.", "endnote");
    dispatchCommand(mxComponent, u".uno:JumpToFootnoteOrAnchor"_ustr, {});
    checkArea("Back from the endnote", pBody, "");
    dispatchCommand(mxComponent, u".uno:JumpToPrevFootnote"_ustr, {});
    dispatchCommand(mxComponent, u".uno:JumpToFootnoteOrAnchor"_ustr, {});
    checkArea("Into the footnote", "The footnote text.", "footnote");
    dispatchCommand(mxComponent, u".uno:JumpToFootnoteOrAnchor"_ustr, {});
    checkArea("Back from the footnote", pBody, "");
    dispatchCommand(mxComponent, u".uno:JumpToHeader"_ustr, {});
    dispatchCommand(mxComponent, u".uno:JumpToNextFrame"_ustr, {});
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, KEY_RETURN, KEY_RETURN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, KEY_RETURN, KEY_RETURN);
    // a text frame is in the area holding its anchor
    checkArea("Into the frame in the header", "Header frame text.", "header");
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yImageSelection)
{
    for (const char* pFile : { "a11y-image.fodt", "a11y-image-at-paragraph.fodt" })
    {
        // Given an image anchored as a character or to a paragraph, and the cursor in its
        // paragraph:
        SwXTextDocument* pXTextDocument = createDoc(pFile);
        SwTestViewCallback aView;
        SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
        pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
        pWrtShell->Down(/*bSelect=*/false);
        Scheduler::ProcessEventsToIdle();

        // When the image is selected from the keyboard (Shift+F4):
        dispatchCommand(mxComponent, u".uno:JumpToNextFrame"_ustr, {});
        Scheduler::ProcessEventsToIdle();

        // Then the selection of the image is reported, by its name:
        CPPUNIT_ASSERT_MESSAGE(pFile, pWrtShell->IsSelFrameMode());
        // Without the fix, an image anchored as a character had no selection report.
        CPPUNIT_ASSERT_EQUAL_MESSAGE(pFile, std::string("create"),
                                     aView.m_aA11ySelection.get<std::string>("action"));
        CPPUNIT_ASSERT_EQUAL_MESSAGE(pFile, std::string("A red square"),
                                     aView.m_aA11ySelection.get<std::string>("name"));
        // in no content control
        CPPUNIT_ASSERT_MESSAGE(pFile, !aView.m_aA11ySelection.get_child_optional("contentControl"));

        // And when the cursor goes back to the text:
        pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_ESCAPE);
        pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_ESCAPE);
        Scheduler::ProcessEventsToIdle();
        // Switch to the text shell (which handles the .uno:JumpToNextFrame dispatch below) now
        // rather than after the 120 ms of the view's shell timer, so we don't depend on timing:
        getSwDocShell()->GetView()->StopShellTimer();

        // Then the end of the selection is reported, as the client blocks typing until then:
        CPPUNIT_ASSERT_MESSAGE(pFile, !pWrtShell->IsSelFrameMode());
        // Without the fix, the end of the selection was never reported.
        CPPUNIT_ASSERT_EQUAL_MESSAGE(pFile, std::string("remove"),
                                     aView.m_aA11ySelection.get<std::string>("action"));
        CPPUNIT_ASSERT_EQUAL_MESSAGE(pFile, std::string("A red square"),
                                     aView.m_aA11ySelection.get<std::string>("name"));

        // And when the same image is selected again:
        aView.m_aA11ySelection.clear();
        dispatchCommand(mxComponent, u".uno:JumpToNextFrame"_ustr, {});
        Scheduler::ProcessEventsToIdle();

        // Then that selection is reported too:
        CPPUNIT_ASSERT_MESSAGE(pFile, pWrtShell->IsSelFrameMode());
        CPPUNIT_ASSERT_EQUAL_MESSAGE(pFile, std::string("create"),
                                     aView.m_aA11ySelection.get<std::string>("action"));
        CPPUNIT_ASSERT_EQUAL_MESSAGE(pFile, std::string("A red square"),
                                     aView.m_aA11ySelection.get<std::string>("name"));
    }
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yRenamedImageDeselection)
{
    for (const char* pFile : { "a11y-image.fodt", "a11y-image-at-paragraph.fodt" })
    {
        // Given a selected image, anchored as a character or to a paragraph:
        SwXTextDocument* pXTextDocument = createDoc(pFile);
        SwTestViewCallback aView;
        SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
        pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
        pWrtShell->Down(/*bSelect=*/false);
        dispatchCommand(mxComponent, u".uno:JumpToNextFrame"_ustr, {});
        Scheduler::ProcessEventsToIdle();
        CPPUNIT_ASSERT_MESSAGE(pFile, pWrtShell->IsSelFrameMode());

        // When it gets a new title, as from its Alt Text dialog, and the cursor goes back to the
        // text:
        mxComponent.queryThrow<text::XTextGraphicObjectsSupplier>()
            ->getGraphicObjects()
            ->getByName(u"Image1"_ustr)
            .get<Reference<beans::XPropertySet>>()
            ->setPropertyValue(u"Title"_ustr, Any(u"A blue square"_ustr));
        Scheduler::ProcessEventsToIdle();
        pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_ESCAPE);
        pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_ESCAPE);
        Scheduler::ProcessEventsToIdle();

        // Then the end of the selection is reported under the new title:
        CPPUNIT_ASSERT_EQUAL_MESSAGE(pFile, std::string("remove"),
                                     aView.m_aA11ySelection.get<std::string>("action"));
        // Without the fix, the old title "A red square" was reported.
        CPPUNIT_ASSERT_EQUAL_MESSAGE(pFile, std::string("A blue square"),
                                     aView.m_aA11ySelection.get<std::string>("name"));
    }
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yPictureControlSelection)
{
    // Given a picture content control showing its placeholder image, and the cursor in its
    // paragraph:
    createDoc("a11y-picture-control.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // When the image is selected from the keyboard (Shift+F4):
    dispatchCommand(mxComponent, u".uno:JumpToNextFrame"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    // Then the selection of the image is reported with its control:
    CPPUNIT_ASSERT(pWrtShell->IsSelFrameMode());
    CPPUNIT_ASSERT_EQUAL(std::string("create"), aView.m_aA11ySelection.get<std::string>("action"));
    CPPUNIT_ASSERT_EQUAL(std::string("Image1"), aView.m_aA11ySelection.get<std::string>("name"));
    // Without the fix, there was no "contentControl" node.
    CPPUNIT_ASSERT(aView.m_aA11ySelection.get_child_optional("contentControl"));
    const boost::property_tree::ptree& rControl
        = aView.m_aA11ySelection.get_child("contentControl");
    CPPUNIT_ASSERT_EQUAL(std::string("picture"), rControl.get<std::string>("type"));
    CPPUNIT_ASSERT_EQUAL(std::string("Portrait"), rControl.get<std::string>("alias", ""));
    CPPUNIT_ASSERT_EQUAL(std::string("true"), rControl.get<std::string>("placeholder", ""));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yFocusedParagraphBlockQuote)
{
    // Given a block quote with a link, after a plain paragraph:
    createDoc("a11y-blockquote.fodt");
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    pWrtShell->Down(/*bSelect=*/false);
    pWrtShell->Up(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // When the cursor moves into the block quote:
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then it is the focused paragraph, with its link:
    // Without the fix, no paragraph was reported at all.
    CPPUNIT_ASSERT_EQUAL(std::string("Quoted from the Collabora website."),
                         aView.m_aA11yFocusedParagraph.get<std::string>("content"));
    boost::property_tree::ptree aLinks = aView.m_aA11yFocusedParagraph.get_child("links");
    CPPUNIT_ASSERT_EQUAL(size_t(1), aLinks.size());
    CPPUNIT_ASSERT_EQUAL(std::string("https://www.collaboraoffice.com/"),
                         aLinks.begin()->second.get<std::string>("url"));

    // And when the cursor moves back up:
    pWrtShell->Up(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then the block quote is the paragraph after the caret:
    CPPUNIT_ASSERT_EQUAL(
        std::string("Quoted from the Collabora website."),
        aView.m_aA11yFocusedParagraph.get_child("after").begin()->second.get_value<std::string>());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yFocusedParagraphId)
{
    // Given three empty paragraphs, the cursor in the first:
    createDoc();
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->SplitNode();
    pWrtShell->SplitNode();
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);
    pWrtShell->SttEndDoc(/*bStt=*/true);
    Scheduler::ProcessEventsToIdle();

    // When the cursor moves down to the second one:
    aView.m_aA11yFocusedParagraph.clear();
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then it is reported, although it equals the first one:
    // Without the fix, no paragraph was reported.
    const std::string aSecond = aView.m_aA11yFocusedParagraph.get<std::string>("paragraphId", "");
    CPPUNIT_ASSERT(!aSecond.empty());

    // And when the cursor moves down to the third one:
    aView.m_aA11yFocusedParagraph.clear();
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then that one is reported with another paragraphId:
    const std::string aThird = aView.m_aA11yFocusedParagraph.get<std::string>("paragraphId", "");
    CPPUNIT_ASSERT(!aThird.empty());
    CPPUNIT_ASSERT(aThird != aSecond);

    // And when a heading style is applied to the third one:
    aView.m_aA11yFocusedParagraph.clear();
    dispatchCommand(mxComponent, u".uno:StyleApply"_ustr,
                    { comphelper::makePropertyValue(u"Style"_ustr, u"Heading 2"_ustr),
                      comphelper::makePropertyValue(u"FamilyName"_ustr, u"ParagraphStyles"_ustr) });
    Scheduler::ProcessEventsToIdle();

    // Then it is reported as a heading, with the same paragraphId:
    CPPUNIT_ASSERT_EQUAL(2, aView.m_aA11yFocusedParagraph.get<int>("headingLevel", 0));
    CPPUNIT_ASSERT_EQUAL(aThird, aView.m_aA11yFocusedParagraph.get<std::string>("paragraphId", ""));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yContextHeadingsInOutline)
{
    // Create a level 1 heading and a level 2 heading, which the outline numbering gives a numbering
    // level, followed by a bulleted list of two items:
    createDoc();
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    auto applyStyle = [this](const OUString& rStyle) {
        dispatchCommand(
            mxComponent, u".uno:StyleApply"_ustr,
            { comphelper::makePropertyValue(u"Style"_ustr, rStyle),
              comphelper::makePropertyValue(u"FamilyName"_ustr, u"ParagraphStyles"_ustr) });
    };
    pWrtShell->Insert(u"First title"_ustr);
    applyStyle(u"Heading 1"_ustr);
    pWrtShell->SplitNode();
    pWrtShell->Insert(u"Introduction"_ustr);
    applyStyle(u"Heading 2"_ustr);
    pWrtShell->SplitNode();
    pWrtShell->Insert(u"One"_ustr);
    dispatchCommand(mxComponent, u".uno:DefaultBullet"_ustr, {});
    pWrtShell->SplitNode();
    pWrtShell->Insert(u"Two"_ustr);
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);

    // When the cursor is on the first heading:
    pWrtShell->SttEndDoc(/*bStt=*/true);
    Scheduler::ProcessEventsToIdle();

    // Then the second heading is the paragraph after it, with its level, and no list is given:
    // Without the fix, the list held both headings and both items, and no paragraph came after the
    // first heading.
    CPPUNIT_ASSERT_EQUAL(std::string("First title"),
                         aView.m_aA11yFocusedParagraph.get<std::string>("content"));
    CPPUNIT_ASSERT(!aView.m_aA11yFocusedParagraph.get_child_optional("list"));
    CPPUNIT_ASSERT_EQUAL(
        std::string("Introduction"),
        aView.m_aA11yFocusedParagraph.get_child("after").begin()->second.get_value<std::string>());
    CPPUNIT_ASSERT_EQUAL(
        2, aView.m_aA11yFocusedParagraph.get_child("afterLevels").begin()->second.get_value<int>());

    // And when the cursor moves down to the second heading:
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then the first heading is the paragraph before it, with its level:
    CPPUNIT_ASSERT_EQUAL(std::string("Introduction"),
                         aView.m_aA11yFocusedParagraph.get<std::string>("content"));
    CPPUNIT_ASSERT(!aView.m_aA11yFocusedParagraph.get_child_optional("list"));
    CPPUNIT_ASSERT_EQUAL(
        std::string("First title"),
        aView.m_aA11yFocusedParagraph.get_child("before").begin()->second.get_value<std::string>());
    CPPUNIT_ASSERT_EQUAL(
        1,
        aView.m_aA11yFocusedParagraph.get_child("beforeLevels").begin()->second.get_value<int>());

    // And when the cursor moves down into the list:
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then the list holds its two items only, and starts after the heading above it:
    CPPUNIT_ASSERT_EQUAL(std::string("• One"), // BULLET
                         aView.m_aA11yFocusedParagraph.get<std::string>("content"));
    CPPUNIT_ASSERT_EQUAL(size_t(2), aView.m_aA11yFocusedParagraph.get_child("list.items").size());
    CPPUNIT_ASSERT_EQUAL(std::string("Introduction"),
                         aView.m_aA11yFocusedParagraph.get_child("before")
                             .rbegin()
                             ->second.get_value<std::string>());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testA11yListCaretItem)
{
    // Create a bulleted list of three items:
    createDoc();
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"One"_ustr);
    dispatchCommand(mxComponent, u".uno:DefaultBullet"_ustr, {});
    pWrtShell->SplitNode();
    pWrtShell->Insert(u"Two"_ustr);
    pWrtShell->SplitNode();
    pWrtShell->Insert(u"Three"_ustr);
    pWrtShell->GetSfxViewShell()->SetKitAccessibilityState(true);

    // When the cursor is on the first item:
    pWrtShell->SttEndDoc(/*bStt=*/true);
    Scheduler::ProcessEventsToIdle();

    // Then caretItem is the index of the first item:
    // Without the fix, the list had no caretItem.
    CPPUNIT_ASSERT_EQUAL(size_t(3), aView.m_aA11yFocusedParagraph.get_child("list.items").size());
    CPPUNIT_ASSERT_EQUAL(0, aView.m_aA11yFocusedParagraph.get<int>("list.caretItem", -1));

    // And when the cursor moves down to the second item:
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then caretItem is the index of the second item:
    CPPUNIT_ASSERT_EQUAL(1, aView.m_aA11yFocusedParagraph.get<int>("list.caretItem", -1));

    // And when the cursor moves down to the third item:
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then caretItem is the index of the third item:
    CPPUNIT_ASSERT_EQUAL(2, aView.m_aA11yFocusedParagraph.get<int>("list.caretItem", -1));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testPasteShapeFromPresentationAtCaret)
{
    // A shape copied in a presentation and pasted into a text document lands at the caret, on
    // whichever page that is, and not at the coordinates the shape had on its slide.
    SwXTextDocument* pXTextDocument = createDoc("shape-paste-target.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SwFrame* pPage1 = pWrtShell->GetLayout()->GetLower();
    CPPUNIT_ASSERT(pPage1);
    SwFrame* pPage2 = pPage1->GetNext();
    CPPUNIT_ASSERT(pPage2);
    // The caret goes to the end of the document, which is on the second page, far from where
    // the slide coordinates of the shape fall.
    pWrtShell->SttEndDoc(/*bStt=*/false);
    const SwRect aCaret(pWrtShell->GetCharRect());
    CPPUNIT_ASSERT(pPage2->getFrameArea().Contains(aCaret.Pos()));

    mxComponent2 = loadFromDesktop(createFileURL(u"shape-paste-source.fodp"),
                                   u"com.sun.star.presentation.PresentationDocument"_ustr);
    uno::Reference<frame::XModel> xPresentation(mxComponent2, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(xPresentation,
                                                                   uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPage> xSlide(
        xDrawPagesSupplier->getDrawPages()->getDrawPageByIndex(0), uno::UNO_SET_THROW);
    uno::Reference<view::XSelectionSupplier> xSelection(xPresentation->getCurrentController(),
                                                         uno::UNO_QUERY_THROW);
    xSelection->select(Any(xSlide->getShapeByIndex(0)));
    dispatchCommand(mxComponent2, u".uno:Copy"_ustr, {});

    // The kit gives every document view a clipboard of its own, and a paste across documents
    // starts by filling the destination's clipboard with the content of the source's. Hand the
    // presentation's clipboard to the text document the same way.
    SfxViewShell* pPresentationView = SfxViewShell::Get(xPresentation->getCurrentController());
    CPPUNIT_ASSERT(pPresentationView);
    pXTextDocument->setClipboard(pPresentationView->GetWindow()->GetClipboard());

    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    // The text box arrives as a drawing object on the second page, with its top left corner at
    // the caret.
    SdrPage* pDrawPage
        = pWrtShell->GetDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    CPPUNIT_ASSERT(pDrawPage);
    CPPUNIT_ASSERT_EQUAL(size_t(1), pDrawPage->GetObjCount());
    const tools::Rectangle aPasted = pDrawPage->GetObj(0)->GetSnapRect();
    CPPUNIT_ASSERT(pPage2->getFrameArea().Contains(aPasted.TopLeft()));
    // The layout places the shape from its anchor paragraph, so allow one line height for the
    // rounding on the way from the paste point to that anchor and back.
    const double fTolerance = aCaret.Height();
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aCaret.Left()), double(aPasted.Left()), fTolerance);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aCaret.Top()), double(aPasted.Top()), fTolerance);
}
CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testInsertPageHeaderStateUserPageStyle)
{
    // Given a document opened in a UI language where the built-in page styles have translated
    // names, with a page style that carries the English name of the default page style plus the
    // " (user)" suffix, and that has a header:
    comphelper::ScopeGuard aGuard(
        [] { comphelper::COKit::setLanguageTag(LanguageTag(u"en-US"_ustr)); });
    comphelper::COKit::setLanguageTag(LanguageTag(u"qtz"_ustr));
    SwXTextDocument* pXTextDocument = createDoc();
    SwDocShell* pDocShell = pXTextDocument->GetDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    KitHelper::setViewLanguage(KitHelper::getView(*pWrtShell->GetSfxViewShell()), u"qtz"_ustr);
    const UIName aStyleName(u"Default Page Style (user)"_ustr);
    pDocShell->GetDoc()->MakePageDesc(aStyleName);
    pWrtShell->ChangeHeaderOrFooter(aStyleName, /*bHeader=*/true, /*bOn=*/true,
                                    /*bShowWarning=*/false);

    // When querying the state of the Insert Header command:
    std::unique_ptr<SfxPoolItem> pItem;
    pDocShell->GetView()->GetViewFrame().GetBindings().QueryState(FN_INSERT_PAGEHEADER, pItem);

    // Then make sure the page style is reported with its header on:
    // Without the accompanying fix in place, this test would have failed with a
    // NoSuchElementException for "Default Page Style": the state handler looked the style up
    // by a name that the current UI language maps to nothing.
    const SfxStringListItem* pList = dynamic_cast<const SfxStringListItem*>(pItem.get());
    CPPUNIT_ASSERT(pList);
    const std::vector<OUString>& rList = pList->GetList();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rList.size());
    CPPUNIT_ASSERT_EQUAL(aStyleName.toString(), rList[0]);
}

/// Fills a new document with the paragraphs "Test1" and "Test2" and selects "Test2".
/// rInsideSelection is the point in the middle of the selection and rEndOfFirst the point at the
/// end of "Test1".
void lcl_selectSecondParagraph(SwWrtShell* pWrtShell, Point& rInsideSelection, Point& rEndOfFirst)
{
    pWrtShell->Insert(u"Test1"_ustr);
    rEndOfFirst = pWrtShell->GetCharRect().Center();
    pWrtShell->SplitNode();
    pWrtShell->Insert(u"Test2"_ustr);
    pWrtShell->SttPara(/*bSelect=*/false);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 2, /*bBasicCall=*/false);
    rInsideSelection = pWrtShell->GetCharRect().Center();
    pWrtShell->SttPara(/*bSelect=*/false);
    pWrtShell->EndPara(/*bSelect=*/true);
    Scheduler::ProcessEventsToIdle();
}

/// Presses the left button at aFrom with nPressModifier held, moves to aTo in clear steps with
/// nModifier held and, when bRelease is true, releases the button there. Positions are in twips.
/// A view other than -1 is made the current view before every mouse event, as Online does for
/// the message of each user.
void lcl_dragText(SwXTextDocument* pXTextDocument, Point aFrom, Point aTo, int nModifier,
                  bool bRelease = true, int nView = -1, int nPressModifier = 0)
{
    auto post = [&](COKitMouseEventType eType, Point aPos, int nEventModifier) {
        if (nView != -1)
            KitHelper::setView(nView);
        pXTextDocument->postMouseEvent(eType, aPos.getX(), aPos.getY(), 1, MOUSE_LEFT,
                                       nEventModifier);
        Scheduler::ProcessEventsToIdle();
    };
    post(COKitMouseEventType::BUTTONDOWN, aFrom, nPressModifier);
    const int nSteps = 5;
    for (int i = 1; i <= nSteps; ++i)
        post(COKitMouseEventType::MOVE,
             Point(aFrom.getX() + (aTo.getX() - aFrom.getX()) * i / nSteps,
                   aFrom.getY() + (aTo.getY() - aFrom.getY()) * i / nSteps),
             nModifier);
    if (bRelease)
        post(COKitMouseEventType::BUTTONUP, aTo, nModifier);
}

/// Moves the mouse of a drag that runs, with the left button still down, from aFrom to aTo in
/// steps, as the client sends the moves of a drag that goes on. Positions are in twips. A view
/// other than -1 is made the current view before every event.
void lcl_continueDrag(SwXTextDocument* pXTextDocument, Point aFrom, Point aTo, int nView = -1)
{
    const int nSteps = 5;
    for (int i = 1; i <= nSteps; ++i)
    {
        if (nView != -1)
            KitHelper::setView(nView);
        pXTextDocument->postMouseEvent(
            COKitMouseEventType::MOVE, aFrom.getX() + (aTo.getX() - aFrom.getX()) * i / nSteps,
            aFrom.getY() + (aTo.getY() - aFrom.getY()) * i / nSteps, 1, MOUSE_LEFT, 0);
        Scheduler::ProcessEventsToIdle();
    }
}

/// Releases the left button at aPos in the given view.
void lcl_releaseButton(SwXTextDocument* pXTextDocument, int nView, Point aPos)
{
    KitHelper::setView(nView);
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aPos.getX(), aPos.getY(), 1,
                                   MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
}

/// Points of the paragraphs "Aaa", "Bbb" and "Ccc", in twips: the middle of the second letter
/// and the end of each paragraph.
struct ThreeParagraphs
{
    Point aInsideFirst, aEndOfFirst, aInsideSecond, aEndOfSecond, aInsideThird, aEndOfThird;
};

/// Fills a new document with the paragraphs "Aaa", "Bbb" and "Ccc".
ThreeParagraphs lcl_fillThreeParagraphs(SwWrtShell* pWrtShell)
{
    ThreeParagraphs aPoints;
    const std::pair<OUString, std::pair<Point*, Point*>> aParagraphs[] = {
        { u"Aaa"_ustr, { &aPoints.aInsideFirst, &aPoints.aEndOfFirst } },
        { u"Bbb"_ustr, { &aPoints.aInsideSecond, &aPoints.aEndOfSecond } },
        { u"Ccc"_ustr, { &aPoints.aInsideThird, &aPoints.aEndOfThird } },
    };
    bool bFirst = true;
    for (const auto& rParagraph : aParagraphs)
    {
        if (!bFirst)
            pWrtShell->SplitNode();
        bFirst = false;
        pWrtShell->Insert(rParagraph.first);
        *rParagraph.second.second = pWrtShell->GetCharRect().Center();
        pWrtShell->SttPara(/*bSelect=*/false);
        pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);
        *rParagraph.second.first = pWrtShell->GetCharRect().Center();
        pWrtShell->EndPara(/*bSelect=*/false);
    }
    return aPoints;
}

/// Selects the whole text of a paragraph in the view of pWrtShell.
void lcl_selectParagraph(SwWrtShell* pWrtShell,
                         const cpo::uno::Reference<css::text::XTextRange>& xParagraph)
{
    cpo::uno::Reference<css::text::XTextViewCursorSupplier> xSupplier(
        pWrtShell->GetView().GetController(), cpo::uno::UNO_QUERY_THROW);
    cpo::uno::Reference<css::text::XTextViewCursor> xCursor = xSupplier->getViewCursor();
    xCursor->gotoRange(xParagraph->getStart(), /*bExpand=*/false);
    xCursor->gotoRange(xParagraph->getEnd(), /*bExpand=*/true);
}

/// The text of every paragraph of the document, each followed by "|".
OUString lcl_documentText(const cpo::uno::Reference<css::lang::XComponent>& xComponent)
{
    cpo::uno::Reference<css::text::XTextDocument> xTextDocument(xComponent,
                                                                cpo::uno::UNO_QUERY_THROW);
    cpo::uno::Reference<css::container::XEnumerationAccess> xParagraphs(xTextDocument->getText(),
                                                                        cpo::uno::UNO_QUERY_THROW);
    cpo::uno::Reference<css::container::XEnumeration> xEnumeration
        = xParagraphs->createEnumeration();
    OUStringBuffer aText;
    while (xEnumeration->hasMoreElements())
    {
        cpo::uno::Reference<css::text::XTextRange> xParagraph(xEnumeration->nextElement(),
                                                              cpo::uno::UNO_QUERY_THROW);
        aText.append(xParagraph->getString() + "|");
    }
    return aText.makeStringAndClear();
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDragDropTextMove)
{
    // Given the paragraphs "Test1" and "Test2", with "Test2" selected:
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    Point aFrom, aTo;
    lcl_selectSecondParagraph(pWrtShell, aFrom, aTo);

    // When the selection is dragged to the end of "Test1":
    lcl_dragText(pXTextDocument, aFrom, aTo, 0);

    // Then the text moved there:
    CPPUNIT_ASSERT_EQUAL(u"Test1Test2"_ustr, getParagraph(1)->getString());
    CPPUNIT_ASSERT_EQUAL(OUString(), getParagraph(2)->getString());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDragDropTextCopy)
{
    // Given the paragraphs "Test1" and "Test2", with "Test2" selected:
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    Point aFrom, aTo;
    lcl_selectSecondParagraph(pWrtShell, aFrom, aTo);

    // When the selection is dragged to the end of "Test1" with Ctrl held:
    lcl_dragText(pXTextDocument, aFrom, aTo, KEY_MOD1);

    // Then the text is copied there and stays where it was:
    CPPUNIT_ASSERT_EQUAL(u"Test1Test2"_ustr, getParagraph(1)->getString());
    CPPUNIT_ASSERT_EQUAL(u"Test2"_ustr, getParagraph(2)->getString());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDragDropTextTwice)
{
    // Given the paragraphs "Test1" and "Test2", with "Test2" selected:
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    Point aFrom, aTo;
    lcl_selectSecondParagraph(pWrtShell, aFrom, aTo);

    // When the selection is copied to the end of "Test1", then dragged there once more:
    lcl_dragText(pXTextDocument, aFrom, aTo, KEY_MOD1);
    pWrtShell->Down(/*bSelect=*/false);
    pWrtShell->SttPara(/*bSelect=*/false);
    pWrtShell->EndPara(/*bSelect=*/true);
    Scheduler::ProcessEventsToIdle();
    lcl_dragText(pXTextDocument, aFrom, aTo, 0);

    // Then the first drag ended, so the second one moved the text:
    CPPUNIT_ASSERT_EQUAL(u"Test1Test2Test2"_ustr, getParagraph(1)->getString());
    CPPUNIT_ASSERT_EQUAL(OUString(), getParagraph(2)->getString());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDragDropTextEscape)
{
    // Given the paragraphs "Test1" and "Test2", with "Test2" selected:
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    Point aFrom, aTo;
    lcl_selectSecondParagraph(pWrtShell, aFrom, aTo);

    // When the selection is dragged to the end of "Test1" and Escape is pressed before the
    // button comes up:
    lcl_dragText(pXTextDocument, aFrom, aTo, 0, /*bRelease=*/false);
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_ESCAPE);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_ESCAPE);
    Scheduler::ProcessEventsToIdle();
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aTo.getX(), aTo.getY(), 1,
                                   MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    // Then nothing moved and "Test2" is still selected:
    CPPUNIT_ASSERT_EQUAL(u"Test1"_ustr, getParagraph(1)->getString());
    CPPUNIT_ASSERT_EQUAL(u"Test2"_ustr, getParagraph(2)->getString());
    CPPUNIT_ASSERT_EQUAL(u"Test2"_ustr, pWrtShell->GetSelText());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDragDropTextOneMove)
{
    // Given the paragraphs "Test1" and "Test2", with "Test2" selected, in a view that has not
    // dragged before:
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    Point aFrom, aTo;
    lcl_selectSecondParagraph(pWrtShell, aFrom, aTo);

    // When the selection is pressed, moved to the end of "Test1" in one step and released there:
    auto post = [&](COKitMouseEventType eType, Point aPos) {
        pXTextDocument->postMouseEvent(eType, aPos.getX(), aPos.getY(), 1, MOUSE_LEFT, 0);
        Scheduler::ProcessEventsToIdle();
    };
    post(COKitMouseEventType::BUTTONDOWN, aFrom);
    post(COKitMouseEventType::MOVE, aTo);
    post(COKitMouseEventType::BUTTONUP, aTo);

    // Then the text moved there:
    CPPUNIT_ASSERT_EQUAL(u"Test1Test2"_ustr, getParagraph(1)->getString());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDragDropTextPressDuringDrag)
{
    // Given the paragraphs "Test1" and "Test2", with "Test2" selected:
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    Point aFrom, aTo;
    lcl_selectSecondParagraph(pWrtShell, aFrom, aTo);

    // When the selection is dragged to the end of "Test1" and held, and a new press then arrives
    // inside "Test1" without a release before it, moves a little and is released:
    lcl_dragText(pXTextDocument, aFrom, aTo, 0, /*bRelease=*/false);
    const Point aPress(aTo.getX() - 300, aTo.getY());
    auto post = [&](COKitMouseEventType eType, Point aPos) {
        pXTextDocument->postMouseEvent(eType, aPos.getX(), aPos.getY(), 1, MOUSE_LEFT, 0);
        Scheduler::ProcessEventsToIdle();
    };
    post(COKitMouseEventType::BUTTONDOWN, aPress);
    post(COKitMouseEventType::MOVE, Point(aPress.getX() + 150, aPress.getY()));
    post(COKitMouseEventType::MOVE, Point(aPress.getX() + 300, aPress.getY()));
    post(COKitMouseEventType::BUTTONUP, Point(aPress.getX() + 300, aPress.getY()));

    // Then the press ends the drag without a drop, and starts no second drag of the old
    // selection, so no text moved:
    CPPUNIT_ASSERT_EQUAL(u"Test1"_ustr, getParagraph(1)->getString());
    CPPUNIT_ASSERT_EQUAL(u"Test2"_ustr, getParagraph(2)->getString());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDragDropTextEscapeThenMove)
{
    // Given the paragraphs "Test1" and "Test2", with "Test2" selected:
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    Point aFrom, aTo;
    lcl_selectSecondParagraph(pWrtShell, aFrom, aTo);

    // When the selection is dragged to the end of "Test1", Escape is pressed, and the mouse moves
    // on with the button still down before it comes up:
    lcl_dragText(pXTextDocument, aFrom, aTo, 0, /*bRelease=*/false);
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_ESCAPE);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_ESCAPE);
    Scheduler::ProcessEventsToIdle();
    const Point aRelease(aTo.getX() + 60, aTo.getY());
    for (int i = 1; i <= 3; ++i)
    {
        pXTextDocument->postMouseEvent(COKitMouseEventType::MOVE, aTo.getX() + 20 * i,
                                       aTo.getY(), 1, MOUSE_LEFT, 0);
        Scheduler::ProcessEventsToIdle();
    }
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aRelease.getX(),
                                   aRelease.getY(), 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    // Then the drag stays cancelled and nothing moved:
    CPPUNIT_ASSERT_EQUAL(u"Test1"_ustr, getParagraph(1)->getString());
    CPPUNIT_ASSERT_EQUAL(u"Test2"_ustr, getParagraph(2)->getString());

    // And the next press inside the selection drags it again:
    lcl_dragText(pXTextDocument, aFrom, aTo, 0);
    CPPUNIT_ASSERT_EQUAL(u"Test1Test2"_ustr, getParagraph(1)->getString());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDragDropTextDoubleClickThenDrag)
{
    // Given the paragraphs "Aaa", "Bbb" and "Ccc":
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    ThreeParagraphs aPoints = lcl_fillThreeParagraphs(pWrtShell);
    const Point aAt = aPoints.aInsideSecond;
    const Point aTo = aPoints.aEndOfThird;
    auto post = [&](COKitMouseEventType eType, Point aPos, int nCount) {
        pXTextDocument->postMouseEvent(eType, aPos.getX(), aPos.getY(), nCount, MOUSE_LEFT, 0);
        Scheduler::ProcessEventsToIdle();
    };

    // When "Bbb" is double-clicked, and the second press is held and moved to the end of "Ccc":
    post(COKitMouseEventType::BUTTONDOWN, aAt, 1);
    post(COKitMouseEventType::BUTTONUP, aAt, 1);
    post(COKitMouseEventType::BUTTONDOWN, aAt, 2);
    CPPUNIT_ASSERT_EQUAL(u"Bbb"_ustr, pWrtShell->GetSelText());
    for (int i = 1; i <= 5; ++i)
        post(COKitMouseEventType::MOVE,
             Point(aAt.getX() + (aTo.getX() - aAt.getX()) * i / 5,
                   aAt.getY() + (aTo.getY() - aAt.getY()) * i / 5),
             2);
    post(COKitMouseEventType::BUTTONUP, aTo, 2);

    // Then no text moved, and the selection grows from "Bbb" into "Ccc":
    CPPUNIT_ASSERT_EQUAL(u"Aaa|Bbb|Ccc|"_ustr, lcl_documentText(mxComponent));
    SwPaM* pCursor = pWrtShell->GetCursor();
    CPPUNIT_ASSERT(pCursor->HasMark());
    CPPUNIT_ASSERT_EQUAL(u"Bbb"_ustr, pCursor->Start()->GetNode().GetTextNode()->GetText());
    CPPUNIT_ASSERT_EQUAL(u"Ccc"_ustr, pCursor->End()->GetNode().GetTextNode()->GetText());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDragDropTextReadOnlyView)
{
    // Given the paragraphs "Test1" and "Test2", with "Test2" selected in a read-only view:
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    Point aFrom, aTo;
    lcl_selectSecondParagraph(pWrtShell, aFrom, aTo);
    KitHelper::setViewReadOnly(KitHelper::getCurrentView(), true);

    // When the selection is dragged to the end of "Test1":
    lcl_dragText(pXTextDocument, aFrom, aTo, 0);

    // Then the text stays where it was:
    CPPUNIT_ASSERT_EQUAL(u"Test1"_ustr, getParagraph(1)->getString());
    CPPUNIT_ASSERT_EQUAL(u"Test2"_ustr, getParagraph(2)->getString());
}

/// Opens a second view of the document and makes it the current view.
int lcl_addView(SwXTextDocument* pXTextDocument)
{
    KitHelper::createView();
    int nView = KitHelper::getCurrentView();
    pXTextDocument->initializeForTiledRendering({});
    Scheduler::ProcessEventsToIdle();
    return nView;
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDragDropTextTwoViews)
{
    // Given the paragraphs "Aaa", "Bbb" and "Ccc", open in two views:
    SwXTextDocument* pXTextDocument = createDoc();
    int nViewA = KitHelper::getCurrentView();
    SwTestViewCallback aViewA;
    SwWrtShell* pWrtShellA = getSwDocShell()->GetWrtShell();
    ThreeParagraphs aPoints = lcl_fillThreeParagraphs(pWrtShellA);
    int nViewB = lcl_addView(pXTextDocument);
    SwTestViewCallback aViewB;
    SwWrtShell* pWrtShellB = getSwDocShell()->GetWrtShell();
    // When the first view drags "Ccc" to the end of "Aaa" and holds the button, and the second
    // view drags "Bbb" to the same place and drops:
    lcl_selectParagraph(pWrtShellA, getParagraph(3));
    lcl_selectParagraph(pWrtShellB, getParagraph(2));
    lcl_dragText(pXTextDocument, aPoints.aInsideThird, aPoints.aEndOfFirst, 0,
                 /*bRelease=*/false, nViewA);
    lcl_dragText(pXTextDocument, aPoints.aInsideSecond, aPoints.aEndOfFirst, 0,
                 /*bRelease=*/true, nViewB);

    // Then the second drag lands while the first one still runs, and no view gets a tooltip:
    CPPUNIT_ASSERT_EQUAL(u"AaaBbb||Ccc|"_ustr, lcl_documentText(mxComponent));
    CPPUNIT_ASSERT_EQUAL(std::string(), aViewA.m_aTooltipType);
    CPPUNIT_ASSERT_EQUAL(std::string(), aViewB.m_aTooltipType);

    // When the first view drops at the same place:
    lcl_releaseButton(pXTextDocument, nViewA, aPoints.aEndOfFirst);

    // Then its text lands at the release point, before the text that the second view dropped:
    CPPUNIT_ASSERT_EQUAL(u"AaaCccBbb|||"_ustr, lcl_documentText(mxComponent));
}

/// The text of every part of the selection that selects something, each followed by "|".
OUString lcl_selectedParts(SwWrtShell* pWrtShell)
{
    OUStringBuffer aText;
    for (SwPaM& rPaM : pWrtShell->GetCursor()->GetRingContainer())
    {
        if (rPaM.HasMark() && *rPaM.GetPoint() != *rPaM.GetMark())
            aText.append(rPaM.GetText() + "|");
    }
    return aText.makeStringAndClear();
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDragDropTextTwoViewsCtrlAtPress)
{
    // Given the paragraphs "Aaa", "Bbb" and "Ccc", open in two views:
    SwXTextDocument* pXTextDocument = createDoc();
    int nViewA = KitHelper::getCurrentView();
    SwWrtShell* pWrtShellA = getSwDocShell()->GetWrtShell();
    ThreeParagraphs aPoints = lcl_fillThreeParagraphs(pWrtShellA);
    int nViewB = lcl_addView(pXTextDocument);
    SwTestViewCallback aViewB;
    SwWrtShell* pWrtShellB = getSwDocShell()->GetWrtShell();

    // When the first view drags "Ccc" and holds the button, and the second view drags "Bbb" with
    // Ctrl held from the press, which copies and keeps the add selection mode on while the button
    // is down:
    lcl_selectParagraph(pWrtShellA, getParagraph(3));
    lcl_selectParagraph(pWrtShellB, getParagraph(2));
    lcl_dragText(pXTextDocument, aPoints.aInsideThird, aPoints.aEndOfFirst, 0,
                 /*bRelease=*/false, nViewA);
    lcl_dragText(pXTextDocument, aPoints.aInsideSecond, aPoints.aEndOfFirst, KEY_MOD1,
                 /*bRelease=*/true, nViewB, KEY_MOD1);

    // Then the copy lands, the second view is back in the ordinary selection mode with one
    // selection, and the first drag still runs:
    CPPUNIT_ASSERT(!pWrtShellB->IsAddMode());
    CPPUNIT_ASSERT_EQUAL(u"Bbb|"_ustr, lcl_selectedParts(pWrtShellB));
    CPPUNIT_ASSERT_EQUAL(u"AaaBbb|Bbb|Ccc|"_ustr, lcl_documentText(mxComponent));
    CPPUNIT_ASSERT_EQUAL(std::string(), aViewB.m_aTooltipType);

    lcl_releaseButton(pXTextDocument, nViewA, aPoints.aEndOfFirst);
    CPPUNIT_ASSERT_EQUAL(u"AaaCccBbb|Bbb||"_ustr, lcl_documentText(mxComponent));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDragDropTextTwoViewsCtrlHeldByOther)
{
    // Given the paragraphs "Aaa", "Bbb" and "Ccc", open in two views:
    SwXTextDocument* pXTextDocument = createDoc();
    int nViewA = KitHelper::getCurrentView();
    SwWrtShell* pWrtShellA = getSwDocShell()->GetWrtShell();
    ThreeParagraphs aPoints = lcl_fillThreeParagraphs(pWrtShellA);
    int nViewB = lcl_addView(pXTextDocument);
    SwWrtShell* pWrtShellB = getSwDocShell()->GetWrtShell();

    // When the first view presses with Ctrl inside "Aaa" and holds the button, which keeps the
    // add selection mode on until the release, and the second view meanwhile drags "Bbb" to
    // the end of "Ccc":
    KitHelper::setView(nViewA);
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aPoints.aInsideFirst.getX(),
                                   aPoints.aInsideFirst.getY(), 1, MOUSE_LEFT, KEY_MOD1);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pWrtShellA->IsAddMode());
    lcl_selectParagraph(pWrtShellB, getParagraph(2));
    lcl_dragText(pXTextDocument, aPoints.aInsideSecond, aPoints.aEndOfThird, 0,
                 /*bRelease=*/true, nViewB);
    CPPUNIT_ASSERT_EQUAL(u"Aaa||CccBbb|"_ustr, lcl_documentText(mxComponent));

    // Then the release of the first view leaves the add selection mode, as the drag of the
    // second view is no business of the first view's press:
    lcl_releaseButton(pXTextDocument, nViewA, aPoints.aInsideFirst);
    CPPUNIT_ASSERT(!pWrtShellA->IsAddMode());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDoubleClickTwoViewsClickBetween)
{
    // Given the paragraphs "Aaa", "Bbb" and "Ccc", open in two views, with "Ccc" selected in the
    // second view:
    SwXTextDocument* pXTextDocument = createDoc();
    int nViewA = KitHelper::getCurrentView();
    SwWrtShell* pWrtShellA = getSwDocShell()->GetWrtShell();
    ThreeParagraphs aPoints = lcl_fillThreeParagraphs(pWrtShellA);
    int nViewB = lcl_addView(pXTextDocument);
    SwWrtShell* pWrtShellB = getSwDocShell()->GetWrtShell();
    lcl_selectParagraph(pWrtShellB, getParagraph(3));
    auto post = [&](int nView, COKitMouseEventType eType, Point aPos, int nCount) {
        KitHelper::setView(nView);
        pXTextDocument->postMouseEvent(eType, aPos.getX(), aPos.getY(), nCount, MOUSE_LEFT, 0);
        Scheduler::ProcessEventsToIdle();
    };

    // When the first view double-clicks "Bbb" and holds the second press:
    post(nViewA, COKitMouseEventType::BUTTONDOWN, aPoints.aInsideSecond, 1);
    post(nViewA, COKitMouseEventType::BUTTONUP, aPoints.aInsideSecond, 1);
    post(nViewA, COKitMouseEventType::BUTTONDOWN, aPoints.aInsideSecond, 2);
    CPPUNIT_ASSERT_EQUAL(u"Bbb"_ustr, pWrtShellA->GetSelText());

    // And the second view clicks inside its selection meanwhile:
    post(nViewB, COKitMouseEventType::BUTTONDOWN, aPoints.aInsideThird, 1);
    post(nViewB, COKitMouseEventType::BUTTONUP, aPoints.aInsideThird, 1);

    // Then the click puts the cursor of the second view there, as a click does:
    CPPUNIT_ASSERT(!pWrtShellB->HasSelection());

    // And when the first view releases its button, its double click keeps the word selected:
    post(nViewA, COKitMouseEventType::BUTTONUP, aPoints.aInsideSecond, 2);
    CPPUNIT_ASSERT_EQUAL(u"Bbb"_ustr, pWrtShellA->GetSelText());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDragDropTextTwoViewsOneAfterAnother)
{
    // Given the paragraphs "Aaa", "Bbb" and "Ccc", open in two views:
    SwXTextDocument* pXTextDocument = createDoc();
    int nViewA = KitHelper::getCurrentView();
    SwTestViewCallback aViewA;
    SwWrtShell* pWrtShellA = getSwDocShell()->GetWrtShell();
    ThreeParagraphs aPoints = lcl_fillThreeParagraphs(pWrtShellA);
    int nViewB = lcl_addView(pXTextDocument);
    SwTestViewCallback aViewB;
    SwWrtShell* pWrtShellB = getSwDocShell()->GetWrtShell();
    // When the first view drags "Ccc" to the end of "Aaa":
    lcl_selectParagraph(pWrtShellA, getParagraph(3));
    lcl_dragText(pXTextDocument, aPoints.aInsideThird, aPoints.aEndOfFirst, 0,
                 /*bRelease=*/true, nViewA);
    CPPUNIT_ASSERT_EQUAL(u"AaaCcc|Bbb||"_ustr, lcl_documentText(mxComponent));

    // And then the second view drags "Bbb" to the same place:
    lcl_selectParagraph(pWrtShellB, getParagraph(2));
    lcl_dragText(pXTextDocument, aPoints.aInsideSecond, aPoints.aEndOfFirst, 0,
                 /*bRelease=*/true, nViewB);

    // Then each text lands where its drag was released, and neither view was refused:
    CPPUNIT_ASSERT_EQUAL(u"AaaBbbCcc|||"_ustr, lcl_documentText(mxComponent));
    CPPUNIT_ASSERT_EQUAL(std::string(), aViewA.m_aTooltipType);
    CPPUNIT_ASSERT_EQUAL(std::string(), aViewB.m_aTooltipType);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDragDropTextTwoViewsSameText)
{
    // Given the paragraphs "Aaa", "Bbb" and "Ccc", open in two views that both select "Ccc":
    SwXTextDocument* pXTextDocument = createDoc();
    int nViewA = KitHelper::getCurrentView();
    SwTestViewCallback aViewA;
    SwWrtShell* pWrtShellA = getSwDocShell()->GetWrtShell();
    ThreeParagraphs aPoints = lcl_fillThreeParagraphs(pWrtShellA);
    int nViewB = lcl_addView(pXTextDocument);
    SwTestViewCallback aViewB;
    SwWrtShell* pWrtShellB = getSwDocShell()->GetWrtShell();
    lcl_selectParagraph(pWrtShellA, getParagraph(3));
    lcl_selectParagraph(pWrtShellB, getParagraph(3));

    // When the first view drags "Ccc" to the end of "Aaa" and holds the button, and the second
    // view drags the same text to the end of "Bbb" and drops:
    lcl_dragText(pXTextDocument, aPoints.aInsideThird, aPoints.aEndOfFirst, 0,
                 /*bRelease=*/false, nViewA);
    lcl_dragText(pXTextDocument, aPoints.aInsideThird, aPoints.aEndOfSecond, 0,
                 /*bRelease=*/true, nViewB);

    // Then the second drag moved the text, and the first view's selection went with it:
    CPPUNIT_ASSERT_EQUAL(u"Aaa|BbbCcc||"_ustr, lcl_documentText(mxComponent));
    CPPUNIT_ASSERT_EQUAL(OUString(), pWrtShellA->GetSelText());
    CPPUNIT_ASSERT_EQUAL(std::string(), aViewB.m_aTooltipType);

    // And when the first view drops, the text is not inserted a second time:
    lcl_releaseButton(pXTextDocument, nViewA, aPoints.aEndOfFirst);
    CPPUNIT_ASSERT_EQUAL(u"Aaa|BbbCcc||"_ustr, lcl_documentText(mxComponent));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDragDropTextViewClosedDuringDrag)
{
    // Given the paragraphs "Aaa", "Bbb" and "Ccc", open in two views:
    SwXTextDocument* pXTextDocument = createDoc();
    int nViewA = KitHelper::getCurrentView();
    SwWrtShell* pWrtShellA = getSwDocShell()->GetWrtShell();
    ThreeParagraphs aPoints = lcl_fillThreeParagraphs(pWrtShellA);
    int nViewB = lcl_addView(pXTextDocument);
    SwWrtShell* pWrtShellB = getSwDocShell()->GetWrtShell();

    // When the second view drags "Ccc" to the end of "Aaa", holds the button and is closed, as
    // happens when its user loses the connection:
    lcl_selectParagraph(pWrtShellB, getParagraph(3));
    lcl_dragText(pXTextDocument, aPoints.aInsideThird, aPoints.aEndOfFirst, 0,
                 /*bRelease=*/false, nViewB);
    KitHelper::destroyView(nViewB);
    Scheduler::ProcessEventsToIdle();

    // Then nothing moved, and the first view drags "Bbb" to the end of "Aaa" as usual:
    CPPUNIT_ASSERT_EQUAL(u"Aaa|Bbb|Ccc|"_ustr, lcl_documentText(mxComponent));
    lcl_selectParagraph(pWrtShellA, getParagraph(2));
    lcl_dragText(pXTextDocument, aPoints.aInsideSecond, aPoints.aEndOfFirst, 0,
                 /*bRelease=*/true, nViewA);
    CPPUNIT_ASSERT_EQUAL(u"AaaBbb||Ccc|"_ustr, lcl_documentText(mxComponent));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDragDropTextSourceDeletedByOtherView)
{
    // Given the paragraphs "Aaa", "Bbb" and "Ccc", open in two views:
    SwXTextDocument* pXTextDocument = createDoc();
    int nViewA = KitHelper::getCurrentView();
    SwTestViewCallback aViewA;
    SwWrtShell* pWrtShellA = getSwDocShell()->GetWrtShell();
    ThreeParagraphs aPoints = lcl_fillThreeParagraphs(pWrtShellA);
    int nViewB = lcl_addView(pXTextDocument);
    SwTestViewCallback aViewB;
    SwWrtShell* pWrtShellB = getSwDocShell()->GetWrtShell();
    // When the first view drags "Ccc" to the end of "Aaa" and holds the button, the second view
    // deletes "Ccc", and the first view then drops:
    lcl_selectParagraph(pWrtShellA, getParagraph(3));
    lcl_dragText(pXTextDocument, aPoints.aInsideThird, aPoints.aEndOfFirst, 0,
                 /*bRelease=*/false, nViewA);
    KitHelper::setView(nViewB);
    lcl_selectParagraph(pWrtShellB, getParagraph(3));
    pWrtShellB->DelRight();
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(u"Aaa|Bbb||"_ustr, lcl_documentText(mxComponent));
    lcl_releaseButton(pXTextDocument, nViewA, aPoints.aEndOfFirst);

    // Then the drop brings back none of the deleted text:
    CPPUNIT_ASSERT_EQUAL(u"Aaa|Bbb||"_ustr, lcl_documentText(mxComponent));

    // And the drag is over, so the first view can drag "Bbb" to the end of "Aaa":
    lcl_selectParagraph(pWrtShellA, getParagraph(2));
    lcl_dragText(pXTextDocument, aPoints.aInsideSecond, aPoints.aEndOfFirst, 0,
                 /*bRelease=*/true, nViewA);
    CPPUNIT_ASSERT_EQUAL(u"AaaBbb|||"_ustr, lcl_documentText(mxComponent));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDragDropTextSourceEditedByOtherView)
{
    // Given the paragraphs "Aaa", "Bbb" and "Ccc", open in two views:
    SwXTextDocument* pXTextDocument = createDoc();
    int nViewA = KitHelper::getCurrentView();
    SwTestViewCallback aViewA;
    SwWrtShell* pWrtShellA = getSwDocShell()->GetWrtShell();
    ThreeParagraphs aPoints = lcl_fillThreeParagraphs(pWrtShellA);
    int nViewB = lcl_addView(pXTextDocument);
    SwTestViewCallback aViewB;
    SwWrtShell* pWrtShellB = getSwDocShell()->GetWrtShell();
    // When the first view drags "Ccc" to the end of "Aaa" and holds the button, the second view
    // types "XX" inside "Ccc", and the first view then drops:
    lcl_selectParagraph(pWrtShellA, getParagraph(3));
    lcl_dragText(pXTextDocument, aPoints.aInsideThird, aPoints.aEndOfFirst, 0,
                 /*bRelease=*/false, nViewA);
    KitHelper::setView(nViewB);
    pWrtShellB->SttEndDoc(/*bStt=*/false);
    pWrtShellB->Left(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);
    pWrtShellB->Insert(u"XX"_ustr);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(u"Aaa|Bbb|CcXXc|"_ustr, lcl_documentText(mxComponent));
    lcl_releaseButton(pXTextDocument, nViewA, aPoints.aEndOfFirst);

    // Then the dragged text moves with the second view's edit in it:
    CPPUNIT_ASSERT_EQUAL(u"AaaCcXXc|Bbb||"_ustr, lcl_documentText(mxComponent));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDragDropTextDropPlaceEditedByOtherView)
{
    // Given the paragraphs "Aaa", "Bbb" and "Ccc", open in two views:
    SwXTextDocument* pXTextDocument = createDoc();
    int nViewA = KitHelper::getCurrentView();
    SwTestViewCallback aViewA;
    SwWrtShell* pWrtShellA = getSwDocShell()->GetWrtShell();
    ThreeParagraphs aPoints = lcl_fillThreeParagraphs(pWrtShellA);
    int nViewB = lcl_addView(pXTextDocument);
    SwTestViewCallback aViewB;
    SwWrtShell* pWrtShellB = getSwDocShell()->GetWrtShell();
    // When the first view drags "Ccc" to the end of "Aaa" and holds the button, the second view
    // types "YY" at the end of "Aaa", and the first view then drops where "Aaa" ended:
    lcl_selectParagraph(pWrtShellA, getParagraph(3));
    lcl_dragText(pXTextDocument, aPoints.aInsideThird, aPoints.aEndOfFirst, 0,
                 /*bRelease=*/false, nViewA);
    KitHelper::setView(nViewB);
    pWrtShellB->SttEndDoc(/*bStt=*/true);
    pWrtShellB->EndPara(/*bSelect=*/false);
    pWrtShellB->Insert(u"YY"_ustr);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(u"AaaYY|Bbb|Ccc|"_ustr, lcl_documentText(mxComponent));
    lcl_releaseButton(pXTextDocument, nViewA, aPoints.aEndOfFirst);

    // Then the text lands at the release point, between "Aaa" and the typed "YY":
    CPPUNIT_ASSERT_EQUAL(u"AaaCccYY|Bbb||"_ustr, lcl_documentText(mxComponent));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDragDropTextOtherViewDropsIntoDraggedText)
{
    // Given the paragraphs "Aaa", "Bbb" and "Ccc", open in two views, with "Ccc" selected in the
    // first view and "Aaa" in the second:
    SwXTextDocument* pXTextDocument = createDoc();
    int nViewA = KitHelper::getCurrentView();
    SwWrtShell* pWrtShellA = getSwDocShell()->GetWrtShell();
    ThreeParagraphs aPoints = lcl_fillThreeParagraphs(pWrtShellA);
    int nViewB = lcl_addView(pXTextDocument);
    SwWrtShell* pWrtShellB = getSwDocShell()->GetWrtShell();
    lcl_selectParagraph(pWrtShellA, getParagraph(3));
    lcl_selectParagraph(pWrtShellB, getParagraph(1));

    // When the first view drags "Ccc" to the end of "Bbb" and holds the button, and the second
    // view drops "Aaa" inside "Ccc":
    lcl_dragText(pXTextDocument, aPoints.aInsideThird, aPoints.aEndOfSecond, 0,
                 /*bRelease=*/false, nViewA);
    lcl_dragText(pXTextDocument, aPoints.aInsideFirst, aPoints.aInsideThird, 0,
                 /*bRelease=*/true, nViewB);

    // Then the dropped text lands inside the text of the first drag, as any edit there does:
    CPPUNIT_ASSERT_EQUAL(u"|Bbb|CAaacc|"_ustr, lcl_documentText(mxComponent));
    CPPUNIT_ASSERT_EQUAL(u"CAaacc|"_ustr, lcl_selectedParts(pWrtShellA));

    // And when the first view drops, its text moves with the dropped text in it:
    lcl_releaseButton(pXTextDocument, nViewA, aPoints.aEndOfSecond);
    CPPUNIT_ASSERT_EQUAL(u"|BbbCAaacc||"_ustr, lcl_documentText(mxComponent));

    // And undo in the first view takes back its own move only:
    KitHelper::setView(nViewA);
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(u"|Bbb|CAaacc|"_ustr, lcl_documentText(mxComponent));
}

/// Fills a new document with "Aaa Bbb", with "Bbb" bold, and returns the middle of the second
/// letter of "Aaa", in twips.
Point lcl_fillPlainAndBold(SwWrtShell* pWrtShell)
{
    pWrtShell->Insert(u"Aaa Bbb"_ustr);
    pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/true, 3, /*bBasicCall=*/false);
    pWrtShell->SetAttrItem(SvxWeightItem(WEIGHT_BOLD, RES_CHRATR_WEIGHT));
    pWrtShell->SttPara(/*bSelect=*/false);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);
    return pWrtShell->GetCharRect().Center();
}

/// Lets the bindings of the view of pWrtShell report their states. They do it from their timer,
/// twice so that a dirty message list is covered.
void lcl_runBindings(SwWrtShell* pWrtShell)
{
    SfxBindings& rBindings = pWrtShell->GetView().GetViewFrame().GetBindings();
    rBindings.GetTimer().Invoke();
    rBindings.GetTimer().Invoke();
}

/// Makes the view of pWrtShell report the state of the uno command rCommand.
void lcl_listenToState(SwWrtShell* pWrtShell,
                       const uno::Reference<uno::XComponentContext>& xContext,
                       const OUString& rCommand)
{
    SfxViewFrame& rFrame = pWrtShell->GetView().GetViewFrame();
    uno::Reference<util::XURLTransformer> xParser(util::URLTransformer::create(xContext));
    util::URL aCommandURL;
    aCommandURL.Complete = rCommand;
    xParser->parseStrict(aCommandURL);
    const SfxSlot* pSlot = SfxSlotPool::GetSlotPool(&rFrame).GetUnoSlot(aCommandURL.Path);
    CPPUNIT_ASSERT(pSlot);
    rFrame.GetBindings().GetDispatch(pSlot, aCommandURL, false);
    Scheduler::ProcessEventsToIdle();
    lcl_runBindings(pWrtShell);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testPressInOtherViewKeepsStateUpdates)
{
    // Given "Aaa Bbb" with "Bbb" bold, open in two views, and the second view listening to the
    // state of .uno:Bold with its cursor at the start:
    SwXTextDocument* pXTextDocument = createDoc();
    int nViewA = KitHelper::getCurrentView();
    const Point aInsideFirst = lcl_fillPlainAndBold(getSwDocShell()->GetWrtShell());
    int nViewB = lcl_addView(pXTextDocument);
    SwTestViewCallback aViewB;
    SwWrtShell* pWrtShellB = getSwDocShell()->GetWrtShell();
    pWrtShellB->SttEndDoc(/*bStt=*/true);
    lcl_listenToState(pWrtShellB, m_xContext, u".uno:Bold"_ustr);
    aViewB.m_aStateChanges.clear();

    // When the first view presses the button inside "Aaa" and holds it, and the second view
    // moves its cursor to the end of the bold "Bbb":
    KitHelper::setView(nViewA);
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aInsideFirst.getX(),
                                   aInsideFirst.getY(), 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
    KitHelper::setView(nViewB);
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_END);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_END);
    Scheduler::ProcessEventsToIdle();
    lcl_runBindings(pWrtShellB);

    // Then the second view learns that its cursor is in bold text while the press still runs:
    CPPUNIT_ASSERT(!FilterStateChanges(aViewB.m_aStateChanges, ".uno:Bold=true").empty());

    lcl_releaseButton(pXTextDocument, nViewA, aInsideFirst);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testClickWithCtrlAltKeepsStateUpdates)
{
    // Given "Aaa Bbb" with "Bbb" bold, and the view listening to the state of .uno:Bold:
    SwXTextDocument* pXTextDocument = createDoc();
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    const Point aInsideFirst = lcl_fillPlainAndBold(pWrtShell);
    lcl_listenToState(pWrtShell, m_xContext, u".uno:Bold"_ustr);

    // When the view clicks inside "Aaa" with Ctrl and Alt held, and then moves its cursor to the
    // end of the bold "Bbb":
    for (COKitMouseEventType eType :
         { COKitMouseEventType::BUTTONDOWN, COKitMouseEventType::BUTTONUP })
    {
        pXTextDocument->postMouseEvent(eType, aInsideFirst.getX(), aInsideFirst.getY(), 1,
                                       MOUSE_LEFT, KEY_MOD1 | KEY_MOD2);
        Scheduler::ProcessEventsToIdle();
    }
    lcl_runBindings(pWrtShell);
    aView.m_aStateChanges.clear();
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_END);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_END);
    Scheduler::ProcessEventsToIdle();
    lcl_runBindings(pWrtShell);

    // Then the view learns that its cursor is in bold text, as after any finished click:
    CPPUNIT_ASSERT(!FilterStateChanges(aView.m_aStateChanges, ".uno:Bold=true").empty());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDragDropTextOverShapeHidesDropPosition)
{
    // Given a rectangle in the document, and the paragraphs "Test1" and "Test2", with "Test2"
    // selected:
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SwTestViewCallback aView;
    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xShape(
        xFactory->createInstance(u"com.sun.star.drawing.RectangleShape"_ustr), uno::UNO_QUERY);
    xShape->setSize(awt::Size(3000, 2000));
    uno::Reference<drawing::XDrawPageSupplier> xDrawPageSupplier(mxComponent, uno::UNO_QUERY);
    xDrawPageSupplier->getDrawPage()->add(xShape);
    xShape->setPosition(awt::Point(3000, 8000));
    Point aFrom, aTo;
    lcl_selectSecondParagraph(pWrtShell, aFrom, aTo);
    SdrPage* pPage = pWrtShell->GetDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    const Point aOnShape = pPage->GetObj(0)->GetSnapRect().Center();

    // When the selection is dragged to the end of "Test1" and on to the rectangle, with the
    // button held:
    lcl_dragText(pXTextDocument, aFrom, aTo, 0, /*bRelease=*/false);
    CPPUNIT_ASSERT(aView.m_bOwnCursorAtDropPosition);
    CPPUNIT_ASSERT(!aView.m_bOwnCursorEmpty);
    lcl_continueDrag(pXTextDocument, aTo, aOnShape);

    // Then the view learns that the text would land nowhere there:
    CPPUNIT_ASSERT(aView.m_bOwnCursorAtDropPosition);
    CPPUNIT_ASSERT(aView.m_bOwnCursorEmpty);

    // And a release there moves no text, and the cursor is an ordinary one again:
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aOnShape.getX(),
                                   aOnShape.getY(), 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(u"Test1"_ustr, getParagraph(1)->getString());
    CPPUNIT_ASSERT_EQUAL(u"Test2"_ustr, getParagraph(2)->getString());
    CPPUNIT_ASSERT(!aView.m_bOwnCursorAtDropPosition);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDragDropTextOtherViewEditKeepsDropPosition)
{
    // Given a rectangle in the document, and the paragraphs "Test1" and "Test2", with "Test2"
    // selected in the first view, and a second view with its cursor at the end of the document:
    SwXTextDocument* pXTextDocument = createDoc();
    int nViewA = KitHelper::getCurrentView();
    SwWrtShell* pWrtShellA = getSwDocShell()->GetWrtShell();
    SwTestViewCallback aViewA;
    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xShape(
        xFactory->createInstance(u"com.sun.star.drawing.RectangleShape"_ustr), uno::UNO_QUERY);
    xShape->setSize(awt::Size(3000, 2000));
    uno::Reference<drawing::XDrawPageSupplier> xDrawPageSupplier(mxComponent, uno::UNO_QUERY);
    xDrawPageSupplier->getDrawPage()->add(xShape);
    xShape->setPosition(awt::Point(3000, 8000));
    Point aFrom, aTo;
    lcl_selectSecondParagraph(pWrtShellA, aFrom, aTo);
    SdrPage* pPage
        = pWrtShellA->GetDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    const Point aOnShape = pPage->GetObj(0)->GetSnapRect().Center();
    int nViewB = lcl_addView(pXTextDocument);
    getSwDocShell()->GetWrtShell()->SttEndDoc(/*bStt=*/false);
    auto typeInViewB = [&]() {
        KitHelper::setView(nViewB);
        pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
        pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
        Scheduler::ProcessEventsToIdle();
    };

    // When the first view drags the selection to the end of "Test1" and holds the button, and
    // the second view types meanwhile:
    lcl_dragText(pXTextDocument, aFrom, aTo, 0, /*bRelease=*/false, nViewA);
    CPPUNIT_ASSERT(aViewA.m_bOwnCursorAtDropPosition);
    const tools::Rectangle aDropPosition = aViewA.m_aOwnCursor;
    typeInViewB();

    // Then the drop position of the first view stays where its drag put it:
    CPPUNIT_ASSERT(aViewA.m_bOwnCursorAtDropPosition);
    CPPUNIT_ASSERT(!aViewA.m_bOwnCursorEmpty);
    CPPUNIT_ASSERT_EQUAL(aDropPosition, aViewA.m_aOwnCursor);

    // And when the drag goes on to the rectangle, where the text would land nowhere, and the
    // second view types again:
    lcl_continueDrag(pXTextDocument, aTo, aOnShape, nViewA);
    CPPUNIT_ASSERT(aViewA.m_bOwnCursorEmpty);
    typeInViewB();

    // Then the first view still hears that its drag would land nowhere, which keeps its drag:
    CPPUNIT_ASSERT(aViewA.m_bOwnCursorAtDropPosition);
    CPPUNIT_ASSERT(aViewA.m_bOwnCursorEmpty);

    // And after the release, the cursor of the first view is an ordinary one again:
    lcl_releaseButton(pXTextDocument, nViewA, aOnShape);
    CPPUNIT_ASSERT(!aViewA.m_bOwnCursorAtDropPosition);
    CPPUNIT_ASSERT(!aViewA.m_bOwnCursorEmpty);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDragDropTextDropPositionAtRealCursorAfterEdit)
{
    // Given the paragraphs "Test1" and "Test2", with "Test2" selected in the first view, and a
    // second view with its cursor at the end of the document:
    SwXTextDocument* pXTextDocument = createDoc();
    int nViewA = KitHelper::getCurrentView();
    SwWrtShell* pWrtShellA = getSwDocShell()->GetWrtShell();
    SwTestViewCallback aViewA;
    Point aFrom, aTo;
    lcl_selectSecondParagraph(pWrtShellA, aFrom, aTo);
    int nViewB = lcl_addView(pXTextDocument);
    getSwDocShell()->GetWrtShell()->SttEndDoc(/*bStt=*/false);

    // When the first view drags the selection to the end of "Test1" and holds the button, the
    // second view types, which shows the real cursor of the first view again, and the next move
    // of the drag lands right at that real cursor:
    lcl_dragText(pXTextDocument, aFrom, aTo, 0, /*bRelease=*/false, nViewA);
    const tools::Rectangle aDropAtTest1 = aViewA.m_aOwnCursor;
    KitHelper::setView(nViewB);
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    Scheduler::ProcessEventsToIdle();
    const SwRect aRealCursor = pWrtShellA->GetCharRect();
    lcl_continueDrag(pXTextDocument, aRealCursor.Center(), aRealCursor.Center(), nViewA);

    // Then the drop position of the first view is at that place:
    CPPUNIT_ASSERT(aViewA.m_bOwnCursorAtDropPosition);
    CPPUNIT_ASSERT(!aViewA.m_bOwnCursorEmpty);
    CPPUNIT_ASSERT(aDropAtTest1 != aViewA.m_aOwnCursor);
    CPPUNIT_ASSERT_EQUAL(aRealCursor.Left(), aViewA.m_aOwnCursor.Left());

    lcl_releaseButton(pXTextDocument, nViewA, aRealCursor.Center());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDragDropTextOverProtectedSectionHidesDropPosition)
{
    // Given the paragraphs "Aaa", "Bbb" and "Ccc", with "Ccc" in a write-protected section and
    // "Bbb" selected:
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SwTestViewCallback aView;
    ThreeParagraphs aPoints = lcl_fillThreeParagraphs(pWrtShell);
    lcl_selectParagraph(pWrtShell, getParagraph(3));
    SwSectionData aSection(SectionType::Content, UIName(u"Protected"_ustr));
    aSection.SetProtectFlag(true);
    pWrtShell->InsertSection(aSection);
    lcl_selectParagraph(pWrtShell, getParagraph(2));
    Scheduler::ProcessEventsToIdle();

    // When the selection is dragged to the end of "Aaa" and on into "Ccc", with the button held:
    lcl_dragText(pXTextDocument, aPoints.aInsideSecond, aPoints.aEndOfFirst, 0,
                 /*bRelease=*/false);
    CPPUNIT_ASSERT(aView.m_bOwnCursorAtDropPosition);
    CPPUNIT_ASSERT(!aView.m_bOwnCursorEmpty);
    lcl_continueDrag(pXTextDocument, aPoints.aEndOfFirst, aPoints.aInsideThird);

    // Then the view learns that the text would land nowhere there:
    CPPUNIT_ASSERT(aView.m_bOwnCursorAtDropPosition);
    CPPUNIT_ASSERT(aView.m_bOwnCursorEmpty);

    // And a release there moves no text:
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aPoints.aInsideThird.getX(),
                                   aPoints.aInsideThird.getY(), 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(u"Aaa|Bbb|Ccc|"_ustr, lcl_documentText(mxComponent));
}

/// Adds a rectangle to the document of pXTextDocument that makes the line of "Test1" tall, so
/// that the rectangle stands beside the text, and returns its middle, in twips.
Point lcl_addRectangleBesideTest1(const cpo::uno::Reference<css::lang::XComponent>& xComponent,
                                  SwWrtShell* pWrtShell)
{
    uno::Reference<lang::XMultiServiceFactory> xFactory(xComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xShape(
        xFactory->createInstance(u"com.sun.star.drawing.RectangleShape"_ustr), uno::UNO_QUERY);
    xShape->setSize(awt::Size(3000, 2000));
    uno::Reference<drawing::XDrawPageSupplier> xDrawPageSupplier(xComponent, uno::UNO_QUERY);
    xDrawPageSupplier->getDrawPage()->add(xShape);
    xShape->setPosition(awt::Point(3000, 8000));
    SdrPage* pPage = pWrtShell->GetDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    return pPage->GetObj(0)->GetSnapRect().Center();
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDragDropTextKeepsIdleOn)
{
    // Given the paragraphs "Test1" and "Test2", with "Test2" selected, open in two views:
    SwXTextDocument* pXTextDocument = createDoc();
    int nViewA = KitHelper::getCurrentView();
    SwWrtShell* pWrtShellA = getSwDocShell()->GetWrtShell();
    Point aFrom, aTo;
    lcl_selectSecondParagraph(pWrtShellA, aFrom, aTo);
    lcl_addView(pXTextDocument);
    SwWrtShell* pWrtShellB = getSwDocShell()->GetWrtShell();
    CPPUNIT_ASSERT(pWrtShellA->GetViewOptions()->IsIdle());

    // When the first view drags the selection and holds the button:
    lcl_dragText(pXTextDocument, aFrom, aTo, 0, /*bRelease=*/false, nViewA);

    // Then idle work such as the layout and the spell check stays on for both views:
    CPPUNIT_ASSERT(pWrtShellA->GetViewOptions()->IsIdle());
    CPPUNIT_ASSERT(pWrtShellB->GetViewOptions()->IsIdle());

    lcl_releaseButton(pXTextDocument, nViewA, aTo);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTripleClickTwoViewsClickBetween)
{
    // Given the sentence "Aaa bbb." and a second paragraph, open in two views:
    SwXTextDocument* pXTextDocument = createDoc();
    int nViewA = KitHelper::getCurrentView();
    SwWrtShell* pWrtShellA = getSwDocShell()->GetWrtShell();
    pWrtShellA->Insert(u"Aaa bbb."_ustr);
    pWrtShellA->SttPara(/*bSelect=*/false);
    pWrtShellA->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);
    const Point aInsideAaa = pWrtShellA->GetCharRect().Center();
    pWrtShellA->EndPara(/*bSelect=*/false);
    pWrtShellA->SplitNode();
    pWrtShellA->Insert(u"Ccc"_ustr);
    const Point aBelowText(aInsideAaa.getX(), pWrtShellA->GetCharRect().Bottom() + 3000);
    int nViewB = lcl_addView(pXTextDocument);
    SwWrtShell* pWrtShellB = getSwDocShell()->GetWrtShell();
    auto post = [&](int nView, COKitMouseEventType eType, Point aPos, int nCount) {
        KitHelper::setView(nView);
        pXTextDocument->postMouseEvent(eType, aPos.getX(), aPos.getY(), nCount, MOUSE_LEFT, 0);
        Scheduler::ProcessEventsToIdle();
    };

    // When the second view clicks three times inside "Aaa", and the first view clicks below the
    // text, where its cursor goes to the nearest text, before the third click:
    post(nViewB, COKitMouseEventType::BUTTONDOWN, aInsideAaa, 1);
    post(nViewB, COKitMouseEventType::BUTTONUP, aInsideAaa, 1);
    post(nViewB, COKitMouseEventType::BUTTONDOWN, aInsideAaa, 2);
    post(nViewB, COKitMouseEventType::BUTTONUP, aInsideAaa, 2);
    post(nViewA, COKitMouseEventType::BUTTONDOWN, aBelowText, 1);
    post(nViewA, COKitMouseEventType::BUTTONUP, aBelowText, 1);
    post(nViewB, COKitMouseEventType::BUTTONDOWN, aInsideAaa, 3);
    post(nViewB, COKitMouseEventType::BUTTONUP, aInsideAaa, 3);

    // Then the triple click of the second view selects its whole sentence:
    CPPUNIT_ASSERT_EQUAL(u"Aaa bbb."_ustr, pWrtShellB->GetSelText());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDragDropTextOverInputFieldHidesDropPosition)
{
    // Given the paragraphs "Aaa", "Bbb" and "Ccc", with an input field holding "Field" after
    // "Ccc", and "Bbb" selected:
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SwTestViewCallback aView;
    ThreeParagraphs aPoints = lcl_fillThreeParagraphs(pWrtShell);
    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextContent> xField(
        xFactory->createInstance(u"com.sun.star.text.TextField.Input"_ustr), uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet>(xField, uno::UNO_QUERY_THROW)
        ->setPropertyValue(u"Content"_ustr, uno::Any(u"Field"_ustr));
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    xTextDocument->getText()->insertTextContent(getParagraph(3)->getEnd(), xField,
                                                /*bAbsorb=*/false);
    Scheduler::ProcessEventsToIdle();
    pWrtShell->SttEndDoc(/*bStt=*/false);
    pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/false, 3, /*bBasicCall=*/false);
    const Point aInsideField = pWrtShell->GetCharRect().Center();
    lcl_selectParagraph(pWrtShell, getParagraph(2));

    // When the selection is dragged to the end of "Aaa" and on into the field, with the button
    // held:
    lcl_dragText(pXTextDocument, aPoints.aInsideSecond, aPoints.aEndOfFirst, 0,
                 /*bRelease=*/false);
    CPPUNIT_ASSERT(aView.m_bOwnCursorAtDropPosition);
    CPPUNIT_ASSERT(!aView.m_bOwnCursorEmpty);
    lcl_continueDrag(pXTextDocument, aPoints.aEndOfFirst, aInsideField);

    // Then the view learns that the text would land nowhere there:
    CPPUNIT_ASSERT(aView.m_bOwnCursorAtDropPosition);
    CPPUNIT_ASSERT(aView.m_bOwnCursorEmpty);

    // And a release there moves no text:
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aInsideField.getX(),
                                   aInsideField.getY(), 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(u"Bbb"_ustr, getParagraph(2)->getString());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDragDropTextFromNowhereToRealCursorAfterEdit)
{
    // Given a rectangle beside "Test1", and the paragraphs "Test1" and "Test2", with "Test2"
    // selected in the first view, and a second view with its cursor at the end of the document:
    SwXTextDocument* pXTextDocument = createDoc();
    int nViewA = KitHelper::getCurrentView();
    SwWrtShell* pWrtShellA = getSwDocShell()->GetWrtShell();
    SwTestViewCallback aViewA;
    const Point aOnShape = lcl_addRectangleBesideTest1(mxComponent, pWrtShellA);
    Point aFrom, aTo;
    lcl_selectSecondParagraph(pWrtShellA, aFrom, aTo);
    int nViewB = lcl_addView(pXTextDocument);
    getSwDocShell()->GetWrtShell()->SttEndDoc(/*bStt=*/false);

    // When the first view drags the selection to the end of "Test1" and on to the rectangle,
    // where the text would land nowhere, and holds the button, the second view types, and the
    // next move of the drag lands right at the real cursor of the first view:
    lcl_dragText(pXTextDocument, aFrom, aTo, 0, /*bRelease=*/false, nViewA);
    lcl_continueDrag(pXTextDocument, aTo, aOnShape, nViewA);
    CPPUNIT_ASSERT(aViewA.m_bOwnCursorEmpty);
    KitHelper::setView(nViewB);
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    Scheduler::ProcessEventsToIdle();
    const SwRect aRealCursor = pWrtShellA->GetCharRect();
    lcl_continueDrag(pXTextDocument, aRealCursor.Center(), aRealCursor.Center(), nViewA);

    // Then the first view has a drop position at that place again:
    CPPUNIT_ASSERT(aViewA.m_bOwnCursorAtDropPosition);
    CPPUNIT_ASSERT(!aViewA.m_bOwnCursorEmpty);
    CPPUNIT_ASSERT_EQUAL(aRealCursor.Left(), aViewA.m_aOwnCursor.Left());

    lcl_releaseButton(pXTextDocument, nViewA, aRealCursor.Center());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDragDropTextDropPosition)
{
    // Given the paragraphs "Test1" and "Test2", with "Test2" selected:
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SwTestViewCallback aView;
    Point aFrom, aTo;
    lcl_selectSecondParagraph(pWrtShell, aFrom, aTo);

    // When the selection is dragged to the end of "Test1" and the button is still held:
    lcl_dragText(pXTextDocument, aFrom, aTo, 0, /*bRelease=*/false);

    // Then the cursor marks the drop position:
    CPPUNIT_ASSERT(aView.m_bOwnCursorAtDropPosition);

    // And once the text is dropped, the cursor is an ordinary one again:
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aTo.getX(), aTo.getY(), 1,
                                   MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!aView.m_bOwnCursorAtDropPosition);

    // When Clone Formatting is on and the mouse moves over the text without a button:
    dispatchCommand(mxComponent, u".uno:FormatPaintbrush"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    aView.m_bOwnCursorInvalidated = false;
    pXTextDocument->postMouseEvent(COKitMouseEventType::MOVE, aFrom.getX(), aFrom.getY(), 1, 0, 0);
    Scheduler::ProcessEventsToIdle();

    // Then the cursor that follows the mouse marks no drop position:
    CPPUNIT_ASSERT(aView.m_bOwnCursorInvalidated);
    CPPUNIT_ASSERT(!aView.m_bOwnCursorAtDropPosition);
}
}

namespace
{
/// The controller of the first embedded object of a text document, which is a formula here.
uno::Reference<frame::XController>
getFormulaController(const uno::Reference<lang::XComponent>& xComponent)
{
    uno::Reference<text::XTextEmbeddedObjectsSupplier> xSupplier(xComponent, uno::UNO_QUERY);
    uno::Reference<container::XIndexAccess> xObjects(xSupplier->getEmbeddedObjects(),
                                                     uno::UNO_QUERY);
    uno::Reference<document::XEmbeddedObjectSupplier> xObject(xObjects->getByIndex(0),
                                                              uno::UNO_QUERY);
    uno::Reference<frame::XModel> xModel(xObject->getEmbeddedObject(), uno::UNO_QUERY);
    return xModel->getCurrentController();
}

/// The formula text of the first embedded object of a text document.
OUString getFormulaText(const uno::Reference<lang::XComponent>& xComponent)
{
    uno::Reference<beans::XPropertySet> xFormula(
        getFormulaController(xComponent)->getModel(), uno::UNO_QUERY);
    return xFormula->getPropertyValue(u"Formula"_ustr).get<OUString>();
}
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testInsertGraphicFromRefusedHostNamesTheHost)
{
    // Given a list of allowed data sources that names no host:
    HostFilter::setAllowedHosts("");
    comphelper::ScopeGuard aResetHosts([] { HostFilter::setAllowedHosts(nullptr); });
    createDoc();
    SwTestViewCallback aView;

    // When an image is inserted from a host that is not on the list:
    uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"FileName"_ustr, u"https://picture.invalid/image.png"_ustr),
    };
    dispatchCommand(mxComponent, u".uno:InsertGraphic"_ustr, aArgs);

    // Then the error report names the host, so it can be added to the list:
    std::stringstream aStream(aView.m_aErrorReport.getStr());
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    CPPUNIT_ASSERT_EQUAL(std::string("network"), aTree.get<std::string>("kind"));
    CPPUNIT_ASSERT_EQUAL(std::string("insert"), aTree.get<std::string>("cmd"));
    CPPUNIT_ASSERT_EQUAL(std::string("picture.invalid"), aTree.get<std::string>("host", ""));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testFormulaSelectionSurvivesFrameResize)
{
    // Given a formula that is edited in place, holding the letter a:
    SwXTextDocument* pXTextDocument = createDoc();
    SwTestViewCallback aView;
    dispatchCommand(mxComponent, u".uno:InsertObjectStarMath"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    // Leave the formula at the end, so that its view closes before the callback it reports to.
    comphelper::ScopeGuard aLeaveFormula([this] {
        getSwDocShell()->GetView()->GetIPClient()->DeactivateObject();
        Scheduler::ProcessEventsToIdle();
    });
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 'a', 0);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 'a', 0);
    Scheduler::ProcessEventsToIdle();

    // When the addition element is inserted, which selects its second placeholder and makes the
    // formula wider:
    aView.m_aOwnSelection.clear();
    uno::Sequence<beans::PropertyValue> aArgs(
        comphelper::InitPropertySequence({ { "Text", uno::Any(u"<?> + <?> "_ustr) } }));
    comphelper::dispatchCommand(u".uno:InsertCommandText"_ustr, getFormulaController(mxComponent),
                                aArgs);
    Scheduler::ProcessEventsToIdle();

    // Then the view still shows the selected placeholder. Without the fix, the frame of the
    // formula was reported again after it grew, together with an empty text selection.
    CPPUNIT_ASSERT(!aView.m_aOwnSelection.isEmpty());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testFormulaEditKeepingSizeRepaints)
{
    // Given a formula that is edited in place, a sum with the selected letter t as its upper limit:
    SwXTextDocument* pXTextDocument = createDoc();
    SwTestViewCallback aView;
    dispatchCommand(mxComponent, u".uno:InsertObjectStarMath"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    SfxInPlaceClient* pIPClient = getSwDocShell()->GetView()->GetIPClient();
    // Leave the formula at the end, so that its view closes before the callback it reports to.
    comphelper::ScopeGuard aLeaveFormula([pIPClient] {
        pIPClient->DeactivateObject();
        Scheduler::ProcessEventsToIdle();
    });
    // The caret of the formula shows from the first key on, as it does after a click.
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_BACKSPACE);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_BACKSPACE);
    Scheduler::ProcessEventsToIdle();
    uno::Sequence<beans::PropertyValue> aArgs(
        comphelper::InitPropertySequence({ { "Text", uno::Any(u"sum to{<?>} 6 "_ustr) } }));
    comphelper::dispatchCommand(u".uno:InsertCommandText"_ustr, getFormulaController(mxComponent),
                                aArgs);
    Scheduler::ProcessEventsToIdle();
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 't', 0);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 't', 0);
    Scheduler::ProcessEventsToIdle();
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_SHIFT | KEY_LEFT);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_SHIFT | KEY_LEFT);
    Scheduler::ProcessEventsToIdle();
    const awt::Size aSizeBefore
        = pIPClient->GetObject()->getVisualAreaSize(embed::Aspects::MSOLE_CONTENT);

    // When the t is replaced by an a, which keeps the size of the formula, because the sum sign
    // is wider than its limit:
    aView.m_bTilesInvalidated = false;
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 'a', 0);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 'a', 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(u"sum to { a } 6"_ustr, getFormulaText(mxComponent));
    const awt::Size aSizeAfter
        = pIPClient->GetObject()->getVisualAreaSize(embed::Aspects::MSOLE_CONTENT);
    CPPUNIT_ASSERT_EQUAL(aSizeBefore.Width, aSizeAfter.Width);
    CPPUNIT_ASSERT_EQUAL(aSizeBefore.Height, aSizeAfter.Height);

    // Then the area of the formula is painted again, so the view shows the a. Without the fix,
    // the view kept showing the t until the formula was left.
    CPPUNIT_ASSERT(aView.m_bTilesInvalidated);
}

namespace
{
/// The rectangle at the start of a payload of "x, y, w, h[, more]", empty for none.
tools::Rectangle rectangleOf(std::string_view rPayload)
{
    if (rPayload.empty() || rPayload == "EMPTY")
        return {};
    cpo::uno::Sequence<OUString> aFields
        = comphelper::string::convertCommaSeparated(OUString::fromUtf8(rPayload));
    CPPUNIT_ASSERT(aFields.getLength() >= 4);
    return tools::Rectangle(Point(aFields[0].toInt32(), aFields[1].toInt32()),
                            Size(aFields[2].toInt32(), aFields[3].toInt32()));
}

/// The number of dark pixels in a tile of the area of the document, in twips, that starts at its
/// upper left corner and is a whole number of pixels.
int countDarkPixels(SwXTextDocument& rDocument, const tools::Rectangle& rArea)
{
    // a pixel is 15 twips, as on the screen at 100%
    const int nWidth = rArea.GetWidth() / 15;
    const int nHeight = rArea.GetHeight() / 15;
    std::vector<unsigned char> aBuffer(nWidth * nHeight * 4);
    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetOutputSizePixelScaleOffsetAndKitBuffer(Size(nWidth, nHeight), 1.0, Point(),
                                                       aBuffer.data());
    rDocument.paintTile(*pDevice, nWidth, nHeight, rArea.Left(), rArea.Top(), nWidth * 15,
                        nHeight * 15);
    pDevice->EnableMapMode(false);
    Bitmap aBitmap = pDevice->GetBitmap(Point(0, 0), Size(nWidth, nHeight));
    BitmapScopedReadAccess pAccess(aBitmap);
    int nDark = 0;
    for (int nY = 0; nY < nHeight; ++nY)
        for (int nX = 0; nX < nWidth; ++nX)
            if (Color(pAccess->GetPixel(nY, nX)).GetLuminance() < 100)
                ++nDark;
    return nDark;
}

void clickAt(SwXTextDocument& rDocument, const Point& rPosition)
{
    rDocument.postMouseEvent(COKitMouseEventType::BUTTONDOWN, rPosition.X(), rPosition.Y(), 1,
                             MOUSE_LEFT, 0);
    rDocument.postMouseEvent(COKitMouseEventType::BUTTONUP, rPosition.X(), rPosition.Y(), 1,
                             MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
}
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testEmbeddedSpreadsheetEditInPlace)
{
    // Given a document with a spreadsheet object that shows A1:D5 of its sheet, its cells 1280 x
    // 256 twips:
    comphelper::COKit::setCompatFlag(comphelper::COKit::Compat::scPrintTwipsMsgs);
    comphelper::ScopeGuard aResetFlags([] { comphelper::COKit::resetCompatFlag(); });
    SwXTextDocument* pXTextDocument = createDoc("embedded-spreadsheet.odt");
    SwTestViewCallback aView;
    // the states of the commands are sent, as for a client
    pXTextDocument->initializeForTiledRendering({});
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();

    // When the object is selected and activated, as a double click does:
    CPPUNIT_ASSERT(pWrtShell->GotoFly(UIName(u"Sheet"_ustr), FLYCNTTYPE_OLE, true));
    aView.m_aStateChanges.clear();
    pWrtShell->LaunchOLEObj();
    Scheduler::ProcessEventsToIdle();

    // Then the spreadsheet is active in place, and the view is told it is a spreadsheet. Without
    // the fix, only charts and formulas were activated.
    SfxInPlaceClient* pIPClient = getSwDocShell()->GetView()->GetIPClient();
    CPPUNIT_ASSERT(pIPClient);
    CPPUNIT_ASSERT(pIPClient->IsObjectInPlaceActive());
    // Leave the spreadsheet at the end, so that its view closes before the callback it reports to.
    comphelper::ScopeGuard aLeave([pIPClient] {
        pIPClient->DeactivateObject();
        Scheduler::ProcessEventsToIdle();
    });
    CPPUNIT_ASSERT(aView.m_aGraphicSelection.indexOf("isCalcObject") >= 0);
    // The client is sent the states of the commands of the spreadsheet from the start, such as
    // the one of wrapping the text of a cell, which a text document does not have.
    bool bWrapTextState = false;
    for (const OString& rState : aView.m_aStateChanges)
        bWrapTextState = bWrapTextState || rState.startsWith(".uno:WrapText=");
    CPPUNIT_ASSERT(bWrapTextState);
    // The cell cursor shows on A1, at the corner of the object, in the twips of the document.
    const Point aCorner = pIPClient->GetObjArea().TopLeft();
    tools::Rectangle aCursor = rectangleOf(aView.m_aCellCursor);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aCorner.X()), double(aCursor.Left()), 1.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aCorner.Y()), double(aCursor.Top()), 1.0);

    // When B2 is clicked, in its middle, and 777 is typed into it:
    clickAt(*pXTextDocument, Point(aCorner.X() + 1280 + 640, aCorner.Y() + 256 + 128));
    aCursor = rectangleOf(aView.m_aCellCursor);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aCorner.X() + 1280), double(aCursor.Left()), 1.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aCorner.Y() + 256), double(aCursor.Top()), 1.0);
    const tools::Rectangle aB2(Point(aCorner.X() + 1280, aCorner.Y() + 256), Size(1280, 256));
    CPPUNIT_ASSERT_EQUAL(0, countDarkPixels(*pXTextDocument, aB2));
    aView.m_bTilesInvalidated = false;
    for (char cDigit : { '7', '7', '7' })
    {
        pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, cDigit, 0);
        pXTextDocument->postKeyEvent(COKitKeyEventType::UP, cDigit, 0);
    }
    Scheduler::ProcessEventsToIdle();

    // Then the view is told to paint the tiles again, and they show the text being typed in B2.
    // Without the fix, they showed the picture the object had before it was active, with an
    // empty B2.
    CPPUNIT_ASSERT(aView.m_bTilesInvalidated);
    CPPUNIT_ASSERT(countDarkPixels(*pXTextDocument, aB2) > 0);

    // And once Enter ends the edit, the cell holds the number.
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_RETURN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_RETURN);
    Scheduler::ProcessEventsToIdle();
    uno::Reference<sheet::XSpreadsheetDocument> xSpreadsheet(
        pIPClient->GetObject()->getComponent(), uno::UNO_QUERY_THROW);
    uno::Reference<container::XIndexAccess> xSheets(xSpreadsheet->getSheets(),
                                                    uno::UNO_QUERY_THROW);
    uno::Reference<table::XCellRange> xSheet(xSheets->getByIndex(0), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(777.0, xSheet->getCellByPosition(1, 1)->getValue());

    // And once a click in the text below leaves the spreadsheet, the view is told the document is
    // modified. Without the fix, it was told the state the view had while the spreadsheet was
    // active, which says unmodified, and a save skipped the document.
    aView.m_aStateChanges.clear();
    clickAt(*pXTextDocument, Point(aCorner.X() + 640, aCorner.Y() + 4000));
    CPPUNIT_ASSERT(!pIPClient->IsObjectInPlaceActive());
    aLeave.dismiss();
    OString aModified;
    for (const OString& rState : aView.m_aStateChanges)
        if (rState.startsWith(".uno:ModifiedStatus="))
            aModified = rState;
    CPPUNIT_ASSERT_EQUAL(".uno:ModifiedStatus=true"_ostr, aModified);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testManageChangesListIgnoresOtherViewsCursor)
{
    // Given a document with two tracked insertions in separate paragraphs, a first view with its
    // cursor in the first change and its Manage Changes dialog open, and a second view:
    SwXTextDocument* pXTextDocument = createDoc();
    int nView1 = KitHelper::getCurrentView();
    SwTestViewCallback aView1;
    SwWrtShell* pWrtShell1 = getSwDocShell()->GetWrtShell();
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, {});
    pWrtShell1->Insert(u"First"_ustr);
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, {});
    pWrtShell1->SplitNode();
    pWrtShell1->Insert(u"Plain"_ustr);
    pWrtShell1->SplitNode();
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, {});
    pWrtShell1->Insert(u"Second"_ustr);
    Scheduler::ProcessEventsToIdle();
    const SwRect aSecondArea = pWrtShell1->GetCurrFrame()->getFrameArea();
    pWrtShell1->StartOfSection();
    dispatchCommand(mxComponent, u".uno:AcceptTrackedChanges"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    KitHelper::createView();
    pXTextDocument->initializeForTiledRendering({});
    Scheduler::ProcessEventsToIdle();
    aView1.m_aJSDialogs.clear();

    // When the second view clicks into the second change:
    // A tenth of a centimetre into the line is inside the word.
    constexpr tools::Long INTO_TEXT = 567 / 10;
    const Point aInSecond(aSecondArea.Left() + INTO_TEXT, aSecondArea.Center().Y());
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aInSecond.getX(),
                                   aInSecond.getY(), 1, MOUSE_LEFT, 0);
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aInSecond.getX(),
                                   aInSecond.getY(), 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    // Then the list of the first view keeps its selection, because it follows the cursor of the
    // first view only.
    // Without the fix in place, this test would have failed, because the list of the first view
    // selected the change the second view clicked into.
    for (const OString& rDialog : aView1.m_aJSDialogs)
        CPPUNIT_ASSERT_EQUAL_MESSAGE(rDialog.getStr(), sal_Int32(-1),
                                     rDialog.indexOf("writerchanges"));
    KitHelper::setView(nView1);
    pWrtShell1->GetView().GetViewFrame().SetChildWindow(FN_REDLINE_ACCEPT, false);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testManageChangesSelectWhileOtherViewTypes)
{
    // Given a document with two tracked insertions in separate paragraphs, a first view with its
    // cursor in the plain paragraph between them, and a second view with its Manage Changes
    // dialog open:
    SwXTextDocument* pXTextDocument = createDoc();
    int nView1 = KitHelper::getCurrentView();
    SwTestViewCallback aView1;
    SwWrtShell* pWrtShell1 = getSwDocShell()->GetWrtShell();
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, {});
    pWrtShell1->Insert(u"First"_ustr);
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, {});
    pWrtShell1->SplitNode();
    pWrtShell1->Insert(u"Plain"_ustr);
    pWrtShell1->SplitNode();
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, {});
    pWrtShell1->Insert(u"Second"_ustr);
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, {});
    pWrtShell1->SttEndDoc(/*bStt=*/true);
    pWrtShell1->Down(/*bSelect=*/false);
    pWrtShell1->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 2, /*bBasicCall=*/false);
    Scheduler::ProcessEventsToIdle();
    const SwRect aPlainArea = pWrtShell1->GetCurrFrame()->getFrameArea();
    KitHelper::createView();
    int nView2 = KitHelper::getCurrentView();
    pXTextDocument->initializeForTiledRendering({});
    SwTestViewCallback aView2;
    SwWrtShell* pWrtShell2 = getSwDocShell()->GetView()->GetWrtShellPtr();
    CPPUNIT_ASSERT(pWrtShell2 != pWrtShell1);
    // A view that joins starts at the start of the document, so move the second view into the plain
    // paragraph too:
    pWrtShell2->SttEndDoc(/*bStt=*/true);
    pWrtShell2->Down(/*bSelect=*/false);
    pWrtShell2->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 2, /*bBasicCall=*/false);
    Scheduler::ProcessEventsToIdle();
    dispatchCommand(mxComponent, u".uno:AcceptTrackedChanges"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    OUString sDialogId;
    for (vcl::Window* pWindow = Application::GetFirstTopLevelWindow(); pWindow;
         pWindow = Application::GetNextTopLevelWindow(pWindow))
    {
        vcl::Window* pDialog = pWindow->GetWindow(GetWindowType::Client);
        if (pDialog && pDialog->IsDialog())
            sDialogId = OUString::number(static_cast<sal_uInt64>(pDialog->GetKitWindowId()));
    }
    CPPUNIT_ASSERT(!sDialogId.isEmpty());

    // The list selects a change with a cursor of its own in the cursor ring.
    auto getSelectedText = [](SwWrtShell& rWrtShell)
    {
        OUString aText;
        for (const SwPaM& rPaM : rWrtShell.GetCursor()->GetRingContainer())
            if (rPaM.HasMark())
                aText += rPaM.GetText();
        return aText;
    };
    // The list moves the cursor a tenth of a second after the click, so wait for the selection.
    auto waitForSelectedText = [&getSelectedText](SwWrtShell& rWrtShell, const OUString& rText)
    {
        for (int i = 0; i < 100 && getSelectedText(rWrtShell) != rText; ++i)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            Scheduler::ProcessEventsToIdle();
        }
    };
    // Opening the list already selected the second change in the second view.
    CPPUNIT_ASSERT_EQUAL(u"Second"_ustr, getSelectedText(*pWrtShell2));

    // When the second view selects the first change in its list, and the first view types a
    // character before the list moves the cursor to the change:
    StringMap aSelect{ { u"type"_ustr, u"treeview"_ustr },
                       { u"cmd"_ustr, u"select"_ustr },
                       { u"data"_ustr, u"0"_ustr } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sDialogId, u"writerchanges"_ustr, aSelect));
    KitHelper::setView(nView1);
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    Scheduler::ProcessEventsToIdle();
    waitForSelectedText(*pWrtShell2, u"First"_ustr);

    // Then the cursor of the second view selects the first change, and the first view keeps
    // typing where it was:
    // Without the fix in place, this test would have failed with:
    // - Expected: First
    // - Actual  : Second
    // i.e. the list gave up, because the typing of the first view had made that view current and
    // taken the focus from the dialog.
    CPPUNIT_ASSERT_EQUAL(u"First"_ustr, getSelectedText(*pWrtShell2));
    CPPUNIT_ASSERT(!pWrtShell1->HasSelection());
    CPPUNIT_ASSERT_EQUAL(u"Plxain"_ustr,
                         pWrtShell1->GetCursor()->GetPointNode().GetTextNode()->GetText());
    CPPUNIT_ASSERT_EQUAL(nView1, KitHelper::getCurrentView());

    // When the second view selects the second change in its list, and clicks into the plain
    // paragraph before the list moves the cursor to the change:
    aSelect[u"data"_ustr] = u"1"_ustr;
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sDialogId, u"writerchanges"_ustr, aSelect));
    KitHelper::setView(nView2);
    // A tenth of a centimetre into the line is inside the word.
    constexpr tools::Long INTO_TEXT = 567 / 10;
    const Point aInPlain(aPlainArea.Left() + INTO_TEXT, aPlainArea.Center().Y());
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aInPlain.getX(),
                                   aInPlain.getY(), 1, MOUSE_LEFT, 0);
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aInPlain.getX(), aInPlain.getY(),
                                   1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
    // Nothing tells when the list gave up, so wait twice as long as it waits.
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    Scheduler::ProcessEventsToIdle();

    // Then the cursor of the second view stays where the click put it, so the next key of the
    // second user goes there and does not replace the change.
    CPPUNIT_ASSERT_EQUAL(OUString(), getSelectedText(*pWrtShell2));
    CPPUNIT_ASSERT_EQUAL(u"Plxain"_ustr,
                         pWrtShell2->GetCursor()->GetPointNode().GetTextNode()->GetText());
    pWrtShell2->GetView().GetViewFrame().SetChildWindow(FN_REDLINE_ACCEPT, false);
}

namespace
{
/// The row that the last update of the Manage Changes list in rDialogs selects, or an empty
/// string when no update of the list is among them.
OString lcl_selectedChangesRow(const std::vector<OString>& rDialogs)
{
    OString aSelectedRow;
    for (const OString& rDialog : rDialogs)
    {
        if (rDialog.indexOf("writerchanges") == -1)
            continue;
        std::stringstream aStream{ std::string(rDialog) };
        boost::property_tree::ptree aTree;
        boost::property_tree::read_json(aStream, aTree);
        const auto oControl = aTree.get_child_optional("control");
        if (!oControl || oControl->get<std::string>("id", "") != "writerchanges")
            continue;
        for (const auto& rEntry : oControl->get_child("entries"))
        {
            if (rEntry.second.get<bool>("selected", false))
                aSelectedRow = OString(rEntry.second.get<std::string>("row"));
        }
    }
    return aSelectedRow;
}

/// Whether rStateChanges report that the sidebar switched to the deck with the command
/// rDeckCommand.
bool lcl_sidebarSwitchedToDeck(const std::vector<OString>& rStateChanges,
                               std::string_view rDeckCommand)
{
    for (const OString& rStateChange : rStateChanges)
    {
        if (!rStateChange.startsWith("{"))
            continue;
        std::stringstream aStream{ std::string(rStateChange) };
        boost::property_tree::ptree aTree;
        boost::property_tree::read_json(aStream, aTree);
        if (aTree.get<std::string>("commandName", "") == rDeckCommand
            && aTree.get<std::string>("state", "") == "true")
            return true;
    }
    return false;
}
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testManageChangesListFollowsNextAndPreviousChange)
{
    // Given a document with two tracked insertions in separate paragraphs, the cursor at its end
    // and the Manage Changes dialog open:
    createDoc();
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, {});
    pWrtShell->Insert(u"First"_ustr);
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, {});
    pWrtShell->SplitNode();
    pWrtShell->Insert(u"Plain"_ustr);
    pWrtShell->SplitNode();
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, {});
    pWrtShell->Insert(u"Second"_ustr);
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, {});
    dispatchCommand(mxComponent, u".uno:AcceptTrackedChanges"_ustr, {});
    pWrtShell->EndOfSection();
    Scheduler::ProcessEventsToIdle();

    // When going to the previous change, the second one:
    aView.m_aJSDialogs.clear();
    dispatchCommand(mxComponent, u".uno:PreviousTrackedChange"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    // Then the list of changes selects its second row.
    // Without the fix in place, this test would have failed, because the list kept its selection
    // and sent no update.
    CPPUNIT_ASSERT_EQUAL(u"Second"_ustr, pWrtShell->GetSelText());
    CPPUNIT_ASSERT_EQUAL("1"_ostr, lcl_selectedChangesRow(aView.m_aJSDialogs));

    // When going to the previous change, the first one, and then to the next change, the second
    // one again:
    aView.m_aJSDialogs.clear();
    dispatchCommand(mxComponent, u".uno:PreviousTrackedChange"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(u"First"_ustr, pWrtShell->GetSelText());
    CPPUNIT_ASSERT_EQUAL("0"_ostr, lcl_selectedChangesRow(aView.m_aJSDialogs));
    aView.m_aJSDialogs.clear();
    dispatchCommand(mxComponent, u".uno:NextTrackedChange"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    // Then the list of changes selects its second row again.
    CPPUNIT_ASSERT_EQUAL(u"Second"_ustr, pWrtShell->GetSelText());
    CPPUNIT_ASSERT_EQUAL("1"_ostr, lcl_selectedChangesRow(aView.m_aJSDialogs));
    pWrtShell->GetView().GetViewFrame().SetChildWindow(FN_REDLINE_ACCEPT, false);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testChangeBarClickSelectsInManageChangesPanel)
{
    // Given a document with two tracked insertions in separate paragraphs, the Manage Changes deck
    // shown in the sidebar, and its list at the second change:
    SwXTextDocument* pXTextDocument = createDoc();
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, {});
    pWrtShell->Insert(u"First"_ustr);
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, {});
    pWrtShell->SplitNode();
    pWrtShell->Insert(u"Plain"_ustr);
    pWrtShell->SplitNode();
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, {});
    pWrtShell->Insert(u"Second"_ustr);
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, {});
    sfx2::sidebar::Sidebar::Setup(u"");
    Scheduler::ProcessEventsToIdle();
    dispatchCommand(mxComponent, u".uno:SidebarDeck.SwManageChangesDeck"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    // The change bar is in the left margin, a quarter of a centimetre from the paragraph.
    constexpr tools::Long CHANGE_BAR_DISTANCE = 567 / 4;
    pWrtShell->StartOfSection();
    const SwRect aFirstArea = pWrtShell->GetCurrFrame()->getFrameArea();
    const Point aChangeBar(aFirstArea.Left() - CHANGE_BAR_DISTANCE, aFirstArea.Center().Y());
    pWrtShell->EndOfSection();
    aView.m_aJSDialogs.clear();
    dispatchCommand(mxComponent, u".uno:PreviousTrackedChange"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL("1"_ostr, lcl_selectedChangesRow(aView.m_aJSDialogs));
    // Collapse the selection, which leaves the list as it is.
    pWrtShell->EnterStdMode();

    // When clicking the change bar of the first change:
    aView.m_aJSDialogs.clear();
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aChangeBar.getX(),
                                   aChangeBar.getY(), 1, MOUSE_LEFT, 0);
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aChangeBar.getX(),
                                   aChangeBar.getY(), 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    // Then the first change is selected, in the document and in the list of the sidebar:
    CPPUNIT_ASSERT_EQUAL(u"First"_ustr, pWrtShell->GetSelText());
    CPPUNIT_ASSERT_EQUAL("0"_ostr, lcl_selectedChangesRow(aView.m_aJSDialogs));
    // And the Manage Changes dialog stays closed.
    // Without the fix in place, this test would have failed, because the click opened the dialog
    // as well.
    CPPUNIT_ASSERT(!pWrtShell->GetView().GetViewFrame().GetChildWindow(FN_REDLINE_ACCEPT));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testChangeBarClickAfterPreviousChange)
{
    // Given a document with two tracked insertions in separate paragraphs, and the second change
    // selected by Previous Change:
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, {});
    pWrtShell->Insert(u"First"_ustr);
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, {});
    pWrtShell->SplitNode();
    pWrtShell->Insert(u"Plain"_ustr);
    pWrtShell->SplitNode();
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, {});
    pWrtShell->Insert(u"Second"_ustr);
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, {});
    // The change bar is in the left margin, a quarter of a centimetre from the paragraph.
    constexpr tools::Long CHANGE_BAR_DISTANCE = 567 / 4;
    pWrtShell->StartOfSection();
    const SwRect aFirstArea = pWrtShell->GetCurrFrame()->getFrameArea();
    const Point aChangeBar(aFirstArea.Left() - CHANGE_BAR_DISTANCE, aFirstArea.Center().Y());
    pWrtShell->EndOfSection();
    dispatchCommand(mxComponent, u".uno:PreviousTrackedChange"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(u"Second"_ustr, pWrtShell->GetSelText());

    // When clicking the change bar of the first change:
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aChangeBar.getX(),
                                   aChangeBar.getY(), 1, MOUSE_LEFT, 0);
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aChangeBar.getX(),
                                   aChangeBar.getY(), 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    // Then the first change is selected.
    // Without the fix in place, this test would have failed, because the click only removed the
    // selection of the second change.
    CPPUNIT_ASSERT_EQUAL(u"First"_ustr, pWrtShell->GetSelText());
}

namespace
{
/// The width and the height of a test tile in pixels.
constexpr tools::Long nTilePixels = 512;

/// A tile of nTilePixels pixels that shows nTileSize twips from (nTilePosX, nTilePosY), painted by
/// the paint code of the frames or from the primitive decomposition of the pages.
Bitmap paintOneTile(SwXTextDocument* pXTextDocument, bool bFromPrimitives, int nTilePosX,
                    int nTilePosY, tools::Long nTileSize)
{
    SwViewShell* pShell = pXTextDocument->GetDocShell()->GetWrtShell();
    const bool bWasFromPrimitives = pShell->IsTilesFromPrimitives();
    pShell->SetTilesFromPrimitives(bFromPrimitives);
    comphelper::ScopeGuard aGuard(
        [pShell, bWasFromPrimitives] { pShell->SetTilesFromPrimitives(bWasFromPrimitives); });
    const tools::Long nSize = nTilePixels;
    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    std::vector<unsigned char> aPixmap(nSize * nSize * 4, 0);
    pDevice->SetBackground(Wallpaper(COL_TRANSPARENT));
    pDevice->SetOutputSizePixelScaleOffsetAndKitBuffer(Size(nSize, nSize), 1.0, Point(),
                                                        aPixmap.data());
    pXTextDocument->paintTile(*pDevice, nSize, nSize, nTilePosX, nTilePosY, nTileSize, nTileSize);
    pDevice->EnableMapMode(false);
    return pDevice->GetBitmap(Point(0, 0), Size(nSize, nSize));
}

/// Whether two colors are within three eighths of the range of each other in every color channel.
bool closeColors(const Color& rOne, const Color& rOther)
{
    return std::abs(rOne.GetRed() - rOther.GetRed()) <= 96
           && std::abs(rOne.GetGreen() - rOther.GetGreen()) <= 96
           && std::abs(rOne.GetBlue() - rOther.GetBlue()) <= 96;
}

/// Whether a pixel of rOther within nReach pixels of (nCenterX, nCenterY) has a color close to
/// rColor.
bool hasCloseNeighbor(const BitmapScopedReadAccess& rOther, const Size& rSize,
                      tools::Long nCenterX, tools::Long nCenterY, const Color& rColor,
                      tools::Long nReach)
{
    for (tools::Long nY = std::max<tools::Long>(nCenterY - nReach, 0);
         nY <= std::min<tools::Long>(nCenterY + nReach, rSize.Height() - 1); ++nY)
    {
        for (tools::Long nX = std::max<tools::Long>(nCenterX - nReach, 0);
             nX <= std::min<tools::Long>(nCenterX + nReach, rSize.Width() - 1); ++nX)
        {
            if (closeColors(rColor, Color(rOther->GetPixel(nY, nX))))
                return true;
        }
    }
    return false;
}

/// The share of the pixels where the color of one tile has no close match within nReach pixels
/// in the other tile. The paint code snaps lines and text to whole pixels of the screen at 100%,
/// which are 15 twips, and the primitives keep their exact positions. So the same content can lie
/// up to 15 twips apart, and the anti-aliased edge of a line has other levels of gray when the
/// line lies at another fraction of a pixel. nReach is the number of pixels of the tile that
/// cover 15 twips: one at 100%, two at 200%.
double differingShare(const Bitmap& rOne, const Bitmap& rOther, tools::Long nReach = 1)
{
    const Size aSize = rOne.GetSizePixel();
    BitmapScopedReadAccess pOne(rOne);
    BitmapScopedReadAccess pOther(rOther);
    tools::Long nDiffering = 0;
    for (tools::Long nY = 0; nY < aSize.Height(); ++nY)
    {
        for (tools::Long nX = 0; nX < aSize.Width(); ++nX)
        {
            const Color aOne(pOne->GetPixel(nY, nX));
            const Color aOther(pOther->GetPixel(nY, nX));
            if (closeColors(aOne, aOther))
                continue;
            if (!hasCloseNeighbor(pOther, aSize, nX, nY, aOne, nReach)
                || !hasCloseNeighbor(pOne, aSize, nX, nY, aOther, nReach))
                ++nDiffering;
        }
    }
    return double(nDiffering) / (aSize.Width() * aSize.Height());
}

/// The number of pixels in the rows from nFromY up to, but without, nToY that are dark, as text on
/// white paper is.
tools::Long countDarkPixels(const Bitmap& rBitmap, tools::Long nFromY, tools::Long nToY)
{
    const Size aSize = rBitmap.GetSizePixel();
    BitmapScopedReadAccess pAccess(rBitmap);
    tools::Long nDark = 0;
    for (tools::Long nY = std::max<tools::Long>(nFromY, 0); nY < std::min(nToY, aSize.Height());
         ++nY)
    {
        for (tools::Long nX = 0; nX < aSize.Width(); ++nX)
        {
            if (Color(pAccess->GetPixel(nY, nX)).IsDark())
                ++nDark;
        }
    }
    return nDark;
}

/// The number of pixels of the whole tile that are dark.
tools::Long countDarkPixels(const Bitmap& rBitmap)
{
    return countDarkPixels(rBitmap, 0, rBitmap.GetSizePixel().Height());
}

/// A run of dark pixels along a row or a column of a tile.
struct DarkRun
{
    /// The first dark pixel of the run.
    tools::Long mnFirst;
    /// The last dark pixel of the run.
    tools::Long mnLast;
};

/// The runs of dark pixels along the row nFixed of a tile, or along its column nFixed, between the
/// pixels nFrom and nTo, without nTo. Color::IsDark takes a gray of up to about 158 of 255 as dark.
/// A black line that is one pixel wide covers at least half of one pixel wherever it lies, which
/// anti-aliasing turns into a gray of 128 at most, so every black line makes a run. Dark pixels
/// with at most two light pixels between them belong to one run, so two lines that touch are one
/// run in either tile.
std::vector<DarkRun> darkRuns(const Bitmap& rBitmap, bool bAlongRow, tools::Long nFixed,
                              tools::Long nFrom, tools::Long nTo)
{
    const Size aSize = rBitmap.GetSizePixel();
    BitmapScopedReadAccess pAccess(rBitmap);
    std::vector<DarkRun> aRuns;
    const tools::Long nEnd = std::min(nTo, bAlongRow ? aSize.Width() : aSize.Height());
    for (tools::Long nAlong = std::max<tools::Long>(nFrom, 0); nAlong < nEnd; ++nAlong)
    {
        const Color aColor(bAlongRow ? pAccess->GetPixel(nFixed, nAlong)
                                     : pAccess->GetPixel(nAlong, nFixed));
        if (!aColor.IsDark())
            continue;
        if (!aRuns.empty() && nAlong - aRuns.back().mnLast <= 3)
            aRuns.back().mnLast = nAlong;
        else
            aRuns.push_back(DarkRun{ nAlong, nAlong });
    }
    return aRuns;
}

/// Asserts that two tiles have the same number of dark runs, and that each run starts and ends
/// within nReach pixels of its counterpart. The paint code snaps a line to whole pixels of the
/// screen at 100% and the primitives keep its exact position, which moves an edge by up to 15
/// twips. nReach is the number of pixels of the tile that cover that.
void assertSameDarkRuns(const std::vector<DarkRun>& rPainted,
                        const std::vector<DarkRun>& rFromPrimitives, tools::Long nReach)
{
    CPPUNIT_ASSERT_EQUAL(rPainted.size(), rFromPrimitives.size());
    for (size_t nRun = 0; nRun < rPainted.size(); ++nRun)
    {
        CPPUNIT_ASSERT_LESSEQUAL(nReach,
                                 std::abs(rPainted[nRun].mnFirst - rFromPrimitives[nRun].mnFirst));
        CPPUNIT_ASSERT_LESSEQUAL(nReach,
                                 std::abs(rPainted[nRun].mnLast - rFromPrimitives[nRun].mnLast));
    }
}
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTileFromPrimitivesLooksLikeThePaintedTile)
{
    // Text, a paragraph border and a table are the parts the decomposition builds on its own.
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    // The tile from the primitives has no formatting marks, and an earlier test can leave them
    // shown for new documents.
    SwViewOption aViewOptions(*pWrtShell->GetViewOptions());
    aViewOptions.SetViewMetaChars(false);
    pWrtShell->ApplyViewOptions(aViewOptions);
    pWrtShell->Insert(u"The decomposition draws this text like the paint code does."_ustr);
    table::BorderLine2 aBorder;
    aBorder.OuterLineWidth = 50;
    aBorder.LineWidth = 50;
    uno::Reference<beans::XPropertySet> xParagraph(getParagraph(1), uno::UNO_QUERY);
    xParagraph->setPropertyValue(u"BottomBorder"_ustr, uno::Any(aBorder));
    pWrtShell->SplitNode();
    SwInsertTableOptions aTableOptions(SwInsertTableFlags::DefaultBorder, 0);
    pWrtShell->InsertTable(aTableOptions, /*nRows=*/2, /*nCols=*/2);
    Scheduler::ProcessEventsToIdle();

    // The first two tiles show the top left of the first page at 100%.
    const Bitmap aPainted = paintOneTile(pXTextDocument, /*bFromPrimitives=*/false, 0, 0, 7680);
    const Bitmap aFromPrimitives
        = paintOneTile(pXTextDocument, /*bFromPrimitives=*/true, 0, 0, 7680);

    // The tile shows the text and the table lines, rather than paper alone.
    CPPUNIT_ASSERT_GREATER(tools::Long(100), countDarkPixels(aFromPrimitives));
    // The limit is 0.2% of the tile. One horizontal table line is about 0.33% of it, so a tile
    // that lacks such a line is over the limit.
    CPPUNIT_ASSERT_LESS(0.002, differingShare(aPainted, aFromPrimitives));

    // The next tiles start inside the page at 200% and still show the start of the text and of
    // the table. They check that the offset and the scale of the tile apply to the primitives.
    const Bitmap aPaintedZoomed
        = paintOneTile(pXTextDocument, /*bFromPrimitives=*/false, 960, 960, 3840);
    const Bitmap aZoomedFromPrimitives
        = paintOneTile(pXTextDocument, /*bFromPrimitives=*/true, 960, 960, 3840);
    CPPUNIT_ASSERT_GREATER(tools::Long(100), countDarkPixels(aZoomedFromPrimitives));
    // At 200% a pixel is 7.5 twips, so the same content lies up to two pixels apart.
    CPPUNIT_ASSERT_LESS(0.002, differingShare(aPaintedZoomed, aZoomedFromPrimitives, /*nReach=*/2));

    // The layout says where the text line, the paragraph border and the table lie on the page.
    const SwRootFrame* pLayout = pWrtShell->getIDocumentLayoutAccess().GetCurrentLayout();
    const SwPageFrame* pPage = static_cast<const SwPageFrame*>(pLayout->Lower());
    CPPUNIT_ASSERT(pPage);
    const SwLayoutFrame* pBody = pPage->FindBodyCont();
    CPPUNIT_ASSERT(pBody);
    const SwFrame* pTextFrame = pBody->Lower();
    CPPUNIT_ASSERT(pTextFrame);
    CPPUNIT_ASSERT(pTextFrame->IsTextFrame());
    const SwFrame* pTableFrame = pTextFrame->GetNext();
    CPPUNIT_ASSERT(pTableFrame);
    CPPUNIT_ASSERT(pTableFrame->IsTabFrame());
    const SwFrame* pFirstRowFrame = static_cast<const SwLayoutFrame*>(pTableFrame)->Lower();
    CPPUNIT_ASSERT(pFirstRowFrame);
    const SwRect aText = pTextFrame->getFrameArea();
    const SwRect aTable = pTableFrame->getFrameArea();
    const SwRect aFirstRow = pFirstRowFrame->getFrameArea();
    // The text line fills the print area of its frame, and the bottom border lies under it.
    const tools::Long nTextLineTop = aText.Top() + pTextFrame->getFramePrintArea().Top();
    const tools::Long nTextLineBottom
        = nTextLineTop + pTextFrame->getFramePrintArea().Height();

    // A tile of 1440 twips is about 2.8 twips per pixel. The text line is about 100 pixels tall,
    // the paragraph border about 10 pixels thick and a table line between 3 and 4 pixels thick.
    const tools::Long nCloseSize = 1440;
    const auto toPixels = [](tools::Long nTwips) { return nTwips * nTilePixels / nCloseSize; };
    // The same content lies up to 15 twips apart in the two tiles, which is six pixels here. That
    // is less than the distance between any two lines of the test document at this scale.
    const tools::Long nCloseReach = toPixels(15) + 1;

    // A tile that starts shortly before the text shows the first words of the text line.
    const int nTextTileX = int(aText.Left()) - 120;
    const int nTextTileY = int(aText.Top()) - 120;
    const Bitmap aPaintedText = paintOneTile(pXTextDocument, /*bFromPrimitives=*/false,
                                             nTextTileX, nTextTileY, nCloseSize);
    const Bitmap aTextFromPrimitives = paintOneTile(pXTextDocument, /*bFromPrimitives=*/true,
                                                    nTextTileX, nTextTileY, nCloseSize);
    // The rows of the text line hold the glyphs alone, without the border and the table lines.
    const tools::Long nPaintedInk = countDarkPixels(
        aPaintedText, toPixels(nTextLineTop - nTextTileY), toPixels(nTextLineBottom - nTextTileY));
    const tools::Long nInkFromPrimitives
        = countDarkPixels(aTextFromPrimitives, toPixels(nTextLineTop - nTextTileY),
                          toPixels(nTextLineBottom - nTextTileY));
    // One stem of a letter is over 200 dark pixels at this scale, so 500 means several glyphs.
    CPPUNIT_ASSERT_GREATER(tools::Long(500), nPaintedInk);
    CPPUNIT_ASSERT_GREATER(tools::Long(500), nInkFromPrimitives);
    // Both tiles have the same number of dark pixels within 15%, so the glyphs have the same size
    // and weight and none is missing. Hinting and the pixel grid change the edge pixels of a glyph.
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(nPaintedInk), double(nInkFromPrimitives),
                                 0.15 * nPaintedInk);
    // The limit is 0.2% of the tile. The part of the paragraph border in this tile is about 1.8%
    // of it, and one letter is about 0.2% to 0.4%.
    CPPUNIT_ASSERT_LESS(0.002, differingShare(aPaintedText, aTextFromPrimitives, nCloseReach));

    // A tile around the top left corner of the table shows the end of the paragraph border above
    // the table, the left line of the table and its horizontal lines.
    const int nCornerTileX = int(aTable.Left()) - 240;
    const int nCornerTileY = int(aTable.Top()) - 240;
    const Bitmap aPaintedCorner = paintOneTile(pXTextDocument, /*bFromPrimitives=*/false,
                                               nCornerTileX, nCornerTileY, nCloseSize);
    const Bitmap aCornerFromPrimitives = paintOneTile(pXTextDocument, /*bFromPrimitives=*/true,
                                                      nCornerTileX, nCornerTileY, nCloseSize);
    // The limit is 0.2% of the tile. One horizontal table line is about 0.6% of this tile and the
    // left line of the table about 0.4%.
    CPPUNIT_ASSERT_LESS(0.002,
                        differingShare(aPaintedCorner, aCornerFromPrimitives, nCloseReach));

    // The row of pixels through the middle of the empty first table row crosses the left line of
    // the table. Both tiles show that line, at the same place and with the same thickness.
    const tools::Long nRowY = toPixels(aFirstRow.Top() + aFirstRow.Height() / 2 - nCornerTileY);
    const std::vector<DarkRun> aPaintedVerticalLines
        = darkRuns(aPaintedCorner, /*bAlongRow=*/true, nRowY, 0, nTilePixels);
    CPPUNIT_ASSERT_GREATEREQUAL(size_t(1), aPaintedVerticalLines.size());
    assertSameDarkRuns(aPaintedVerticalLines,
                       darkRuns(aCornerFromPrimitives, /*bAlongRow=*/true, nRowY, 0, nTilePixels),
                       nCloseReach);

    // The column of pixels 600 twips inside the first cell, from the middle of the first table
    // row to shortly under the table, crosses the line between the two rows and the bottom line
    // of the table. Both tiles show these lines, at the same places and with the same thickness.
    const tools::Long nColumnX = toPixels(aTable.Left() + 600 - nCornerTileX);
    const tools::Long nUnderTable = toPixels(aTable.Top() + aTable.Height() + 100 - nCornerTileY);
    const std::vector<DarkRun> aPaintedHorizontalLines
        = darkRuns(aPaintedCorner, /*bAlongRow=*/false, nColumnX, nRowY, nUnderTable);
    CPPUNIT_ASSERT_GREATEREQUAL(size_t(2), aPaintedHorizontalLines.size());
    assertSameDarkRuns(aPaintedHorizontalLines,
                       darkRuns(aCornerFromPrimitives, /*bAlongRow=*/false, nColumnX, nRowY,
                                nUnderTable),
                       nCloseReach);

    // The same column from the first whole pixel under the text line to the middle of the first
    // table row crosses the paragraph border and the top line of the table, which touch and make
    // one run. Both tiles show that run with the same start and the same end, so the border and
    // the top line have the same place and the same thickness in both.
    const tools::Long nUnderText = toPixels(nTextLineBottom - nCornerTileY) + 1;
    const std::vector<DarkRun> aPaintedBorder
        = darkRuns(aPaintedCorner, /*bAlongRow=*/false, nColumnX, nUnderText, nRowY);
    CPPUNIT_ASSERT_GREATEREQUAL(size_t(1), aPaintedBorder.size());
    assertSameDarkRuns(aPaintedBorder,
                       darkRuns(aCornerFromPrimitives, /*bAlongRow=*/false, nColumnX, nUnderText,
                                nRowY),
                       nCloseReach);
}

namespace
{
/// Asks for the primitives of the first page, as a client that draws the pages from them does.
void requestFirstVectorPage(SwXTextDocument& rDocument, SwWrtShell& rShell)
{
    const SwPageFrame* pPage = rShell.GetLayout()->GetLower()->DynCastPageFrame();
    CPPUNIT_ASSERT(pPage);
    const OString aCommand = ".uno:VectorPrimitives?partid=" + sw::vector::partIdOf(*pPage);
    tools::JsonWriter aWriter;
    rDocument.getCommandValues(aWriter, KitParsedCommand::parse(aCommand));
    aWriter.finishAndGetAsOString();
}
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testCaretOfTiledDocumentHasRectangleOnly)
{
    // A document whose pages go out as tiles only sends the rectangle of the caret. A caret
    // that moves over a zero-width character then sends the same message as before.
    createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"abc"_ustr);
    Scheduler::ProcessEventsToIdle();

    std::optional<OString> oPayload = pWrtShell->GetVisibleCursor()->getKitPayload(
        COKitCallbackType::INVALIDATE_VISIBLE_CURSOR, /*nViewId=*/0);
    CPPUNIT_ASSERT(oPayload);
    std::stringstream aStream((std::string(*oPayload)));
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);

    CPPUNIT_ASSERT(aTree.get_child_optional("rectangle"));
    CPPUNIT_ASSERT(!aTree.get_child_optional("object"));
    CPPUNIT_ASSERT(!aTree.get_child_optional("paragraph"));
    CPPUNIT_ASSERT(!aTree.get_child_optional("index"));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testCaretNamesItsTextFrameAndIndex)
{
    // The caret message says where the caret is in the text of the frame that holds it, the way
    // the vector primitives of that frame index their text.
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    requestFirstVectorPage(*pXTextDocument, *pWrtShell);
    pWrtShell->Insert(u"first"_ustr);
    pWrtShell->SplitNode();
    pWrtShell->Insert(u"abc"_ustr);
    pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);
    Scheduler::ProcessEventsToIdle();

    const SwContentFrame* pFrame = pWrtShell->GetCurrFrame();
    CPPUNIT_ASSERT(pFrame);
    std::optional<OString> oPayload = pWrtShell->GetVisibleCursor()->getKitPayload(
        COKitCallbackType::INVALIDATE_VISIBLE_CURSOR, /*nViewId=*/0);
    CPPUNIT_ASSERT(oPayload);
    std::stringstream aStream((std::string(*oPayload)));
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);

    CPPUNIT_ASSERT_EQUAL(std::to_string(pFrame->GetFrameId()), aTree.get<std::string>("object"));
    CPPUNIT_ASSERT_EQUAL(std::string("0"), aTree.get<std::string>("paragraph"));
    CPPUNIT_ASSERT_EQUAL(std::string("2"), aTree.get<std::string>("index"));
    // Nothing is selected, so there is no other end.
    CPPUNIT_ASSERT(!aTree.get_child_optional("anchorIndex"));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testCaretNamesTheOtherEndOfASelectionInItsFrame)
{
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    requestFirstVectorPage(*pXTextDocument, *pWrtShell);
    pWrtShell->Insert(u"abcd"_ustr);
    pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/true, 3, /*bBasicCall=*/false);
    Scheduler::ProcessEventsToIdle();

    std::optional<OString> oPayload = pWrtShell->GetVisibleCursor()->getKitPayload(
        COKitCallbackType::INVALIDATE_VISIBLE_CURSOR, /*nViewId=*/0);
    CPPUNIT_ASSERT(oPayload);
    std::stringstream aStream((std::string(*oPayload)));
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);

    CPPUNIT_ASSERT_EQUAL(std::string("1"), aTree.get<std::string>("index"));
    CPPUNIT_ASSERT_EQUAL(std::string("0"), aTree.get<std::string>("anchorParagraph"));
    CPPUNIT_ASSERT_EQUAL(std::string("4"), aTree.get<std::string>("anchorIndex"));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTextCursorGoesToAnIndexOfATextFrame)
{
    // A client that moved the caret itself names the text frame and the offsets in its text.
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"first"_ustr);
    pWrtShell->SplitNode();
    pWrtShell->Insert(u"abcd"_ustr);
    const sal_uInt64 nSecond = pWrtShell->GetCurrFrame()->GetFrameId();
    pWrtShell->SttEndDoc(/*bStt=*/true);
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT(pXTextDocument->setKitTextCursor(pWrtShell->GetView(), nSecond, 0, 1, 0, 3));

    CPPUNIT_ASSERT_EQUAL(nSecond, sal_uInt64(pWrtShell->GetCurrFrame()->GetFrameId()));
    CPPUNIT_ASSERT_EQUAL(u"bc"_ustr, pWrtShell->GetSelText());
    // A frame that does not exist moves nothing.
    CPPUNIT_ASSERT(
        !pXTextDocument->setKitTextCursor(pWrtShell->GetView(), nSecond + 1000, 0, 0, 0, 0));
    CPPUNIT_ASSERT_EQUAL(u"bc"_ustr, pWrtShell->GetSelText());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTextCursorBeforeTheTextStaysAtItsStart)
{
    // An offset before the start of the text frame puts the caret at the start of its text.
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"abcd"_ustr);
    const sal_uInt64 nFrame = pWrtShell->GetCurrFrame()->GetFrameId();
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT(pXTextDocument->setKitTextCursor(pWrtShell->GetView(), nFrame, 0, -5, 0, 2));

    CPPUNIT_ASSERT_EQUAL(u"ab"_ustr, pWrtShell->GetSelText());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), pWrtShell->GetCursor()->GetPoint()->GetContentIndex());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTextCursorMovesTheCaretOfTheViewThatSentIt)
{
    // The caret of the view named with the text frame moves, while the current view is another.
    SwXTextDocument* pXTextDocument = createDoc();
    SwTestViewCallback aView1;
    int nView1 = KitHelper::getCurrentView();
    SwWrtShell* pWrtShell1 = pXTextDocument->GetDocShell()->GetWrtShell();
    pWrtShell1->Insert(u"abcd"_ustr);
    const sal_uInt64 nFrame = pWrtShell1->GetCurrFrame()->GetFrameId();
    KitHelper::createView();
    SwTestViewCallback aView2;
    SwWrtShell* pWrtShell2 = pXTextDocument->GetDocShell()->GetWrtShell();
    pWrtShell2->SttEndDoc(/*bStt=*/true);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(nView1 != KitHelper::getCurrentView());

    CPPUNIT_ASSERT(pXTextDocument->setKitTextCursor(pWrtShell1->GetView(), nFrame, 0, 1, 0, 3));

    CPPUNIT_ASSERT_EQUAL(u"bc"_ustr, pWrtShell1->GetSelText());
    CPPUNIT_ASSERT(!pWrtShell2->HasSelection());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), pWrtShell2->GetCursor()->GetPoint()->GetContentIndex());
}

namespace
{
/// Clicks the left button once at aPos, in twips.
void lcl_click(SwXTextDocument* pXTextDocument, Point aPos)
{
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aPos.getX(), aPos.getY(), 1,
                                   MOUSE_LEFT, 0);
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aPos.getX(), aPos.getY(), 1,
                                   MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
}
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testClickOutsideVerticalTextBoxEndsEdit)
{
    // Given a document with a vertical text box beside the body text:
    SwXTextDocument* pXTextDocument = createDoc("vertical-text-box.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    // The end of the body text, away from the anchor of the box at the start of the paragraph.
    pWrtShell->EndPara();
    Point aInBody = pWrtShell->GetCharRect().Center();
    pWrtShell->SttPara();
    SdrPage* pPage = pWrtShell->GetDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    tools::Rectangle aShapeRect = pPage->GetObj(0)->GetLogicRect();
    // The first column of text runs down the right edge of the box.
    Point aOnText(aShapeRect.Right() - 150, aShapeRect.Top() + 600);

    // When the user clicks the text of the box, which starts editing it, and then clicks the body
    // text:
    lcl_click(pXTextDocument, aOnText);
    CPPUNIT_ASSERT(pWrtShell->GetDrawView()->IsTextEdit());
    lcl_click(pXTextDocument, aInBody);

    // Then the editing of the box ends and nothing is selected any more:
    CPPUNIT_ASSERT(!pWrtShell->GetDrawView()->IsTextEdit());
    CPPUNIT_ASSERT_EQUAL(size_t(0), pWrtShell->GetDrawView()->GetMarkedObjectList().GetMarkCount());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDeleteVerticalTextBoxAfterClickBesideText)
{
    // Given a document with a vertical text box, its columns of text at the right edge:
    SwXTextDocument* pXTextDocument = createDoc("vertical-text-box.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SdrPage* pPage = pWrtShell->GetDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    tools::Rectangle aShapeRect = pPage->GetObj(0)->GetLogicRect();
    // The empty part of the box, a short way left of the columns of text.
    Point aBesideText(aShapeRect.Left() + aShapeRect.GetWidth() * 3 / 4,
                      aShapeRect.Center().getY());

    // When the user clicks the empty part of the box and presses Delete:
    lcl_click(pXTextDocument, aBesideText);
    CPPUNIT_ASSERT_EQUAL(size_t(1), pWrtShell->GetDrawView()->GetMarkedObjectList().GetMarkCount());
    // The click selects the box and leaves its text alone.
    CPPUNIT_ASSERT(!pWrtShell->GetDrawView()->IsTextEdit());
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_DELETE);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_DELETE);
    Scheduler::ProcessEventsToIdle();

    // Then the box is removed:
    CPPUNIT_ASSERT_EQUAL(size_t(0), pPage->GetObjCount());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testClickInternalHyperlinkKeepsCursor)
{
    // Given a hyperlink to a bookmark on the next page:
    SwXTextDocument* pXTextDocument = createDoc("internal-hyperlink.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    // "Before the link " is 16 characters, so the 20th character is inside "go to target".
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 20, /*bBasicCall=*/false);
    Point aOnLink = pWrtShell->GetCharRect().Center();
    pWrtShell->SttEndDoc(/*bStt=*/true);
    const SwNode& rLinkNode = pWrtShell->GetCursor()->GetPoint()->GetNode();

    // When the user clicks the link without Ctrl:
    lcl_click(pXTextDocument, aOnLink);

    // Then the cursor stays in the link, so the client can show its hyperlink popup:
    SwPosition* pPoint = pWrtShell->GetCursor()->GetPoint();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 9
    // - Actual  : 10
    // i.e. the click jumped to the bookmark in the second paragraph.
    CPPUNIT_ASSERT_EQUAL(rLinkNode.GetIndex(), pPoint->GetNode().GetIndex());
    CPPUNIT_ASSERT_GREATER(sal_Int32(16), pPoint->GetContentIndex());
    CPPUNIT_ASSERT_LESS(sal_Int32(28), pPoint->GetContentIndex());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testClickTocHyperlinkJumps)
{
    // Given a table of contents on the first page, its entry linking to a heading on page two:
    SwXTextDocument* pXTextDocument = createDoc("toc-hyperlink.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->SttEndDoc(/*bStt=*/true);
    CPPUNIT_ASSERT(pWrtShell->GetCurTOX());
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 5, /*bBasicCall=*/false);
    Point aOnEntry = pWrtShell->GetCharRect().Center();
    pWrtShell->SttEndDoc(/*bStt=*/false);
    const SwNode& rHeadingNode = pWrtShell->GetCursor()->GetPoint()->GetNode();
    pWrtShell->SttEndDoc(/*bStt=*/true);

    // When the user clicks the entry without Ctrl:
    lcl_click(pXTextDocument, aOnEntry);

    // Then the cursor jumps to the heading, without a stop at the hyperlink popup:
    CPPUNIT_ASSERT_EQUAL(rHeadingNode.GetIndex(),
                         pWrtShell->GetCursor()->GetPoint()->GetNode().GetIndex());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testClickBibliographyHyperlinkKeepsCursor)
{
    // Given a bibliography on the first page, its entry linking to a bookmark on page two:
    SwXTextDocument* pXTextDocument = createDoc("bibliography-hyperlink.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->SttEndDoc(/*bStt=*/true);
    const SwTOXBase* pTOX = pWrtShell->GetCurTOX();
    CPPUNIT_ASSERT(pTOX);
    CPPUNIT_ASSERT_EQUAL(TOX_AUTHORITIES, pTOX->GetType());
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 5, /*bBasicCall=*/false);
    Point aOnEntry = pWrtShell->GetCharRect().Center();
    const SwNode& rEntryNode = pWrtShell->GetCursor()->GetPoint()->GetNode();
    pWrtShell->SttEndDoc(/*bStt=*/true);

    // When the user clicks the entry without Ctrl:
    lcl_click(pXTextDocument, aOnEntry);

    // Then the cursor stays in the entry, because only a table of contents jumps on a click:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 10
    // - Actual  : 12
    // i.e. the click jumped to the bookmark.
    CPPUNIT_ASSERT_EQUAL(rEntryNode.GetIndex(),
                         pWrtShell->GetCursor()->GetPoint()->GetNode().GetIndex());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testUpDownKeepsColumnOverSave)
{
    // Given a modified document with an empty paragraph above "green red", and the caret at
    // position 5 of "green red":
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"Hello World"_ustr);
    pWrtShell->SplitNode();
    pWrtShell->SplitNode();
    pWrtShell->Insert(u"green red"_ustr);
    pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/false, 4, /*bBasicCall=*/false);
    Scheduler::ProcessEventsToIdle();
    SwNodeOffset nLastParagraph = pWrtShell->GetCursor()->GetPoint()->GetNodeIndex();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(5), pWrtShell->GetCursor()->GetPoint()->GetContentIndex());

    // When the user presses Up, the document is saved, as a background save clears the
    // modified flag, and the user presses Down:
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_UP);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_UP);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), pWrtShell->GetCursor()->GetPoint()->GetContentIndex());
    uno::Sequence<beans::PropertyValue> aArgs(
        comphelper::InitPropertySequence({ { "Modified", uno::Any(false) } }));
    dispatchCommand(mxComponent, u".uno:Modified"_ustr, aArgs);
    CPPUNIT_ASSERT(!getSwDocShell()->IsModified());
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_DOWN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_DOWN);
    Scheduler::ProcessEventsToIdle();

    // Then the caret is back at position 5 of "green red":
    CPPUNIT_ASSERT_EQUAL(nLastParagraph, pWrtShell->GetCursor()->GetPoint()->GetNodeIndex());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(5), pWrtShell->GetCursor()->GetPoint()->GetContentIndex());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testUpDownKeepsColumnOverTilePaint)
{
    // Up and then Down through an empty paragraph returns to the column the caret left, also when
    // a tile is painted between the two keys.
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"Hello World"_ustr);
    pWrtShell->SplitNode();
    pWrtShell->SplitNode();
    pWrtShell->Insert(u"green red"_ustr);
    pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/false, 4, /*bBasicCall=*/false);
    Scheduler::ProcessEventsToIdle();
    SwNodeOffset nLastParagraph = pWrtShell->GetCursor()->GetPoint()->GetNodeIndex();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(5), pWrtShell->GetCursor()->GetPoint()->GetContentIndex());

    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_UP);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_UP);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), pWrtShell->GetCursor()->GetPoint()->GetContentIndex());

    // The tile is at a zoom of 69.44%, which the whole percent of the zoom of the view cannot
    // hold, so the paint sets the zoom of the view and sets it back.
    paintOneTile(pXTextDocument, /*bFromPrimitives=*/false, 0, 0, 11060);

    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_DOWN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_DOWN);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(nLastParagraph, pWrtShell->GetCursor()->GetPoint()->GetNodeIndex());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(5), pWrtShell->GetCursor()->GetPoint()->GetContentIndex());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testChangeBarClickInReadOnlyViewShowsDialog)
{
    // Given a document with a plain paragraph, then a paragraph that is a tracked insertion, the
    // cursor in the plain paragraph, and a read-only view that may manage the changes:
    SwXTextDocument* pXTextDocument = createDoc();
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"Plain"_ustr);
    pWrtShell->SplitNode();
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, {});
    pWrtShell->Insert(u"Inserted"_ustr);
    Scheduler::ProcessEventsToIdle();
    // The change bar is in the left margin, a quarter of a centimetre from the paragraph.
    constexpr tools::Long CHANGE_BAR_DISTANCE = 567 / 4;
    const SwRect aInsertedArea = pWrtShell->GetCurrFrame()->getFrameArea();
    const Point aChangeBar(aInsertedArea.Left() - CHANGE_BAR_DISTANCE, aInsertedArea.Center().Y());
    pWrtShell->StartOfSection();
    SwView& rView = pWrtShell->GetView();
    rView.SetKitReadOnlyView(true);
    rView.SetAllowManageRedlines(true);

    // When clicking the change bar:
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aChangeBar.getX(),
                                   aChangeBar.getY(), 1, MOUSE_LEFT, 0);
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aChangeBar.getX(),
                                   aChangeBar.getY(), 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    // Then the Manage Changes dialog opens, because a read-only view has no sidebar, and the
    // sidebar does not switch to the Manage Changes deck.
    // Without the fix in place, this test would have failed, because the click switched the
    // sidebar to the deck and left the dialog closed.
    SfxViewFrame& rViewFrame = rView.GetViewFrame();
    CPPUNIT_ASSERT(rViewFrame.GetChildWindow(FN_REDLINE_ACCEPT));
    CPPUNIT_ASSERT(
        !lcl_sidebarSwitchedToDeck(aView.m_aStateChanges, ".uno:SidebarDeck.SwManageChangesDeck"));
    rViewFrame.SetChildWindow(FN_REDLINE_ACCEPT, false);
    rView.SetKitReadOnlyView(false);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testChangeBarClickShowsManageChanges)
{
    // Given a document with a plain paragraph, then a paragraph that is a tracked insertion, the
    // cursor in the plain paragraph, and no sidebar:
    SwXTextDocument* pXTextDocument = createDoc();
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"Plain"_ustr);
    pWrtShell->SplitNode();
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, {});
    pWrtShell->Insert(u"Inserted"_ustr);
    Scheduler::ProcessEventsToIdle();
    // The change bar is in the left margin, a quarter of a centimetre from the paragraph.
    constexpr tools::Long CHANGE_BAR_DISTANCE = 567 / 4;
    const SwRect aInsertedArea = pWrtShell->GetCurrFrame()->getFrameArea();
    const Point aChangeBar(aInsertedArea.Left() - CHANGE_BAR_DISTANCE, aInsertedArea.Center().Y());
    pWrtShell->StartOfSection();

    // When clicking the change bar:
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aChangeBar.getX(),
                                   aChangeBar.getY(), 1, MOUSE_LEFT, 0);
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aChangeBar.getX(),
                                   aChangeBar.getY(), 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    // Then the tracked change is selected.
    // Without the fix in place, this test would have failed with:
    // - Expected: Inserted
    // - Actual  :
    // because the click only moved the cursor to the start of the line.
    CPPUNIT_ASSERT_EQUAL(u"Inserted"_ustr, pWrtShell->GetSelText());
    // And the sidebar opens with the Manage Changes deck, while the Manage Changes dialog stays
    // closed.
    // Without the fix in place, this test would have failed, because the click opened the dialog.
    CPPUNIT_ASSERT(
        lcl_sidebarSwitchedToDeck(aView.m_aStateChanges, ".uno:SidebarDeck.SwManageChangesDeck"));
    CPPUNIT_ASSERT(!pWrtShell->GetView().GetViewFrame().GetChildWindow(FN_REDLINE_ACCEPT));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testCompareShowsManageChangesDeck)
{
    // Given a document with a paragraph of its own, and no sidebar:
    createDoc();
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"Hello"_ustr);
    Scheduler::ProcessEventsToIdle();

    // When comparing it with a document of different text:
    cpo::uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"URL"_ustr, createFileURL(u"dummy.fodt")),
    };
    dispatchCommand(mxComponent, u".uno:CompareDocuments"_ustr, aArgs);
    Scheduler::ProcessEventsToIdle();

    // Then the differences are tracked changes, and the sidebar opens and lists them in the Manage
    // Changes deck, while the Manage Changes dialog stays closed.
    // Without the fix in place, this test would have failed, because the compare opened the
    // dialog.
    CPPUNIT_ASSERT(pWrtShell->GetRedlineCount() > 0);
    CPPUNIT_ASSERT(
        lcl_sidebarSwitchedToDeck(aView.m_aStateChanges, ".uno:SidebarDeck.SwManageChangesDeck"));
    CPPUNIT_ASSERT(!pWrtShell->GetView().GetViewFrame().GetChildWindow(FN_REDLINE_ACCEPT));
}

namespace
{
/// The images that getCommandValues(".uno:AnimatedImages") lists.
boost::property_tree::ptree getAnimatedImages(SwXTextDocument& rTextDocument)
{
    tools::JsonWriter aWriter;
    rTextDocument.getCommandValues(aWriter, KitParsedCommand::parse(".uno:AnimatedImages"));
    std::stringstream aStream(aWriter.finishAndGetAsOString().getStr());
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    return aTree.get_child("commandValues.images");
}
}

// A selected animated GIF is listed with the file holding its bytes and the area it is drawn in,
// and an image that is not selected is not listed.
CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testAnimatedImagesOfSelection)
{
    SwXTextDocument* pXTextDocument = createDoc("animated-gif.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();

    // The command reaches the document from a client.
    CPPUNIT_ASSERT(pXTextDocument->supportsCommand(KitParsedCommand::parse(".uno:AnimatedImages")));
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0), getAnimatedImages(*pXTextDocument).size());

    SdrPage* pPage = pWrtShell->GetDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    SdrObject* pObject = pPage->GetObj(0);
    pWrtShell->SelectObj(Point(), 0, pObject);

    boost::property_tree::ptree aImages = getAnimatedImages(*pXTextDocument);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), aImages.size());
    const boost::property_tree::ptree& rImage = aImages.begin()->second;
    // The id is the one the graphic selection reports for the image.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int64>(pObject->GetUniqueID()),
                         rImage.get<sal_Int64>("id"));
    CPPUNIT_ASSERT(rImage.get<std::string>("url").ends_with(".gif"));
    CPPUNIT_ASSERT_EQUAL(std::string("image/gif"), rImage.get<std::string>("mimeType"));
    // The frame is 6cm wide and high.
    CPPUNIT_ASSERT_EQUAL(sal_Int64(3402), rImage.get<sal_Int64>("width"));
    CPPUNIT_ASSERT_EQUAL(sal_Int64(3402), rImage.get<sal_Int64>("height"));

    // The same image keeps its file.
    boost::property_tree::ptree aImagesAgain = getAnimatedImages(*pXTextDocument);
    CPPUNIT_ASSERT_EQUAL(rImage.get<std::string>("url"),
                         aImagesAgain.begin()->second.get<std::string>("url"));

    pWrtShell->UnSelectFrame();
    pWrtShell->LeaveSelFrameMode();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0), getAnimatedImages(*pXTextDocument).size());
}

// An animated image keeps its file when its anchor changes.
CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testAnimatedImageFileAfterAnchorChange)
{
    SwXTextDocument* pXTextDocument = createDoc("animated-gif.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SdrPage* pPage = pWrtShell->GetDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    pWrtShell->SelectObj(Point(), 0, pPage->GetObj(0));
    const boost::property_tree::ptree aFirst = getAnimatedImages(*pXTextDocument).begin()->second;
    const std::string aUrl = aFirst.get<std::string>("url");
    const sal_Int64 nMediaId = aFirst.get<sal_Int64>("mediaId");

    for (const OUString& rCommand : { u".uno:SetAnchorToPage"_ustr, u".uno:SetAnchorToPara"_ustr })
    {
        dispatchCommand(mxComponent, rCommand, {});
        pWrtShell->SelectObj(Point(), 0, pPage->GetObj(0));
        boost::property_tree::ptree aImages = getAnimatedImages(*pXTextDocument);
        CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), aImages.size());
        // The image is listed under the id of its new selection, with the file it had before.
        CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int64>(pPage->GetObj(0)->GetUniqueID()),
                             aImages.begin()->second.get<sal_Int64>("id"));
        CPPUNIT_ASSERT_EQUAL(aUrl, aImages.begin()->second.get<std::string>("url"));
        CPPUNIT_ASSERT_EQUAL(nMediaId, aImages.begin()->second.get<sal_Int64>("mediaId"));
    }
}

// A mirrored animated image is listed with its mirroring.
CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testAnimatedImageMirroring)
{
    SwXTextDocument* pXTextDocument = createDoc("animated-gif.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SdrPage* pPage = pWrtShell->GetDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    pWrtShell->SelectObj(Point(), 0, pPage->GetObj(0));
    CPPUNIT_ASSERT(!getAnimatedImages(*pXTextDocument).begin()->second.count("mirror"));

    uno::Reference<text::XTextGraphicObjectsSupplier> xSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xGraphic(
        xSupplier->getGraphicObjects()->getByName(u"AnimatedGif"_ustr), uno::UNO_QUERY);
    xGraphic->setPropertyValue(u"HoriMirroredOnEvenPages"_ustr, uno::Any(true));
    xGraphic->setPropertyValue(u"HoriMirroredOnOddPages"_ustr, uno::Any(true));
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT_EQUAL(static_cast<int>(BmpMirrorFlags::Horizontal),
                         getAnimatedImages(*pXTextDocument).begin()->second.get<int>("mirror"));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testSaveRaisesParagraphClassification)
{
    // Given a General Business document with a Confidential paragraph:
    createDoc("paragraph-classification.odt");

    // When saving it:
    save(TestFilter::ODT);

    // Then the save completes and the saved document is Confidential:
    xmlDocUniquePtr pXmlDoc = parseExport(u"meta.xml"_ustr);
    assertXPathContent(pXmlDoc,
                       "/office:document-meta/office:meta/meta:user-defined[@meta:name='"
                       "urn:bails:IntellectualProperty:BusinessAuthorizationCategory:Name']",
                       u"Confidential");
}

namespace
{
/// The id of the first widget in a dialog tree with the given type and an id that starts with the
/// given prefix, or an empty string. A dialog adds a number to the id of a widget when another of
/// its widgets already has that id.
OUString findWidgetId(const boost::property_tree::ptree& rWidget, std::string_view aType,
                      std::string_view aIdPrefix)
{
    const std::string aId = rWidget.get<std::string>("id", "");
    if (rWidget.get<std::string>("type", "") == aType && o3tl::starts_with(aId, aIdPrefix))
        return OUString::fromUtf8(aId);
    if (const auto oChildren = rWidget.get_child_optional("children"))
    {
        for (const auto& rChild : *oChildren)
        {
            OUString aFound = findWidgetId(rChild.second, aType, aIdPrefix);
            if (!aFound.isEmpty())
                return aFound;
        }
    }
    return OUString();
}
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testInsertFrameMovesSelectedWholeParagraph)
{
    // Given a document with two paragraphs, where the whole first paragraph is selected:
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"first"_ustr);
    pWrtShell->SplitNode();
    pWrtShell->Insert(u"second"_ustr);
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_MOD1 | KEY_HOME);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_MOD1 | KEY_HOME);
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_SHIFT | KEY_DOWN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_SHIFT | KEY_DOWN);
    Scheduler::ProcessEventsToIdle();

    // When a frame anchored to a character is inserted around the selection:
    uno::Sequence<beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { "AnchorType",
          uno::Any(static_cast<sal_uInt16>(text::TextContentAnchorType_AT_CHARACTER)) },
    }));
    dispatchCommand(mxComponent, u".uno:InsertFrame"_ustr, aArgs);

    // Then the first paragraph moves into the frame and the second one stays in the body text:
    uno::Reference<container::XIndexAccess> xFrames(
        mxComponent.queryThrow<text::XTextFramesSupplier>()->getTextFrames(), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1), xFrames->getCount());
    uno::Reference<text::XTextFrame> xFrame(xFrames->getByIndex(0), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT(xFrame->getText()->getString().startsWith("first"));
    CPPUNIT_ASSERT_EQUAL(u"second|"_ustr, lcl_documentText(mxComponent));
    // And the frame stays anchored to a character:
    uno::Reference<beans::XPropertySet> xFrameProperties(xFrame, uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(
        text::TextContentAnchorType_AT_CHARACTER,
        xFrameProperties->getPropertyValue(u"AnchorType"_ustr).get<text::TextContentAnchorType>());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testHyperlinkDocumentTabTargetsCurrentDocument)
{
    // Given a document with a bookmark and a link to a web page, with the link selected.
    // Nothing listens on port 9, so a load of the page fails at once.
    createDoc();
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"Link"_ustr);
    pWrtShell->SplitNode();
    pWrtShell->SetBookmark(vcl::KeyCode(), SwMarkName(u"Mark"_ustr));
    pWrtShell->StartOfSection(/*bSelect=*/false);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/true, 4, /*bBasicCall=*/false);
    pWrtShell->SetAttrItem(SwFormatINetFormat(u"https://127.0.0.1:9/page.html"_ustr, OUString()));
    Scheduler::ProcessEventsToIdle();

    // When the hyperlink dialog is opened and its Document tab is chosen:
    dispatchCommand(mxComponent, u".uno:HyperlinkDialog"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    OUString sDialogId;
    for (vcl::Window* pWindow = Application::GetFirstTopLevelWindow(); pWindow;
         pWindow = Application::GetNextTopLevelWindow(pWindow))
    {
        vcl::Window* pDialog = pWindow->GetWindow(GetWindowType::Client);
        if (pDialog && pDialog->IsDialog())
            sDialogId = OUString::number(static_cast<sal_uInt64>(pDialog->GetKitWindowId()));
    }
    CPPUNIT_ASSERT(!sDialogId.isEmpty());
    // The tabs are Internet, Mail and Document.
    StringMap aSelectTab{ { u"type"_ustr, u"tabcontrol"_ustr },
                          { u"cmd"_ustr, u"selecttab"_ustr },
                          { u"data"_ustr, u"2"_ustr } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sDialogId, u"tabcontrol"_ustr, aSelectTab));
    Scheduler::ProcessEventsToIdle();
    // The Internet tab has a widget with the id "target" too, so the entry of the Document tab
    // has a number added to its id.
    OUString sTargetId;
    for (const OString& rDialog : aView.m_aJSDialogs)
    {
        boost::property_tree::ptree aTree;
        std::stringstream aStream((std::string(rDialog)));
        boost::property_tree::read_json(aStream, aTree);
        sTargetId = findWidgetId(aTree, "edit", "target");
        if (!sTargetId.isEmpty())
            break;
    }
    CPPUNIT_ASSERT(!sTargetId.isEmpty());

    // Then the Target in Document button lists the bookmark of the current document:
    aView.m_aJSDialogs.clear();
    StringMap aClickBrowse{ { u"type"_ustr, u"pushbutton"_ustr },
                            { u"cmd"_ustr, u"click"_ustr },
                            { u"data"_ustr, u"undefined"_ustr } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sDialogId, u"browse"_ustr, aClickBrowse));
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(std::any_of(aView.m_aJSDialogs.begin(), aView.m_aJSDialogs.end(),
                               [](const OString& rDialog) {
                                   return rDialog.indexOf("\"TreeListBox\"") >= 0
                                          && rDialog.indexOf("\"Mark\"") >= 0;
                               }));

    // And when the bookmark is typed as the target and the dialog is accepted, the link points
    // to the bookmark in the current document:
    StringMap aTypeTarget{ { u"type"_ustr, u"edit"_ustr },
                           { u"cmd"_ustr, u"change"_ustr },
                           { u"data"_ustr, u"Mark"_ustr } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sDialogId, sTargetId, aTypeTarget));
    Scheduler::ProcessEventsToIdle();
    StringMap aClickOk{ { u"type"_ustr, u"responsebutton"_ustr },
                        { u"cmd"_ustr, u"click"_ustr },
                        { u"data"_ustr, OUString::number(RET_OK) } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sDialogId, u"ok"_ustr, aClickOk));
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(u"#Mark"_ustr,
                         getProperty<OUString>(getRun(getParagraph(1), 1), u"HyperLinkURL"_ustr));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testInsertSectionDialogMakesNoLink) {
    // Given a document and the Insert Section dialog, whose link widgets COKit hides (with Asian
    // and complex text layout off, so that the numbering types that the dialog lists need no font
    // that the test lacks):
    createDoc();
    SwTestViewCallback view;
    std::shared_ptr<comphelper::ConfigurationChanges> changes(
        comphelper::ConfigurationChanges::create());
    officecfg::Office::Common::I18N::CJK::CJKFont::set(false, changes);
    officecfg::Office::Common::I18N::CTL::CTLFont::set(false, changes);
    changes->commit();
    comphelper::ScopeGuard scriptsGuard([] {
        std::shared_ptr<comphelper::ConfigurationChanges> restore(
            comphelper::ConfigurationChanges::create());
        officecfg::Office::Common::I18N::CJK::CJKFont::set(true, restore);
        officecfg::Office::Common::I18N::CTL::CTLFont::set(true, restore);
        restore->commit();
    });
    dispatchCommand(mxComponent, u".uno:InsertSection"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    OUString dialogId;
    for (vcl::Window * window = Application::GetFirstTopLevelWindow(); window;
         window = Application::GetNextTopLevelWindow(window))
    {
        vcl::Window * dialog = window->GetWindow(GetWindowType::Client);
        if (dialog && dialog->IsDialog()) {
            dialogId = OUString::number(static_cast<sal_uInt64>(dialog->GetKitWindowId()));
        }
    }
    CPPUNIT_ASSERT(!dialogId.isEmpty());

    // When the hidden link checkbox is ticked, a file is named, and the dialog is confirmed:
    StringMap tick{ { u"type"_ustr, u"checkbox"_ustr },
                    { u"cmd"_ustr, u"change"_ustr },
                    { u"data"_ustr, u"true"_ustr } };
    jsdialog::ExecuteAction(dialogId, u"link"_ustr, tick);
    StringMap file{ { u"type"_ustr, u"edit"_ustr },
                    { u"cmd"_ustr, u"change"_ustr },
                    { u"data"_ustr, createFileURL(u"master-chapter.odt") } };
    jsdialog::ExecuteAction(dialogId, u"filename"_ustr, file);
    StringMap click{ { u"type"_ustr, u"responsebutton"_ustr },
                     { u"cmd"_ustr, u"click"_ustr },
                     { u"data"_ustr, OUString::number(RET_OK) } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(dialogId, u"ok"_ustr, click));
    Scheduler::ProcessEventsToIdle();

    // Then the inserted section links to no file:
    uno::Reference<text::XTextSectionsSupplier> supplier(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<container::XIndexAccess> sections(
        supplier->getTextSections(), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), sections->getCount());
    uno::Reference<beans::XPropertySet> section(sections->getByIndex(0), uno::UNO_QUERY_THROW);
    text::SectionFileLink link;
    section->getPropertyValue(u"FileLink"_ustr) >>= link;
    CPPUNIT_ASSERT_EQUAL(OUString(), link.FileURL);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testEditSectionsDialogKeepsNoLink) {
    // Given a document with a section, and the Edit Sections dialog, whose link widgets COKit
    // hides:
    createDoc();
    SwTestViewCallback view;
    SwSectionData data(SectionType::Content, UIName(u"Section"_ustr));
    getSwDocShell()->GetWrtShell()->InsertSection(data);
    dispatchCommand(mxComponent, u".uno:EditRegion"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    OUString dialogId;
    for (vcl::Window * window = Application::GetFirstTopLevelWindow(); window;
         window = Application::GetNextTopLevelWindow(window))
    {
        vcl::Window * dialog = window->GetWindow(GetWindowType::Client);
        if (dialog && dialog->IsDialog()) {
            dialogId = OUString::number(static_cast<sal_uInt64>(dialog->GetKitWindowId()));
        }
    }
    CPPUNIT_ASSERT(!dialogId.isEmpty());

    // When the hidden link checkbox is ticked, a file is named, and the dialog is confirmed:
    StringMap tick{ { u"type"_ustr, u"checkbox"_ustr },
                    { u"cmd"_ustr, u"change"_ustr },
                    { u"data"_ustr, u"true"_ustr } };
    jsdialog::ExecuteAction(dialogId, u"link"_ustr, tick);
    StringMap file{ { u"type"_ustr, u"edit"_ustr },
                    { u"cmd"_ustr, u"change"_ustr },
                    { u"data"_ustr, createFileURL(u"master-chapter.odt") } };
    jsdialog::ExecuteAction(dialogId, u"filename"_ustr, file);
    StringMap click{ { u"type"_ustr, u"responsebutton"_ustr },
                     { u"cmd"_ustr, u"click"_ustr },
                     { u"data"_ustr, OUString::number(RET_OK) } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(dialogId, u"ok"_ustr, click));
    Scheduler::ProcessEventsToIdle();

    // Then the section still links to no file:
    uno::Reference<text::XTextSectionsSupplier> supplier(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> section(
        supplier->getTextSections()->getByName(u"Section"_ustr), uno::UNO_QUERY_THROW);
    text::SectionFileLink link;
    section->getPropertyValue(u"FileLink"_ustr) >>= link;
    CPPUNIT_ASSERT_EQUAL(OUString(), link.FileURL);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testSectionLinkWaitsForLinkUpdates) {
    // Given a document whose links are not allowed to be updated (as after loading it):
    createDoc();
    getSwDocShell()->getEmbeddedObjectContainer().setUserAllowsLinkUpdate(false);

    // When a section that links to a file is inserted with no dialog in which the user picks it:
    SwSectionData data(SectionType::FileLink, UIName(u"Section"_ustr));
    data.SetLinkFileName(createFileURL(u"master-chapter.odt"));
    getSwDocShell()->GetWrtShell()->InsertSection(data);

    // Then the section does not show the file:
    uno::Reference<text::XTextSectionsSupplier> supplier(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<text::XTextContent> section(
        supplier->getTextSections()->getByName(u"Section"_ustr), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(OUString(), section->getAnchor()->getString());

    // And when the user allows the links to be updated, then it shows the file:
    getSwDocShell()->AllowLinkUpdate();
    CPPUNIT_ASSERT_EQUAL(u"Text of the chapter file"_ustr, section->getAnchor()->getString());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testChosenLinkFileWaitsWithItsOwnLinks) {
    // Given a document whose links are not allowed to be updated (as after loading it):
    createDoc();
    getSwDocShell()->getEmbeddedObjectContainer().setUserAllowsLinkUpdate(false);

    // When the user chooses a file that holds a linked image for a section to link to:
    SwSectionData data(SectionType::FileLink, UIName(u"Section"_ustr));
    data.SetLinkFileName(createFileURL(u"chapter-linked-image.fodt"));
    {
        ChosenLinkFiles const chosen(*getSwDocShell()->GetWrtShell());
        getSwDocShell()->GetWrtShell()->InsertSection(data);
    }

    // Then the section shows the file:
    uno::Reference<text::XTextSectionsSupplier> sections(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<text::XTextContent> section(
        sections->getTextSections()->getByName(u"Section"_ustr), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"Text of the chapter file"_ustr, section->getAnchor()->getString());

    // And it does not show the image:
    uno::Reference<text::XTextGraphicObjectsSupplier> supplier(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<container::XIndexAccess> images(
        supplier->getGraphicObjects(), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> image(images->getByIndex(0), uno::UNO_QUERY_THROW);
    uno::Reference<graphic::XGraphic> graphic(
        image->getPropertyValue(u"Graphic"_ustr), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(GraphicType::Default, Graphic(graphic).GetType());

    // And the infobar offers to allow the links to be updated:
    CPPUNIT_ASSERT(SfxViewFrame::GetFirst(getSwDocShell())->HasInfoBarWithID(u"enablecontent"));

    // And when the user allows that, then the section shows the image (in a frame that the update
    // of the section made anew):
    getSwDocShell()->AllowLinkUpdate();
    image.set(images->getByIndex(0), uno::UNO_QUERY_THROW);
    graphic.set(image->getPropertyValue(u"Graphic"_ustr), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(GraphicType::Bitmap, Graphic(graphic).GetType());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testChosenProtectedLinkFileWaitsWithItsSectionLinks) {
    // Given a document whose links are not allowed to be updated (as after loading it):
    createDoc();
    getSwDocShell()->getEmbeddedObjectContainer().setUserAllowsLinkUpdate(false);

    // When the user chooses a file that holds a linked section for a protected section to link to
    // (as the Navigator of a master document makes):
    SwSectionData data(SectionType::FileLink, UIName(u"Section"_ustr));
    data.SetLinkFileName(createFileURL(u"chapter-linked-section.fodt"));
    data.SetProtectFlag(true);
    {
        ChosenLinkFiles const chosen(*getSwDocShell()->GetWrtShell());
        getSwDocShell()->GetWrtShell()->InsertSection(data);
    }

    // Then the section shows the file, but not the file that its own section links to:
    uno::Reference<text::XTextSectionsSupplier> sections(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<text::XTextContent> section(
        sections->getTextSections()->getByName(u"Section"_ustr), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT(
        section->getAnchor()->getString().indexOf(u"Text of the outer chapter file") != -1);
    CPPUNIT_ASSERT_EQUAL(
        sal_Int32(-1), section->getAnchor()->getString().indexOf(u"Text of the chapter file"));

    // And the infobar offers to allow the links to be updated:
    CPPUNIT_ASSERT(SfxViewFrame::GetFirst(getSwDocShell())->HasInfoBarWithID(u"enablecontent"));

    // And when the user allows that, then the section also shows the file that its own section
    // links to:
    getSwDocShell()->AllowLinkUpdate();
    CPPUNIT_ASSERT(section->getAnchor()->getString().indexOf(u"Text of the chapter file") != -1);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testSectionLinkToOwnRegionNeedsNoLinkUpdates) {
    // Given a document with a section, whose links are not allowed to be updated (as after loading
    // it):
    createDoc("own-section.fodt");
    getSwDocShell()->getEmbeddedObjectContainer().setUserAllowsLinkUpdate(false);

    // When a section that links to that section of the same document (naming no file) is inserted:
    SwWrtShell * const shell = getSwDocShell()->GetWrtShell();
    shell->SttEndDoc(/*bStt=*/false);
    SwSectionData data(SectionType::FileLink, UIName(u"Section"_ustr));
    data.SetLinkFileName(
        OUStringChar(sfx2::cTokenSeparator) + OUStringChar(sfx2::cTokenSeparator)
        + u"Source|region"_ustr);
    shell->InsertSection(data);

    // Then the section shows that section:
    uno::Reference<text::XTextSectionsSupplier> sections(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<text::XTextContent> section(
        sections->getTextSections()->getByName(u"Section"_ustr), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"Text of the own section"_ustr, section->getAnchor()->getString());

    // And the infobar does not offer to allow the links to be updated:
    CPPUNIT_ASSERT(!SfxViewFrame::GetFirst(getSwDocShell())->HasInfoBarWithID(u"enablecontent"));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDdeSectionLinkWaitsForLinkUpdates) {
    // Given a document whose links are not allowed to be updated (as after loading it):
    createDoc();
    getSwDocShell()->getEmbeddedObjectContainer().setUserAllowsLinkUpdate(false);

    // When a section with a DDE link to a file of this application is inserted:
    OUString const url = createFileURL(u"master-chapter.odt");
    SwSectionData data(SectionType::DdeLink, UIName(u"Section"_ustr));
    data.SetLinkFileName(
        Application::GetAppName() + OUStringChar(sfx2::cTokenSeparator) + url
        + OUStringChar(sfx2::cTokenSeparator) + u"Item"_ustr);
    getSwDocShell()->GetWrtShell()->InsertSection(data);

    // Then that file is not loaded:
    int loaded = 0;
    for (SfxObjectShell * shell = SfxObjectShell::GetFirst(nullptr, false); shell != nullptr;
         shell = SfxObjectShell::GetNext(*shell, nullptr, false))
    {
        if (shell->GetMedium() != nullptr && shell->GetMedium()->GetName() == url) {
            ++loaded;
        }
    }
    CPPUNIT_ASSERT_EQUAL(0, loaded);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDdeFieldToOpenDocumentWaitsForLinkUpdates) {
    // Given a document whose links are not allowed to be updated (as after loading it), and another
    // document that is open in the same process:
    createDoc();
    getSwDocShell()->getEmbeddedObjectContainer().setUserAllowsLinkUpdate(false);
    OUString const url = createFileURL(u"dde-source.fodt");
    uno::Reference<lang::XComponent> const source = loadFromDesktop(url);
    comphelper::ScopeGuard guard([source] { source->dispose(); });

    // When a DDE field that links to a section of the other document is inserted:
    uno::Reference<lang::XMultiServiceFactory> const factory(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> const master(
        factory->createInstance(u"com.sun.star.text.FieldMaster.DDE"_ustr), uno::UNO_QUERY_THROW);
    master->setPropertyValue(u"Name"_ustr, uno::Any(u"Link"_ustr));
    master->setPropertyValue(u"DDECommandType"_ustr, uno::Any(Application::GetAppName()));
    master->setPropertyValue(u"DDECommandFile"_ustr, uno::Any(url));
    master->setPropertyValue(u"DDECommandElement"_ustr, uno::Any(u"Item"_ustr));
    uno::Reference<text::XDependentTextField> const field(
        factory->createInstance(u"com.sun.star.text.TextField.DDE"_ustr), uno::UNO_QUERY_THROW);
    field->attachTextFieldMaster(master);
    uno::Reference<text::XTextDocument> const document(mxComponent, uno::UNO_QUERY_THROW);
    document->getText()->insertTextContent(document->getText()->getEnd(), field, false);

    // Then the text of the other document is not copied in:
    CPPUNIT_ASSERT_EQUAL(sal_Int32(-1),
                         document->getText()->getString().indexOf("Text of the DDE source"));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testSilentPrintOfMasterDocWaitsForLinkUpdates) {
    // Given a master document whose links are not allowed to be updated (as after loading it):
    createSwGlobalDoc("master-cached-sections.odm");
    getSwDocShell()->getEmbeddedObjectContainer().setUserAllowsLinkUpdate(false);

    // When it is printed silently:
    dispatchCommand(
        mxComponent, u".uno:Print"_ustr,
        comphelper::InitPropertySequence({ { u"Silent"_ustr, uno::Any(true) } }));

    // Then its linked section still shows the text cached in the document, not its file:
    uno::Reference<text::XTextSectionsSupplier> sections(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<text::XTextContent> section(
        sections->getTextSections()->getByName(u"Present"_ustr), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(
        u"Cached text of the present chapter"_ustr, section->getAnchor()->getString());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testRemoteDocumentUpdatesNoLinks) {
    // Given a master document loaded as a document from a remote server:
    loadWithParams(
        createFileURL(u"master-cached-sections.odm"),
        comphelper::InitPropertySequence({ { u"RemoteDocument"_ustr, uno::Any(true) } }));

    // Then it offers no link update:
    CPPUNIT_ASSERT(!SfxViewFrame::GetFirst(getSwDocShell())->HasInfoBarWithID(u"enablecontent"));

    // And when the links are allowed to be updated, and all of them are updated, then its linked
    // section still shows the text cached in the document, not its file:
    getSwDocShell()->AllowLinkUpdate();
    dispatchCommand(mxComponent, u".uno:UpdateAll"_ustr, {});
    uno::Reference<text::XTextSectionsSupplier> const sections(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<text::XTextContent> const section(
        sections->getTextSections()->getByName(u"Present"_ustr), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(
        u"Cached text of the present chapter"_ustr, section->getAnchor()->getString());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testGotoComment)
{
    createDoc("dummy.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"Before after"_ustr);
    pWrtShell->SplitNode();
    pWrtShell->Insert(u"Next"_ustr);
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 7, /*bBasicCall=*/false);
    comphelper::dispatchCommand(u".uno:InsertAnnotation"_ustr,
                                comphelper::InitPropertySequence({
                                    { u"Text"_ustr, cpo::uno::Any(u"a comment"_ustr) },
                                }));
    Scheduler::ProcessEventsToIdle();
    SwPostItMgr* pPostItMgr = getSwDocShell()->GetView()->GetPostItMgr();
    CPPUNIT_ASSERT_EQUAL(size_t(1), pPostItMgr->GetPostItFields().size());
    const SwFormatField& rField = pPostItMgr->GetPostItFields()[0]->GetFormatField();
    const sal_uInt32 nPostItId
        = static_cast<const SwPostItField*>(rField.GetField())->GetPostItId();
    const SwTextField* pAnchor = rField.GetTextField();
    pPostItMgr->SetActiveSidebarWin(nullptr);
    pWrtShell->SttEndDoc(/*bStt=*/false);
    CPPUNIT_ASSERT(pAnchor->GetTextNode().GetIndex()
                   != pWrtShell->GetCursor()->GetPoint()->GetNodeIndex());
    pPostItMgr->SetActiveSidebarWin(pPostItMgr->GetPostItFields()[0]->mpPostIt);
    CPPUNIT_ASSERT(pPostItMgr->HasActiveSidebarWin());

    comphelper::dispatchCommand(u".uno:GotoComment"_ustr,
                                comphelper::InitPropertySequence({
                                    { u"Id"_ustr, cpo::uno::Any(OUString::number(nPostItId)) },
                                }));
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT(!pPostItMgr->HasActiveSidebarWin());
    CPPUNIT_ASSERT_EQUAL(pAnchor->GetTextNode().GetIndex(),
                         pWrtShell->GetCursor()->GetPoint()->GetNodeIndex());
    CPPUNIT_ASSERT_EQUAL(pAnchor->GetStart(),
                         pWrtShell->GetCursor()->GetPoint()->GetContentIndex());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testContextMenuKeyBesideImageKeepsCaret)
{
    // Given a sentence with an as-char image followed by a comma, which the sentence checker
    // flags as a space before the comma:
    SvtLinguConfig aLinguConfig;
    const bool bOldAutoGrammar = aLinguConfig.GetProperty(UPN_IS_GRAMMAR_AUTO).get<bool>();
    aLinguConfig.SetProperty(UPN_IS_GRAMMAR_AUTO, uno::Any(true));
    comphelper::ScopeGuard aGuard([&aLinguConfig, bOldAutoGrammar] {
        aLinguConfig.SetProperty(UPN_IS_GRAMMAR_AUTO, uno::Any(bOldAutoGrammar));
    });
    SwXTextDocument* pXTextDocument = createDoc("context-menu-key-image-comma.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SwViewOption aViewOptions(*pWrtShell->GetViewOptions());
    aViewOptions.SetOnlineSpell(true);
    pWrtShell->ApplyViewOptions(aViewOptions);
    SwTextNode* pTextNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    SwTextNode* pPlainNode = pTextNode->GetNodes()[pTextNode->GetIndex() + 1]->GetTextNode();
    // the checker runs in its own thread, and stores its result under the SolarMutex
    auto hasGrammarErrors = [pTextNode, pPlainNode] {
        return pTextNode->GetGrammarCheck() && pTextNode->GetGrammarCheck()->Count()
               && pPlainNode->GetGrammarCheck() && pPlainNode->GetGrammarCheck()->Count();
    };
    for (int i = 0; i < 100 && !hasGrammarErrors(); ++i)
    {
        Scheduler::ProcessEventsToIdle();
        SolarMutexReleaser aReleaser;
        osl::Thread::wait(std::chrono::milliseconds(50));
    }
    CPPUNIT_ASSERT(hasGrammarErrors());

    // When the user presses the Menu key with the caret right after the image:
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 15, /*bBasicCall=*/false);
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_CONTEXTMENU);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_CONTEXTMENU);
    Scheduler::ProcessEventsToIdle();

    // Then the caret is where it was, with nothing selected:
    CPPUNIT_ASSERT(!pWrtShell->HasSelection());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(15), pWrtShell->GetCursor()->GetPoint()->GetContentIndex());

    // And beside " ," in plain text, the error stays selected for the suggestion to replace:
    pWrtShell->SttEndDoc(/*bStt=*/false);
    pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/false, 9, /*bBasicCall=*/false);
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_CONTEXTMENU);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_CONTEXTMENU);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(u" ,"_ustr, pWrtShell->GetSelText());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testChangeBarClickInTableCell)
{
    // Given a document with a table of one row and two columns, where the second cell has a
    // tracked insertion, and the cursor at the start of the document:
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->InsertTable(SwInsertTableOptions(SwInsertTableFlags::DefaultBorder, 0), /*nRows=*/1,
                           /*nCols=*/2);
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->GoNextCell();
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, {});
    pWrtShell->Insert(u"Inserted"_ustr);
    Scheduler::ProcessEventsToIdle();
    // The change bar of a cell is a quarter of a centimetre left of the whole table.
    constexpr tools::Long CHANGE_BAR_DISTANCE = 567 / 4;
    const SwFrame* pCellText = pWrtShell->GetCurrFrame();
    const SwRect aTableArea = pCellText->FindTabFrame()->getFrameArea();
    const Point aChangeBar(aTableArea.Left() - CHANGE_BAR_DISTANCE,
                           pCellText->getFrameArea().Center().Y());
    pWrtShell->SttEndDoc(/*bStt=*/true);

    // When clicking the change bar:
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aChangeBar.getX(),
                                   aChangeBar.getY(), 1, MOUSE_LEFT, 0);
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aChangeBar.getX(),
                                   aChangeBar.getY(), 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    // Then the tracked change in the second cell is selected.
    // Without the fix in place, this test would have failed with:
    // - Expected: Inserted
    // - Actual  :
    // because a click beside a table did not find the change, and only moved the cursor.
    CPPUNIT_ASSERT_EQUAL(u"Inserted"_ustr, pWrtShell->GetSelText());
    SfxViewFrame& rViewFrame = pWrtShell->GetView().GetViewFrame();
    rViewFrame.SetChildWindow(FN_REDLINE_ACCEPT, false);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testPasteSpecialAfterShellChange)
{
    // Given a table, followed by a paragraph with copied text, and the cursor at the end of the
    // paragraph:
    SwXTextDocument* pXTextDocument = createDoc();
    SwTestViewCallback aViewCallback;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SwView& rView = pWrtShell->GetView();
    pWrtShell->InsertTable(SwInsertTableOptions(SwInsertTableFlags::DefaultBorder, 0), /*nRows=*/1,
                           /*nCols=*/1);
    CPPUNIT_ASSERT(!pWrtShell->IsCursorInTable());
    pWrtShell->Insert(u"Hello"_ustr);
    pWrtShell->SttPara(/*bSelect=*/false);
    pWrtShell->EndPara(/*bSelect=*/true);
    Scheduler::ProcessEventsToIdle();
    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});
    pWrtShell->EndPara(/*bSelect=*/false);
    rView.SelectShell();
    Scheduler::ProcessEventsToIdle();

    // When Paste Special is opened,
    dispatchCommand(mxComponent, u".uno:PasteSpecial"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    OUString aDialogId;
    for (vcl::Window* pWindow = Application::GetFirstTopLevelWindow(); pWindow;
         pWindow = Application::GetNextTopLevelWindow(pWindow))
    {
        vcl::Window* pDialog = pWindow->GetWindow(GetWindowType::Client);
        if (pDialog && pDialog->IsDialog())
            aDialogId = OUString::number(static_cast<sal_uInt64>(pDialog->GetKitWindowId()));
    }
    CPPUNIT_ASSERT(!aDialogId.isEmpty());

    // a click into the table replaces the shells of the view before the dialog is confirmed,
    pWrtShell->Up(/*bSelect=*/false);
    const SwRect aCell = pWrtShell->GetCurrFrame()->getFrameArea();
    pWrtShell->Down(/*bSelect=*/false);
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aCell.Center().getX(),
                                   aCell.Center().getY(), 1, MOUSE_LEFT, 0);
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aCell.Center().getX(),
                                   aCell.Center().getY(), 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pWrtShell->IsCursorInTable());
    CPPUNIT_ASSERT_EQUAL(std::string_view("SwTableShell"),
                         std::string_view(rView.GetCurShell()->GetInterface()->GetClassName()));
    StringMap aClick{ { u"type"_ustr, u"responsebutton"_ustr },
                      { u"cmd"_ustr, u"click"_ustr },
                      { u"data"_ustr, OUString::number(RET_OK) } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(aDialogId, u"ok"_ustr, aClick));
    Scheduler::ProcessEventsToIdle();

    // Then the text is pasted into the table.
    // Without the fix in place, the dialog's callback used the deleted shell to find the view:
    // a heap-use-after-free, which crashed the kit, and which valgrind or ASan report here.
    pWrtShell->SttPara(/*bSelect=*/false);
    pWrtShell->EndPara(/*bSelect=*/true);
    CPPUNIT_ASSERT_EQUAL(u"Hello"_ustr, pWrtShell->GetSelText());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testCharDialogOfShapeTextAfterEditEnds)
{
    // Given a document with a drawing shape, its text being edited:
    createDoc("shape.fodt");
    SwTestViewCallback aViewCallback;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SwView& rView = pWrtShell->GetView();
    SdrPage* pPage = pWrtShell->GetDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    SdrView* pSdrView = pWrtShell->GetDrawView();
    pSdrView->MarkObj(pPage->GetObj(0), pSdrView->GetSdrPageView());
    rView.BeginTextEdit(pPage->GetObj(0), pSdrView->GetSdrPageView(), pWrtShell->GetWin());
    rView.SelectShell();
    CPPUNIT_ASSERT(pSdrView->IsTextEdit());
    CPPUNIT_ASSERT_EQUAL(std::string_view("SwDrawTextShell"),
                         std::string_view(rView.GetCurShell()->GetInterface()->GetClassName()));

    // When the Character dialog is opened, and Shadow is ticked in it,
    rView.GetViewFrame().GetDispatcher()->Execute(SID_CHAR_DLG_EFFECT, SfxCallMode::SYNCHRON);
    OUString aDialogId;
    for (vcl::Window* pWindow = Application::GetFirstTopLevelWindow(); pWindow;
         pWindow = Application::GetNextTopLevelWindow(pWindow))
    {
        vcl::Window* pDialog = pWindow->GetWindow(GetWindowType::Client);
        if (pDialog && pDialog->IsDialog())
            aDialogId = OUString::number(static_cast<sal_uInt64>(pDialog->GetKitWindowId()));
    }
    CPPUNIT_ASSERT(!aDialogId.isEmpty());
    StringMap aTick{ { u"type"_ustr, u"checkbox"_ustr },
                     { u"cmd"_ustr, u"change"_ustr },
                     { u"data"_ustr, u"true"_ustr } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(aDialogId, u"shadowcb"_ustr, aTick));

    // the text edit ends, which replaces the shells of the view, before the dialog is confirmed
    // (the scheduler is not run while the dialog is open: the test fonts lack the default font of
    // its previews),
    pWrtShell->EndTextEdit();
    rView.ExitDraw();
    rView.SelectShell();
    CPPUNIT_ASSERT(!pWrtShell->GetDrawView()->IsTextEdit());
    CPPUNIT_ASSERT_EQUAL(std::string_view("SwDrawShell"),
                         std::string_view(rView.GetCurShell()->GetInterface()->GetClassName()));
    StringMap aClick{ { u"type"_ustr, u"responsebutton"_ustr },
                      { u"cmd"_ustr, u"click"_ustr },
                      { u"data"_ustr, OUString::number(RET_OK) } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(aDialogId, u"ok"_ustr, aClick));

    // Then the shadow is not applied, as the text edit that it was chosen for has ended.
    // Without the fix in place, the dialog's callback used the deleted shell and the outliner view
    // of the ended text edit, which crashed.
    CPPUNIT_ASSERT(!pWrtShell->GetDrawView()->IsTextEdit());
    CPPUNIT_ASSERT(!pPage->GetObj(0)->GetMergedItem(EE_CHAR_SHADOW).GetValue());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testBulletsDialogOpensOnBulletOutsidePresets)
{
    // Given a paragraph in a bulleted list, whose bullet character is not one of the bullets the
    // Bullets tab of the Bullets and Numbering dialog offers (with Asian and complex text layout
    // off, so that the numbering types that the dialog lists need no font that the test lacks):
    createDoc();
    const bool bCJKFont = officecfg::Office::Common::I18N::CJK::CJKFont::get();
    const bool bCTLFont = officecfg::Office::Common::I18N::CTL::CTLFont::get();
    std::shared_ptr<comphelper::ConfigurationChanges> xChanges(
        comphelper::ConfigurationChanges::create());
    officecfg::Office::Common::I18N::CJK::CJKFont::set(false, xChanges);
    officecfg::Office::Common::I18N::CTL::CTLFont::set(false, xChanges);
    xChanges->commit();
    comphelper::ScopeGuard aScriptsGuard([bCJKFont, bCTLFont] {
        std::shared_ptr<comphelper::ConfigurationChanges> xRestore(
            comphelper::ConfigurationChanges::create());
        officecfg::Office::Common::I18N::CJK::CJKFont::set(bCJKFont, xRestore);
        officecfg::Office::Common::I18N::CTL::CTLFont::set(bCTLFont, xRestore);
        xRestore->commit();
    });
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"Item"_ustr);
    dispatchCommand(mxComponent, u".uno:DefaultBullet"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    const SwNumRule* pNumRule = pWrtShell->GetNumRuleAtCurrCursorPos();
    CPPUNIT_ASSERT(pNumRule);
    CPPUNIT_ASSERT_EQUAL(sal_UCS4(0x2022), pNumRule->Get(0).GetBulletChar());

    // When the Bullets and Numbering dialog is opened:
    aView.m_aJSDialogs.clear();
    dispatchCommand(mxComponent, u".uno:OutlineBullet"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    // Then the dialog opens, and it can be closed:
    // Without the fix in place, this test would have failed with an assertion, because the
    // Bullets tab selected an entry past the end of its list of bullets.
    OUString sDialogId;
    for (vcl::Window* pWindow = Application::GetFirstTopLevelWindow(); pWindow;
         pWindow = Application::GetNextTopLevelWindow(pWindow))
    {
        vcl::Window* pDialog = pWindow->GetWindow(GetWindowType::Client);
        if (pDialog && pDialog->IsDialog())
            sDialogId = OUString::number(static_cast<sal_uInt64>(pDialog->GetKitWindowId()));
    }
    CPPUNIT_ASSERT(!sDialogId.isEmpty());
    StringMap aClickCancel{ { u"type"_ustr, u"responsebutton"_ustr },
                            { u"cmd"_ustr, u"click"_ustr },
                            { u"data"_ustr, OUString::number(RET_CANCEL) } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sDialogId, u"cancel"_ustr, aClickCancel));
    Scheduler::ProcessEventsToIdle();
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTypingWrapsLongWordInRtlParagraph)
{
    // Given a right-to-left paragraph with widow and orphan control, which holds one left-to-right
    // word that almost fills the line:
    SwXTextDocument* pXTextDocument = createDoc("rtl-paragraph-long-word.fodt");
    VclPtr<vcl::Window> pDocWindow = pXTextDocument->getDocWindow();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->EndOfSection();

    // When the user types letters at the end of the word, until the word no longer fits on one
    // line:
    for (int i = 0; i < 5; ++i)
    {
        pDocWindow->PostExtTextInputEvent(VclEventId::ExtTextInput, u"m"_ustr);
        pDocWindow->PostExtTextInputEvent(VclEventId::EndExtTextInput, u""_ustr);
        Scheduler::ProcessEventsToIdle();
    }

    // Then the typing finishes, and the paragraph holds the whole word, broken onto two lines:
    // Without the fix in place, the layout of the paragraph never finished.
    SwTextNode* pTextNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    CPPUNIT_ASSERT(pTextNode);
    CPPUNIT_ASSERT_EQUAL(u"MaLoremhttps://example.commmmm"_ustr, pTextNode->GetText());
    xmlDocUniquePtr pXmlDoc = parseLayoutDump();
    assertXPath(pXmlDoc, "/root/page[1]/body/txt[1]/SwParaPortion/SwLineLayout", 2);
}

namespace
{
// Fixture for a Writer document with one numbered paragraph "Aaa Bbb", whose second word is bold.
class NumberLabelSelectionTest : public SwTiledRenderingTest
{
protected:
    // Creates the document. When bColorLabel is true, the character style of the number label
    // gets a light red font color. Otherwise the label keeps its default character style, which
    // sets no attribute.
    void createNumberedParagraph(bool bColorLabel)
    {
        m_pXTextDocument = createDoc();
        m_pWrtShell = getSwDocShell()->GetWrtShell();
        m_pWrtShell->Insert(u"Aaa Bbb"_ustr);
        dispatchCommand(mxComponent, u".uno:DefaultNumbering"_ustr, {});
        const SwNumRule* pNumRule = m_pWrtShell->GetNumRuleAtCurrCursorPos();
        CPPUNIT_ASSERT(pNumRule);
        if (bColorLabel)
        {
            SwCharFormat* pLabelFormat
                = m_pWrtShell->FindCharFormatByName(UIName(pNumRule->Get(0).GetCharFormatName()));
            CPPUNIT_ASSERT(pLabelFormat);
            pLabelFormat->SetFormatAttr(SvxColorItem(COL_LIGHTRED, RES_CHRATR_COLOR));
        }
        m_pWrtShell->SttPara();
        m_aLabel = Point(m_pWrtShell->GetCharRect().Left() - 300,
                         m_pWrtShell->GetCharRect().Center().Y());
        m_pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 5, /*bBasicCall=*/false);
        m_aWord = m_pWrtShell->GetCharRect().Center();
        m_pWrtShell->SelWrd();
        dispatchCommand(mxComponent, u".uno:Bold"_ustr, {});
        Scheduler::ProcessEventsToIdle();
    }

    void click(const Point& rPos, int nCount, int nModifier)
    {
        for (int i = 1; i <= nCount; ++i)
        {
            m_pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, rPos.getX(),
                                             rPos.getY(), i, MOUSE_LEFT, nModifier);
            m_pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, rPos.getX(),
                                             rPos.getY(), i, MOUSE_LEFT, nModifier);
            Scheduler::ProcessEventsToIdle();
        }
    }

    // The user double-clicks "Bbb", then Ctrl+clicks the number label. The word stays selected
    // and a second cursor is added in front of the label.
    void selectWordThenAddLabel()
    {
        click(m_aWord, 2, 0);
        CPPUNIT_ASSERT_EQUAL(u"Bbb"_ustr, m_pWrtShell->GetSelText());
        click(m_aLabel, 1, KEY_MOD1);
        checkWordAndLabelSelected();
    }

    // Reads the character attributes of a selection whose ring starts with the selected "Bbb" and
    // goes on with a cursor in front of the number label. A cursor that the user puts in front of
    // a label is always the current cursor, which comes first in the ring, so the test adds the
    // second cursor to the ring itself.
    void getAttributesWithWordFirstInRing(SfxItemSet& rSet)
    {
        m_pWrtShell->ClearMark();
        m_pWrtShell->SttPara();
        SwPaM* pLabel = m_pWrtShell->CreateCursor();
        pLabel->SetInFrontOfLabel_(true);
        SwPaM* pWord = m_pWrtShell->GetCursor();
        pWord->SetMark();
        pWord->GetMark()->SetContent(4);
        pWord->GetPoint()->SetContent(7);
        CPPUNIT_ASSERT_EQUAL(u"Bbb"_ustr, pWord->GetText());
        CPPUNIT_ASSERT_EQUAL(pLabel, pWord->GetNext());
        CPPUNIT_ASSERT_EQUAL(pWord, pLabel->GetNext());
        m_pWrtShell->GetCurAttr(rSet);
    }

    void checkWordAndLabelSelected()
    {
        SwPaM* pCursor = m_pWrtShell->GetCursor();
        CPPUNIT_ASSERT(pCursor->IsMultiSelection());
        bool bInFrontOfLabel = false;
        bool bWordSelected = false;
        for (const SwPaM& rPaM : pCursor->GetRingContainer())
        {
            bInFrontOfLabel |= rPaM.IsInFrontOfLabel();
            bWordSelected |= rPaM.GetText() == "Bbb";
        }
        CPPUNIT_ASSERT(bInFrontOfLabel);
        CPPUNIT_ASSERT(bWordSelected);
    }

    void checkSelectionWeightIsBold(const SfxItemSet& rSet)
    {
        CPPUNIT_ASSERT_EQUAL(SfxItemState::SET, rSet.GetItemState(RES_CHRATR_WEIGHT));
        CPPUNIT_ASSERT_EQUAL(WEIGHT_BOLD, rSet.Get(RES_CHRATR_WEIGHT).GetWeight());
    }

    SwXTextDocument* m_pXTextDocument = nullptr;
    SwWrtShell* m_pWrtShell = nullptr;
    Point m_aLabel;
    Point m_aWord;
};
}

CPPUNIT_TEST_FIXTURE(NumberLabelSelectionTest, testSelectionWithAddedLabelShowsWordAndLabelStyle)
{
    // Given a numbered paragraph whose label character style sets a font color:
    createNumberedParagraph(/*bColorLabel=*/true);

    // When the user selects the bold word and then adds the number label to the selection:
    selectWordThenAddLabel();

    // Then the toolbar shows the word as bold and the color of the label style:
    // Without the fix in place, this test would have failed with an assertion, because the
    // attributes of the word were read into the set that already held those of the label.
    SfxItemSetFixed<RES_CHRATR_BEGIN, RES_CHRATR_END - 1> aSet(m_pWrtShell->GetAttrPool());
    m_pWrtShell->GetCurAttr(aSet);
    checkSelectionWeightIsBold(aSet);
    CPPUNIT_ASSERT_EQUAL(COL_LIGHTRED, aSet.Get(RES_CHRATR_COLOR).GetValue());
}

CPPUNIT_TEST_FIXTURE(NumberLabelSelectionTest, testSelectionWithWordFirstShowsWordAndLabelStyle)
{
    // Given a numbered paragraph whose label character style sets a font color:
    createNumberedParagraph(/*bColorLabel=*/true);

    // When the attributes of a selection are read whose first part is the bold word and whose
    // second part is a cursor in front of the label:
    SfxItemSetFixed<RES_CHRATR_BEGIN, RES_CHRATR_END - 1> aSet(m_pWrtShell->GetAttrPool());
    getAttributesWithWordFirstInRing(aSet);

    // Then they are the same as with the cursor in front of the label first:
    checkSelectionWeightIsBold(aSet);
    CPPUNIT_ASSERT_EQUAL(COL_LIGHTRED, aSet.Get(RES_CHRATR_COLOR).GetValue());
}

CPPUNIT_TEST_FIXTURE(NumberLabelSelectionTest, testSelectionWithAddedDefaultLabelShowsWord)
{
    // Given a numbered paragraph whose label has the default character style:
    createNumberedParagraph(/*bColorLabel=*/false);

    // When the user selects the bold word and then adds the number label to the selection:
    selectWordThenAddLabel();

    // Then the toolbar shows the formatting of the word, because the label style sets nothing:
    SfxItemSetFixed<RES_CHRATR_BEGIN, RES_CHRATR_END - 1> aSet(m_pWrtShell->GetAttrPool());
    m_pWrtShell->GetCurAttr(aSet);
    checkSelectionWeightIsBold(aSet);
}

CPPUNIT_TEST_FIXTURE(NumberLabelSelectionTest, testSelectionWithWordFirstAndDefaultLabelShowsWord)
{
    // Given a numbered paragraph whose label has the default character style:
    createNumberedParagraph(/*bColorLabel=*/false);

    // When the attributes of a selection are read whose first part is the bold word and whose
    // second part is a cursor in front of the label:
    SfxItemSetFixed<RES_CHRATR_BEGIN, RES_CHRATR_END - 1> aSet(m_pWrtShell->GetAttrPool());
    getAttributesWithWordFirstInRing(aSet);

    // Then they are the formatting of the word:
    checkSelectionWeightIsBold(aSet);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testSearchHighlightsSurviveOtherViewTyping)
{
    // Given a document with an intro paragraph and three paragraphs containing "Earth", open in
    // two views:
    SwXTextDocument* pXTextDocument = createDoc();
    int nViewA = KitHelper::getCurrentView();
    SwTestViewCallback aViewA;
    SwWrtShell* pWrtShellA = getSwDocShell()->GetWrtShell();
    pWrtShellA->Insert(u"Intro: "_ustr);
    pWrtShellA->SplitNode();
    pWrtShellA->Insert(u"Earth one"_ustr);
    pWrtShellA->SplitNode();
    pWrtShellA->Insert(u"Earth two"_ustr);
    pWrtShellA->SplitNode();
    pWrtShellA->Insert(u"Earth three"_ustr);
    pWrtShellA->StartOfSection();
    Scheduler::ProcessEventsToIdle();

    lcl_addView(pXTextDocument);
    SwTestViewCallback aViewB;

    // When View B searches for all occurrences of "Earth":
    uno::Sequence<beans::PropertyValue> aSearchArgs(comphelper::InitPropertySequence({
        { u"SearchItem.SearchString"_ustr, uno::Any(u"Earth"_ustr) },
        { u"SearchItem.Backward"_ustr, uno::Any(false) },
        { u"SearchItem.Command"_ustr,
          uno::Any(static_cast<sal_uInt16>(SvxSearchCmd::FIND_ALL)) },
    }));
    comphelper::dispatchCommand(u".uno:ExecuteSearch"_ustr, aSearchArgs);
    Scheduler::ProcessEventsToIdle();

    auto lcl_countRects = [](const OString& rSel)
    {
        if (rSel.isEmpty())
            return 0;
        int nCount = 1;
        for (sal_Int32 i = 0; i < rSel.getLength(); ++i)
            if (rSel[i] == ';')
                ++nCount;
        return nCount;
    };
    auto lcl_firstRectTop = [](std::string_view rSel)
    {
        std::string_view sFirst = o3tl::getToken(rSel, 0, ';');
        return o3tl::toInt32(o3tl::trim(o3tl::getToken(sFirst, 1, ',')));
    };
    CPPUNIT_ASSERT_EQUAL(3, lcl_countRects(aViewB.m_aOwnSelection));
    const sal_Int32 nInitialTop = lcl_firstRectTop(aViewB.m_aOwnSelection);

    // And View A types in the intro paragraph (including a newline to trigger relayout):
    KitHelper::setView(nViewA);
    aViewB.m_aOwnSelection.clear();
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_RETURN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_RETURN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    Scheduler::ProcessEventsToIdle();

    // Then View B keeps all three search highlight rectangles and their positions update
    // after View A inserts a newline:
    CPPUNIT_ASSERT_EQUAL(3, lcl_countRects(aViewB.m_aOwnSelection));
    CPPUNIT_ASSERT_GREATER(nInitialTop, lcl_firstRectTop(aViewB.m_aOwnSelection));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testSidebarFontNameAfterFontListChange)
{
    // Given a document with selected text, and the sidebar with its font name box, which has the
    // font list of the document:
    createDoc();
    SwTestViewCallback aView;
    sfx2::sidebar::Sidebar::Setup(u"");
    Scheduler::ProcessEventsToIdle();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"Text"_ustr);
    pWrtShell->SelAll();
    SfxViewShell::Current()->GetViewFrame().GetBindings().Update();
    Scheduler::ProcessEventsToIdle();

    // When a font is installed, the document makes a new font list, as it does when its fonts or
    // its printer change, and then the new font is picked in the box:
    const OUString sFontUrl = m_directories.getURLFromSrc(u"/vcl/qa/cppunit/data/")
                              + "Fraunces-VariableFont_opsz,wght.ttf";
    OutputDevice::ImplClearAllFontData(true);
    CPPUNIT_ASSERT(Application::GetDefaultDevice()->AddTempDevFont(sFontUrl, u"Fraunces"_ustr));
    // The font is removed again when the test ends, also when an assertion fails.
    comphelper::ScopeGuard aFontGuard([&sFontUrl] {
        Application::GetDefaultDevice()->RemoveTempDevFont(sFontUrl, u"Fraunces"_ustr);
        OutputDevice::ImplClearAllFontData(true);
        OutputDevice::ImplRefreshAllFontData(true);
    });
    OutputDevice::ImplRefreshAllFontData(true);
    getSwDocShell()->UpdateFontList();
    const OUString sSidebarId
        = OUString::number(reinterpret_cast<sal_uInt64>(SfxViewShell::Current())) + "sidebar";
    StringMap aActivate{ { u"type"_ustr, u"combobox"_ustr },
                         { u"cmd"_ustr, u"activate"_ustr },
                         { u"data"_ustr, u"Fraunces"_ustr } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sSidebarId, u"fontnamecombobox"_ustr, aActivate));
    Scheduler::ProcessEventsToIdle();

    // Then the text gets that font, with the pitch that the new font list knows for it. A font
    // that a font list does not have gets an unknown pitch.
    std::unique_ptr<SvxFontItem> pFontItem;
    SfxViewShell::Current()->GetViewFrame().GetBindings().QueryState(SID_ATTR_CHAR_FONT,
                                                                     pFontItem);
    CPPUNIT_ASSERT(pFontItem);
    CPPUNIT_ASSERT_EQUAL(u"Fraunces"_ustr, pFontItem->GetFamilyName());
    CPPUNIT_ASSERT_EQUAL(PITCH_VARIABLE, pFontItem->GetPitch());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testAcceptTrackedChangeOutsideChangeKeepsDocument)
{
    // Given a document with a tracked insertion after some untracked text:
    createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"abc"_ustr);
    cpo::uno::Sequence<beans::PropertyValue> aOn = {
        comphelper::makePropertyValue(u"TrackChanges"_ustr, true),
    };
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, aOn);
    pWrtShell->Insert(u"def"_ustr);
    const SwRedlineTable& rRedlineTable = getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlineTable.size());

    // When the cursor is at the start of the document, outside the change, and the user accepts
    // the tracked change at the cursor, without and with an id that names no change:
    pWrtShell->SttEndDoc(/*bStt=*/true);
    dispatchCommand(mxComponent, u".uno:AcceptTrackedChange"_ustr, {});
    cpo::uno::Sequence<beans::PropertyValue> aUnknownId = {
        comphelper::makePropertyValue(u"AcceptTrackedChange"_ustr,
                                      static_cast<sal_uInt16>(rRedlineTable[0]->GetId() + 1)),
    };
    dispatchCommand(mxComponent, u".uno:AcceptTrackedChange"_ustr, aUnknownId);
    Scheduler::ProcessEventsToIdle();

    // Then nothing is accepted and the tracked insertion stays in the document:
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlineTable.size());
    CPPUNIT_ASSERT_EQUAL(u"abcdef"_ustr, getParagraph(1)->getString());
}

namespace
{
// A policy in the user profile, in which a label needs only its classification, for as long as
// the object lives.
class ProvisionedLabelPolicy
{
    OUString m_aFile;

public:
    ProvisionedLabelPolicy()
    {
        const OUString aDir = SvtPathOptions().SubstituteVariable(u"$(userurl)/spif"_ustr);
        osl::Directory::createPath(aDir);
        m_aFile = aDir + "/policy.xml";
        SvFileStream aStream(m_aFile, StreamMode::WRITE | StreamMode::TRUNC);
        aStream.WriteOString(
            "<?xml version=\"1.0\" encoding=\"utf-8\"?>"
            "<spif:SPIF xmlns:spif=\"http://www.xmlspif.org/spif\" schemaVersion=\"1.0\" "
            "version=\"1\">"
            "<spif:securityPolicyId name=\"Approval Policy\" id=\"1.2.3.7\" />"
            "<spif:securityClassifications>"
            "<spif:securityClassification name=\"OFFICIAL\" lacv=\"1\" hierarchy=\"1\" "
            "obsolete=\"false\" />"
            "</spif:securityClassifications>"
            "<spif:securityCategoryTagSets>"
            "<spif:securityCategoryTagSet name=\"Tags\" id=\"1.2.3.7.0\">"
            "<spif:securityCategoryTag name=\"Group 1\" tagType=\"enumerated\" "
            "enumType=\"permissive\" singleSelection=\"false\">"
            "<spif:tagCategory name=\"G1C1\" lacv=\"1\" obsolete=\"false\" />"
            "</spif:securityCategoryTag>"
            "</spif:securityCategoryTagSet>"
            "</spif:securityCategoryTagSets>"
            "</spif:SPIF>");
    }

    ~ProvisionedLabelPolicy() { osl::File::remove(m_aFile); }
};

// The window id of the dialog that is open, or an empty string when none is.
OUString openDialogId()
{
    for (vcl::Window* pWindow = Application::GetFirstTopLevelWindow(); pWindow;
         pWindow = Application::GetNextTopLevelWindow(pWindow))
    {
        vcl::Window* pDialog = pWindow->GetWindow(GetWindowType::Client);
        if (pDialog && pDialog->IsDialog())
            return OUString::number(static_cast<sal_uInt64>(pDialog->GetKitWindowId()));
    }
    return OUString();
}

// Clicks the button rButton of the dialog, which answers nResponse, as a client does.
void clickButton(const OUString& rDialogId, const OUString& rButton, int nResponse)
{
    StringMap aClick{ { u"type"_ustr, u"responsebutton"_ustr },
                      { u"cmd"_ustr, u"click"_ustr },
                      { u"data"_ustr, OUString::number(nResponse) } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(rDialogId, rButton, aClick));
    Scheduler::ProcessEventsToIdle();
}

void clickOk(const OUString& rDialogId) { clickButton(rDialogId, u"ok"_ustr, RET_OK); }

// The last state of aCommand that rView received, or an empty tree when it received none.
boost::property_tree::ptree lastState(const SwTestViewCallback& rView, std::string_view aCommand)
{
    for (auto it = rView.m_aStateChanges.rbegin(); it != rView.m_aStateChanges.rend(); ++it)
    {
        if (!it->startsWith("{"))
            continue;
        std::stringstream aStream{ std::string(*it) };
        boost::property_tree::ptree aTree;
        boost::property_tree::read_json(aStream, aTree);
        if (aTree.get<std::string>("commandName", "") == aCommand)
            return aTree.get_child("state");
    }
    return {};
}

// The id of the last label request that rView received.
sal_Int32 lastRequestId(const SwTestViewCallback& rView)
{
    return lastState(rView, ".uno:SecurityLabelRequest").get<sal_Int32>("requestId", 0);
}
}

namespace
{
// A document whose embedder decides whether a new security label may be applied, with a policy in
// which a label needs only its classification.
class SwSecurityLabelApprovalTest : public SwTiledRenderingTest
{
    std::optional<ProvisionedLabelPolicy> m_oPolicy;
    std::optional<ViewShellDocId> m_oDocId;

protected:
    void createDocAskingForLabels()
    {
        m_oPolicy.emplace();
        createDoc("tdf114799_highlight.docx");
        m_oDocId = getSwDocShell()->GetView()->GetDocId();
        comphelper::COKit::setLabelApprovalRequired(*m_oDocId);
    }

    // The classification of the document's label, empty when it has none.
    OUString classification()
    {
        return svx::seclabel::readLabelSummary(
                   uno::Reference<frame::XModel>(mxComponent, uno::UNO_QUERY))
            .aClassification;
    }

    // Opens the label dialog and chooses the one classification of the policy, as a client does,
    // and returns the window id of the dialog.
    OUString openLabelDialog()
    {
        dispatchCommand(mxComponent, u".uno:SecurityLabel"_ustr, {});
        const OUString sDialogId = openDialogId();
        CPPUNIT_ASSERT(!sDialogId.isEmpty());
        StringMap aSelect{ { u"type"_ustr, u"combobox"_ustr },
                           { u"cmd"_ustr, u"selected"_ustr },
                           { u"data"_ustr, u"0;OFFICIAL"_ustr } };
        CPPUNIT_ASSERT(jsdialog::ExecuteAction(sDialogId, u"classification"_ustr, aSelect));
        Scheduler::ProcessEventsToIdle();
        return sDialogId;
    }

    // Sends the embedder's answer in the current view.
    void answer(sal_Int32 nRequestId, const OUString& rResult)
    {
        dispatchCommand(mxComponent, u".uno:SecurityLabelAnswer"_ustr,
                        { comphelper::makePropertyValue(u"RequestId"_ustr, nRequestId),
                          comphelper::makePropertyValue(u"Result"_ustr, rResult) });
    }

public:
    void tearDown() override
    {
        if (m_oDocId)
            comphelper::COKit::clearLabelApprovalRequired(*m_oDocId);
        m_oPolicy.reset();
        SwTiledRenderingTest::tearDown();
    }
};
}

CPPUNIT_TEST_FIXTURE(SwSecurityLabelApprovalTest, testSecurityLabelWaitsForApproval)
{
    // Given an OOXML document whose embedder decides whether a new security label may be applied:
    createDocAskingForLabels();
    SwTestViewCallback aView;
    const int nView1 = KitHelper::getCurrentView();

    // When OK is clicked in the label dialog:
    const OUString sDialogId = openLabelDialog();
    clickOk(sDialogId);

    // Then the embedder is asked about the label, which the document does not have yet:
    const sal_Int32 nFirstId = lastRequestId(aView);
    CPPUNIT_ASSERT(nFirstId != 0);
    CPPUNIT_ASSERT_EQUAL(
        std::string("OFFICIAL"),
        lastState(aView, ".uno:SecurityLabelRequest").get<std::string>("label.classification"));
    CPPUNIT_ASSERT(classification().isEmpty());
    CPPUNIT_ASSERT(lastState(aView, ".uno:SecurityLabel").empty());

    // An allowance sent in another view does nothing:
    KitHelper::createView();
    answer(nFirstId, u"allowed"_ustr);
    KitHelper::setView(nView1);
    CPPUNIT_ASSERT(classification().isEmpty());

    // A refusal leaves the dialog open and the document without a label:
    answer(nFirstId, u"refused"_ustr);
    CPPUNIT_ASSERT_EQUAL(sDialogId, openDialogId());
    CPPUNIT_ASSERT(classification().isEmpty());

    // OK asks again, and an answer to the first request is dropped:
    clickOk(sDialogId);
    const sal_Int32 nSecondId = lastRequestId(aView);
    CPPUNIT_ASSERT(nSecondId != nFirstId);
    answer(nFirstId, u"allowed"_ustr);
    CPPUNIT_ASSERT(classification().isEmpty());

    // An allowance applies the label and closes the dialog, and the change names the request:
    answer(nSecondId, u"allowed"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"OFFICIAL"_ustr, classification());
    CPPUNIT_ASSERT(openDialogId().isEmpty());
    CPPUNIT_ASSERT_EQUAL(nSecondId,
                         lastState(aView, ".uno:SecurityLabel").get<sal_Int32>("requestId", 0));
}

CPPUNIT_TEST_FIXTURE(SwSecurityLabelApprovalTest, testSecurityLabelAnswerInReadOnlyView)
{
    // Given a label dialog that waits for the embedder's answer:
    createDocAskingForLabels();
    SwTestViewCallback aView;
    const OUString sDialogId = openLabelDialog();
    clickOk(sDialogId);
    const sal_Int32 nRequestId = lastRequestId(aView);

    // When the view may no longer write before the embedder allows the label:
    SwView* pView = getSwDocShell()->GetView();
    pView->SetKitReadOnlyView(true);
    answer(nRequestId, u"allowed"_ustr);
    pView->SetKitReadOnlyView(false);

    // Then the document keeps having no label, and the answer reached the dialog. Without it, the
    // request would still wait, and the same answer in the writable view would apply the label.
    CPPUNIT_ASSERT(classification().isEmpty());
    CPPUNIT_ASSERT_EQUAL(sDialogId, openDialogId());
    answer(nRequestId, u"allowed"_ustr);
    CPPUNIT_ASSERT(classification().isEmpty());
    clickButton(sDialogId, u"cancel"_ustr, RET_CANCEL);
}

CPPUNIT_TEST_FIXTURE(SwSecurityLabelApprovalTest, testSecurityLabelDatesInUtc)
{
    // Given an OOXML document whose embedder decides whether a new security label may be applied:
    createDocAskingForLabels();
    SwTestViewCallback aView;

    // When a label is chosen in the dialog and allowed:
    clickOk(openLabelDialog());
    answer(lastRequestId(aView), u"allowed"_ustr);

    // Then its dates are in UTC and to the second, such as 2026-12-17T10:20:30Z, as STANAG 4774
    // has them, and the review is a year after the creation. Without the fix, they were in local
    // time with a fraction after a comma, such as 2026-12-17T10:20:30,123456700.
    svx::seclabel::StanagLabel aLabel;
    CPPUNIT_ASSERT(svx::seclabel::readLabel(
        uno::Reference<frame::XModel>(mxComponent, uno::UNO_QUERY), aLabel));
    for (const OUString& rDate : { aLabel.aCreationDateTime, aLabel.aReviewDateTime })
    {
        CPPUNIT_ASSERT_EQUAL_MESSAGE(rDate.toUtf8().getStr(), sal_Int32(20), rDate.getLength());
        CPPUNIT_ASSERT_MESSAGE(rDate.toUtf8().getStr(), rDate.endsWith("Z"));
    }
    CPPUNIT_ASSERT_EQUAL(o3tl::toInt32(aLabel.aCreationDateTime.subView(0, 4)) + 1,
                         o3tl::toInt32(aLabel.aReviewDateTime.subView(0, 4)));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTdf174835HideLastSection)
{
    // Create a document whose last two paragraphs are in a section:
    createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    pWrtShell->Insert(u"a"_ustr);
    pWrtShell->SplitNode();
    pWrtShell->Insert(u"b"_ustr);
    pWrtShell->SplitNode();
    pWrtShell->Insert(u"c"_ustr);
    pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/true, 3, /*bBasicCall=*/false);
    SwSectionData aNewSection(SectionType::Content, UIName(u"Section"_ustr));
    const SwSection* pSection = pWrtShell->InsertSection(aNewSection);
    Scheduler::ProcessEventsToIdle();
    auto pPage = static_cast<SwPageFrame*>(pWrtShell->GetLayout()->GetLower());
    const SwFrame* pSectionFrame = pPage->FindBodyCont()->Lower()->GetNext();
    CPPUNIT_ASSERT(pSectionFrame->IsSectionFrame());
    CPPUNIT_ASSERT_GREATER(SwTwips(0), pSectionFrame->getFrameArea().Height());
    vcl::Region aUninvalidated(pSectionFrame->getFrameArea().SVRect());
    m_aInvalidationList.clear();

    // When hiding the section:
    SwSectionData aData(*pSection);
    aData.SetHidden(true);
    pWrtShell->UpdateSection(pWrtShell->GetSectionFormatPos(*pSection->GetFormat()), aData);
    Scheduler::ProcessEventsToIdle();

    // Then the area it took is repainted:
    for (const tools::Rectangle& rInvalidation : m_aInvalidationList)
        aUninvalidated.Exclude(rInvalidation);
    // Without the fix, this failed with
    // - Expected: EMPTY
    // - Actual  : 9972x552@(1418,1694)
    CPPUNIT_ASSERT_EQUAL(tools::Rectangle(), aUninvalidated.GetBoundRect());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTableSelectedChangeBars)
{
    // Given a document with a table of two rows and two columns, where the second cell of the
    // first row has a tracked insertion:
    createDoc();
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->InsertTable(SwInsertTableOptions(SwInsertTableFlags::DefaultBorder, 0), /*nRows=*/2,
                           /*nCols=*/2);
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->GoNextCell();
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, {});
    pWrtShell->Insert(u"Inserted"_ustr);
    const SwFrame* pChangedFrame = pWrtShell->GetCurrFrame();
    const SwRect aTableArea = pChangedFrame->FindTabFrame()->getFrameArea();

    // When moving the cursor to the second row:
    pWrtShell->GoNextCell();
    Scheduler::ProcessEventsToIdle();

    // Then the table data has the change bar of the line with the change, left of the table:
    // Without the fix in place, this test would have failed with:
    // No such node (changeBars)
    const boost::property_tree::ptree& rChangeBars = aView.m_aTableSelected.get_child("changeBars");
    CPPUNIT_ASSERT_EQUAL(size_t(1), rChangeBars.size());
    const boost::property_tree::ptree& rBar = rChangeBars.begin()->second;
    // The change bar of a table is a quarter of a centimetre left of the table.
    constexpr SwTwips CHANGE_BAR_DISTANCE = 567 / 4;
    const SwTwips nChangeBarX = aTableArea.Left() - CHANGE_BAR_DISTANCE;
    CPPUNIT_ASSERT_LESS(nChangeBarX, rBar.get<SwTwips>("left"));
    CPPUNIT_ASSERT_GREATER(nChangeBarX, rBar.get<SwTwips>("right"));
    const SwTwips nChangedLineMiddle = pChangedFrame->getFrameArea().Center().Y();
    CPPUNIT_ASSERT_LESS(nChangedLineMiddle, rBar.get<SwTwips>("top"));
    CPPUNIT_ASSERT_GREATER(nChangedLineMiddle, rBar.get<SwTwips>("bottom"));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTableSelectedChangeBarsOfOneRow)
{
    // Given a document with a table of one row and two columns, where both cells have a tracked
    // insertion, so their change bars stand at the same place left of the table:
    createDoc();
    SwTestViewCallback aView;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->InsertTable(SwInsertTableOptions(SwInsertTableFlags::DefaultBorder, 0), /*nRows=*/1,
                           /*nCols=*/2);
    pWrtShell->SttEndDoc(/*bStt=*/true);
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, {});
    pWrtShell->Insert(u"First"_ustr);
    pWrtShell->GoNextCell();

    // When typing into the second cell:
    pWrtShell->Insert(u"Second"_ustr);
    Scheduler::ProcessEventsToIdle();

    // Then the table data has one change bar for the row:
    // Without the fix in place, this test would have failed with:
    // No such node (changeBars)
    CPPUNIT_ASSERT_EQUAL(size_t(1), aView.m_aTableSelected.get_child("changeBars").size());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testUndoWaitsUntilTheOpenUndoGroupCloses)
{
    // Given a document with an open undo group, as while the Hyphenation dialog runs, and a
    // character typed into the document meanwhile:
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->StartUndo(SwUndoId::INSATTR);
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    Scheduler::ProcessEventsToIdle();
    SwTextNode& rTextNode = *pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    CPPUNIT_ASSERT_EQUAL(u"x"_ustr, rTextNode.GetText());

    // When the user presses Ctrl+Z and asks for Redo while the group is open:
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_MOD1 | KEY_Z);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_MOD1 | KEY_Z);
    Scheduler::ProcessEventsToIdle();
    dispatchCommand(mxComponent, u".uno:Redo"_ustr, {});

    // Then the document stays as it is, because Undo and Redo work on closed groups only:
    CPPUNIT_ASSERT_EQUAL(u"x"_ustr, rTextNode.GetText());

    // And once the group is closed, Ctrl+Z takes back everything done in the group:
    pWrtShell->EndUndo(SwUndoId::INSATTR);
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_MOD1 | KEY_Z);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_MOD1 | KEY_Z);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(OUString(), rTextNode.GetText());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testViewClosesWithSpellingDialogOpen)
{
    // Given a 4-page document open in two views, the second one with the Spelling dialog open and
    // scrolled to the last page:
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShellA = getSwDocShell()->GetWrtShell();
    pWrtShellA->Insert(u"Helo wrld."_ustr);
    for (int i = 0; i < 3; ++i)
        pWrtShellA->InsertPageBreak();
    pWrtShellA->SttEndDoc(/*bStt=*/true);
    int nViewB = lcl_addView(pXTextDocument);
    SwView* pViewB = dynamic_cast<SwView*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pViewB);
    // Message boxes of the spelling run are answered automatically.
    const ViewShellDocId nDocId = pViewB->GetDocId();
    comphelper::COKit::setDialogsSuppressed(nDocId);
    comphelper::ScopeGuard aGuard([nDocId] { comphelper::COKit::clearDialogsSuppressed(nDocId); });
    comphelper::dispatchCommand(u".uno:SpellingAndGrammarDialog"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pViewB->GetViewFrame().GetChildWindow(FN_SPELL_GRAMMAR_DIALOG));
    const SwFrame* pLastPage = pWrtShellA->GetLayout()->GetLastPage();
    pViewB->SetVisArea(pLastPage->getFrameArea().Pos());

    // When the second view is closed, as happens when its user leaves, and the end of spelling
    // brings its cursor back into view:
    KitHelper::destroyView(nViewB);
    Scheduler::ProcessEventsToIdle();

    // Then the first view stays, with the text unchanged:
    CPPUNIT_ASSERT_EQUAL(static_cast<std::size_t>(1), KitHelper::getViewsCount(0));
    CPPUNIT_ASSERT_EQUAL(u"Helo wrld.||||"_ustr, lcl_documentText(mxComponent));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testRulerUpdateGoesToItsOwnView)
{
    // Given a document open in two views, with the first view active:
    SwXTextDocument* pXTextDocument = createDoc();
    int nView1 = KitHelper::getCurrentView();
    SwTestViewCallback aView1;
    KitHelper::createView();
    pXTextDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SwView* pView2 = dynamic_cast<SwView*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView2);
    SwTestViewCallback aView2;
    KitHelper::setView(nView1);
    CPPUNIT_ASSERT_EQUAL(nView1, KitHelper::getCurrentView());
    aView1.m_nRulerUpdates = 0;
    aView2.m_nRulerUpdates = 0;

    // When the ruler of the second view is updated:
    pView2->GetHRuler().ForceUpdate();

    // Then only the second view gets the ruler values:
    CPPUNIT_ASSERT_EQUAL(0, aView1.m_nRulerUpdates);
    CPPUNIT_ASSERT_EQUAL(1, aView2.m_nRulerUpdates);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTabInContentControlAfterDeletingAnother)
{
    // Given a document with a dropdown content control in each of the first two paragraphs:
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->InsertContentControl(SwContentControlType::DROP_DOWN_LIST);
    pWrtShell->SttEndDoc(/*bStt=*/false);
    pWrtShell->SplitNode();
    pWrtShell->InsertContentControl(SwContentControlType::DROP_DOWN_LIST);
    pWrtShell->SttEndDoc(/*bStt=*/false);
    pWrtShell->SplitNode();
    pWrtShell->Insert(u"x"_ustr);

    // When the second paragraph is deleted, and Tab is pressed in the remaining content control:
    pWrtShell->SttEndDoc(/*bStt=*/true);
    SwTextNode& rFirstNode = *pWrtShell->GetCursor()->GetPoint()->GetNode().GetTextNode();
    SwTextNode& rThirdNode = *rFirstNode.GetNodes()[rFirstNode.GetIndex() + 2]->GetTextNode();
    SwPaM* pCursor = pWrtShell->GetCursor();
    pCursor->GetPoint()->Assign(rFirstNode, rFirstNode.Len());
    pCursor->SetMark();
    pCursor->GetPoint()->Assign(rThirdNode, 0);
    pWrtShell->DelRight();
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);
    CPPUNIT_ASSERT(pWrtShell->CursorInsideContentControl());
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_TAB);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_TAB);
    Scheduler::ProcessEventsToIdle();

    // Then the cursor stays in the only content control of the document, in the first paragraph.
    // Without the fix, the deleted content control was a candidate for the next one, and the
    // positions of the two controls were compared although they were in different node arrays.
    CPPUNIT_ASSERT(pWrtShell->CursorInsideContentControl());
    CPPUNIT_ASSERT_EQUAL(rFirstNode.GetIndex(), pWrtShell->GetCursor()->GetPoint()->GetNodeIndex());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testPDFExportAfterViewWithFocusCloses)
{
    // The window of the document has the focus.
    SwXTextDocument* pXTextDocument = createDoc();
    int nViewA = KitHelper::getCurrentView();
    getSwDocShell()->GetWrtShell()->GetWin()->GrabFocus();
    Scheduler::ProcessEventsToIdle();
    VclPtr<vcl::Window> pFocusWindowA = Application::GetFocusWindow();
    CPPUNIT_ASSERT(pFocusWindowA);

    // The frame of a new view is given the focus by an event. The first view is the current one
    // again by the time that event is handled, so the second view keeps the focus window it
    // started out with.
    KitHelper::createView();
    int nViewB = KitHelper::getCurrentView();
    pXTextDocument->initializeForTiledRendering({});
    KitHelper::setView(nViewA);
    Scheduler::ProcessEventsToIdle();
    KitHelper::setView(nViewB);
    CPPUNIT_ASSERT_EQUAL(pFocusWindowA.get(), Application::GetFocusWindow());

    // The first view closes while it is the current one.
    KitHelper::setView(nViewA);
    KitHelper::destroyView(nViewA);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pFocusWindowA->isDisposed());
    KitHelper::setView(nViewB);

    // The second view has no focus window or a live one, and the document exports to PDF.
    vcl::Window* pFocusWindow = Application::GetFocusWindow();
    CPPUNIT_ASSERT(!pFocusWindow || !pFocusWindow->isDisposed());
    save(TestFilter::PDF_WRITER);
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
