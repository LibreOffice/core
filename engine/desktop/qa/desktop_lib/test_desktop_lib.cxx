/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <config_crypto.h>
#include <config_features.h>
#include <config_oox.h>
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <memory>
#include <set>
#include <string_view>
#include <utility>

#include <com/sun/star/lang/XComponent.hpp>
#include <com/sun/star/text/XTextDocument.hpp>
#include <com/sun/star/sheet/XSpreadsheetDocument.hpp>
#include <com/sun/star/sheet/XSpreadsheet.hpp>
#include <com/sun/star/container/XIndexAccess.hpp>
#include <com/sun/star/table/XCell.hpp>
#include <com/sun/star/table/XCellRange.hpp>
#include <com/sun/star/drawing/XDrawPagesSupplier.hpp>
#include <com/sun/star/table/CellContentType.hpp>
#include <com/sun/star/text/XTextField.hpp>
#include <com/sun/star/awt/Key.hpp>
#include <com/sun/star/awt/XReschedule.hpp>
#include <com/sun/star/awt/Toolkit.hpp>
#include <com/sun/star/awt/Size.hpp>
#include <com/sun/star/drawing/XDrawPage.hpp>
#include <com/sun/star/drawing/XDrawPageSupplier.hpp>
#include <com/sun/star/drawing/XDrawPagesSupplier.hpp>
#include <com/sun/star/drawing/XShape.hpp>
#include <com/sun/star/lang/XMultiServiceFactory.hpp>
#include <com/sun/star/text/TextContentAnchorType.hpp>
#include <com/sun/star/ucb/UniversalContentBroker.hpp>
#include <com/sun/star/ucb/XContentProvider.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <com/sun/star/beans/PropertyAttribute.hpp>
#include <com/sun/star/beans/XPropertyContainer.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/document/XDocumentProperties.hpp>
#include <com/sun/star/document/XDocumentPropertiesSupplier.hpp>
#include <com/sun/star/frame/XStorable.hpp>
#include <com/sun/star/lang/Locale.hpp>
#include <com/sun/star/lang/XInitialization.hpp>
#include <com/sun/star/linguistic2/DictionaryList.hpp>
#include <com/sun/star/util/thePathSettings.hpp>
#include <com/sun/star/linguistic2/DictionaryType.hpp>
#include <com/sun/star/linguistic2/LinguServiceManager.hpp>
#include <com/sun/star/linguistic2/ProofreadingResult.hpp>
#include <com/sun/star/linguistic2/XProofreader.hpp>
#include <com/sun/star/container/XNameContainer.hpp>
#include <com/sun/star/lang/XMultiServiceFactory.hpp>
#include <com/sun/star/style/XStyleFamiliesSupplier.hpp>
#include <editeng/unolingu.hxx>
#include <i18nlangtag/languagetag.hxx>
#include <linguistic/misc.hxx>
#include <com/sun/star/util/XCloseable.hpp>
#include <com/sun/star/frame/XDispatchProviderInterception.hpp>
#include <com/sun/star/frame/XDispatch.hpp>
#include <com/sun/star/frame/XDispatchProviderInterceptor.hpp>
#include <cpo/uno/RuntimeException.hpp>
#include <cppuhelper/implbase.hxx>

#include <vcl/remoteclipboard.hxx>
#include <vcl/scheduler.hxx>
#include <vcl/svapp.hxx>
#include <vcl/syswin.hxx>
#include <vcl/window.hxx>
#include <vcl/ctrl.hxx>
#include <vcl/uitest/uiobject.hxx>
#include <comphelper/processfactory.hxx>
#include <comphelper/propertyvalue.hxx>
#include <com/sun/star/document/XTypeDetection.hpp>
#include <rtl/math.hxx>
#include <sfx2/childwin.hxx>
#include <sfx2/kit/helper.hxx>
#include <test/unoapi_test.hxx>
#include <comphelper/kit.hxx>
#include <comphelper/propertysequence.hxx>
#include <osl/conditn.hxx>
#include <svl/srchitem.hxx>
#include <COKit/COKit.hxx>
#include <unotest/mockhttpserver.hxx>
#include <unotools/tempfile.hxx>
#include <tools/urlobj.hxx>
#include <osl/file.hxx>
#include <sfx2/objsh.hxx>
#include <sfx2/viewsh.hxx>
#include <svl/undo.hxx>
#include <sfx2/viewfrm.hxx>
#include <sfx2/bindings.hxx>
#include <sfx2/sidebar/Sidebar.hxx>
#include <unotools/datetime.hxx>
#include <unotools/syslocaleoptions.hxx>
#include <comphelper/string.hxx>
#include <comphelper/DirectoryHelper.hxx>
#include <comphelper/scopeguard.hxx>
#include <comphelper/sequence.hxx>
#include <osl/process.h>
#include <comphelper/configuration.hxx>
#include <comphelper/configurationhelper.hxx>
#include <officecfg/Office/Linguistic.hxx>
#include <editeng/acorrcfg.hxx>
#include <editeng/svxacorr.hxx>
#include <unotools/pathoptions.hxx>
#include <cairo.h>
#include <config_fonts.h>
#include <config_mpl.h>
#include <tools/json_writer.hxx>
#include <o3tl/unit_conversion.hxx>
#include <o3tl/string_view.hxx>

#include <lib/init.hxx>
#include <lib/CallbackFlushHandler.hxx>
#include <vcl/ITiledRenderable.hxx>
#include <svx/ColorSets.hxx>
#include <svx/svxids.hrc>
#include <svx/svdoashp.hxx>
#include <svx/svdobj.hxx>
#include <svx/svdpage.hxx>
#include <basegfx/matrix/b2dhommatrixtools.hxx>
#include <svx/svdpagv.hxx>
#include <svx/svdsob.hxx>
#include <svx/svdview.hxx>
#include <svx/svdotext.hxx>
#include <editeng/outlobj.hxx>
#include <editeng/editobj.hxx>
#include <editeng/outliner.hxx>
#include <basegfx/matrix/b2dhommatrix.hxx>
#include <basegfx/polygon/b2dpolypolygon.hxx>
#include <basegfx/polygon/b2dpolypolygontools.hxx>
#include <svx/svdopath.hxx>
#include <tools/UniqueID.hxx>
#include <svx/svdorect.hxx>
#include <svx/svdoedge.hxx>
#include <svx/svdhdl.hxx>
#include <svx/sdmetitm.hxx>
#include <svx/svdogrp.hxx>
#include <svx/svdglue.hxx>
#include <svx/obj3d.hxx>
#include <svx/scene3d.hxx>
#include <basegfx/matrix/b3dhommatrix.hxx>

#include <cppunit/TestAssert.h>
#include <vcl/BitmapTools.hxx>
#include <vcl/filter/PngImageWriter.hxx>
#include <vcl/filter/PDFiumLibrary.hxx>
#include <vcl/jsdialog/executor.hxx>
#include <svtools/colorcfg.hxx>
#include <sal/types.h>
#include <test/kitcallback.hxx>

#if USE_TLS_NSS
#include <nss.h>
#endif

using namespace com::sun::star;
using namespace ::cpo;
using namespace desktop;

namespace
{
/// The dispatch that a save goes to.
enum class SaveDispatch
{
    /// Finding the dispatch throws.
    Throwing,
    /// No dispatch is found.
    Missing,
    /// The dispatch runs nothing, and cannot tell how the command went.
    Silent,
    /// The dispatch passes the save on to the real one, and cannot tell how it went.
    Forwarding
};
}

static COKitDocumentType getDocumentTypeFromName(std::string_view name)
{
    CPPUNIT_ASSERT_MESSAGE("Document name must include extension.", name.size() > 4);

    const auto it = name.rfind('.');
    CPPUNIT_ASSERT_MESSAGE("Document name must include extension.", it != std::string::npos);
    const std::string_view ext = name.substr(it);

    if (ext == ".ods")
        return COKitDocumentType::SPREADSHEET;

    if (ext == ".odp")
        return COKitDocumentType::PRESENTATION;

    return COKitDocumentType::TEXT;
}

class DesktopKitTest : public UnoApiTest
{
public:
    DesktopKitTest() : UnoApiTest(u"/desktop/qa/data/"_ustr),
    m_nSelectionBeforeSearchResult(0),
    m_nSelectionAfterSearchResult(0),
    m_bModified(false),
    m_nTrackChanges(0)
    {
    }
    ~DesktopKitTest();

    void readFileIntoByteVector(
        std::u16string_view sFilename, std::vector<sal_uInt8> & rByteVector);

    virtual void setUp() override
    {
        comphelper::COKit::setActive(true);

        UnoApiTest::setUp();
    }

    virtual void tearDown() override
    {
        closeDoc();

        // documents are already closed, no need to call UnoApiTest::tearDown
        test::BootstrapFixture::tearDown();

        comphelper::COKit::resetUserSettingsRoles();
        comphelper::COKit::setActive(false);
    }

#if HAVE_FEATURE_QUICKJS
    // Take the extension proofreader out of the grammar checkers of the given languages and of
    // every configured locale (so that the proofreaders that a test registered check no paragraphs
    // of later tests):
    void removeExtensionProofreader(std::vector<OUString> names) {
        auto const context = comphelper::getProcessComponentContext();
        auto const manager = linguistic2::LinguServiceManager::create(context);
        uno::Reference<container::XNameAccess> const configured(
            comphelper::ConfigurationHelper::openConfig(
                context, u"org.openoffice.Office.Linguistic/ServiceManager/GrammarCheckerList"_ustr,
                comphelper::EConfigurationModes::ReadOnly),
            uno::UNO_QUERY_THROW);
        for (auto const & name: configured->getElementNames()) {
            names.push_back(name);
        }
        for (auto const & name: names) {
            auto const locale = LanguageTag::convertToLocale(name, false);
            std::vector<OUString> services;
            for (auto const & service: manager->getConfiguredServices(SN_GRAMMARCHECKER, locale)) {
                if (service != "cpo.desktop.ExtensionProofreader") {
                    services.push_back(service);
                }
            }
            manager->setConfiguredServices(
                SN_GRAMMARCHECKER, locale, comphelper::containerToSequence(services));
        }
    }
#endif

    std::unique_ptr<COKitDocumentImpl>
    loadDocImpl(const char* pName, COKitDocumentType eType);

private:
    std::unique_ptr<COKitDocumentImpl>
    loadDocImpl(const char* pName);

public:
    std::unique_ptr<COKitDocumentImpl>
    loadDocUrlImpl(const OUString& rFileURL, COKitDocumentType eType,
                   const cpo::uno::Sequence<beans::PropertyValue>& rExtraArgs = {});

    COKitDocumentImpl* loadDocUrl(const OUString& rFileURL, COKitDocumentType eType);
    COKitDocumentImpl* loadDoc(const char* pName, COKitDocumentType eType);
    COKitDocumentImpl* loadDoc(const char* pName)
    {
        return loadDoc(pName, getDocumentTypeFromName(pName));
    }

    void closeDoc(std::unique_ptr<COKitDocumentImpl>& loDocument);
    void closeDoc() { closeDoc(m_pDocument); }
    static void callback(COKitCallbackType eType, const char* pPayload, void* pData);
    void callbackImpl(COKitCallbackType eType, const char* pPayload);
    boost::property_tree::ptree postSaveAndReadResult(COKitDocumentImpl* pDocument,
                                                      const char* pArguments);
    boost::property_tree::ptree saveWithDispatch(SaveDispatch eDispatch);

    void testGetStyles();
    void testGetStylesSpreadsheet();
    void testGetStylesPresentation();
    void testExternalLinksDisabledWithHeldBackStyleSheet();
    void testGetStyleDisplayName();
    void testGetFonts();
    void testCreateView();
    void testGetPartPageRectangles();
    void testSearchCalc();
    void testPropertySettingOnFormulaBar();
    void testSearchTermReset();
    void testWriterShapePosSizeDialog();
    void testDialogsOfOneDocumentOnly();
    void testFormulaBarAcceptButton();
    void testSearchAllNotificationsCalc();
    void testPaintTile();
    void testSaveAs();
    void testSaveFailedReportsReason();
    void testSaveFromReadOnlyView();
    void testHybridPDFState();
    void testMasterDocumentState();
    void testSaveAsHybridPDF();
    void testExportDirectToPdfDottedName();
    void testSaveAsJsonOptions();
    void testSaveAsJsonOptionsWithPdfVersion();
    void testMasterDocument();
    void testMasterDocumentFlatExports();
    void testLinkedFiles();
    void testOriginalDocumentUrlOption();
    void testSaveAsCalc();
    void testPasteWriter();
    void testPasteWriterJPEG();
    void testClipboardMarkdownFlavor();
    void testPasteCalcPlainTextAsValue();
    void testPasteFromRemoteClipboard();
    void testPasteFromRemoteClipboardFallsBackToHtml();
    void testPasteInRemoteDocumentSendsNoRequestToAnotherHost();
    void testPasteInRemoteDocumentReachesItsOrigin();
    void testRemoteDocumentPastesNothingFromAnotherProgram();
    void testLocalDocumentReadsSharedClipboardWhileRemoteDocumentIsCurrent();
    void testRemoteDocumentPastesNoCopyFromAnotherDocument();
    void testRemoteDocumentPastesItsOwnCopy();
    void testPasteIntoRemoteDocumentLeavesThePlatformClipboard();
    void testOtherProgramReadsLocalCopyWhileRemoteDocumentIsCurrent();
    void testRemoteDocumentPastesFromAnotherProgramAfterPasteKey();
    void testPasteKeyInAnotherRemoteDocumentPastesNothing();
    void testRemoteDocumentHasNothingToPasteFromAnotherProgram();
    void testRemoteDocumentHasItsOwnCopyToPaste();
    void testRemoteDocumentHasAnotherProgramsCopyToPasteAfterPasteKey();
    void testInsertPagesInLocalDocumentReadsTheAddress();
    void testInsertPagesInRemoteDocumentSendsNoRequestToAnotherHost();
#if HAVE_FEATURE_QUICKJS
    void testScriptInLocalDocumentReadsTheAddress();
    void testScriptStopsAtItsTimeLimit();
    void testScriptInRemoteDocumentSendsNoRequestToAnotherHost();
    void testProofreaderChecksAllLocalDocuments();
    void testProofreaderKeepsTheFallbackGrammarCheckers();
    void testProofreaderInRemoteDocumentSendsNoRequestToAnotherHost();
#endif
    void testUndoWriter();
    void testDocumentFormat();
    void testFilterExtensions();
    void testRowColumnHeaders();
    void testHiddenRowHeaders();
    void testCellCursor();
    void testCommandResult();
    void testSaveDispatchThrows();
    void testSaveDispatchMissing();
    void testSaveDispatchSilent();
    void testSaveDispatchForwarding();
    void testWriterComments();
    void testTranslationProviders();
    void testThemeIcon();
    void testAutoCorrectListFromHost();
    void testSharedPresetThemes();
    void testUserSettingsPersistedCallback();
    void testUserSettingsPersistedOnlyForOwnerView();
    void testDictionaryStoredOnlyForOwnerView();
    void testSetAsDefaultTooltipForOtherUser();
    void testAutoCorrectDialogToggleColumns();
    void testAutoCorrectDialogOnlyOnce();
    void testSpecialCharactersGridSentOnce();
    void testAutoFilterListSentOnce();
    void testAutoFilterListSentInParts();
    void testSpecialCharactersGridOfOtherFontRedrawn();
    void testSpecialCharactersGridOfReopenedDialogRedrawn();
    void testAutoCorrectSettingsOnlyForOwner();
    void testAutoCorrectDialogWithoutOwner();
    void testAutoCorrectDialogOfClosedView();
    void testCustomPropertiesKeptByRemoveOfEmptyLine();
    void testAutoFormatToggleWithoutUserSettings();
    void testDictionaryWithoutUserSettings();
    void testDictionaryFollowsItsFile();
    void testUserDictionaryFolder();
    void testUserSettingsSetActiveDictionaries();
    void testBuiltInDictionariesFollowTheSettings();
    void testBuiltInDictionariesListed();
    void testCommentAuthorFromSession();
    void testCommentAuthorAnonymous();
    void testSheetOperations();
    void testSheetSelections();
    void testSheetDragDrop();
    void testContextMenuCalc();
    void testContextMenuWriter();
    void testNotificationCompression();
    void testTrackedChangeMoveNotification();
    void testForkedChildSendsOnlyItsOwnMessages();
    void testForkedChildDropsQueuedDialogMessages();
    void testForkedChildDropsPostedWork();
    void testPaintedAreaOutlivesTheLastView();
    void testVectorDeltaPushCoalescing();
    void testPresentationDrawnFromVectorsWhileAViewIs();
    void testWriterVectorDeltaPush();
    void testTileInvalidationCompression();
    void testPartInInvalidation();
    void testBinaryCallback();
    void testOmitInvalidate();
    void test2ViewsOmitInvalidate();
    void testPaintTileOmitInvalidate();
    void testCreateViewOmitInvalidate();
    void testInput();
    void testInputInPlaceSpreadsheet();
    void testCommandInPlaceSpreadsheet();
    void testTextCursorAtUnknownObjectInPresentation();
    void testTextCursorAfterTextEditEndedInPresentation();
    void testTextCursorWithoutTextEditInSpreadsheet();
    void testTextCursorAtUnknownObjectInWriterShape();
    void testRedlineWriter();
    void testRedlineCalc();
    void testPaintPartTile();
    void testPaintPartTileMasterPage();
    void testPaintPartTileKeepsTextEditCursor();
    void testPaintPartTileKeepsTextSelection();
    void testPaintPartTileThroughEditingViewKeepsTextSelection();
    void testPaintPartTileHidesGridOnOtherPart();
    void testPaintPartTileHidesGridOnActivePartPreview();
    void testPaintPartTileDifferentSchemes();
#if HAVE_MORE_FONTS
    void testGetFontSubset();
#endif
    void testCommentsWriter();
    void testCommentsCalc();
    void testCommentsImpress();
    void testCommentsImpressCrossDocument();
    void testDocSizeChangedCrossDocument();
    void testViewSelectionCrossDocument();
    void testAuthorFieldUpdateCrossDocument();
    void testCommentsCallbacksWriter();
    void testCommentsAddEditDeleteDraw();
    void testCommentsInReadOnlyMode();
    void testRedlinesInReadOnlyMode();
    void testCalcValidityDropdown();
    void testCalcValidityDropdownInReadonlyMode();
    void testRunMacro();
    void testExtractParameter();
    void testMissingFontsReportsOnlyAbsentFonts();
    void testGetSignatureState_NonSigned();
    void testGetSignatureState_Signed();
#if 0 // broken with system nss on RHEL 7
    void testInsertCertificate_DER_ODT();
    void testInsertCertificate_PEM_ODT();
    void testInsertCertificate_PEM_DOCX();
#endif
#if !MPL_HAVE_SUBSET
    void testSignDocument_PEM_PDF();
#endif
    void testTextSelectionHandles();
    void testComplexSelection();
    void testSpellcheckerMultiView();
    void testDialogPaste();
    void testCalcSaveAs();
    void testControlState();
    void testMetricField();
    void testMultiDocuments();
    void testJumpCursor();
    void testRenderSearchResult_WriterNode();
    void testRenderSearchResult_CommonNode();
    void testNoDuplicateTableSelection();
    void testMultiViewTableSelection();
    void testColorPaletteCallback();
    void testColorPaletteCallbackTwoViewsJoin();
    void testTableContextOnLoad();
    void testNotebookbarAfterViewClosedEarly();
    void testGetInsertableFileWildcards();
    void testInsertFiles();
    void testObjectCommandsLeaveAReadOnlyViewAlone();
    void testShapePointMovesTheCopyWhileADragRuns();
    void testMappingMovesTheCopyWhileADragRuns();
    void testCornerRadiusMovesTheCopyWhileADragRuns();
    void testCopyOfAConnectorStaysTied();
    void testWhatCombineAndSplitMakeIsSelected();
    void testObjectCommandsKeepTheObjectsProtection();
    void testTurnIn3D();
    void testTurnIn3DMovesTheInnerScene();
    void testTurnedShapeCanBeSheared();
    void testTurnIn3DDuringADragChangesTheCopy();
    void testTurningADiagramCanBeUndone();
    void testSelectionTextFollowsTheTextEdit();
    void testObjectPathCommands();
    void testLocalCellCursorViewOption();
    void testConvertObjects();
    void testDeleteObjects();
    void testSelectObjectsEndsTheTextEdit();
    void testSelectObjectsEndsTheTextEditInCalc();
    void testObjectGluePointCommands();

    CPPUNIT_TEST_SUITE(DesktopKitTest);
    CPPUNIT_TEST(testGetStyles);
    CPPUNIT_TEST(testGetStylesSpreadsheet);
    CPPUNIT_TEST(testGetStylesPresentation);
    CPPUNIT_TEST(testExternalLinksDisabledWithHeldBackStyleSheet);
    CPPUNIT_TEST(testGetStyleDisplayName);
    CPPUNIT_TEST(testGetFonts);
    CPPUNIT_TEST(testCreateView);
    CPPUNIT_TEST(testGetPartPageRectangles);
    CPPUNIT_TEST(testSearchCalc);
    CPPUNIT_TEST(testPropertySettingOnFormulaBar);
    CPPUNIT_TEST(testSearchTermReset);
    CPPUNIT_TEST(testWriterShapePosSizeDialog);
    CPPUNIT_TEST(testDialogsOfOneDocumentOnly);
    CPPUNIT_TEST(testFormulaBarAcceptButton);
    CPPUNIT_TEST(testSearchAllNotificationsCalc);
    CPPUNIT_TEST(testPaintTile);
    CPPUNIT_TEST(testSaveAs);
    CPPUNIT_TEST(testSaveFailedReportsReason);
    CPPUNIT_TEST(testSaveFromReadOnlyView);
    CPPUNIT_TEST(testHybridPDFState);
    CPPUNIT_TEST(testMasterDocumentState);
    CPPUNIT_TEST(testSaveAsHybridPDF);
    CPPUNIT_TEST(testExportDirectToPdfDottedName);
    CPPUNIT_TEST(testSaveAsJsonOptions);
    CPPUNIT_TEST(testSaveAsJsonOptionsWithPdfVersion);
    CPPUNIT_TEST(testMasterDocument);
    CPPUNIT_TEST(testMasterDocumentFlatExports);
    CPPUNIT_TEST(testLinkedFiles);
    CPPUNIT_TEST(testOriginalDocumentUrlOption);
    CPPUNIT_TEST(testSaveAsCalc);
    CPPUNIT_TEST(testPasteWriter);
    CPPUNIT_TEST(testPasteWriterJPEG);
    CPPUNIT_TEST(testClipboardMarkdownFlavor);
    CPPUNIT_TEST(testPasteCalcPlainTextAsValue);
    CPPUNIT_TEST(testPasteFromRemoteClipboard);
    CPPUNIT_TEST(testPasteFromRemoteClipboardFallsBackToHtml);
    CPPUNIT_TEST(testPasteInRemoteDocumentSendsNoRequestToAnotherHost);
    CPPUNIT_TEST(testPasteInRemoteDocumentReachesItsOrigin);
    CPPUNIT_TEST(testRemoteDocumentPastesNothingFromAnotherProgram);
    CPPUNIT_TEST(testLocalDocumentReadsSharedClipboardWhileRemoteDocumentIsCurrent);
    CPPUNIT_TEST(testRemoteDocumentPastesNoCopyFromAnotherDocument);
    CPPUNIT_TEST(testRemoteDocumentPastesItsOwnCopy);
    CPPUNIT_TEST(testPasteIntoRemoteDocumentLeavesThePlatformClipboard);
    CPPUNIT_TEST(testOtherProgramReadsLocalCopyWhileRemoteDocumentIsCurrent);
    CPPUNIT_TEST(testRemoteDocumentPastesFromAnotherProgramAfterPasteKey);
    CPPUNIT_TEST(testPasteKeyInAnotherRemoteDocumentPastesNothing);
    CPPUNIT_TEST(testRemoteDocumentHasNothingToPasteFromAnotherProgram);
    CPPUNIT_TEST(testRemoteDocumentHasItsOwnCopyToPaste);
    CPPUNIT_TEST(testRemoteDocumentHasAnotherProgramsCopyToPasteAfterPasteKey);
    CPPUNIT_TEST(testInsertPagesInLocalDocumentReadsTheAddress);
    CPPUNIT_TEST(testInsertPagesInRemoteDocumentSendsNoRequestToAnotherHost);
#if HAVE_FEATURE_QUICKJS
    CPPUNIT_TEST(testScriptInLocalDocumentReadsTheAddress);
    CPPUNIT_TEST(testScriptStopsAtItsTimeLimit);
    CPPUNIT_TEST(testScriptInRemoteDocumentSendsNoRequestToAnotherHost);
    CPPUNIT_TEST(testProofreaderChecksAllLocalDocuments);
    CPPUNIT_TEST(testProofreaderKeepsTheFallbackGrammarCheckers);
    CPPUNIT_TEST(testProofreaderInRemoteDocumentSendsNoRequestToAnotherHost);
#endif
    CPPUNIT_TEST(testUndoWriter);
    CPPUNIT_TEST(testDocumentFormat);
    CPPUNIT_TEST(testFilterExtensions);
    CPPUNIT_TEST(testRowColumnHeaders);
    CPPUNIT_TEST(testHiddenRowHeaders);
    CPPUNIT_TEST(testCellCursor);
    CPPUNIT_TEST(testCommandResult);
    CPPUNIT_TEST(testSaveDispatchThrows);
    CPPUNIT_TEST(testSaveDispatchMissing);
    CPPUNIT_TEST(testSaveDispatchSilent);
    CPPUNIT_TEST(testSaveDispatchForwarding);
    CPPUNIT_TEST(testWriterComments);
    CPPUNIT_TEST(testTranslationProviders);
    CPPUNIT_TEST(testThemeIcon);
    CPPUNIT_TEST(testAutoCorrectListFromHost);
    CPPUNIT_TEST(testSharedPresetThemes);
    CPPUNIT_TEST(testUserSettingsPersistedCallback);
    CPPUNIT_TEST(testUserSettingsPersistedOnlyForOwnerView);
    CPPUNIT_TEST(testDictionaryStoredOnlyForOwnerView);
    CPPUNIT_TEST(testSetAsDefaultTooltipForOtherUser);
    CPPUNIT_TEST(testAutoCorrectDialogToggleColumns);
    CPPUNIT_TEST(testAutoCorrectDialogOnlyOnce);
    CPPUNIT_TEST(testSpecialCharactersGridSentOnce);
    CPPUNIT_TEST(testAutoFilterListSentOnce);
    CPPUNIT_TEST(testAutoFilterListSentInParts);
    CPPUNIT_TEST(testSpecialCharactersGridOfOtherFontRedrawn);
    CPPUNIT_TEST(testSpecialCharactersGridOfReopenedDialogRedrawn);
    CPPUNIT_TEST(testAutoCorrectSettingsOnlyForOwner);
    CPPUNIT_TEST(testAutoCorrectDialogWithoutOwner);
    CPPUNIT_TEST(testAutoCorrectDialogOfClosedView);
    CPPUNIT_TEST(testCustomPropertiesKeptByRemoveOfEmptyLine);
    CPPUNIT_TEST(testAutoFormatToggleWithoutUserSettings);
    CPPUNIT_TEST(testDictionaryWithoutUserSettings);
    CPPUNIT_TEST(testDictionaryFollowsItsFile);
    CPPUNIT_TEST(testUserDictionaryFolder);
    CPPUNIT_TEST(testUserSettingsSetActiveDictionaries);
    CPPUNIT_TEST(testBuiltInDictionariesFollowTheSettings);
    CPPUNIT_TEST(testBuiltInDictionariesListed);
    CPPUNIT_TEST(testCommentAuthorFromSession);
    CPPUNIT_TEST(testCommentAuthorAnonymous);
    CPPUNIT_TEST(testSheetOperations);
    CPPUNIT_TEST(testSheetSelections);
    CPPUNIT_TEST(testSheetDragDrop);
    CPPUNIT_TEST(testContextMenuCalc);
    CPPUNIT_TEST(testContextMenuWriter);
    CPPUNIT_TEST(testNotificationCompression);
    CPPUNIT_TEST(testTrackedChangeMoveNotification);
    CPPUNIT_TEST(testForkedChildSendsOnlyItsOwnMessages);
    CPPUNIT_TEST(testForkedChildDropsQueuedDialogMessages);
    CPPUNIT_TEST(testForkedChildDropsPostedWork);
    CPPUNIT_TEST(testPaintedAreaOutlivesTheLastView);
    CPPUNIT_TEST(testVectorDeltaPushCoalescing);
    CPPUNIT_TEST(testPresentationDrawnFromVectorsWhileAViewIs);
    CPPUNIT_TEST(testWriterVectorDeltaPush);
    CPPUNIT_TEST(testTileInvalidationCompression);
    CPPUNIT_TEST(testPartInInvalidation);
    CPPUNIT_TEST(testBinaryCallback);
    CPPUNIT_TEST(testOmitInvalidate);
    CPPUNIT_TEST(test2ViewsOmitInvalidate);
    CPPUNIT_TEST(testPaintTileOmitInvalidate);
    CPPUNIT_TEST(testCreateViewOmitInvalidate);
    CPPUNIT_TEST(testInput);
    CPPUNIT_TEST(testInputInPlaceSpreadsheet);
    CPPUNIT_TEST(testCommandInPlaceSpreadsheet);
    CPPUNIT_TEST(testTextCursorAtUnknownObjectInPresentation);
    CPPUNIT_TEST(testTextCursorAfterTextEditEndedInPresentation);
    CPPUNIT_TEST(testTextCursorWithoutTextEditInSpreadsheet);
    CPPUNIT_TEST(testTextCursorAtUnknownObjectInWriterShape);
    CPPUNIT_TEST(testRedlineWriter);
    CPPUNIT_TEST(testRedlineCalc);
    CPPUNIT_TEST(testPaintPartTile);
    CPPUNIT_TEST(testPaintPartTileMasterPage);
    CPPUNIT_TEST(testPaintPartTileKeepsTextEditCursor);
    CPPUNIT_TEST(testPaintPartTileKeepsTextSelection);
    CPPUNIT_TEST(testPaintPartTileThroughEditingViewKeepsTextSelection);
    CPPUNIT_TEST(testPaintPartTileHidesGridOnOtherPart);
    CPPUNIT_TEST(testPaintPartTileHidesGridOnActivePartPreview);
    CPPUNIT_TEST(testPaintPartTileDifferentSchemes);
#if HAVE_MORE_FONTS
    CPPUNIT_TEST(testGetFontSubset);
#endif
    CPPUNIT_TEST(testCommentsWriter);
    CPPUNIT_TEST(testCommentsCalc);
    CPPUNIT_TEST(testCommentsImpress);
    CPPUNIT_TEST(testCommentsImpressCrossDocument);
    CPPUNIT_TEST(testDocSizeChangedCrossDocument);
    CPPUNIT_TEST(testViewSelectionCrossDocument);
    CPPUNIT_TEST(testAuthorFieldUpdateCrossDocument);
    CPPUNIT_TEST(testCommentsCallbacksWriter);
    CPPUNIT_TEST(testCommentsAddEditDeleteDraw);
    CPPUNIT_TEST(testCommentsInReadOnlyMode);
    CPPUNIT_TEST(testRedlinesInReadOnlyMode);
    CPPUNIT_TEST(testCalcValidityDropdown);
    CPPUNIT_TEST(testCalcValidityDropdownInReadonlyMode);
    CPPUNIT_TEST(testRunMacro);
    CPPUNIT_TEST(testExtractParameter);
    CPPUNIT_TEST(testMissingFontsReportsOnlyAbsentFonts);
    CPPUNIT_TEST(testGetSignatureState_Signed);
    CPPUNIT_TEST(testGetSignatureState_NonSigned);
#if !MPL_HAVE_SUBSET
#if 0 // broken with system nss on RHEL 7
    CPPUNIT_TEST(testInsertCertificate_DER_ODT);
    CPPUNIT_TEST(testInsertCertificate_PEM_ODT);
    CPPUNIT_TEST(testInsertCertificate_PEM_DOCX);
#endif
    CPPUNIT_TEST(testSignDocument_PEM_PDF);
#endif
    CPPUNIT_TEST(testTextSelectionHandles);
    CPPUNIT_TEST(testComplexSelection);
    CPPUNIT_TEST(testSpellcheckerMultiView);
    CPPUNIT_TEST(testDialogPaste);
    CPPUNIT_TEST(testCalcSaveAs);
    CPPUNIT_TEST(testControlState);
    CPPUNIT_TEST(testMetricField);
    CPPUNIT_TEST(testMultiDocuments);
    CPPUNIT_TEST(testJumpCursor);
    CPPUNIT_TEST(testRenderSearchResult_WriterNode);
    CPPUNIT_TEST(testRenderSearchResult_CommonNode);
    CPPUNIT_TEST(testNoDuplicateTableSelection);
    CPPUNIT_TEST(testMultiViewTableSelection);
    CPPUNIT_TEST(testColorPaletteCallback);
    CPPUNIT_TEST(testColorPaletteCallbackTwoViewsJoin);
    CPPUNIT_TEST(testTableContextOnLoad);
    CPPUNIT_TEST(testNotebookbarAfterViewClosedEarly);
    CPPUNIT_TEST(testGetInsertableFileWildcards);
    CPPUNIT_TEST(testInsertFiles);
    CPPUNIT_TEST(testObjectCommandsLeaveAReadOnlyViewAlone);
    CPPUNIT_TEST(testShapePointMovesTheCopyWhileADragRuns);
    CPPUNIT_TEST(testMappingMovesTheCopyWhileADragRuns);
    CPPUNIT_TEST(testCornerRadiusMovesTheCopyWhileADragRuns);
    CPPUNIT_TEST(testCopyOfAConnectorStaysTied);
    CPPUNIT_TEST(testWhatCombineAndSplitMakeIsSelected);
    CPPUNIT_TEST(testObjectCommandsKeepTheObjectsProtection);
    CPPUNIT_TEST(testTurnIn3D);
    CPPUNIT_TEST(testTurnIn3DMovesTheInnerScene);
    CPPUNIT_TEST(testTurnedShapeCanBeSheared);
    CPPUNIT_TEST(testTurnIn3DDuringADragChangesTheCopy);
    CPPUNIT_TEST(testTurningADiagramCanBeUndone);
    CPPUNIT_TEST(testSelectionTextFollowsTheTextEdit);
    CPPUNIT_TEST(testObjectPathCommands);
    CPPUNIT_TEST(testLocalCellCursorViewOption);
    CPPUNIT_TEST(testConvertObjects);
    CPPUNIT_TEST(testDeleteObjects);
    CPPUNIT_TEST(testSelectObjectsEndsTheTextEdit);
    CPPUNIT_TEST(testSelectObjectsEndsTheTextEditInCalc);
    CPPUNIT_TEST(testObjectGluePointCommands);
    CPPUNIT_TEST_SUITE_END();

    OString m_aTextSelection;
    OString m_aTextSelectionStart;
    OString m_aTextSelectionEnd;
    std::vector<OString> m_aSearchResultSelection;
    std::vector<int> m_aSearchResultPart;
    int m_nSelectionBeforeSearchResult;
    int m_nSelectionAfterSearchResult;

    // for testCommandResult
    osl::Condition m_aCommandResultCondition;
    OString m_aCommandResult;

    // for testModifiedStatus
    osl::Condition m_aStateChangedCondition;
    bool m_bModified;
    int m_nTrackChanges;

    // for testSelectionTextFollowsTheTextEdit, every text of the selection, in the order it came
    std::vector<OString> m_aSelectionTexts;

    // for testContextMenu{Calc, Writer}
    osl::Condition m_aContextMenuCondition;
    boost::property_tree::ptree m_aContextMenuResult;

    std::unique_ptr<COKitDocumentImpl> m_pDocument;
};

DesktopKitTest::~DesktopKitTest()
{
#if USE_TLS_NSS
    NSS_Shutdown();
#endif
}

static Control* GetFocusControl(vcl::Window const * pParent)
{
    sal_uInt16 nChildren = pParent->GetChildCount();
    for (sal_uInt16 nChild = 0; nChild < nChildren; ++nChild)
    {
        vcl::Window* pChild = pParent->GetChild( nChild );
        Control* pCtrl = dynamic_cast<Control*>(pChild);
        if (pCtrl && pCtrl->HasControlFocus())
            return pCtrl;

        Control* pSubCtrl = GetFocusControl( pChild );
        if (pSubCtrl)
            return pSubCtrl;
    }
    return nullptr;
}

std::unique_ptr<COKitDocumentImpl>
DesktopKitTest::loadDocUrlImpl(const OUString& rFileURL, COKitDocumentType eType,
                               const cpo::uno::Sequence<beans::PropertyValue>& rExtraArgs)
{
    OUString aService;
    switch (eType)
    {
    case COKitDocumentType::TEXT:
        if (rFileURL.endsWithIgnoreAsciiCase(".odm"))
            aService = u"com.sun.star.text.GlobalDocument"_ustr;
        else
            aService = u"com.sun.star.text.TextDocument"_ustr;
        break;
    case COKitDocumentType::SPREADSHEET:
        aService = u"com.sun.star.sheet.SpreadsheetDocument"_ustr;
        break;
    case COKitDocumentType::PRESENTATION:
        aService = u"com.sun.star.presentation.PresentationDocument"_ustr;
        break;
    default:
        CPPUNIT_ASSERT(false);
        break;
    }

    static int nDocumentIdCounter = 0;
    comphelper::COKit::setDocId(ViewShellDocId(nDocumentIdCounter));
    mxComponent = loadFromDesktop(rFileURL, aService, rExtraArgs);

    std::unique_ptr<COKitDocumentImpl> pDocument(new COKitDocumentImpl(mxComponent, nDocumentIdCounter));
    ++nDocumentIdCounter;

    return pDocument;
}

std::unique_ptr<COKitDocumentImpl>
DesktopKitTest::loadDocImpl(const char* pName, COKitDocumentType eType)
{
    OUString aFileURL = createFileURL(OUString::createFromAscii(pName));
    return loadDocUrlImpl(aFileURL, eType);
}

std::unique_ptr<COKitDocumentImpl>
DesktopKitTest::loadDocImpl(const char* pName)
{
    return loadDocImpl(pName, getDocumentTypeFromName(pName));
}

COKitDocumentImpl* DesktopKitTest::loadDocUrl(const OUString& rFileURL, COKitDocumentType eType)
{
    m_pDocument = loadDocUrlImpl(rFileURL, eType);
    return m_pDocument.get();
}

COKitDocumentImpl* DesktopKitTest::loadDoc(const char* pName, COKitDocumentType eType)
{
    m_pDocument = loadDocImpl(pName, eType);
    return m_pDocument.get();
}

void DesktopKitTest::closeDoc(std::unique_ptr<COKitDocumentImpl>& pDocument)
{
    if (pDocument)
    {
        pDocument->registerCallback(nullptr, nullptr);
        pDocument.reset();
    }

    if (mxComponent.is())
    {
        cpo::uno::Reference<util::XCloseable> xCloseable(mxComponent, cpo::uno::UNO_QUERY_THROW);
        xCloseable->close(false);
        mxComponent.clear();
    }
}

void DesktopKitTest::callback(COKitCallbackType eType, const char* pPayload, void* pData)
{
    static_cast<DesktopKitTest*>(pData)->callbackImpl(eType, pPayload);
}

void DesktopKitTest::callbackImpl(COKitCallbackType eType, const char* pPayload)
{
    switch (eType)
    {
    case COKitCallbackType::TEXT_SELECTION:
    {
        m_aTextSelection = OString(pPayload);
        if (m_aSearchResultSelection.empty())
            ++m_nSelectionBeforeSearchResult;
        else
            ++m_nSelectionAfterSearchResult;
    }
    break;
    case COKitCallbackType::TEXT_SELECTION_START:
        m_aTextSelectionStart = OString(pPayload);
    break;
    case COKitCallbackType::TEXT_SELECTION_END:
        m_aTextSelectionEnd = OString(pPayload);
    break;
    case COKitCallbackType::SEARCH_RESULT_SELECTION:
    {
        m_aSearchResultSelection.clear();
        boost::property_tree::ptree aTree;
        std::stringstream aStream(pPayload);
        boost::property_tree::read_json(aStream, aTree);
        for (const boost::property_tree::ptree::value_type& rValue : aTree.get_child("searchResultSelection"))
        {
            m_aSearchResultSelection.emplace_back(rValue.second.get<std::string>("rectangles").c_str());
            m_aSearchResultPart.push_back(std::atoi(rValue.second.get<std::string>("part").c_str()));
        }
    }
    break;
    case COKitCallbackType::UNO_COMMAND_RESULT:
    {
        m_aCommandResult = OString(pPayload);
        m_aCommandResultCondition.set();
    }
    break;
    case COKitCallbackType::STATE_CHANGED:
    {
        OString aPayload(pPayload);
        OString aPrefix(".uno:ModifiedStatus="_ostr);
        if (aPayload.startsWith(aPrefix))
        {
            m_bModified = aPayload.copy(aPrefix.getLength()).toBoolean();
            m_aStateChangedCondition.set();
        }
        else if (aPayload.startsWith(".uno:TrackChanges=") && aPayload.endsWith("=true"))
            ++m_nTrackChanges;
        else if (aPayload.startsWith(".uno:Context="))
            m_aSelectionTexts.push_back(aPayload.copy(std::string_view(".uno:Context=").size()));
    }
    break;
    case COKitCallbackType::CONTEXT_MENU:
    {
        m_aContextMenuResult.clear();
        std::stringstream aStream(pPayload);
        boost::property_tree::read_json(aStream, m_aContextMenuResult);
        m_aContextMenuCondition.set();
    }
    break;
    default:
    break;
    }
}

void DesktopKitTest::testGetStyles()
{
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    boost::property_tree::ptree aTree;
    std::string aJSON = pDocument->getCommandValues(".uno:StyleApply");
    std::stringstream aStream(aJSON);
    boost::property_tree::read_json(aStream, aTree);
    CPPUNIT_ASSERT( !aTree.empty() );
    CPPUNIT_ASSERT_EQUAL( std::string(".uno:StyleApply"), aTree.get_child("commandName").get_value<std::string>()  );

    boost::property_tree::ptree aValues = aTree.get_child("commandValues");
    CPPUNIT_ASSERT( !aValues.empty() );
    // A text document lists its paragraph styles, the page styles that have a header or a footer,
    // and the commands, in this order.
    std::string aFamilies;
    for (const auto& rPair : aValues)
    {
        CPPUNIT_ASSERT( !rPair.second.empty());
        aFamilies += rPair.first + " ";
    }
    CPPUNIT_ASSERT_EQUAL(std::string("ParagraphStyles HeaderFooter Commands "), aFamilies);

    // The 7 default styles come first, by their programmatic name.
    const boost::property_tree::ptree& rParagraph = aValues.get_child("ParagraphStyles");
    CPPUNIT_ASSERT_EQUAL(std::string("Text body"),
                         rParagraph.begin()->second.get<std::string>("id"));
}

namespace
{
/// The commandName of a .uno:StyleApply answer, and the names of its lists, sorted and
/// separated by spaces.
std::pair<std::string, std::string> getStyleLists(COKitDocumentImpl* pDocument)
{
    boost::property_tree::ptree aTree;
    std::stringstream aStream(pDocument->getCommandValues(".uno:StyleApply"));
    boost::property_tree::read_json(aStream, aTree);
    std::set<std::string> aNames;
    for (const auto& rPair : aTree.get_child("commandValues"))
        aNames.insert(rPair.first);
    std::string aLists;
    for (const auto& rName : aNames)
        aLists += (aLists.empty() ? "" : " ") + rName;
    return { aTree.get<std::string>("commandName"), aLists };
}
}

void DesktopKitTest::testGetStylesSpreadsheet()
{
    COKitDocumentImpl* pDocument = loadDoc("search.ods");
    const auto [aCommandName, aLists] = getStyleLists(pDocument);
    CPPUNIT_ASSERT_EQUAL(std::string(".uno:StyleApply"), aCommandName);
    // The cell styles, the page styles that have a header or a footer, and the commands.
    CPPUNIT_ASSERT_EQUAL(std::string("CellStyles Commands HeaderFooter"), aLists);
}

void DesktopKitTest::testExternalLinksDisabledWithHeldBackStyleSheet()
{
    // Given an HTML document that links a style sheet, loaded with links updated on request:
    COKitDocumentImpl* pDocument = loadDoc("linked-style-sheet.html", COKitDocumentType::TEXT);

    // Then the document offers its links, because the style sheet waits for them:
    boost::property_tree::ptree aTree;
    std::stringstream aStream(pDocument->getCommandValues(".uno:ExternalLinksDisabled"));
    boost::property_tree::read_json(aStream, aTree);
    CPPUNIT_ASSERT(aTree.get<bool>("disabled"));

    // And once the user allows link updates, nothing is left to offer:
    SfxObjectShell::GetShellFromComponent(pDocument->mxComponent)->AllowLinkUpdate();
    aTree.clear();
    std::stringstream aStreamAfter(pDocument->getCommandValues(".uno:ExternalLinksDisabled"));
    boost::property_tree::read_json(aStreamAfter, aTree);
    CPPUNIT_ASSERT(!aTree.get<bool>("disabled"));
}

void DesktopKitTest::testGetStylesPresentation()
{
    COKitDocumentImpl* pDocument = loadDoc("blank_presentation.odp");
    const auto [aCommandName, aLists] = getStyleLists(pDocument);
    CPPUNIT_ASSERT_EQUAL(std::string(".uno:StyleApply"), aCommandName);
    // No style family, and no page styles either: only the commands.
    CPPUNIT_ASSERT_EQUAL(std::string("Commands"), aLists);
}

void DesktopKitTest::testGetStyleDisplayName()
{
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    uno::Reference<style::XStyleFamiliesSupplier> xSupplier(pDocument->mxComponent,
                                                            uno::UNO_QUERY_THROW);
    uno::Reference<container::XNameAccess> xFamilies = xSupplier->getStyleFamilies();

    // A paragraph style is listed under its DisplayName.
    uno::Reference<container::XNameAccess> xParagraphStyles(
        xFamilies->getByName(u"ParagraphStyles"_ustr), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xStandard(xParagraphStyles->getByName(u"Standard"_ustr),
                                                  uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"Default Paragraph Style"_ustr,
                         desktop::getStyleDisplayName(xStandard, u"Standard"_ustr));

    // A table style added to the document is listed under its DisplayName. A cell style of
    // Writer has no DisplayName and is listed under its own name. A new document lists no cell
    // style, so the test adds the ones it checks.
    uno::Reference<container::XNameAccess> xCellStyles(xFamilies->getByName(u"CellStyles"_ustr),
                                                       uno::UNO_QUERY_THROW);
    uno::Reference<lang::XMultiServiceFactory> xFactory(pDocument->mxComponent,
                                                        uno::UNO_QUERY_THROW);
    uno::Reference<container::XNameAccess> xNewTableStyle(
        xFactory->createInstance(u"com.sun.star.style.TableStyle"_ustr), uno::UNO_QUERY_THROW);
    uno::Reference<container::XNameContainer> xTableStyles(
        xFamilies->getByName(u"TableStyles"_ustr), uno::UNO_QUERY_THROW);
    xTableStyles->insertByName(u"Test Table Style"_ustr, uno::Any(xNewTableStyle));
    uno::Reference<beans::XPropertySet> xNewTableStyleProps(xNewTableStyle, uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(
        u"Test Table Style"_ustr,
        desktop::getStyleDisplayName(xNewTableStyleProps, u"Test Table Style"_ustr));

    // The first-row cell of the table style is listed in the cell styles as "Test Table Style.1".
    uno::Reference<beans::XPropertySet> xNewTableCell(
        xCellStyles->getByName(u"Test Table Style.1"_ustr), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT(!xNewTableCell->getPropertySetInfo()->hasPropertyByName(u"DisplayName"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"Test Table Style.1"_ustr,
                         desktop::getStyleDisplayName(xNewTableCell, u"Test Table Style.1"_ustr));

    uno::Reference<beans::XPropertySet> xNewCellStyle(
        xFactory->createInstance(u"com.sun.star.style.CellStyle"_ustr), uno::UNO_QUERY_THROW);
    uno::Reference<container::XNameContainer> xCellStyleContainer(xCellStyles,
                                                                  uno::UNO_QUERY_THROW);
    xCellStyleContainer->insertByName(u"Test Cell Style"_ustr, uno::Any(xNewCellStyle));
    CPPUNIT_ASSERT_EQUAL(u"Test Cell Style"_ustr,
                         desktop::getStyleDisplayName(xNewCellStyle, u"Test Cell Style"_ustr));
}

void DesktopKitTest::testGetFonts()
{
    COKitDocumentImpl* pDocument = loadDoc("blank_presentation.odp");
    boost::property_tree::ptree aTree;
    std::string aJSON = pDocument->getCommandValues(".uno:CharFontName");
    std::stringstream aStream(aJSON);
    boost::property_tree::read_json(aStream, aTree);
    CPPUNIT_ASSERT( !aTree.empty() );
    CPPUNIT_ASSERT_EQUAL( std::string(".uno:CharFontName"), aTree.get_child("commandName").get_value<std::string>() );

    boost::property_tree::ptree aValues = aTree.get_child("commandValues");
    CPPUNIT_ASSERT( !aValues.empty() );
    for (const auto& rPair : aValues)
    {
        // check that we have font sizes available for each font
        CPPUNIT_ASSERT( !rPair.second.empty());

        // each font lists the standard sizes in points, half points included
        std::vector<std::string> aSizes;
        for (const auto& rSize : rPair.second)
            aSizes.push_back(rSize.second.get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(std::string("6"), aSizes.front());
        CPPUNIT_ASSERT(std::find(aSizes.begin(), aSizes.end(), "10.5") != aSizes.end());
    }
}

void DesktopKitTest::testCreateView()
{
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    CPPUNIT_ASSERT_EQUAL(1, pDocument->getViewsCount());

    int nId0 = pDocument->getView();
    int nId1 = pDocument->createView();
    CPPUNIT_ASSERT_EQUAL(2, pDocument->getViewsCount());

    // Test getViewIds().
    const std::vector<int> aViewIds = pDocument->getViewIds();
    CPPUNIT_ASSERT_EQUAL(size_t(2), aViewIds.size());
    // The expectation is that the most recently used shell is at the start
    CPPUNIT_ASSERT_EQUAL(nId1, aViewIds[0]);
    CPPUNIT_ASSERT_EQUAL(nId0, aViewIds[1]);

    // Make sure the created view is the active one, then switch to the old
    // one.
    CPPUNIT_ASSERT_EQUAL(nId1, pDocument->getView());
    pDocument->setView(nId0);
    CPPUNIT_ASSERT_EQUAL(nId0, pDocument->getView());

    pDocument->destroyView(nId1);
    CPPUNIT_ASSERT_EQUAL(1, pDocument->getViewsCount());
}

void DesktopKitTest::testGetPartPageRectangles()
{
    // Test that we get as many page rectangles as expected: blank document is
    // one page.
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    std::string pRectangles = pDocument->getWriterPageRectangles();
    OUString sRectangles = OUString::fromUtf8(pRectangles);

    std::vector<OUString> aRectangles;
    sal_Int32 nIndex = 0;
    do
    {
        OUString aRectangle = sRectangles.getToken(0, ';', nIndex);
        if (!aRectangle.isEmpty())
            aRectangles.push_back(aRectangle);
    }
    while (nIndex >= 0);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), aRectangles.size());
}

void DesktopKitTest::testSearchCalc()
{
    COKitImpl aOffice;
    COKitDocumentImpl* pDocument = loadDoc("search.ods");
    pDocument->initializeForRendering(nullptr);
    pDocument->registerCallback(&DesktopKitTest::callback, this);

    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues(comphelper::InitPropertySequence(
    {
        {u"SearchItem.SearchString"_ustr, cpo::uno::Any(u"foo"_ustr)},
        {u"SearchItem.Backward"_ustr, cpo::uno::Any(false)},
        {u"SearchItem.Command"_ustr, cpo::uno::Any(static_cast<sal_uInt16>(SvxSearchCmd::FIND_ALL))},
    }));
    dispatchCommand(mxComponent, u".uno:ExecuteSearch"_ustr, aPropertyValues);

    std::vector<OString> aSelections;
    sal_Int32 nIndex = 0;
    do
    {
        OString aToken = m_aTextSelection.getToken(0, ';', nIndex);
        aSelections.push_back(aToken);
    } while (nIndex >= 0);
    // This was 1, find-all only found one match.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), aSelections.size());
    // Make sure that we get exactly as many rectangle lists as matches.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), m_aSearchResultSelection.size());
    // Result is on the first sheet.
    CPPUNIT_ASSERT_EQUAL(0, m_aSearchResultPart[0]);
}

void DesktopKitTest::testSearchAllNotificationsCalc()
{
    COKitImpl aOffice;
    COKitDocumentImpl* pDocument = loadDoc("search.ods");
    pDocument->initializeForRendering(nullptr);
    pDocument->registerCallback(&DesktopKitTest::callback, this);

    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues(comphelper::InitPropertySequence(
    {
        {u"SearchItem.SearchString"_ustr, cpo::uno::Any(u"foo"_ustr)},
        {u"SearchItem.Backward"_ustr, cpo::uno::Any(false)},
        {u"SearchItem.Command"_ustr, cpo::uno::Any(static_cast<sal_uInt16>(SvxSearchCmd::FIND_ALL))},
    }));
    dispatchCommand(mxComponent, u".uno:ExecuteSearch"_ustr, aPropertyValues);

    // This was 1, make sure that we get no notifications about selection changes during search.
    CPPUNIT_ASSERT_EQUAL(0, m_nSelectionBeforeSearchResult);
    // But we do get the selection afterwards.
    CPPUNIT_ASSERT(m_nSelectionAfterSearchResult > 0);
}

void DesktopKitTest::testPaintTile()
{
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    int nCanvasWidth = 100;
    int nCanvasHeight = 300;
    sal_Int32 nStride = cairo_format_stride_for_width(CAIRO_FORMAT_ARGB32, nCanvasWidth);
    std::vector<unsigned char> aBuffer(nStride * nCanvasHeight);
    int nTilePosX = 0;
    int nTilePosY = 0;
    int nTileWidth = 1000;
    int nTileHeight = 3000;

    // This used to crash: paintTile() implementation did not handle
    // nCanvasWidth != nCanvasHeight correctly, as usually both are just always
    // 256.
    pDocument->paintTile(aBuffer, nCanvasWidth, nCanvasHeight, nTilePosX, nTilePosY, nTileWidth, nTileHeight);

    // This crashed in OutputDevice::DrawDeviceAlphaBitmap().
    nCanvasWidth = 200;
    nCanvasHeight = 200;
    nTileWidth = 4000;
    nTileHeight = 4000;
    aBuffer.resize(nCanvasWidth * nCanvasHeight * 4);
    pDocument->paintTile(aBuffer, nCanvasWidth, nCanvasHeight, nTilePosX, nTilePosY, nTileWidth, nTileHeight);
}

void DesktopKitTest::testSaveAs()
{
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    CPPUNIT_ASSERT(pDocument->saveAs(maTempFile.GetURL().toUtf8().getStr(), "png", nullptr));
}

boost::property_tree::ptree DesktopKitTest::postSaveAndReadResult(COKitDocumentImpl* pDocument,
                                                                   const char* pArguments)
{
    TimeValue aTimeValue = { 5, 0 };
    m_aCommandResult.clear();
    m_aCommandResultCondition.reset();
    pDocument->postUnoCommand(".uno:Save", pArguments, true);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(osl::Condition::result_ok, m_aCommandResultCondition.wait(aTimeValue));

    CPPUNIT_ASSERT(!m_aCommandResult.isEmpty());
    boost::property_tree::ptree aTree;
    std::stringstream aStream((std::string(m_aCommandResult)));
    boost::property_tree::read_json(aStream, aTree);
    return aTree;
}

void DesktopKitTest::testSaveFailedReportsReason()
{
    // Load the document editable, then drop the medium to read-only while leaving the document
    // itself editable. In the kit a .uno:Save against a read-only medium fails with an
    // input/output error and no dialog, which stands in for any store that fails while the
    // document is loaded.
    m_pDocument = loadDocUrlImpl(createFileURL(u"blank_text.odt"), COKitDocumentType::TEXT);
    COKitDocumentImpl* pDocument = m_pDocument.get();
    pDocument->registerCallback(&DesktopKitTest::callback, this);

    SfxObjectShell* pShell = SfxObjectShell::GetShellFromComponent(pDocument->mxComponent);
    CPPUNIT_ASSERT(pShell);
    pShell->SetReadOnly();

    // A save argument makes the dispatch report the store's own true/false result rather than
    // masking a failed save as done, matching how the kit posts a save with its own arguments.
    boost::property_tree::ptree aTree = postSaveAndReadResult(
        pDocument, "{\"NoFileSync\":{\"type\":\"boolean\",\"value\":false}}");

    CPPUNIT_ASSERT_EQUAL(std::string(".uno:Save"),
                         aTree.get_child("commandName").get_value<std::string>());
    // The save failed, so the reason rides the result as a string rather than the void a failure
    // would otherwise leave. coolwsd turns that string into the dialog's technical detail.
    CPPUNIT_ASSERT_EQUAL(false, aTree.get_child("success").get_value<bool>());
    CPPUNIT_ASSERT_EQUAL(std::string("string"),
                         aTree.get_child("result.type").get_value<std::string>());
    CPPUNIT_ASSERT(!aTree.get_child("result.value").get_value<std::string>().empty());
}

void DesktopKitTest::testSaveFromReadOnlyView()
{
    // A read-only view cannot save. The answer to the refused save depends on whether the caller
    // asked to skip an unchanged document.
    m_pDocument = loadDocUrlImpl(createFileURL(u"blank_text.odt"), COKitDocumentType::TEXT);
    COKitDocumentImpl* pDocument = m_pDocument.get();
    pDocument->registerCallback(&DesktopKitTest::callback, this);
    KitHelper::setViewReadOnly(pDocument->getView(), true);

    const char* const pSkipUnmodified
        = "{\"DontSaveIfUnmodified\":{\"type\":\"boolean\",\"value\":true}}";
    const char* const pPlainSave = "{\"DontTerminateEdit\":{\"type\":\"boolean\",\"value\":true}}";

    // A save that may skip an unchanged document is answered like that skip.
    boost::property_tree::ptree aTree = postSaveAndReadResult(pDocument, pSkipUnmodified);
    CPPUNIT_ASSERT_EQUAL(std::string(".uno:Save"),
                         aTree.get_child("commandName").get_value<std::string>());
    CPPUNIT_ASSERT_EQUAL(false, aTree.get_child("success").get_value<bool>());
    CPPUNIT_ASSERT_EQUAL(std::string("unmodified"),
                         aTree.get_child("result.value").get_value<std::string>());

    // A save that did not ask for the skip is a plain failure, with no result string.
    aTree = postSaveAndReadResult(pDocument, pPlainSave);
    CPPUNIT_ASSERT_EQUAL(false, aTree.get_child("success").get_value<bool>());
    CPPUNIT_ASSERT(!aTree.get_child_optional("result"));

    // Once the document carries changes there is nothing to skip, so the refusal is a failure
    // even for a save that may skip an unchanged document.
    SfxObjectShell* pShell = SfxObjectShell::GetShellFromComponent(pDocument->mxComponent);
    CPPUNIT_ASSERT(pShell);
    // Only a view that can edit marks the document modified.
    KitHelper::setViewReadOnly(pDocument->getView(), false);
    pShell->SetModified(true);
    KitHelper::setViewReadOnly(pDocument->getView(), true);
    aTree = postSaveAndReadResult(pDocument, pSkipUnmodified);
    CPPUNIT_ASSERT_EQUAL(false, aTree.get_child("success").get_value<bool>());
    CPPUNIT_ASSERT(!aTree.get_child_optional("result"));
}

void DesktopKitTest::testExportDirectToPdfDottedName()
{
    // Regression test: a document whose base name contains a dot (here a
    // "26.04"-style version number) must keep its full name when exported to
    // PDF. The COKit export path used to re-apply the extension with
    // INetURLObject::SetExtension(), which regards everything after the last
    // dot as the extension. For "CODE 26.04 Release Blog" that overwrote
    // " Release Blog" after the dot in "26.04", suggesting "CODE 26.pdf".

    // Host a document under a temp directory using the problematic name.
    const OUString aTempDir = utl::CreateTempURL(nullptr, /*bDirectory*/ true);
    INetURLObject aDocObj(aTempDir);
    aDocObj.insertName(u"CODE 26.04 Release Blog.odt", false, INetURLObject::LAST_SEGMENT,
                       INetURLObject::EncodeMechanism::All);
    const OUString aDocUrl = aDocObj.GetMainURL(INetURLObject::DecodeMechanism::NONE);
    CPPUNIT_ASSERT_EQUAL(osl::FileBase::E_None,
                         osl::File::copy(createFileURL(u"blank_text.odt"), aDocUrl));

    // Capture the URI the engine suggests to the file-save dialog callback,
    // then abort the actual save by handing back an empty result.
    OUString aSuggestedUri;
    comphelper::COKit::setFileSaveDialogCallback(
        [&aSuggestedUri](const char* pSuggestedUri)
        {
            aSuggestedUri = OUString::fromUtf8(pSuggestedUri);
            return std::string();
        });
    comphelper::ScopeGuard aResetCallback(
        []() { comphelper::COKit::setFileSaveDialogCallback({}); });

    COKitDocumentImpl* pDocument = loadDocUrl(aDocUrl, COKitDocumentType::TEXT);
    pDocument->postUnoCommand(".uno:ExportDirectToPDF", nullptr, false);
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT_MESSAGE("file-save dialog callback was not invoked", !aSuggestedUri.isEmpty());
    const INetURLObject aSuggested(aSuggestedUri);
    CPPUNIT_ASSERT_EQUAL(u"CODE 26.04 Release Blog.pdf"_ustr,
                         aSuggested.GetLastName(INetURLObject::DecodeMechanism::WithCharset));

    osl::File::remove(aDocUrl);
    osl::Directory::remove(aTempDir);
}

void DesktopKitTest::testSaveAsJsonOptions()
{
    // Given a document with 3 pages:
    COKitDocumentImpl* pDocument = loadDoc("3page.odg");

    // When exporting that document to PDF, skipping the first page:
    OString aOptions("{\"PageRange\":{\"type\":\"string\",\"value\":\"2-\"}}"_ostr);
    CPPUNIT_ASSERT(pDocument->saveAs(maTempFile.GetURL().toUtf8().getStr(), "pdf", aOptions.getStr()));

    std::shared_ptr<vcl::pdf::PDFium> pPDFium = vcl::pdf::PDFiumLibrary::get();
    if (!pPDFium)
        return;

    // Then make sure the resulting PDF has 2 pages:
    std::unique_ptr<vcl::pdf::PDFiumDocument> pPdfDocument
        = parsePDFExport();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 2
    // - Actual  : 3
    // i.e. FilterOptions was ignored.
    CPPUNIT_ASSERT_EQUAL(2, pPdfDocument->getPageCount());
}

void DesktopKitTest::testSaveAsJsonOptionsWithPdfVersion()
{
    // Given a document with 3 pages:
    COKitDocumentImpl* pDocument = loadDoc("3page.odg");

    // When exporting that document to PDF 1.6, skipping the first page:
    CPPUNIT_ASSERT(pDocument->saveAs(maTempFile.GetURL().toUtf8().getStr(), "pdf",
                                     R"({"PageRange":{"type":"string","value":"2-"}})",
                                     R"({"PDFVer":{"type":"string","value":"PDF-1.6"}})"));

    std::shared_ptr<vcl::pdf::PDFium> pPDFium = vcl::pdf::PDFiumLibrary::get();
    if (!pPDFium)
        return;

    // Then the PDF is version 1.6 and has 2 pages:
    std::unique_ptr<vcl::pdf::PDFiumDocument> pPdfDocument = parsePDFExport();
    CPPUNIT_ASSERT_EQUAL(16, pPdfDocument->getFileVersion());
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 2
    // - Actual  : 3
    // i.e. the filter options were ignored.
    CPPUNIT_ASSERT_EQUAL(2, pPdfDocument->getPageCount());
}

void DesktopKitTest::testMasterDocument()
{
    COKitDocumentImpl* pDocument = loadDoc("master-document.odm");
    // Without the fix in place, a master document was of type OTHER and could not be saved
    CPPUNIT_ASSERT_EQUAL(COKitDocumentType::TEXT, pDocument->getDocumentType());

    // the mimetype is the first entry of the package, stored uncompressed: its size is at
    // offset 18 of the local file header, its data at offset 38 after the 8 byte name
    std::function<OUString()> getMimeType = [this]() {
        SvFileStream aStream(maTempFile.GetURL(), StreamMode::READ);
        sal_uInt32 nSize = 0;
        aStream.Seek(18);
        aStream.ReadUInt32(nSize);
        aStream.Seek(38);
        return OStringToOUString(read_uInt8s_ToOString(aStream, nSize), RTL_TEXTENCODING_ASCII_US);
    };

    CPPUNIT_ASSERT(pDocument->saveAs(maTempFile.GetURL().toUtf8().getStr(), "odm", nullptr));
    CPPUNIT_ASSERT_EQUAL(u"application/vnd.oasis.opendocument.text-master"_ustr, getMimeType());

    CPPUNIT_ASSERT(pDocument->saveAs(maTempFile.GetURL().toUtf8().getStr(), "odt", nullptr));
    CPPUNIT_ASSERT_EQUAL(u"application/vnd.oasis.opendocument.text"_ustr, getMimeType());

    CPPUNIT_ASSERT(pDocument->saveAs(maTempFile.GetURL().toUtf8().getStr(), "pdf", nullptr));
    std::shared_ptr<vcl::pdf::PDFium> pPDFium = vcl::pdf::PDFiumLibrary::get();
    if (!pPDFium)
        return;
    std::unique_ptr<vcl::pdf::PDFiumDocument> pPdfDocument = parsePDFExport();
    CPPUNIT_ASSERT(pPdfDocument->getPageCount() > 0);
}

void DesktopKitTest::testMasterDocumentFlatExports()
{
    // Given a master document with the content of its linked sections cached:
    COKitDocumentImpl* pDocument = loadDoc("master-document-cached.odm");

    // When saving it in the formats that hold one document, then each holds the content of the
    // sections. Without the fix in place, a master document could not be saved in these formats.
    CPPUNIT_ASSERT(pDocument->saveAs(maTempFile.GetURL().toUtf8().getStr(), "epub", nullptr));
    for (const char* pFormat : { "docx", "doc", "rtf", "md" })
    {
        utl::TempFileNamed aFile(u"", true, Concat2View(u"." + OUString::createFromAscii(pFormat)));
        aFile.EnableKillingFile();
        CPPUNIT_ASSERT_MESSAGE(pFormat,
                               pDocument->saveAs(aFile.GetURL().toUtf8().getStr(), pFormat, nullptr));

        cpo::uno::Reference<lang::XComponent> xSaved
            = loadFromDesktop(aFile.GetURL(), u"com.sun.star.text.TextDocument"_ustr);
        cpo::uno::Reference<text::XTextDocument> xText(xSaved, cpo::uno::UNO_QUERY_THROW);
        OUString aText = xText->getText()->getString();
        CPPUNIT_ASSERT_MESSAGE(pFormat, aText.indexOf("Cached text of the present chapter") >= 0);
        CPPUNIT_ASSERT_MESSAGE(pFormat, aText.indexOf("Cached text of the missing chapter") >= 0);
        cpo::uno::Reference<util::XCloseable>(xSaved, cpo::uno::UNO_QUERY_THROW)->close(false);
    }
}

void DesktopKitTest::testLinkedFiles()
{
    // Given a master document whose two sections link to files that are not next to it:
    COKitDocumentImpl* pDocument = loadDoc("master-document-cached.odm");

    // Then the API reports them by their path relative to the document:
    std::stringstream aStream(pDocument->getLinkedFiles());
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    std::vector<std::string> aIds;
    for (const auto& rLink : aTree.get_child("links"))
    {
        aIds.push_back(rLink.second.get<std::string>("id"));
        CPPUNIT_ASSERT(!rLink.second.get<bool>("readable"));
    }
    CPPUNIT_ASSERT_EQUAL(size_t(2), aIds.size());
    CPPUNIT_ASSERT_EQUAL(std::string("master-chapter.odt"), aIds[0]);
    CPPUNIT_ASSERT_EQUAL(std::string("master-missing-chapter.odt"), aIds[1]);

    // And a copy is taken only from a file on this machine and only for a file that is linked:
    const OString aCopy = createFileURL(u"blank_text.odt").toUtf8();
    CPPUNIT_ASSERT_EQUAL(-1, pDocument->setLinkedFileSource("master-chapter.odt",
                                                           "https://example.org/chapter.odt"));
    CPPUNIT_ASSERT_EQUAL(-1, pDocument->setLinkedFileSource("no-such-file.odt", aCopy.getStr()));
    CPPUNIT_ASSERT_EQUAL(1, pDocument->setLinkedFileSource("master-chapter.odt", aCopy.getStr(),
                                                           "{\"source\":\"storage-id-1\"}"));

    // And the API reports the copy as readable, and the reference the storage gave for the file.
    // Without the fix in place, the reference was not reported.
    std::stringstream aStream2(pDocument->getLinkedFiles());
    boost::property_tree::read_json(aStream2, aTree);
    const boost::property_tree::ptree& rFirst = aTree.get_child("links").front().second;
    CPPUNIT_ASSERT(rFirst.get<bool>("readable"));
    CPPUNIT_ASSERT_EQUAL(std::string("storage-id-1"), rFirst.get<std::string>("source"));
    CPPUNIT_ASSERT_EQUAL(std::string(), rFirst.get<std::string>("sourceModifiedTime"));
    CPPUNIT_ASSERT(rFirst.get<bool>("connected"));

    // And options that are no JSON are refused.
    CPPUNIT_ASSERT_EQUAL(-1, pDocument->setLinkedFileSource("master-chapter.odt", aCopy.getStr(),
                                                            "not json"));
}

void DesktopKitTest::testOriginalDocumentUrlOption()
{
    // Given a document an app works on as a copy of the file the user opened:
    loadDoc("blank_text.odt");
    const OUString aWorkingURL
        = INetURLObject(createFileURL(u"blank_text.odt")).GetMainURL(INetURLObject::DecodeMechanism::NONE);
    comphelper::ScopeGuard g(
        [&aWorkingURL]() { comphelper::COKit::clearOriginalDocumentUrl(aWorkingURL); });

    // When the app names another file the copy is saved as:
    COKitImpl aOffice;
    aOffice.setOption("originaldocumenturl", "file:///home/user/book/master.odt");

    // Then the copy stands for that file. Without the fix in place, the option did nothing.
    CPPUNIT_ASSERT_EQUAL(u"file:///home/user/book/master.odt"_ustr,
                         comphelper::COKit::getOriginalDocumentUrl(aWorkingURL));
}

void DesktopKitTest::testSaveAsCalc()
{
    COKitDocumentImpl* pDocument = loadDoc("search.ods");
    CPPUNIT_ASSERT(pDocument->saveAs(maTempFile.GetURL().toUtf8().getStr(), "png", nullptr));
}

void DesktopKitTest::testPasteWriter()
{
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    OString aText("hello"_ostr);

    CPPUNIT_ASSERT(pDocument->paste("text/plain;charset=utf-8", std::string_view(aText)));

    pDocument->postUnoCommand(".uno:SelectAll", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    std::string aSelectedText = pDocument->getTextSelection("text/plain;charset=utf-8");
    CPPUNIT_ASSERT_EQUAL("hello"_ostr, OString(aSelectedText));

    // textt/plain should be rejected.
    CPPUNIT_ASSERT(!pDocument->paste("textt/plain;charset=utf-8", std::string_view(aText)));
    // Writer is expected to support text/html.
    CPPUNIT_ASSERT(pDocument->paste("text/html", std::string_view(aText)));

    // Overwrite doc contents with a HTML paste.
    pDocument->postUnoCommand(".uno:SelectAll", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    OString aComment("foo <!-- bar --> baz"_ostr);
    CPPUNIT_ASSERT(pDocument->paste("text/html", std::string_view(aComment)));

    // Check if we have a comment.
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<container::XEnumerationAccess> xParagraphEnumerationAccess(xTextDocument->getText(), uno::UNO_QUERY);
    uno::Reference<container::XEnumeration> xParagraphEnumeration = xParagraphEnumerationAccess->createEnumeration();
    uno::Reference<container::XEnumerationAccess> xParagraph(xParagraphEnumeration->nextElement(), uno::UNO_QUERY);
    uno::Reference<container::XEnumeration> xTextPortionEnumeration = xParagraph->createEnumeration();
    uno::Reference<beans::XPropertySet> xTextPortion(xTextPortionEnumeration->nextElement(), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"Text"_ustr, xTextPortion->getPropertyValue(u"TextPortionType"_ustr).get<OUString>());
    // Without the accompanying fix in place, this test would have failed, as we had a comment
    // between "foo" and "baz".
    CPPUNIT_ASSERT(!xTextPortionEnumeration->hasMoreElements());

    // Overwrite the doc contents with an explicitly plain text paste.
    pDocument->postUnoCommand(".uno:SelectAll", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    OString aPlainText("foo _bar_ baz"_ostr);
    CPPUNIT_ASSERT(pDocument->paste("text/plain", std::string_view(aPlainText)));

    // Check if '_bar_' was pasted as-is.
    xParagraphEnumeration = xParagraphEnumerationAccess->createEnumeration();
    xParagraph.set(xParagraphEnumeration->nextElement(), uno::UNO_QUERY);
    xTextPortionEnumeration = xParagraph->createEnumeration();
    uno::Reference<text::XTextRange> xTextPortionRange(xTextPortionEnumeration->nextElement(),
                                                       uno::UNO_QUERY);
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: foo _bar_ baz
    // - Actual  : foo
    // i.e. the text/plain input was parsed as markdown, while that should not happen when
    // specifying the text/plain mimetype explicitly (and not text/markdown).
    CPPUNIT_ASSERT_EQUAL(u"foo _bar_ baz"_ustr, xTextPortionRange->getString());
}

void DesktopKitTest::testPasteWriterJPEG()
{
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");

    OUString aFileURL = createFileURL(u"paste.jpg");
    SvFileStream aImageStream(aFileURL, StreamMode::READ);
    std::vector<char> aImageContents(aImageStream.remainingSize());
    aImageStream.ReadBytes(aImageContents.data(), aImageContents.size());

    CPPUNIT_ASSERT(pDocument->paste("image/jpeg", aImageContents));

    uno::Reference<drawing::XDrawPageSupplier> xDrawPageSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xDrawPage = xDrawPageSupplier->getDrawPage();
    // This was 0, JPEG was not handled as a format for clipboard paste.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1), xDrawPage->getCount());

    uno::Reference<beans::XPropertySet> xShape(xDrawPage->getByIndex(0), uno::UNO_QUERY);
    // This was text::TextContentAnchorType_AT_PARAGRAPH.
    CPPUNIT_ASSERT_EQUAL(text::TextContentAnchorType_AS_CHARACTER, xShape->getPropertyValue(u"AnchorType"_ustr).get<text::TextContentAnchorType>());

    // Delete the pasted picture, and paste again with a custom anchor type.
    uno::Reference<lang::XComponent>(xShape, uno::UNO_QUERY_THROW)->dispose();
    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues(comphelper::InitPropertySequence(
    {
        {u"AnchorType"_ustr, cpo::uno::Any(static_cast<sal_uInt16>(text::TextContentAnchorType_AT_CHARACTER))},
    }));
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, aPropertyValues);
    xShape.set(xDrawPage->getByIndex(0), uno::UNO_QUERY);
    // This was text::TextContentAnchorType_AS_CHARACTER, AnchorType argument was ignored.
    CPPUNIT_ASSERT_EQUAL(text::TextContentAnchorType_AT_CHARACTER, xShape->getPropertyValue(u"AnchorType"_ustr).get<text::TextContentAnchorType>());
}

void DesktopKitTest::testClipboardMarkdownFlavor()
{
    // Given text/plain and markdown data on the kit clipboard:
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    OString aText("foo _bar_ baz"_ostr);
    const COKitClipboardItem aInItems[]
        = { { "text/plain;charset=utf-8",
              std::vector<char>(aText.getStr(), aText.getStr() + aText.getLength()) } };
    CPPUNIT_ASSERT(pDocument->setClipboard(aInItems));

    // When getting the clipboard content:
    const std::vector<COKitClipboardItem> aItems = pDocument->getClipboard({});
    CPPUNIT_ASSERT(!aItems.empty());

    // Then make sure the plain text data is also advertised as markdown:
    bool bHasPlain = false;
    bool bHasMarkdown = false;
    OString aMarkdownContent;
    for (const COKitClipboardItem& rItem : aItems)
    {
        if (rItem.aMimeType == "text/plain;charset=utf-8")
            bHasPlain = true;
        else if (rItem.aMimeType == "text/markdown")
        {
            bHasMarkdown = true;
            aMarkdownContent = OString(rItem.aData.data(), rItem.aData.size());
        }
    }
    CPPUNIT_ASSERT(bHasPlain);
    // Without the accompanying fix in place, this test would have failed, there was no markdown
    // advertised when listing available formats.
    CPPUNIT_ASSERT(bHasMarkdown);
    CPPUNIT_ASSERT_EQUAL(aText, aMarkdownContent);
}

namespace
{
// A platform clipboard holding what a browser session of Collabora Office copied: HTML with the
// marker of the server's clipboard endpoint, and plain text.
constexpr std::string_view aRemoteClipboardHtml
    = "<!DOCTYPE HTML><html><body><div id=\"meta-origin\" data-coolorigin=\""
      "https%3A%2F%2Fcool.example.com%2Fcool%2Fclipboard%3FWOPISrc%3Dx%26ServerId%3D0123abcd"
      "%26ViewId%3D7%26Tag%3D00112233445566778899aabbccddeeff\"><p>Hello</p></div></body></html>";

bool remoteClipboardOwnsClipboard() { return false; }

std::vector<std::string> remoteClipboardMimeTypes()
{
    return { "text/html", "text/plain;charset=utf-8" };
}

bool remoteClipboardData(const char* pMimeType, std::vector<char>* pOutData)
{
    std::string_view aData;
    if (std::string_view(pMimeType) == "text/html")
        aData = aRemoteClipboardHtml;
    else if (std::string_view(pMimeType) == "text/plain;charset=utf-8")
        aData = "Hello";
    else
        return false;
    pOutData->assign(aData.begin(), aData.end());
    return true;
}

const COKitClipboardProvider aRemoteClipboardProvider
    = { nullptr, &remoteClipboardOwnsClipboard, &remoteClipboardMimeTypes, &remoteClipboardData };
}

void DesktopKitTest::testPasteFromRemoteClipboard()
{
    // The provider goes in before the document loads, as the apps install it at start-up: a
    // document takes its clipboard when it is created.
    COKitImpl aOffice;
    aOffice.installClipboardProvider(&aRemoteClipboardProvider);
    int nDownloads = 0;
    vcl::remoteclipboard::setFetcherForTesting([&nDownloads](const OUString&, std::string& rBody) {
        ++nDownloads;
        rBody = "text/plain;charset=utf-8\n4\nrich\n";
        return true;
    });
    comphelper::ScopeGuard aRestore([&aOffice] {
        vcl::remoteclipboard::setFetcherForTesting({});
        vcl::remoteclipboard::clearCache();
        aOffice.installClipboardProvider(nullptr);
    });

    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    pDocument->initializeForRendering(nullptr);

    // The paste downloads the full clipboard from the server and pastes that, not the HTML.
    pDocument->postUnoCommand(".uno:Paste", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(1, nDownloads);

    pDocument->postUnoCommand(".uno:SelectAll", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(std::string("rich"),
                         pDocument->getTextSelection("text/plain;charset=utf-8"));
}

void DesktopKitTest::testPasteFromRemoteClipboardFallsBackToHtml()
{
    COKitImpl aOffice;
    aOffice.installClipboardProvider(&aRemoteClipboardProvider);
    vcl::remoteclipboard::setFetcherForTesting(
        [](const OUString&, std::string&) { return false; });
    comphelper::ScopeGuard aRestore([&aOffice] {
        vcl::remoteclipboard::setFetcherForTesting({});
        vcl::remoteclipboard::clearCache();
        aOffice.installClipboardProvider(nullptr);
    });

    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    pDocument->initializeForRendering(nullptr);

    // The server did not answer, so the paste goes ahead with the HTML on the clipboard.
    pDocument->postUnoCommand(".uno:Paste", nullptr, false);
    Scheduler::ProcessEventsToIdle();

    pDocument->postUnoCommand(".uno:SelectAll", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    const std::string aText = pDocument->getTextSelection("text/plain;charset=utf-8");
    CPPUNIT_ASSERT_MESSAGE(aText, std::string::npos != aText.find("Hello"));
    CPPUNIT_ASSERT_EQUAL_MESSAGE(aText, std::string::npos, aText.find("rich"));
}

void DesktopKitTest::testPasteInRemoteDocumentSendsNoRequestToAnotherHost() {
    test::MockHttpServer server(2036, [](test::MockHttpServer::Request const &) {
        return test::MockHttpServer::Response{
            200, "OK", "application/octet-stream", "text/plain;charset=utf-8\n4\nrich\n" };
    });
    CPPUNIT_ASSERT(server.start());
    // The download goes through the HTTP content provider, which the test's UCB does not have on
    // its own:
    auto const context = comphelper::getProcessComponentContext();
    uno::Reference<ucb::XContentProvider> const provider(
        context->getServiceManager()->createInstanceWithContext(
            u"com.sun.star.ucb.WebDAVContentProvider"_ustr, context),
        uno::UNO_QUERY_THROW);
    ucb::UniversalContentBroker::create(context)->registerContentProvider(
        provider, u"http"_ustr, true);
    comphelper::ScopeGuard const restore([&context, &provider] {
        ucb::UniversalContentBroker::create(context)->deregisterContentProvider(
            provider, u"http"_ustr);
        vcl::remoteclipboard::clearCache();
    });
    m_pDocument = loadDocUrlImpl(
        createFileURL(u"blank_text.odt"), COKitDocumentType::TEXT,
        comphelper::InitPropertySequence(
            { { u"RemoteDocument"_ustr, uno::Any(true) },
              { u"RemoteOrigin"_ustr, uno::Any(u"https://cool.example"_ustr) } }));
    COKitDocumentImpl * const document = m_pDocument.get();
    document->initializeForRendering(nullptr);
    std::string_view const html
        = "<!DOCTYPE HTML><html><body><div id=\"meta-origin\" data-coolorigin=\""
          "http%3A%2F%2F127.0.0.1%3A2036%2Fcool%2Fclipboard%3FWOPISrc%3Dx%26ServerId%3D0123abcd"
          "%26ViewId%3D7%26Tag%3D00112233445566778899aabbccddeeff\"><p>Hello</p></div></body>"
          "</html>";
    document->paste("text/html", html);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(server.getRequests().empty());
    document->postUnoCommand(".uno:SelectAll", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    std::string const text = document->getTextSelection("text/plain;charset=utf-8");
    CPPUNIT_ASSERT_MESSAGE(text, text.find("Hello") != std::string::npos);
}

void DesktopKitTest::testPasteInRemoteDocumentReachesItsOrigin() {
    test::MockHttpServer server(2036, [](test::MockHttpServer::Request const &) {
        return test::MockHttpServer::Response{
            200, "OK", "application/octet-stream", "text/plain;charset=utf-8\n4\nrich\n" };
    });
    CPPUNIT_ASSERT(server.start());
    // The download goes through the HTTP content provider, which the test's UCB does not have on
    // its own:
    auto const context = comphelper::getProcessComponentContext();
    uno::Reference<ucb::XContentProvider> const provider(
        context->getServiceManager()->createInstanceWithContext(
            u"com.sun.star.ucb.WebDAVContentProvider"_ustr, context),
        uno::UNO_QUERY_THROW);
    ucb::UniversalContentBroker::create(context)->registerContentProvider(
        provider, u"http"_ustr, true);
    comphelper::ScopeGuard const restore([&context, &provider] {
        ucb::UniversalContentBroker::create(context)->deregisterContentProvider(
            provider, u"http"_ustr);
        vcl::remoteclipboard::clearCache();
    });
    m_pDocument = loadDocUrlImpl(
        createFileURL(u"blank_text.odt"), COKitDocumentType::TEXT,
        comphelper::InitPropertySequence(
            { { u"RemoteDocument"_ustr, uno::Any(true) },
              { u"RemoteOrigin"_ustr, uno::Any(u"http://127.0.0.1:2036"_ustr) } }));
    COKitDocumentImpl * const document = m_pDocument.get();
    document->initializeForRendering(nullptr);
    std::string_view const html
        = "<!DOCTYPE HTML><html><body><div id=\"meta-origin\" data-coolorigin=\""
          "http%3A%2F%2F127.0.0.1%3A2036%2Fcool%2Fclipboard%3FWOPISrc%3Dx%26ServerId%3D0123abcd"
          "%26ViewId%3D7%26Tag%3D00112233445566778899aabbccddeeff\"><p>Hello</p></div></body>"
          "</html>";
    document->paste("text/html", html);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(std::size_t(1), server.getRequests().size());
}

namespace {

// Whether the platform clipboard holds a copy that the engine advertised, else it holds text that
// another program put there:
bool platformHoldsEngineCopy = false;

void platformAdvertise(std::span<const std::string>) { platformHoldsEngineCopy = true; }

bool platformOwnsClipboard() { return platformHoldsEngineCopy; }

std::vector<std::string> platformMimeTypes() { return { "text/plain;charset=utf-8" }; }

bool platformData(char const * mimeType, std::vector<char> * data) {
    if (std::string_view(mimeType) != "text/plain;charset=utf-8") {
        return false;
    }
    std::string_view const text = "from another program";
    data->assign(text.begin(), text.end());
    return true;
}

COKitClipboardProvider const platformClipboardProvider = {
    &platformAdvertise, &platformOwnsClipboard, &platformMimeTypes, &platformData };

}

void DesktopKitTest::testRemoteDocumentPastesNothingFromAnotherProgram() {
    COKitImpl office;
    platformHoldsEngineCopy = false;
    office.installClipboardProvider(&platformClipboardProvider);
    comphelper::ScopeGuard const restore([&office] { office.installClipboardProvider(nullptr); });
    // Given a document from a remote server:
    m_pDocument = loadDocUrlImpl(
        createFileURL(u"blank_text.odt"), COKitDocumentType::TEXT,
        comphelper::InitPropertySequence(
            { { u"RemoteDocument"_ustr, uno::Any(true) },
              { u"RemoteOrigin"_ustr, uno::Any(u"https://cool.example"_ustr) } }));
    COKitDocumentImpl * const document = m_pDocument.get();
    document->initializeForRendering(nullptr);
    // When its page asks for a paste:
    document->postUnoCommand(".uno:Paste", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    // Then what another program put on the clipboard is not pasted:
    document->postUnoCommand(".uno:SelectAll", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    std::string const text = document->getTextSelection("text/plain;charset=utf-8");
    CPPUNIT_ASSERT_EQUAL_MESSAGE(text, std::string::npos, text.find("from another program"));
}

void DesktopKitTest::testLocalDocumentReadsSharedClipboardWhileRemoteDocumentIsCurrent() {
    COKitImpl office;
    platformHoldsEngineCopy = false;
    office.installClipboardProvider(&platformClipboardProvider);
    comphelper::ScopeGuard const restore([&office] { office.installClipboardProvider(nullptr); });
    // Given a local document whose text is on the clipboard (as a paste leaves it there):
    std::unique_ptr<COKitDocumentImpl> local = loadDocImpl("blank_text.odt");
    uno::Reference<util::XCloseable> const localComponent(mxComponent, uno::UNO_QUERY_THROW);
    local->initializeForRendering(nullptr);
    std::string_view const copied = "copied locally";
    local->paste("text/plain;charset=utf-8", copied);
    Scheduler::ProcessEventsToIdle();
    // And a document from a remote server, which is the current one:
    m_pDocument = loadDocUrlImpl(
        createFileURL(u"blank_text.odt"), COKitDocumentType::TEXT,
        comphelper::InitPropertySequence(
            { { u"RemoteDocument"_ustr, uno::Any(true) },
              { u"RemoteOrigin"_ustr, uno::Any(u"https://cool.example"_ustr) } }));
    m_pDocument->initializeForRendering(nullptr);
    // When the local document's clipboard is read:
    const std::string mimeTypes[] = { "text/plain;charset=utf-8" };
    std::vector<COKitClipboardItem> const items = local->getClipboard(mimeTypes);
    // Then it holds the local document's text:
    CPPUNIT_ASSERT_EQUAL(std::size_t(1), items.size());
    CPPUNIT_ASSERT_EQUAL(
        std::string("copied locally"), std::string(items[0].aData.begin(), items[0].aData.end()));
    local.reset();
    localComponent->close(false);
}

void DesktopKitTest::testRemoteDocumentPastesNoCopyFromAnotherDocument() {
    COKitImpl office;
    platformHoldsEngineCopy = false;
    office.installClipboardProvider(&platformClipboardProvider);
    comphelper::ScopeGuard const restore([&office] { office.installClipboardProvider(nullptr); });
    // Given a local document whose text is on the clipboard (as a paste leaves it there):
    std::unique_ptr<COKitDocumentImpl> local = loadDocImpl("blank_text.odt");
    uno::Reference<util::XCloseable> const localComponent(mxComponent, uno::UNO_QUERY_THROW);
    local->initializeForRendering(nullptr);
    std::string_view const copied = "copied locally";
    local->paste("text/plain;charset=utf-8", copied);
    Scheduler::ProcessEventsToIdle();
    // And a document from a remote server:
    m_pDocument = loadDocUrlImpl(
        createFileURL(u"blank_text.odt"), COKitDocumentType::TEXT,
        comphelper::InitPropertySequence(
            { { u"RemoteDocument"_ustr, uno::Any(true) },
              { u"RemoteOrigin"_ustr, uno::Any(u"https://cool.example"_ustr) } }));
    COKitDocumentImpl * const document = m_pDocument.get();
    document->initializeForRendering(nullptr);
    // When its page asks for a paste:
    document->postUnoCommand(".uno:Paste", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    // Then the local document's text is not pasted:
    document->postUnoCommand(".uno:SelectAll", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    std::string const text = document->getTextSelection("text/plain;charset=utf-8");
    CPPUNIT_ASSERT_EQUAL_MESSAGE(text, std::string::npos, text.find("copied locally"));
    local.reset();
    localComponent->close(false);
}

void DesktopKitTest::testRemoteDocumentPastesItsOwnCopy() {
    COKitImpl office;
    platformHoldsEngineCopy = false;
    office.installClipboardProvider(&platformClipboardProvider);
    comphelper::ScopeGuard const restore([&office] { office.installClipboardProvider(nullptr); });
    // Given a document from a remote server, whose own text was copied:
    m_pDocument = loadDocUrlImpl(
        createFileURL(u"blank_text.odt"), COKitDocumentType::TEXT,
        comphelper::InitPropertySequence(
            { { u"RemoteDocument"_ustr, uno::Any(true) },
              { u"RemoteOrigin"_ustr, uno::Any(u"https://cool.example"_ustr) } }));
    COKitDocumentImpl * const document = m_pDocument.get();
    document->initializeForRendering(nullptr);
    std::string_view const own = "own";
    document->paste("text/plain;charset=utf-8", own);
    Scheduler::ProcessEventsToIdle();
    document->postUnoCommand(".uno:SelectAll", nullptr, false);
    document->postUnoCommand(".uno:Copy", nullptr, false);
    document->postUnoCommand(".uno:GoToEndOfDoc", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    // When its page asks for a paste:
    document->postUnoCommand(".uno:Paste", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    // Then the copied text is pasted:
    document->postUnoCommand(".uno:SelectAll", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(
        std::string("ownown"), document->getTextSelection("text/plain;charset=utf-8"));
}

void DesktopKitTest::testPasteIntoRemoteDocumentLeavesThePlatformClipboard() {
    COKitImpl office;
    platformHoldsEngineCopy = false;
    office.installClipboardProvider(&platformClipboardProvider);
    comphelper::ScopeGuard const restore([&office] { office.installClipboardProvider(nullptr); });
    // Given a document from a remote server:
    m_pDocument = loadDocUrlImpl(
        createFileURL(u"blank_text.odt"), COKitDocumentType::TEXT,
        comphelper::InitPropertySequence(
            { { u"RemoteDocument"_ustr, uno::Any(true) },
              { u"RemoteOrigin"_ustr, uno::Any(u"https://cool.example"_ustr) } }));
    COKitDocumentImpl * const document = m_pDocument.get();
    document->initializeForRendering(nullptr);
    // When its page pastes text that it hands over:
    std::string_view const pasted = "pasted";
    document->paste("text/plain;charset=utf-8", pasted);
    Scheduler::ProcessEventsToIdle();
    // Then the text is pasted, and the platform clipboard still holds what another program put
    // there:
    document->postUnoCommand(".uno:SelectAll", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(
        std::string("pasted"), document->getTextSelection("text/plain;charset=utf-8"));
    CPPUNIT_ASSERT(!platformHoldsEngineCopy);
}

void DesktopKitTest::testOtherProgramReadsLocalCopyWhileRemoteDocumentIsCurrent() {
    COKitImpl office;
    platformHoldsEngineCopy = false;
    office.installClipboardProvider(&platformClipboardProvider);
    comphelper::ScopeGuard const restore([&office] { office.installClipboardProvider(nullptr); });
    // Given a local document whose text is on the clipboard (as a paste leaves it there):
    std::unique_ptr<COKitDocumentImpl> local = loadDocImpl("blank_text.odt");
    uno::Reference<util::XCloseable> const localComponent(mxComponent, uno::UNO_QUERY_THROW);
    local->initializeForRendering(nullptr);
    std::string_view const copied = "copied locally";
    local->paste("text/plain;charset=utf-8", copied);
    Scheduler::ProcessEventsToIdle();
    // And a document from a remote server, which is the current one:
    m_pDocument = loadDocUrlImpl(
        createFileURL(u"blank_text.odt"), COKitDocumentType::TEXT,
        comphelper::InitPropertySequence(
            { { u"RemoteDocument"_ustr, uno::Any(true) },
              { u"RemoteOrigin"_ustr, uno::Any(u"https://cool.example"_ustr) } }));
    m_pDocument->initializeForRendering(nullptr);
    // When another program asks for the clipboard's text:
    const std::string mimeTypes[] = { "text/plain;charset=utf-8" };
    const std::vector<COKitClipboardItem> items = office.getGlobalClipboard(mimeTypes);
    // Then it gets the local document's text:
    CPPUNIT_ASSERT_EQUAL(std::size_t(1), items.size());
    CPPUNIT_ASSERT_EQUAL(std::string("copied locally"),
                         std::string(items[0].aData.begin(), items[0].aData.end()));
    local.reset();
    localComponent->close(false);
}

void DesktopKitTest::testRemoteDocumentPastesFromAnotherProgramAfterPasteKey() {
    COKitImpl office;
    platformHoldsEngineCopy = false;
    office.installClipboardProvider(&platformClipboardProvider);
    comphelper::ScopeGuard const restore([&office] { office.installClipboardProvider(nullptr); });
    // Given a document from a remote server, in whose window the user pressed a paste key:
    m_pDocument = loadDocUrlImpl(
        createFileURL(u"blank_text.odt"), COKitDocumentType::TEXT,
        comphelper::InitPropertySequence(
            { { u"RemoteDocument"_ustr, uno::Any(true) },
              { u"RemoteOrigin"_ustr, uno::Any(u"https://cool.example"_ustr) } }));
    COKitDocumentImpl * const document = m_pDocument.get();
    document->initializeForRendering(nullptr);
    document->allowPlatformPaste();
    // When its page asks for a paste:
    document->postUnoCommand(".uno:Paste", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    // Then what another program put on the clipboard is pasted:
    document->postUnoCommand(".uno:SelectAll", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(
        std::string("from another program"),
        document->getTextSelection("text/plain;charset=utf-8"));
}

void DesktopKitTest::testPasteKeyInAnotherRemoteDocumentPastesNothing() {
    COKitImpl office;
    platformHoldsEngineCopy = false;
    office.installClipboardProvider(&platformClipboardProvider);
    comphelper::ScopeGuard const restore([&office] { office.installClipboardProvider(nullptr); });
    // Given a document from a remote server, in whose window the user pressed a paste key:
    std::unique_ptr<COKitDocumentImpl> other = loadDocUrlImpl(
        createFileURL(u"blank_text.odt"), COKitDocumentType::TEXT,
        comphelper::InitPropertySequence(
            { { u"RemoteDocument"_ustr, uno::Any(true) },
              { u"RemoteOrigin"_ustr, uno::Any(u"https://cool.example"_ustr) } }));
    uno::Reference<util::XCloseable> const otherComponent(mxComponent, uno::UNO_QUERY_THROW);
    other->initializeForRendering(nullptr);
    other->allowPlatformPaste();
    // And another document from a remote server:
    m_pDocument = loadDocUrlImpl(
        createFileURL(u"blank_text.odt"), COKitDocumentType::TEXT,
        comphelper::InitPropertySequence(
            { { u"RemoteDocument"_ustr, uno::Any(true) },
              { u"RemoteOrigin"_ustr, uno::Any(u"https://cool.example"_ustr) } }));
    COKitDocumentImpl * const document = m_pDocument.get();
    document->initializeForRendering(nullptr);
    // When the page of the other document asks for a paste:
    document->postUnoCommand(".uno:Paste", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    // Then what another program put on the clipboard is not pasted:
    document->postUnoCommand(".uno:SelectAll", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    std::string const text = document->getTextSelection("text/plain;charset=utf-8");
    CPPUNIT_ASSERT_EQUAL_MESSAGE(text, std::string::npos, text.find("from another program"));
    other.reset();
    otherComponent->close(false);
}

void DesktopKitTest::testRemoteDocumentHasNothingToPasteFromAnotherProgram() {
    COKitImpl office;
    platformHoldsEngineCopy = false;
    office.installClipboardProvider(&platformClipboardProvider);
    comphelper::ScopeGuard const restore([&office] { office.installClipboardProvider(nullptr); });
    // Given a document from a remote server, while another program's text is on the clipboard:
    m_pDocument = loadDocUrlImpl(
        createFileURL(u"blank_text.odt"), COKitDocumentType::TEXT,
        comphelper::InitPropertySequence(
            { { u"RemoteDocument"_ustr, uno::Any(true) },
              { u"RemoteOrigin"_ustr, uno::Any(u"https://cool.example"_ustr) } }));
    m_pDocument->initializeForRendering(nullptr);
    // When its page asks whether there is anything to paste, then there is nothing:
    CPPUNIT_ASSERT(!m_pDocument->hasClipboardContents());
}

void DesktopKitTest::testRemoteDocumentHasItsOwnCopyToPaste() {
    COKitImpl office;
    platformHoldsEngineCopy = false;
    office.installClipboardProvider(&platformClipboardProvider);
    comphelper::ScopeGuard const restore([&office] { office.installClipboardProvider(nullptr); });
    // Given a document from a remote server, whose own text was copied:
    m_pDocument = loadDocUrlImpl(
        createFileURL(u"blank_text.odt"), COKitDocumentType::TEXT,
        comphelper::InitPropertySequence(
            { { u"RemoteDocument"_ustr, uno::Any(true) },
              { u"RemoteOrigin"_ustr, uno::Any(u"https://cool.example"_ustr) } }));
    COKitDocumentImpl * const document = m_pDocument.get();
    document->initializeForRendering(nullptr);
    std::string_view const own = "own";
    document->paste("text/plain;charset=utf-8", own);
    Scheduler::ProcessEventsToIdle();
    document->postUnoCommand(".uno:SelectAll", nullptr, false);
    document->postUnoCommand(".uno:Copy", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    // When its page asks whether there is anything to paste, then there is:
    CPPUNIT_ASSERT(document->hasClipboardContents());
}

void DesktopKitTest::testRemoteDocumentHasAnotherProgramsCopyToPasteAfterPasteKey() {
    COKitImpl office;
    platformHoldsEngineCopy = false;
    office.installClipboardProvider(&platformClipboardProvider);
    comphelper::ScopeGuard const restore([&office] { office.installClipboardProvider(nullptr); });
    // Given a document from a remote server, in whose window the user pressed a paste key, while
    // another program's text is on the clipboard:
    m_pDocument = loadDocUrlImpl(
        createFileURL(u"blank_text.odt"), COKitDocumentType::TEXT,
        comphelper::InitPropertySequence(
            { { u"RemoteDocument"_ustr, uno::Any(true) },
              { u"RemoteOrigin"_ustr, uno::Any(u"https://cool.example"_ustr) } }));
    m_pDocument->initializeForRendering(nullptr);
    m_pDocument->allowPlatformPaste();
    // When its page asks whether there is anything to paste, then there is:
    CPPUNIT_ASSERT(m_pDocument->hasClipboardContents());
}

void DesktopKitTest::testInsertPagesInLocalDocumentReadsTheAddress() {
    test::MockHttpServer server(2037, [](test::MockHttpServer::Request const &) {
        return test::MockHttpServer::Response{ 404, "Not Found", "text/plain", "" };
    });
    CPPUNIT_ASSERT(server.start());
    // The download goes through the HTTP content provider, which the test's UCB does not have on
    // its own:
    auto const context = comphelper::getProcessComponentContext();
    uno::Reference<ucb::XContentProvider> const provider(
        context->getServiceManager()->createInstanceWithContext(
            u"com.sun.star.ucb.WebDAVContentProvider"_ustr, context),
        uno::UNO_QUERY_THROW);
    ucb::UniversalContentBroker::create(context)->registerContentProvider(
        provider, u"http"_ustr, true);
    comphelper::ScopeGuard const restore([&context, &provider] {
        ucb::UniversalContentBroker::create(context)->deregisterContentProvider(
            provider, u"http"_ustr);
    });
    COKitDocumentImpl * const document = loadDoc("blank_presentation.odp");
    document->insertPagesFromFile("http://127.0.0.1:2037/slides.odp", "{}");
    CPPUNIT_ASSERT(!server.getRequests().empty());
}

void DesktopKitTest::testInsertPagesInRemoteDocumentSendsNoRequestToAnotherHost() {
    test::MockHttpServer server(2038, [](test::MockHttpServer::Request const &) {
        return test::MockHttpServer::Response{ 404, "Not Found", "text/plain", "" };
    });
    CPPUNIT_ASSERT(server.start());
    // The download goes through the HTTP content provider, which the test's UCB does not have on
    // its own:
    auto const context = comphelper::getProcessComponentContext();
    uno::Reference<ucb::XContentProvider> const provider(
        context->getServiceManager()->createInstanceWithContext(
            u"com.sun.star.ucb.WebDAVContentProvider"_ustr, context),
        uno::UNO_QUERY_THROW);
    ucb::UniversalContentBroker::create(context)->registerContentProvider(
        provider, u"http"_ustr, true);
    comphelper::ScopeGuard const restore([&context, &provider] {
        ucb::UniversalContentBroker::create(context)->deregisterContentProvider(
            provider, u"http"_ustr);
    });
    m_pDocument = loadDocUrlImpl(
        createFileURL(u"blank_presentation.odp"), COKitDocumentType::PRESENTATION,
        comphelper::InitPropertySequence(
            { { u"RemoteDocument"_ustr, uno::Any(true) },
              { u"RemoteOrigin"_ustr, uno::Any(u"https://cool.example"_ustr) } }));
    m_pDocument->insertPagesFromFile("http://127.0.0.1:2038/remote.odp", "{}");
    CPPUNIT_ASSERT(server.getRequests().empty());
}

#if HAVE_FEATURE_QUICKJS

void DesktopKitTest::testScriptInLocalDocumentReadsTheAddress() {
    test::MockHttpServer server(2039, [](test::MockHttpServer::Request const &) {
        return test::MockHttpServer::Response{ 404, "Not Found", "text/plain", "" };
    });
    CPPUNIT_ASSERT(server.start());
    // The request goes through the HTTP content provider, which the test's UCB does not have on
    // its own:
    auto const context = comphelper::getProcessComponentContext();
    uno::Reference<ucb::XContentProvider> const provider(
        context->getServiceManager()->createInstanceWithContext(
            u"com.sun.star.ucb.WebDAVContentProvider"_ustr, context),
        uno::UNO_QUERY_THROW);
    ucb::UniversalContentBroker::create(context)->registerContentProvider(
        provider, u"http"_ustr, true);
    comphelper::ScopeGuard const restore([&context, &provider] {
        ucb::UniversalContentBroker::create(context)->deregisterContentProvider(
            provider, u"http"_ustr);
    });
    COKitImpl office;
    loadDoc("blank_text.odt");
    office.executeScript(
        "() => {\n"
        "    try {\n"
        "        uno.idl.com.sun.star.ucb.SimpleFileAccess.create(uno.componentContext).exists(\n"
        "            'http://127.0.0.1:2039/local.odt');\n"
        "    } catch (e) {}\n"
        "}\n",
        "test", 1, "[]", {}, 0, [](void *, std::string_view, std::string_view) {}, nullptr, nullptr,
        nullptr);
    CPPUNIT_ASSERT(!server.getRequests().empty());
}

void DesktopKitTest::testScriptStopsAtItsTimeLimit() {
    COKitImpl office;
    auto const result = office.executeScript(
        "(name, args) => { for (;;) {} }\n", "test", 1, "[]", std::chrono::milliseconds(100), 0,
        [](void *, std::string_view, std::string_view) {}, nullptr, nullptr, nullptr);
    CPPUNIT_ASSERT(result.oError);
    CPPUNIT_ASSERT(result.oError->find("interrupted") != std::string::npos);
}

void DesktopKitTest::testScriptInRemoteDocumentSendsNoRequestToAnotherHost() {
    test::MockHttpServer server(2040, [](test::MockHttpServer::Request const &) {
        return test::MockHttpServer::Response{ 404, "Not Found", "text/plain", "" };
    });
    CPPUNIT_ASSERT(server.start());
    // The request goes through the HTTP content provider, which the test's UCB does not have on
    // its own:
    auto const context = comphelper::getProcessComponentContext();
    uno::Reference<ucb::XContentProvider> const provider(
        context->getServiceManager()->createInstanceWithContext(
            u"com.sun.star.ucb.WebDAVContentProvider"_ustr, context),
        uno::UNO_QUERY_THROW);
    ucb::UniversalContentBroker::create(context)->registerContentProvider(
        provider, u"http"_ustr, true);
    comphelper::ScopeGuard const restore([&context, &provider] {
        ucb::UniversalContentBroker::create(context)->deregisterContentProvider(
            provider, u"http"_ustr);
    });
    COKitImpl office;
    m_pDocument = loadDocUrlImpl(
        createFileURL(u"blank_text.odt"), COKitDocumentType::TEXT,
        comphelper::InitPropertySequence(
            { { u"RemoteDocument"_ustr, uno::Any(true) },
              { u"RemoteOrigin"_ustr, uno::Any(u"https://cool.example"_ustr) } }));
    office.executeScript(
        "() => {\n"
        "    try {\n"
        "        uno.idl.com.sun.star.ucb.SimpleFileAccess.create(uno.componentContext).exists(\n"
        "            'http://127.0.0.1:2040/remote.odt');\n"
        "    } catch (e) {}\n"
        "}\n",
        "test", 1, "[]", {}, 0, [](void *, std::string_view, std::string_view) {}, nullptr, nullptr,
        nullptr);
    CPPUNIT_ASSERT(server.getRequests().empty());
}

void DesktopKitTest::testProofreaderChecksAllLocalDocuments() {
    COKitImpl office;
    comphelper::ScopeGuard const remove([this] { removeExtensionProofreader({u"en"_ustr}); });
    loadDoc("blank_text.odt");
    auto const document = mxComponent;
    office.executeScript(
        "(name, args) => {\n"
        "    if (name === 'onStartup') {\n"
        "        $internal.register(\n"
        "            'proofreader', 'com.example.proofreader',\n"
        "            { languages: ['en'], check: 'check' });\n"
        "        return;\n"
        "    }\n"
        "    return [{ start: 0, length: 4, message: 'checked' }, { start: 5, length: 2 }];\n"
        "}\n",
        "test", 1, "[\"onStartup\",[]]", {}, 0, [](void *, std::string_view, std::string_view) {},
        nullptr, nullptr, nullptr);
    auto const context = comphelper::getProcessComponentContext();
    uno::Reference<linguistic2::XProofreader> const proofreader(
        context->getServiceManager()->createInstanceWithContext(
            u"cpo.desktop.ExtensionProofreader"_ustr, context),
        uno::UNO_QUERY_THROW);
    // A language covers that language with any region:
    CPPUNIT_ASSERT(proofreader->hasLocale(lang::Locale(u"en"_ustr, u"GB"_ustr, u""_ustr)));
    CPPUNIT_ASSERT(!proofreader->hasLocale(lang::Locale(u"de"_ustr, u"DE"_ustr, u""_ustr)));
    // The document's paragraphs get the findings that have a message or suggestions:
    auto const result = proofreader->doProofreading(
        u"1"_ustr, u"This is a test."_ustr, lang::Locale(u"en"_ustr, u"US"_ustr, u""_ustr), 0, 15,
        { comphelper::makePropertyValue(u"Document"_ustr, document) });
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), result.aErrors.getLength());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), result.aErrors[0].nErrorStart);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(4), result.aErrors[0].nErrorLength);
    CPPUNIT_ASSERT_EQUAL(u"checked"_ustr, result.aErrors[0].aShortComment);
    // So do the paragraphs of another local document:
    auto const other = loadFromDesktop(
        createFileURL(u"comments.odt"), u"com.sun.star.text.TextDocument"_ustr);
    comphelper::ScopeGuard const close([&other] {
        uno::Reference<util::XCloseable>(other, uno::UNO_QUERY_THROW)->close(true);
    });
    auto const otherResult = proofreader->doProofreading(
        u"2"_ustr, u"This is a test."_ustr, lang::Locale(u"en"_ustr, u"US"_ustr, u""_ustr), 0, 15,
        { comphelper::makePropertyValue(u"Document"_ustr, other) });
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), otherResult.aErrors.getLength());
    CPPUNIT_ASSERT_EQUAL(u"checked"_ustr, otherResult.aErrors[0].aShortComment);
}

void DesktopKitTest::testProofreaderKeepsTheFallbackGrammarCheckers() {
    COKitImpl office;
    comphelper::ScopeGuard const remove(
        [this] { removeExtensionProofreader({u"fr"_ustr, u"fr-CA"_ustr}); });
    auto const manager
        = linguistic2::LinguServiceManager::create(comphelper::getProcessComponentContext());
    auto const fallback = manager->getConfiguredServices(
        u"com.sun.star.linguistic2.Proofreader"_ustr, lang::Locale(u"fr"_ustr, u""_ustr, u""_ustr));
    CPPUNIT_ASSERT(fallback.hasElements());
    CPPUNIT_ASSERT(!manager->getConfiguredServices(
        u"com.sun.star.linguistic2.Proofreader"_ustr,
        lang::Locale(u"fr"_ustr, u"CA"_ustr, u""_ustr)).hasElements());
    office.executeScript(
        "(name, args) => {\n"
        "    $internal.register(\n"
        "        'proofreader', 'com.example.language',\n"
        "        { languages: ['fr'], check: 'check' });\n"
        "}\n",
        "test", 1, "[\"onStartup\",[]]", {}, 0, [](void *, std::string_view, std::string_view) {},
        nullptr, nullptr, nullptr);
    office.executeScript(
        "(name, args) => {\n"
        "    $internal.register(\n"
        "        'proofreader', 'com.example.fallback',\n"
        "        { languages: ['fr-CA'], check: 'check' });\n"
        "}\n",
        "test", 1, "[\"onStartup\",[]]", {}, 0, [](void *, std::string_view, std::string_view) {},
        nullptr, nullptr, nullptr);
    // A language without grammar checkers of its own gets the proofreader first, followed by the
    // grammar checkers of the language that it falls back to (also when the proofreader is first
    // there already):
    auto const configured = manager->getConfiguredServices(
        u"com.sun.star.linguistic2.Proofreader"_ustr,
        lang::Locale(u"fr"_ustr, u"CA"_ustr, u""_ustr));
    CPPUNIT_ASSERT_EQUAL(fallback.getLength() + 1, configured.getLength());
    CPPUNIT_ASSERT_EQUAL(u"cpo.desktop.ExtensionProofreader"_ustr, configured[0]);
    CPPUNIT_ASSERT_EQUAL(fallback[0], configured[1]);
}

void DesktopKitTest::testProofreaderInRemoteDocumentSendsNoRequestToAnotherHost() {
    test::MockHttpServer server(2041, [](test::MockHttpServer::Request const &) {
        return test::MockHttpServer::Response{ 404, "Not Found", "text/plain", "" };
    });
    CPPUNIT_ASSERT(server.start());
    // The request goes through the HTTP content provider, which the test's UCB does not have on
    // its own:
    auto const context = comphelper::getProcessComponentContext();
    uno::Reference<ucb::XContentProvider> const provider(
        context->getServiceManager()->createInstanceWithContext(
            u"com.sun.star.ucb.WebDAVContentProvider"_ustr, context),
        uno::UNO_QUERY_THROW);
    ucb::UniversalContentBroker::create(context)->registerContentProvider(
        provider, u"http"_ustr, true);
    comphelper::ScopeGuard const restore([&context, &provider] {
        ucb::UniversalContentBroker::create(context)->deregisterContentProvider(
            provider, u"http"_ustr);
    });
    COKitImpl office;
    comphelper::ScopeGuard const remove([this] { removeExtensionProofreader({u"en"_ustr}); });
    // A local document registers the proofreader:
    auto const local = loadFromDesktop(
        createFileURL(u"comments.odt"), u"com.sun.star.text.TextDocument"_ustr);
    comphelper::ScopeGuard const close([&local] {
        uno::Reference<util::XCloseable>(local, uno::UNO_QUERY_THROW)->close(true);
    });
    office.executeScript(
        "(name, args) => {\n"
        "    if (name === 'onStartup') {\n"
        "        $internal.register(\n"
        "            'proofreader', 'com.example.proofreader',\n"
        "            { languages: ['en'], check: 'check' });\n"
        "        return;\n"
        "    }\n"
        "    try {\n"
        "        uno.idl.com.sun.star.ucb.SimpleFileAccess.create(uno.componentContext).exists(\n"
        "            'http://127.0.0.1:2041/remote.odt');\n"
        "    } catch (e) {}\n"
        "    return [{ start: 0, length: 4, message: 'checked' }];\n"
        "}\n",
        "test", 1, "[\"onStartup\",[]]", {}, 0, [](void *, std::string_view, std::string_view) {},
        nullptr, nullptr, nullptr);
    m_pDocument = loadDocUrlImpl(
        createFileURL(u"blank_text.odt"), COKitDocumentType::TEXT,
        comphelper::InitPropertySequence(
            { { u"RemoteDocument"_ustr, uno::Any(true) },
              { u"RemoteOrigin"_ustr, uno::Any(u"https://cool.example"_ustr) } }));
    uno::Reference<linguistic2::XProofreader> const proofreader(
        context->getServiceManager()->createInstanceWithContext(
            u"cpo.desktop.ExtensionProofreader"_ustr, context),
        uno::UNO_QUERY_THROW);
    auto const result = proofreader->doProofreading(
        u"1"_ustr, u"This is a test."_ustr, lang::Locale(u"en"_ustr, u"US"_ustr, u""_ustr), 0, 15,
        { comphelper::makePropertyValue(u"Document"_ustr, mxComponent) });
    // The remote document gets checked too, but the check function cannot reach another host:
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), result.aErrors.getLength());
    CPPUNIT_ASSERT(server.getRequests().empty());
}

#endif

void DesktopKitTest::testPasteCalcPlainTextAsValue()
{
    // Given a Calc document and a plain text clipboard:
    COKitDocumentImpl* pDocument = loadDoc("empty.ods");
    OString aText("2026-10-26"_ostr);
    const COKitClipboardItem aInItems[]
        = { { "text/plain;charset=utf-8",
              std::vector<char>(aText.getStr(), aText.getStr() + aText.getLength()) } };
    CPPUNIT_ASSERT(pDocument->setClipboard(aInItems));

    // When pasting into A1:
    pDocument->postUnoCommand(".uno:Paste", nullptr, false);
    Scheduler::ProcessEventsToIdle();

    // Then the text is recognised as a date value:
    uno::Reference<sheet::XSpreadsheetDocument> xDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<container::XIndexAccess> xSheets(xDocument->getSheets(), uno::UNO_QUERY);
    uno::Reference<sheet::XSpreadsheet> xSheet(xSheets->getByIndex(0), uno::UNO_QUERY);
    uno::Reference<table::XCell> xCell = xSheet->getCellByPosition(0, 0);
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 2
    // i.e. the text was pasted as markdown into an edit text cell.
    CPPUNIT_ASSERT_EQUAL(table::CellContentType_VALUE, xCell->getType());
}

void DesktopKitTest::testUndoWriter()
{
    // Load a Writer document and press a key.
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    pDocument->postKeyEvent(COKitKeyEventType::DOWN, 't', 0);
    pDocument->postKeyEvent(COKitKeyEventType::UP, 't', 0);
    Scheduler::ProcessEventsToIdle();
    // Get undo info.
    boost::property_tree::ptree aTree;
    std::string aJSON = pDocument->getCommandValues(".uno:Undo");
    std::stringstream aStream(aJSON);
    CPPUNIT_ASSERT(!aStream.str().empty());
    boost::property_tree::read_json(aStream, aTree);
    // Make sure that pressing a key creates exactly one undo action.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), aTree.get_child("actions").size());
}

void DesktopKitTest::testDocumentFormat()
{
    auto getDocumentFormat = [](COKitDocumentImpl* pDocument)
    {
        std::stringstream aStream(pDocument->getCommandValues(".uno:DocumentFormat"));
        boost::property_tree::ptree aTree;
        boost::property_tree::read_json(aStream, aTree);
        CPPUNIT_ASSERT_EQUAL(std::string(".uno:DocumentFormat"),
                             aTree.get<std::string>("commandName"));
        return aTree.get<std::string>("commandValues");
    };

    CPPUNIT_ASSERT_EQUAL(std::string("odt"), getDocumentFormat(loadDoc("blank_text.odt")));
    closeDoc();
    CPPUNIT_ASSERT_EQUAL(std::string("docx"), getDocumentFormat(loadDoc("blank_text.docx")));
    closeDoc();
    CPPUNIT_ASSERT_EQUAL(std::string("ods"), getDocumentFormat(loadDoc("empty.ods")));
}

void DesktopKitTest::testFilterExtensions()
{
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    std::stringstream aStream(pDocument->getCommandValues(".uno:FilterExtensions"));
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    CPPUNIT_ASSERT_EQUAL(std::string(".uno:FilterExtensions"),
                         aTree.get<std::string>("commandName"));

    std::set<std::string> aExtensions;
    for (const auto& rValue : aTree.get_child("commandValues"))
        aExtensions.insert(rValue.second.get_value<std::string>());

    // Document, template and text formats of every application are in, lower
    // case and without the "*." of the glob.
    for (const char* pExtension :
         { "odt", "docx", "ott", "txt", "html", "csv", "xlsx", "pptx" })
    {
        CPPUNIT_ASSERT_EQUAL_MESSAGE(pExtension, static_cast<size_t>(1),
                                     aExtensions.count(pExtension));
    }
    for (const std::string& rExtension : aExtensions)
    {
        CPPUNIT_ASSERT_MESSAGE(rExtension.c_str(), !rExtension.empty());
        CPPUNIT_ASSERT_EQUAL_MESSAGE(rExtension, std::string::npos,
                                     rExtension.find_first_of("*."));
        CPPUNIT_ASSERT_EQUAL_MESSAGE(rExtension, std::string::npos,
                                     rExtension.find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ"));
    }
    // A dot that names no format, as in Q3.final, is told from one that does.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0), aExtensions.count("final"));
}

void DesktopKitTest::testRowColumnHeaders()
{
    /*
     * Payload example:
     *
     * {
     *     "rows": [
     *         {
     *             "size": "254.987250637468",
     *             "text": "1"
     *         },
     *         {
     *             "size": "509.974501274936",
     *             "text": "2"
     *         }
     *     ],
     *     "columns": [
     *         {
     *             "size": "1274.93625318734",
     *             "text": "A"
     *         },
     *         {
     *             "size": "2549.87250637468",
     *             "text": "B"
     *         }
     *     ]
     * }
     *
     * "size" defines the bottom/right boundary of a row/column in twips (size between 0 and boundary)
     * "text" has the header label in UTF-8
     */
    COKitDocumentImpl* pDocument = loadDoc("search.ods");

    pDocument->initializeForRendering(nullptr);

    const COKitSize aDocSize = pDocument->getDocumentSize();
    tools::Long nWidth = aDocSize.nWidth;
    tools::Long nHeight = aDocSize.nHeight;
    tools::Long nX = rtl::math::round(nWidth / 4.0);
    tools::Long nY = rtl::math::round(nHeight / 4.0);
    nWidth = rtl::math::round(nWidth / 2.0);
    nHeight = rtl::math::round(nHeight / 2.0);

    std::stringstream aPayload;
    aPayload << ".uno:ViewRowColumnHeaders?x=" << nX << "&y=" << nY << "&width=" << nWidth << "&height=" << nHeight;

    boost::property_tree::ptree aTree;
    std::string aJSON = pDocument->getCommandValues(aPayload.str().c_str());
    std::stringstream aStream(aJSON);

    CPPUNIT_ASSERT(!aStream.str().empty());

    boost::property_tree::read_json(aStream, aTree);
    sal_Int32 nPrevious = 0;
    bool bFirstHeader = true;
    bool bNotEnoughHeaders = true;
    for (const boost::property_tree::ptree::value_type& rValue : aTree.get_child("rows"))
    {
        sal_Int32 nSize = o3tl::toInt32(rValue.second.get<std::string>("size"));
        nSize = o3tl::convert(nSize, o3tl::Length::px, o3tl::Length::twip);
        OString aText(rValue.second.get<std::string>("text"));

        if (bFirstHeader)
        {
            CPPUNIT_ASSERT(nSize <= nY);
            CPPUNIT_ASSERT_EQUAL("10"_ostr, aText);
            bFirstHeader = false;
        }
        else
        {
            CPPUNIT_ASSERT(nSize > 0);
            CPPUNIT_ASSERT(nPrevious < nSize);
            if (nSize > nY + nHeight)
            {
                bNotEnoughHeaders = false;
                break;
            }
        }
        nPrevious = nSize;
    }
    CPPUNIT_ASSERT(!bNotEnoughHeaders);

    nPrevious = 0;
    bFirstHeader = true;
    bNotEnoughHeaders = true;
    for (const boost::property_tree::ptree::value_type& rValue : aTree.get_child("columns"))
    {
        sal_Int32 nSize = o3tl::toInt32(rValue.second.get<std::string>("size"));
        nSize = o3tl::convert(nSize, o3tl::Length::px, o3tl::Length::twip);
        OString aText(rValue.second.get<std::string>("text"));
        if (bFirstHeader)
        {
            CPPUNIT_ASSERT(nSize <= nX);
            CPPUNIT_ASSERT_EQUAL("3"_ostr, aText);
            bFirstHeader = false;
        }
        else
        {
            CPPUNIT_ASSERT(nSize > 0);
            CPPUNIT_ASSERT(nPrevious < nSize);
            if (nSize > nX + nWidth)
            {
                bNotEnoughHeaders = false;
                break;
            }
        }
        nPrevious = nSize;
    }
    CPPUNIT_ASSERT(!bNotEnoughHeaders);
}

void DesktopKitTest::testHiddenRowHeaders()
{
    COKitDocumentImpl* pDocument = loadDoc("hidden-row.ods");

    pDocument->initializeForRendering(nullptr);

    tools::Long const nX = 0;
    tools::Long const nY = 0;
    const COKitSize aDocSize = pDocument->getDocumentSize();

    std::stringstream aPayload;
    aPayload << ".uno:ViewRowColumnHeaders?x=" << nX << "&y=" << nY << "&width=" << aDocSize.nWidth
             << "&height=" << aDocSize.nHeight;

    boost::property_tree::ptree aTree;
    std::string aJSON = pDocument->getCommandValues(aPayload.str().c_str());
    std::stringstream aStream(aJSON);
    CPPUNIT_ASSERT(!aStream.str().empty());

    boost::property_tree::read_json(aStream, aTree);
    sal_Int32 nPrevious = 0;
    sal_Int32 nIndex = 0;
    for (const boost::property_tree::ptree::value_type& rValue : aTree.get_child("rows"))
    {
        sal_Int32 nSize = o3tl::toInt32(rValue.second.get<std::string>("size"));

        if (nIndex++ == 2)
        {
            // nSize was 510, nPrevious was 255, i.e. hidden row wasn't reported as 0 height.
            CPPUNIT_ASSERT_EQUAL(nPrevious, nSize);
            break;
        }
        nPrevious = nSize;
    }
}

void DesktopKitTest::testCellCursor()
{
    COKitDocumentImpl* pDocument = loadDoc("search.ods");

    boost::property_tree::ptree aTree;

    std::string aJSON = pDocument->getCommandValues(".uno:CellCursor?tileWidth=1&tileHeight=1&outputWidth=1&outputHeight=1");

    std::stringstream aStream(aJSON);
    CPPUNIT_ASSERT(!aStream.str().empty());

    boost::property_tree::read_json(aStream, aTree);

    OString aRectangle(aTree.get<std::string>("commandValues"));
    // cell cursor geometry + col + row
    CPPUNIT_ASSERT_EQUAL("0, 0, 1274, 254, 0, 0"_ostr, aRectangle);

    // Make sure that '.uno:CellCursorState', which also starts with
    // '.uno:CellCursor', is interpreted correctly.
    aJSON = pDocument->getCommandValues(".uno:CellCursorState");
    std::stringstream aStateStream(aJSON);
    boost::property_tree::ptree aStateTree;
    boost::property_tree::read_json(aStateStream, aStateTree);
    CPPUNIT_ASSERT_EQUAL(std::string(".uno:CellCursorState"),
                         aStateTree.get<std::string>("commandName"));
    std::vector<sal_Int32> aCursor;
    for (const auto& rIndex : aStateTree.get_child("commandValues.cursor.cell"))
        aCursor.push_back(rIndex.second.get_value<sal_Int32>());
    CPPUNIT_ASSERT_EQUAL(std::size_t(2), aCursor.size());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), aCursor[0]);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), aCursor[1]);
}

void DesktopKitTest::testCommandResult()
{
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");

    // the postUnoCommand() is supposed to be async, let's test it safely
    // [no idea if it is async in reality - most probably we are operating
    // under some solar mutex or something anyway ;-) - but...]
    TimeValue aTimeValue = { 2 , 0 }; // 2 seconds max

    // nothing is triggered when we have no callback yet, we just time out on
    // the condition var.
    m_aCommandResultCondition.reset();
    pDocument->postUnoCommand(".uno:Bold", nullptr, true);
    Scheduler::ProcessEventsToIdle();
    m_aCommandResultCondition.wait(aTimeValue);

    CPPUNIT_ASSERT(m_aCommandResult.isEmpty());

    // but we get some real values when the callback is set up
    pDocument->registerCallback(&DesktopKitTest::callback, this);

    m_aCommandResultCondition.reset();
    pDocument->postUnoCommand(".uno:Bold", nullptr, true);
    Scheduler::ProcessEventsToIdle();
    m_aCommandResultCondition.wait(aTimeValue);

    boost::property_tree::ptree aTree;
    std::stringstream aStream((std::string(m_aCommandResult)));
    boost::property_tree::read_json(aStream, aTree);

    CPPUNIT_ASSERT_EQUAL(std::string(".uno:Bold"), aTree.get_child("commandName").get_value<std::string>());
    CPPUNIT_ASSERT_EQUAL(true, aTree.get_child("success").get_value<bool>());
}

namespace
{
/// A dispatch that runs nothing, and cannot tell how a command went.
class SilentDispatch : public cppu::WeakImplHelper<frame::XDispatch>
{
public:
    void dispatch(const util::URL&, const cpo::uno::Sequence<beans::PropertyValue>&) override {}
    void addStatusListener(const uno::Reference<frame::XStatusListener>&,
                           const util::URL&) override
    {
    }
    void removeStatusListener(const uno::Reference<frame::XStatusListener>&,
                              const util::URL&) override
    {
    }
};

/// A dispatch that passes a command on to another dispatch, and cannot tell how it went. It
/// records whether the document carried no changes when the other dispatch returned.
class ForwardingDispatch : public cppu::WeakImplHelper<frame::XDispatch>
{
    uno::Reference<frame::XDispatch> m_xDispatch;
    SfxObjectShell& m_rShell;
    bool& m_rUnmodifiedOnReturn;

public:
    ForwardingDispatch(uno::Reference<frame::XDispatch> xDispatch, SfxObjectShell& rShell,
                       bool& rUnmodifiedOnReturn)
        : m_xDispatch(std::move(xDispatch))
        , m_rShell(rShell)
        , m_rUnmodifiedOnReturn(rUnmodifiedOnReturn)
    {
    }

    void dispatch(const util::URL& rURL,
                  const cpo::uno::Sequence<beans::PropertyValue>& rArguments) override
    {
        m_xDispatch->dispatch(rURL, rArguments);
        m_rUnmodifiedOnReturn = !m_rShell.IsModified();
    }
    void addStatusListener(const uno::Reference<frame::XStatusListener>& xListener,
                           const util::URL& rURL) override
    {
        m_xDispatch->addStatusListener(xListener, rURL);
    }
    void removeStatusListener(const uno::Reference<frame::XStatusListener>& xListener,
                              const util::URL& rURL) override
    {
        m_xDispatch->removeStatusListener(xListener, rURL);
    }
};

/// Intercepts .uno:Save, to send it to the dispatch that m_eDispatch names.
class SaveInterceptor : public cppu::WeakImplHelper<frame::XDispatchProviderInterceptor>
{
    uno::Reference<frame::XDispatchProvider> m_xMaster;
    uno::Reference<frame::XDispatchProvider> m_xSlave;
    const SaveDispatch m_eDispatch;
    /// The document, for SaveDispatch::Forwarding. Null for the other dispatches.
    SfxObjectShell* m_pShell;
    /// Whether the document carried no changes when the forwarded save returned.
    bool m_bUnmodifiedOnReturn = false;

public:
    explicit SaveInterceptor(SaveDispatch eDispatch, SfxObjectShell* pShell = nullptr)
        : m_eDispatch(eDispatch)
        , m_pShell(pShell)
    {
        // A forwarding save reads the modified state of the document, so it needs the document.
        assert((eDispatch == SaveDispatch::Forwarding) == (pShell != nullptr));
    }

    bool isUnmodifiedOnReturn() const { return m_bUnmodifiedOnReturn; }

    uno::Reference<frame::XDispatchProvider> getMasterDispatchProvider() override
    {
        return m_xMaster;
    }
    uno::Reference<frame::XDispatchProvider> getSlaveDispatchProvider() override
    {
        return m_xSlave;
    }
    void setMasterDispatchProvider(const uno::Reference<frame::XDispatchProvider>& xNew) override
    {
        m_xMaster = xNew;
    }
    void setSlaveDispatchProvider(const uno::Reference<frame::XDispatchProvider>& xNew) override
    {
        m_xSlave = xNew;
    }

    uno::Reference<frame::XDispatch> queryDispatch(const util::URL& rURL,
                                                   const OUString& rTargetFrameName,
                                                   sal_Int32 nSearchFlags) override
    {
        if (rURL.Complete == ".uno:Save")
        {
            if (m_eDispatch == SaveDispatch::Throwing)
                throw cpo::uno::RuntimeException(u"Simulated failure dispatching the save"_ustr);
            if (m_eDispatch == SaveDispatch::Silent)
                return new SilentDispatch;
            if (m_eDispatch == SaveDispatch::Forwarding)
                return new ForwardingDispatch(
                    m_xSlave->queryDispatch(rURL, rTargetFrameName, nSearchFlags), *m_pShell,
                    m_bUnmodifiedOnReturn);
            return {};
        }
        return m_xSlave->queryDispatch(rURL, rTargetFrameName, nSearchFlags);
    }

    cpo::uno::Sequence<uno::Reference<frame::XDispatch>>
    queryDispatches(const cpo::uno::Sequence<frame::DispatchDescriptor>&) override
    {
        return {};
    }
};
}

boost::property_tree::ptree DesktopKitTest::saveWithDispatch(SaveDispatch eDispatch)
{
    // A forwarding save needs the document, which testSaveDispatchForwarding gives it itself.
    CPPUNIT_ASSERT(eDispatch != SaveDispatch::Forwarding);

    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    pDocument->registerCallback(&DesktopKitTest::callback, this);
    uno::Reference<frame::XModel> xModel(mxComponent, uno::UNO_QUERY);
    uno::Reference<frame::XDispatchProviderInterception> xRegistration(
        xModel->getCurrentController()->getFrame(), uno::UNO_QUERY);
    rtl::Reference xInterceptor(new SaveInterceptor(eDispatch));
    xRegistration->registerDispatchProviderInterceptor(xInterceptor);
    // The interceptor leaves the frame when this function returns, also through a failed
    // assertion, so no later save runs into a dispatch that throws or stays silent.
    comphelper::ScopeGuard aReleaseInterceptor(
        [&xRegistration, &xInterceptor]
        { xRegistration->releaseDispatchProviderInterceptor(xInterceptor); });

    boost::property_tree::ptree aTree = postSaveAndReadResult(pDocument, nullptr);

    CPPUNIT_ASSERT_EQUAL(std::string(".uno:Save"), aTree.get_child("commandName").get_value<std::string>());
    return aTree;
}

void DesktopKitTest::testSaveDispatchThrows()
{
    // Given a document where dispatching the save throws, when saving, then the save gives a
    // failed result at once.
    boost::property_tree::ptree aTree = saveWithDispatch(SaveDispatch::Throwing);
    CPPUNIT_ASSERT_EQUAL(false, aTree.get_child("success").get_value<bool>());
}

void DesktopKitTest::testSaveDispatchMissing()
{
    // Given a document where no dispatch is found for the save, when saving, then the save gives
    // a failed result at once.
    boost::property_tree::ptree aTree = saveWithDispatch(SaveDispatch::Missing);
    CPPUNIT_ASSERT_EQUAL(false, aTree.get_child("success").get_value<bool>());
}

void DesktopKitTest::testSaveDispatchSilent()
{
    // A save through a dispatch that cannot tell how it went still gives a result.
    boost::property_tree::ptree aTree = saveWithDispatch(SaveDispatch::Silent);

    // The result does not say whether the save succeeded.
    CPPUNIT_ASSERT(!aTree.get_child_optional("success"));
}

void DesktopKitTest::testSaveDispatchForwarding()
{
    // A save through a dispatch that passes it on to the real save, but cannot tell how it went,
    // has run by the time that dispatch returns.
    CPPUNIT_ASSERT_EQUAL(osl::FileBase::E_None,
                         osl::File::copy(createFileURL(u"blank_text.odt"), maTempFile.GetURL()));
    COKitDocumentImpl* pDocument = loadDocUrl(maTempFile.GetURL(), COKitDocumentType::TEXT);
    pDocument->registerCallback(&DesktopKitTest::callback, this);
    SfxObjectShell* pShell = SfxObjectShell::GetShellFromComponent(pDocument->mxComponent);
    CPPUNIT_ASSERT(pShell);
    // The document has changes to save.
    pShell->SetModified(true);

    // The save goes through a dispatch that passes it on and cannot notify.
    uno::Reference<frame::XModel> xModel(mxComponent, uno::UNO_QUERY);
    uno::Reference<frame::XDispatchProviderInterception> xRegistration(
        xModel->getCurrentController()->getFrame(), uno::UNO_QUERY);
    rtl::Reference xInterceptor(new SaveInterceptor(SaveDispatch::Forwarding, pShell));
    xRegistration->registerDispatchProviderInterceptor(xInterceptor);
    // The interceptor leaves the frame when this function returns, also through a failed
    // assertion.
    comphelper::ScopeGuard aReleaseInterceptor(
        [&xRegistration, &xInterceptor]
        { xRegistration->releaseDispatchProviderInterceptor(xInterceptor); });

    boost::property_tree::ptree aTree = postSaveAndReadResult(pDocument, nullptr);

    CPPUNIT_ASSERT_EQUAL(std::string(".uno:Save"),
                         aTree.get_child("commandName").get_value<std::string>());
    CPPUNIT_ASSERT(!aTree.get_child_optional("success"));
    // The document was saved before that dispatch returned, so before the result was given.
    CPPUNIT_ASSERT(xInterceptor->isUnmodifiedOnReturn());
}

namespace
{
/// The import filter that type detection picks for the file at rURL.
OUString detectFilterName(const OUString& rURL)
{
    uno::Reference<document::XTypeDetection> xDetection(
        comphelper::getProcessServiceFactory()->createInstance(
            u"com.sun.star.document.TypeDetection"_ustr),
        uno::UNO_QUERY_THROW);
    uno::Sequence<beans::PropertyValue> aDescriptor{ comphelper::makePropertyValue(u"URL"_ustr,
                                                                                   rURL) };
    xDetection->queryTypeByDescriptor(aDescriptor, /*bAllowDeep=*/true);
    OUString aFilterName;
    for (const beans::PropertyValue& rProperty : std::as_const(aDescriptor))
    {
        if (rProperty.Name == "FilterName")
            rProperty.Value >>= aFilterName;
    }
    return aFilterName;
}
}

void DesktopKitTest::testHybridPDFState()
{
    // A Writer document opened from a hybrid PDF says that it came from one:
    COKitDocumentImpl* pDocument = loadDocUrl(
        m_directories.getURLFromSrc(u"filter/qa/unit/data/hybrid_writer.pdf"),
        COKitDocumentType::TEXT);
    CPPUNIT_ASSERT_EQUAL(COKitDocumentType::TEXT, pDocument->getDocumentType());
    boost::property_tree::ptree aTree;
    std::stringstream aStream(pDocument->getCommandValues(".uno:HybridPDF"));
    boost::property_tree::read_json(aStream, aTree);
    CPPUNIT_ASSERT_EQUAL(std::string("true"), aTree.get<std::string>("hybridpdf"));
    closeDoc();

    // A document opened from ODF does not:
    pDocument = loadDoc("blank_text.odt");
    aStream = std::stringstream(pDocument->getCommandValues(".uno:HybridPDF"));
    boost::property_tree::read_json(aStream, aTree);
    CPPUNIT_ASSERT_EQUAL(std::string("false"), aTree.get<std::string>("hybridpdf"));
}

void DesktopKitTest::testMasterDocumentState()
{
    // A master document says that it is one:
    COKitDocumentImpl* pDocument = loadDoc("master-document.odm");
    boost::property_tree::ptree aTree;
    std::stringstream aStream(pDocument->getCommandValues(".uno:MasterDocument"));
    boost::property_tree::read_json(aStream, aTree);
    CPPUNIT_ASSERT_EQUAL(std::string("true"), aTree.get<std::string>("masterdocument"));
    closeDoc();

    // A text document does not, also when its file is named like a master document, which the
    // client took for a master document before.
    utl::TempFileNamed aFile(u"", true, u".odm");
    aFile.EnableKillingFile();
    CPPUNIT_ASSERT_EQUAL(osl::FileBase::E_None, osl::File::remove(aFile.GetURL()));
    CPPUNIT_ASSERT_EQUAL(osl::FileBase::E_None,
                         osl::File::copy(createFileURL(u"blank_text.odt"), aFile.GetURL()));
    pDocument = loadDocUrl(aFile.GetURL(), COKitDocumentType::TEXT);
    aStream = std::stringstream(pDocument->getCommandValues(".uno:MasterDocument"));
    boost::property_tree::read_json(aStream, aTree);
    CPPUNIT_ASSERT_EQUAL(std::string("false"), aTree.get<std::string>("masterdocument"));
}

void DesktopKitTest::testSaveAsHybridPDF()
{
    // Given a Writer document opened from a hybrid PDF:
    utl::TempFileNamed aTempFile(u"hybrid", true, u".pdf");
    aTempFile.EnableKillingFile();
    CPPUNIT_ASSERT_EQUAL(
        osl::FileBase::E_None,
        osl::File::copy(m_directories.getURLFromSrc(u"filter/qa/unit/data/hybrid_writer.pdf"),
                        aTempFile.GetURL()));
    COKitDocumentImpl* pDocument = loadDocUrl(aTempFile.GetURL(), COKitDocumentType::TEXT);

    // When it is saved as PDF with the AddStream option, and once without it:
    utl::TempFileNamed aHybrid(u"hybrid-out", true, u".pdf");
    aHybrid.EnableKillingFile();
    utl::TempFileNamed aPlain(u"plain-out", true, u".pdf");
    aPlain.EnableKillingFile();
    CPPUNIT_ASSERT(pDocument->saveAs(aHybrid.GetURL().toUtf8().getStr(), "pdf", nullptr,
                                     R"({"AddStream":{"type":"boolean","value":"true"}})"));
    CPPUNIT_ASSERT(pDocument->saveAs(aPlain.GetURL().toUtf8().getStr(), "pdf", nullptr));

    // Then only the first one carries the ODF document:
    CPPUNIT_ASSERT_EQUAL(u"writer_pdf_addstream_import"_ustr, detectFilterName(aHybrid.GetURL()));
    CPPUNIT_ASSERT_EQUAL(u"draw_pdf_import"_ustr, detectFilterName(aPlain.GetURL()));
}

void DesktopKitTest::testWriterComments()
{
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    pDocument->registerCallback(&DesktopKitTest::callback, this);
    uno::Reference<awt::XReschedule> xToolkit = css::awt::Toolkit::create(comphelper::getProcessComponentContext());

    // Insert a comment at the beginning of the document and wait till the main
    // loop grabs the focus, so characters end up in the annotation window.
    TimeValue const aTimeValue = {2 , 0}; // 2 seconds max
    m_aCommandResultCondition.reset();
    pDocument->postUnoCommand(".uno:InsertAnnotation", R"({"Author":{"type":"string","value":"LocalUser#0"},"Html":{"type":"string","value":"test"}})", true);
    Scheduler::ProcessEventsToIdle();
    m_aCommandResultCondition.wait(aTimeValue);
    CPPUNIT_ASSERT(!m_aCommandResult.isEmpty());
    xToolkit->reschedule();

    // Test that we have a comment.
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<container::XEnumerationAccess> xParagraphEnumerationAccess(xTextDocument->getText(), uno::UNO_QUERY);
    uno::Reference<container::XEnumeration> xParagraphEnumeration = xParagraphEnumerationAccess->createEnumeration();
    uno::Reference<container::XEnumerationAccess> xParagraph(xParagraphEnumeration->nextElement(), uno::UNO_QUERY);
    uno::Reference<container::XEnumeration> xTextPortionEnumeration = xParagraph->createEnumeration();
    uno::Reference<beans::XPropertySet> xTextPortion(xTextPortionEnumeration->nextElement(), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"Annotation"_ustr, xTextPortion->getPropertyValue(u"TextPortionType"_ustr).get<OUString>());

    // Test that the typed characters ended up in the right window.
    auto xTextField = xTextPortion->getPropertyValue(u"TextField"_ustr).get< uno::Reference<beans::XPropertySet> >();
    // This was empty, typed characters ended up in the body text.
    CPPUNIT_ASSERT_EQUAL(u"test"_ustr, xTextField->getPropertyValue(u"Content"_ustr).get<OUString>());
}

void DesktopKitTest::testCommentAuthorFromSession()
{
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    // The server provides "Jane Doe" as the author for this view.
    pDocument->initializeForRendering(R"({".uno:Author":{"type":"string","value":"Jane Doe"}})");
    pDocument->registerCallback(&DesktopKitTest::callback, this);
    uno::Reference<awt::XReschedule> xToolkit = css::awt::Toolkit::create(comphelper::getProcessComponentContext());

    TimeValue const aTimeValue = {2 , 0}; // 2 seconds max
    m_aCommandResultCondition.reset();
    // The InsertAnnotation command carries a different author than the session.
    pDocument->postUnoCommand(".uno:InsertAnnotation",
        R"({"Author":{"type":"string","value":"Other User"},"Html":{"type":"string","value":"test"}})", true);
    Scheduler::ProcessEventsToIdle();
    m_aCommandResultCondition.wait(aTimeValue);
    CPPUNIT_ASSERT(!m_aCommandResult.isEmpty());
    xToolkit->reschedule();

    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<container::XEnumerationAccess> xParagraphEnumerationAccess(xTextDocument->getText(), uno::UNO_QUERY);
    uno::Reference<container::XEnumeration> xParagraphEnumeration = xParagraphEnumerationAccess->createEnumeration();
    uno::Reference<container::XEnumerationAccess> xParagraph(xParagraphEnumeration->nextElement(), uno::UNO_QUERY);
    uno::Reference<container::XEnumeration> xTextPortionEnumeration = xParagraph->createEnumeration();
    uno::Reference<beans::XPropertySet> xTextPortion(xTextPortionEnumeration->nextElement(), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"Annotation"_ustr, xTextPortion->getPropertyValue(u"TextPortionType"_ustr).get<OUString>());
    auto xTextField = xTextPortion->getPropertyValue(u"TextField"_ustr).get< uno::Reference<beans::XPropertySet> >();
    // The comment is attributed to the server-provided session identity, not the name the command carried.
    CPPUNIT_ASSERT_EQUAL(u"Jane Doe"_ustr, xTextField->getPropertyValue(u"Author"_ustr).get<OUString>());
}

void DesktopKitTest::testCommentAuthorAnonymous()
{
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    // An anonymous session sends no .uno:Author, so the view has no server-provided author.
    pDocument->initializeForRendering(nullptr);
    pDocument->registerCallback(&DesktopKitTest::callback, this);
    uno::Reference<awt::XReschedule> xToolkit = css::awt::Toolkit::create(comphelper::getProcessComponentContext());

    TimeValue const aTimeValue = {2 , 0}; // 2 seconds max
    m_aCommandResultCondition.reset();
    pDocument->postUnoCommand(".uno:InsertAnnotation",
        R"({"Author":{"type":"string","value":"Other User"},"Html":{"type":"string","value":"test"}})", true);
    Scheduler::ProcessEventsToIdle();
    m_aCommandResultCondition.wait(aTimeValue);
    CPPUNIT_ASSERT(!m_aCommandResult.isEmpty());
    xToolkit->reschedule();

    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<container::XEnumerationAccess> xParagraphEnumerationAccess(xTextDocument->getText(), uno::UNO_QUERY);
    uno::Reference<container::XEnumeration> xParagraphEnumeration = xParagraphEnumerationAccess->createEnumeration();
    uno::Reference<container::XEnumerationAccess> xParagraph(xParagraphEnumeration->nextElement(), uno::UNO_QUERY);
    uno::Reference<container::XEnumeration> xTextPortionEnumeration = xParagraph->createEnumeration();
    uno::Reference<beans::XPropertySet> xTextPortion(xTextPortionEnumeration->nextElement(), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"Annotation"_ustr, xTextPortion->getPropertyValue(u"TextPortionType"_ustr).get<OUString>());
    auto xTextField = xTextPortion->getPropertyValue(u"TextField"_ustr).get< uno::Reference<beans::XPropertySet> >();
    // With no server-provided identity the comment gets a blank author: not the
    // name the command carried, and not the shared module author either.
    CPPUNIT_ASSERT_EQUAL(OUString(), xTextField->getPropertyValue(u"Author"_ustr).get<OUString>());
}

void DesktopKitTest::testSheetOperations()
{
    COKitDocumentImpl* pDocument = loadDoc("sheets.ods");

    // insert the last sheet
    pDocument->postUnoCommand(".uno:Insert",
          "{ \"Name\": { \"type\": \"string\", \"value\": \"LastSheet\" }, \"Index\": { \"type\": \"long\", \"value\": 0 } }", false);

    // insert the first sheet
    pDocument->postUnoCommand(".uno:Insert",
          "{ \"Name\": { \"type\": \"string\", \"value\": \"FirstSheet\" }, \"Index\": { \"type\": \"long\", \"value\": 1 } }", false);

    // rename the \"Sheet1\" (2nd now) to \"Renamed\"
    pDocument->postUnoCommand(".uno:Name",
          "{ \"Name\": { \"type\": \"string\", \"value\": \"Renamed\" }, \"Index\": { \"type\": \"long\", \"value\": 2 } }", false);

    // delete the \"Sheet2\" (3rd)
    pDocument->postUnoCommand(".uno:Remove",
          "{ \"Index\": { \"type\": \"long\", \"value\": 3 } }", false);

    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(6, pDocument->getParts());

    std::vector<std::string> aExpected = { "FirstSheet", "Renamed", "Sheet3", "Sheet4", "Sheet5", "LastSheet" };
    for (int i = 0; i < 6; ++i)
    {
        CPPUNIT_ASSERT_EQUAL(aExpected[i], pDocument->getPartName(i));
    }
}

void DesktopKitTest::testSheetSelections()
{
    COKitDocumentImpl* pDocument = loadDoc("sheets.ods", COKitDocumentType::SPREADSHEET);
    pDocument->initializeForRendering(nullptr);
    pDocument->registerCallback(&DesktopKitTest::callback, this);

    /*
     * Check if selection data is correct
     */
    // Values in twips
    int row5 = 1150;
    int col1 = 1100;
    int const col2 = 2200;
    int const col3 = 3300;
    int col4 = 4400;
    int col5 = 5500;

    // Select row 5 from column 1 through column 5
    pDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN,
                                      col1, row5,
                                      1, 1, 0);
    pDocument->postMouseEvent(COKitMouseEventType::MOVE,
                                      col2, row5,
                                      1, 1, 0);
    pDocument->postMouseEvent(COKitMouseEventType::MOVE,
                                      col3, row5,
                                      1, 1, 0);
    pDocument->postMouseEvent(COKitMouseEventType::MOVE,
                                      col4, row5,
                                      1, 1, 0);
    pDocument->postMouseEvent(COKitMouseEventType::MOVE,
                                      col5, row5,
                                      1, 1, 0);
    pDocument->postMouseEvent(COKitMouseEventType::BUTTONUP,
                                      col5, row5,
                                      1, 1, 0);
    Scheduler::ProcessEventsToIdle();

    // Copy the contents and check if matches expected data
    {
        std::string aCopiedContent = pDocument->getTextSelection("");
        std::vector<long> aExpected = {5, 6, 7, 8, 9};
        std::istringstream iss(aCopiedContent);
        for (const long nIndex : aExpected)
        {
            std::string token;
            iss >> token;
            CPPUNIT_ASSERT_EQUAL(nIndex, strtol(token.c_str(), nullptr, 10));
        }
    }

    /*
     * Check if clicking inside the selection deselects the whole selection
     */

    // Click at row5, col4
    pDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN,
                                      col4, row5,
                                      1, 1, 0);
    pDocument->postMouseEvent(COKitMouseEventType::BUTTONUP,
                                      col4, row5,
                                      1, 1, 0);
    Scheduler::ProcessEventsToIdle();

    // Selected text should get deselected and copying should give us
    // content of only one cell, now
    {
        std::string aCopiedContent = pDocument->getTextSelection("");
        std::vector<long> aExpected = { 8 };
        std::istringstream iss(aCopiedContent);
        for (const long nIndex : aExpected)
        {
            std::string token;
            iss >> token;
            CPPUNIT_ASSERT_EQUAL(nIndex, strtol(token.c_str(), nullptr, 10));
        }
    }
}

void DesktopKitTest::testSheetDragDrop()
{
    COKitDocumentImpl* pDocument = loadDoc("sheets.ods", COKitDocumentType::SPREADSHEET);
    pDocument->initializeForRendering(nullptr);
    pDocument->registerCallback(&DesktopKitTest::callback, this);

    int row01 = 100;
    int col01 = 1100;
    int col02 = 2200;
    int col03 = 3300;
    int col05 = 5500;
    int col07 = 5700;

    // Select row 01 from column 01 through column 05
    pDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN,
                                      col01, row01,
                                      1, 1, 0);
    pDocument->postMouseEvent(COKitMouseEventType::MOVE,
                                      col02, row01,
                                      1, 1, 0);
    pDocument->postMouseEvent(COKitMouseEventType::MOVE,
                                      col05, row01,
                                      1, 1, 0);
    pDocument->postMouseEvent(COKitMouseEventType::BUTTONUP,
                                      col05, row01,
                                      1, 1, 0);

    Scheduler::ProcessEventsToIdle();
    {
        SfxViewShell* pViewShell = SfxViewShell::Current();
        SfxViewFrame& rViewFrame = pViewShell->GetViewFrame();

        OUString sValue;
        cpo::uno::Any aValue;
        css::util::URL aURL;
        std::unique_ptr<SfxPoolItem> pState;

        aURL.Protocol = u".uno:"_ustr;
        aURL.Complete = u".uno:Address"_ustr;
        aURL.Path = u"Address"_ustr;
        aURL.Main = u".uno:Address"_ustr;

        rViewFrame.GetBindings().QueryState(rViewFrame.GetBindings().QuerySlotId(aURL), pState);
        pState->QueryValue(aValue);
        aValue >>= sValue;
        CPPUNIT_ASSERT_EQUAL(u"Sheet5.A1:E1"_ustr, sValue);
    }

    // Check selection content
    {
        std::string aSelContent = pDocument->getTextSelection("");
        std::vector<long> aExpected = {1, 2, 3, 4, 5};
        std::istringstream aContent(aSelContent);
        std::string token;
        for (const long nIndex : aExpected)
        {
            aContent >> token;
            CPPUNIT_ASSERT_EQUAL(nIndex, strtol(token.c_str(), nullptr, 10));
        }
    }

    // drag and drop
    pDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN,
                                      col01, row01,
                                      1, 1, 0);
    pDocument->postMouseEvent(COKitMouseEventType::MOVE,
                                      col02, row01,
                                      1, 1, 0);
    pDocument->postMouseEvent(COKitMouseEventType::MOVE,
                                      col03, row01,
                                      1, 1, 0);
    pDocument->postMouseEvent(COKitMouseEventType::BUTTONUP,
                                      col07, row01,
                                      1, 1, 0);

    Scheduler::ProcessEventsToIdle();
    {
        SfxViewShell* pViewShell = SfxViewShell::Current();
        SfxViewFrame& rViewFrame = pViewShell->GetViewFrame();

        OUString sValue;
        cpo::uno::Any aValue;
        css::util::URL aURL;
        std::unique_ptr<SfxPoolItem> pState;

        aURL.Protocol = u".uno:"_ustr;
        aURL.Complete = u".uno:Address"_ustr;
        aURL.Path = u"Address"_ustr;
        aURL.Main = u".uno:Address"_ustr;

        rViewFrame.GetBindings().QueryState(rViewFrame.GetBindings().QuerySlotId(aURL), pState);
        pState->QueryValue(aValue);
        aValue >>= sValue;
        // The block is grabbed in A1 and released with the pointer in E1, so it lands at E1.
        CPPUNIT_ASSERT_EQUAL(u"Sheet5.E1:I1"_ustr, sValue);
    }

    // Check selection content
    {
        std::string aSelContent = pDocument->getTextSelection("");
        std::vector<long> aExpected = {1, 2, 3, 4, 5};
        std::istringstream aContent(aSelContent);
        std::string token;
        for (const long nIndex : aExpected)
        {
            aContent >> token;
            CPPUNIT_ASSERT_EQUAL(nIndex, strtol(token.c_str(), nullptr, 10));
        }
    }
}

namespace {

    void verifyContextMenuStructure(boost::property_tree::ptree& aRoot)
    {
        for (const auto& aItemPair: aRoot)
        {
            // This is an array, so no key
            CPPUNIT_ASSERT_EQUAL(aItemPair.first, std::string(""));

            boost::property_tree::ptree aItemValue = aItemPair.second;
            boost::optional<boost::property_tree::ptree&> aText = aItemValue.get_child_optional("text");
            boost::optional<boost::property_tree::ptree&> aType = aItemValue.get_child_optional("type");
            boost::optional<boost::property_tree::ptree&> aCommand = aItemValue.get_child_optional("command");
            boost::optional<boost::property_tree::ptree&> aSubmenu = aItemValue.get_child_optional("menu");
            boost::optional<boost::property_tree::ptree&> aEnabled = aItemValue.get_child_optional("enabled");
            boost::optional<boost::property_tree::ptree&> aChecktype = aItemValue.get_child_optional("checktype");
            boost::optional<boost::property_tree::ptree&> aChecked = aItemValue.get_child_optional("checked");

            // type is omnipresent
            CPPUNIT_ASSERT( aType );

            // separator doesn't have any other attribs
            if ( aType.get().data() == "separator" )
            {
                CPPUNIT_ASSERT( !aText );
                CPPUNIT_ASSERT( !aCommand );
                CPPUNIT_ASSERT( !aSubmenu );
                CPPUNIT_ASSERT( !aEnabled );
                CPPUNIT_ASSERT( !aChecktype );
                CPPUNIT_ASSERT( !aChecked );
            }
            else if ( aType.get().data() == "command" )
            {
                CPPUNIT_ASSERT( aCommand );
                CPPUNIT_ASSERT( aText );
            }
            else if ( aType.get().data() == "menu")
            {
                CPPUNIT_ASSERT( aSubmenu );
                CPPUNIT_ASSERT( aText );
                verifyContextMenuStructure( aSubmenu.get() );
            }

            if ( aChecktype )
            {
                CPPUNIT_ASSERT( aChecktype.get().data() == "radio" ||
                                aChecktype.get().data() == "checkmark" ||
                                aChecktype.get().data() == "auto" );

                CPPUNIT_ASSERT( aChecked );
                CPPUNIT_ASSERT( aChecked.get().data() == "true" || aChecked.get().data() == "false" );
            }
        }

    }

    boost::optional<boost::property_tree::ptree>
    getContextMenuItem(boost::property_tree::ptree& aMenu, std::string const & unoSelector)
    {
        boost::optional<boost::property_tree::ptree> aMenuItem;
        for (const auto& aItemPair: aMenu)
        {
            boost::property_tree::ptree aItemValue = aItemPair.second;

            boost::optional<boost::property_tree::ptree&> aCommand = aItemValue.get_child_optional("command");
            if (aCommand && aCommand.get().data() == unoSelector )
            {
                aMenuItem = aItemValue;
                break;
            }
        }

        return aMenuItem;
    }

} // end anonymous namespace

void DesktopKitTest::testContextMenuCalc()
{
    COKitDocumentImpl* pDocument = loadDoc("sheet_with_image.ods", COKitDocumentType::SPREADSHEET);
    pDocument->initializeForRendering(nullptr);
    pDocument->registerCallback(&DesktopKitTest::callback, this);

    // Values in twips
    Point aPointOnImage(1150, 1100);
    pDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN,
                                      aPointOnImage.X(), aPointOnImage.Y(),
                                      1, 4, 0);
    Scheduler::ProcessEventsToIdle();

    TimeValue const aTimeValue = {2 , 0}; // 2 seconds max
    m_aContextMenuCondition.wait(aTimeValue);

    CPPUNIT_ASSERT( !m_aContextMenuResult.empty() );
    boost::optional<boost::property_tree::ptree&> aMenu = m_aContextMenuResult.get_child_optional("menu");
    CPPUNIT_ASSERT( aMenu );
    verifyContextMenuStructure( aMenu.get() );

    // tests for calc specific context menu
    // Cut is enabled
    {
        boost::optional<boost::property_tree::ptree> aMenuItem = getContextMenuItem(aMenu.get(), ".uno:Cut");
        CPPUNIT_ASSERT(aMenuItem);

        boost::optional<boost::property_tree::ptree&> aEnabled = aMenuItem.get().get_child_optional("enabled");
        CPPUNIT_ASSERT(aEnabled);
        CPPUNIT_ASSERT_EQUAL(aEnabled.get().data(), std::string("true"));
    }

    // Copy is enabled
    {
        boost::optional<boost::property_tree::ptree> aMenuItem = getContextMenuItem(aMenu.get(), ".uno:Copy");
        CPPUNIT_ASSERT(aMenuItem);

        boost::optional<boost::property_tree::ptree&> aEnabled = aMenuItem.get().get_child_optional("enabled");
        CPPUNIT_ASSERT(aEnabled);
        CPPUNIT_ASSERT_EQUAL(aEnabled.get().data(), std::string("true"));
    }

    // Paste is enabled
    {
        boost::optional<boost::property_tree::ptree> aMenuItem = getContextMenuItem(aMenu.get(), ".uno:Paste");
        CPPUNIT_ASSERT(aMenuItem);

        boost::optional<boost::property_tree::ptree&> aEnabled = aMenuItem.get().get_child_optional("enabled");
        CPPUNIT_ASSERT(aEnabled);
        CPPUNIT_ASSERT_EQUAL(aEnabled.get().data(), std::string("true"));
    }

    // Remove hyperlink is disabled
    {
        boost::optional<boost::property_tree::ptree> aMenuItem = getContextMenuItem(aMenu.get(), ".uno:RemoveHyperlink");
        CPPUNIT_ASSERT(aMenuItem);

        boost::optional<boost::property_tree::ptree&> aEnabled = aMenuItem.get().get_child_optional("enabled");
        CPPUNIT_ASSERT(aEnabled);
        CPPUNIT_ASSERT_EQUAL(aEnabled.get().data(), std::string("false"));
    }

    // open hyperlink is disabled
    {
        boost::optional<boost::property_tree::ptree> aMenuItem = getContextMenuItem(aMenu.get(), ".uno:OpenHyperlinkOnCursor");
        CPPUNIT_ASSERT(aMenuItem);

        boost::optional<boost::property_tree::ptree&> aEnabled = aMenuItem.get().get_child_optional("enabled");
        CPPUNIT_ASSERT(aEnabled);
        CPPUNIT_ASSERT_EQUAL(aEnabled.get().data(), std::string("false"));
    }

    // checkbutton tests
    {
        boost::optional<boost::property_tree::ptree> aMenuItem = getContextMenuItem(aMenu.get(), ".uno:AnchorMenu");
        CPPUNIT_ASSERT(aMenuItem);

        boost::optional<boost::property_tree::ptree&> aSubmenu = aMenuItem.get().get_child_optional("menu");
        CPPUNIT_ASSERT(aSubmenu);

        boost::optional<boost::property_tree::ptree> aMenuItemToPage = getContextMenuItem(aSubmenu.get(), ".uno:SetAnchorToPage");
        CPPUNIT_ASSERT(aMenuItemToPage);

        boost::optional<boost::property_tree::ptree> aMenuItemToCell = getContextMenuItem(aSubmenu.get(), ".uno:SetAnchorToCell");
        CPPUNIT_ASSERT(aMenuItemToCell);

        // these are radio buttons
        boost::optional<boost::property_tree::ptree&> aChecktypeToPage = aMenuItemToPage.get().get_child_optional("checktype");
        CPPUNIT_ASSERT(aChecktypeToPage);
        CPPUNIT_ASSERT_EQUAL(aChecktypeToPage.get().data(), std::string("radio"));

        boost::optional<boost::property_tree::ptree&> aChecktypeToCell = aMenuItemToCell.get().get_child_optional("checktype");
        CPPUNIT_ASSERT(aChecktypeToCell);
        CPPUNIT_ASSERT_EQUAL(aChecktypeToCell.get().data(), std::string("radio"));

        // ToPage is checked
        boost::optional<boost::property_tree::ptree&> aCheckedToPage = aMenuItemToPage.get().get_child_optional("checked");
        CPPUNIT_ASSERT(aCheckedToPage);
        CPPUNIT_ASSERT_EQUAL(aCheckedToPage.get().data(), std::string("true"));

        // ToCell is unchecked
        boost::optional<boost::property_tree::ptree&> aCheckedToCell = aMenuItemToCell.get().get_child_optional("checked");
        CPPUNIT_ASSERT(aCheckedToCell);
        CPPUNIT_ASSERT_EQUAL(aCheckedToCell.get().data(), std::string("false"));
    }
}

void DesktopKitTest::testContextMenuWriter()
{
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    pDocument->initializeForRendering(nullptr);
    pDocument->registerCallback(&DesktopKitTest::callback, this);

    Point aRandomPoint(1150, 1100);
    pDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN,
                                      aRandomPoint.X(), aRandomPoint.Y(),
                                      1, 4, 0);
    Scheduler::ProcessEventsToIdle();

    TimeValue const aTimeValue = {2 , 0}; // 2 seconds max
    m_aContextMenuCondition.wait(aTimeValue);

    CPPUNIT_ASSERT( !m_aContextMenuResult.empty() );
    boost::optional<boost::property_tree::ptree&> aMenu = m_aContextMenuResult.get_child_optional("menu");
    CPPUNIT_ASSERT( aMenu );
    verifyContextMenuStructure( aMenu.get() );

    // tests for writer specific context menu
   // Cut is disabled
    {
        boost::optional<boost::property_tree::ptree> aMenuItem = getContextMenuItem(aMenu.get(), ".uno:Cut");
        CPPUNIT_ASSERT(aMenuItem);

        boost::optional<boost::property_tree::ptree&> aEnabled = aMenuItem.get().get_child_optional("enabled");
        CPPUNIT_ASSERT(aEnabled);
        CPPUNIT_ASSERT_EQUAL(aEnabled.get().data(), std::string("false"));
    }

    // Copy is disabled
    {
        boost::optional<boost::property_tree::ptree> aMenuItem = getContextMenuItem(aMenu.get(), ".uno:Copy");
        CPPUNIT_ASSERT(aMenuItem);

        boost::optional<boost::property_tree::ptree&> aEnabled = aMenuItem.get().get_child_optional("enabled");
        CPPUNIT_ASSERT(aEnabled);
        CPPUNIT_ASSERT_EQUAL(aEnabled.get().data(), std::string("false"));
    }

    // Paste is enabled
    {
        boost::optional<boost::property_tree::ptree> aMenuItem = getContextMenuItem(aMenu.get(), ".uno:Paste");
        CPPUNIT_ASSERT(aMenuItem);

        boost::optional<boost::property_tree::ptree&> aEnabled = aMenuItem.get().get_child_optional("enabled");
        CPPUNIT_ASSERT(aEnabled);
        CPPUNIT_ASSERT_EQUAL(aEnabled.get().data(), std::string("true"));
    }
}

static void callbackCompressionTest(COKitCallbackType eType, const char* payload, void* data)
{
    std::vector<std::tuple<int, std::string>>* notifs = static_cast<std::vector<std::tuple<int, std::string>>*>(data);
    notifs->emplace_back(static_cast<int>(eType), std::string(payload ? payload : "(nil)"));
}

void DesktopKitTest::testNotificationCompression()
{
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    std::vector<std::tuple<int, std::string>> notifs;
    std::unique_ptr<CallbackFlushHandler> handler(new CallbackFlushHandler(pDocument, callbackCompressionTest, &notifs));
    handler->setViewId(KitHelper::getCurrentView());

    handler->queue(COKitCallbackType::INVALIDATE_VISIBLE_CURSOR, ""_ostr); // 0
    handler->queue(COKitCallbackType::TEXT_SELECTION, "15, 25, 15, 10"_ostr); // Superseded.
    handler->queue(COKitCallbackType::INVALIDATE_VISIBLE_CURSOR, ""_ostr); // Should be dropped.
    handler->queue(COKitCallbackType::INVALIDATE_TILES, "15, 25, 15, 10, 0, 0"_ostr); // 1
    handler->queue(COKitCallbackType::TEXT_SELECTION, "15, 25, 15, 10"_ostr); // Should be dropped.
    handler->queue(COKitCallbackType::TEXT_SELECTION, ""_ostr); // Superseded.
    handler->queue(COKitCallbackType::STATE_CHANGED, ""_ostr); // 2
    handler->queue(COKitCallbackType::STATE_CHANGED, ".uno:Bold"_ostr); // 3
    handler->queue(COKitCallbackType::STATE_CHANGED, ""_ostr); // 4
    handler->queue(COKitCallbackType::MOUSE_POINTER, "text"_ostr); // 5
    handler->queue(COKitCallbackType::INVALIDATE_TILES, "15, 25, 15, 10, 0, 0"_ostr); // Should be dropped.
    handler->queue(COKitCallbackType::INVALIDATE_TILES, "15, 25, 15, 10, 0, 0"_ostr); // Should be dropped.
    handler->queue(COKitCallbackType::MOUSE_POINTER, "text"_ostr); // Should be dropped.
    handler->queue(COKitCallbackType::TEXT_SELECTION_START, "15, 25, 15, 10"_ostr); // Superseded.
    handler->queue(COKitCallbackType::TEXT_SELECTION_END, "15, 25, 15, 10"_ostr); // Superseded.
    handler->queue(COKitCallbackType::TEXT_SELECTION, "15, 25, 15, 10"_ostr); // Superseded.
    handler->queue(COKitCallbackType::TEXT_SELECTION_START, "15, 25, 15, 10"_ostr); // Should be dropped.
    handler->queue(COKitCallbackType::TEXT_SELECTION_END, "15, 25, 15, 10"_ostr); // Should be dropped.
    handler->queue(COKitCallbackType::TEXT_SELECTION, ""_ostr); // 7
    handler->queue(COKitCallbackType::TEXT_SELECTION_START, "15, 25, 15, 10"_ostr); // 8
    handler->queue(COKitCallbackType::TEXT_SELECTION_END, "15, 25, 15, 10"_ostr); // 9
    handler->queue(COKitCallbackType::CELL_CURSOR, "15, 25, 15, 10"_ostr); // 10
    handler->queue(COKitCallbackType::CURSOR_VISIBLE, ""_ostr); // 11
    handler->queue(COKitCallbackType::CELL_CURSOR, "15, 25, 15, 10"_ostr); // Should be dropped.
    handler->queue(COKitCallbackType::CELL_FORMULA, "blah"_ostr); // 12
    handler->queue(COKitCallbackType::SET_PART, "1"_ostr); // 13
    handler->queue(COKitCallbackType::STATE_CHANGED, ".uno:AssignLayout=20"_ostr); // Superseded
    handler->queue(COKitCallbackType::CURSOR_VISIBLE, ""_ostr); // Should be dropped.
    handler->queue(COKitCallbackType::CELL_FORMULA, "blah"_ostr); // Should be dropped.
    handler->queue(COKitCallbackType::SET_PART, "1"_ostr); // Should be dropped.
    handler->queue(COKitCallbackType::STATE_CHANGED, ".uno:AssignLayout=1"_ostr); // 14

    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(14), notifs.size());

    size_t i = 0;
    CPPUNIT_ASSERT_EQUAL(int(COKitCallbackType::INVALIDATE_VISIBLE_CURSOR), std::get<0>(notifs[i]));
    CPPUNIT_ASSERT_EQUAL(std::string(""), std::get<1>(notifs[i++]));

    CPPUNIT_ASSERT_EQUAL(int(COKitCallbackType::INVALIDATE_TILES), std::get<0>(notifs[i]));
    CPPUNIT_ASSERT_EQUAL(std::string("15, 25, 15, 10, 0, 0"), std::get<1>(notifs[i++]));

    CPPUNIT_ASSERT_EQUAL(int(COKitCallbackType::STATE_CHANGED), std::get<0>(notifs[i]));
    CPPUNIT_ASSERT_EQUAL(std::string(""), std::get<1>(notifs[i++]));

    CPPUNIT_ASSERT_EQUAL(int(COKitCallbackType::STATE_CHANGED), std::get<0>(notifs[i]));
    CPPUNIT_ASSERT_EQUAL(std::string(".uno:Bold"), std::get<1>(notifs[i++]));

    CPPUNIT_ASSERT_EQUAL(int(COKitCallbackType::STATE_CHANGED), std::get<0>(notifs[i]));
    CPPUNIT_ASSERT_EQUAL(std::string(""), std::get<1>(notifs[i++]));

    CPPUNIT_ASSERT_EQUAL(int(COKitCallbackType::MOUSE_POINTER), std::get<0>(notifs[i]));
    CPPUNIT_ASSERT_EQUAL(std::string("text"), std::get<1>(notifs[i++]));

    CPPUNIT_ASSERT_EQUAL(int(COKitCallbackType::TEXT_SELECTION), std::get<0>(notifs[i]));
    CPPUNIT_ASSERT_EQUAL(std::string(""), std::get<1>(notifs[i++]));

    CPPUNIT_ASSERT_EQUAL(int(COKitCallbackType::TEXT_SELECTION_START), std::get<0>(notifs[i]));
    CPPUNIT_ASSERT_EQUAL(std::string("15, 25, 15, 10"), std::get<1>(notifs[i++]));

    CPPUNIT_ASSERT_EQUAL(int(COKitCallbackType::TEXT_SELECTION_END), std::get<0>(notifs[i]));
    CPPUNIT_ASSERT_EQUAL(std::string("15, 25, 15, 10"), std::get<1>(notifs[i++]));

    CPPUNIT_ASSERT_EQUAL(int(COKitCallbackType::CELL_CURSOR), std::get<0>(notifs[i]));
    CPPUNIT_ASSERT_EQUAL(std::string("15, 25, 15, 10"), std::get<1>(notifs[i++]));

    CPPUNIT_ASSERT_EQUAL(int(COKitCallbackType::CURSOR_VISIBLE), std::get<0>(notifs[i]));
    CPPUNIT_ASSERT_EQUAL(std::string(""), std::get<1>(notifs[i++]));

    CPPUNIT_ASSERT_EQUAL(int(COKitCallbackType::CELL_FORMULA), std::get<0>(notifs[i]));
    CPPUNIT_ASSERT_EQUAL(std::string("blah"), std::get<1>(notifs[i++]));

    CPPUNIT_ASSERT_EQUAL(int(COKitCallbackType::SET_PART), std::get<0>(notifs[i]));
    CPPUNIT_ASSERT_EQUAL(std::string("1"), std::get<1>(notifs[i++]));

    CPPUNIT_ASSERT_EQUAL(int(COKitCallbackType::STATE_CHANGED), std::get<0>(notifs[i]));
    CPPUNIT_ASSERT_EQUAL(std::string(".uno:AssignLayout=1"), std::get<1>(notifs[i++]));
}

void DesktopKitTest::testTrackedChangeMoveNotification()
{
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    std::vector<std::tuple<int, std::string>> notifs;
    std::unique_ptr<CallbackFlushHandler> handler(
        new CallbackFlushHandler(pDocument, callbackCompressionTest, &notifs));
    handler->setViewId(KitHelper::getCurrentView());

    // When a move reaches the same tracked change twice, and a state is set to the same value
    // twice, each in a flush of its own:
    for (const OString& rPayload : { ".uno:CurrentTrackedChangeId=1"_ostr, ".uno:Bold=true"_ostr })
    {
        handler->queue(COKitCallbackType::STATE_CHANGED, rPayload);
        Scheduler::ProcessEventsToIdle();
        handler->queue(COKitCallbackType::STATE_CHANGED, rPayload);
        Scheduler::ProcessEventsToIdle();
    }

    // Then both moves are reported, and the state once:
    // Without the fix, the second move was dropped as a state with the same value.
    CPPUNIT_ASSERT_EQUAL(size_t(3), notifs.size());
    CPPUNIT_ASSERT_EQUAL(std::string(".uno:CurrentTrackedChangeId=1"), std::get<1>(notifs[0]));
    CPPUNIT_ASSERT_EQUAL(std::string(".uno:CurrentTrackedChangeId=1"), std::get<1>(notifs[1]));
    CPPUNIT_ASSERT_EQUAL(std::string(".uno:Bold=true"), std::get<1>(notifs[2]));
}

namespace
{
size_t lcl_countWith(const std::vector<std::tuple<int, std::string>>& rNotifications,
                     std::string_view aText)
{
    return std::count_if(rNotifications.begin(), rNotifications.end(),
                         [aText](const std::tuple<int, std::string>& rNotification)
                         { return std::get<1>(rNotification).find(aText) != std::string::npos; });
}
}

void DesktopKitTest::testForkedChildSendsOnlyItsOwnMessages()
{
    // Given a view that has queued a dialog message, which is not sent yet:
    COKitImpl aOffice;
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    std::vector<std::tuple<int, std::string>> aNotifications;
    pDocument->registerCallback(&callbackCompressionTest, &aNotifications);
    Scheduler::ProcessEventsToIdle();
    CallbackFlushHandler* pHandler
        = pDocument->mpCallbackFlushHandlers[KitHelper::getCurrentView()].get();
    CPPUNIT_ASSERT(pHandler);
    pHandler->queue(COKitCallbackType::WINDOW,
                    R"({"id":"1111","action":"created","type":"dialog"})"_ostr);

    // When the process forks, and the forked process opens a dialog of its own:
    aOffice.setForkedChild(true);
    comphelper::ScopeGuard aParentAgain([&aOffice] { aOffice.setForkedChild(false); });
    aNotifications.clear();
    pHandler->queue(COKitCallbackType::WINDOW,
                    R"({"id":"2222","action":"created","type":"dialog"})"_ostr);
    Scheduler::ProcessEventsToIdle();

    // Then the forked process sends only its own dialog, and not the one queued before the fork:
    CPPUNIT_ASSERT_EQUAL(size_t(0), lcl_countWith(aNotifications, "1111"));
    CPPUNIT_ASSERT_EQUAL(size_t(1), lcl_countWith(aNotifications, "2222"));
}

namespace
{
// Queues a message from the sidebar about its font name box, with the given action type.
void lcl_queueSidebarAction(const OUString& rActionType)
{
    const OUString sSidebarId
        = OUString::number(reinterpret_cast<sal_uInt64>(SfxViewShell::Current())) + "sidebar";
    auto pData = std::make_unique<jsdialog::ActionDataMap>();
    (*pData)["action_type"_ostr] = rActionType;
    jsdialog::SendAction(sSidebarId, u"fontnamecombobox"_ustr, std::move(pData));
}
}

void DesktopKitTest::testForkedChildDropsQueuedDialogMessages()
{
    // Given a view with a sidebar, whose messages reach the client:
    COKitImpl aOffice;
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    std::vector<std::tuple<int, std::string>> aNotifications;
    pDocument->registerCallback(&callbackCompressionTest, &aNotifications);
    sfx2::sidebar::Sidebar::Setup(u"");
    Scheduler::ProcessEventsToIdle();
    lcl_queueSidebarAction(u"sent_before_fork"_ustr);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(size_t(1), lcl_countWith(aNotifications, "sent_before_fork"));

    // When the sidebar queues another message, and the process forks before it is sent:
    lcl_queueSidebarAction(u"queued_before_fork"_ustr);
    aOffice.setForkedChild(true);
    comphelper::ScopeGuard aParentAgain([&aOffice] { aOffice.setForkedChild(false); });
    Scheduler::ProcessEventsToIdle();

    // Then the forked process does not send it, because the parent process does:
    CPPUNIT_ASSERT_EQUAL(size_t(0), lcl_countWith(aNotifications, "queued_before_fork"));
}

namespace
{
void lcl_countCall(void* pCount, void*) { ++*static_cast<int*>(pCount); }
}

void DesktopKitTest::testForkedChildDropsPostedWork()
{
    // Given work that is posted to run later, and has not run yet:
    COKitImpl aOffice;
    loadDoc("blank_text.odt");
    Scheduler::ProcessEventsToIdle();
    int nPostedBeforeFork = 0;
    ImplSVEvent* pPostedBeforeFork
        = Application::PostUserEvent(LINK_NONMEMBER(&nPostedBeforeFork, lcl_countCall));
    CPPUNIT_ASSERT(pPostedBeforeFork);

    // When the process forks, and the forked process posts work of its own:
    aOffice.setForkedChild(true);
    comphelper::ScopeGuard aParentAgain([&aOffice] { aOffice.setForkedChild(false); });
    int nPostedAfterFork = 0;
    Application::PostUserEvent(LINK_NONMEMBER(&nPostedAfterFork, lcl_countCall));
    Scheduler::ProcessEventsToIdle();

    // Then the forked process runs only its own work, because the parent process runs the rest:
    CPPUNIT_ASSERT_EQUAL(0, nPostedBeforeFork);
    CPPUNIT_ASSERT_EQUAL(1, nPostedAfterFork);

    // And the work posted before the fork can still be removed.
    Application::RemoveUserEvent(pPostedBeforeFork);
}

void DesktopKitTest::testPaintedAreaOutlivesTheLastView()
{
    // A view that painted no tile gets no invalidation, its own edits included.
    // The document keeps what its views painted, for the next one to start from.
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");

    std::vector<std::tuple<int, std::string>> aNotificationList;
    pDocument->registerCallback(&callbackCompressionTest, &aNotificationList);

    const int nFirstView = KitHelper::getCurrentView();
    CallbackFlushHandler* pFirstHandler = pDocument->mpCallbackFlushHandlers[nFirstView].get();
    CPPUNIT_ASSERT(pFirstHandler);
    // The invalidation below is cropped against this, so keep it wider.
    pFirstHandler->tilePainted("-1"_ostr, 0, tools::Rectangle(0, 0, 15000, 15000));

    // The document is left loaded with no view at all.
    pDocument->registerCallback(nullptr, nullptr);
    CPPUNIT_ASSERT(pDocument->mpCallbackFlushHandlers.empty());

    // The view coming back has no live view to take the area from.
    aNotificationList.clear();
    pDocument->registerCallback(&callbackCompressionTest, &aNotificationList);

    const int nSecondView = KitHelper::getCurrentView();
    CallbackFlushHandler* pSecondHandler = pDocument->mpCallbackFlushHandlers[nSecondView].get();
    CPPUNIT_ASSERT(pSecondHandler);
    tools::Rectangle aInvalidated(0, 0, 1000, 1000);
    pSecondHandler->viewInvalidateTilesCallback(&aInvalidated, -1, 0);
    Scheduler::ProcessEventsToIdle();

    // Registering a view notifies of other things too, so count only these.
    // Without the area kept on the document this one is dropped.
    size_t nInvalidations = 0;
    for (const auto& rNotification : aNotificationList)
    {
        if (std::get<0>(rNotification) == int(COKitCallbackType::INVALIDATE_TILES))
            ++nInvalidations;
    }
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), nInvalidations);
}

void DesktopKitTest::testWriterVectorDeltaPush()
{
    // A view that asked for the primitives of a Writer page is pushed what changed on that page
    // after typing, without asking again.
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    std::vector<std::tuple<int, std::string>> aNotificationList;
    pDocument->registerCallback(callbackCompressionTest, &aNotificationList);

    std::stringstream aIdsStream(pDocument->getCommandValues(".uno:VectorPartIds"));
    boost::property_tree::ptree aIds;
    boost::property_tree::read_json(aIdsStream, aIds);
    const boost::property_tree::ptree& rIdList = aIds.get_child("ids");
    CPPUNIT_ASSERT(!rIdList.empty());
    const std::string aPartId = rIdList.begin()->second.get_value<std::string>();
    CPPUNIT_ASSERT(!aPartId.empty());
    pDocument->getCommandValues((".uno:VectorPrimitives?partid=" + aPartId).c_str());
    Scheduler::ProcessEventsToIdle();
    aNotificationList.clear();

    pDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    Scheduler::ProcessEventsToIdle();

    size_t nDeltaCount = 0;
    for (const auto& [nType, rPayload] : aNotificationList)
    {
        if (nType != static_cast<int>(COKitCallbackType::VECTOR_PRIMITIVES_DELTA))
            continue;
        ++nDeltaCount;
        // The payload names the page on its first line, and the delta follows.
        CPPUNIT_ASSERT(rPayload.starts_with(aPartId + "\n{"));
        CPPUNIT_ASSERT(rPayload.find("vectorprimitivesdelta") != std::string::npos);
    }
    CPPUNIT_ASSERT_EQUAL(size_t(1), nDeltaCount);
}

void DesktopKitTest::testVectorDeltaPushCoalescing()
{
    // Repeated part changes produce a single pushed vector
    // primitives delta when the queue flushes, delivered after
    // the queued messages.
    COKitDocumentImpl* pDocument = loadDoc("blank_presentation.odp");
    std::vector<std::tuple<int, std::string>> aNotificationList;
    std::unique_ptr<CallbackFlushHandler> handler(
        new CallbackFlushHandler(pDocument, callbackCompressionTest, &aNotificationList));
    handler->setViewId(KitHelper::getCurrentView());
    handler->setVectorRendering(0);

    // A part is named by its id, the page GUID, the same value the status message names it by.
    vcl::ITiledRenderable* pTiledRenderable
        = dynamic_cast<vcl::ITiledRenderable*>(pDocument->mxComponent.get());
    CPPUNIT_ASSERT(pTiledRenderable);
    const OString aPartId = pTiledRenderable->getPartId(0, 0);
    CPPUNIT_ASSERT(!aPartId.isEmpty());

    // The slide is served first, and then gets a rectangle, so there is a change to push.
    const OString aRequest = ".uno:VectorPrimitives?partid=" + aPartId;
    pDocument->getCommandValues(aRequest.getStr());
    uno::Reference<drawing::XDrawPagesSupplier> xPagesSupplier(pDocument->mxComponent,
                                                               uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPage> xPage(xPagesSupplier->getDrawPages()->getByIndex(0),
                                             uno::UNO_QUERY_THROW);
    uno::Reference<lang::XMultiServiceFactory> xFactory(pDocument->mxComponent,
                                                        uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XShape> xRectangle(
        xFactory->createInstance(u"com.sun.star.drawing.RectangleShape"_ustr),
        uno::UNO_QUERY_THROW);
    xRectangle->setSize(awt::Size(2000, 1000));
    xPage->add(xRectangle);

    tools::Rectangle aRectangle1(Point(10, 10), Size(20, 10));
    handler->viewInvalidateTilesCallback(&aRectangle1, 0, 0);
    handler->viewVectorPartChanged(aPartId, 0);
    handler->viewVectorPartChanged(aPartId, 0);

    Scheduler::ProcessEventsToIdle();

    size_t nDeltaCount = 0;
    for (const auto& rNotification : aNotificationList)
    {
        if (std::get<0>(rNotification) == static_cast<int>(COKitCallbackType::VECTOR_PRIMITIVES_DELTA))
            ++nDeltaCount;
    }
    CPPUNIT_ASSERT_EQUAL(size_t(1), nDeltaCount);

    CPPUNIT_ASSERT(!aNotificationList.empty());
    CPPUNIT_ASSERT_EQUAL(int(COKitCallbackType::VECTOR_PRIMITIVES_DELTA), std::get<0>(aNotificationList.back()));
    // The payload names the part on its first line, and the delta follows.
    const std::string& rPayload = std::get<1>(aNotificationList.back());
    CPPUNIT_ASSERT(rPayload.starts_with(std::string(aPartId) + "\n{"));
    CPPUNIT_ASSERT(rPayload.find("vectorprimitivesdelta") != std::string::npos);
}

void DesktopKitTest::testPresentationDrawnFromVectorsWhileAViewIs()
{
    // Given a presentation with two views:
    COKitDocumentImpl* pDocument = loadDoc("blank_presentation.odp");
    const int nFirstView = pDocument->getView();
    const int nSecondView = pDocument->createView();
    const ViewShellDocId nDocId = SfxViewShell::Current()->GetDocId();
    CPPUNIT_ASSERT(!comphelper::COKit::isDrawnFromVectors(nDocId));
    vcl::ITiledRenderable* pTiledRenderable
        = dynamic_cast<vcl::ITiledRenderable*>(pDocument->mxComponent.get());
    CPPUNIT_ASSERT(pTiledRenderable);
    const OString aRequest = ".uno:VectorPrimitives?partid=" + pTiledRenderable->getPartId(0, 0);

    // When both views ask for the primitives of a slide:
    pDocument->setView(nFirstView);
    pDocument->getCommandValues(aRequest.getStr());
    pDocument->setView(nSecondView);
    pDocument->getCommandValues(aRequest.getStr());

    // Then the presentation is drawn from vectors:
    CPPUNIT_ASSERT(comphelper::COKit::isDrawnFromVectors(nDocId));

    // And when the first view draws from tiles again, the second one still draws from vectors:
    pDocument->setView(nFirstView);
    pDocument->getCommandValues(".uno:DrawFromTiles");
    CPPUNIT_ASSERT(comphelper::COKit::isDrawnFromVectors(nDocId));

    // And when the second view draws from tiles too, no view draws from vectors any more:
    pDocument->setView(nSecondView);
    pDocument->getCommandValues(".uno:DrawFromTiles");
    CPPUNIT_ASSERT(!comphelper::COKit::isDrawnFromVectors(nDocId));
}

void DesktopKitTest::testTileInvalidationCompression()
{
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");

    // Single part merging
    {
        std::vector<std::tuple<int, std::string>> notifs;
        std::unique_ptr<CallbackFlushHandler> handler(new CallbackFlushHandler(pDocument, callbackCompressionTest, &notifs));
        handler->setViewId(KitHelper::getCurrentView());

        handler->queue(COKitCallbackType::INVALIDATE_TILES, "0, 0, 239, 239, 0, 0"_ostr);
        handler->queue(COKitCallbackType::INVALIDATE_TILES, "0, 0, 239, 239, 0, 0"_ostr);
        handler->queue(COKitCallbackType::INVALIDATE_TILES, "-100, -50, 500, 650, 0, 0"_ostr);
        handler->queue(COKitCallbackType::INVALIDATE_TILES, "0, 0, -32767, -32767, 0, 0"_ostr);
        handler->queue(COKitCallbackType::INVALIDATE_TILES, "100, 100, 200, 200, 0, 0"_ostr);

        Scheduler::ProcessEventsToIdle();

        CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), notifs.size());

        size_t i = 0;
        CPPUNIT_ASSERT_EQUAL(int(COKitCallbackType::INVALIDATE_TILES), std::get<0>(notifs[i]));
        CPPUNIT_ASSERT_EQUAL(std::string("0, 0, 400, 600, 0, 0"), std::get<1>(notifs[i++]));
    }

    // Part Number
    {
        std::vector<std::tuple<int, std::string>> notifs;
        std::unique_ptr<CallbackFlushHandler> handler(new CallbackFlushHandler(pDocument, callbackCompressionTest, &notifs));
        handler->setViewId(KitHelper::getCurrentView());

        handler->queue(COKitCallbackType::INVALIDATE_TILES, "0, 0, 239, 239, 0, 0"_ostr);
        handler->queue(COKitCallbackType::INVALIDATE_TILES, "0, 0, 200, 200, 1, 0"_ostr); // Different part
        handler->queue(COKitCallbackType::INVALIDATE_TILES, "0, 0, 0, 0, 2, 0"_ostr); // Invalid
        handler->queue(COKitCallbackType::INVALIDATE_TILES, "-121, -121, 200, 200, 0, 0"_ostr); // Inside first
        handler->queue(COKitCallbackType::INVALIDATE_TILES, "0, 0, -32767, -32767, 1, 0"_ostr); // Invalid

        Scheduler::ProcessEventsToIdle();

        CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), notifs.size());

        size_t i = 0;
        CPPUNIT_ASSERT_EQUAL(int(COKitCallbackType::INVALIDATE_TILES), std::get<0>(notifs[i]));
        CPPUNIT_ASSERT_EQUAL(std::string("0, 0, 200, 200, 1, 0"), std::get<1>(notifs[i++]));

        CPPUNIT_ASSERT_EQUAL(int(COKitCallbackType::INVALIDATE_TILES), std::get<0>(notifs[i]));
        CPPUNIT_ASSERT_EQUAL(std::string("0, 0, 239, 239, 0, 0"), std::get<1>(notifs[i++]));
    }

    // All Parts
    {
        std::vector<std::tuple<int, std::string>> notifs;
        std::unique_ptr<CallbackFlushHandler> handler(new CallbackFlushHandler(pDocument, callbackCompressionTest, &notifs));
        handler->setViewId(KitHelper::getCurrentView());

        handler->queue(COKitCallbackType::INVALIDATE_TILES, "0, 0, 239, 239, 0, 0"_ostr); // 0
        handler->queue(COKitCallbackType::INVALIDATE_TILES, "0, 0, 200, 200, 1, 0"_ostr); // 1: Different part
        handler->queue(COKitCallbackType::INVALIDATE_TILES, "0, 0, 0, 0, -1, 0"_ostr); // Invalid
        handler->queue(COKitCallbackType::INVALIDATE_TILES, "-121, -121, 200, 200, -1, 0"_ostr); // 0: All parts
        handler->queue(COKitCallbackType::INVALIDATE_TILES, "0, 0, -32767, -32767, -1, 0"_ostr); // Invalid
        handler->queue(COKitCallbackType::INVALIDATE_TILES, "-100, -100, 1200, 1200, -1, 0"_ostr); // 0: All parts
        handler->queue(COKitCallbackType::INVALIDATE_TILES, "0, 0, 239, 239, 3, 0"_ostr); // Overlapped
        handler->queue(COKitCallbackType::INVALIDATE_TILES, "1000, 1000, 1239, 1239, 2, 0"_ostr); // 1: Unique region

        Scheduler::ProcessEventsToIdle();

        CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), notifs.size());

        size_t i = 0;
        CPPUNIT_ASSERT_EQUAL(int(COKitCallbackType::INVALIDATE_TILES), std::get<0>(notifs[i]));
        CPPUNIT_ASSERT_EQUAL(std::string("0, 0, 1100, 1100, -1, 0"), std::get<1>(notifs[i++]));

        CPPUNIT_ASSERT_EQUAL(int(COKitCallbackType::INVALIDATE_TILES), std::get<0>(notifs[i]));
        CPPUNIT_ASSERT_EQUAL(std::string("1000, 1000, 1239, 1239, 2, 0"), std::get<1>(notifs[i++]));
    }

    // All Parts (partial)
    {
        std::vector<std::tuple<int, std::string>> notifs;
        std::unique_ptr<CallbackFlushHandler> handler(new CallbackFlushHandler(pDocument, callbackCompressionTest, &notifs));
        handler->setViewId(KitHelper::getCurrentView());

        handler->queue(COKitCallbackType::INVALIDATE_TILES, "0, 0, 200, 200, 0, 0"_ostr); // 0
        handler->queue(COKitCallbackType::INVALIDATE_TILES, "0, 0, 100, 100, 1, 0"_ostr); // 1: Different part
        handler->queue(COKitCallbackType::INVALIDATE_TILES, "0, 0, 0, 0, -1, 0"_ostr); // Invalid
        handler->queue(COKitCallbackType::INVALIDATE_TILES, "150, 150, 50, 50, -1, 0"_ostr); // 2: All-parts
        handler->queue(COKitCallbackType::INVALIDATE_TILES, "0, 0, -32767, -32767, -1, 0"_ostr); // Invalid
        handler->queue(COKitCallbackType::INVALIDATE_TILES, "150, 150, 40, 40, 3, 0"_ostr); // Overlapped w/ 2
        handler->queue(COKitCallbackType::INVALIDATE_TILES, "0, 0, 200, 200, 4, 0"_ostr); // 3: Unique
        handler->queue(COKitCallbackType::INVALIDATE_TILES, "1000, 1000, 1239, 1239, 1, 0"_ostr); // 4: Unique

        Scheduler::ProcessEventsToIdle();

        CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(5), notifs.size());

        size_t i = 0;
        CPPUNIT_ASSERT_EQUAL(int(COKitCallbackType::INVALIDATE_TILES), std::get<0>(notifs[i]));
        CPPUNIT_ASSERT_EQUAL(std::string("0, 0, 200, 200, 0, 0"), std::get<1>(notifs[i++]));

        CPPUNIT_ASSERT_EQUAL(int(COKitCallbackType::INVALIDATE_TILES), std::get<0>(notifs[i]));
        CPPUNIT_ASSERT_EQUAL(std::string("0, 0, 100, 100, 1, 0"), std::get<1>(notifs[i++]));

        CPPUNIT_ASSERT_EQUAL(int(COKitCallbackType::INVALIDATE_TILES), std::get<0>(notifs[i]));
        CPPUNIT_ASSERT_EQUAL(std::string("150, 150, 50, 50, -1, 0"), std::get<1>(notifs[i++]));

        CPPUNIT_ASSERT_EQUAL(int(COKitCallbackType::INVALIDATE_TILES), std::get<0>(notifs[i]));
        CPPUNIT_ASSERT_EQUAL(std::string("0, 0, 200, 200, 4, 0"), std::get<1>(notifs[i++]));

        CPPUNIT_ASSERT_EQUAL(int(COKitCallbackType::INVALIDATE_TILES), std::get<0>(notifs[i]));
        CPPUNIT_ASSERT_EQUAL(std::string("1000, 1000, 1239, 1239, 1, 0"), std::get<1>(notifs[i++]));
    }

    // Merge with "EMPTY"
    {
        std::vector<std::tuple<int, std::string>> notifs;
        std::unique_ptr<CallbackFlushHandler> handler(new CallbackFlushHandler(pDocument, callbackCompressionTest, &notifs));
        handler->setViewId(KitHelper::getCurrentView());

        handler->queue(COKitCallbackType::INVALIDATE_TILES, "0, 0, 239, 239, 0, 0"_ostr);
        handler->queue(COKitCallbackType::INVALIDATE_TILES, "EMPTY, 0, 0"_ostr);
        handler->queue(COKitCallbackType::INVALIDATE_TILES, "0, 0, 239, 240, 0, 0"_ostr);
        handler->queue(COKitCallbackType::INVALIDATE_TILES, "-121, -121, 300, 300, 0, 0"_ostr);
        handler->queue(COKitCallbackType::INVALIDATE_TILES, "0, 0, -32767, -32767, 0, 0"_ostr);

        Scheduler::ProcessEventsToIdle();

        CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), notifs.size());

        size_t i = 0;
        CPPUNIT_ASSERT_EQUAL(int(COKitCallbackType::INVALIDATE_TILES), std::get<0>(notifs[i]));
        CPPUNIT_ASSERT_EQUAL(std::string("EMPTY, 0, 0"), std::get<1>(notifs[i++]));
    }
}

void DesktopKitTest::testPartInInvalidation()
{
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    // Intersection and parts match -> merge.
    {
        std::vector<std::tuple<int, std::string>> notifs;
        std::unique_ptr<CallbackFlushHandler> handler(new CallbackFlushHandler(pDocument, callbackCompressionTest, &notifs));
        handler->setViewId(KitHelper::getCurrentView());

        handler->queue(COKitCallbackType::INVALIDATE_TILES, "10, 10, 20, 10, 0, 0"_ostr);
        handler->queue(COKitCallbackType::INVALIDATE_TILES, "20, 10, 20, 10, 0, 0"_ostr);

        Scheduler::ProcessEventsToIdle();

        CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), notifs.size());

        CPPUNIT_ASSERT_EQUAL(int(COKitCallbackType::INVALIDATE_TILES), std::get<0>(notifs[0]));
        CPPUNIT_ASSERT_EQUAL(std::string("10, 10, 30, 10, 0, 0"), std::get<1>(notifs[0]));
    }
    // No intersection -> don't merge.
    {
        std::vector<std::tuple<int, std::string>> notifs;
        std::unique_ptr<CallbackFlushHandler> handler(new CallbackFlushHandler(pDocument, callbackCompressionTest, &notifs));
        handler->setViewId(KitHelper::getCurrentView());

        handler->queue(COKitCallbackType::INVALIDATE_TILES, "10, 10, 20, 10, 0, 0"_ostr);
        handler->queue(COKitCallbackType::INVALIDATE_TILES, "40, 10, 20, 10, 0, 0"_ostr);

        Scheduler::ProcessEventsToIdle();

        CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), notifs.size());
    }
    // Intersection and parts don't match -> don't merge.
    {
        std::vector<std::tuple<int, std::string>> notifs;
        std::unique_ptr<CallbackFlushHandler> handler(new CallbackFlushHandler(pDocument, callbackCompressionTest, &notifs));
        handler->setViewId(KitHelper::getCurrentView());

        handler->queue(COKitCallbackType::INVALIDATE_TILES, "10, 10, 20, 10, 0, 0"_ostr);
        handler->queue(COKitCallbackType::INVALIDATE_TILES, "20, 10, 20, 10, 1, 0"_ostr);

        Scheduler::ProcessEventsToIdle();

        // This failed as RectangleAndPart::Create() always assumed no part in
        // payload, so this was merged -> it was 1.
        CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), notifs.size());
    }
}

static void callbackBinaryCallbackTest(COKitCallbackType eType, const char* payload, void* data)
{
    std::vector<std::tuple<int, std::string>>* notifs = static_cast<std::vector<std::tuple<int, std::string>>*>(data);
    notifs->emplace_back(static_cast<int>(eType), std::string(payload ? payload : "(nil)"));
}

void DesktopKitTest::testBinaryCallback()
{
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");

    const tools::Rectangle rect1(Point(10,15),Size(20,25));
    // -1 means all parts, so the invalidation carries the part it was given.
    const int nAllParts = -1;
    const OString aAllParts("-1"_ostr);
    const std::string rect1String(std::string(rect1.toString()) + ", -1, 0");
    // Verify that using queue() and viewInvalidateTilesCallback() has the same result.
    {
        std::vector<std::tuple<int, std::string>> notifs;
        std::unique_ptr<CallbackFlushHandler> handler(new CallbackFlushHandler(pDocument, callbackBinaryCallbackTest, &notifs));
        handler->setViewId(KitHelper::getCurrentView());

        handler->queue(COKitCallbackType::INVALIDATE_TILES, OString(rect1String));

        Scheduler::ProcessEventsToIdle();

        CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), notifs.size());
        CPPUNIT_ASSERT_EQUAL(int(COKitCallbackType::INVALIDATE_TILES), std::get<0>(notifs[0]));
        CPPUNIT_ASSERT_EQUAL(rect1String, std::get<1>(notifs[0]));
    }
    {
        std::vector<std::tuple<int, std::string>> notifs;
        std::unique_ptr<CallbackFlushHandler> handler(new CallbackFlushHandler(pDocument, callbackBinaryCallbackTest, &notifs));
        handler->setViewId(KitHelper::getCurrentView());

        handler->tilePainted(aAllParts, /*nMode=*/0, rect1);
        handler->viewInvalidateTilesCallback(&rect1, nAllParts, 0);

        Scheduler::ProcessEventsToIdle();

        CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), notifs.size());
        CPPUNIT_ASSERT_EQUAL(int(COKitCallbackType::INVALIDATE_TILES), std::get<0>(notifs[0]));
        CPPUNIT_ASSERT_EQUAL(rect1String, std::get<1>(notifs[0]));
    }
    // Verify that the "EMPTY" invalidation gets converted properly.
    {
        std::vector<std::tuple<int, std::string>> notifs;
        std::unique_ptr<CallbackFlushHandler> handler(new CallbackFlushHandler(pDocument, callbackBinaryCallbackTest, &notifs));
        handler->setViewId(KitHelper::getCurrentView());

        handler->tilePainted(aAllParts, /*nMode=*/0, rect1);
        handler->viewInvalidateTilesCallback(nullptr, nAllParts, 0);

        Scheduler::ProcessEventsToIdle();

        CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), notifs.size());
        CPPUNIT_ASSERT_EQUAL(int(COKitCallbackType::INVALIDATE_TILES), std::get<0>(notifs[0]));
        CPPUNIT_ASSERT_EQUAL(std::string("EMPTY, -1, 0"), std::get<1>(notifs[0]));
    }
}

void DesktopKitTest::testOmitInvalidate()
{
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    tools::Rectangle aRectangle{Point(0, 0), Size(10, 10)};

    {
        // Given a clean state:
        std::vector<std::tuple<int, std::string>> aCallbacks;
        std::unique_ptr<CallbackFlushHandler> pHandler(new CallbackFlushHandler(pDocument, callbackBinaryCallbackTest, &aCallbacks));
        pHandler->setViewId(0);

        // When emitting just an invalidation:
        pHandler->viewInvalidateTilesCallback(&aRectangle, /*nPart=*/0, /*nMode=*/0);

        // Then make sure that's filtered out:
        Scheduler::ProcessEventsToIdle();
        // Without the accompanying fix in place, this test would have failed with:
        // - Expected: 0
        // - Actual  : 1
        // i.e. invalidation was emitted when we haven't rendered any tiles yet.
        CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0), aCallbacks.size());
    }

    {
        // Given a clean state:
        std::vector<std::tuple<int, std::string>> aCallbacks;
        std::unique_ptr<CallbackFlushHandler> pHandler(new CallbackFlushHandler(pDocument, callbackBinaryCallbackTest, &aCallbacks));
        pHandler->setViewId(0);

        // When emitting an invalidation outside the painted area:
        pHandler->tilePainted(/*rPart=*/"0"_ostr, /*nMode=*/0, aRectangle);
        tools::Rectangle aElsewhere{Point(20, 20), Size(10, 10)};
        pHandler->viewInvalidateTilesCallback(&aElsewhere, /*nPart=*/0, /*nMode=*/0);

        // Then make sure that's filtered out:
        Scheduler::ProcessEventsToIdle();
        CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0), aCallbacks.size());
    }

    {
        // Given a clean state:
        std::vector<std::tuple<int, std::string>> aCallbacks;
        std::unique_ptr<CallbackFlushHandler> pHandler(new CallbackFlushHandler(pDocument, callbackBinaryCallbackTest, &aCallbacks));
        pHandler->setViewId(0);

        // When emitting an invalidation partly outside the painted area:
        pHandler->tilePainted(/*rPart=*/"0"_ostr, /*nMode=*/0, aRectangle);
        tools::Rectangle aLarger{Point(0, 0), Size(20, 10)};
        pHandler->viewInvalidateTilesCallback(&aLarger, /*nPart=*/0, /*nMode=*/0);

        // Then make sure that's cropped:
        Scheduler::ProcessEventsToIdle();
        CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), aCallbacks.size());
        CPPUNIT_ASSERT_EQUAL(int(COKitCallbackType::INVALIDATE_TILES), std::get<0>(aCallbacks[0]));
        // x, y, w, h, part, mode; so this is cropped.
        CPPUNIT_ASSERT_EQUAL(std::string("0, 0, 9, 9, 0, 0"), std::get<1>(aCallbacks[0]));
    }
}

void DesktopKitTest::test2ViewsOmitInvalidate()
{
    // Given a document with 2 views:
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    std::vector<std::tuple<int, std::string>> aCallbacks1;
    std::shared_ptr<CallbackFlushHandler> pHandler1(new CallbackFlushHandler(pDocument, callbackBinaryCallbackTest, &aCallbacks1));
    pHandler1->setViewId(0);
    pDocument->mpCallbackFlushHandlers[0] = pHandler1;
    std::vector<std::tuple<int, std::string>> aCallbacks2;
    std::shared_ptr<CallbackFlushHandler> pHandler2(new CallbackFlushHandler(pDocument, callbackBinaryCallbackTest, &aCallbacks2));
    pHandler2->setViewId(1);
    pDocument->mpCallbackFlushHandlers[1] = pHandler2;

    // When painting a tile for a larger area, and then 2 invalidates: the first view gets a smaller
    // invalidate, the second view gets a larger invalidate:
    tools::Rectangle aPaint{Point(0, 0), Size(20, 10)};
    pDocument->updateViewsForPaintedTile(/*nOrigViewId=*/0, /*rPart=*/"0"_ostr, /*nMode=*/0, aPaint);
    tools::Rectangle aSmaller{Point(0, 0), Size(10, 10)};
    pHandler1->viewInvalidateTilesCallback(&aSmaller, /*nPart=*/0, /*nMode=*/0);
    tools::Rectangle aLarger{Point(0, 0), Size(20, 10)};
    pHandler2->viewInvalidateTilesCallback(&aLarger, /*nPart=*/0, /*nMode=*/0);

    // Then make sure this larger invalidate for the 2nd view is not lost:
    Scheduler::ProcessEventsToIdle();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 0
    // i.e. the 2nd view's (larger) invalidate was lost.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), aCallbacks2.size());
    CPPUNIT_ASSERT_EQUAL(std::string("0, 0, 19, 9, 0, 0"), std::get<1>(aCallbacks2[0]));
}

void DesktopKitTest::testInput()
{
    // Load a Writer document, enable change recording and press a key.
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");

    Scheduler::ProcessEventsToIdle(); // Get focus & other bits setup.

    pDocument->postWindowExtTextInputEvent(0, COKitExtTextInputType::TEXTINPUT, "far");
    pDocument->postWindowExtTextInputEvent(0, COKitExtTextInputType::TEXTINPUT_END, "far");
    pDocument->postWindowExtTextInputEvent(0, COKitExtTextInputType::TEXTINPUT, " ");
    pDocument->postWindowExtTextInputEvent(0, COKitExtTextInputType::TEXTINPUT_END, " ");
    pDocument->postWindowExtTextInputEvent(0, COKitExtTextInputType::TEXTINPUT, "beyond");
    pDocument->postWindowExtTextInputEvent(0, COKitExtTextInputType::TEXTINPUT_END, "beyond");
    pDocument->postWindowExtTextInputEvent(0, COKitExtTextInputType::TEXTINPUT, " ");
    pDocument->postWindowExtTextInputEvent(0, COKitExtTextInputType::TEXTINPUT_END, " ");
    // Mis-spelled ...
    pDocument->postWindowExtTextInputEvent(0, COKitExtTextInputType::TEXTINPUT, "kovely");
    pDocument->postWindowExtTextInputEvent(0, COKitExtTextInputType::TEXTINPUT_END, "kovely");
    // Remove it again
    pDocument->removeTextContext(0, 6, 0);
    // Replace it with lovely
    pDocument->postWindowExtTextInputEvent(0, COKitExtTextInputType::TEXTINPUT, "lovely");
    pDocument->postWindowExtTextInputEvent(0, COKitExtTextInputType::TEXTINPUT_END, "lovely");
    pDocument->postWindowExtTextInputEvent(0, COKitExtTextInputType::TEXTINPUT, " ");
    pDocument->postWindowExtTextInputEvent(0, COKitExtTextInputType::TEXTINPUT_END, " ");

    // get the text ...
    pDocument->postUnoCommand(".uno:SelectAll", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    std::string aText = pDocument->getTextSelection("text/plain;charset=utf-8");
    CPPUNIT_ASSERT_EQUAL("far beyond lovely "_ostr, OString(aText));
}

void DesktopKitTest::testRedlineWriter()
{
    // Load a Writer document, enable change recording and press a key.
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    uno::Reference<beans::XPropertySet> xPropertySet(mxComponent, uno::UNO_QUERY);
    xPropertySet->setPropertyValue(u"RecordChanges"_ustr, cpo::uno::Any(true));
    pDocument->postKeyEvent(COKitKeyEventType::DOWN, 't', 0);
    pDocument->postKeyEvent(COKitKeyEventType::UP, 't', 0);
    Scheduler::ProcessEventsToIdle();

    // Get redline info.
    boost::property_tree::ptree aTree;
    std::string aJSON = pDocument->getCommandValues(".uno:AcceptTrackedChanges");
    std::stringstream aStream(aJSON);
    CPPUNIT_ASSERT(!aStream.str().empty());
    boost::property_tree::read_json(aStream, aTree);
    // Make sure that pressing a key creates exactly one redline.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), aTree.get_child("redlines").size());

    for (const boost::property_tree::ptree::value_type& rRedline : aTree.get_child("redlines"))
        // This failed with boost::property_tree::ptree_bad_path, as there were no description field.
        CPPUNIT_ASSERT_EQUAL(std::string("Insert \xE2\x80\x9Ct\xE2\x80\x9D"), rRedline.second.get<std::string>("description"));
            // U+201C LEFT DOUBLE QUOTATION MARK, U+201D RIGHT DOUBLE QUOTATION
            // MARK
}

void DesktopKitTest::testRedlineCalc()
{
    // Load a Writer document, enable change recording and press a key.
    COKitDocumentImpl* pDocument = loadDoc("sheets.ods");
    uno::Reference<beans::XPropertySet> xPropertySet(mxComponent, uno::UNO_QUERY);
    xPropertySet->setPropertyValue(u"RecordChanges"_ustr, cpo::uno::Any(true));
    pDocument->postKeyEvent(COKitKeyEventType::DOWN, 't', 0);
    pDocument->postKeyEvent(COKitKeyEventType::UP, 't', 0);
    pDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_RETURN);
    pDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_RETURN);
    Scheduler::ProcessEventsToIdle();

    // Get redline info.
    boost::property_tree::ptree aTree;
    std::string aJSON = pDocument->getCommandValues(".uno:AcceptTrackedChanges");
    std::stringstream aStream(aJSON);
    CPPUNIT_ASSERT(!aStream.str().empty());
    boost::property_tree::read_json(aStream, aTree);
    // Make sure that pressing a key creates exactly one redline.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), aTree.get_child("redlines").size());

    for (const boost::property_tree::ptree::value_type& rRedline : aTree.get_child("redlines"))
        // This failed with boost::property_tree::ptree_bad_path, as there were no description field.
        CPPUNIT_ASSERT_EQUAL(std::string("Cell B4 changed from '5' to 't'"), rRedline.second.get<std::string>("description"));
}

namespace {

struct RedlineInfo
{
    std::string action;
    std::string index;
    std::string author;
    std::string type;
    std::string comment;
    std::string description;
    std::string dateTime;
};

std::vector<RedlineInfo> getRedlineInfo(const boost::property_tree::ptree& redlineNode)
{
    std::vector<RedlineInfo> result;
    result.reserve(redlineNode.size());
    for (const auto& redline : redlineNode)
    {
        result.emplace_back();
        result.back().index = redline.second.get<std::string>("index");
        result.back().author = redline.second.get<std::string>("author");
        result.back().type = redline.second.get<std::string>("type");
        result.back().comment = redline.second.get<std::string>("comment");
        result.back().description = redline.second.get<std::string>("description");
        result.back().dateTime = redline.second.get<std::string>("dateTime");
        if (auto oAction = redline.second.get_optional<std::string>("action"))
            result.back().action = *oAction;
    }

    return result;
}

std::vector<RedlineInfo> getRedlineInfo(COKitDocumentImpl* pDocument)
{
    std::string json
        = pDocument->getCommandValues(".uno:AcceptTrackedChanges");
    std::stringstream stream(json);
    CPPUNIT_ASSERT(!stream.str().empty());
    boost::property_tree::ptree tree;
    boost::property_tree::read_json(stream, tree);
    return getRedlineInfo(tree.get_child("redlines"));
}

class ViewCallback
{
    COKitDocumentImpl* mpDocument;
    int mnView;
public:
    OString m_aCellFormula;
    boost::property_tree::ptree m_JSONDialog;
    std::vector<std::string> m_aJSDialogPayloads;
    int m_nTableSelectionCount;
    int m_nColorPaletteCallbackCount = 0;
    bool m_bEmptyTableSelection;
    bool m_bTilesInvalidated;
    bool m_bZeroCursor;
    bool m_stateBold;
    tools::Rectangle m_aOwnCursor;
    /// The character offset of the own cursor in its paragraph, -1 before any.
    int m_nOwnCursorIndex = -1;
    boost::property_tree::ptree m_aCommentCallbackResult;
    int m_nComments = 0;
    int m_nDocSizeChanged = 0;
    int m_nTextViewSelection = 0;
    /// How many times the view was told that its own cursor is hidden.
    int m_nCursorHidden = 0;
    int m_nNotebookbarMessages = 0;
    bool m_bNotebookbarHasOwnFontNameBox = false;
    OString m_aLastContext;
    boost::property_tree::ptree m_aColorPaletteCallbackResult;
    /// Whether any COLOR_PALETTES message had the installed palettes.
    bool m_bColorPalettesWithPalettes = false;
    RedlineInfo m_aLastRedlineInfo;
    std::string m_searchTerm;
    int m_findReplaceDialogId;
    unsigned long long m_posSizeDialogId = 0;

    ViewCallback(COKitDocumentImpl* pDocument)
        : mpDocument(pDocument),
          m_nTableSelectionCount(0),
          m_bEmptyTableSelection(false),
          m_bTilesInvalidated(false),
          m_bZeroCursor(false),
          m_stateBold(false)
    {
        mnView = KitHelper::getCurrentView();
        mpDocument->registerCallback(&ViewCallback::callback, this);
    }

    ~ViewCallback()
    {
        mpDocument->setView(mnView);
        mpDocument->registerCallback(nullptr, nullptr);
    }

    static void callback(COKitCallbackType eType, const char* pPayload, void* pData)
    {
        static_cast<ViewCallback*>(pData)->callbackImpl(eType, pPayload);
    }

    void callbackImpl(COKitCallbackType eType, const char* pPayload)
    {
        OString aPayload(pPayload);
        switch (eType)
        {
        case COKitCallbackType::INVALIDATE_TILES:
        {
            m_bTilesInvalidated = true;
        }
        break;
        case COKitCallbackType::INVALIDATE_VISIBLE_CURSOR:
        {
            std::stringstream aStream(pPayload);
            boost::property_tree::ptree aTree;
            boost::property_tree::read_json(aStream, aTree);
            OString aRectangle(aTree.get_child("rectangle").get_value<std::string>());

            if (aRectangle == "EMPTY")
                return;
            m_nOwnCursorIndex = aTree.get<int>("index", -1);
            cpo::uno::Sequence<OUString> aSeq
                = comphelper::string::convertCommaSeparated(OUString::fromUtf8(aRectangle));
            CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(4), aSeq.getLength());
            m_aOwnCursor.SetLeft(aSeq[0].toInt32());
            m_aOwnCursor.SetTop(aSeq[1].toInt32());
            m_aOwnCursor.setWidth(aSeq[2].toInt32());
            m_aOwnCursor.setHeight(aSeq[3].toInt32());

            if (m_aOwnCursor.Left() == 0 && m_aOwnCursor.Top() == 0)
                m_bZeroCursor = true;
        }
        break;
        case COKitCallbackType::CURSOR_VISIBLE:
        {
            if (aPayload == "false")
                ++m_nCursorHidden;
        }
        break;
        case COKitCallbackType::COMMENT:
        {
            ++m_nComments;
            m_aCommentCallbackResult.clear();
            std::stringstream aStream(pPayload);
            boost::property_tree::read_json(aStream, m_aCommentCallbackResult);
            m_aCommentCallbackResult = m_aCommentCallbackResult.get_child("comment");
        }
        break;
        case COKitCallbackType::DOCUMENT_SIZE_CHANGED:
        {
            ++m_nDocSizeChanged;
        }
        break;
        case COKitCallbackType::CONTEXT_CHANGED:
        {
            m_aLastContext = aPayload;
        }
        break;
        case COKitCallbackType::TEXT_VIEW_SELECTION:
        {
            ++m_nTextViewSelection;
        }
        break;
        case COKitCallbackType::CELL_FORMULA:
        {
            m_aCellFormula = aPayload;
        }
        break;
        case COKitCallbackType::TABLE_SELECTED:
        {
            m_bEmptyTableSelection = (std::string(pPayload).compare("{ }") == 0);
            ++m_nTableSelectionCount;
        }
        break;
        case COKitCallbackType::COLOR_PALETTES:
        {
            m_aColorPaletteCallbackResult.clear();
            std::stringstream aStream(pPayload);
            boost::property_tree::read_json(aStream, m_aColorPaletteCallbackResult);
            if (m_aColorPaletteCallbackResult.get_child_optional("Palettes"))
                m_bColorPalettesWithPalettes = true;
            ++m_nColorPaletteCallbackCount;
        }
        break;
        case COKitCallbackType::WINDOW:
        {
            m_JSONDialog.clear();
            std::stringstream aStream(pPayload);
            boost::property_tree::read_json(aStream, m_JSONDialog);

            if (m_JSONDialog.find("title") != m_JSONDialog.not_found() && m_JSONDialog.get_child("title").get_value<std::string>() == "Find and Replace")
            {
                m_findReplaceDialogId = std::atoi(m_JSONDialog.get_child("id").get_value<std::string>().c_str());
                // Set search term to something random and make sure it is read from incoming JSON (COKitCallbackType::JSDIALOG).
                m_searchTerm = "something random";
            }
        }
        break;
        case COKitCallbackType::JSDIALOG:
        {
            m_aJSDialogPayloads.emplace_back(pPayload);
            m_JSONDialog.clear();
            std::stringstream aStream(pPayload);
            boost::property_tree::read_json(aStream, m_JSONDialog);

            if (m_JSONDialog.find("jsontype") != m_JSONDialog.not_found()
                && m_JSONDialog.get_child("jsontype").get_value<std::string>() == "notebookbar")
            {
                ++m_nNotebookbarMessages;
                if (std::string_view(pPayload).find("\"id\": \"fontnamecombobox\"")
                    != std::string_view::npos)
                    m_bNotebookbarHasOwnFontNameBox = true;
            }

            if (m_JSONDialog.find("jsontype") != m_JSONDialog.not_found() && m_JSONDialog.get_child("jsontype").get_value<std::string>() == "dialog")
            {
                if (m_JSONDialog.find("title") != m_JSONDialog.not_found()
                    && m_JSONDialog.get_child("title").get_value<std::string>() == "Position and Size")
                {
                    // The full dialog dump can contain two top level "id" keys: the
                    // widget id string and the numeric kit window id. Take the numeric one.
                    for (const auto& rPair : m_JSONDialog)
                    {
                        if (rPair.first != "id")
                            continue;
                        const std::string sId = rPair.second.get_value<std::string>();
                        if (unsigned long long nId = std::strtoull(sId.c_str(), nullptr, 10))
                            m_posSizeDialogId = nId;
                    }
                }
                if (m_JSONDialog.find("data") != m_JSONDialog.not_found())
                {
                    if (m_JSONDialog.get_child("data").find("control_id") != m_JSONDialog.get_child("data").not_found())
                    {
                        if (m_JSONDialog.get_child("data").get_child("control_id").get_value<std::string>() == "searchterm")
                        {
                            if (m_JSONDialog.get_child("data").find("text") != m_JSONDialog.get_child("data").not_found())
                            {
                                m_searchTerm = m_JSONDialog.get_child("data").get_child("text").get_value<std::string>();
                            }
                        }
                    }
                }
            }
        }
        break;
        case COKitCallbackType::REDLINE_TABLE_SIZE_CHANGED:
        case COKitCallbackType::REDLINE_TABLE_ENTRY_MODIFIED:
        {
            std::stringstream aStream(pPayload);
            boost::property_tree::ptree tree;
            boost::property_tree::read_json(aStream, tree);
            auto redlines = getRedlineInfo(tree);
            CPPUNIT_ASSERT_EQUAL(size_t(1), redlines.size());
            m_aLastRedlineInfo = redlines[0];
        }
        break;
        case COKitCallbackType::STATE_CHANGED:
        {
            if (aPayload.startsWith(".uno:Bold="))
            {
                m_stateBold = aPayload.copy(".uno:Bold="_ostr.getLength()).toBoolean();
            }
        }
        break;
        default:
        break;
        }
    }
};

}

void DesktopKitTest::testInputInPlaceSpreadsheet()
{
    // Given a slide with a spreadsheet active in place, its B2 at (3037, 2473) twips on the slide,
    // with 777 typed into B2:
    COKitDocumentImpl* pDocument = loadDocUrl(
        m_directories.getURLFromSrc(u"sd/qa/unit/tiledrendering/data/embedded-spreadsheet.odp"),
        COKitDocumentType::PRESENTATION);
    ViewCallback aView(pDocument);
    Scheduler::ProcessEventsToIdle();
    const int nX = 3037;
    const int nY = 2473;
    for (int nCount : { 1, 2, 1 })
    {
        pDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, nX, nY, nCount, MOUSE_LEFT, 0);
        pDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, nX, nY, nCount, MOUSE_LEFT, 0);
        Scheduler::ProcessEventsToIdle();
    }
    for (char c : { '7', '7', '7' })
    {
        pDocument->postKeyEvent(COKitKeyEventType::DOWN, c, 0);
        pDocument->postKeyEvent(COKitKeyEventType::UP, c, 0);
    }
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(3, aView.m_nOwnCursorIndex);

    // When the last character is taken away, as the client does for backspace:
    pDocument->removeTextContext(0, 1, 0);
    Scheduler::ProcessEventsToIdle();

    // Then the cursor is after the second character. Without the fix, the spreadsheet did not
    // take the backspace, and the cell kept its three characters.
    CPPUNIT_ASSERT_EQUAL(2, aView.m_nOwnCursorIndex);
}

void DesktopKitTest::testCommandInPlaceSpreadsheet()
{
    // Given a slide with a spreadsheet active in place, its B2 at (3037, 2473) twips on the slide,
    // with the cell cursor on B2:
    COKitDocumentImpl* pDocument = loadDocUrl(
        m_directories.getURLFromSrc(u"sd/qa/unit/tiledrendering/data/embedded-spreadsheet.odp"),
        COKitDocumentType::PRESENTATION);
    // the states of the commands are sent, as for a client
    pDocument->initializeForRendering("{}");
    ViewCallback aView(pDocument);
    Scheduler::ProcessEventsToIdle();
    for (int nCount : { 1, 2, 1 })
    {
        pDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, 3037, 2473, nCount, MOUSE_LEFT,
                                  0);
        pDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, 3037, 2473, nCount, MOUSE_LEFT, 0);
        Scheduler::ProcessEventsToIdle();
    }
    aView.m_stateBold = false;

    // When the client asks for bold:
    pDocument->postUnoCommand(".uno:Bold", nullptr, false);
    Scheduler::ProcessEventsToIdle();

    // Then the cell is bold, and the spreadsheet says so. Without the fix, the command went to the
    // slide, which has no text selected to make bold.
    CPPUNIT_ASSERT(aView.m_stateBold);

    // And once the spreadsheet is left by a press on the slide below it, the slide gives the state
    // again, though its own did not change while the spreadsheet was active.
    pDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, 8000, 8300, 1, MOUSE_LEFT, 0);
    pDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, 8000, 8300, 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!aView.m_stateBold);
}

void DesktopKitTest::testTextCursorAtUnknownObjectInPresentation()
{
    // Given a view that typed into the title of the first slide:
    COKitDocumentImpl* pDocument = loadDoc("2slides.odp");
    pDocument->initializeForRendering("{}");
    ViewCallback aView(pDocument);
    for (int nKeyCode : { awt::Key::TAB, awt::Key::RETURN })
    {
        pDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, nKeyCode);
        pDocument->postKeyEvent(COKitKeyEventType::UP, 0, nKeyCode);
        Scheduler::ProcessEventsToIdle();
    }
    pDocument->postKeyEvent(COKitKeyEventType::DOWN, 'a', 0);
    pDocument->postKeyEvent(COKitKeyEventType::UP, 'a', 0);
    Scheduler::ProcessEventsToIdle();
    const int nIndex = aView.m_nOwnCursorIndex;
    CPPUNIT_ASSERT(nIndex > 0);
    aView.m_nOwnCursorIndex = -1;

    // When the client puts the caret into an object that is not the one being edited:
    pDocument->postUnoCommand(".uno:SetTextCursor?object=999999&paragraph=0&index=0", nullptr,
                              false);
    Scheduler::ProcessEventsToIdle();

    // Then the view is told again where its caret is. Without the fix in place, this test would
    // have crashed: a presentation view was asked for a caret update that it does not give.
    CPPUNIT_ASSERT_EQUAL(nIndex, aView.m_nOwnCursorIndex);
}

void DesktopKitTest::testTextCursorAfterTextEditEndedInPresentation()
{
    // Given a view that typed into the title of the first slide and then left the text edit:
    COKitDocumentImpl* pDocument = loadDoc("2slides.odp");
    pDocument->initializeForRendering("{}");
    ViewCallback aView(pDocument);
    for (int nKeyCode : { awt::Key::TAB, awt::Key::RETURN })
    {
        pDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, nKeyCode);
        pDocument->postKeyEvent(COKitKeyEventType::UP, 0, nKeyCode);
        Scheduler::ProcessEventsToIdle();
    }
    pDocument->postKeyEvent(COKitKeyEventType::DOWN, 'a', 0);
    pDocument->postKeyEvent(COKitKeyEventType::UP, 'a', 0);
    Scheduler::ProcessEventsToIdle();
    pDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::ESCAPE);
    pDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::ESCAPE);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!SfxViewShell::Current()->GetDrawView()->IsTextEdit());
    aView.m_nOwnCursorIndex = -1;

    // When the client still puts a caret into the text of a drawing object, as it does for a
    // caret it moved itself once the caret is hidden:
    pDocument->postUnoCommand(".uno:SetTextCursor?object=1&paragraph=0&index=0", nullptr, false);
    Scheduler::ProcessEventsToIdle();

    // Then no caret is reported, as no text is edited. Without the fix in place, this test would
    // have crashed: a presentation view was asked for a caret update that it does not give.
    CPPUNIT_ASSERT_EQUAL(-1, aView.m_nOwnCursorIndex);
}

void DesktopKitTest::testTextCursorWithoutTextEditInSpreadsheet()
{
    // Given a spreadsheet without a text edit:
    COKitDocumentImpl* pDocument = loadDoc("empty.ods");
    pDocument->initializeForRendering("{}");
    ViewCallback aView(pDocument);
    Scheduler::ProcessEventsToIdle();

    // When the client puts the caret into the text of a drawing object:
    pDocument->postUnoCommand(".uno:SetTextCursor?object=1&paragraph=0&index=0", nullptr, false);
    Scheduler::ProcessEventsToIdle();

    // Then no caret is reported. Without the fix in place, this test would have crashed: a
    // spreadsheet view was asked for a caret update that it does not give.
    CPPUNIT_ASSERT_EQUAL(-1, aView.m_nOwnCursorIndex);
}

void DesktopKitTest::testTextCursorAtUnknownObjectInWriterShape()
{
    // Given a Writer view that typed into a new rectangle, its caret in the rectangle and the
    // cursor of the text at the start of the empty page:
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    pDocument->initializeForRendering("{}");
    ViewCallback aView(pDocument);
    Scheduler::ProcessEventsToIdle();
    pDocument->postUnoCommand(".uno:BasicShapes.rectangle", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    pDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::RETURN);
    pDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::RETURN);
    Scheduler::ProcessEventsToIdle();
    for (char c : { 'a', 'b', 'c' })
    {
        pDocument->postKeyEvent(COKitKeyEventType::DOWN, c, 0);
        pDocument->postKeyEvent(COKitKeyEventType::UP, c, 0);
    }
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(SfxViewShell::Current()->GetDrawView()->IsTextEdit());
    CPPUNIT_ASSERT_EQUAL(3, aView.m_nOwnCursorIndex);
    aView.m_nOwnCursorIndex = -1;

    // When the client puts the caret into an object that the document does not have:
    pDocument->postUnoCommand(".uno:SetTextCursor?object=999999&paragraph=0&index=0", nullptr,
                              false);
    Scheduler::ProcessEventsToIdle();

    // Then the rectangle still edits its text, and the view is told last that its caret is in
    // the rectangle. Without the fix in place, this test would have failed: the cursor of the
    // text of the page was sent after the caret of the rectangle.
    CPPUNIT_ASSERT(SfxViewShell::Current()->GetDrawView()->IsTextEdit());
    CPPUNIT_ASSERT_EQUAL(3, aView.m_nOwnCursorIndex);
}

void DesktopKitTest::testPaintPartTile()
{
    // Load an impress doc of 2 slides.
//    ViewCallback aView1;
//    ViewCallback aView2;
    COKitDocumentImpl* pDocument = loadDoc("2slides.odp");
    pDocument->initializeForRendering("{}");
//    pDocument->registerCallback(&ViewCallback::callback, &aView1);
    int nView1 = pDocument->getView();

    // Create a second view.
    pDocument->createView();
    pDocument->initializeForRendering("{}");
//    pDocument->registerCallback(&ViewCallback::callback, &aView2);

    // Go to the second slide in the second view. The boundary names a slide by
    // its part identifier, the page's GUID.
    const std::string aSecondSlide = pDocument->getPartId(1, 0);
    pDocument->setPart(aSecondSlide.c_str());

    // Switch back to the first view and start typing.
    pDocument->setView(nView1);
    pDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::TAB);
    pDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::TAB);
    pDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    Scheduler::ProcessEventsToIdle();

    // Call paintPartTile() to paint the second part (in whichever view it finds suitable for this).
    unsigned char pPixels[256 * 256 * 4];
    pDocument->paintPartTile(pPixels, aSecondSlide.c_str(), 0, 256, 256, 0, 0, 256, 256);

    // Type again.
    Scheduler::ProcessEventsToIdle();
//    aView1.m_bTilesInvalidated = false;
    pDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    Scheduler::ProcessEventsToIdle();
    // This failed: paintPartTile() (as a side-effect) ended the text edit of
    // the first view, so there were no invalidations.
    //CPPUNIT_ASSERT(aView1.m_bTilesInvalidated);
}

void DesktopKitTest::testPaintPartTileKeepsTextEditCursor()
{
    // Given a view that types into the title of the first slide:
    COKitDocumentImpl* pDocument = loadDoc("2slides.odp");
    pDocument->initializeForRendering("{}");
    const int nView1 = pDocument->getView();
    ViewCallback aView1(pDocument);
    auto typeIntoFirstShape = [pDocument](char cText) {
        pDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::TAB);
        pDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::TAB);
        Scheduler::ProcessEventsToIdle();
        pDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::RETURN);
        pDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::RETURN);
        Scheduler::ProcessEventsToIdle();
        pDocument->postKeyEvent(COKitKeyEventType::DOWN, cText, 0);
        pDocument->postKeyEvent(COKitKeyEventType::UP, cText, 0);
        Scheduler::ProcessEventsToIdle();
    };
    typeIntoFirstShape('a');

    // And a second view that types into the title of the second slide:
    pDocument->createView();
    pDocument->initializeForRendering("{}");
    ViewCallback aView2(pDocument);
    const std::string aSecondSlide = pDocument->getPartId(1, 0);
    pDocument->setPart(aSecondSlide.c_str());
    Scheduler::ProcessEventsToIdle();
    typeIntoFirstShape('b');

    // When the first view paints a preview of the second slide:
    pDocument->setView(nView1);
    const tools::Rectangle aCursor = aView1.m_aOwnCursor;
    aView1.m_nCursorHidden = 0;
    std::vector<unsigned char> aPixels(256 * 256 * 4);
    pDocument->paintPartTile(aPixels, aSecondSlide.c_str(), 0, 256, 256, 0, 0, 15000, 15000,
                             /*bIsPreview=*/true);
    Scheduler::ProcessEventsToIdle();

    // Then the first view keeps its cursor where it types, and the cursor stays visible.
    // Without the fix in place, this test would have failed: the first view was told that
    // its cursor is at the cursor of the second view, on the second slide, and hidden.
    CPPUNIT_ASSERT_EQUAL(0, aView1.m_nCursorHidden);
    CPPUNIT_ASSERT_EQUAL(aCursor, aView1.m_aOwnCursor);
}

void DesktopKitTest::testPaintPartTileKeepsTextSelection()
{
    // A view keeps the text it has selected while a tile of a slide that another view edits is
    // painted. The document turns form design mode off, as saved presentations usually do.
    COKitDocumentImpl* pDocument = loadDoc("two-slides-form-design-mode-off.fodp");
    pDocument->initializeForRendering("{}");
    const int nView1 = pDocument->getView();
    auto pressKey = [pDocument](int nCharCode, int nKeyCode) {
        pDocument->postKeyEvent(COKitKeyEventType::DOWN, nCharCode, nKeyCode);
        pDocument->postKeyEvent(COKitKeyEventType::UP, nCharCode, nKeyCode);
        Scheduler::ProcessEventsToIdle();
    };
    auto typeIntoFirstShape = [&pressKey](std::string_view aText) {
        pressKey(0, awt::Key::TAB);
        pressKey(0, awt::Key::RETURN);
        for (char cText : aText)
            pressKey(cText, 0);
    };
    typeIntoFirstShape("abc");
    pressKey(0, KEY_SHIFT | KEY_LEFT);
    pressKey(0, KEY_SHIFT | KEY_LEFT);
    CPPUNIT_ASSERT_EQUAL(std::string("bc"),
                         pDocument->getTextSelection("text/plain;charset=utf-8"));

    // The second view types on the second slide. A view in text edit does not paint for another
    // view, so the paint below has to move the first view to the second slide and back.
    pDocument->createView();
    pDocument->initializeForRendering("{}");
    const std::string aSecondSlide = pDocument->getPartId(1, 0);
    pDocument->setPart(aSecondSlide.c_str());
    Scheduler::ProcessEventsToIdle();
    typeIntoFirstShape("x");

    pDocument->setView(nView1);
    std::vector<unsigned char> aPixels(256 * 256 * 4);
    pDocument->paintPartTile(aPixels, aSecondSlide.c_str(), 0, 256, 256, 0, 0, 15000, 15000);
    Scheduler::ProcessEventsToIdle();

    // Without the fix in place, this test would have failed: the selection had collapsed to its
    // end, so nothing was selected.
    CPPUNIT_ASSERT_EQUAL(std::string("bc"),
                         pDocument->getTextSelection("text/plain;charset=utf-8"));
}

void DesktopKitTest::testPaintPartTileThroughEditingViewKeepsTextSelection()
{
    // A view can still extend the text it has selected after a view that edits text on another
    // slide paints a tile of the slide the first view edits.
    COKitDocumentImpl* pDocument = loadDoc("two-slides-form-design-mode-off.fodp");
    pDocument->initializeForRendering("{}");
    const int nView1 = pDocument->getView();
    const std::string aFirstSlide = pDocument->getPartId(0, 0);
    auto pressKey = [pDocument](int nCharCode, int nKeyCode) {
        pDocument->postKeyEvent(COKitKeyEventType::DOWN, nCharCode, nKeyCode);
        pDocument->postKeyEvent(COKitKeyEventType::UP, nCharCode, nKeyCode);
        Scheduler::ProcessEventsToIdle();
    };
    auto typeIntoFirstShape = [&pressKey](std::string_view aText) {
        pressKey(0, awt::Key::TAB);
        pressKey(0, awt::Key::RETURN);
        for (char cText : aText)
            pressKey(cText, 0);
    };
    typeIntoFirstShape("abc");
    pressKey(0, KEY_SHIFT | KEY_LEFT);
    pressKey(0, KEY_SHIFT | KEY_LEFT);
    CPPUNIT_ASSERT_EQUAL(std::string("bc"),
                         pDocument->getTextSelection("text/plain;charset=utf-8"));

    // The second view types on the second slide. A view in text edit does not paint for another
    // view, so the paint below has to move the second view to the first slide and back.
    pDocument->createView();
    pDocument->initializeForRendering("{}");
    pDocument->setPart(pDocument->getPartId(1, 0).c_str());
    Scheduler::ProcessEventsToIdle();
    typeIntoFirstShape("x");

    std::vector<unsigned char> aPixels(256 * 256 * 4);
    pDocument->paintPartTile(aPixels, aFirstSlide.c_str(), 0, 256, 256, 0, 0, 15000, 15000);
    Scheduler::ProcessEventsToIdle();

    // The first view extends its selection by one more character.
    pDocument->setView(nView1);
    pressKey(0, KEY_SHIFT | KEY_LEFT);

    // Without the fix in place, this test would have failed: the selection had lost its start,
    // so it started again at the cursor and only "a" was selected.
    CPPUNIT_ASSERT_EQUAL(std::string("abc"),
                         pDocument->getTextSelection("text/plain;charset=utf-8"));
}

void DesktopKitTest::testPaintPartTileMasterPage()
{
    // Given a view on a slide that uses the second of two master pages:
    COKitDocumentImpl* pDocument = loadDoc("two-masters.fodp");
    pDocument->initializeForRendering("{}");
    const std::string aSlide = pDocument->getPartId(0, 0);
    CPPUNIT_ASSERT_EQUAL(aSlide, pDocument->getPart());

    // When painting a tile of the first master page:
    const std::string aFirstMaster = pDocument->getPartId(0, 1);
    CPPUNIT_ASSERT(!aFirstMaster.empty());
    constexpr int nCanvasWidth = 256;
    constexpr int nCanvasHeight = 256;
    std::array<sal_uInt8, nCanvasWidth * nCanvasHeight * 4> aPixels;
    pDocument->paintPartTile(aPixels, aFirstMaster.c_str(), 1, nCanvasWidth, nCanvasHeight, 0, 0,
                             3840, 3840);

    // Then the tile shows the red background of the first master, not the blue background of the
    // master the slide uses:
    constexpr size_t nOffset = (128 * nCanvasWidth + 128) * 4;
    const bool bRGBA = pDocument->getTileMode() == COKitTileMode::RGBA;
    const Color aPixel(aPixels[nOffset + (bRGBA ? 0 : 2)], aPixels[nOffset + 1],
                       aPixels[nOffset + (bRGBA ? 2 : 0)]);
    CPPUNIT_ASSERT_EQUAL(Color(0xff, 0x00, 0x00), aPixel);

    // And the view is back on the slide:
    CPPUNIT_ASSERT_EQUAL(0, pDocument->getEditMode());
    CPPUNIT_ASSERT_EQUAL(aSlide, pDocument->getPart());
}

void DesktopKitTest::testPaintTileOmitInvalidate()
{
    // Given a painted tile:
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    ViewCallback aView(pDocument);
    const int nCanvasWidth = 256;
    const int nCanvasHeight = 256;
    std::array<sal_uInt8, nCanvasWidth * nCanvasHeight * 4> aPixels;
    pDocument->paintTile(aPixels, nCanvasWidth, nCanvasHeight, 0, 0, 3840, 3840);
    Scheduler::ProcessEventsToIdle();
    aView.m_bTilesInvalidated = false;

    // When pressing a key:
    pDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    Scheduler::ProcessEventsToIdle();

    // Then make sure we get an invalidation:
    CPPUNIT_ASSERT(aView.m_bTilesInvalidated);
}

void DesktopKitTest::testCreateViewOmitInvalidate()
{
    // Given a document with 2 views: view 1 renders sheet One, then view 2 gets created and finally
    // view 1 switches to sheet Two:
    COKitDocumentImpl* pDocument = loadDoc("create-view-omit-invalidate.ods");
    pDocument->initializeForRendering(nullptr);
    ViewCallback aView1(pDocument);
    int nView1 = pDocument->getView();
    const int nCanvasWidth = 256;
    const int nCanvasHeight = 256;
    std::array<sal_uInt8, nCanvasWidth * nCanvasHeight * 4> aPixels;
    pDocument->paintTile(aPixels, nCanvasWidth, nCanvasHeight, 0, 0, 3840, 3840);
    pDocument->createView();
    pDocument->initializeForRendering(nullptr);
    ViewCallback aView2(pDocument);
    pDocument->setView(nView1);
    pDocument->setPart("1");
    Scheduler::ProcessEventsToIdle();
    aView1.m_bTilesInvalidated = false;
    aView2.m_bTilesInvalidated = false;

    // When pressing a key in view 1, on sheet Two:
    pDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    pDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_RETURN);
    pDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_RETURN);
    Scheduler::ProcessEventsToIdle();

    // Then make sure that both views are invalidated:
    CPPUNIT_ASSERT(aView1.m_bTilesInvalidated);
    // Without the accompanying fix in place, this test would have failed, the 2nd view was not
    // invalidated when it was created after a paintTile().
    CPPUNIT_ASSERT(aView2.m_bTilesInvalidated);
}

void DesktopKitTest::testPaintPartTileHidesGridOnOtherPart()
{
    // Load an impress doc of 2 slides, with a single view on the first one.
    COKitDocumentImpl* pDocument = loadDoc("2slides.odp");
    pDocument->initializeForRendering("{}");

    // The boundary names a slide by its part identifier, the page's GUID.
    const std::string aSecondSlide = pDocument->getPartId(1, 0);

    constexpr int nCanvasWidth = 256;
    constexpr int nCanvasHeight = 256;
    // this is BGRA format data
    std::array<sal_uInt8, nCanvasWidth * nCanvasHeight * 4> aWithoutGrid;
    std::array<sal_uInt8, nCanvasWidth * nCanvasHeight * 4> aWithGridOnEditedPart;

    // There is no other view already sitting on the second slide, so this
    // has to temporarily borrow the only view to paint a page it is not
    // editing. This is a preview request, the way the slide panel asks for
    // a thumbnail of a slide other than the one being edited.
    pDocument->paintPartTile(aWithoutGrid, aSecondSlide.c_str(), 0, nCanvasWidth,
                              nCanvasHeight, 0, 0, 3840, 3840, /*bIsPreview=*/true);

    // Turn the grid on, as if the user enabled it while editing the first slide.
    dispatchCommand(mxComponent, u".uno:GridVisible"_ustr, cpo::uno::Sequence<beans::PropertyValue>());

    pDocument->paintPartTile(aWithGridOnEditedPart, aSecondSlide.c_str(), 0, nCanvasWidth,
                              nCanvasHeight, 0, 0, 3840, 3840, /*bIsPreview=*/true);

    // The grid is an editing aid for the page being edited, not part of a
    // page's own content, so the tile of the second slide must come out the
    // same whether or not the grid is shown on the first slide.
    CPPUNIT_ASSERT(operator==(aWithoutGrid, aWithGridOnEditedPart));
}

void DesktopKitTest::testPaintPartTileHidesGridOnActivePartPreview()
{
    // Load an impress doc, keep the single view on the (active) first slide.
    COKitDocumentImpl* pDocument = loadDoc("2slides.odp");
    pDocument->initializeForRendering("{}");

    const std::string aFirstSlide = pDocument->getPartId(0, 0);

    constexpr int nCanvasWidth = 256;
    constexpr int nCanvasHeight = 256;
    // this is BGRA format data
    std::array<sal_uInt8, nCanvasWidth * nCanvasHeight * 4> aWithoutGrid;
    std::array<sal_uInt8, nCanvasWidth * nCanvasHeight * 4> aViewportWithGrid;
    std::array<sal_uInt8, nCanvasWidth * nCanvasHeight * 4> aPreviewWithGrid;

    // Baseline: grid off, a tile of the (only) active slide.
    pDocument->paintPartTile(aWithoutGrid, aFirstSlide.c_str(), 0, nCanvasWidth,
                              nCanvasHeight, 0, 0, 3840, 3840);

    dispatchCommand(mxComponent, u".uno:GridVisible"_ustr, cpo::uno::Sequence<beans::PropertyValue>());

    // The editing viewport's own tile of the active slide still shows the
    // grid the user turned on: this is not a preview.
    pDocument->paintPartTile(aViewportWithGrid, aFirstSlide.c_str(), 0, nCanvasWidth,
                              nCanvasHeight, 0, 0, 3840, 3840, /*bIsPreview=*/false);
    CPPUNIT_ASSERT(!(aWithoutGrid == aViewportWithGrid));

    // A preview of that same active slide must not carry the grid along,
    // even though the tile is otherwise identical to the viewport's own.
    pDocument->paintPartTile(aPreviewWithGrid, aFirstSlide.c_str(), 0, nCanvasWidth,
                              nCanvasHeight, 0, 0, 3840, 3840, /*bIsPreview=*/true);
    CPPUNIT_ASSERT(operator==(aWithoutGrid, aPreviewWithGrid));
}

void DesktopKitTest::testPaintPartTileDifferentSchemes()
{
    Color aDarkColor(0x1c, 0x1c, 0x1c);

    // Add a minimal dark scheme
    {
        svtools::EditableColorConfig aColorConfig;
        svtools::ColorConfigValue aValue;
        aValue.bIsVisible = true;
        aValue.nColor = aDarkColor;
        aColorConfig.SetColorValue(svtools::DOCCOLOR, aValue);
        aColorConfig.AddScheme(u"Dark"_ustr);
    }

    // Add a minimal light scheme
    {
        svtools::EditableColorConfig aColorConfig;
        svtools::ColorConfigValue aValue;
        aValue.bIsVisible = true;
        aValue.nColor = COL_WHITE;
        aColorConfig.SetColorValue(svtools::DOCCOLOR, aValue);
        aColorConfig.AddScheme(u"Light"_ustr);
    }

    // This view will default to light scheme
    COKitDocumentImpl* pDocument = loadDoc("2slides.odp");
    pDocument->initializeForRendering("{}");
    int nView1 = pDocument->getView();

    // Create a second view
    pDocument->createView();
    pDocument->initializeForRendering("{}");

    // Go to the second slide in the second view. The boundary names a slide by
    // its part identifier, the page's GUID.
    const std::string aFirstSlide = pDocument->getPartId(0, 0);
    const std::string aSecondSlide = pDocument->getPartId(1, 0);
    pDocument->setPart(aSecondSlide.c_str());

    // Set to dark scheme
    {
        cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = comphelper::InitPropertySequence(
            {
                { u"NewTheme"_ustr, cpo::uno::Any(u"Dark"_ustr) },
            }
        );
        dispatchCommand(mxComponent, u".uno:ChangeTheme"_ustr, aPropertyValues);
    }

    constexpr int nCanvasWidth = 256;
    constexpr int nCanvasHeight = 256;

    // Just a random pixel in the middle of the canvas
    constexpr int nPixelX = 128;
    constexpr int nPixelY = 128 * nCanvasWidth;

    // this is BGRA format data
    std::array<sal_uInt8, nCanvasWidth * nCanvasHeight * 4> aPixels;

    // Both parts should be painted with dark scheme
    pDocument->paintPartTile(aPixels, aFirstSlide.c_str(), 0, nCanvasWidth, nCanvasHeight, 0, 0, nCanvasWidth, nCanvasHeight);
    Color aPixel(aPixels[nPixelX + nPixelY + 0], aPixels[nPixelX + nPixelY + 1], aPixels[nPixelX + nPixelY + 2]);
    CPPUNIT_ASSERT_EQUAL(aDarkColor, aPixel);

    pDocument->paintPartTile(aPixels, aFirstSlide.c_str(), 0, nCanvasWidth, nCanvasHeight, 0, 0, nCanvasWidth, nCanvasHeight);
    aPixel = Color(aPixels[nPixelX + nPixelY + 0], aPixels[nPixelX + nPixelY + 1], aPixels[nPixelX + nPixelY + 2]);
    CPPUNIT_ASSERT_EQUAL(aDarkColor, aPixel);

    // Switch back to first view
    pDocument->setView(nView1);

    // Both parts should be painted with light scheme
    pDocument->paintPartTile(aPixels, aFirstSlide.c_str(), 0, nCanvasWidth, nCanvasHeight, 0, 0, nCanvasWidth, nCanvasHeight);
    aPixel = Color(aPixels[nPixelX + nPixelY + 0], aPixels[nPixelX + nPixelY + 1], aPixels[nPixelX + nPixelY + 2]);
    CPPUNIT_ASSERT_EQUAL(COL_WHITE, aPixel);

    pDocument->paintPartTile(aPixels, aFirstSlide.c_str(), 0, nCanvasWidth, nCanvasHeight, 0, 0, nCanvasWidth, nCanvasHeight);
    aPixel = Color(aPixels[nPixelX + nPixelY + 0], aPixels[nPixelX + nPixelY + 1], aPixels[nPixelX + nPixelY + 2]);
    CPPUNIT_ASSERT_EQUAL(COL_WHITE, aPixel);
}

#if HAVE_MORE_FONTS
#include <rtl/uri.hxx>
void DesktopKitTest::testGetFontSubset()
{
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    OUString aFontName = rtl::Uri::encode(
        u"Liberation Sans"_ustr,
        rtl_UriCharClassRelSegment,
        rtl_UriEncodeKeepEscapes,
        RTL_TEXTENCODING_UTF8
    );
    OString aCommand = ".uno:FontSubset&name=" + OUStringToOString(aFontName, RTL_TEXTENCODING_UTF8);
    boost::property_tree::ptree aTree;
    std::string aJSON = pDocument->getCommandValues(aCommand.getStr());
    std::stringstream aStream(aJSON);
    boost::property_tree::read_json(aStream, aTree);
    CPPUNIT_ASSERT( !aTree.empty() );
    CPPUNIT_ASSERT_EQUAL( std::string(".uno:FontSubset"), aTree.get_child("commandName").get_value<std::string>() );
    boost::property_tree::ptree aValues = aTree.get_child("commandValues");
    CPPUNIT_ASSERT( !aValues.empty() );
}
#endif

void DesktopKitTest::testTranslationProviders()
{
#if !HAVE_FEATURE_CURL
    // The providers talk to their services with curl: without it there are none.
    return;
#endif
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");

    // Given a LibreTranslate server set up with a key, and no provider named:
    using LibreTranslateCfg = officecfg::Office::Linguistic::Translation::LibreTranslate;
    using ProviderCfg = officecfg::Office::Linguistic::Translation::Provider;
    {
        std::shared_ptr<comphelper::ConfigurationChanges> pBatch
            = comphelper::ConfigurationChanges::create();
        LibreTranslateCfg::BaseURL::set(u"http://127.0.0.1:1"_ustr, pBatch);
        LibreTranslateCfg::ApiKey::set(u"secret-key"_ustr, pBatch);
        LibreTranslateCfg::IsEnabled::set(true, pBatch);
        pBatch->commit();
    }
    comphelper::ScopeGuard aResetConfig([] {
        std::shared_ptr<comphelper::ConfigurationChanges> pBatch
            = comphelper::ConfigurationChanges::create();
        LibreTranslateCfg::BaseURL::set(std::optional<OUString>(), pBatch);
        LibreTranslateCfg::ApiKey::set(std::optional<OUString>(), pBatch);
        LibreTranslateCfg::IsEnabled::set(false, pBatch);
        ProviderCfg::set(OUString(), pBatch);
        pBatch->commit();
    });

    // When the settings dialog asks about the translation providers:
    std::string aJSON = pDocument->getCommandValues(".uno:TranslationProviders");

    // Then the key stays here:
    CPPUNIT_ASSERT_EQUAL(std::string::npos, aJSON.find("secret-key"));
    // and the answer says that LibreTranslate translates, how it is set up, and that the
    // user may set it up themselves, there being no server to forbid it:
    boost::property_tree::ptree aTree;
    std::stringstream aStream(aJSON);
    boost::property_tree::read_json(aStream, aTree);
    CPPUNIT_ASSERT_EQUAL(std::string(".uno:TranslationProviders"),
                         aTree.get<std::string>("commandName"));
    const boost::property_tree::ptree& rValues = aTree.get_child("commandValues");
    CPPUNIT_ASSERT_EQUAL(std::string(), rValues.get<std::string>("provider"));
    CPPUNIT_ASSERT_EQUAL(std::string("libretranslate"), rValues.get<std::string>("active"));
    const boost::property_tree::ptree& rProviders = rValues.get_child("providers");
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), rProviders.size());
    const boost::property_tree::ptree& rDeepl = rProviders.begin()->second;
    CPPUNIT_ASSERT_EQUAL(std::string("deepl"), rDeepl.get<std::string>("id"));
    CPPUNIT_ASSERT(!rDeepl.get<bool>("configured"));
    CPPUNIT_ASSERT(!rDeepl.get<bool>("hasCredentials"));
    const boost::property_tree::ptree& rLibreTranslate = std::next(rProviders.begin())->second;
    CPPUNIT_ASSERT_EQUAL(std::string("libretranslate"), rLibreTranslate.get<std::string>("id"));
    CPPUNIT_ASSERT_EQUAL(std::string("LibreTranslate"), rLibreTranslate.get<std::string>("name"));
    CPPUNIT_ASSERT(rLibreTranslate.get<bool>("enabled"));
    CPPUNIT_ASSERT(rLibreTranslate.get<bool>("configured"));
    CPPUNIT_ASSERT(rLibreTranslate.get<bool>("allowUserSettings"));
    CPPUNIT_ASSERT(rLibreTranslate.get<bool>("hasCredentials"));
    CPPUNIT_ASSERT_EQUAL(std::string("http://127.0.0.1:1"),
                         rLibreTranslate.get<std::string>("baseURL"));
    CPPUNIT_ASSERT(rLibreTranslate.get<bool>("sslVerify"));
    // The server was not asked for its languages: that is for the translate dialog.
    CPPUNIT_ASSERT(rLibreTranslate.get_child("targetLanguages").empty());

    // And when DeepL is named without being set up, nothing translates:
    {
        std::shared_ptr<comphelper::ConfigurationChanges> pBatch
            = comphelper::ConfigurationChanges::create();
        ProviderCfg::set(u"deepl"_ustr, pBatch);
        pBatch->commit();
    }
    aJSON = pDocument->getCommandValues(".uno:TranslationProviders");
    std::stringstream aStream2(aJSON);
    boost::property_tree::read_json(aStream2, aTree);
    CPPUNIT_ASSERT_EQUAL(std::string("deepl"), aTree.get<std::string>("commandValues.provider"));
    CPPUNIT_ASSERT_EQUAL(std::string(), aTree.get<std::string>("commandValues.active"));
}

void DesktopKitTest::testThemeIcon()
{
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");

    // When the client asks for an icon of the theme that it has no icon of its own for:
    std::string aJSON
        = pDocument->getCommandValues(".uno:ThemeIcon?path=sd%2Fcmd%2Ftransition-box.png");

    // Then it gets the text of the SVG file that the theme has for that path.
    std::stringstream aStream(aJSON);
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    CPPUNIT_ASSERT_EQUAL(std::string(".uno:ThemeIcon"), aTree.get<std::string>("commandName"));
    const boost::property_tree::ptree& rValues = aTree.get_child("commandValues");
    CPPUNIT_ASSERT_EQUAL(std::string("sd/cmd/transition-box.png"),
                         rValues.get<std::string>("path"));
    CPPUNIT_ASSERT(rValues.get<std::string>("svg", "").starts_with("<svg"));

    // And for a path that the theme has no icon for, the path alone.
    aJSON = pDocument->getCommandValues(".uno:ThemeIcon?path=cmd%2Fsc_nosuchicon.png");
    std::stringstream aMissing(aJSON);
    boost::property_tree::read_json(aMissing, aTree);
    CPPUNIT_ASSERT_EQUAL(std::string("cmd/sc_nosuchicon.png"),
                         aTree.get_child("commandValues").get<std::string>("path"));
    CPPUNIT_ASSERT(!aTree.get_child("commandValues").count("svg"));
    CPPUNIT_ASSERT(!aTree.get_child("commandValues").count("image"));
}

void DesktopKitTest::testCommentsWriter()
{
    COKitDocumentImpl* pDocument = loadDoc("comments.odt");
    pDocument->initializeForRendering(nullptr);
    const COKitSize aDocSize = pDocument->getDocumentSize();

    // Document width alongwith without sidebar comes to be < 13000
    CPPUNIT_ASSERT( aDocSize.nWidth < 13000 );

    // Can we get all the comments using .uno:ViewAnnotations command ?
    boost::property_tree::ptree aTree;
    std::string aJSON = pDocument->getCommandValues(".uno:ViewAnnotations");
    std::stringstream aStream(aJSON);
    CPPUNIT_ASSERT(!aStream.str().empty());
    boost::property_tree::read_json(aStream, aTree);
    // There are 3 comments in the document already
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), aTree.get_child("comments").size());

    int nComment2Id = 0;
    // Check if all comment fields have valid data
    for (const auto& rComment : aTree.get_child("comments"))
    {
        CPPUNIT_ASSERT(rComment.second.get<int>("id") > 0);
        CPPUNIT_ASSERT(!rComment.second.get<std::string>("author").empty());
        CPPUNIT_ASSERT(!rComment.second.get<std::string>("html").empty());
        // Has a valid iso 8601 date time string
        css::util::DateTime aDateTime;
        OUString aDateTimeString = OUString::createFromAscii(rComment.second.get<std::string>("dateTime"));
        CPPUNIT_ASSERT(utl::ISO8601parseDateTime(aDateTimeString, aDateTime));

        // This comment has a marked text range
        if (rComment.second.get<std::string>("html") == "<div>Comment 2</div>")
        {
            CPPUNIT_ASSERT(!rComment.second.get<std::string>("textRange").empty());
            nComment2Id = rComment.second.get<int>("id");
        }
        // This is a reply comment
        else if (rComment.second.get<std::string>("html") == "<div>Reply to Comment 2</div>")
        {
            CPPUNIT_ASSERT_EQUAL(nComment2Id, rComment.second.get<int>("parentId"));
        }
    }
}


void DesktopKitTest::testCommentsCalc()
{
    COKitDocumentImpl* pDocument = loadDoc("sheets.ods");
    pDocument->initializeForRendering(nullptr);

    // Can we get all the comments using .uno:ViewAnnotations command ?
    boost::property_tree::ptree aTree;
    std::string aJSON = pDocument->getCommandValues(".uno:ViewAnnotations");
    std::stringstream aStream(aJSON);
    CPPUNIT_ASSERT(!aStream.str().empty());
    boost::property_tree::read_json(aStream, aTree);
    // There are 2 comments in the document already
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), aTree.get_child("comments").size());

    // Check if all comment fields have valid data
    int nIdx = 0;
    for (const auto& rComment : aTree.get_child("comments"))
    {
        switch(nIdx)
        {
            case 0:
            {
                CPPUNIT_ASSERT_EQUAL(std::string("4"), rComment.second.get<std::string>("tab"));
                CPPUNIT_ASSERT_EQUAL(std::string("Comment1"), rComment.second.get<std::string>("text"));
                CPPUNIT_ASSERT_EQUAL(std::string("6 14 6 14"), rComment.second.get<std::string>("cellRange"));
            }
            break;
            case 1:
            {
                CPPUNIT_ASSERT_EQUAL(std::string("4"), rComment.second.get<std::string>("tab"));
                CPPUNIT_ASSERT_EQUAL(std::string("Comment2"), rComment.second.get<std::string>("text"));
                CPPUNIT_ASSERT_EQUAL(std::string("7 17 7 17"), rComment.second.get<std::string>("cellRange"));
            }
            break;
        }

        ++nIdx;
    }

    // We checked all the comments
    CPPUNIT_ASSERT_EQUAL(2, nIdx);
}


void DesktopKitTest::testCommentsImpress()
{
    COKitDocumentImpl* pDocument = loadDoc("blank_presentation.odp");
    pDocument->initializeForRendering(nullptr);

    // Can we get all the comments using .uno:ViewAnnotations command ?
    boost::property_tree::ptree aTree;
    std::string aJSON = pDocument->getCommandValues(".uno:ViewAnnotations");
    std::stringstream aStream(aJSON);
    CPPUNIT_ASSERT(!aStream.str().empty());
    boost::property_tree::read_json(aStream, aTree);
    // There are 2 comments in the document already
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), aTree.get_child("comments").size());

    // Check if all comment fields have valid data
    int nIdx = 0;
    for (const auto& rComment : aTree.get_child("comments"))
    {
        switch(nIdx)
        {
            case 0:
            {
                CPPUNIT_ASSERT(rComment.second.get<int>("id") > 0);
                CPPUNIT_ASSERT_EQUAL(std::string("This is comment1"), rComment.second.get<std::string>("text"));
                CPPUNIT_ASSERT_EQUAL(std::string("Kit User1"), rComment.second.get<std::string>("author"));
                css::util::DateTime aDateTime;
                OUString aDateTimeString = OUString::createFromAscii(rComment.second.get<std::string>("dateTime"));
                CPPUNIT_ASSERT(utl::ISO8601parseDateTime(aDateTimeString, aDateTime));
            }
            break;
            case 1:
            {
                CPPUNIT_ASSERT(rComment.second.get<int>("id") > 0);
                CPPUNIT_ASSERT_EQUAL(std::string("This is comment2"), rComment.second.get<std::string>("text"));
                CPPUNIT_ASSERT_EQUAL(std::string("Kit User2"), rComment.second.get<std::string>("author"));
                css::util::DateTime aDateTime;
                OUString aDateTimeString = OUString::createFromAscii(rComment.second.get<std::string>("dateTime"));
                CPPUNIT_ASSERT(utl::ISO8601parseDateTime(aDateTimeString, aDateTime));
            }
            break;
        }

        ++nIdx;
    }

    // We checked all the comments
    CPPUNIT_ASSERT_EQUAL(2, nIdx);
}

void DesktopKitTest::testCommentsImpressCrossDocument()
{
    // Two presentations open in the same process.
    std::unique_ptr<COKitDocumentImpl> pDocument1 = loadDocImpl("blank_presentation.odp");
    pDocument1->initializeForRendering("{}");
    int nView1 = pDocument1->getView();
    ViewCallback aView1(pDocument1.get());

    std::unique_ptr<COKitDocumentImpl> pDocument2 = loadDocImpl("2slides.odp");
    pDocument2->initializeForRendering("{}");
    ViewCallback aView2(pDocument2.get());

    // Add a comment to the first presentation.
    pDocument1->setView(nView1);
    OString aCommandArgs("{ \"Text\": { \"type\": \"string\", \"value\": \"Comment in doc1\" }, \"Author\": { \"type\": \"string\", \"value\": \"Kit User1\" } }"_ostr);
    pDocument1->postUnoCommand(".uno:InsertAnnotation", aCommandArgs.getStr(), false);
    Scheduler::ProcessEventsToIdle();

    // The comment is delivered to the presentation that owns it.
    CPPUNIT_ASSERT_EQUAL(std::string("Add"), aView1.m_aCommentCallbackResult.get<std::string>("action"));
    CPPUNIT_ASSERT_EQUAL(std::string("Comment in doc1"), aView1.m_aCommentCallbackResult.get<std::string>("text"));

    // The other presentation never sees the comment.
    CPPUNIT_ASSERT_EQUAL(0, aView2.m_nComments);
}

void DesktopKitTest::testDocSizeChangedCrossDocument()
{
    // Two spreadsheets open in one process, both showing the first sheet.
    // The two files differ so that the desktop keeps two separate views
    // instead of reusing one for the same file.
    std::unique_ptr<COKitDocumentImpl> pDocument1 = loadDocImpl("empty.ods");
    pDocument1->initializeForRendering("{}");
    int nView1 = pDocument1->getView();
    ViewCallback aView1(pDocument1.get());

    std::unique_ptr<COKitDocumentImpl> pDocument2 = loadDocImpl("search.ods");
    pDocument2->initializeForRendering("{}");
    ViewCallback aView2(pDocument2.get());

    Scheduler::ProcessEventsToIdle();
    aView1.m_nDocSizeChanged = 0;
    aView2.m_nDocSizeChanged = 0;

    // Change a column width in the first spreadsheet. This repaints the column
    // headers, so the first spreadsheet is told its size changed. Both
    // spreadsheets show the same sheet number, so a broadcast that matches only
    // on the sheet without checking the owning document would reach the second
    // spreadsheet too.
    pDocument1->setView(nView1);
    pDocument1->postUnoCommand(".uno:ColumnWidth",
        "{ \"ColumnWidth\": { \"type\": \"unsigned short\", \"value\": \"4000\" },"
        " \"Column\": { \"type\": \"unsigned short\", \"value\": \"3\" } }",
        false);
    Scheduler::ProcessEventsToIdle();

    // The spreadsheet whose column changed is told its size changed; the other
    // never is.
    CPPUNIT_ASSERT(aView1.m_nDocSizeChanged > 0);
    CPPUNIT_ASSERT_EQUAL(0, aView2.m_nDocSizeChanged);
}

void DesktopKitTest::testViewSelectionCrossDocument()
{
    // Two spreadsheets open in one process, both showing the first sheet.
    // The two files differ so that the desktop keeps two separate views
    // instead of reusing one for the same file.
    std::unique_ptr<COKitDocumentImpl> pDocument1 = loadDocImpl("empty.ods");
    pDocument1->initializeForRendering("{}");
    int nView1 = pDocument1->getView();
    ViewCallback aView1(pDocument1.get());

    std::unique_ptr<COKitDocumentImpl> pDocument2 = loadDocImpl("search.ods");
    pDocument2->initializeForRendering("{}");
    ViewCallback aView2(pDocument2.get());

    Scheduler::ProcessEventsToIdle();
    aView2.m_nTextViewSelection = 0;

    // Select a cell range in the first spreadsheet.
    pDocument1->setView(nView1);
    pDocument1->postUnoCommand(".uno:GoToCell",
        "{ \"ToPoint\": { \"type\": \"string\", \"value\": \"B2:D5\" } }",
        false);
    Scheduler::ProcessEventsToIdle();

    // The other spreadsheet never receives the first one's view selection.
    CPPUNIT_ASSERT_EQUAL(0, aView2.m_nTextViewSelection);
}

namespace
{
/// Returns the rendered text of the first field found in a Writer document's first paragraph.
OUString getAuthorFieldText(COKitDocumentImpl* pDocument)
{
    uno::Reference<text::XTextDocument> xTextDocument(pDocument->mxComponent, uno::UNO_QUERY);
    uno::Reference<container::XEnumerationAccess> xParagraphEnumerationAccess(
        xTextDocument->getText(), uno::UNO_QUERY);
    uno::Reference<container::XEnumeration> xParagraphEnumeration
        = xParagraphEnumerationAccess->createEnumeration();
    uno::Reference<container::XEnumerationAccess> xParagraph(xParagraphEnumeration->nextElement(),
                                                              uno::UNO_QUERY);
    uno::Reference<container::XEnumeration> xTextPortionEnumeration
        = xParagraph->createEnumeration();
    while (xTextPortionEnumeration->hasMoreElements())
    {
        uno::Reference<beans::XPropertySet> xTextPortion(xTextPortionEnumeration->nextElement(),
                                                          uno::UNO_QUERY);
        OUString aPortionType;
        xTextPortion->getPropertyValue(u"TextPortionType"_ustr) >>= aPortionType;
        if (aPortionType == "TextField")
        {
            uno::Reference<text::XTextField> xTextField(
                xTextPortion->getPropertyValue(u"TextField"_ustr), uno::UNO_QUERY);
            return xTextField->getPresentation(false);
        }
    }

    CPPUNIT_FAIL("no field found in the first paragraph");
}
}

void DesktopKitTest::testAuthorFieldUpdateCrossDocument()
{
    // Two Writer documents open in one process, each with an author field.
    // The two files differ so that the desktop keeps two separate views
    // instead of reusing one for the same file.
    std::unique_ptr<COKitDocumentImpl> pDocument1 = loadDocImpl("author-field-1.fodt");
    pDocument1->initializeForRendering("{}");

    std::unique_ptr<COKitDocumentImpl> pDocument2 = loadDocImpl("author-field-2.fodt");
    pDocument2->initializeForRendering("{}");

    // Record the second document's author field text before touching the first
    // document, so a later change to it would show up as a difference here.
    OUString sDocument2AuthorBefore = getAuthorFieldText(pDocument2.get());

    // Change the author on the first document while the second stays open.
    // Both documents' views are alive at this point, matching a process that
    // hosts several documents at once.
    pDocument1->initializeForRendering("{\".uno:Author\":{\"type\":\"string\",\"value\":\"New Author\"}}");

    // The first document's field picks up the new author...
    CPPUNIT_ASSERT_EQUAL(u"New Author"_ustr, getAuthorFieldText(pDocument1.get()));
    // ...and the second document's field is untouched.
    CPPUNIT_ASSERT_EQUAL(sDocument2AuthorBefore, getAuthorFieldText(pDocument2.get()));
}

void DesktopKitTest::testCommentsCallbacksWriter()
{
    COKitDocumentImpl* pDocument = loadDoc("comments.odt");
    pDocument->initializeForRendering("{}");
    ViewCallback aView1(pDocument);
    pDocument->createView();
    pDocument->initializeForRendering("{}");
    ViewCallback aView2(pDocument);

    // Add a new comment
    OString aCommandArgs("{ \"Text\": { \"type\": \"string\", \"value\": \"Additional comment\" }, \"Author\": { \"type\": \"string\", \"value\": \"Kit User1\" } }"_ostr);
    pDocument->postUnoCommand(".uno:InsertAnnotation", aCommandArgs.getStr(), false);
    Scheduler::ProcessEventsToIdle();

    // We received a COKitCallbackType::COMMENT callback with comment 'Add' action
    CPPUNIT_ASSERT_EQUAL(std::string("Add"), aView1.m_aCommentCallbackResult.get<std::string>("action"));
    CPPUNIT_ASSERT_EQUAL(std::string("Add"), aView2.m_aCommentCallbackResult.get<std::string>("action"));
    int nCommentId1 = aView1.m_aCommentCallbackResult.get<int>("id");

    // Reply to a comment just added
    aCommandArgs = "{ \"Id\": { \"type\": \"string\", \"value\": \"" + OString::number(nCommentId1) + "\" }, \"Text\": { \"type\": \"string\", \"value\": \"Reply comment\" } }";
    pDocument->postUnoCommand(".uno:ReplyComment", aCommandArgs.getStr(), false);
    Scheduler::ProcessEventsToIdle();

    // We received a COKitCallbackType::COMMENT callback with comment 'Add' action and linked to its parent comment
    CPPUNIT_ASSERT_EQUAL(std::string("Add"), aView1.m_aCommentCallbackResult.get<std::string>("action"));
    CPPUNIT_ASSERT_EQUAL(std::string("Add"), aView2.m_aCommentCallbackResult.get<std::string>("action"));
    CPPUNIT_ASSERT_EQUAL(nCommentId1, aView1.m_aCommentCallbackResult.get<int>("parentId"));
    CPPUNIT_ASSERT_EQUAL(nCommentId1, aView2.m_aCommentCallbackResult.get<int>("parentId"));
    CPPUNIT_ASSERT_EQUAL(std::string("<div>Reply comment</div>"), aView1.m_aCommentCallbackResult.get<std::string>("html"));
    CPPUNIT_ASSERT_EQUAL(std::string("<div>Reply comment</div>"), aView2.m_aCommentCallbackResult.get<std::string>("html"));
    int nCommentId2 = aView1.m_aCommentCallbackResult.get<int>("id");

    // Edit the previously added comment
    aCommandArgs = "{ \"Id\": { \"type\": \"string\", \"value\": \"" + OString::number(nCommentId2) + "\" }, \"Text\": { \"type\": \"string\", \"value\": \"Edited comment\" } }";
    pDocument->postUnoCommand(".uno:EditAnnotation", aCommandArgs.getStr(), false);
    Scheduler::ProcessEventsToIdle();

    // We received a COKitCallbackType::COMMENT callback with comment 'Modify' action
    CPPUNIT_ASSERT_EQUAL(std::string("Modify"), aView1.m_aCommentCallbackResult.get<std::string>("action"));
    CPPUNIT_ASSERT_EQUAL(std::string("Modify"), aView2.m_aCommentCallbackResult.get<std::string>("action"));
    // parent is unchanged still
    CPPUNIT_ASSERT_EQUAL(nCommentId1, aView1.m_aCommentCallbackResult.get<int>("parentId"));
    CPPUNIT_ASSERT_EQUAL(nCommentId1, aView2.m_aCommentCallbackResult.get<int>("parentId"));
    CPPUNIT_ASSERT_EQUAL(std::string("<div>Edited comment</div>"), aView1.m_aCommentCallbackResult.get<std::string>("html"));
    CPPUNIT_ASSERT_EQUAL(std::string("<div>Edited comment</div>"), aView2.m_aCommentCallbackResult.get<std::string>("html"));

    // Delete the reply comment just added
    aCommandArgs = "{ \"Id\": { \"type\": \"string\", \"value\":  \"" + OString::number(nCommentId2) + "\" } }";
    pDocument->postUnoCommand(".uno:DeleteComment", aCommandArgs.getStr(), false);
    Scheduler::ProcessEventsToIdle();

    // We received a COKitCallbackType::COMMENT callback with comment 'Remove' action
    CPPUNIT_ASSERT_EQUAL(std::string("Remove"), aView1.m_aCommentCallbackResult.get<std::string>("action"));
    CPPUNIT_ASSERT_EQUAL(std::string("Remove"), aView2.m_aCommentCallbackResult.get<std::string>("action"));
    CPPUNIT_ASSERT_EQUAL(nCommentId2, aView1.m_aCommentCallbackResult.get<int>("id"));
    CPPUNIT_ASSERT_EQUAL(nCommentId2, aView2.m_aCommentCallbackResult.get<int>("id"));

    // Reply to nCommentId1 again
    aCommandArgs = "{ \"Id\": { \"type\": \"string\", \"value\": \"" + OString::number(nCommentId1) + "\" }, \"Html\": { \"type\": \"string\", \"value\": \"Reply comment again\" } }";
    pDocument->postUnoCommand(".uno:ReplyComment", aCommandArgs.getStr(), false);
    Scheduler::ProcessEventsToIdle();

    // We received a COKitCallbackType::COMMENT callback with comment 'Add' action and linked to its parent comment
    CPPUNIT_ASSERT_EQUAL(std::string("Add"), aView1.m_aCommentCallbackResult.get<std::string>("action"));
    CPPUNIT_ASSERT_EQUAL(std::string("Add"), aView2.m_aCommentCallbackResult.get<std::string>("action"));
    CPPUNIT_ASSERT_EQUAL(nCommentId1, aView1.m_aCommentCallbackResult.get<int>("parentId"));
    CPPUNIT_ASSERT_EQUAL(nCommentId1, aView2.m_aCommentCallbackResult.get<int>("parentId"));
    CPPUNIT_ASSERT_EQUAL(std::string("<div>Reply comment again</div>"), aView1.m_aCommentCallbackResult.get<std::string>("html"));
    CPPUNIT_ASSERT_EQUAL(std::string("<div>Reply comment again</div>"), aView2.m_aCommentCallbackResult.get<std::string>("html"));

    // Ensure that an undo and redo restores the html contents
    aView1.m_aCommentCallbackResult.clear();
    aView2.m_aCommentCallbackResult.clear();
    pDocument->postUnoCommand(".uno:Undo", "", false);
    pDocument->postUnoCommand(".uno:Redo", "", false);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(std::string("<div>Reply comment again</div>"), aView1.m_aCommentCallbackResult.get<std::string>("html"));
    CPPUNIT_ASSERT_EQUAL(std::string("<div>Reply comment again</div>"), aView2.m_aCommentCallbackResult.get<std::string>("html"));

    // .uno:ViewAnnotations returns total of 5 comments
    boost::property_tree::ptree aTree;
    std::string aJSON = pDocument->getCommandValues(".uno:ViewAnnotations");
    std::stringstream aStream(aJSON);
    CPPUNIT_ASSERT(!aStream.str().empty());
    boost::property_tree::read_json(aStream, aTree);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(5), aTree.get_child("comments").size());
}

namespace
{

void addParameter(tools::JsonWriter& rJson, const char* sName, std::string_view eType, std::string_view value)
{
    auto testNode = rJson.startNode(sName);
    rJson.put("type", eType);
    rJson.put("value", value);
}

}

void DesktopKitTest::testCommentsAddEditDeleteDraw()
{
    COKitDocumentImpl* pDocument = loadDoc("BlankDrawDocument.odg");
    pDocument->initializeForRendering("{}");
    ViewCallback aView1(pDocument);

    // Add a new comment
    OString aCommandArgs;
    {
        tools::JsonWriter aJson;
        addParameter(aJson, "Text", "string", "Comment");
        addParameter(aJson, "Author", "string", "Kit User1");
        aCommandArgs = aJson.finishAndGetAsOString();
    }

    pDocument->postUnoCommand(".uno:InsertAnnotation", aCommandArgs.getStr(), false);
    Scheduler::ProcessEventsToIdle();

    // We received a COKitCallbackType::COMMENT callback with comment 'Add' action
    CPPUNIT_ASSERT_EQUAL(std::string("Add"), aView1.m_aCommentCallbackResult.get<std::string>("action"));
    int nCommentId1 = aView1.m_aCommentCallbackResult.get<int>("id");

    // Edit the previously added comment
    {
        tools::JsonWriter aJson;
        addParameter(aJson, "Id", "string", OString::number(nCommentId1));
        addParameter(aJson, "Text", "string", "Edited comment");
        aCommandArgs = aJson.finishAndGetAsOString();
    }

    pDocument->postUnoCommand(".uno:EditAnnotation", aCommandArgs.getStr(), false);
    Scheduler::ProcessEventsToIdle();

    // We received a COKitCallbackType::COMMENT callback with comment 'Modify' action
    CPPUNIT_ASSERT_EQUAL(std::string("Modify"), aView1.m_aCommentCallbackResult.get<std::string>("action"));
    CPPUNIT_ASSERT_EQUAL(nCommentId1, aView1.m_aCommentCallbackResult.get<int>("id"));

    // Delete Comment
    {
        tools::JsonWriter aJson;
        addParameter(aJson, "Id", "string", OString::number(nCommentId1));
        aCommandArgs = aJson.finishAndGetAsOString();
    }
    pDocument->postUnoCommand(".uno:DeleteAnnotation", aCommandArgs.getStr(), false);
    Scheduler::ProcessEventsToIdle();

    // We received a COKitCallbackType::COMMENT callback with comment 'Remove' action
    CPPUNIT_ASSERT_EQUAL(std::string("Remove"), aView1.m_aCommentCallbackResult.get<std::string>("action"));
    CPPUNIT_ASSERT_EQUAL(nCommentId1, aView1.m_aCommentCallbackResult.get<int>("id"));
}

void DesktopKitTest::testCommentsInReadOnlyMode()
{
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");

    int viewId = pDocument->createView();
    pDocument->setView(viewId);

    pDocument->initializeForRendering("{\".uno:Author\":{\"type\":\"string\",\"value\":\"Kit User1\"}}");

    KitHelper::setViewReadOnly(viewId, true);
    KitHelper::setAllowChangeComments(viewId, true);

    Scheduler::ProcessEventsToIdle();

    ViewCallback aView(pDocument);

    // Add a new comment
    OString aCommandArgs;
    {
        tools::JsonWriter aJson;
        addParameter(aJson, "Text", "string", "Comment");
        addParameter(aJson, "Author", "string", "Kit User1");
        aCommandArgs = aJson.finishAndGetAsOString();
    }

    pDocument->postUnoCommand(".uno:InsertAnnotation", aCommandArgs.getStr(), false);
    Scheduler::ProcessEventsToIdle();

    // We received a COKitCallbackType::COMMENT callback with comment 'Add' action
    CPPUNIT_ASSERT_EQUAL(std::string("Add"), aView.m_aCommentCallbackResult.get<std::string>("action"));
    int nCommentId = aView.m_aCommentCallbackResult.get<int>("id");

    // Edit the previously added comment
    {
        tools::JsonWriter aJson;
        addParameter(aJson, "Id", "string", OString::number(nCommentId));
        addParameter(aJson, "Text", "string", "Edited comment");
        aCommandArgs = aJson.finishAndGetAsOString();
    }

    pDocument->postUnoCommand(".uno:EditAnnotation", aCommandArgs.getStr(), false);
    Scheduler::ProcessEventsToIdle();

    // We received a COKitCallbackType::COMMENT callback with comment 'Modify' action
    CPPUNIT_ASSERT_EQUAL(std::string("Modify"), aView.m_aCommentCallbackResult.get<std::string>("action"));
    CPPUNIT_ASSERT_EQUAL(nCommentId, aView.m_aCommentCallbackResult.get<int>("id"));

    // Delete Comment
    {
        tools::JsonWriter aJson;
        addParameter(aJson, "Id", "string", OString::number(nCommentId));
        aCommandArgs = aJson.finishAndGetAsOString();
    }
    pDocument->postUnoCommand(".uno:DeleteAnnotation", aCommandArgs.getStr(), false);
    Scheduler::ProcessEventsToIdle();

    // Result is not sent for delete operation for some reason. But it is sent when debugging with online.
    // TODO: Enable below 2 checks.

    // We received a COKitCallbackType::COMMENT callback with comment 'Remove' action
    //CPPUNIT_ASSERT_EQUAL(std::string("Remove"), aView.m_aCommentCallbackResult.get<std::string>("action"));
    //CPPUNIT_ASSERT_EQUAL(nCommentId, aView.m_aCommentCallbackResult.get<int>("id"));
}

void DesktopKitTest::testRedlinesInReadOnlyMode()
{
    // In AllowManageRedlines mode, it must be possible to perform redline editing commands,
    // even in read-only mode.

    using namespace std::string_literals;

    COKitDocumentImpl* pDocument = loadDoc("three-changes.fodt");

    int viewId = pDocument->createView();
    pDocument->setView(viewId);
    pDocument->initializeForRendering("{}");
    ViewCallback aCallback(pDocument);
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT_EQUAL(size_t(3), getRedlineInfo(pDocument).size());

    // Activate read-only mode
    KitHelper::setViewReadOnly(viewId, true);

    // Go to the 1st tracked change: "Delete “Donec”"
    pDocument->postUnoCommand(".uno:NextTrackedChange", {}, false);
    Scheduler::ProcessEventsToIdle();

    // Check that redline management commands don't work in pure read-only
    // Try to reject current redline
    pDocument->postUnoCommand(".uno:RejectTrackedChange", {}, false);
    Scheduler::ProcessEventsToIdle();
    // Nothing happened
    CPPUNIT_ASSERT_EQUAL(size_t(3), getRedlineInfo(pDocument).size());
    CPPUNIT_ASSERT_EQUAL(""s, aCallback.m_aLastRedlineInfo.action);
    CPPUNIT_ASSERT_EQUAL(""s, aCallback.m_aLastRedlineInfo.author);
    CPPUNIT_ASSERT_EQUAL(""s, aCallback.m_aLastRedlineInfo.type);
    CPPUNIT_ASSERT_EQUAL(""s, aCallback.m_aLastRedlineInfo.comment);
    CPPUNIT_ASSERT_EQUAL(""s, aCallback.m_aLastRedlineInfo.description);
    CPPUNIT_ASSERT_EQUAL(""s, aCallback.m_aLastRedlineInfo.dateTime);

    // Activate the AllowManageRedlines mode
    KitHelper::setAllowManageRedlines(viewId, true);

    // Try to reject current redline
    pDocument->postUnoCommand(".uno:RejectTrackedChange", {}, false);
    Scheduler::ProcessEventsToIdle();
    // One change gone; it is recorded "Remove"d in aCallback.m_aLastRedlineInfo
    CPPUNIT_ASSERT_EQUAL(size_t(2), getRedlineInfo(pDocument).size());
    CPPUNIT_ASSERT_EQUAL("Remove"s, aCallback.m_aLastRedlineInfo.action);
    CPPUNIT_ASSERT_EQUAL("Mike"s, aCallback.m_aLastRedlineInfo.author);
    CPPUNIT_ASSERT_EQUAL("Delete"s, aCallback.m_aLastRedlineInfo.type);
    CPPUNIT_ASSERT_EQUAL(""s, aCallback.m_aLastRedlineInfo.comment);
    CPPUNIT_ASSERT_EQUAL("Delete “Donec”"s, aCallback.m_aLastRedlineInfo.description);
    CPPUNIT_ASSERT_EQUAL("2025-06-16T14:08:27"s, aCallback.m_aLastRedlineInfo.dateTime);

    // Go to the 2nd tracked change: "Attributes changed"
    pDocument->postUnoCommand(".uno:NextTrackedChange", {}, false);
    Scheduler::ProcessEventsToIdle();

    // Comment on it
    pDocument->postUnoCommand(".uno:CommentChangeTracking",
                                      R"({"Text":{"type":"string","value":"Some comment"}})",
                                      false);
    Scheduler::ProcessEventsToIdle();
    // One change got a comment; it is recorded "Modify"ed in aCallback.m_aLastRedlineInfo
    CPPUNIT_ASSERT_EQUAL(size_t(2), getRedlineInfo(pDocument).size());
    CPPUNIT_ASSERT_EQUAL("Modify"s, aCallback.m_aLastRedlineInfo.action);
    CPPUNIT_ASSERT_EQUAL("Mike"s, aCallback.m_aLastRedlineInfo.author);
    CPPUNIT_ASSERT_EQUAL("Format"s, aCallback.m_aLastRedlineInfo.type);
    CPPUNIT_ASSERT_EQUAL("Some comment"s, aCallback.m_aLastRedlineInfo.comment);
    CPPUNIT_ASSERT_EQUAL("Attributes changed"s, aCallback.m_aLastRedlineInfo.description);
    CPPUNIT_ASSERT_EQUAL("2025-06-17T12:41:00"s, aCallback.m_aLastRedlineInfo.dateTime);

    // Go to the 3rd tracked change: "Insert “ Sapienti sat.”"
    pDocument->postUnoCommand(".uno:NextTrackedChange", {}, false);
    Scheduler::ProcessEventsToIdle();

    // Accept it
    pDocument->postUnoCommand(".uno:AcceptTrackedChange", {}, false);
    Scheduler::ProcessEventsToIdle();
    // One change gone; it is recorded "Remove"d in aCallback.m_aLastRedlineInfo
    CPPUNIT_ASSERT_EQUAL(size_t(1), getRedlineInfo(pDocument).size());
    CPPUNIT_ASSERT_EQUAL("Remove"s, aCallback.m_aLastRedlineInfo.action);
    CPPUNIT_ASSERT_EQUAL("Mike"s, aCallback.m_aLastRedlineInfo.author);
    CPPUNIT_ASSERT_EQUAL("Insert"s, aCallback.m_aLastRedlineInfo.type);
    CPPUNIT_ASSERT_EQUAL(""s, aCallback.m_aLastRedlineInfo.comment);
    CPPUNIT_ASSERT_EQUAL("Insert “ Sapienti sat.”"s, aCallback.m_aLastRedlineInfo.description);
    CPPUNIT_ASSERT_EQUAL("2025-06-17T12:41:19"s, aCallback.m_aLastRedlineInfo.dateTime);

    // Make sure that another (unrelated to redline management) editing command is not working
    pDocument->postUnoCommand(".uno:InsertAnnotation",
                                      R"({"Text":{"type":"string","value":"Comment"}})",
                                      false);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(aCallback.m_aCommentCallbackResult.empty());

    // Check that the same command would succeed in AllowChangeComments mode
    KitHelper::setAllowChangeComments(viewId, true);
    pDocument->postUnoCommand(".uno:InsertAnnotation",
                                      R"({"Text":{"type":"string","value":"Comment"}})",
                                      false);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!aCallback.m_aCommentCallbackResult.empty());
}

void DesktopKitTest::testCalcValidityDropdown()
{
    COKitDocumentImpl* pDocument = loadDoc("validity.ods");
    Scheduler::ProcessEventsToIdle();
    pDocument->initializeForRendering("{}");
    Scheduler::ProcessEventsToIdle();

    ViewCallback aView(pDocument);
    Scheduler::ProcessEventsToIdle();

    // Select row 1 from column 1.
    pDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, 1000, 150, 1, 1, 0);
    Scheduler::ProcessEventsToIdle();
    pDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, 1000, 150, 1, 1, 0);
    Scheduler::ProcessEventsToIdle();

    // Open dropdown.
    pDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, 1380, 150, 1, 1, 0);
    Scheduler::ProcessEventsToIdle();
    pDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, 1380, 150, 1, 1, 0);
    Scheduler::ProcessEventsToIdle();

    // Select some value from dropdown.
    pDocument->sendDialogEvent(aView.m_JSONDialog.get_child("id").get_value<int>(), "{\"id\":\"list\", \"cmd\": \"select\", \"data\": \"3\", \"type\": \"treeview\"}");
    Scheduler::ProcessEventsToIdle();

    // Activate the selected value.
    pDocument->sendDialogEvent(aView.m_JSONDialog.get_child("id").get_value<int>(), "{\"id\":\"list\", \"cmd\": \"activate\", \"data\": \"3\", \"type\": \"treeview\"}");
    Scheduler::ProcessEventsToIdle();

    // Check the content of the current cell. The selected value of the dropdown was 1. It should be 4 now.
    std::string aCellContent = pDocument->getTextSelection("text/plain;charset=utf-8");
    CPPUNIT_ASSERT_EQUAL("4"_ostr, OString(aCellContent));
}

void DesktopKitTest::testCalcValidityDropdownInReadonlyMode()
{
    COKitDocumentImpl* pDocument = loadDoc("validity.ods");
    Scheduler::ProcessEventsToIdle();
    pDocument->initializeForRendering("{}");
    Scheduler::ProcessEventsToIdle();

    ViewCallback aView(pDocument);
    Scheduler::ProcessEventsToIdle();

    int viewId = pDocument->getView();
    KitHelper::setViewReadOnly(viewId, true);
    Scheduler::ProcessEventsToIdle();
    aView.m_JSONDialog.clear();

    // Select row 1 from column 1.
    pDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, 1000, 150, 1, 1, 0);
    Scheduler::ProcessEventsToIdle();
    pDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, 1000, 150, 1, 1, 0);
    Scheduler::ProcessEventsToIdle();

    // Attempt to open dropdown.
    pDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, 1380, 150, 1, 1, 0);
    Scheduler::ProcessEventsToIdle();
    pDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, 1380, 150, 1, 1, 0);
    Scheduler::ProcessEventsToIdle();

    // Dropdown should not open in readonly mode.
    CPPUNIT_ASSERT_EQUAL(true, aView.m_JSONDialog.empty());
}

namespace
{
/// Types the text into the document and lets it be processed.
void typeText(COKitDocumentImpl* pDocument, std::u16string_view aText)
{
    for (sal_Unicode cChar : aText)
    {
        int nKey = cChar == ' ' ? css::awt::Key::SPACE : 0;
        pDocument->postKeyEvent(COKitKeyEventType::DOWN, cChar, nKey);
        pDocument->postKeyEvent(COKitKeyEventType::UP, cChar, nKey);
    }
    Scheduler::ProcessEventsToIdle();
}

/// Collects the global callbacks the kit sends.
struct GlobalCallbackRecorder
{
    std::vector<COKitCallbackType> m_aTypes;

    static void callback(COKitCallbackType eType, const char* /*pPayload*/, void* pData)
    {
        static_cast<GlobalCallbackRecorder*>(pData)->m_aTypes.push_back(eType);
    }
};
}

void DesktopKitTest::testAutoCorrectListFromHost()
{
    // Given a document in which a word has been typed, so that the AutoCorrect
    // list of its language has been looked up while the user had none:
    COKitImpl aOffice;
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    SvtPathOptions aPathOpt;
    const OUString aUserDir = aPathOpt.GetAutoCorrectPath().getToken(1, ';');
    const OUString aUserFile = aUserDir + "/acor_en-US.dat";
    comphelper::ScopeGuard aRemoveList([&aUserFile] {
        osl::File::remove(aUserFile);
        SvxAutoCorrCfg::Get().ReloadPaths();
        comphelper::COKit::setUserConfigDir(OUString());
    });
    typeText(pDocument, u"zzqx ");
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(-1), xTextDocument->getText()->getString().indexOf("quartz"));

    // When the host's list, with a replacement of the user's own, arrives in the
    // user AutoCorrect directory, and the kit is told to apply the user's settings:
    CPPUNIT_ASSERT_EQUAL(osl::FileBase::E_None,
                         osl::File::copy(createFileURL(u"acor_zzqx.dat"), aUserFile));
    INetURLObject aConfigDir(aUserDir);
    aConfigDir.removeSegment();
    aOffice.setOption("addconfig",
                      aConfigDir.GetMainURL(INetURLObject::DecodeMechanism::NONE).toUtf8().getStr());

    // Then the word typed next is replaced from the host's list. The first one
    // may have been capitalized as the start of a sentence, so look at the end:
    typeText(pDocument, u"zzqx ");
    const OUString aText = xTextDocument->getText()->getString();
    // Without the accompanying fix in place, this test would have failed, as
    // the second word stayed zzqx: the language kept the list it had looked up
    // before the user's arrived.
    CPPUNIT_ASSERT_MESSAGE(aText.toUtf8().getStr(), aText.endsWith(" quartz "));
}

void DesktopKitTest::testSharedPresetThemes()
{
    // Given the shared presets of a configuration, holding a document theme:
    COKitImpl aOffice;
    utl::TempFileNamed aTempDir(nullptr, /*bDirectory=*/true);
    aTempDir.EnableKillingFile();
    const OUString aThemesDir = aTempDir.GetURL() + "/themes";
    CPPUNIT_ASSERT_EQUAL(osl::FileBase::E_None, osl::Directory::create(aThemesDir));
    const OUString aThemeFile = aThemesDir + "/Corporate.theme";
    comphelper::ScopeGuard aRemoveTheme(
        [&aThemeFile, &aThemesDir]
        {
            osl::File::remove(aThemeFile);
            osl::Directory::remove(aThemesDir);
        });
    osl::File aFile(aThemeFile);
    CPPUNIT_ASSERT_EQUAL(osl::FileBase::E_None,
                         aFile.open(osl_File_OpenFlag_Write | osl_File_OpenFlag_Create));
    const OString aTheme = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
                           "<theme name=\"Corporate\"><theme-colors name=\"Corporate\">"
                           "<color name=\"dark1\" color=\"#000000\"/>"
                           "<color name=\"light1\" color=\"#FFFFFF\"/>"
                           "<color name=\"dark2\" color=\"#1F1F1F\"/>"
                           "<color name=\"light2\" color=\"#EEEEEE\"/>"
                           "<color name=\"accent1\" color=\"#EE0000\"/>"
                           "<color name=\"accent2\" color=\"#A30000\"/>"
                           "<color name=\"accent3\" color=\"#5E40BE\"/>"
                           "<color name=\"accent4\" color=\"#37A3A3\"/>"
                           "<color name=\"accent5\" color=\"#F5921B\"/>"
                           "<color name=\"accent6\" color=\"#63993D\"/>"
                           "<color name=\"hyperlink\" color=\"#0066CC\"/>"
                           "<color name=\"followed-hyperlink\" color=\"#6753AC\"/>"
                           "</theme-colors></theme>"_ostr;
    sal_uInt64 nWritten = 0;
    CPPUNIT_ASSERT_EQUAL(osl::FileBase::E_None,
                         aFile.write(aTheme.getStr(), aTheme.getLength(), nWritten));
    aFile.close();

    // When the kit is told where the shared presets are:
    aOffice.setOption("addsharedpresetpaths", aTempDir.GetURL().toUtf8().getStr());

    // Then the theme is offered with the shipped ones:
    svx::ColorSets& rColorSets = svx::ColorSets::get();
    rColorSets.init();
    // Without the accompanying fix in place, this test would have failed, as
    // only the shipped and the user's own themes were found.
    CPPUNIT_ASSERT(rColorSets.getColorSet(u"Corporate") != nullptr);
}

void DesktopKitTest::testUserSettingsPersistedCallback()
{
    // Given a kit whose user settings outlive it, written into a per-user tree:
    COKitImpl aOffice;
    GlobalCallbackRecorder aRecorder;
    aOffice.registerCallback(&GlobalCallbackRecorder::callback, &aRecorder);
    utl::TempFileNamed aTempDir(nullptr, /*bDirectory=*/true);
    aTempDir.EnableKillingFile();
    comphelper::COKit::setUserConfigDir(aTempDir.GetURL());
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    // As the kit's main loop does, which the views are known by.
    KitHelper::registerViewCallbacks();
    pDocument->setViewOption("userpersistence", "true");
    const bool bAutoFormat = SvxAutoCorrCfg::Get().IsAutoFormatByInput();
    comphelper::ScopeGuard aRestore([&aOffice, bAutoFormat] {
        SvxAutoCorrCfg::Get().SetAutoFormatByInput(bAutoFormat);
        SvxAutoCorrCfg::Get().Commit();
        comphelper::COKit::setUserConfigDir(OUString());
        comphelper::COKit::setViewSetter(nullptr);
        comphelper::COKit::setViewGetter(nullptr);
        aOffice.registerCallback(nullptr, nullptr);
    });

    // When AutoCorrect While Typing is toggled:
    pDocument->postUnoCommand(".uno:OnlineAutoFormat", nullptr, false);
    Scheduler::ProcessEventsToIdle();

    // Then the setting is written into the per-user tree, and the host is told
    // to take it from there:
    CPPUNIT_ASSERT_EQUAL(!bAutoFormat, SvxAutoCorrCfg::Get().IsAutoFormatByInput());
    osl::DirectoryItem aItem;
    // Without the accompanying fix in place, this test would have failed, as
    // the setting stayed in the kit's memory and nothing was written.
    CPPUNIT_ASSERT_EQUAL(osl::FileBase::E_None,
                         osl::DirectoryItem::get(
                             aTempDir.GetURL() + "/xcu/registrymodifications.xcu", aItem));
    CPPUNIT_ASSERT(std::find(aRecorder.m_aTypes.begin(), aRecorder.m_aTypes.end(),
                             COKitCallbackType::USER_SETTINGS_PERSISTED)
                   != aRecorder.m_aTypes.end());
}

void DesktopKitTest::testUserSettingsPersistedOnlyForOwnerView()
{
    // Given a document whose configuration is the user's of its first view, and a
    // second view of another user:
    COKitImpl aOffice;
    GlobalCallbackRecorder aRecorder;
    aOffice.registerCallback(&GlobalCallbackRecorder::callback, &aRecorder);
    utl::TempFileNamed aTempDir(nullptr, /*bDirectory=*/true);
    aTempDir.EnableKillingFile();
    comphelper::COKit::setUserConfigDir(aTempDir.GetURL());
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    // As the kit's main loop does, which the views are known by.
    KitHelper::registerViewCallbacks();
    const int nOwnerView = pDocument->getView();
    pDocument->setViewOption("userpersistence", "true");
    const int nOtherView = pDocument->createView();
    pDocument->setView(nOtherView);
    pDocument->setViewOption("userpersistence", "false");
    const bool bAutoFormat = SvxAutoCorrCfg::Get().IsAutoFormatByInput();
    comphelper::ScopeGuard aRestore([&aOffice, bAutoFormat] {
        SvxAutoCorrCfg::Get().SetAutoFormatByInput(bAutoFormat);
        SvxAutoCorrCfg::Get().Commit();
        comphelper::COKit::setUserConfigDir(OUString());
        comphelper::COKit::setViewSetter(nullptr);
        comphelper::COKit::setViewGetter(nullptr);
        aOffice.registerCallback(nullptr, nullptr);
    });
    const OUString aXcu = aTempDir.GetURL() + "/xcu/registrymodifications.xcu";
    osl::DirectoryItem aItem;

    // When the other user toggles AutoCorrect While Typing:
    pDocument->postUnoCommand(".uno:OnlineAutoFormat", nullptr, false);
    Scheduler::ProcessEventsToIdle();

    // Then it is refused, as the setting is the owner's, and nothing is saved:
    // Without the accompanying fix in place, this test would have failed, as
    // anyone's change applied, and went into the owner's settings once saved.
    CPPUNIT_ASSERT_EQUAL(bAutoFormat, SvxAutoCorrCfg::Get().IsAutoFormatByInput());
    CPPUNIT_ASSERT_EQUAL(osl::FileBase::E_NOENT, osl::DirectoryItem::get(aXcu, aItem));
    CPPUNIT_ASSERT_EQUAL(std::ptrdiff_t(0),
                         std::count(aRecorder.m_aTypes.begin(), aRecorder.m_aTypes.end(),
                                    COKitCallbackType::USER_SETTINGS_PERSISTED));

    // And when the owner toggles it, while the other user is still there:
    pDocument->setView(nOwnerView);
    pDocument->postUnoCommand(".uno:OnlineAutoFormat", nullptr, false);
    Scheduler::ProcessEventsToIdle();

    // Then the owner's change applies and is saved:
    CPPUNIT_ASSERT_EQUAL(!bAutoFormat, SvxAutoCorrCfg::Get().IsAutoFormatByInput());
    CPPUNIT_ASSERT_EQUAL(osl::FileBase::E_None, osl::DirectoryItem::get(aXcu, aItem));
    CPPUNIT_ASSERT_EQUAL(std::ptrdiff_t(1),
                         std::count(aRecorder.m_aTypes.begin(), aRecorder.m_aTypes.end(),
                                    COKitCallbackType::USER_SETTINGS_PERSISTED));
}

void DesktopKitTest::testDictionaryStoredOnlyForOwnerView()
{
    // Given a user dictionary, a document whose configuration is the user's of its
    // first view, and a second view of another user:
    COKitImpl aOffice;
    GlobalCallbackRecorder aRecorder;
    aOffice.registerCallback(&GlobalCallbackRecorder::callback, &aRecorder);
    utl::TempFileNamed aTempDir(nullptr, /*bDirectory=*/true);
    aTempDir.EnableKillingFile();
    comphelper::COKit::setUserConfigDir(aTempDir.GetURL());
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    // As the kit's main loop does, which the views are known by.
    KitHelper::registerViewCallbacks();
    const int nOwnerView = pDocument->getView();
    pDocument->setViewOption("userpersistence", "true");
    const int nOtherView = pDocument->createView();
    pDocument->setView(nOtherView);
    pDocument->setViewOption("userpersistence", "false");
    // Dictionaries are writable only where the user's own are.
    const OUString aDicUrl = SvtPathOptions().SubstituteVariable(u"$(user)/wordbook/zzqx.dic"_ustr);
    comphelper::ScopeGuard aRestore([&aOffice, &aDicUrl] {
        osl::File::remove(aDicUrl);
        comphelper::COKit::setUserConfigDir(OUString());
        comphelper::COKit::setViewSetter(nullptr);
        comphelper::COKit::setViewGetter(nullptr);
        aOffice.registerCallback(nullptr, nullptr);
    });
    uno::Reference<linguistic2::XSearchableDictionaryList> xDicList
        = linguistic2::DictionaryList::create(comphelper::getProcessComponentContext());
    uno::Reference<linguistic2::XDictionary> xDic = xDicList->createDictionary(
        u"zzqx.dic"_ustr, lang::Locale(), linguistic2::DictionaryType_POSITIVE, aDicUrl);
    uno::Reference<frame::XStorable> xStorable(xDic, uno::UNO_QUERY_THROW);

    // When the other user adds a word to it, and the dictionary is stored:
    const linguistic::DictionaryError eAdded
        = linguistic::AddEntryToDic(xDic, u"Plorkvane"_ustr, false, OUString());
    xStorable->store();

    // Then the word is refused, neither added to the owner's dictionary nor to
    // the Ignore All list all views share, and nothing is saved:
    // Without the accompanying fix in place, this test would have failed, as the
    // word went into the owner's dictionary, to be saved with it.
    CPPUNIT_ASSERT_EQUAL(linguistic::DictionaryError::NOT_OWNER, eAdded);
    CPPUNIT_ASSERT(!xDic->getEntry(u"Plorkvane"_ustr).is());
    CPPUNIT_ASSERT(!LinguMgr::GetIgnoreAllList()->getEntry(u"Plorkvane"_ustr).is());
    // Not by a direct add either:
    CPPUNIT_ASSERT(!xDic->add(u"Plorkvane"_ustr, false, OUString()));
    CPPUNIT_ASSERT_EQUAL(std::ptrdiff_t(0),
                         std::count(aRecorder.m_aTypes.begin(), aRecorder.m_aTypes.end(),
                                    COKitCallbackType::USER_SETTINGS_PERSISTED));

    // And when the owner adds one:
    pDocument->setView(nOwnerView);
    CPPUNIT_ASSERT_EQUAL(linguistic::DictionaryError::NONE,
                         linguistic::AddEntryToDic(xDic, u"Quorbel"_ustr, false, OUString()));
    CPPUNIT_ASSERT(xDic->getEntry(u"Quorbel"_ustr).is());
    xStorable->store();

    // And the other user may not remove it:
    pDocument->setView(nOtherView);
    CPPUNIT_ASSERT(!xDic->remove(u"Quorbel"_ustr));
    CPPUNIT_ASSERT(xDic->getEntry(u"Quorbel"_ustr).is());
    pDocument->setView(nOwnerView);

    // Then the host is told to take it, while the document is open:
    osl::DirectoryItem aItem;
    CPPUNIT_ASSERT_EQUAL(osl::FileBase::E_None, osl::DirectoryItem::get(aDicUrl, aItem));
    CPPUNIT_ASSERT_EQUAL(std::ptrdiff_t(1),
                         std::count(aRecorder.m_aTypes.begin(), aRecorder.m_aTypes.end(),
                                    COKitCallbackType::USER_SETTINGS_PERSISTED));

    // And the same when the dictionary is stored as it is turned off, also from
    // another view, as only the owner changes it:
    xDic->setActive(true);
    CPPUNIT_ASSERT(xDic->add(u"Zibbet"_ustr, false, OUString()));
    pDocument->setView(nOtherView);
    xDic->setActive(false);
    CPPUNIT_ASSERT_EQUAL(std::ptrdiff_t(2),
                         std::count(aRecorder.m_aTypes.begin(), aRecorder.m_aTypes.end(),
                                    COKitCallbackType::USER_SETTINGS_PERSISTED));
}

namespace
{
/// The first node, depth first, whose "id" is rId and which has a child named rChild.
const boost::property_tree::ptree* findWidget(const boost::property_tree::ptree& rTree,
                                              const std::string& rId, const std::string& rChild)
{
    boost::property_tree::ptree::const_assoc_iterator itId = rTree.find("id");
    if (itId != rTree.not_found() && itId->second.get_value<std::string>() == rId
        && rTree.find(rChild) != rTree.not_found())
        return &rTree;
    for (const std::pair<const std::string, boost::property_tree::ptree>& rChildNode : rTree)
    {
        if (const boost::property_tree::ptree* pFound = findWidget(rChildNode.second, rId, rChild))
            return pFound;
    }
    return nullptr;
}

/// The kit window id of a dialog message, which is the number among its "id" keys: the
/// message of a whole dialog has the id of the dialog widget, too. 0 when there is none.
sal_uInt64 getKitWindowId(const boost::property_tree::ptree& rDialog)
{
    sal_uInt64 nWindowId = 0;
    for (const std::pair<const std::string, boost::property_tree::ptree>& rPair : rDialog)
    {
        if (rPair.first != "id")
            continue;
        if (sal_uInt64 nId = std::strtoull(rPair.second.get_value<std::string>().c_str(), nullptr, 10))
            nWindowId = nId;
    }
    return nWindowId;
}

/// Closes the dialog with the close button of its title bar, and waits until it is gone.
void closeDialog(COKitDocumentImpl* pDocument, sal_uInt64 nDialogId)
{
    pDocument->sendDialogEvent(
        nDialogId,
        "{\"id\":\"__DIALOG__\", \"cmd\": \"close\", \"data\": \"null\", \"type\": \"dialog\"}");
    Scheduler::ProcessEventsToIdle();
}

/// The imagegeneration of the last grid of characters among the dialog messages, or an empty
/// string when there is none. rDialogId is the kit window id of the dialog of that grid.
std::string getCharacterGridGeneration(const std::vector<std::string>& rPayloads,
                                       sal_uInt64& rDialogId)
{
    std::string aGeneration;
    for (const std::string& rPayload : rPayloads)
    {
        boost::property_tree::ptree aTree;
        std::stringstream aStream(rPayload);
        boost::property_tree::read_json(aStream, aTree);
        const boost::property_tree::ptree* pGrid = findWidget(aTree, "showcharset", "entries");
        if (!pGrid)
            continue;
        aGeneration = pGrid->get<std::string>("imagegeneration", "");
        if (sal_uInt64 nId = getKitWindowId(aTree))
            rDialogId = nId;
    }
    return aGeneration;
}

/// The checkbox of the row in the column the core calls nColumn, from the latest
/// message of the dialog that has toggle columns in it: 1 when it is checked, 0
/// when it is not, and -1 when there is none.
int getToggle(const std::vector<std::string>& rPayloads, int nRow, int nColumn)
{
    for (std::vector<std::string>::const_reverse_iterator it = rPayloads.rbegin();
         it != rPayloads.rend(); ++it)
    {
        if (it->find("togglecolumn") == std::string::npos)
            continue;
        boost::property_tree::ptree aTree;
        std::stringstream aStream(*it);
        boost::property_tree::read_json(aStream, aTree);
        const boost::property_tree::ptree* pList = findWidget(aTree, "list", "headers");
        if (!pList)
            continue;
        int nEntry = 0;
        for (const std::pair<const std::string, boost::property_tree::ptree>& rEntry :
             pList->get_child("entries"))
        {
            if (nEntry++ != nRow)
                continue;
            for (const std::pair<const std::string, boost::property_tree::ptree>& rColumn :
                 rEntry.second.get_child("columns"))
            {
                if (rColumn.second.get<int>("togglecolumn", -1) == nColumn)
                    return rColumn.second.get<bool>("toggle") ? 1 : 0;
            }
        }
        return -1;
    }
    return -1;
}
}

void DesktopKitTest::testSetAsDefaultTooltipForOtherUser()
{
    // Given a document whose configuration is the user's of its first view, and a
    // second view of another user, who has settings of their own:
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    pDocument->initializeForRendering("{}");
    // As the kit's main loop does, which the views are known by.
    KitHelper::registerViewCallbacks();
    comphelper::ScopeGuard aRestore([] {
        comphelper::COKit::setViewSetter(nullptr);
        comphelper::COKit::setViewGetter(nullptr);
    });
    pDocument->setViewOption("userpersistence", "true");
    const int nOtherView = pDocument->createView();
    pDocument->setView(nOtherView);
    pDocument->initializeForRendering("{}");
    pDocument->setViewOption("userpersistence", "otheruser");
    ViewCallback aView(pDocument);
    Scheduler::ProcessEventsToIdle();

    // When that user opens Bullets and Numbering:
    pDocument->postUnoCommand(".uno:BulletsAndNumberingDialog", nullptr, false);
    Scheduler::ProcessEventsToIdle();

    // Then Set as My Default is off, and says why, which is not that they have to
    // sign in:
    const boost::property_tree::ptree* pButton = nullptr;
    boost::property_tree::ptree aTree;
    sal_uInt64 nDialogId = 0;
    for (const std::string& rPayload : aView.m_aJSDialogPayloads)
    {
        std::stringstream aStream(rPayload);
        boost::property_tree::read_json(aStream, aTree);
        pButton = findWidget(aTree, "setdefault", "enabled");
        if (pButton)
        {
            nDialogId = getKitWindowId(aTree);
            break;
        }
    }
    CPPUNIT_ASSERT(pButton);
    CPPUNIT_ASSERT(nDialogId != 0);
    CPPUNIT_ASSERT_EQUAL(std::string("false"), pButton->get<std::string>("enabled"));
    // Without the accompanying fix in place, this test would have failed, as the
    // tooltip asked a signed-in user to sign in.
    CPPUNIT_ASSERT_EQUAL(std::string("This document runs with the settings of the user who "
                                     "opened it first, so only they can save a default here."),
                         pButton->get<std::string>("tooltip"));

    pDocument->sendDialogEvent(
        nDialogId, "{\"id\":\"cancel\", \"cmd\": \"click\", \"type\": \"pushbutton\"}");
    Scheduler::ProcessEventsToIdle();
}

namespace
{
/// The id of the latest dialog among the payloads that has the widget rId with the key rChild
/// in it, 0 when there is none.
sal_uInt64 getDialogIdWithWidget(const std::vector<std::string>& rPayloads, const std::string& rId,
                                 const std::string& rChild)
{
    sal_uInt64 nDialogId = 0;
    for (const std::string& rPayload : rPayloads)
    {
        boost::property_tree::ptree aTree;
        std::stringstream aStream(rPayload);
        boost::property_tree::read_json(aStream, aTree);
        if (!findWidget(aTree, rId, rChild))
            continue;
        if (sal_uInt64 nId = getKitWindowId(aTree))
            nDialogId = nId;
    }
    return nDialogId;
}

/// The id of the latest AutoCorrect Options dialog among the payloads, 0 when there is none.
sal_uInt64 getAutoCorrectDialogId(const std::vector<std::string>& rPayloads)
{
    return getDialogIdWithWidget(rPayloads, "tabcontrol", "tabs");
}

bool hasPayloadWith(const std::vector<std::string>& rPayloads, std::string_view rText)
{
    return std::any_of(rPayloads.begin(), rPayloads.end(), [rText](const std::string& rPayload) {
        return rPayload.find(rText) != std::string::npos;
    });
}
}

void DesktopKitTest::testSpecialCharactersGridSentOnce()
{
    // Given a text document:
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    pDocument->initializeForRendering("{}");
    ViewCallback aView(pDocument);
    Scheduler::ProcessEventsToIdle();
    aView.m_aJSDialogPayloads.clear();

    // When the user opens the Special Characters dialog:
    pDocument->postUnoCommand(".uno:InsertSymbol", nullptr, false);
    Scheduler::ProcessEventsToIdle();

    // Then the grid of characters, which holds every character of the font, reaches the
    // client once, in the message of the whole dialog:
    int nGrids = 0;
    sal_uInt64 nDialogId = 0;
    for (const std::string& rPayload : aView.m_aJSDialogPayloads)
    {
        if (rPayload.find("\"id\": \"showcharset\"") == std::string::npos)
            continue;
        ++nGrids;
        boost::property_tree::ptree aTree;
        std::stringstream aStream(rPayload);
        boost::property_tree::read_json(aStream, aTree);
        nDialogId = getKitWindowId(aTree);
    }
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 2
    // i.e. an update of the grid went out before the dialog, which has the grid as well.
    CPPUNIT_ASSERT_EQUAL(1, nGrids);
    CPPUNIT_ASSERT(nDialogId != 0);

    closeDialog(pDocument, nDialogId);
}

void DesktopKitTest::testAutoFilterListSentOnce()
{
    // Given a spreadsheet with an AutoFilter button in A1:
    COKitDocumentImpl* pDocument = loadDoc("autofilter.fods", COKitDocumentType::SPREADSHEET);
    pDocument->initializeForRendering("{}");
    ViewCallback aView(pDocument);
    pDocument->postUnoCommand(".uno:GoToCell",
                              "{ \"ToPoint\": { \"type\": \"string\", \"value\": \"A1\" } }",
                              false);
    Scheduler::ProcessEventsToIdle();
    aView.m_aJSDialogPayloads.clear();

    // When the user opens the AutoFilter popup:
    pDocument->postUnoCommand(".uno:DataSelect", nullptr, false);
    Scheduler::ProcessEventsToIdle();

    // Then the list of values, which can hold every value of the column, reaches the client
    // once, in the message of the whole popup:
    int nLists = 0;
    for (const std::string& rPayload : aView.m_aJSDialogPayloads)
    {
        if (rPayload.find("\"id\": \"check_list_box\"") == std::string::npos)
            continue;
        ++nLists;
        CPPUNIT_ASSERT(rPayload.find("\"type\": \"modalpopup\"") != std::string::npos);
    }
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 2
    // i.e. an update of the list went out before the popup, which has the list as well.
    CPPUNIT_ASSERT_EQUAL(1, nLists);
}

namespace
{
/// The AutoFilter check list of the last dialog message that has one. rPopupId is the kit
/// window id of its popup.
boost::property_tree::ptree getCheckList(const std::vector<std::string>& rPayloads,
                                         sal_uInt64& rPopupId)
{
    boost::property_tree::ptree aList;
    for (const std::string& rPayload : rPayloads)
    {
        boost::property_tree::ptree aTree;
        std::stringstream aStream(rPayload);
        boost::property_tree::read_json(aStream, aTree);
        const boost::property_tree::ptree* pList = findWidget(aTree, "check_list_box", "entries");
        if (!pList)
            continue;
        aList = *pList;
        rPopupId = getKitWindowId(aTree);
    }
    return aList;
}
}

void DesktopKitTest::testAutoFilterListSentInParts()
{
    // An AutoFilter button over a column of 2500 different values.
    COKitDocumentImpl* pDocument = loadDoc("autofilter-long.fods", COKitDocumentType::SPREADSHEET);
    pDocument->initializeForRendering("{}");
    ViewCallback aView(pDocument);
    pDocument->postUnoCommand(".uno:GoToCell",
                              "{ \"ToPoint\": { \"type\": \"string\", \"value\": \"A1\" } }",
                              false);
    Scheduler::ProcessEventsToIdle();
    aView.m_aJSDialogPayloads.clear();

    pDocument->postUnoCommand(".uno:DataSelect", nullptr, false);
    Scheduler::ProcessEventsToIdle();

    // The popup has the first and the last rows of the list, and how long the list is.
    sal_uInt64 nPopupId = 0;
    boost::property_tree::ptree aList = getCheckList(aView.m_aJSDialogPayloads, nPopupId);
    CPPUNIT_ASSERT_EQUAL(2500, aList.get<int>("totalEntries"));
    CPPUNIT_ASSERT_EQUAL(size_t(500), aList.get_child("entries").size());
    CPPUNIT_ASSERT_EQUAL(2499, aList.get_child("entries").back().second.get<int>("row"));
    aView.m_aJSDialogPayloads.clear();

    pDocument->sendDialogEvent(nPopupId, "{\"id\":\"check_list_box\", \"cmd\": \"showrows\", "
                                         "\"data\": \"1200\", \"type\": \"treeview\"}");
    Scheduler::ProcessEventsToIdle();

    // The rows around the one asked for come between the first and the last ones.
    aList = getCheckList(aView.m_aJSDialogPayloads, nPopupId);
    CPPUNIT_ASSERT_EQUAL(size_t(600), aList.get_child("entries").size());
    auto aEntry = aList.get_child("entries").begin();
    std::advance(aEntry, 100);
    CPPUNIT_ASSERT_EQUAL(1000, aEntry->second.get<int>("row"));
    aView.m_aJSDialogPayloads.clear();

    // {"row":0,"text":"1777"}, and the list holds the numbers from 2 on.
    pDocument->sendDialogEvent(
        nPopupId, "{\"id\":\"check_list_box\", \"cmd\": \"findrow\", \"data\": "
                  "\"%7B%22row%22%3A0%2C%22text%22%3A%221777%22%7D\", \"type\": \"treeview\"}");
    Scheduler::ProcessEventsToIdle();

    // The row with the text is selected, among the rows around it.
    aList = getCheckList(aView.m_aJSDialogPayloads, nPopupId);
    aEntry = aList.get_child("entries").begin();
    std::advance(aEntry, 300);
    CPPUNIT_ASSERT_EQUAL(1775, aEntry->second.get<int>("row"));
    CPPUNIT_ASSERT_EQUAL(std::string("1777"), aEntry->second.get<std::string>("text"));
    CPPUNIT_ASSERT(aEntry->second.get<bool>("selected", false));
}

void DesktopKitTest::testSpecialCharactersGridOfOtherFontRedrawn()
{
    // Given the Special Characters dialog of a text document:
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    pDocument->initializeForRendering("{}");
    ViewCallback aView(pDocument);
    Scheduler::ProcessEventsToIdle();
    pDocument->postUnoCommand(".uno:InsertSymbol", nullptr, false);
    Scheduler::ProcessEventsToIdle();

    sal_uInt64 nDialogId = 0;
    std::string aFirstGeneration;
    std::string aOtherFont;
    int nOtherFont = -1;
    for (const std::string& rPayload : aView.m_aJSDialogPayloads)
    {
        boost::property_tree::ptree aTree;
        std::stringstream aStream(rPayload);
        boost::property_tree::read_json(aStream, aTree);
        const boost::property_tree::ptree* pGrid = findWidget(aTree, "showcharset", "entries");
        const boost::property_tree::ptree* pFonts = findWidget(aTree, "fontlb", "entries");
        if (!pGrid || !pFonts)
            continue;
        nDialogId = getKitWindowId(aTree);
        aFirstGeneration = pGrid->get<std::string>("imagegeneration", "");
        const std::string aCurrentFont = pFonts->get<std::string>("text", "");
        int nPos = 0;
        for (const std::pair<const std::string, boost::property_tree::ptree>& rFont :
             pFonts->get_child("entries"))
        {
            if (rFont.second.get_value<std::string>() != aCurrentFont)
            {
                aOtherFont = rFont.second.get_value<std::string>();
                nOtherFont = nPos;
                break;
            }
            ++nPos;
        }
    }
    CPPUNIT_ASSERT(nDialogId != 0);
    CPPUNIT_ASSERT(nOtherFont >= 0);
    aView.m_aJSDialogPayloads.clear();

    // When the user picks another font:
    const std::string aSelect = "{\"id\":\"fontlb\", \"cmd\": \"selected\", \"data\": \""
                                + std::to_string(nOtherFont) + ";" + aOtherFont
                                + "\", \"type\": \"combobox\"}";
    pDocument->sendDialogEvent(nDialogId, aSelect.c_str());
    Scheduler::ProcessEventsToIdle();

    // Then the grid of the other font tells the client that its glyphs are new, even where
    // the two fonts have the same characters, whose entries look the same:
    const std::string aOtherGeneration
        = getCharacterGridGeneration(aView.m_aJSDialogPayloads, nDialogId);
    // Without the accompanying fix in place, this test would have failed, as the grid had no
    // imagegeneration at all.
    CPPUNIT_ASSERT(!aOtherGeneration.empty());
    CPPUNIT_ASSERT(aOtherGeneration != aFirstGeneration);

    closeDialog(pDocument, nDialogId);
}

void DesktopKitTest::testSpecialCharactersGridOfReopenedDialogRedrawn()
{
    // Given a text document whose Special Characters dialog was open before:
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    pDocument->initializeForRendering("{}");
    ViewCallback aView(pDocument);
    Scheduler::ProcessEventsToIdle();
    pDocument->postUnoCommand(".uno:InsertSymbol", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    sal_uInt64 nDialogId = 0;
    const std::string aFirstGeneration
        = getCharacterGridGeneration(aView.m_aJSDialogPayloads, nDialogId);
    CPPUNIT_ASSERT(nDialogId != 0);
    closeDialog(pDocument, nDialogId);
    aView.m_aJSDialogPayloads.clear();

    // When the user opens the dialog again:
    pDocument->postUnoCommand(".uno:InsertSymbol", nullptr, false);
    Scheduler::ProcessEventsToIdle();

    // Then its grid tells the client that its glyphs are new. The client keeps the glyphs of
    // the first dialog, which may have shown another font with the same characters:
    nDialogId = 0;
    const std::string aSecondGeneration
        = getCharacterGridGeneration(aView.m_aJSDialogPayloads, nDialogId);
    CPPUNIT_ASSERT(nDialogId != 0);
    CPPUNIT_ASSERT(!aSecondGeneration.empty());
    // Without the accompanying fix in place, this test would have failed, as the grid of every
    // new dialog started at the same generation.
    CPPUNIT_ASSERT(aSecondGeneration != aFirstGeneration);

    closeDialog(pDocument, nDialogId);
}

void DesktopKitTest::testAutoCorrectDialogOnlyOnce()
{
    // Writer opens AutoCorrect Options on its own, Calc and Impress through the
    // application, so both ways have to keep to one dialog at a time.
    for (const char* pName : { "blank_text.odt", "empty.ods" })
    {
        {
            // Given a document with AutoCorrect Options open:
            COKitDocumentImpl* pDocument = loadDoc(pName);
            pDocument->initializeForRendering("{}");
            // The view of the user who owns the settings, which may change them.
            KitHelper::registerViewCallbacks();
            pDocument->setViewOption("userpersistence", "true");
            ViewCallback aView(pDocument);
            Scheduler::ProcessEventsToIdle();
            pDocument->postUnoCommand(".uno:AutoCorrectDlg", nullptr, false);
            Scheduler::ProcessEventsToIdle();
            const sal_uInt64 nFirstDialog = getAutoCorrectDialogId(aView.m_aJSDialogPayloads);
            CPPUNIT_ASSERT_MESSAGE(pName, nFirstDialog != 0);

            // When it is asked for again, as another view of the kit could:
            aView.m_aJSDialogPayloads.clear();
            pDocument->postUnoCommand(".uno:AutoCorrectDlg", nullptr, false);
            Scheduler::ProcessEventsToIdle();

            // Then the answer is that the dialog is open already, instead of a second
            // one, which would overwrite what the first one changes, or more:
            // Without the accompanying fix in place, this test would have failed, as a
            // second dialog opened.
            CPPUNIT_ASSERT_EQUAL_MESSAGE(pName, sal_uInt64(0),
                                         getAutoCorrectDialogId(aView.m_aJSDialogPayloads));
            CPPUNIT_ASSERT_MESSAGE(
                pName, hasPayloadWith(aView.m_aJSDialogPayloads, "AutoCorrect Options is open already"));

            // And once the first one is closed, it opens again:
            pDocument->sendDialogEvent(
                nFirstDialog, "{\"id\":\"cancel\", \"cmd\": \"click\", \"type\": \"pushbutton\"}");
            Scheduler::ProcessEventsToIdle();
            aView.m_aJSDialogPayloads.clear();
            pDocument->postUnoCommand(".uno:AutoCorrectDlg", nullptr, false);
            Scheduler::ProcessEventsToIdle();
            const sal_uInt64 nSecondDialog = getAutoCorrectDialogId(aView.m_aJSDialogPayloads);
            CPPUNIT_ASSERT_MESSAGE(pName, nSecondDialog != 0);
            pDocument->sendDialogEvent(
                nSecondDialog, "{\"id\":\"cancel\", \"cmd\": \"click\", \"type\": \"pushbutton\"}");
            Scheduler::ProcessEventsToIdle();
            comphelper::COKit::setViewSetter(nullptr);
            comphelper::COKit::setViewGetter(nullptr);
        }
        closeDoc();
    }
}

void DesktopKitTest::testAutoCorrectDialogOfClosedView()
{
    // Given a Writer document with two views, and AutoCorrect Options open in the second:
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    pDocument->initializeForRendering("{}");
    KitHelper::registerViewCallbacks();
    comphelper::ScopeGuard aRestore([] {
        comphelper::COKit::setViewSetter(nullptr);
        comphelper::COKit::setViewGetter(nullptr);
    });
    const int nFirstView = pDocument->getView();
    const int nSecondView = pDocument->createView();
    pDocument->setView(nSecondView);
    pDocument->setViewOption("userpersistence", "true");
    SvxSwAutoFormatFlags& rFlags = SvxAutoCorrCfg::Get().GetAutoCorrect()->GetSwFlags();
    CPPUNIT_ASSERT(rFlags.m_pAutoCompleteList == nullptr);
    {
        ViewCallback aView(pDocument);
        Scheduler::ProcessEventsToIdle();
        pDocument->postUnoCommand(".uno:AutoCorrectDlg", nullptr, false);
        Scheduler::ProcessEventsToIdle();
        CPPUNIT_ASSERT(getAutoCorrectDialogId(aView.m_aJSDialogPayloads) != 0);
        // The dialog works on a copy of the word completion list.
        CPPUNIT_ASSERT(rFlags.m_pAutoCompleteList != nullptr);
    }

    // When that view goes away with the dialog open, as with a closed tab:
    pDocument->destroyView(nSecondView);
    pDocument->setView(nFirstView);
    Scheduler::ProcessEventsToIdle();

    // Then the word completion list is Writer's own again:
    // Without the accompanying fix in place, this test would have failed, as the
    // dialog kept the list locked and pointing at its copy until the next one opened.
    CPPUNIT_ASSERT(rFlags.m_pAutoCompleteList == nullptr);
}

void DesktopKitTest::testAutoCorrectSettingsOnlyForOwner()
{
    // Given a Writer document in the kit, in the view of another user than the
    // one who owns the settings it runs with:
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    pDocument->initializeForRendering("{}");
    KitHelper::registerViewCallbacks();
    comphelper::ScopeGuard aRestore([] {
        comphelper::COKit::setViewSetter(nullptr);
        comphelper::COKit::setViewGetter(nullptr);
    });
    pDocument->setViewOption("userpersistence", "true");
    pDocument->setView(pDocument->createView());
    pDocument->setViewOption("userpersistence", "otheruser");
    ViewCallback aView(pDocument);
    Scheduler::ProcessEventsToIdle();

    // Then nothing changes the lists of the owner, whichever way it would:
    SvxAutoCorrect* pAutoCorrect = SvxAutoCorrCfg::Get().GetAutoCorrect();
    CPPUNIT_ASSERT(!pAutoCorrect->AddCplSttException(u"Zzqx"_ustr, LANGUAGE_ENGLISH_US));
    CPPUNIT_ASSERT(!pAutoCorrect->FindInCplSttExceptList(LANGUAGE_ENGLISH_US, u"Zzqx"_ustr));
    CPPUNIT_ASSERT(!pAutoCorrect->PutText(u"zzqx"_ustr, u"quartz"_ustr, LANGUAGE_ENGLISH_US));

    // When AutoCorrect Options is asked for:
    pDocument->postUnoCommand(".uno:AutoCorrectDlg", nullptr, false);
    Scheduler::ProcessEventsToIdle();

    // Then it does not open, and the user is told why:
    // Without the accompanying fix in place, this test would have failed, as
    // anyone could change the owner's AutoCorrect settings.
    CPPUNIT_ASSERT_EQUAL(sal_uInt64(0), getAutoCorrectDialogId(aView.m_aJSDialogPayloads));
    CPPUNIT_ASSERT(hasPayloadWith(aView.m_aJSDialogPayloads, "only they can change them"));

    // And a guest is told to sign in:
    aView.m_aJSDialogPayloads.clear();
    pDocument->setViewOption("userpersistence", "false");
    pDocument->postUnoCommand(".uno:AutoCorrectDlg", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(sal_uInt64(0), getAutoCorrectDialogId(aView.m_aJSDialogPayloads));
    CPPUNIT_ASSERT(
        hasPayloadWith(aView.m_aJSDialogPayloads, "Sign in to change the AutoCorrect settings"));
}

void DesktopKitTest::testAutoCorrectDialogWithoutOwner()
{
    // Given a Writer document in the kit that runs with nobody's settings:
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    pDocument->initializeForRendering("{}");
    KitHelper::registerViewCallbacks();
    comphelper::ScopeGuard aRestore([] {
        comphelper::COKit::setViewSetter(nullptr);
        comphelper::COKit::setViewGetter(nullptr);
    });
    pDocument->setViewOption("userpersistence", "noowner");
    ViewCallback aView(pDocument);
    Scheduler::ProcessEventsToIdle();

    // When AutoCorrect Options is asked for:
    pDocument->postUnoCommand(".uno:AutoCorrectDlg", nullptr, false);
    Scheduler::ProcessEventsToIdle();

    // Then it opens, as there is nobody whose settings it would change:
    // Without the accompanying fix in place, this test would have failed, as nobody
    // could change the settings of such a document, not even for the session.
    const sal_uInt64 nDialogId = getAutoCorrectDialogId(aView.m_aJSDialogPayloads);
    CPPUNIT_ASSERT(nDialogId != 0);
    pDocument->sendDialogEvent(nDialogId,
                               "{\"id\":\"cancel\", \"cmd\": \"click\", \"type\": \"pushbutton\"}");
    Scheduler::ProcessEventsToIdle();
}

void DesktopKitTest::testAutoFormatToggleWithoutUserSettings()
{
    // Given a document of a host that keeps no user settings, in the view of a user:
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    KitHelper::registerViewCallbacks();
    pDocument->setViewOption("userpersistence", "false");
    const bool bAutoFormat = SvxAutoCorrCfg::Get().IsAutoFormatByInput();
    comphelper::ScopeGuard aRestore([bAutoFormat] {
        SvxAutoCorrCfg::Get().SetAutoFormatByInput(bAutoFormat);
        SvxAutoCorrCfg::Get().Commit();
        comphelper::COKit::setViewSetter(nullptr);
        comphelper::COKit::setViewGetter(nullptr);
    });

    // When the user toggles AutoCorrect While Typing:
    pDocument->postUnoCommand(".uno:OnlineAutoFormat", nullptr, false);
    Scheduler::ProcessEventsToIdle();

    // Then it applies, as there is nobody whose settings it would change:
    // Without the accompanying fix in place, this test would have failed, as the
    // toggle was refused.
    CPPUNIT_ASSERT_EQUAL(!bAutoFormat, SvxAutoCorrCfg::Get().IsAutoFormatByInput());
}

void DesktopKitTest::testDictionaryWithoutUserSettings()
{
    // Given a dictionary, and a document of a host that keeps no user settings, in the view of a
    // user:
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    KitHelper::registerViewCallbacks();
    pDocument->setViewOption("userpersistence", "false");
    const OUString aDicUrl = SvtPathOptions().SubstituteVariable(u"$(user)/wordbook/zzqy.dic"_ustr);
    comphelper::ScopeGuard aRestore([&aDicUrl] {
        osl::File::remove(aDicUrl);
        comphelper::COKit::setViewSetter(nullptr);
        comphelper::COKit::setViewGetter(nullptr);
    });
    uno::Reference<linguistic2::XSearchableDictionaryList> xDicList
        = linguistic2::DictionaryList::create(comphelper::getProcessComponentContext());
    uno::Reference<linguistic2::XDictionary> xDic = xDicList->createDictionary(
        u"zzqy.dic"_ustr, lang::Locale(), linguistic2::DictionaryType_POSITIVE, aDicUrl);

    // When the user adds a word to it:
    const linguistic::DictionaryError eAdded
        = linguistic::AddEntryToDic(xDic, u"Plorkvane"_ustr, false, OUString());

    // Then the word is there, as there is nobody whose dictionary it would change:
    // Without the accompanying fix in place, this test would have failed, as the
    // word was refused.
    CPPUNIT_ASSERT_EQUAL(linguistic::DictionaryError::NONE, eAdded);
    CPPUNIT_ASSERT(xDic->getEntry(u"Plorkvane"_ustr).is());
    CPPUNIT_ASSERT(xDic->remove(u"Plorkvane"_ustr));
}

namespace
{
/// Writes a positive dictionary for any language with these words, one on each line.
void writeDictionaryFile(const OUString& rUrl, std::string_view aWords)
{
    osl::File::remove(rUrl);
    osl::File aFile(rUrl);
    CPPUNIT_ASSERT_EQUAL(osl::FileBase::E_None,
                         aFile.open(osl_File_OpenFlag_Write | osl_File_OpenFlag_Create));
    const OString aContent
        = OString::Concat("OOoUserDict1\nlang: <none>\ntype: positive\n---\n") + aWords;
    sal_uInt64 nWritten = 0;
    CPPUNIT_ASSERT_EQUAL(osl::FileBase::E_None,
                         aFile.write(aContent.getStr(), aContent.getLength(), nWritten));
    CPPUNIT_ASSERT_EQUAL(osl::FileBase::E_None, aFile.close());
}

/// How many dictionaries of the list have this name.
sal_Int16 countDictionaries(const uno::Reference<linguistic2::XSearchableDictionaryList>& rxList,
                            std::u16string_view aName)
{
    sal_Int16 nCount = 0;
    for (const uno::Reference<linguistic2::XDictionary>& xDic : rxList->getDictionaries())
    {
        if (xDic->getName() == aName)
            ++nCount;
    }
    return nCount;
}

/// Creates the dictionary list again, as a new configuration of the kit does.
void reinitializeDictionaryList(const uno::Reference<linguistic2::XSearchableDictionaryList>& rxList)
{
    uno::Reference<lang::XInitialization>(rxList, uno::UNO_QUERY_THROW)->initialize({});
}

/// Writes the settings of a user into the folder rFolder, in which the ActiveDictionaries list has
/// these names.
void writeActiveDictionaries(const OUString& rFolder,
                             std::initializer_list<std::u16string_view> aNames)
{
    CPPUNIT_ASSERT_EQUAL(osl::FileBase::E_None, osl::Directory::createPath(rFolder));
    OUString aItems;
    for (const std::u16string_view& aName : aNames)
        aItems += OUString::Concat("<it>") + aName + "</it>";
    const OString aContent
        = OUString(u"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                   "<oor:items xmlns:oor=\"http://openoffice.org/2001/registry\">\n"
                   "  <item oor:path=\"/org.openoffice.Office.Linguistic/General/DictionaryList\">\n"
                   "    <prop oor:name=\"ActiveDictionaries\" oor:op=\"fuse\"><value>"_ustr
                   + aItems + "</value></prop>\n  </item>\n</oor:items>\n")
              .toUtf8();
    osl::File aXcu(rFolder + "/documentView.xcu");
    CPPUNIT_ASSERT_EQUAL(osl::FileBase::E_None,
                         aXcu.open(osl_File_OpenFlag_Write | osl_File_OpenFlag_Create));
    sal_uInt64 nWritten = 0;
    CPPUNIT_ASSERT_EQUAL(osl::FileBase::E_None,
                         aXcu.write(aContent.getStr(), aContent.getLength(), nWritten));
    CPPUNIT_ASSERT_EQUAL(osl::FileBase::E_None, aXcu.close());
}
}

void DesktopKitTest::testDictionaryFollowsItsFile()
{
    // A user dictionary that the settings dialog rewrites or deletes while the engine runs.
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    KitHelper::registerViewCallbacks();
    pDocument->setViewOption("userpersistence", "false");
    // A name with a space, which its URL writes as %20.
    const OUString aDicUrl
        = SvtPathOptions().SubstituteVariable(u"$(user)/wordbook/zz%20qz.dic"_ustr);
    uno::Reference<linguistic2::XSearchableDictionaryList> xDicList
        = linguistic2::DictionaryList::create(comphelper::getProcessComponentContext());
    comphelper::ScopeGuard aRestore([&aDicUrl, &xDicList] {
        osl::File::remove(aDicUrl);
        reinitializeDictionaryList(xDicList);
        comphelper::COKit::setViewSetter(nullptr);
        comphelper::COKit::setViewGetter(nullptr);
    });
    writeDictionaryFile(aDicUrl, "Plorkvane\n");
    reinitializeDictionaryList(xDicList);
    // Without the accompanying fix in place, this test would have failed, as each creation of the
    // list added the dictionary once more.
    reinitializeDictionaryList(xDicList);
    CPPUNIT_ASSERT_EQUAL(sal_Int16(1), countDictionaries(xDicList, u"zz qz.dic"));
    uno::Reference<linguistic2::XDictionary> xDic = xDicList->getDictionaryByName(u"zz qz.dic"_ustr);
    CPPUNIT_ASSERT(xDic.is());
    CPPUNIT_ASSERT(xDic->getEntry(u"Plorkvane"_ustr).is());
    // A word added in memory only, which the edited file below wins over.
    CPPUNIT_ASSERT(xDic->add(u"Zibbet"_ustr, false, OUString()));

    writeDictionaryFile(aDicUrl, "Quorbel\n");
    reinitializeDictionaryList(xDicList);

    // Without the accompanying fix in place, this test would have failed, as the list kept the
    // dictionary it had already read.
    xDic = xDicList->getDictionaryByName(u"zz qz.dic"_ustr);
    CPPUNIT_ASSERT(xDic.is());
    CPPUNIT_ASSERT(xDic->isActive());
    CPPUNIT_ASSERT(xDic->getEntry(u"Quorbel"_ustr).is());
    CPPUNIT_ASSERT(!xDic->getEntry(u"Plorkvane"_ustr).is());
    CPPUNIT_ASSERT(!xDic->getEntry(u"Zibbet"_ustr).is());

    // A deleted file takes its dictionary out of the list, and the words held in memory stay
    // unsaved.
    CPPUNIT_ASSERT(xDic->add(u"Zibbet"_ustr, false, OUString()));
    CPPUNIT_ASSERT_EQUAL(osl::FileBase::E_None, osl::File::remove(aDicUrl));
    reinitializeDictionaryList(xDicList);
    CPPUNIT_ASSERT(!xDicList->getDictionaryByName(u"zz qz.dic"_ustr).is());
    osl::DirectoryItem aItem;
    CPPUNIT_ASSERT_EQUAL(osl::FileBase::E_NOENT, osl::DirectoryItem::get(aDicUrl, aItem));
}

void DesktopKitTest::testUserDictionaryFolder()
{
    // An app keeps the user's dictionaries in its settings folder, and the words added to the
    // profile before stay.
    COKitImpl aOffice;
    const uno::Reference<util::XPathSettings> xPathSettings
        = util::thePathSettings::get(comphelper::getProcessComponentContext());
    OUString aProfileFolder;
    xPathSettings->getPropertyValue(u"Dictionary_writable"_ustr) >>= aProfileFolder;
    const OUString aProfileDicUrl = aProfileFolder + "/zzqw.dic";
    utl::TempFileNamed aTempDir(nullptr, /*bDirectory=*/true);
    aTempDir.EnableKillingFile();
    // The app writes a quote in a folder name as %27, the engine's file functions keep it as is.
    const OUString aFolder = aTempDir.GetURL() + "/word%20book's";
    const OString aFolderFromApp = OUString(aTempDir.GetURL() + "/word%20book%27s/").toUtf8();
    uno::Reference<linguistic2::XSearchableDictionaryList> xDicList
        = linguistic2::DictionaryList::create(comphelper::getProcessComponentContext());
    comphelper::ScopeGuard aRestore([&] {
        xPathSettings->setPropertyValue(u"Dictionary_writable"_ustr, uno::Any(aProfileFolder));
        osl::File::remove(aProfileDicUrl);
        comphelper::DirectoryHelper::deleteDirRecursively(aFolder);
        reinitializeDictionaryList(xDicList);
    });
    writeDictionaryFile(aProfileDicUrl, "Plorkvane\n");
    // Read from the profile, before the app names its own folder.
    reinitializeDictionaryList(xDicList);
    CPPUNIT_ASSERT(xDicList->getDictionaryByName(u"zzqw.dic"_ustr).is());
    // A dictionary the user stored in the folder before, while no document was open.
    CPPUNIT_ASSERT_EQUAL(osl::FileBase::E_None, osl::Directory::createPath(aFolder));
    writeDictionaryFile(aFolder + "/zzqv.dic", "Quorbel\n");

    aOffice.setOption("userdictionaryfolder", aFolderFromApp.getStr());

    OUString aWritePath;
    xPathSettings->getPropertyValue(u"Dictionary_writable"_ustr) >>= aWritePath;
    CPPUNIT_ASSERT_EQUAL(aFolder, aWritePath);
    uno::Reference<linguistic2::XDictionary> xDic = xDicList->getDictionaryByName(u"zzqw.dic"_ustr);
    CPPUNIT_ASSERT(xDic.is());
    CPPUNIT_ASSERT_EQUAL(OUString(aFolder + "/zzqw.dic"),
                         uno::Reference<frame::XStorable>(xDic, uno::UNO_QUERY_THROW)->getLocation());
    CPPUNIT_ASSERT(xDic->getEntry(u"Plorkvane"_ustr).is());
    CPPUNIT_ASSERT(xDicList->getDictionaryByName(u"zzqv.dic"_ustr).is());

    // The copy is taken once: a dictionary the user then deletes from the folder stays deleted.
    CPPUNIT_ASSERT_EQUAL(osl::FileBase::E_None, osl::File::remove(aFolder + "/zzqw.dic"));
    aOffice.setOption("userdictionaryfolder", aFolderFromApp.getStr());
    reinitializeDictionaryList(xDicList);
    CPPUNIT_ASSERT(!xDicList->getDictionaryByName(u"zzqw.dic"_ustr).is());
    // And the dictionaries of the folder are read once each.
    CPPUNIT_ASSERT_EQUAL(sal_Int16(1), countDictionaries(xDicList, u"zzqv.dic"));
}

void DesktopKitTest::testUserSettingsSetActiveDictionaries()
{
    // Given the dictionaries that are active by default:
    COKitImpl aOffice;
    const uno::Sequence<OUString> aDefaultActive
        = officecfg::Office::Linguistic::General::DictionaryList::ActiveDictionaries::get();
    utl::TempFileNamed aTempDir(nullptr, /*bDirectory=*/true);
    aTempDir.EnableKillingFile();
    const OUString aXcuFolder = aTempDir.GetURL() + "/xcu";
    comphelper::ScopeGuard aRestore([&] {
        std::shared_ptr<comphelper::ConfigurationChanges> xChanges
            = comphelper::ConfigurationChanges::create();
        officecfg::Office::Linguistic::General::DictionaryList::ActiveDictionaries::set(
            aDefaultActive, xChanges);
        xChanges->commit();
        comphelper::COKit::setUserConfigDir(OUString());
        comphelper::DirectoryHelper::deleteDirRecursively(aXcuFolder);
    });

    // When the settings of the user name only the dictionary that new words go into:
    writeActiveDictionaries(aXcuFolder, { u"standard.dic" });
    aOffice.setOption("addconfig", aTempDir.GetURL().toUtf8().getStr());

    // Then that is the list of the active dictionaries:
    const uno::Sequence<OUString> aActive
        = officecfg::Office::Linguistic::General::DictionaryList::ActiveDictionaries::get();
    // Without the accompanying fix in place, this test would have failed, as the settings of the
    // user left the list as it was.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), aActive.getLength());
    CPPUNIT_ASSERT_EQUAL(u"standard.dic"_ustr, aActive[0]);
}

void DesktopKitTest::testBuiltInDictionariesFollowTheSettings()
{
    // The installation has dictionaries that the settings of the user switch on and off. The
    // dictionaries of the user and of the server are always on.
    COKitImpl aOffice;
    const uno::Sequence<OUString> aDefaultActive
        = officecfg::Office::Linguistic::General::DictionaryList::ActiveDictionaries::get();
    const OUString aUserDicUrl
        = SvtPathOptions().SubstituteVariable(u"$(user)/wordbook/zzqu.dic"_ustr);
    // The profile of the tests has a technical.dic of its own, which would be read instead of the
    // one of the installation.
    const OUString aProfileTechnicalUrl
        = SvtPathOptions().SubstituteVariable(u"$(user)/wordbook/technical.dic"_ustr);
    utl::TempFileNamed aTempDir(nullptr, /*bDirectory=*/true);
    aTempDir.EnableKillingFile();
    const OUString aXcuFolder = aTempDir.GetURL() + "/xcu";
    const OUString aPresetsFolder = aTempDir.GetURL() + "/presets";
    const OUString aSetAsideUrl = aTempDir.GetURL() + "/technical.dic";
    CPPUNIT_ASSERT_EQUAL(osl::FileBase::E_None, osl::File::move(aProfileTechnicalUrl, aSetAsideUrl));
    uno::Reference<linguistic2::XSearchableDictionaryList> xDicList
        = linguistic2::DictionaryList::create(comphelper::getProcessComponentContext());
    comphelper::ScopeGuard aRestore([&] {
        osl::File::move(aSetAsideUrl, aProfileTechnicalUrl);
        std::shared_ptr<comphelper::ConfigurationChanges> xChanges
            = comphelper::ConfigurationChanges::create();
        officecfg::Office::Linguistic::General::DictionaryList::ActiveDictionaries::set(
            aDefaultActive, xChanges);
        xChanges->commit();
        comphelper::COKit::setUserConfigDir(OUString());
        comphelper::COKit::setSharedPresetsDir(OUString());
        osl::File::remove(aUserDicUrl);
        comphelper::DirectoryHelper::deleteDirRecursively(aXcuFolder);
        comphelper::DirectoryHelper::deleteDirRecursively(aPresetsFolder);
        reinitializeDictionaryList(xDicList);
    });
    writeDictionaryFile(aUserDicUrl, "Plorkvane\n");
    // A dictionary that the server gives to every user, which the setting does not name either.
    CPPUNIT_ASSERT_EQUAL(osl::FileBase::E_None,
                         osl::Directory::createPath(aPresetsFolder + "/wordbook"));
    writeDictionaryFile(aPresetsFolder + "/wordbook/zzqs.dic", "Quorvlant\n");
    aOffice.setOption("addsharedpresetpaths", aPresetsFolder.toUtf8().getStr());
    // The dictionary of the old Hungarian spelling rules is named by its title, with a dot at the
    // end in the place of an extension.
    const OUString aOldHungarian = u"R\u00e9gi helyes\u00edr\u00e1s (AkH. 11.)."_ustr;
    CPPUNIT_ASSERT(xDicList->getDictionaryByName(u"technical.dic"_ustr)->isActive());
    // Without the accompanying fix in place, this test would have failed, as every dictionary
    // was active whatever the settings said.
    CPPUNIT_ASSERT(!xDicList->getDictionaryByName(aOldHungarian)->isActive());
    CPPUNIT_ASSERT(xDicList->getDictionaryByName(u"zzqu.dic"_ustr)->isActive());
    CPPUNIT_ASSERT(xDicList->getDictionaryByName(u"zzqs.dic"_ustr)->isActive());

    // When the settings of the user switch the old Hungarian spelling on and the technical
    // terms off:
    writeActiveDictionaries(aXcuFolder, { u"standard.dic", aOldHungarian });
    aOffice.setOption("addconfig", aTempDir.GetURL().toUtf8().getStr());

    // Then the two dictionaries swap, and the ones of the user and of the server stay on.
    CPPUNIT_ASSERT(!xDicList->getDictionaryByName(u"technical.dic"_ustr)->isActive());
    CPPUNIT_ASSERT(xDicList->getDictionaryByName(aOldHungarian)->isActive());
    CPPUNIT_ASSERT(xDicList->getDictionaryByName(u"zzqu.dic"_ustr)->isActive());
    CPPUNIT_ASSERT(xDicList->getDictionaryByName(u"zzqs.dic"_ustr)->isActive());
}

void DesktopKitTest::testBuiltInDictionariesListed()
{
    // Given the dictionaries of the installation, one of them for the old Hungarian spelling
    // rules, and a dictionary of the user:
    COKitImpl aOffice;
    const OUString aUserDicUrl
        = SvtPathOptions().SubstituteVariable(u"$(user)/wordbook/zzqw.dic"_ustr);
    uno::Reference<linguistic2::XSearchableDictionaryList> xDicList
        = linguistic2::DictionaryList::create(comphelper::getProcessComponentContext());
    comphelper::ScopeGuard aRestore([&] {
        osl::File::remove(aUserDicUrl);
        reinitializeDictionaryList(xDicList);
    });
    writeDictionaryFile(aUserDicUrl, "Plorkvane\n");
    reinitializeDictionaryList(xDicList);
    CPPUNIT_ASSERT(xDicList->getDictionaryByName(u"zzqw.dic"_ustr).is());

    // When the client asks which dictionaries come with the installation:
    const std::string aValues = aOffice.getGlobalCommandValues(".uno:BuiltInDictionaries");

    // Then the answer has the one that is read from the installation, with its words, and none
    // of the user's own:
    std::stringstream aStream(aValues);
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    CPPUNIT_ASSERT_EQUAL(std::string(".uno:BuiltInDictionaries"),
                         aTree.get<std::string>("commandName"));
    const OUString aOldHungarian = u"R\u00e9gi helyes\u00edr\u00e1s (AkH. 11.)."_ustr;
    std::optional<boost::property_tree::ptree> oDictionary;
    for (const auto& rEntry : aTree.get_child("commandValues"))
    {
        const OUString aName = OUString::fromUtf8(rEntry.second.get<std::string>("name"));
        CPPUNIT_ASSERT(aName != "zzqw.dic");
        if (aName == aOldHungarian)
            oDictionary = rEntry.second;
    }
    CPPUNIT_ASSERT(oDictionary);
    const boost::property_tree::ptree& rDictionary = *oDictionary;
    CPPUNIT_ASSERT_EQUAL(std::string("hu-HU"), rDictionary.get<std::string>("language"));
    CPPUNIT_ASSERT_EQUAL(std::string("positive"), rDictionary.get<std::string>("type"));
    // The default of the ActiveDictionaries setting does not name it.
    CPPUNIT_ASSERT(!rDictionary.get<bool>("active"));
    bool bHasWord = false;
    for (const auto& rWord : rDictionary.get_child("words"))
        bHasWord = bHasWord || rWord.second.get_value<std::string>() == "Adriennel";
    CPPUNIT_ASSERT(bHasWord);
}

void DesktopKitTest::testAutoCorrectDialogToggleColumns()
{
    // Given a Writer document in the kit, in the view of the user who owns its
    // settings:
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    pDocument->initializeForRendering("{}");
    KitHelper::registerViewCallbacks();
    comphelper::ScopeGuard aRestoreView([] {
        comphelper::COKit::setViewSetter(nullptr);
        comphelper::COKit::setViewGetter(nullptr);
    });
    pDocument->setViewOption("userpersistence", "true");
    ViewCallback aView(pDocument);
    Scheduler::ProcessEventsToIdle();
    SvxAutoCorrect* pAutoCorrect = SvxAutoCorrCfg::Get().GetAutoCorrect();
    const bool bCapitalStartSentence = pAutoCorrect->IsAutoCorrFlag(ACFlags::CapitalStartSentence);
    comphelper::ScopeGuard aRestore([pAutoCorrect, bCapitalStartSentence] {
        pAutoCorrect->SetAutoCorrFlag(ACFlags::CapitalStartSentence, bCapitalStartSentence);
        SvxAutoCorrCfg::Get().SetModified();
        SvxAutoCorrCfg::Get().Commit();
    });
    pAutoCorrect->SetAutoCorrFlag(ACFlags::CapitalStartSentence, true);

    // When the AutoCorrect Options dialog is opened, on its Options page:
    pDocument->postUnoCommand(".uno:AutoCorrectDlg", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    sal_uInt64 nDialogId = 0;
    int nApplyPage = -1;
    for (const std::string& rPayload : aView.m_aJSDialogPayloads)
    {
        boost::property_tree::ptree aTree;
        std::stringstream aStream(rPayload);
        boost::property_tree::read_json(aStream, aTree);
        const boost::property_tree::ptree* pTabs = findWidget(aTree, "tabcontrol", "tabs");
        if (!pTabs)
            continue;
        for (const std::pair<const std::string, boost::property_tree::ptree>& rPair : aTree)
        {
            if (rPair.first != "id")
                continue;
            if (sal_uInt64 nId = std::strtoull(rPair.second.get_value<std::string>().c_str(), nullptr, 10))
                nDialogId = nId;
        }
        int nTab = 0;
        for (const std::pair<const std::string, boost::property_tree::ptree>& rTab :
             pTabs->get_child("tabs"))
        {
            // A vertical tab control names its tabs by their text.
            if (rTab.second.get<std::string>("text") == "Options")
                nApplyPage = nTab;
            ++nTab;
        }
    }
    // Without the accompanying fix in place, the dialog was disabled in the kit.
    CPPUNIT_ASSERT(nDialogId != 0);
    CPPUNIT_ASSERT(nApplyPage != -1);
    pDocument->sendDialogEvent(nDialogId,
                               OString("{\"id\":\"tabcontrol\", \"cmd\": \"selecttab\", \"data\": \""
                                       + OString::number(nApplyPage)
                                       + "\", \"type\": \"tabcontrol\"}")
                                   .getStr());
    Scheduler::ProcessEventsToIdle();

    // Then "Capitalize first letter of every sentence", row 2, has a checkbox
    // for each column, [M] and [T]:
    // Without the accompanying fix in place, no checkbox of a column of its own
    // was sent, so neither could be seen or changed.
    CPPUNIT_ASSERT_EQUAL(1, getToggle(aView.m_aJSDialogPayloads, 2, 1));
    CPPUNIT_ASSERT(getToggle(aView.m_aJSDialogPayloads, 2, 0) != -1);

    // And unticking the [T] one, While Typing, and accepting the dialog turns
    // the option off for typing:
    pDocument->sendDialogEvent(
        nDialogId, "{\"id\":\"list\", \"cmd\": \"change\", \"data\": "
                   "\"{\\\"row\\\": 2, \\\"col\\\": 1, \\\"value\\\": false}\", \"type\": \"treeview\"}");
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(0, getToggle(aView.m_aJSDialogPayloads, 2, 1));
    pDocument->sendDialogEvent(nDialogId,
                               "{\"id\":\"ok\", \"cmd\": \"click\", \"data\": \"undefined\", \"type\": \"pushbutton\"}");
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!pAutoCorrect->IsAutoCorrFlag(ACFlags::CapitalStartSentence));
}

namespace
{
/// The ids of the push buttons whose id starts with rPrefix, in the order of the tree.
void collectButtonIds(const boost::property_tree::ptree& rTree, std::string_view rPrefix,
                      std::vector<std::string>& rIds)
{
    if (rTree.get<std::string>("type", "") == "pushbutton")
    {
        std::string aId = rTree.get<std::string>("id", "");
        if (aId.starts_with(rPrefix))
            rIds.push_back(aId);
    }
    for (const std::pair<const std::string, boost::property_tree::ptree>& rChild : rTree)
        collectButtonIds(rChild.second, rPrefix, rIds);
}
}

void DesktopKitTest::testCustomPropertiesKeptByRemoveOfEmptyLine()
{
    // Given a document with one custom property:
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    uno::Reference<document::XDocumentPropertiesSupplier> xSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<beans::XPropertyContainer> xUserProperties
        = xSupplier->getDocumentProperties()->getUserDefinedProperties();
    xUserProperties->addProperty(u"Kept"_ustr, beans::PropertyAttribute::REMOVABLE,
                                 uno::Any(u"value"_ustr));
    pDocument->initializeForRendering("{}");
    ViewCallback aView(pDocument);
    Scheduler::ProcessEventsToIdle();

    // And Properties open, with a second, new property line under the first one:
    pDocument->postUnoCommand(".uno:SetDocumentProperties", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    const sal_uInt64 nDialogId = getDialogIdWithWidget(aView.m_aJSDialogPayloads, "add", "type");
    CPPUNIT_ASSERT(nDialogId != 0);
    pDocument->sendDialogEvent(nDialogId,
                               "{\"id\":\"add\", \"cmd\": \"click\", \"type\": \"pushbutton\"}");
    Scheduler::ProcessEventsToIdle();

    // The latest full message of the dialog has the Remove buttons of all lines.
    std::vector<std::string> aRemoveIds;
    for (std::vector<std::string>::const_reverse_iterator it = aView.m_aJSDialogPayloads.rbegin();
         it != aView.m_aJSDialogPayloads.rend() && aRemoveIds.empty(); ++it)
    {
        boost::property_tree::ptree aTree;
        std::stringstream aStream(*it);
        boost::property_tree::read_json(aStream, aTree);
        if (findWidget(aTree, "add", "type"))
            collectButtonIds(aTree, "remove", aRemoveIds);
    }
    CPPUNIT_ASSERT(aRemoveIds.size() >= 2);

    // When Remove is pressed on the new line and then again on the same, now empty line:
    const std::string aRemoveSecond
        = "{\"id\":\"" + aRemoveIds[1] + "\", \"cmd\": \"click\", \"type\": \"pushbutton\"}";
    pDocument->sendDialogEvent(nDialogId, aRemoveSecond.c_str());
    Scheduler::ProcessEventsToIdle();
    pDocument->sendDialogEvent(nDialogId, aRemoveSecond.c_str());
    Scheduler::ProcessEventsToIdle();
    pDocument->sendDialogEvent(nDialogId,
                               "{\"id\":\"ok\", \"cmd\": \"click\", \"type\": \"pushbutton\"}");
    Scheduler::ProcessEventsToIdle();

    // Then the property of the first line is still there:
    uno::Reference<beans::XPropertySet> xPropertySet(
        xSupplier->getDocumentProperties()->getUserDefinedProperties(), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1),
                         xPropertySet->getPropertySetInfo()->getProperties().getLength());
    CPPUNIT_ASSERT(xPropertySet->getPropertySetInfo()->hasPropertyByName(u"Kept"_ustr));
}

void DesktopKitTest::testPropertySettingOnFormulaBar()
{
    COKitImpl aOffice;
    COKitDocumentImpl* pDocument = loadDoc("formulabar.ods");
    Scheduler::ProcessEventsToIdle();

    pDocument->initializeForRendering("{}");
    Scheduler::ProcessEventsToIdle();

    ViewCallback aView(pDocument);
    Scheduler::ProcessEventsToIdle();

    // Go to A1. There are 2 words in the cell.
    pDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, 1000, 150, 1, 1, 0);
    pDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, 1000, 150, 1, 1, 0);
    Scheduler::ProcessEventsToIdle();

    // Set the focus to formulabar.
    pDocument->sendDialogEvent(0, "{\"id\":\"sc_input_window\", \"cmd\": \"grab_focus\", \"data\": \"null\", \"type\": \"drawingarea\"}");
    Scheduler::ProcessEventsToIdle();

    // Select the first word.
    pDocument->sendDialogEvent(0, "{\"id\":\"sc_input_window\", \"cmd\": \"textselection\", \"data\": \"0;3;0;0\", \"type\": \"drawingarea\"}");
    Scheduler::ProcessEventsToIdle();

    // Set bold property for the selected word.
    pDocument->postUnoCommand(".uno:Bold", nullptr, false);
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT_EQUAL(true, aView.m_stateBold);

    // Select the second word. Without the fix, this selection removes the "bold" attribute.
    pDocument->sendDialogEvent(0, "{\"id\":\"sc_input_window\", \"cmd\": \"textselection\", \"data\": \"4;9;0;0\", \"type\": \"drawingarea\"}");
    Scheduler::ProcessEventsToIdle();

    // Select the first word again.
    pDocument->sendDialogEvent(0, "{\"id\":\"sc_input_window\", \"cmd\": \"textselection\", \"data\": \"0;3;0;0\", \"type\": \"drawingarea\"}");
    Scheduler::ProcessEventsToIdle();

    // Unset bold property for the selected word.
    pDocument->postUnoCommand(".uno:Bold", nullptr, false);
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT_EQUAL(false, aView.m_stateBold); // This line doesn't pass without the fix in this commit.
}

void DesktopKitTest::testSearchTermReset()
{
    COKitImpl aOffice;
    COKitDocumentImpl* pDocument = loadDoc("empty.ods");
    Scheduler::ProcessEventsToIdle();

    pDocument->initializeForRendering("{}");
    Scheduler::ProcessEventsToIdle();

    ViewCallback aView(pDocument);
    Scheduler::ProcessEventsToIdle();

    pDocument->postUnoCommand(".uno:SearchDialog", nullptr, false);
    Scheduler::ProcessEventsToIdle();

    // Send "something" as current search string (searchterm).
    pDocument->sendDialogEvent(aView.m_findReplaceDialogId, "{\"id\":\"searchterm\", \"cmd\": \"change\", \"data\": \"something\", \"type\": \"combobox\"}");
    Scheduler::ProcessEventsToIdle();

    // Press search button.
    pDocument->sendDialogEvent(aView.m_findReplaceDialogId, "{\"id\":\"search\", \"cmd\": \"click\", \"data\": \"undefined\", \"type\": \"pushbutton\"}");
    Scheduler::ProcessEventsToIdle();

    // Close the dialog.
    pDocument->sendDialogEvent(aView.m_findReplaceDialogId, "{\"id\":\"__DIALOG__\", \"cmd\": \"close\", \"data\": \"null\", \"type\": \"dialog\"}");
    Scheduler::ProcessEventsToIdle();

    // Reopen search dialog.
    pDocument->postUnoCommand(".uno:SearchDialog", nullptr, false);
    Scheduler::ProcessEventsToIdle();

    // We should have got the "searchterm" again. It should be empty. Below line doesn't pass without the changes in this commit.
    CPPUNIT_ASSERT_EQUAL(std::string(""), aView.m_searchTerm);
}

void DesktopKitTest::testWriterShapePosSizeDialog()
{
    // cool#12182: the Position and Size dialog has to resize a selected Writer shape.
    COKitImpl aOffice;
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    Scheduler::ProcessEventsToIdle();

    pDocument->initializeForRendering("{}");
    Scheduler::ProcessEventsToIdle();

    ViewCallback aView(pDocument);
    Scheduler::ProcessEventsToIdle();

    // Insert a rectangle. It is selected after insertion.
    pDocument->postUnoCommand(".uno:BasicShapes.rectangle", nullptr, false);
    Scheduler::ProcessEventsToIdle();

    uno::Reference<drawing::XDrawPageSupplier> xDrawPageSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xDrawPage = xDrawPageSupplier->getDrawPage();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), xDrawPage->getCount());
    uno::Reference<drawing::XShape> xShape(xDrawPage->getByIndex(0), uno::UNO_QUERY);
    const awt::Size aSizeBefore = xShape->getSize();

    pDocument->postUnoCommand(".uno:TransformDialog", nullptr, false);
    Scheduler::ProcessEventsToIdle();

    // The dialog has arrived as a jsdialog.
    CPPUNIT_ASSERT(aView.m_posSizeDialogId != 0);

    // Enter a new width on the Position and Size tab and confirm with OK.
    pDocument->sendDialogEvent(aView.m_posSizeDialogId,
        "{\"id\":\"width\", \"cmd\": \"change\", \"data\": \"2\", \"type\": \"spinfield\"}");
    Scheduler::ProcessEventsToIdle();

    pDocument->sendDialogEvent(aView.m_posSizeDialogId,
        "{\"id\":\"ok\", \"cmd\": \"click\", \"data\": \"1\", \"type\": \"pushbutton\"}");
    Scheduler::ProcessEventsToIdle();

    const awt::Size aSizeAfter = xShape->getSize();
    CPPUNIT_ASSERT_MESSAGE("entered width was not applied to the shape",
                           aSizeBefore.Width != aSizeAfter.Width);
}

void DesktopKitTest::testDialogsOfOneDocumentOnly()
{
    // Suppressing a document's dialogs, because nobody is there to answer them, reaches that
    // document only. One process holds every open document, so the others go on opening theirs.
    COKitImpl aOffice;
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    Scheduler::ProcessEventsToIdle();

    pDocument->initializeForRendering("{}");
    Scheduler::ProcessEventsToIdle();

    ViewCallback aView(pDocument);
    Scheduler::ProcessEventsToIdle();

    // Insert a rectangle. It is selected after insertion, so the Position and Size dialog has
    // something to act on.
    pDocument->postUnoCommand(".uno:BasicShapes.rectangle", nullptr, false);
    Scheduler::ProcessEventsToIdle();

    const ViewShellDocId nThisDocId(pDocument->mnDocumentId);
    const ViewShellDocId nOtherDocId(pDocument->mnDocumentId + 1);

    // This document's dialogs are suppressed, so it opens none.
    comphelper::COKit::setDialogsSuppressed(nThisDocId);
    pDocument->postUnoCommand(".uno:TransformDialog", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL_MESSAGE("a document with its dialogs suppressed opened one",
                                 static_cast<unsigned long long>(0), aView.m_posSizeDialogId);

    // Suppressing another document says nothing about this one, which opens its dialog as
    // usual.
    comphelper::COKit::clearDialogsSuppressed(nThisDocId);
    comphelper::COKit::setDialogsSuppressed(nOtherDocId);
    comphelper::ScopeGuard aGuard(
        [nOtherDocId] { comphelper::COKit::clearDialogsSuppressed(nOtherDocId); });
    CPPUNIT_ASSERT(!comphelper::COKit::areDialogsSuppressed(nThisDocId));

    pDocument->postUnoCommand(".uno:TransformDialog", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_MESSAGE("suppressing another document closed this document's dialog",
                           aView.m_posSizeDialogId != 0);
}

void DesktopKitTest::testFormulaBarAcceptButton()
{
    COKitImpl aOffice;
    COKitDocumentImpl* pDocument = loadDoc("empty.ods");
    Scheduler::ProcessEventsToIdle();

    pDocument->initializeForRendering("{}");
    Scheduler::ProcessEventsToIdle();

    ViewCallback aView(pDocument);
    Scheduler::ProcessEventsToIdle();

    // Go to A1.
    pDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, 1000, 150, 1, 1, 0);
    pDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, 1000, 150, 1, 1, 0);
    Scheduler::ProcessEventsToIdle();

    // Set the focus to formulabar.
    pDocument->sendDialogEvent(0, "{\"id\":\"sc_input_window\", \"cmd\": \"grab_focus\", \"data\": \"null\", \"type\": \"drawingarea\"}");
    Scheduler::ProcessEventsToIdle();

    // Set selection (nothing selected).
    pDocument->sendDialogEvent(0, "{\"id\":\"sc_input_window\", \"cmd\": \"textselection\", \"data\": \"0;0;0;0\", \"type\": \"drawingarea\"}");
    Scheduler::ProcessEventsToIdle();

    // Set text.
    pDocument->postWindowExtTextInputEvent(0, COKitExtTextInputType::TEXTINPUT, "H");
    pDocument->postWindowExtTextInputEvent(0, COKitExtTextInputType::TEXTINPUT_END, "H");
    Scheduler::ProcessEventsToIdle();

    aView.m_JSONDialog.clear();
    pDocument->postUnoCommand(".uno:AcceptFormula", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    // Client should have receive a JSDialog event for formulabar by now.

    // These lines don't pass without the fix in this commit.
    CPPUNIT_ASSERT_EQUAL(std::string("formulabar"), aView.m_JSONDialog.get_child("jsontype").get_value<std::string>());
    CPPUNIT_ASSERT_EQUAL(std::string("setText"), aView.m_JSONDialog.get_child("data").get_child("action_type").get_value<std::string>());
    CPPUNIT_ASSERT_EQUAL(std::string("sc_input_window"), aView.m_JSONDialog.get_child("data").get_child("control_id").get_value<std::string>());
}

void DesktopKitTest::testRunMacro()
{
    COKitImpl aOffice;
    bool bNonExistentMacro;

    // Verify that running a non-existent macro returns false.
    // Note: testing a successful macro run requires either a system-level
    // Basic library (removed with the wizards module) or a document loaded
    // with MacroExecutionMode::ALWAYS_EXECUTE_NO_WARN which this test
    // framework doesn't easily support.
    bNonExistentMacro = aOffice.runMacro("macro:///I.Am.Not(There)");
    CPPUNIT_ASSERT(!bNonExistentMacro);
}

void DesktopKitTest::testMissingFontsReportsOnlyAbsentFonts()
{
    // An installed font is present, whether or not the requested name or the used face names a
    // style.
    CPPUNIT_ASSERT(isFontPresent(u"Noto Sans", { u"Noto Sans/Regular"_ustr }));
    CPPUNIT_ASSERT(isFontPresent(u"Noto Sans/Bold", { u"Noto Sans/Bold"_ustr }));
    CPPUNIT_ASSERT(isFontPresent(u"Noto Sans/Regular", { u"Noto Sans"_ustr }));
    CPPUNIT_ASSERT(isFontPresent(u"Noto Sans/Bold", { u"Noto Sans/Regular"_ustr }));

    // A metric-compatible stand-in counts as present, also when a style is named.
    CPPUNIT_ASSERT(isFontPresent(u"Calibri", { u"Carlito/Regular"_ustr }));
    CPPUNIT_ASSERT(isFontPresent(u"Arial/Bold", { u"Liberation Sans/Bold"_ustr }));

    // A list of families, as in a CSS font-family value, is present when any one of them was
    // used, or when any of them is a generic family.
    CPPUNIT_ASSERT(isFontPresent(u"Foo;Noto Sans;Bar", { u"Noto Sans/Regular"_ustr }));
    CPPUNIT_ASSERT(isFontPresent(u"Foo, Arial", { u"Liberation Sans/Regular"_ustr }));
    CPPUNIT_ASSERT(isFontPresent(u"'Helvetica Neue';Helvetica", { u"Helvetica Neue/Roman"_ustr }));
    CPPUNIT_ASSERT(isFontPresent(
        u"apple-system;BlinkMacSystemFont;open sanslight;Helvetica Neue;Helvetica;Arial;sans-serif",
        { u"DejaVu Sans/Book"_ustr }));

    // A font that was replaced by an unrelated one is missing.
    CPPUNIT_ASSERT(!isFontPresent(u"Noto Sans/Bold", { u"DejaVu Sans/Bold"_ustr }));
    CPPUNIT_ASSERT(!isFontPresent(u"Noto Sans Mono", { u"Noto Sans/Regular"_ustr }));
    CPPUNIT_ASSERT(!isFontPresent(u"Calibri", { u"Liberation Sans/Regular"_ustr }));
    CPPUNIT_ASSERT(!isFontPresent(u"Foo;Bar", { u"DejaVu Sans/Book"_ustr }));
    CPPUNIT_ASSERT(!isFontPresent(u"Foo", {}));
}

void DesktopKitTest::testExtractParameter()
{
    OUString aOptions(u"Language=de-DE"_ustr);
    OUString aValue = extractParameter(aOptions, u"Language");
    CPPUNIT_ASSERT_EQUAL(u"de-DE"_ustr, aValue);
    CPPUNIT_ASSERT_EQUAL(OUString(), aOptions);

    aOptions = u"Language=en-US,Something"_ustr;
    aValue = extractParameter(aOptions, u"Language");
    CPPUNIT_ASSERT_EQUAL(u"en-US"_ustr, aValue);
    CPPUNIT_ASSERT_EQUAL(u"Something"_ustr, aOptions);

    aOptions = u"SomethingElse,Language=cs-CZ"_ustr;
    aValue = extractParameter(aOptions, u"Language");
    CPPUNIT_ASSERT_EQUAL(u"cs-CZ"_ustr, aValue);
    CPPUNIT_ASSERT_EQUAL(u"SomethingElse"_ustr, aOptions);

    aOptions = u"Something1,Language=hu-HU,Something2"_ustr;
    aValue = extractParameter(aOptions, u"Language");
    CPPUNIT_ASSERT_EQUAL(u"hu-HU"_ustr, aValue);
    CPPUNIT_ASSERT_EQUAL(u"Something1,Something2"_ustr, aOptions);

    aOptions = u"Something1,Something2=blah,Something3"_ustr;
    aValue = extractParameter(aOptions, u"Language");
    CPPUNIT_ASSERT_EQUAL(OUString(), aValue);
    CPPUNIT_ASSERT_EQUAL(u"Something1,Something2=blah,Something3"_ustr, aOptions);
}

void DesktopKitTest::readFileIntoByteVector(std::u16string_view sFilename, std::vector<unsigned char> & rByteVector)
{
    rByteVector.clear();
    OUString aURL = createFileURL(sFilename);
    SvFileStream aStream(aURL, StreamMode::READ);
    rByteVector.resize(aStream.remainingSize());
    aStream.ReadBytes(rByteVector.data(), aStream.remainingSize());
}

void DesktopKitTest::testGetSignatureState_Signed()
{
    COKitDocumentImpl* pDocument = loadDoc("signed.odt");
    Scheduler::ProcessEventsToIdle();
    pDocument->initializeForRendering("{}");
    int nState = pDocument->getSignatureState();
    if (nState == 1)
    {
        // Already SignatureState::OK, then can't test the effect of trusting new CAs.
        return;
    }

    CPPUNIT_ASSERT_EQUAL(int(4), nState);

    // Adding a certificate needs XCertificateCreator, which currently only the NSS security
    // environment implements
#if USE_CRYPTO_NSS
    std::vector<unsigned char> aCertificate;
    {
        readFileIntoByteVector(u"rootCA.der", aCertificate);
        bool bResult = pDocument->addCertificate(aCertificate);
        CPPUNIT_ASSERT(bResult);
    }

    {
        readFileIntoByteVector(u"intermediateRootCA.der", aCertificate);
        bool bResult = pDocument->addCertificate(aCertificate);
        CPPUNIT_ASSERT(bResult);
    }

    nState = pDocument->getSignatureState();
    CPPUNIT_ASSERT_EQUAL(int(1), nState);
#endif
}

void DesktopKitTest::testGetSignatureState_NonSigned()
{
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    Scheduler::ProcessEventsToIdle();
    pDocument->initializeForRendering("{}");
    int nState = pDocument->getSignatureState();
    CPPUNIT_ASSERT_EQUAL(int(0), nState);
}

#if 0 // broken with system nss on RHEL 7
void DesktopKitTest::testInsertCertificate_DER_ODT()
{
    // Load the document, save it into a temp file and load that file again
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    CPPUNIT_ASSERT(pDocument->saveAs(maTempFile.GetURL().toUtf8().getStr(), "odt", nullptr));
    closeDoc();

    pDocument = loadDocUrl(maTempFile.GetURL(), COKitDocumentType::TEXT);

    Scheduler::ProcessEventsToIdle();
    pDocument->initializeForRendering("{}");
    Scheduler::ProcessEventsToIdle();

    std::vector<unsigned char> aCertificate;
    std::vector<unsigned char> aPrivateKey;

    {
        readFileIntoByteVector(u"rootCA.der", aCertificate);

        bool bResult = pDocument->addCertificate(aCertificate);
        CPPUNIT_ASSERT(bResult);
    }

    {
        readFileIntoByteVector(u"intermediateRootCA.der", aCertificate);

        bool bResult = pDocument->addCertificate(aCertificate);
        CPPUNIT_ASSERT(bResult);
    }

    {
        readFileIntoByteVector(u"certificate.der", aCertificate);
        readFileIntoByteVector(u"certificatePrivateKey.der", aPrivateKey);

        bool bResult = pDocument->insertCertificate(aCertificate, aPrivateKey);
        CPPUNIT_ASSERT(bResult);
    }

    int nState = pDocument->getSignatureState();
    CPPUNIT_ASSERT_EQUAL(int(1), nState);
}


void DesktopKitTest::testInsertCertificate_PEM_ODT()
{
    // Load the document, save it into a temp file and load that file again
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    CPPUNIT_ASSERT(pDocument->saveAs(maTempFile.GetURL().toUtf8().getStr(), "odt", nullptr));
    closeDoc();

    pDocument = loadDocUrl(maTempFile.GetURL(), COKitDocumentType::TEXT);

    Scheduler::ProcessEventsToIdle();
    pDocument->initializeForRendering("{}");
    Scheduler::ProcessEventsToIdle();

    std::vector<unsigned char> aCertificate;
    std::vector<unsigned char> aPrivateKey;

    {
        readFileIntoByteVector(u"test-cert-chain-1.pem", aCertificate);

        bool bResult = pDocument->addCertificate(aCertificate);
        CPPUNIT_ASSERT(bResult);
    }

    {
        readFileIntoByteVector(u"test-cert-chain-2.pem", aCertificate);

        bool bResult = pDocument->addCertificate(aCertificate);
        CPPUNIT_ASSERT(bResult);
    }

    {
        readFileIntoByteVector(u"test-cert-chain-3.pem", aCertificate);

        bool bResult = pDocument->addCertificate(aCertificate);
        CPPUNIT_ASSERT(bResult);
    }

    {
        readFileIntoByteVector(u"test-cert-signing.pem", aCertificate);
        readFileIntoByteVector(u"test-PK-signing.pem", aPrivateKey);

        bool bResult = pDocument->insertCertificate(aCertificate, aPrivateKey);
        CPPUNIT_ASSERT(bResult);
    }

    int nState = pDocument->getSignatureState();
    CPPUNIT_ASSERT_EQUAL(int(1), nState);
}

void DesktopKitTest::testInsertCertificate_PEM_DOCX()
{
    // Load the document, save it into a temp file and load that file again
    COKitDocumentImpl* pDocument = loadDoc("blank_text.docx");
    CPPUNIT_ASSERT(pDocument->saveAs(maTempFile.GetURL().toUtf8().getStr(), "docx", nullptr));
    closeDoc();

    pDocument = loadDocUrl(maTempFile.GetURL(), COKitDocumentType::TEXT);

    Scheduler::ProcessEventsToIdle();
    pDocument->initializeForRendering("{}");
    Scheduler::ProcessEventsToIdle();

    std::vector<unsigned char> aCertificate;
    std::vector<unsigned char> aPrivateKey;

    {
        readFileIntoByteVector(u"test-cert-chain-1.pem", aCertificate);

        bool bResult = pDocument->addCertificate(aCertificate);
        CPPUNIT_ASSERT(bResult);
    }

    {
        readFileIntoByteVector(u"test-cert-chain-2.pem", aCertificate);

        bool bResult = pDocument->addCertificate(aCertificate);
        CPPUNIT_ASSERT(bResult);
    }

    {
        readFileIntoByteVector(u"test-cert-chain-3.pem", aCertificate);

        bool bResult = pDocument->addCertificate(aCertificate);
        CPPUNIT_ASSERT(bResult);
    }

    {
        readFileIntoByteVector(u"test-cert-signing.pem", aCertificate);
        readFileIntoByteVector(u"test-PK-signing.pem", aPrivateKey);

        bool bResult = pDocument->insertCertificate(aCertificate, aPrivateKey);
        CPPUNIT_ASSERT(bResult);
    }

    int nState = pDocument->getSignatureState();
    CPPUNIT_ASSERT_EQUAL(int(5), nState);
}
#endif

#if !MPL_HAVE_SUBSET
void DesktopKitTest::testSignDocument_PEM_PDF()
{
    // Load the document, save it into a temp file and load that file again
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");

    Scheduler::ProcessEventsToIdle();
    pDocument->initializeForRendering("{}");
    Scheduler::ProcessEventsToIdle();

    std::vector<unsigned char> aCertificate;
    std::vector<unsigned char> aPrivateKey;

    {
        readFileIntoByteVector(u"test-cert-chain-1.pem", aCertificate);

        bool bResult = pDocument->addCertificate(aCertificate);
        CPPUNIT_ASSERT(bResult);
    }

    {
        readFileIntoByteVector(u"test-cert-chain-2.pem", aCertificate);

        bool bResult = pDocument->addCertificate(aCertificate);
        CPPUNIT_ASSERT(bResult);
    }

    {
        readFileIntoByteVector(u"test-cert-chain-3.pem", aCertificate);

        bool bResult = pDocument->addCertificate(aCertificate);
        CPPUNIT_ASSERT(bResult);
    }

    CPPUNIT_ASSERT(pDocument->saveAs(maTempFile.GetURL().toUtf8().getStr(), "pdf", nullptr));

    closeDoc();

    Scheduler::ProcessEventsToIdle();

    readFileIntoByteVector(u"test-cert-signing.pem", aCertificate);
    readFileIntoByteVector(u"test-PK-signing.pem", aPrivateKey);

    COKitImpl aOffice;
    bool bResult = aOffice.signDocument(maTempFile.GetURL().toUtf8().getStr(), aCertificate, aPrivateKey);

    CPPUNIT_ASSERT(bResult);
}
#endif

void DesktopKitTest::testTextSelectionHandles()
{
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    pDocument->registerCallback(&DesktopKitTest::callback, this);

    OString aText("hello"_ostr);
    CPPUNIT_ASSERT(pDocument->paste("text/plain;charset=utf-8", std::string_view(aText)));

    // select the inserted text
    pDocument->postUnoCommand(".uno:SelectAll", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    std::string aSelText = pDocument->getTextSelection("text/plain;charset=utf-8");
    CPPUNIT_ASSERT_EQUAL(aText, OString(aSelText));
    CPPUNIT_ASSERT_EQUAL("1418, 1418, 0, 275"_ostr, m_aTextSelectionStart);
    CPPUNIT_ASSERT_EQUAL("1897, 1418, 0, 275, cursor"_ostr, m_aTextSelectionEnd);

    // deselect & check
    m_aTextSelectionStart = ""_ostr;
    m_aTextSelectionEnd = ""_ostr;
    pDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, css::awt::Key::ESCAPE);
    Scheduler::ProcessEventsToIdle();
    aSelText = pDocument->getTextSelection("text/plain;charset=utf-8");
    CPPUNIT_ASSERT_EQUAL(""_ostr, OString(aSelText));
    CPPUNIT_ASSERT_EQUAL(OString(), m_aTextSelectionStart);
    CPPUNIT_ASSERT_EQUAL(OString(), m_aTextSelectionEnd);

    // select again; the positions of the selection handles have to be sent
    // again
    pDocument->postUnoCommand(".uno:SelectAll", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    aSelText = pDocument->getTextSelection("text/plain;charset=utf-8");
    CPPUNIT_ASSERT_EQUAL(aText, OString(aSelText));
    CPPUNIT_ASSERT_EQUAL("1418, 1418, 0, 275"_ostr, m_aTextSelectionStart);
    CPPUNIT_ASSERT_EQUAL("1897, 1418, 0, 275, cursor"_ostr, m_aTextSelectionEnd);
}

void DesktopKitTest::testDialogPaste()
{
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    pDocument->postUnoCommand(".uno:HyperlinkDialog", nullptr, false);
    Scheduler::ProcessEventsToIdle();

    SfxViewShell* pViewShell = SfxViewShell::Current();
    pViewShell->GetViewFrame().GetBindings().Update();

    VclPtr<vcl::Window> pWindow(Application::GetActiveTopWindow());
    CPPUNIT_ASSERT(pWindow);

    pDocument->postWindow(pWindow->GetKitWindowId(), COKitWindowAction::PASTE,
            "{ \"MimeType\" : { \"type\" : \"string\", \"value\" : \"text/plain;charset=utf-8\" }, \"Data\" : { \"type\" : \"[]byte\", \"value\" : \"www.softwarelibre.org.bo\" } }");
    Scheduler::ProcessEventsToIdle();

    Control* pCtrlFocused = GetFocusControl(pWindow.get());
    CPPUNIT_ASSERT(pCtrlFocused);
    CPPUNIT_ASSERT_EQUAL(WindowType::COMBOBOX, pCtrlFocused->GetType());
    CPPUNIT_ASSERT_EQUAL(u"www.softwarelibre.org.bo"_ustr, pCtrlFocused->GetText());

    static_cast<SystemWindow*>(pWindow.get())->Close();
    Scheduler::ProcessEventsToIdle();
}

void DesktopKitTest::testComplexSelection()
{
    // Start with a blank text file and add contents.
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    static constexpr OString aText("hello world"_ostr);

    // Certainly not complex.
    CPPUNIT_ASSERT_EQUAL(static_cast<int>(COKitSelectionType::NONE),
                         static_cast<int>(pDocument->getSelectionType()));
    CPPUNIT_ASSERT_EQUAL(static_cast<int>(COKitSelectionType::NONE),
                         static_cast<int>(pDocument->getSelectionTypeAndText("").eType));

    // Paste text.
    CPPUNIT_ASSERT(pDocument->paste("text/plain;charset=utf-8", std::string_view(aText)));

    // No selection.
    CPPUNIT_ASSERT_EQUAL(static_cast<int>(COKitSelectionType::NONE),
                         static_cast<int>(pDocument->getSelectionType()));
    CPPUNIT_ASSERT_EQUAL(static_cast<int>(COKitSelectionType::NONE),
                         static_cast<int>(pDocument->getSelectionTypeAndText("").eType));

    // Paste an image.
    OUString aFileURL = createFileURL(u"paste.jpg");
    SvFileStream aImageStream(aFileURL, StreamMode::READ);
    std::vector<char> aImageContents(aImageStream.remainingSize());
    aImageStream.ReadBytes(aImageContents.data(), aImageContents.size());
    CPPUNIT_ASSERT(pDocument->paste("image/jpeg", aImageContents));

    // Now select-all.
    pDocument->postUnoCommand(".uno:SelectAll", nullptr, false);
    Scheduler::ProcessEventsToIdle();

    // Export as plain text, we should get only the text part "hello".
    std::string aSelText = pDocument->getTextSelection("text/plain;charset=utf-8");
    CPPUNIT_ASSERT_EQUAL(aText, OString(aSelText));

    // Export as rtf, we should also get the image.
    aSelText = pDocument->getTextSelection("text/rtf");
    CPPUNIT_ASSERT(aSelText.find(aText.getStr()) != std::string::npos); // Must have the text.
    CPPUNIT_ASSERT(aSelText.find("pict{") != std::string::npos); // Must have the image as well.

    // Export as html, we should also get the image.
    aSelText = pDocument->getTextSelection("text/html");
    CPPUNIT_ASSERT(aSelText.find(aText.getStr()) != std::string::npos); // Must have the text.
    CPPUNIT_ASSERT(aSelText.find("<img") != std::string::npos); // Must have the image as well.

    // We expect this to be complex.
    CPPUNIT_ASSERT_EQUAL(static_cast<int>(COKitSelectionType::COMPLEX),
                         static_cast<int>(pDocument->getSelectionType()));
    CPPUNIT_ASSERT_EQUAL(static_cast<int>(COKitSelectionType::COMPLEX),
                         static_cast<int>(pDocument->getSelectionTypeAndText("").eType));
}

void DesktopKitTest::testCalcSaveAs()
{
    COKitDocumentImpl* pDocument = loadDoc("sheets.ods");
    CPPUNIT_ASSERT(pDocument);

    // Enter some text, but don't commit.
    pDocument->postKeyEvent(COKitKeyEventType::DOWN, 'X', 0);
    pDocument->postKeyEvent(COKitKeyEventType::UP, 'X', 0);
    Scheduler::ProcessEventsToIdle();

    // Save as a new file.
    pDocument->saveAs(maTempFile.GetURL().toUtf8().getStr(), "ods", nullptr);
    closeDoc();

    // Load the new document and verify that the in-flight changes are saved.
    pDocument = loadDocUrl(maTempFile.GetURL(), COKitDocumentType::SPREADSHEET);
    CPPUNIT_ASSERT(pDocument);

    ViewCallback aView(pDocument);
    pDocument->initializeForRendering("{}");
    pDocument->registerCallback(&ViewCallback::callback, &aView);

    pDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_RIGHT);
    pDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_RIGHT);
    pDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_LEFT);
    pDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_LEFT);
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT_EQUAL("X"_ostr, aView.m_aCellFormula);
}

void DesktopKitTest::testSpellcheckerMultiView()
{
    static constexpr OUString aLangISO(u"en-US"_ustr);
    SvtSysLocaleOptions aSysLocaleOptions;
    aSysLocaleOptions.SetLocaleConfigString(aLangISO);
    aSysLocaleOptions.SetUILocaleConfigString(aLangISO);
    comphelper::COKit::setLanguageTag(LanguageTag(aLangISO, true));

    auto aSavedSettings = Application::GetSettings();
    comphelper::ScopeGuard g([&]() { Application::SetSettings(aSavedSettings); });
    AllSettings aSettings(aSavedSettings);
    aSettings.SetLanguageTag(aLangISO, true);
    Application::SetSettings(aSettings);

    COKitDocumentImpl* pDocument = loadDoc("sheet_with_image.ods", COKitDocumentType::SPREADSHEET);
    pDocument->setViewLanguage(0, "en-US"); // For spellchecking.
    pDocument->initializeForRendering(nullptr);
    pDocument->registerCallback(&DesktopKitTest::callback, this);

    pDocument->postKeyEvent(COKitKeyEventType::DOWN, 'a', 0);
    pDocument->postKeyEvent(COKitKeyEventType::DOWN, 'a', 0);
    pDocument->postKeyEvent(COKitKeyEventType::DOWN, 'a', 0);
    pDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, css::awt::Key::ESCAPE);

    // Start spellchecking.
    pDocument->postUnoCommand(".uno:SpellDialog", nullptr, false);

    // Uncommenting this will result in a deadlock.
    // Because the language configuration above is not effective, and no
    // language is actually set, the spell-dialog finds no misspelled
    // words, and displays a message box, which must be dismissed to
    // continue.
    // Need to fix the language configuration issue to enable this.
    // Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT_EQUAL(1, pDocument->getViewsCount());

    // Now create another view.
    const int nViewId = pDocument->createView();
    CPPUNIT_ASSERT_EQUAL(2, pDocument->getViewsCount());

    // And destroy it.
    pDocument->destroyView(nViewId);

    // We should survive the destroyed view.
    CPPUNIT_ASSERT_EQUAL(1, pDocument->getViewsCount());
}

void DesktopKitTest::testMultiDocuments()
{
    for (int i = 0; i < 3; i++)
    {
        // Load a document.
        std::unique_ptr<COKitDocumentImpl> document1 = loadDocImpl("blank_text.odt");
        COKitDocumentImpl* pDocument1 = document1.get();
        CPPUNIT_ASSERT_EQUAL(1, pDocument1->getViewsCount());
        const int nDocId1 = pDocument1->mnDocumentId;

        const int nDoc1View0 = pDocument1->getView();
        CPPUNIT_ASSERT_EQUAL(nDocId1, KitHelper::getDocumentIdOfView(nDoc1View0));
        const int nDoc1View1 = pDocument1->createView();
        CPPUNIT_ASSERT_EQUAL(nDoc1View1, pDocument1->getView());
        CPPUNIT_ASSERT_EQUAL(nDocId1, KitHelper::getDocumentIdOfView(nDoc1View1));
        CPPUNIT_ASSERT_EQUAL(2, pDocument1->getViewsCount());

        // Validate the views of document 1.
        std::vector<int> aViewIdsDoc1 = pDocument1->getViewIds();
        CPPUNIT_ASSERT_EQUAL(size_t(2), aViewIdsDoc1.size());
        // The expectation is that the most recently used shell is at the start
        CPPUNIT_ASSERT_EQUAL(nDoc1View1, aViewIdsDoc1[0]);
        CPPUNIT_ASSERT_EQUAL(nDoc1View0, aViewIdsDoc1[1]);

        CPPUNIT_ASSERT_EQUAL(nDoc1View1, pDocument1->getView());
        CPPUNIT_ASSERT_EQUAL(nDocId1, KitHelper::getDocumentIdOfView(nDoc1View1));
        pDocument1->setView(nDoc1View0);
        CPPUNIT_ASSERT_EQUAL(nDoc1View0, pDocument1->getView());
        CPPUNIT_ASSERT_EQUAL(nDocId1, KitHelper::getDocumentIdOfView(nDoc1View0));
        pDocument1->setView(nDoc1View1);
        CPPUNIT_ASSERT_EQUAL(nDoc1View1, pDocument1->getView());
        CPPUNIT_ASSERT_EQUAL(nDocId1, KitHelper::getDocumentIdOfView(nDoc1View1));
        CPPUNIT_ASSERT_EQUAL(2, pDocument1->getViewsCount());

        // Load another document.
        std::unique_ptr<COKitDocumentImpl> document2 = loadDocImpl("blank_presentation.odp");
        COKitDocumentImpl* pDocument2 = document2.get();
        CPPUNIT_ASSERT_EQUAL(1, pDocument2->getViewsCount());
        const int nDocId2 = pDocument2->mnDocumentId;

        const int nDoc2View0 = pDocument2->getView();
        CPPUNIT_ASSERT_EQUAL(nDocId2, KitHelper::getDocumentIdOfView(nDoc2View0));
        const int nDoc2View1 = pDocument2->createView();
        CPPUNIT_ASSERT_EQUAL(nDoc2View1, pDocument2->getView());
        CPPUNIT_ASSERT_EQUAL(nDocId2, KitHelper::getDocumentIdOfView(nDoc2View1));
        CPPUNIT_ASSERT_EQUAL(2, pDocument2->getViewsCount());

        // Validate the views of document 2.
        std::vector<int> aViewIdsDoc2 = pDocument2->getViewIds();
        CPPUNIT_ASSERT_EQUAL(size_t(2), aViewIdsDoc2.size());
        // The expectation is that the most recently used shell is at the start
        CPPUNIT_ASSERT_EQUAL(nDoc2View1, aViewIdsDoc2[0]);
        CPPUNIT_ASSERT_EQUAL(nDoc2View0, aViewIdsDoc2[1]);

        CPPUNIT_ASSERT_EQUAL(nDoc2View1, pDocument2->getView());
        CPPUNIT_ASSERT_EQUAL(nDocId2, KitHelper::getDocumentIdOfView(nDoc2View1));
        pDocument2->setView(nDoc2View0);
        CPPUNIT_ASSERT_EQUAL(nDoc2View0, pDocument2->getView());
        CPPUNIT_ASSERT_EQUAL(nDocId2, KitHelper::getDocumentIdOfView(nDoc2View0));
        pDocument2->setView(nDoc2View1);
        CPPUNIT_ASSERT_EQUAL(nDoc2View1, pDocument2->getView());
        CPPUNIT_ASSERT_EQUAL(nDocId2, KitHelper::getDocumentIdOfView(nDoc2View1));
        CPPUNIT_ASSERT_EQUAL(2, pDocument2->getViewsCount());

        // The views of document1 should be unchanged.
        aViewIdsDoc1 = pDocument1->getViewIds();
        CPPUNIT_ASSERT_EQUAL(size_t(2), aViewIdsDoc1.size());
        // The expectation is that the most recently used shell is at the start
        CPPUNIT_ASSERT_EQUAL(nDoc1View1, aViewIdsDoc1[0]);
        CPPUNIT_ASSERT_EQUAL(nDoc1View0, aViewIdsDoc1[1]);
        // Switch views in the first doc.
        CPPUNIT_ASSERT_EQUAL(nDocId1, KitHelper::getDocumentIdOfView(nDoc1View0));
        pDocument1->setView(nDoc1View0);
        CPPUNIT_ASSERT_EQUAL(nDoc1View0, pDocument1->getView());
        CPPUNIT_ASSERT_EQUAL(nDocId1, KitHelper::getDocumentIdOfView(nDoc1View1));
        pDocument1->destroyView(nDoc1View1);
        CPPUNIT_ASSERT_EQUAL(1, pDocument1->getViewsCount());

        // The views of document2 should be unchanged.
        aViewIdsDoc2 = pDocument2->getViewIds();
        CPPUNIT_ASSERT_EQUAL(size_t(2), aViewIdsDoc2.size());
        // The expectation is that the most recently used shell is at the start
        CPPUNIT_ASSERT_EQUAL(nDoc2View1, aViewIdsDoc2[0]);
        CPPUNIT_ASSERT_EQUAL(nDoc2View0, aViewIdsDoc2[1]);
        // Switch views in the second doc.
        CPPUNIT_ASSERT_EQUAL(nDocId2, KitHelper::getDocumentIdOfView(nDoc2View0));
        pDocument2->setView(nDoc2View0);
        CPPUNIT_ASSERT_EQUAL(nDoc2View0, pDocument2->getView());
        CPPUNIT_ASSERT_EQUAL(nDocId2, KitHelper::getDocumentIdOfView(nDoc2View1));
        pDocument2->destroyView(nDoc2View1);
        CPPUNIT_ASSERT_EQUAL(1, pDocument2->getViewsCount());

        closeDoc(document2);

        closeDoc(document1);
    }
}

void DesktopKitTest::testControlState()
{
    COKitDocumentImpl* pDocument = loadDoc("search.ods");
    pDocument->postUnoCommand(".uno:StarShapes", nullptr, false);
    TestKitCallbackWrapper::InitializeSidebar();
    Scheduler::ProcessEventsToIdle();

    boost::property_tree::ptree aState;
    SfxViewShell* pViewShell = SfxViewShell::Current();
    pViewShell->GetViewFrame().GetBindings().Update();
    pViewShell->GetViewFrame().GetBindings().QueryControlState(SID_ATTR_TRANSFORM_WIDTH, aState);
    CPPUNIT_ASSERT(!aState.empty());
}

void DesktopKitTest::testMetricField()
{
    COKitDocumentImpl* pDocument = loadDoc("search.ods");
    pDocument->postUnoCommand(".uno:StarShapes", nullptr, false);
    SfxChildWindow* pSideBar = TestKitCallbackWrapper::InitializeSidebar();
    Scheduler::ProcessEventsToIdle();

    vcl::Window* pWin = pSideBar->GetWindow();
    CPPUNIT_ASSERT(pWin);

    WindowUIObject aWinUI(pWin);
    std::unique_ptr<UIObject> pUIWin(aWinUI.get_child(u"selectwidth"_ustr));
    CPPUNIT_ASSERT(pUIWin);

    StringMap aMap;
    aMap[u"VALUE"_ustr] = u"75.06"_ustr;
    pUIWin->execute(u"VALUE"_ustr, aMap);

    StringMap aRet = pUIWin->get_state();
    CPPUNIT_ASSERT_EQUAL(aMap[u"VALUE"_ustr], aRet[u"Value"_ustr]);
}

void DesktopKitTest::testJumpCursor()
{
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    pDocument->initializeForRendering("{}");

    pDocument->postKeyEvent(COKitKeyEventType::DOWN, 'B', 0);
    pDocument->postKeyEvent(COKitKeyEventType::DOWN, 'o', 0);
    pDocument->postKeyEvent(COKitKeyEventType::DOWN, 'l', 0);
    pDocument->postKeyEvent(COKitKeyEventType::DOWN, 'i', 0);
    pDocument->postKeyEvent(COKitKeyEventType::DOWN, 'v', 0);
    pDocument->postKeyEvent(COKitKeyEventType::DOWN, 'i', 0);
    pDocument->postKeyEvent(COKitKeyEventType::DOWN, 'a', 0);
    pDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, css::awt::Key::ESCAPE);
    Scheduler::ProcessEventsToIdle();

    // There is a cursor jump to (0, 0) due to
    // mpOutlinerView->SetOutputArea( PixelToLogic( tools::Rectangle(0,0,1,1) ) );
    // when creating a comment
    ViewCallback aView1(pDocument);

    pDocument->postUnoCommand(".uno:InsertAnnotation", nullptr, true);
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT(!aView1.m_bZeroCursor);
}

void DesktopKitTest::testRenderSearchResult_WriterNode()
{
    constexpr const bool bDumpBitmap = false;

    COKitDocumentImpl* pDocument = loadDoc("SearchIndexResultTest.odt");
    pDocument->initializeForRendering("{}");

    Scheduler::ProcessEventsToIdle();

    OString aPayload =
    "<indexing>"
        "<paragraph node_type=\"writer\" index=\"19\">ABC</paragraph>"
    "</indexing>"_ostr;

    const COKitBitmap aResult = pDocument->renderSearchResult(aPayload.getStr());

    CPPUNIT_ASSERT(!aResult.aPixels.empty());

    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT_EQUAL(642, aResult.nWidth);
    CPPUNIT_ASSERT_EQUAL(561, aResult.nHeight);
    CPPUNIT_ASSERT_EQUAL(size_t(1440648), aResult.aPixels.size());

    const sal_uInt8* pD = reinterpret_cast<const sal_uInt8*>(aResult.aPixels.data());
    Bitmap aBitmap = vcl::bitmap::CreateFromData(pD, aResult.nWidth, aResult.nHeight,
                                                 aResult.nWidth * 4, /*nBitsPerPixel*/32, true, true);

    if (bDumpBitmap)
    {
        SvFileStream aStream(u"~/SearchResultBitmap.png"_ustr, StreamMode::WRITE | StreamMode::TRUNC);
        vcl::PngImageWriter aPNGWriter(aStream);
        aPNGWriter.write(aBitmap);
    }
    CPPUNIT_ASSERT_EQUAL(tools::Long(642), aBitmap.GetSizePixel().Width());
    CPPUNIT_ASSERT_EQUAL(tools::Long(561), aBitmap.GetSizePixel().Height());
}

void DesktopKitTest::testRenderSearchResult_CommonNode()
{
    constexpr const bool bDumpBitmap = false;

    COKitDocumentImpl* pDocument = loadDoc("SearchIndexResultShapeTest.odt");
    pDocument->initializeForRendering("{}");

    Scheduler::ProcessEventsToIdle();

    OString aPayload =
    "<indexing>"
        "<paragraph node_type=\"common\" index=\"0\" object_name=\"Shape 1\" />"
    "</indexing>"_ostr;

    const COKitBitmap aResult = pDocument->renderSearchResult(aPayload.getStr());

    CPPUNIT_ASSERT(!aResult.aPixels.empty());

    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT_EQUAL(192, aResult.nWidth);
    CPPUNIT_ASSERT_EQUAL(96, aResult.nHeight);
    CPPUNIT_ASSERT_EQUAL(size_t(73728), aResult.aPixels.size());

    const sal_uInt8* pD = reinterpret_cast<const sal_uInt8*>(aResult.aPixels.data());
    Bitmap aBitmap = vcl::bitmap::CreateFromData(pD, aResult.nWidth, aResult.nHeight,
                                                 aResult.nWidth * 4, /*nBitsPerPixel*/32, true, true);

    if (bDumpBitmap)
    {
        SvFileStream aStream(u"~/SearchResultBitmap.png"_ustr, StreamMode::WRITE | StreamMode::TRUNC);
        vcl::PngImageWriter aPNGWriter(aStream);
        aPNGWriter.write(aBitmap);
    }
    CPPUNIT_ASSERT_EQUAL(tools::Long(192), aBitmap.GetSizePixel().Width());
    CPPUNIT_ASSERT_EQUAL(tools::Long(96), aBitmap.GetSizePixel().Height());
}

static void lcl_repeatKeyStroke(COKitDocumentImpl *pDocument, int nCharCode, int nKeyCode, size_t nCount)
{
    for (size_t nCtr = 0; nCtr < nCount; ++nCtr)
    {
        pDocument->postKeyEvent(COKitKeyEventType::DOWN, nCharCode, nKeyCode);
        pDocument->postKeyEvent(COKitKeyEventType::UP, nCharCode, nKeyCode);
    }
}

void DesktopKitTest::testNoDuplicateTableSelection()
{
    COKitDocumentImpl* pDocument = loadDoc("table-selection.odt");

    // Create view 1.
    pDocument->initializeForRendering("{}");
    ViewCallback aView1(pDocument);

    lcl_repeatKeyStroke(pDocument, 0, KEY_DOWN, 1);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(1, aView1.m_nTableSelectionCount);
    CPPUNIT_ASSERT(aView1.m_bEmptyTableSelection);

    aView1.m_nTableSelectionCount = 0;
    // Go to Table1.
    lcl_repeatKeyStroke(pDocument, 0, KEY_DOWN, 1);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(1, aView1.m_nTableSelectionCount);
    CPPUNIT_ASSERT(!aView1.m_bEmptyTableSelection);

    aView1.m_nTableSelectionCount = 0;
    // Move to the last row in Table1.
    lcl_repeatKeyStroke(pDocument, 0, KEY_DOWN, 2);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(0, aView1.m_nTableSelectionCount);

    // Go outside Table1.
    lcl_repeatKeyStroke(pDocument, 0, KEY_DOWN, 1);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(1, aView1.m_nTableSelectionCount);
    CPPUNIT_ASSERT(aView1.m_bEmptyTableSelection);
}

void DesktopKitTest::testMultiViewTableSelection()
{
    COKitDocumentImpl* pDocument = loadDoc("table-selection.odt");

    // Create view 1.
    pDocument->initializeForRendering("{}");
    ViewCallback aView1(pDocument);
    int nView1 = pDocument->getView();

    // Create view 2.
    pDocument->createView();
    pDocument->initializeForRendering("{}");
    ViewCallback aView2(pDocument);
    int nView2 = pDocument->getView();

    // switch to view 1.
    pDocument->setView(nView1);
    lcl_repeatKeyStroke(pDocument, 0, KEY_DOWN, 1);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(1, aView1.m_nTableSelectionCount);
    CPPUNIT_ASSERT_EQUAL(1, aView2.m_nTableSelectionCount);
    CPPUNIT_ASSERT(aView1.m_bEmptyTableSelection);
    CPPUNIT_ASSERT(aView2.m_bEmptyTableSelection);

    aView1.m_nTableSelectionCount = 0;
    aView2.m_nTableSelectionCount = 0;

    pDocument->setView(nView1);
    // Go to Table1.
    lcl_repeatKeyStroke(pDocument, 0, KEY_DOWN, 1);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(1, aView1.m_nTableSelectionCount);
    CPPUNIT_ASSERT_EQUAL(0, aView2.m_nTableSelectionCount);

    aView1.m_nTableSelectionCount = 0;
    // Switch to view 2
    pDocument->setView(nView2);
    // Go to Table2 in view 2.
    lcl_repeatKeyStroke(pDocument, 0, KEY_DOWN, 7);
    Scheduler::ProcessEventsToIdle();
    // View1 should not get any table selection messages.
    CPPUNIT_ASSERT_EQUAL(0, aView1.m_nTableSelectionCount);
    // View2 will first get table selection of Table1, then empty selection, and finally on 7th down arrow keypress,
    // it will get table-selection of Table2. So in total it should get 3 table selections.
    CPPUNIT_ASSERT_EQUAL(3, aView2.m_nTableSelectionCount);
    CPPUNIT_ASSERT(!aView2.m_bEmptyTableSelection);

    aView1.m_nTableSelectionCount = 0;
    aView2.m_nTableSelectionCount = 0;

    // Switch to view 1
    pDocument->setView(nView1);
    // Go out of Table1 and re-enter..
    lcl_repeatKeyStroke(pDocument, 0, KEY_UP, 1);
    lcl_repeatKeyStroke(pDocument, 0, KEY_DOWN, 1);
    Scheduler::ProcessEventsToIdle();
    // View1 should get one empty table selection, then get Table1 selection.
    CPPUNIT_ASSERT_EQUAL(2, aView1.m_nTableSelectionCount);
    // View2 should not get any table selection.
    CPPUNIT_ASSERT_EQUAL(0, aView2.m_nTableSelectionCount);
    CPPUNIT_ASSERT(!aView1.m_bEmptyTableSelection);
}

void DesktopKitTest::testColorPaletteCallback()
{
    COKitDocumentImpl* pDocument = loadDoc("ThemeDocument.docx");

    // Create view 1.
    pDocument->initializeForRendering("{}");
    ViewCallback aView1(pDocument);
    Scheduler::ProcessEventsToIdle();
    {
        CPPUNIT_ASSERT_EQUAL(1, aView1.m_nColorPaletteCallbackCount);
        boost::property_tree::ptree aValues = aView1.m_aColorPaletteCallbackResult.get_child("ThemeColors");
        CPPUNIT_ASSERT(!aValues.empty());
        CPPUNIT_ASSERT_EQUAL(size_t(6), aValues.size());
    }
    {
        // The palettes installed in share/palette, not only the theme and document colors.
        // Without the fix in place, this test would have failed with:
        // - No such node (Palettes)
        boost::property_tree::ptree aPalettes
            = aView1.m_aColorPaletteCallbackResult.get_child("Palettes");
        bool bHasHtml = false;
        for (const auto& rPalette : aPalettes)
        {
            const std::string aId = rPalette.second.get<std::string>("id");
            // Chart series colors and the LibreOffice palette are not offered in the color
            // picker.
            CPPUNIT_ASSERT(aId != "chart-palettes");
            CPPUNIT_ASSERT(aId != "libreoffice");
            if (aId != "html")
                continue;
            bHasHtml = true;
            CPPUNIT_ASSERT(!rPalette.second.get<std::string>("name").empty());
            // The first row of html.soc, 12 columns wide, starting with "White".
            const boost::property_tree::ptree& rFirstRow
                = rPalette.second.get_child("colors").begin()->second;
            CPPUNIT_ASSERT_EQUAL(size_t(12), rFirstRow.size());
            CPPUNIT_ASSERT_EQUAL(std::string("ffffff"),
                                 rFirstRow.begin()->second.get<std::string>("Value"));
        }
        CPPUNIT_ASSERT(bHasHtml);
        // The names of the Standard colors, for the tooltips.
        CPPUNIT_ASSERT(!aView1.m_aColorPaletteCallbackResult.get_child("ColorNames").empty());
    }

    // Create view 2.
    pDocument->createView();
    pDocument->initializeForRendering("{}");
    ViewCallback aView2(pDocument);
    Scheduler::ProcessEventsToIdle();
    {
        CPPUNIT_ASSERT_EQUAL(1, aView2.m_nColorPaletteCallbackCount);
        CPPUNIT_ASSERT(aView2.m_aColorPaletteCallbackResult.get_child_optional("Palettes"));
        // The first view gets the theme colors again, but not the installed palettes, which
        // it has already.
        CPPUNIT_ASSERT_EQUAL(2, aView1.m_nColorPaletteCallbackCount);
        CPPUNIT_ASSERT(!aView1.m_aColorPaletteCallbackResult.get_child_optional("Palettes"));
        boost::property_tree::ptree aValues = aView1.m_aColorPaletteCallbackResult.get_child("ThemeColors");
        CPPUNIT_ASSERT(!aValues.empty());
        CPPUNIT_ASSERT_EQUAL(size_t(6), aValues.size());
    }
}

void DesktopKitTest::testColorPaletteCallbackTwoViewsJoin()
{
    COKitDocumentImpl* pDocument = loadDoc("ThemeDocument.docx");

    // View 2 joins before the callbacks of view 1 are flushed.
    pDocument->initializeForRendering("{}");
    ViewCallback aView1(pDocument);
    pDocument->createView();
    pDocument->initializeForRendering("{}");
    ViewCallback aView2(pDocument);
    Scheduler::ProcessEventsToIdle();

    // The message for the join of view 2 reaches view 1 while the message of view 1 with the
    // installed palettes is still queued. View 1 gets both, not only the newer one.
    CPPUNIT_ASSERT(aView1.m_bColorPalettesWithPalettes);
    CPPUNIT_ASSERT_EQUAL(2, aView1.m_nColorPaletteCallbackCount);
    CPPUNIT_ASSERT(aView2.m_bColorPalettesWithPalettes);
}

void DesktopKitTest::testTableContextOnLoad()
{
    // A document whose first element is a table, so the cursor lands inside it on load,
    // the same way it would land in a table the user just clicked into.
    COKitDocumentImpl* pDocument = loadDoc("writer-starts-with-table.odt");

    // initializeForRendering positions that starting cursor before the callback below is
    // registered, the same order production code uses.
    pDocument->initializeForRendering("{}");
    ViewCallback aView1(pDocument);
    Scheduler::ProcessEventsToIdle();

    // The view must already know it is inside a table, without the user having to click
    // out and back in first.
    // Without the fix in place, this test would have failed with:
    // - Expected: true
    // - Actual  : false
    // i.e. no context ever reached this view.
    CPPUNIT_ASSERT(aView1.m_aLastContext.indexOf("Table"_ostr) != -1);
}

namespace
{
void firstTileReachedClient(COKitDocumentImpl* pDocument, int nViewId)
{
    pDocument->viewGotFirstTile(nViewId);
    Scheduler::ProcessEventsToIdle();
}
}

void DesktopKitTest::testGetInsertableFileWildcards()
{
    // The union of the engine's picture and media tables, lowercase, each wildcard once.
    COKitImpl aOffice;
    const std::string aList = aOffice.getInsertableFileWildcards();

    std::set<std::string> aWildcards;
    std::size_t nStart = 0;
    while (nStart <= aList.size())
    {
        std::size_t nEnd = aList.find(';', nStart);
        if (nEnd == std::string::npos)
            nEnd = aList.size();
        const std::string aWildcard = aList.substr(nStart, nEnd - nStart);
        CPPUNIT_ASSERT_MESSAGE(aWildcard, aWildcards.insert(aWildcard).second);
        nStart = nEnd + 1;
    }

    CPPUNIT_ASSERT(aWildcards.count("*.png"));
    CPPUNIT_ASSERT(aWildcards.count("*.emf"));
    CPPUNIT_ASSERT(aWildcards.count("*.mov"));
    CPPUNIT_ASSERT(aWildcards.count("*.mp4"));
    CPPUNIT_ASSERT(!aWildcards.count("*.MOV"));
    CPPUNIT_ASSERT(!aWildcards.count(""));
}

void DesktopKitTest::testInsertFiles()
{
    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    uno::Reference<drawing::XDrawPageSupplier> xDrawPageSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xDrawPage = xDrawPageSupplier->getDrawPage();

    const std::string aPicture(createFileURL(u"paste.jpg").toUtf8());
    const std::string aMedia(
        m_directories.getURLFromSrc(u"sd/qa/unit/data/video-320x240.webm").toUtf8());
    const std::string aDocument(createFileURL(u"blank_text.odt").toUtf8());

    // A document in the list: nothing goes in.
    CPPUNIT_ASSERT_EQUAL(static_cast<std::size_t>(0),
                         pDocument->insertFiles({ aPicture, aMedia, aDocument }));
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(0), xDrawPage->getCount());

    // A picture and a media file: both go in.
    CPPUNIT_ASSERT_EQUAL(static_cast<std::size_t>(2), pDocument->insertFiles({ aPicture, aMedia }));
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(2), xDrawPage->getCount());
}

void DesktopKitTest::testNotebookbarAfterViewClosedEarly()
{
    // The notebookbar is built for a desktop view. The form factor is read when a view is
    // created, and the later tests make their views without one.
    KitHelper::setDeviceFormFactor(u"desktop");
    comphelper::ScopeGuard aFormFactorGuard([] { KitHelper::setDeviceFormFactor(u""); });

    COKitDocumentImpl* pDocument = loadDoc("blank_text.odt");
    pDocument->initializeForRendering("{}");
    const int nFirstView = pDocument->getView();
    ViewCallback aView1(pDocument);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL_MESSAGE("nothing is built before the view shows anything", 0,
                                 aView1.m_nNotebookbarMessages);

    firstTileReachedClient(pDocument, nFirstView);
    CPPUNIT_ASSERT_MESSAGE("the first view gets its notebookbar after its first tile",
                           aView1.m_nNotebookbarMessages > 0);
    CPPUNIT_ASSERT(aView1.m_bNotebookbarHasOwnFontNameBox);

    // A view that goes away before it is set up any further, as when a tab is closed while
    // the document is still loading.
    const int nShortLivedView = pDocument->createViewWithOptions("DeviceFormFactor=desktop");
    pDocument->initializeForRendering("{}");
    Scheduler::ProcessEventsToIdle();
    pDocument->destroyView(nShortLivedView);

    // The next view gets its notebookbar once its client shows something too. Its first tile
    // reaches that client while the first view is the current one, as when the first user is
    // the one typing, and the notebookbar is still the later view's own.
    const int nThirdView = pDocument->createViewWithOptions("DeviceFormFactor=desktop");
    pDocument->initializeForRendering("{}");
    ViewCallback aView3(pDocument);
    pDocument->setView(nFirstView);
    CPPUNIT_ASSERT_EQUAL(nFirstView, pDocument->getView());
    firstTileReachedClient(pDocument, nThirdView);
    CPPUNIT_ASSERT_MESSAGE("a later view gets its notebookbar", aView3.m_nNotebookbarMessages > 0);
    CPPUNIT_ASSERT_MESSAGE("the later view's notebookbar has its own item windows",
                           aView3.m_bNotebookbarHasOwnFontNameBox);
}

namespace
{
// The mapping of an object in the form setObjectTransform takes, in twips, moved along the page by
// fDeltaX and with its width multiplied by fTimesWider.
OString mappingOf(const SdrObject& rObject, double fDeltaX, double fTimesWider)
{
    basegfx::B2DHomMatrix aMapping;
    basegfx::B2DPolyPolygon aOutline;
    rObject.TRGetBaseGeometry(aMapping, aOutline);
    const double fToTwips(o3tl::convert(1.0, o3tl::Length::mm100, o3tl::Length::twip));
    return OString::number(rObject.GetUniqueID()) + ","
           + OString::number(aMapping.get(0, 0) * fTimesWider * fToTwips) + ","
           + OString::number(aMapping.get(1, 0) * fTimesWider * fToTwips) + ","
           + OString::number(aMapping.get(0, 1) * fToTwips) + ","
           + OString::number(aMapping.get(1, 1) * fToTwips) + ","
           + OString::number(aMapping.get(0, 2) * fToTwips + fDeltaX) + ","
           + OString::number(aMapping.get(1, 2) * fToTwips);
}

// The first object of the page the current view shows.
SdrObject* firstObjectOfThePage(SdrPageView*& rpPageView)
{
    SfxViewShell* pViewShell = SfxViewShell::Current();
    CPPUNIT_ASSERT(pViewShell);
    SdrView* pView = pViewShell->GetDrawView();
    CPPUNIT_ASSERT(pView);
    rpPageView = pView->GetSdrPageView();
    CPPUNIT_ASSERT(rpPageView);
    SdrObject* pObject = rpPageView->GetPage()->GetObj(0);
    CPPUNIT_ASSERT(pObject);
    return pObject;
}
}

void DesktopKitTest::testObjectCommandsLeaveAReadOnlyViewAlone()
{
    COKitDocumentImpl* pDocument = loadDoc("2slides.odp");
    pDocument->initializeForRendering("{}");
    SdrPageView* pPageView = nullptr;
    SdrObject* pObject = firstObjectOfThePage(pPageView);
    const tools::Rectangle aWas(pObject->GetSnapRect());
    const OString aMoved(mappingOf(*pObject, 1000.0, 1.0));

    // A view that cannot edit leaves the object where it is.
    KitHelper::setViewReadOnly(pDocument->getView(), true);
    pDocument->setObjectTransform(aMoved.getStr(), "move");
    CPPUNIT_ASSERT_EQUAL(aWas, pObject->GetSnapRect());

    // The same mapping moves the object once the view edits again.
    KitHelper::setViewReadOnly(pDocument->getView(), false);
    pDocument->setObjectTransform(aMoved.getStr(), "move");
    CPPUNIT_ASSERT(pObject->GetSnapRect().Left() > aWas.Left());
}

void DesktopKitTest::testShapePointMovesTheCopyWhileADragRuns()
{
    // while a drag of the client runs on copies, a point of a custom shape moves on the copy and
    // the shape stays as it is; once the drag ended, the point moves the shape
    COKitDocumentImpl* pDocument = loadDoc("blank_presentation.odp");
    pDocument->initializeForRendering("{}");
    Scheduler::ProcessEventsToIdle();
    pDocument->postUnoCommand(".uno:BasicShapes.round-rectangle", nullptr, false);
    Scheduler::ProcessEventsToIdle();

    SdrPageView* pPageView = nullptr;
    firstObjectOfThePage(pPageView);
    SdrPage* pPage = pPageView->GetPage();
    auto* pShape = dynamic_cast<SdrObjCustomShape*>(pPage->GetObj(pPage->GetObjCount() - 1));
    CPPUNIT_ASSERT(pShape);
    SdrView& rView = pPageView->GetView();
    const basegfx::B2DPolyPolygon aWas(pShape->GetLineGeometry(true));
    const css::awt::Point aPoint = pShape->GetInteractionHandles().front().aPosition;
    const int nX = o3tl::convert(aPoint.X, o3tl::Length::mm100, o3tl::Length::twip) + 1500;
    const int nY = o3tl::convert(aPoint.Y, o3tl::Length::mm100, o3tl::Length::twip) + 1500;

    rView.BeginCloneInteraction({ pShape->GetUniqueID() });
    SdrObject* pClone = rView.GetInteractionClone(pShape->GetUniqueID());
    CPPUNIT_ASSERT(pClone);
    pDocument->setObjectControlPoint(pShape->GetUniqueID(), 0, nX, nY, true);
    CPPUNIT_ASSERT(aWas.operator==(pShape->GetLineGeometry(true)));
    CPPUNIT_ASSERT(aWas != static_cast<SdrObjCustomShape*>(pClone)->GetLineGeometry(true));

    rView.EndCloneInteraction();
    CPPUNIT_ASSERT(!rView.GetInteractionClone(pShape->GetUniqueID()));
    pDocument->setObjectControlPoint(pShape->GetUniqueID(), 0, nX, nY, true);
    CPPUNIT_ASSERT(aWas != pShape->GetLineGeometry(true));
}

void DesktopKitTest::testMappingMovesTheCopyWhileADragRuns()
{
    // while a drag of the client runs on copies, a mapping goes to the copy and the object and
    // its undo stay as they are; once the drag ended, the mapping changes the object
    COKitDocumentImpl* pDocument = loadDoc("2slides.odp");
    pDocument->initializeForRendering("{}");
    SdrPageView* pPageView = nullptr;
    SdrObject* pObject = firstObjectOfThePage(pPageView);
    SdrView& rView = pPageView->GetView();
    const tools::Rectangle aWas(pObject->GetSnapRect());
    const OString aWider(mappingOf(*pObject, 0.0, 2.0));
    SfxUndoManager* pUndo = pObject->getSdrModelFromSdrObject().GetSdrUndoManager();
    const size_t nUndoCount = pUndo ? pUndo->GetUndoActionCount() : 0;

    rView.BeginCloneInteraction({ pObject->GetUniqueID() });
    SdrObject* pCopy = rView.GetInteractionClone(pObject->GetUniqueID());
    CPPUNIT_ASSERT(pCopy);
    pDocument->setObjectTransform(aWider.getStr(), "scale");
    CPPUNIT_ASSERT_EQUAL(aWas, pObject->GetSnapRect());
    CPPUNIT_ASSERT(pCopy->GetSnapRect().GetWidth() > aWas.GetWidth());
    CPPUNIT_ASSERT_EQUAL(nUndoCount, pUndo ? pUndo->GetUndoActionCount() : 0);

    rView.EndCloneInteraction();
    pDocument->setObjectTransform(aWider.getStr(), "scale");
    CPPUNIT_ASSERT(pObject->GetSnapRect().GetWidth() > aWas.GetWidth());
}

void DesktopKitTest::testCornerRadiusMovesTheCopyWhileADragRuns()
{
    // while a drag of the client runs on copies, the corner radius handle rounds the copy and the
    // rectangle and its undo stay as they are; once the drag ended, the handle rounds the rectangle
    COKitDocumentImpl* pDocument = loadDoc("2slides.odp");
    pDocument->initializeForRendering("{}");
    SdrPageView* pPageView = nullptr;
    firstObjectOfThePage(pPageView);
    SdrPage* pPage = pPageView->GetPage();
    rtl::Reference<SdrRectObj> pRect = new SdrRectObj(
        pPage->getSdrModelFromSdrPage(), tools::Rectangle(1000, 1000, 9000, 6000));
    pPage->InsertObject(pRect.get());
    SdrView& rView = pPageView->GetView();

    SdrHdlList aHandles(nullptr);
    pRect->AddToHdlList(aHandles);
    const SdrHdl* pRadius = nullptr;
    for (size_t nHandle = 0; nHandle < aHandles.GetHdlCount(); ++nHandle)
        if (aHandles.GetHdl(nHandle)->GetKind() == SdrHdlKind::Circle)
            pRadius = aHandles.GetHdl(nHandle);
    CPPUNIT_ASSERT(pRadius);
    const int nX = o3tl::convert(pRadius->GetPos().X() + 1500, o3tl::Length::mm100,
                                 o3tl::Length::twip);
    const int nY = o3tl::convert(pRadius->GetPos().Y(), o3tl::Length::mm100, o3tl::Length::twip);
    const auto radiusOf = [](const SdrObject& rObject) {
        return rObject.GetMergedItem(SDRATTR_CORNER_RADIUS).GetValue();
    };
    SfxUndoManager* pUndo = pRect->getSdrModelFromSdrObject().GetSdrUndoManager();
    const size_t nUndoCount = pUndo ? pUndo->GetUndoActionCount() : 0;

    rView.BeginCloneInteraction({ pRect->GetUniqueID() });
    SdrObject* pCopy = rView.GetInteractionClone(pRect->GetUniqueID());
    CPPUNIT_ASSERT(pCopy);
    pDocument->setObjectHandle(pRect->GetUniqueID(), static_cast<int>(SdrHdlKind::Circle),
                               pRadius->GetPolyNum(), pRadius->GetPointNum(), -1, nX, nY, false);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), radiusOf(*pRect));
    CPPUNIT_ASSERT(radiusOf(*pCopy) > 0);
    CPPUNIT_ASSERT_EQUAL(nUndoCount, pUndo ? pUndo->GetUndoActionCount() : 0);

    rView.EndCloneInteraction();
    pDocument->setObjectHandle(pRect->GetUniqueID(), static_cast<int>(SdrHdlKind::Circle),
                               pRadius->GetPolyNum(), pRadius->GetPointNum(), -1, nX, nY, false);
    CPPUNIT_ASSERT(radiusOf(*pRect) > 0);
}

void DesktopKitTest::testCopyOfAConnectorStaysTied()
{
    // the copy a drag runs on is tied to what the connector is tied to, so a bend moved on it
    // runs the way the connector will run, between the same two objects
    COKitDocumentImpl* pDocument = loadDoc("2slides.odp");
    pDocument->initializeForRendering("{}");
    SdrPageView* pPageView = nullptr;
    firstObjectOfThePage(pPageView);
    SdrPage* pPage = pPageView->GetPage();
    SdrModel& rModel = pPage->getSdrModelFromSdrPage();
    rtl::Reference<SdrRectObj> pFrom
        = new SdrRectObj(rModel, tools::Rectangle(1000, 1000, 3000, 3000));
    rtl::Reference<SdrRectObj> pTo
        = new SdrRectObj(rModel, tools::Rectangle(8000, 6000, 10000, 8000));
    rtl::Reference<SdrEdgeObj> pConnector = new SdrEdgeObj(rModel);
    pPage->InsertObject(pFrom.get());
    pPage->InsertObject(pTo.get());
    pPage->InsertObject(pConnector.get());
    pConnector->ConnectToNode(true, pFrom.get());
    pConnector->ConnectToNode(false, pTo.get());

    SdrView& rView = pPageView->GetView();
    rView.BeginCloneInteraction({ pConnector->GetUniqueID() });
    auto* pCopy = dynamic_cast<SdrEdgeObj*>(rView.GetInteractionClone(pConnector->GetUniqueID()));
    CPPUNIT_ASSERT(pCopy);
    CPPUNIT_ASSERT_EQUAL(static_cast<SdrObject*>(pFrom.get()), pCopy->GetConnectedNode(true));
    CPPUNIT_ASSERT_EQUAL(static_cast<SdrObject*>(pTo.get()), pCopy->GetConnectedNode(false));
    rView.EndCloneInteraction();
}

void DesktopKitTest::testWhatCombineAndSplitMakeIsSelected()
{
    // what combine and split make is selected, and the view hears it as the context of a
    // selected shape, not of an empty page
    COKitDocumentImpl* pDocument = loadDoc("2slides.odp");
    pDocument->initializeForRendering("{}");
    ViewCallback aView(pDocument);
    SdrPageView* pPageView = nullptr;
    firstObjectOfThePage(pPageView);
    SdrPage* pPage = pPageView->GetPage();
    SdrModel& rModel = pPage->getSdrModelFromSdrPage();
    SdrView& rView = pPageView->GetView();
    rView.UnmarkAllObj();
    for (const tools::Rectangle& rWhere :
         { tools::Rectangle(1000, 1000, 3000, 3000), tools::Rectangle(5000, 1000, 7000, 3000) })
    {
        rtl::Reference<SdrRectObj> xShape = new SdrRectObj(rModel, rWhere);
        pPage->InsertObject(xShape.get());
        rView.MarkObj(xShape.get(), pPageView);
    }
    Scheduler::ProcessEventsToIdle();

    pDocument->postUnoCommand(".uno:Combine", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(size_t(1), rView.GetMarkedObjectList().GetMarkCount());
    CPPUNIT_ASSERT_MESSAGE(aView.m_aLastContext.getStr(), aView.m_aLastContext.endsWith(" Draw"));

    pDocument->postUnoCommand(".uno:Dismantle", nullptr, false);
    Scheduler::ProcessEventsToIdle();
    // the two parts, and not the combined object they were taken from
    const SdrMarkList& rMarked = rView.GetMarkedObjectList();
    CPPUNIT_ASSERT_EQUAL(size_t(2), rMarked.GetMarkCount());
    for (size_t nMark = 0; nMark < rMarked.GetMarkCount(); ++nMark)
        CPPUNIT_ASSERT(rMarked.GetMark(nMark)->GetMarkedSdrObj()->IsInserted());
    CPPUNIT_ASSERT_MESSAGE(aView.m_aLastContext.getStr(), aView.m_aLastContext.endsWith(" Draw"));
}

namespace
{
// A 3D transform in the form setObjectTransform takes for "turn3d", row by row.
OString turn3DOf(const SdrObject& rObject, const basegfx::B3DHomMatrix& rTransform)
{
    OString aRetval(OString::number(rObject.GetUniqueID()));
    for (sal_uInt16 nRow = 0; nRow < 4; ++nRow)
        for (sal_uInt16 nColumn = 0; nColumn < 4; ++nColumn)
            aRetval += "," + OString::number(rTransform.get(nRow, nColumn));
    return aRetval;
}
}

void DesktopKitTest::testTurnIn3D()
{
    // a root scene holding a sphere and, beside it, a scene with a cube
    COKitDocumentImpl* pDocument = loadDoc("3d-scene.fodp");
    pDocument->initializeForRendering("{}");
    SdrPageView* pPageView = nullptr;
    E3dScene* pScene = DynCastE3dScene(firstObjectOfThePage(pPageView));
    CPPUNIT_ASSERT(pScene);
    const basegfx::B3DHomMatrix aWas(pScene->GetTransform());
    const tools::Rectangle aWasOnTheSlide(pScene->GetSnapRect());

    // A quarter turn about the vertical axis puts the cube behind the sphere, so the scene
    // becomes narrower on the slide.
    basegfx::B3DHomMatrix aTurned(aWas);
    aTurned.rotate(0.0, M_PI_2, 0.0);
    pDocument->setObjectTransform(turn3DOf(*pScene, aTurned).getStr(), "turn3d");
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(turn3DOf(*pScene, aTurned), turn3DOf(*pScene, pScene->GetTransform()));
    CPPUNIT_ASSERT_LESS(aWasOnTheSlide.GetWidth(), pScene->GetSnapRect().GetWidth());

    // It is one step to undo, named as the office's own 3D turn.
    boost::property_tree::ptree aTree;
    std::stringstream aStream(pDocument->getCommandValues(".uno:Undo"));
    boost::property_tree::read_json(aStream, aTree);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), aTree.get_child("actions").size());
    CPPUNIT_ASSERT_EQUAL(std::string("Rotate 3D object"),
                         aTree.get_child("actions").front().second.get<std::string>("comment"));

    pDocument->postUnoCommand(".uno:Undo", "", false);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(turn3DOf(*pScene, aWas), turn3DOf(*pScene, pScene->GetTransform()));
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aWasOnTheSlide.GetWidth()),
                                 double(pScene->GetSnapRect().GetWidth()), 2.0);

    // A 3D object inside the scene turns on its own, and the scene takes its size from it.
    SdrObject* pSphere = pScene->GetSubList()->GetObj(0);
    E3dObject* p3DObject = DynCastE3dObject(pSphere);
    CPPUNIT_ASSERT(p3DObject);
    basegfx::B3DHomMatrix aSphereTurned(p3DObject->GetTransform());
    aSphereTurned.rotate(M_PI_4, 0.0, 0.0);
    pDocument->setObjectTransform(turn3DOf(*p3DObject, aSphereTurned).getStr(), "turn3d");
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(turn3DOf(*p3DObject, aSphereTurned),
                         turn3DOf(*p3DObject, p3DObject->GetTransform()));
    CPPUNIT_ASSERT_EQUAL(turn3DOf(*pScene, aWas), turn3DOf(*pScene, pScene->GetTransform()));
}

void DesktopKitTest::testTurnIn3DDuringADragChangesTheCopy()
{
    // a root scene holding a sphere and, beside it, a scene with a cube
    COKitDocumentImpl* pDocument = loadDoc("3d-scene.fodp");
    pDocument->initializeForRendering("{}");
    SdrPageView* pPageView = nullptr;
    E3dScene* pScene = DynCastE3dScene(firstObjectOfThePage(pPageView));
    CPPUNIT_ASSERT(pScene);
    E3dObject* pSphere = DynCastE3dObject(pScene->GetSubList()->GetObj(0));
    CPPUNIT_ASSERT(pSphere);
    const basegfx::B3DHomMatrix aWas(pSphere->GetTransform());

    // a drag of the client runs on a copy of the scene
    SdrView* pView = SfxViewShell::Current()->GetDrawView();
    pView->BeginCloneInteraction({ pScene->GetUniqueID() });
    E3dScene* pCopy = DynCastE3dScene(pView->GetInteractionClone(pScene->GetUniqueID()));
    CPPUNIT_ASSERT(pCopy);

    basegfx::B3DHomMatrix aTurned(aWas);
    aTurned.rotate(M_PI_4, 0.0, 0.0);
    pDocument->setObjectTransform(turn3DOf(*pSphere, aTurned).getStr(), "turn3d");
    Scheduler::ProcessEventsToIdle();

    // the sphere of the copy turns, the sphere of the scene stays and nothing is to undo
    E3dObject* pSphereOfTheCopy = DynCastE3dObject(pCopy->GetSubList()->GetObj(0));
    CPPUNIT_ASSERT(pSphereOfTheCopy);
    CPPUNIT_ASSERT_EQUAL(turn3DOf(*pSphere, aTurned),
                         turn3DOf(*pSphere, pSphereOfTheCopy->GetTransform()));
    CPPUNIT_ASSERT_EQUAL(turn3DOf(*pSphere, aWas), turn3DOf(*pSphere, pSphere->GetTransform()));
    boost::property_tree::ptree aTree;
    std::stringstream aStream(pDocument->getCommandValues(".uno:Undo"));
    boost::property_tree::read_json(aStream, aTree);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0), aTree.get_child("actions").size());

    // once the drag ends, the change goes to the scene
    pView->EndCloneInteraction();
    pDocument->setObjectTransform(turn3DOf(*pSphere, aTurned).getStr(), "turn3d");
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(turn3DOf(*pSphere, aTurned), turn3DOf(*pSphere, pSphere->GetTransform()));
}

void DesktopKitTest::testTurnIn3DMovesTheInnerScene()
{
    // a root scene holding a sphere and, beside it, a scene with a cube
    COKitDocumentImpl* pDocument = loadDoc("3d-scene.fodp");
    pDocument->initializeForRendering("{}");
    SdrPageView* pPageView = nullptr;
    E3dScene* pScene = DynCastE3dScene(firstObjectOfThePage(pPageView));
    CPPUNIT_ASSERT(pScene);
    E3dScene* pInner = nullptr;
    for (const rtl::Reference<SdrObject>& pObject : *pScene->GetSubList())
        if (!pInner)
            pInner = DynCastE3dScene(pObject.get());
    CPPUNIT_ASSERT(pInner);
    const SdrObject* pCube = pInner->GetSubList()->GetObj(0);
    CPPUNIT_ASSERT(pCube);
    vcl::ITiledRenderable* pTiledRenderable
        = dynamic_cast<vcl::ITiledRenderable*>(pDocument->mxComponent.get());
    CPPUNIT_ASSERT(pTiledRenderable);
    const OString aRequest = ".uno:VectorPrimitives?partid=" + pTiledRenderable->getPartId(0, 0);

    // the slide was sent before, as a client that shows it has asked for it
    pDocument->getCommandValues(aRequest.getStr());

    basegfx::B3DHomMatrix aTurned(pScene->GetTransform());
    aTurned.rotate(0.3, 0.5, 0.0);
    pDocument->setObjectTransform(turn3DOf(*pScene, aTurned).getStr(), "turn3d");
    Scheduler::ProcessEventsToIdle();

    // The inner scene holds the cube alone, so the box the slide's records give it is the
    // cube's, also after the scene around them turned.
    std::stringstream aStream(pDocument->getCommandValues(aRequest.getStr()));
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    std::map<sal_Int64, std::vector<sal_Int64>> aBoxes;
    for (const auto& rEntry : aTree.get_child("objects"))
        aBoxes[rEntry.second.get<sal_Int64>("id")]
            = { rEntry.second.get<sal_Int64>("x", 0), rEntry.second.get<sal_Int64>("y", 0),
                rEntry.second.get<sal_Int64>("width", 0),
                rEntry.second.get<sal_Int64>("height", 0) };
    const std::vector<sal_Int64>& rCube(aBoxes[sal_Int64(pCube->GetUniqueID())]);
    const std::vector<sal_Int64>& rInner(aBoxes[sal_Int64(pInner->GetUniqueID())]);
    CPPUNIT_ASSERT_EQUAL(size_t(4), rCube.size());
    CPPUNIT_ASSERT_EQUAL(size_t(4), rInner.size());
    for (size_t nAt = 0; nAt < 4; ++nAt)
        CPPUNIT_ASSERT_DOUBLES_EQUAL(double(rCube[nAt]), double(rInner[nAt]), 2.0);
}

void DesktopKitTest::testObjectCommandsKeepTheObjectsProtection()
{
    COKitDocumentImpl* pDocument = loadDoc("2slides.odp");
    pDocument->initializeForRendering("{}");
    SdrPageView* pPageView = nullptr;
    SdrObject* pObject = firstObjectOfThePage(pPageView);
    const tools::Rectangle aWas(pObject->GetSnapRect());

    // An object whose place is held fast stays where it is.
    pObject->SetMoveProtect(true);
    pDocument->setObjectTransform(mappingOf(*pObject, 1000.0, 1.0).getStr(), "move");
    CPPUNIT_ASSERT_EQUAL(aWas, pObject->GetSnapRect());
    pObject->SetMoveProtect(false);

    // An object whose size is held fast keeps its size.
    pObject->SetResizeProtect(true);
    pDocument->setObjectTransform(mappingOf(*pObject, 0.0, 2.0).getStr(), "scale");
    CPPUNIT_ASSERT_EQUAL(aWas, pObject->GetSnapRect());
    pObject->SetResizeProtect(false);

    // An object on a layer the view has locked is left as it is, as a press on it would.
    SdrLayerIDSet aLocked;
    aLocked.Set(pObject->GetLayer());
    pPageView->SetLockedLayers(aLocked);
    pDocument->setObjectTransform(mappingOf(*pObject, 1000.0, 1.0).getStr(), "move");
    CPPUNIT_ASSERT_EQUAL(aWas, pObject->GetSnapRect());
    pPageView->SetLockedLayers(SdrLayerIDSet());

    // With nothing holding it, the same mapping makes the object wider.
    pDocument->setObjectTransform(mappingOf(*pObject, 0.0, 2.0).getStr(), "scale");
    CPPUNIT_ASSERT(pObject->GetSnapRect().GetWidth() > aWas.GetWidth());
}

// A shape that stands turned is sheared by a mapping that keeps both of its sides as long as they
// were. Such a shape allows a resize in ratio only, and the shear is no resize.
void DesktopKitTest::testTurnedShapeCanBeSheared()
{
    COKitDocumentImpl* pDocument = loadDoc("2slides.odp");
    pDocument->initializeForRendering("{}");
    SdrPageView* pPageView = nullptr;
    firstObjectOfThePage(pPageView);
    SdrPage* pPage = pPageView->GetPage();

    rtl::Reference<SdrObjCustomShape> pShape
        = new SdrObjCustomShape(pPage->getSdrModelFromSdrPage());
    const OUString aType(u"rectangle"_ustr);
    pShape->MergeDefaultAttributes(&aType);
    pShape->SetLogicRect(tools::Rectangle(Point(2000, 2000), Size(4000, 4000)));
    pPage->InsertObject(pShape.get());
    pShape->Rotate(pShape->GetSnapRect().Center(), 3000_deg100, std::sin(M_PI / 6.0),
                   std::cos(M_PI / 6.0));
    CPPUNIT_ASSERT(pShape->GetRotateAngle() != 0_deg100);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), pShape->GetShearAngle().get());

    // The side down is turned by 20 degrees and keeps its length. The side across stays.
    basegfx::B2DHomMatrix aMapping;
    basegfx::B2DPolyPolygon aOutline;
    pShape->TRGetBaseGeometry(aMapping, aOutline);
    const double fSlant(M_PI / 9.0);
    const double fDownX(aMapping.get(0, 1));
    const double fDownY(aMapping.get(1, 1));
    aMapping.set(0, 1, fDownX * std::cos(fSlant) - fDownY * std::sin(fSlant));
    aMapping.set(1, 1, fDownX * std::sin(fSlant) + fDownY * std::cos(fSlant));

    const double fToTwips(o3tl::convert(1.0, o3tl::Length::mm100, o3tl::Length::twip));
    OStringBuffer aSheared(OString::number(pShape->GetUniqueID()));
    for (const auto& [nRow, nColumn] : { std::pair(0, 0), std::pair(1, 0), std::pair(0, 1),
                                         std::pair(1, 1), std::pair(0, 2), std::pair(1, 2) })
        aSheared.append("," + OString::number(aMapping.get(nRow, nColumn) * fToTwips));

    pDocument->setObjectTransform(aSheared.getStr(), "shear");
    CPPUNIT_ASSERT(pShape->GetShearAngle() != 0_deg100);
}

// A turn of a diagram, which the client names as a turn of every object of it, is one step to
// undo, and undoing it stands the objects upright again. The diagram holds its objects fast, and
// the turn is still done, as the diagram is what is asked.
void DesktopKitTest::testTurningADiagramCanBeUndone()
{
    osl_setEnvironment(u"ACTIVATE_ADVANCED_DIAGRAM_FEATURES"_ustr.pData, u"1"_ustr.pData);
    comphelper::ScopeGuard aClear(
        [] { osl_clearEnvironment(u"ACTIVATE_ADVANCED_DIAGRAM_FEATURES"_ustr.pData); });
    COKitDocumentImpl* pDocument = loadDoc("diagram-four-nodes.pptx");
    pDocument->initializeForRendering("{}");
    SdrPageView* pPageView = nullptr;
    SdrObject* pDiagram = firstObjectOfThePage(pPageView);
    CPPUNIT_ASSERT(pDiagram->isDiagram());
    SdrObjList* pMembers = pDiagram->GetSubList();
    CPPUNIT_ASSERT(pMembers);
    CPPUNIT_ASSERT(pMembers->GetObjCount() > 1);

    // every object turned by 30 degrees about the middle of the diagram, in twips
    const Point aMiddle(pDiagram->GetSnapRect().Center());
    const basegfx::B2DHomMatrix aTurn(
        basegfx::utils::createRotateAroundPoint(aMiddle.X(), aMiddle.Y(), M_PI / 6.0));
    const double fToTwips(o3tl::convert(1.0, o3tl::Length::mm100, o3tl::Length::twip));
    OStringBuffer aMappings;
    for (const rtl::Reference<SdrObject>& pMember : *pMembers)
    {
        CPPUNIT_ASSERT(pMember->IsMoveProtect());
        basegfx::B2DHomMatrix aMapping;
        basegfx::B2DPolyPolygon aOutline;
        pMember->TRGetBaseGeometry(aMapping, aOutline);
        aMapping = aTurn * aMapping;
        if (!aMappings.isEmpty())
            aMappings.append(";");
        aMappings.append(OString::number(pMember->GetUniqueID()));
        for (const auto& [nRow, nColumn] : { std::pair(0, 0), std::pair(1, 0), std::pair(0, 1),
                                             std::pair(1, 1), std::pair(0, 2), std::pair(1, 2) })
            aMappings.append("," + OString::number(aMapping.get(nRow, nColumn) * fToTwips));
    }

    SfxUndoManager* pUndoManager = SfxObjectShell::Current()->GetUndoManager();
    CPPUNIT_ASSERT(pUndoManager);
    const size_t nStepsBefore(pUndoManager->GetUndoActionCount());
    // the last object of the diagram turns with it; the diagram may build its objects anew, so
    // it is looked up each time
    const auto lastMember = [pPageView]() {
        SdrObjList* pNow = pPageView->GetPage()->GetObj(0)->GetSubList();
        return pNow->GetObj(pNow->GetObjCount() - 1);
    };
    pDocument->setObjectTransform(aMappings.getStr(), "turn");
    CPPUNIT_ASSERT(lastMember()->GetRotateAngle() != 0_deg100);

    // the turn can be undone
    CPPUNIT_ASSERT_EQUAL(nStepsBefore + 1, pUndoManager->GetUndoActionCount());
    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), lastMember()->GetRotateAngle().get());
}

// The text of the selection tells where the caret stands while text is edited, after a key moved
// the caret as well, and tells of the object again once the edit ends. A view that draws from the
// objects sends no mouse moves, which the office's own view asks for the text again on.
void DesktopKitTest::testSelectionTextFollowsTheTextEdit()
{
    COKitDocumentImpl* pDocument = loadDoc("blank_presentation.odp");
    pDocument->initializeForRendering("{}");
    pDocument->registerCallback(&DesktopKitTest::callback, this);
    SdrPageView* pPageView = nullptr;
    SdrObject* pTitle = firstObjectOfThePage(pPageView);
    SfxViewShell* pViewShell = SfxViewShell::Current();
    SdrView* pView = pViewShell->GetDrawView();
    pView->MarkObj(pTitle, pPageView);

    // the bindings ask for the states again on a timer of their own, which is run here, twice to
    // reach the states as well as the messages
    const auto updated = [pViewShell]() {
        Scheduler::ProcessEventsToIdle();
        pViewShell->GetViewFrame().GetBindings().GetTimer().Invoke();
        pViewShell->GetViewFrame().GetBindings().GetTimer().Invoke();
        Scheduler::ProcessEventsToIdle();
    };
    const auto press = [pDocument, &updated](int nCharacter, int nKey) {
        pDocument->postKeyEvent(COKitKeyEventType::DOWN, nCharacter, nKey);
        pDocument->postKeyEvent(COKitKeyEventType::UP, nCharacter, nKey);
        updated();
    };
    updated();
    const auto lastText = [this]() {
        return m_aSelectionTexts.empty() ? OString() : m_aSelectionTexts.back();
    };
    // a debug build adds the level of the paragraph after the column
    const auto inColumn = [](const OString& rText, int nColumn) {
        const OString aColumn = "Column " + OString::number(nColumn);
        return rText.endsWith(aColumn) || rText.indexOf(rtl::Concat2View(aColumn + ",")) >= 0;
    };

    press(0, KEY_F2);
    CPPUNIT_ASSERT(pView->IsTextEdit());
    for (char c : std::string_view("abc"))
        press(c, 0);
    CPPUNIT_ASSERT_MESSAGE(lastText().getStr(), inColumn(lastText(), 4));

    press(0, KEY_HOME);
    CPPUNIT_ASSERT_MESSAGE(lastText().getStr(), inColumn(lastText(), 1));

    press(0, KEY_ESCAPE);
    CPPUNIT_ASSERT(!pView->IsTextEdit());
    CPPUNIT_ASSERT_MESSAGE(lastText().getStr(), !lastText().startsWith("TextEdit"));
}

namespace
{
// Adds a closed square, in model units, to the page that the view shows.
SdrPathObj* squareOnThePage(SdrPageView& rPageView)
{
    SdrPage* pPage = rPageView.GetPage();
    basegfx::B2DPolygon aSquare;
    aSquare.append(basegfx::B2DPoint(1000, 1000));
    aSquare.append(basegfx::B2DPoint(5000, 1000));
    aSquare.append(basegfx::B2DPoint(5000, 5000));
    aSquare.append(basegfx::B2DPoint(1000, 5000));
    aSquare.setClosed(true);

    rtl::Reference<SdrPathObj> pSquare = new SdrPathObj(
        pPage->getSdrModelFromSdrPage(), SdrObjKind::Polygon, basegfx::B2DPolyPolygon(aSquare));
    pPage->InsertObject(pSquare.get());
    return pSquare.get();
}
}

void DesktopKitTest::testObjectPathCommands()
{
    // Each command that edits the points of a path changes a square as expected.
    COKitDocumentImpl* pDocument = loadDoc("2slides.odp");
    pDocument->initializeForRendering("{}");
    SdrPageView* pPageView = nullptr;
    firstObjectOfThePage(pPageView);
    SdrPathObj* pSquare = squareOnThePage(*pPageView);
    const unsigned long long nId = pSquare->GetUniqueID();
    const auto aPolygon = [pSquare]() { return pSquare->GetPathPoly().getB2DPolygon(0); };

    // The first edge, from 1000,1000 to 5000,1000, becomes a curve when its two ends get weights,
    // and a line again when both weights are removed. 1890, 2646 and 1134 twips are about 3334,
    // 4667 and 2000 model units.
    pDocument->setObjectPoints(nId, "0,0,2,1890,1134,0;0,1,1,2646,1134,0", "curve");
    CPPUNIT_ASSERT(aPolygon().isNextControlPointUsed(0));
    CPPUNIT_ASSERT(aPolygon().isPrevControlPointUsed(1));
    pDocument->setObjectPoints(nId, "-0,0,2", "line");
    CPPUNIT_ASSERT(!aPolygon().isNextControlPointUsed(0));
    CPPUNIT_ASSERT(aPolygon().isPrevControlPointUsed(1));
    pDocument->setObjectPoints(nId, "-0,1,1", "line");
    CPPUNIT_ASSERT(!pSquare->GetPathPoly().areControlPointsUsed());

    // Removing a weight the point does not have changes nothing, so there is nothing to undo.
    SfxUndoManager* pUndoManager = pSquare->getSdrModelFromSdrObject().GetSdrUndoManager();
    CPPUNIT_ASSERT(pUndoManager);
    const size_t nUndoSteps(pUndoManager->GetUndoActionCount());
    pDocument->setObjectPoints(nId, "-0,0,2", "line");
    CPPUNIT_ASSERT_EQUAL(nUndoSteps, pUndoManager->GetUndoActionCount());

    // Simplifying removes the weights of a curve as one step to undo. A move does not belong to
    // that step, so a change with one changes nothing.
    pDocument->setObjectPoints(nId, "0,0,2,1890,567,0;0,1,1,2646,567,0", "curve");
    CPPUNIT_ASSERT(aPolygon().isNextControlPointUsed(0));
    const size_t nCurveSteps(pUndoManager->GetUndoActionCount());
    pDocument->setObjectPoints(nId, "-0,0,2;0,1,1,2646,600,0", "simplify");
    CPPUNIT_ASSERT(aPolygon().isNextControlPointUsed(0));
    pDocument->setObjectPoints(nId, "-0,0,2;-0,1,1", "simplify");
    CPPUNIT_ASSERT(!pSquare->GetPathPoly().areControlPointsUsed());
    CPPUNIT_ASSERT_EQUAL(nCurveSteps + 1, pUndoManager->GetUndoActionCount());

    // A point added after the first point, on the top edge, takes index 1 and the square keeps
    // its shape. 1701 and 567 twips are 3000 and 1000 model units, give or take one.
    pDocument->setObjectPoints(nId, "+0,1,1701,567", "add");
    CPPUNIT_ASSERT_EQUAL(sal_uInt32(5), aPolygon().count());
    CPPUNIT_ASSERT_DOUBLES_EQUAL(3000.0, aPolygon().getB2DPoint(1).getX(), 1.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(1000.0, aPolygon().getB2DPoint(1).getY(), 1.0);
    CPPUNIT_ASSERT_EQUAL(basegfx::B2DPoint(5000, 1000), aPolygon().getB2DPoint(2));
    CPPUNIT_ASSERT(!aPolygon().areControlPointsUsed());

    // Deleting that point gives back the square.
    pDocument->setObjectPoints(nId, "-0,1,0", "delete");
    CPPUNIT_ASSERT_EQUAL(sal_uInt32(4), aPolygon().count());
    CPPUNIT_ASSERT_EQUAL(basegfx::B2DPoint(5000, 1000), aPolygon().getB2DPoint(1));

    // A point is deleted only in the step "delete", and that step deletes nothing but points.
    pDocument->setObjectPoints(nId, "-0,1,0", "line");
    CPPUNIT_ASSERT_EQUAL(sal_uInt32(4), aPolygon().count());
    pDocument->setObjectPoints(nId, "-0,1,0;-0,0,2", "delete");
    CPPUNIT_ASSERT_EQUAL(sal_uInt32(4), aPolygon().count());

    // A polygon keeps two points at least, and goes when all its points are deleted. A line of
    // two points is added to the square as a second polygon.
    basegfx::B2DPolyPolygon aWithALine(pSquare->GetPathPoly());
    aWithALine.append(
        basegfx::B2DPolygon{ basegfx::B2DPoint(1000, 6000), basegfx::B2DPoint(5000, 6000) });
    pSquare->SetPathPoly(aWithALine);
    pDocument->setObjectPoints(nId, "-1,1,0", "delete");
    CPPUNIT_ASSERT_EQUAL(sal_uInt32(2), pSquare->GetPathPoly().count());
    pDocument->setObjectPoints(nId, "-1,1,0;-1,0,0", "delete");
    CPPUNIT_ASSERT_EQUAL(sal_uInt32(1), pSquare->GetPathPoly().count());
    CPPUNIT_ASSERT_EQUAL(sal_uInt32(4), aPolygon().count());

    // The path keeps one polygon, so deleting every point of the square changes nothing.
    pDocument->setObjectPoints(nId, "-0,0,0;-0,0,0;-0,0,0;-0,0,0", "delete");
    CPPUNIT_ASSERT_EQUAL(sal_uInt32(4), aPolygon().count());

    // Simplifying removes points too. A point added on the top edge goes again, and the corners
    // of the square stay.
    pDocument->setObjectPoints(nId, "+0,1,1702,567", "add");
    CPPUNIT_ASSERT_EQUAL(sal_uInt32(5), aPolygon().count());
    pDocument->setObjectPoints(nId, "-0,1,0", "simplify");
    CPPUNIT_ASSERT_EQUAL(sal_uInt32(4), aPolygon().count());
    CPPUNIT_ASSERT_EQUAL(basegfx::B2DPoint(5000, 1000), aPolygon().getB2DPoint(1));

    // Opening the path keeps its points and removes the edge from the last point to the first.
    // Closing it adds that edge again.
    pDocument->setObjectPathClosed(nId, false, -1, -1);
    CPPUNIT_ASSERT(!pSquare->IsClosed());
    CPPUNIT_ASSERT_EQUAL(sal_uInt32(4), aPolygon().count());
    CPPUNIT_ASSERT(aPolygon().getB2DPoint(0) != aPolygon().getB2DPoint(3));
    pDocument->setObjectPathClosed(nId, true, -1, -1);
    CPPUNIT_ASSERT(pSquare->IsClosed());
    CPPUNIT_ASSERT_EQUAL(sal_uInt32(4), aPolygon().count());

    // A closed path is not split into two objects, and it is not closed at a point.
    const size_t nObjects = pPageView->GetPage()->GetObjCount();
    pDocument->splitObjectPath(nId, 0, 2, 0);
    pDocument->setObjectPathClosed(nId, true, 0, 2);
    CPPUNIT_ASSERT(pSquare->IsClosed());
    CPPUNIT_ASSERT_EQUAL(nObjects, pPageView->GetPage()->GetObjCount());

    // Opening a closed path at a point makes that point both of its ends.
    pDocument->setObjectPathClosed(nId, false, 0, 2);
    CPPUNIT_ASSERT(!pSquare->IsClosed());
    CPPUNIT_ASSERT_EQUAL(basegfx::B2DPoint(5000, 5000), aPolygon().getB2DPoint(0));
    CPPUNIT_ASSERT_EQUAL(basegfx::B2DPoint(5000, 5000),
                         aPolygon().getB2DPoint(aPolygon().count() - 1));

    // Splitting an open path at a point between its ends gives two objects that meet there. The
    // second one takes the id given for it, where no other object has that id.
    const unsigned long long nTaken = pPageView->GetPage()->GetObj(0)->GetUniqueID();
    pDocument->splitObjectPath(nId, 0, 2, nTaken);
    CPPUNIT_ASSERT_EQUAL(nObjects, pPageView->GetPage()->GetObjCount());
    const unsigned long long nNewId = UniqueID::reserve(1);
    pDocument->splitObjectPath(nId, 0, 2, nNewId);
    CPPUNIT_ASSERT_EQUAL(nObjects + 1, pPageView->GetPage()->GetObjCount());
    CPPUNIT_ASSERT_EQUAL(sal_uInt32(3), aPolygon().count());
    SdrObject* pSecond = pPageView->GetPage()->FindObjectByUniqueID(nNewId);
    CPPUNIT_ASSERT(pSecond);
    CPPUNIT_ASSERT_EQUAL(pSquare->GetOrdNum() + 1, pSecond->GetOrdNum());

    // A point added with the weights that follow it in the same change bends the edge it is
    // added on, and one undo takes the point and the weights away together.
    const auto aPathAsText = [pSquare]() {
        return basegfx::utils::exportToSvgD(pSquare->GetPathPoly(), false, false, false);
    };
    const OUString aBeforeTheCurve(aPathAsText());
    const sal_uInt32 nPointsBefore(aPolygon().count());
    pDocument->setObjectPoints(nId, "+0,1,2835,1701;0,1,1,2268,1701,1;0,1,2,3402,1701,1",
                               "add");
    CPPUNIT_ASSERT_EQUAL(nPointsBefore + 1, aPolygon().count());
    CPPUNIT_ASSERT(aPolygon().isPrevControlPointUsed(1));
    CPPUNIT_ASSERT(aPolygon().isNextControlPointUsed(1));
    pDocument->postUnoCommand(".uno:Undo", "", false);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(aBeforeTheCurve, aPathAsText());

    // An addition the path has no place for changes nothing, not even the moves that come with
    // it.
    pDocument->setObjectPoints(nId, "0,0,0,0,0,0;+0,99,0,0", "add");
    CPPUNIT_ASSERT_EQUAL(aBeforeTheCurve, aPathAsText());
    pDocument->setObjectPoints(nId, "+5,0,0,0", "add");
    CPPUNIT_ASSERT_EQUAL(aBeforeTheCurve, aPathAsText());

    // A change that names a step the undo list does not have changes nothing.
    pDocument->setObjectPoints(nId, "0,0,0,0,0,0", "turn");
    CPPUNIT_ASSERT_EQUAL(aBeforeTheCurve, aPathAsText());

    // An addition belongs to the step that adds a point, and a removal does not belong to a
    // move, so a change that mixes them up changes nothing.
    pDocument->setObjectPoints(nId, "+0,1,2835,1701", "move");
    CPPUNIT_ASSERT_EQUAL(aBeforeTheCurve, aPathAsText());
    pDocument->setObjectPoints(nId, "0,0,0,0,0,0;-0,1,2", "move");
    CPPUNIT_ASSERT_EQUAL(aBeforeTheCurve, aPathAsText());

    // A move is six numbers with the part 0, 1 or 2 and a finite place. Any other move is left
    // out. 1.5e308 twips are about 2.6e308 model units, more than a double holds.
    pDocument->setObjectPoints(nId, "0,1,7,100,100,0;0,1;0,1,0,100,100,0,0;0,1,0,1.5e308,0,0",
                               "move");
    CPPUNIT_ASSERT_EQUAL(aBeforeTheCurve, aPathAsText());

    // A corner point with two weights at a right angle becomes smooth when one weight is moved
    // with the continuity named: the other weight turns to lie on one line through the point.
    // Point 1 is at 1000 and 5000 model units, which are 567 and 2835 twips.
    pDocument->setObjectPoints(nId, "0,1,1,1134,2835,0;0,1,2,567,2268,0", "curve");
    CPPUNIT_ASSERT_EQUAL(basegfx::B2VectorContinuity::NONE, aPolygon().getContinuityInPoint(1));
    pDocument->setObjectPoints(nId, "0,1,2,567,2268,1", "continuity");
    CPPUNIT_ASSERT(basegfx::B2VectorContinuity::NONE != aPolygon().getContinuityInPoint(1));

    // A read-only view cannot change the path.
    KitHelper::setViewReadOnly(pDocument->getView(), true);
    pDocument->setObjectPoints(nId, "-0,0,0", "delete");
    CPPUNIT_ASSERT_EQUAL(sal_uInt32(3), aPolygon().count());
    KitHelper::setViewReadOnly(pDocument->getView(), false);
}

// The local cell cursor option belongs to the view that sets it.
void DesktopKitTest::testLocalCellCursorViewOption()
{
    COKitDocumentImpl* pDocument = loadDoc("search.ods");
    const int nView1 = pDocument->getView();
    SfxViewShell* pView1 = SfxViewShell::Current();
    CPPUNIT_ASSERT(pView1);
    const int nView2 = pDocument->createView();
    SfxViewShell* pView2 = SfxViewShell::Current();
    CPPUNIT_ASSERT(pView2);

    // Check that both views start with the option off.
    CPPUNIT_ASSERT(!pView1->isKitLocalCellCursor());
    CPPUNIT_ASSERT(!pView2->isKitLocalCellCursor());

    // Turn the option on for the first view alone.
    pDocument->setView(nView1);
    pDocument->setViewOption("localcellcursor", "true");
    CPPUNIT_ASSERT(pView1->isKitLocalCellCursor());
    CPPUNIT_ASSERT(!pView2->isKitLocalCellCursor());

    // Turn it on for the second view, then off for the first.
    pDocument->setView(nView2);
    pDocument->setViewOption("localcellcursor", "true");
    pDocument->setView(nView1);
    pDocument->setViewOption("localcellcursor", "false");
    CPPUNIT_ASSERT(!pView1->isKitLocalCellCursor());
    CPPUNIT_ASSERT(pView2->isKitLocalCellCursor());
}

void DesktopKitTest::testConvertObjects()
{
    // A rectangle converted by its id becomes a path that keeps the id, and a placeholder that
    // the layout of the slide places is not converted.
    COKitDocumentImpl* pDocument = loadDoc("2slides.odp");
    pDocument->initializeForRendering("{}");
    SdrPageView* pPageView = nullptr;
    SdrObject* pTitle = firstObjectOfThePage(pPageView);
    SdrPage* pPage = pPageView->GetPage();

    rtl::Reference<SdrRectObj> pRect = new SdrRectObj(pPage->getSdrModelFromSdrPage(),
                                                      tools::Rectangle(1000, 1000, 5000, 5000));
    pPage->InsertObject(pRect.get());
    const size_t nPlace = pRect->GetOrdNum();
    const sal_uInt64 nRectId = pRect->GetUniqueID();
    const OString aRectId(OString::number(nRectId));
    const OString aBoth(aRectId + "," + OString::number(pTitle->GetUniqueID()));

    // The title follows the layout of the slide, as a placeholder does until someone moves it. The
    // page of a slide is also the object that places its placeholders [-loplugin:crosscast]:
    pTitle->SetUserCall(dynamic_cast<SdrObjUserCall*>(pPage));
    CPPUNIT_ASSERT(pPage->IsPlacedByTheLayout(*pTitle));

    // Another name, or a list that names the placeholder, leaves every object as it is.
    pDocument->convertObjects(aRectId.getStr(), "bezier");
    CPPUNIT_ASSERT_EQUAL(static_cast<SdrObject*>(pRect.get()), pPage->GetObj(nPlace));
    pDocument->convertObjects(aBoth.getStr(), "curve");
    CPPUNIT_ASSERT_EQUAL(static_cast<SdrObject*>(pRect.get()), pPage->GetObj(nPlace));
    CPPUNIT_ASSERT_EQUAL(pTitle, pPage->GetObj(0));

    // A read-only view converts nothing.
    KitHelper::setViewReadOnly(pDocument->getView(), true);
    pDocument->convertObjects(aRectId.getStr(), "curve");
    CPPUNIT_ASSERT_EQUAL(static_cast<SdrObject*>(pRect.get()), pPage->GetObj(nPlace));
    KitHelper::setViewReadOnly(pDocument->getView(), false);

    // The rectangle becomes a path in its place, and the page knows the path by its id.
    pDocument->convertObjects(aRectId.getStr(), "editable");
    auto* pPath = dynamic_cast<SdrPathObj*>(pPage->GetObj(nPlace));
    CPPUNIT_ASSERT(pPath);
    CPPUNIT_ASSERT_EQUAL(nRectId, pPath->GetUniqueID());
    CPPUNIT_ASSERT_EQUAL(static_cast<SdrObject*>(pPath), pPage->FindObjectByUniqueID(nRectId));
}

namespace
{
// Types "Hello" into a text edit of the object, and selects the object by its id. Checks that the
// edit ended with the object selected and the text of the edit kept.
void selectTheEditedObject(COKitDocumentImpl* pDocument, SdrPageView* pPageView, SdrObject* pObject)
{
    SdrView* pView = SfxViewShell::Current()->GetDrawView();
    auto* pTextObject = DynCastSdrTextObj(pObject);
    CPPUNIT_ASSERT(pTextObject);

    pView->MarkObj(pObject, pPageView);
    pView->SdrBeginTextEdit(pObject);
    CPPUNIT_ASSERT(pView->IsTextEdit());
    pView->GetTextEditOutlinerView()->InsertText(u"Hello"_ustr);
    const OUString aEditedText = pView->GetTextEditOutlinerView()->GetOutliner().GetText(0);
    CPPUNIT_ASSERT(aEditedText.indexOf("Hello") >= 0);

    pDocument->selectObjects(OString::number(pObject->GetUniqueID()).getStr());
    CPPUNIT_ASSERT(!pView->IsTextEdit());
    const SdrMarkList& rMarkList = pView->GetMarkedObjectList();
    CPPUNIT_ASSERT_EQUAL(size_t(1), rMarkList.GetMarkCount());
    CPPUNIT_ASSERT_EQUAL(pObject, rMarkList.GetMark(0)->GetMarkedSdrObj());
    CPPUNIT_ASSERT(pTextObject->GetOutlinerParaObject());
    CPPUNIT_ASSERT_EQUAL(aEditedText,
                         pTextObject->GetOutlinerParaObject()->GetTextObject().GetText(0));
}
}

void DesktopKitTest::testSelectObjectsEndsTheTextEdit()
{
    // Selecting objects ends the text edit of the view and keeps its text, both when the edited
    // object is selected and when nothing is.
    COKitDocumentImpl* pDocument = loadDoc("2slides.odp");
    pDocument->initializeForRendering("{}");
    SdrPageView* pPageView = nullptr;
    SdrObject* pTitle = firstObjectOfThePage(pPageView);
    selectTheEditedObject(pDocument, pPageView, pTitle);

    SdrView* pView = SfxViewShell::Current()->GetDrawView();
    pView->SdrBeginTextEdit(pTitle);
    CPPUNIT_ASSERT(pView->IsTextEdit());
    pDocument->selectObjects("");
    CPPUNIT_ASSERT(!pView->IsTextEdit());
    CPPUNIT_ASSERT_EQUAL(size_t(0), pView->GetMarkedObjectList().GetMarkCount());
}

void DesktopKitTest::testSelectObjectsEndsTheTextEditInCalc()
{
    // On a sheet too, selecting objects ends the text edit of the view and keeps its text.
    COKitDocumentImpl* pDocument = loadDoc("search.ods");
    pDocument->initializeForRendering("{}");
    uno::Reference<drawing::XDrawPagesSupplier> xPagesSupplier(pDocument->mxComponent,
                                                               uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPage> xPage(xPagesSupplier->getDrawPages()->getByIndex(0),
                                             uno::UNO_QUERY_THROW);
    uno::Reference<lang::XMultiServiceFactory> xFactory(pDocument->mxComponent,
                                                        uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XShape> xText(
        xFactory->createInstance(u"com.sun.star.drawing.TextShape"_ustr), uno::UNO_QUERY_THROW);
    xText->setSize(awt::Size(4000, 1000));
    xPage->add(xText);

    SdrPageView* pPageView = nullptr;
    SdrObject* pObject = firstObjectOfThePage(pPageView);
    selectTheEditedObject(pDocument, pPageView, pObject);
}

void DesktopKitTest::testDeleteObjects()
{
    // Objects deleted by their ids go as one undo step, whatever the view has selected, and a
    // group goes with its last members.
    COKitDocumentImpl* pDocument = loadDoc("2slides.odp");
    pDocument->initializeForRendering("{}");
    SdrPageView* pPageView = nullptr;
    SdrObject* pTitle = firstObjectOfThePage(pPageView);
    SdrPage* pPage = pPageView->GetPage();
    SdrModel& rModel = pPage->getSdrModelFromSdrPage();
    SdrView* pView = SfxViewShell::Current()->GetDrawView();
    SfxUndoManager* pUndoManager = rModel.GetSdrUndoManager();
    CPPUNIT_ASSERT(pUndoManager);

    rtl::Reference<SdrRectObj> pFirst
        = new SdrRectObj(rModel, tools::Rectangle(1000, 1000, 2000, 2000));
    rtl::Reference<SdrRectObj> pSecond
        = new SdrRectObj(rModel, tools::Rectangle(3000, 1000, 4000, 2000));
    rtl::Reference<SdrRectObj> pLeftMember
        = new SdrRectObj(rModel, tools::Rectangle(1000, 3000, 2000, 4000));
    rtl::Reference<SdrRectObj> pRightMember
        = new SdrRectObj(rModel, tools::Rectangle(3000, 3000, 4000, 4000));
    rtl::Reference<SdrObjGroup> pGroup = new SdrObjGroup(rModel);
    pGroup->GetSubList()->InsertObject(pLeftMember.get());
    pGroup->GetSubList()->InsertObject(pRightMember.get());
    pPage->InsertObject(pFirst.get());
    pPage->InsertObject(pSecond.get());
    pPage->InsertObject(pGroup.get());
    const size_t nObjects = pPage->GetObjCount();
    const OString aFirstId(OString::number(pFirst->GetUniqueID()));
    const sal_uInt64 nGroupId = pGroup->GetUniqueID();
    const OString aMembers(OString::number(pLeftMember->GetUniqueID()) + ","
                           + OString::number(pRightMember->GetUniqueID()));

    // The second rectangle is the one selected.
    pView->UnmarkAllObj();
    pView->MarkObj(pSecond.get(), pPageView);

    // A read-only view deletes nothing, and neither does a list that names a placeholder that the
    // layout of the slide places. The page of a slide is also the object that places its
    // placeholders [-loplugin:crosscast]:
    pTitle->SetUserCall(dynamic_cast<SdrObjUserCall*>(pPage));
    KitHelper::setViewReadOnly(pDocument->getView(), true);
    CPPUNIT_ASSERT(!pDocument->deleteObjects(aFirstId.getStr()));
    KitHelper::setViewReadOnly(pDocument->getView(), false);
    const OString aWithTheTitle(aFirstId + "," + OString::number(pTitle->GetUniqueID()));
    CPPUNIT_ASSERT(!pDocument->deleteObjects(aWithTheTitle.getStr()));
    CPPUNIT_ASSERT_EQUAL(nObjects, pPage->GetObjCount());

    // The first rectangle goes, and the second one stays selected.
    const size_t nUndoSteps(pUndoManager->GetUndoActionCount());
    CPPUNIT_ASSERT(pDocument->deleteObjects(aFirstId.getStr()));
    CPPUNIT_ASSERT_EQUAL(nObjects - 1, pPage->GetObjCount());
    CPPUNIT_ASSERT(!pFirst->IsInserted());
    CPPUNIT_ASSERT_EQUAL(size_t(1), pView->GetMarkedObjectList().GetMarkCount());
    CPPUNIT_ASSERT_EQUAL(static_cast<SdrObject*>(pSecond.get()),
                         pView->GetMarkedObjectList().GetMark(0)->GetMarkedSdrObj());

    // Deleting both members of the group deletes the group too, in the same undo step.
    CPPUNIT_ASSERT(pDocument->deleteObjects(aMembers.getStr()));
    CPPUNIT_ASSERT_EQUAL(nObjects - 2, pPage->GetObjCount());
    CPPUNIT_ASSERT(!pPage->FindObjectByUniqueID(nGroupId));
    CPPUNIT_ASSERT_EQUAL(nUndoSteps + 2, pUndoManager->GetUndoActionCount());

    // One undo brings the group back with both its members.
    pUndoManager->Undo();
    SdrObject* pBack = pPage->FindObjectByUniqueID(nGroupId);
    CPPUNIT_ASSERT(pBack);
    CPPUNIT_ASSERT_EQUAL(size_t(2), pBack->GetSubList()->GetObjCount());
}

void DesktopKitTest::testObjectGluePointCommands()
{
    // The commands for the points a connector ties to name a point by its glue id, which stays
    // with the point whatever other points are added or taken away.
    COKitDocumentImpl* pDocument = loadDoc("2slides.odp");
    pDocument->initializeForRendering("{}");
    SdrPageView* pPageView = nullptr;
    firstObjectOfThePage(pPageView);
    SdrPage* pPage = pPageView->GetPage();

    rtl::Reference<SdrRectObj> pRect = new SdrRectObj(pPage->getSdrModelFromSdrPage(),
                                                      tools::Rectangle(1000, 1000, 5000, 5000));
    pPage->InsertObject(pRect.get());
    const unsigned long long nId = pRect->GetUniqueID();
    const auto aPlaceOf = [&pRect](int nGlueId) {
        const SdrGluePointList* pGluePoints = pRect->GetGluePointList();
        return pGluePoints ? pGluePoints->FindGluePoint(static_cast<sal_uInt16>(nGlueId))
                           : sal_uInt16(SDRGLUEPOINT_NOTFOUND);
    };
    const auto aCount = [&pRect]() {
        const SdrGluePointList* pGluePoints = pRect->GetGluePointList();
        return pGluePoints ? pGluePoints->GetCount() : sal_uInt16(0);
    };

    // A new point keeps the glue id it is given. A glue id that another point has, 0, or the
    // highest one a list can hold adds nothing.
    pDocument->insertObjectGluePoint(nId, 5, 0.5, 0.5);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(1), aCount());
    CPPUNIT_ASSERT(aPlaceOf(5) != SDRGLUEPOINT_NOTFOUND);
    pDocument->insertObjectGluePoint(nId, 5, 0.25, 0.25);
    pDocument->insertObjectGluePoint(nId, 0, 0.25, 0.25);
    pDocument->insertObjectGluePoint(nId, 65535, 0.25, 0.25);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(1), aCount());

    // A point with a lower glue id comes before it in the list, and the point of glue id 5 is
    // still the one the commands change.
    pDocument->insertObjectGluePoint(nId, 2, 0.25, 0.25);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2), aCount());
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(0), aPlaceOf(2));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(1), aPlaceOf(5));
    pDocument->setObjectGluePointWayOut(nId, 5, "left");
    CPPUNIT_ASSERT_EQUAL(static_cast<int>(SdrEscapeDirection::LEFT),
                         static_cast<int>((*pRect->GetGluePointList())[aPlaceOf(5)].GetEscDir()));
    CPPUNIT_ASSERT_EQUAL(static_cast<int>(SdrEscapeDirection::SMART),
                         static_cast<int>((*pRect->GetGluePointList())[aPlaceOf(2)].GetEscDir()));
    pDocument->setObjectGluePointAnchor(nId, 5, "top-left");
    CPPUNIT_ASSERT(!(*pRect->GetGluePointList())[aPlaceOf(5)].IsPercent());
    CPPUNIT_ASSERT((*pRect->GetGluePointList())[aPlaceOf(2)].IsPercent());

    // Taking the point of glue id 2 away leaves the one of glue id 5, and a glue id no point has
    // takes nothing away.
    pDocument->deleteObjectGluePoint(nId, 7);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2), aCount());
    pDocument->deleteObjectGluePoint(nId, 2);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(1), aCount());
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(0), aPlaceOf(5));
    CPPUNIT_ASSERT_EQUAL(static_cast<int>(SdrEscapeDirection::LEFT),
                         static_cast<int>((*pRect->GetGluePointList())[aPlaceOf(5)].GetEscDir()));
}

CPPUNIT_TEST_SUITE_REGISTRATION(DesktopKitTest);

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
