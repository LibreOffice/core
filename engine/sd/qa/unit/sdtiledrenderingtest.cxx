/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <sdtiledrenderingtest.hxx>

#include <comphelper/configuration.hxx>
#include <comphelper/kit.hxx>
#include <comphelper/string.hxx>
#include <sfx2/kit/helper.hxx>
#include <COKit/COKit.hxx>
#include <o3tl/string_view.hxx>
#include <osl/process.h>
#include <officecfg/Office/Impress.hxx>

#include <drawdoc.hxx>
#include <unomodel.hxx>

#include <libxml/xmlwriter.h>

using namespace css;

namespace
{
/** The first node named aName at any depth under rTree, or null when there is none. */
const boost::property_tree::ptree* findNode(const boost::property_tree::ptree& rTree,
                                            std::string_view aName)
{
    for (const auto& rChild : rTree)
    {
        if (rChild.first == aName)
            return &rChild.second;

        if (const boost::property_tree::ptree* pFound = findNode(rChild.second, aName))
            return pFound;
    }

    return nullptr;
}
}

SdTiledRenderingTest::SdTiledRenderingTest()
    : UnoApiXmlTest(u"/sd/qa/unit/tiledrendering/data/"_ustr)
    , m_bFound(true)
    , m_nPart(0)
    , m_nSelectionBeforeSearchResult(0)
    , m_nSelectionAfterSearchResult(0)
    , m_nSearchResultCount(0)
    , m_pXmlBuffer(nullptr)
    , m_callbackWrapper(&callback, this)
{
}

void SdTiledRenderingTest::setUp()
{
    UnoApiXmlTest::setUp();

    // prevent showing warning message box
    osl_setEnvironment(u"OOX_NO_SMARTART_WARNING"_ustr.pData, u"1"_ustr.pData);
    comphelper::COKit::setActive(true);

    // The notes pane remembers in the configuration whether it is open, and the tests run in one
    // process. Each test starts with the notes pane closed, whatever an earlier test left.
    auto xChanges = comphelper::ConfigurationChanges::create();
    officecfg::Office::Impress::MultiPaneGUI::NotesPane::Visible::ImpressView::set(false, xChanges);
    officecfg::Office::Impress::MultiPaneGUI::NotesPane::Visible::OutlineView::set(false, xChanges);
    officecfg::Office::Impress::MultiPaneGUI::NotesPane::Visible::NotesView::set(false, xChanges);
    xChanges->commit();
}

void SdTiledRenderingTest::tearDown()
{
    if (m_pXmlBuffer)
        xmlBufferFree(m_pXmlBuffer);

    m_callbackWrapper.clear();

    UnoApiXmlTest::tearDown();
}

SdXImpressDocument*
SdTiledRenderingTest::createDoc(const char* pName,
                                const cpo::uno::Sequence<beans::PropertyValue>& rArguments)
{
    loadFromFile(OUString::createFromAscii(pName));
    SdXImpressDocument* pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    pImpressDocument->initializeForTiledRendering(rArguments);
    return pImpressDocument;
}

void SdTiledRenderingTest::setupCOKitViewCallback(SfxViewShell& rViewShell)
{
    rViewShell.setCOKitViewCallback(&m_callbackWrapper);
    m_callbackWrapper.setKitViewId(KitHelper::getView(rViewShell));
}

void SdTiledRenderingTest::callback(COKitCallbackType eType, const char* pPayload, void* pData)
{
    static_cast<SdTiledRenderingTest*>(pData)->callbackImpl(eType, pPayload);
}

namespace
{
std::vector<OUString> lcl_convertSeparated(std::u16string_view rString, sal_Unicode nSeparator)
{
    std::vector<OUString> aRet;

    sal_Int32 nIndex = 0;
    do
    {
        OUString aToken(o3tl::trim(o3tl::getToken(rString, 0, nSeparator, nIndex)));
        if (!aToken.isEmpty())
            aRet.push_back(aToken);
    } while (nIndex >= 0);

    return aRet;
}

void lcl_convertRectangle(std::u16string_view rString, ::tools::Rectangle& rRectangle)
{
    cpo::uno::Sequence<OUString> aSeq = comphelper::string::convertCommaSeparated(rString);
    CPPUNIT_ASSERT(aSeq.getLength() >= 4);
    rRectangle.SetLeft(aSeq[0].toInt32());
    rRectangle.SetTop(aSeq[1].toInt32());
    rRectangle.setWidth(aSeq[2].toInt32());
    rRectangle.setHeight(aSeq[3].toInt32());
}
}

void SdTiledRenderingTest::callbackImpl(COKitCallbackType eType, const char* pPayload)
{
    switch (eType)
    {
        case COKitCallbackType::INVALIDATE_TILES:
        {
            OUString aPayload = OUString::createFromAscii(pPayload);
            if (!aPayload.startsWith("EMPTY") && m_aInvalidation.IsEmpty())
                lcl_convertRectangle(aPayload, m_aInvalidation);
        }
        break;
        case COKitCallbackType::TEXT_SELECTION:
        {
            OUString aPayload = OUString::createFromAscii(pPayload);
            m_aSelection.clear();
            for (const OUString& rString : lcl_convertSeparated(aPayload, u';'))
            {
                ::tools::Rectangle aRectangle;
                lcl_convertRectangle(rString, aRectangle);
                m_aSelection.push_back(aRectangle);
            }
            if (m_aSearchResultSelection.empty())
                ++m_nSelectionBeforeSearchResult;
            else
                ++m_nSelectionAfterSearchResult;
        }
        break;
        case COKitCallbackType::SEARCH_NOT_FOUND:
        {
            m_bFound = false;
        }
        break;
        case COKitCallbackType::DOCUMENT_SIZE_CHANGED:
        {
            m_aDocumentSizeCondition.set();
        }
        break;
        case COKitCallbackType::SET_PART:
        {
            OUString aPayload = OUString::createFromAscii(pPayload);
            m_nPart = aPayload.toInt32();
        }
        break;
        case COKitCallbackType::SEARCH_RESULT_SELECTION:
        {
            m_nSearchResultCount++;
            m_aSearchResultSelection.clear();
            m_aSearchResultPart.clear();
            boost::property_tree::ptree aTree;
            std::stringstream aStream(pPayload);
            boost::property_tree::read_json(aStream, aTree);
            for (const boost::property_tree::ptree::value_type& rValue :
                 aTree.get_child("searchResultSelection"))
            {
                m_aSearchResultSelection.emplace_back(
                    rValue.second.get<std::string>("rectangles").c_str());
                m_aSearchResultPart.push_back(
                    std::atoi(rValue.second.get<std::string>("part").c_str()));
            }
        }
        break;
        default:
        break;
    }
}

xmlDocUniquePtr SdTiledRenderingTest::parseXmlDump()
{
    if (m_pXmlBuffer)
        xmlBufferFree(m_pXmlBuffer);

    // Create the xml writer.
    m_pXmlBuffer = xmlBufferCreate();
    xmlTextWriterPtr pXmlWriter = xmlNewTextWriterMemory(m_pXmlBuffer, 0);
    (void)xmlTextWriterStartDocument(pXmlWriter, nullptr, nullptr, nullptr);

    // Create the dump.
    SdXImpressDocument* pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    pImpressDocument->GetDoc()->dumpAsXml(pXmlWriter);

    // Delete the xml writer.
    (void)xmlTextWriterEndDocument(pXmlWriter);
    xmlFreeTextWriter(pXmlWriter);

    auto pCharBuffer = xmlBufferContent(m_pXmlBuffer);
    SAL_INFO("test", "SdTiledRenderingTest::parseXmlDump: pCharBuffer is '" << pCharBuffer << "'");
    return xmlDocUniquePtr(xmlParseDoc(pCharBuffer));
}

SdTestViewCallback::SdTestViewCallback()
    : m_bGraphicSelectionInvalidated(false)
    , m_bGraphicViewSelectionInvalidated(false)
    , m_nPart(0)
    , m_bCursorVisibleChanged(false)
    , m_bCursorVisible(false)
    , m_bViewLock(false)
    , m_nViewLockChanged(0)
    , m_nTextEditLockedViewId(-1)
    , m_bTilesInvalidated(false)
    , m_bViewSelectionSet(false)
    , m_callbackWrapper(&callback, this)
    , invalidatedAll(false)
    , editModeOfInvalidation(0)
    , partOfInvalidation(0)
{
    mpViewShell = SfxViewShell::Current();
    mpViewShell->setCOKitViewCallback(&m_callbackWrapper);
    mnView = KitHelper::getCurrentView();
    m_callbackWrapper.setKitViewId(mnView);
}

SdTestViewCallback::~SdTestViewCallback()
{
    KitHelper::setView(mnView);
    mpViewShell->setCOKitViewCallback(nullptr);
}

void SdTestViewCallback::callback(COKitCallbackType eType, const char* pPayload, void* pData)
{
    static_cast<SdTestViewCallback*>(pData)->callbackImpl(eType, pPayload);
}

void SdTestViewCallback::callbackImpl(COKitCallbackType eType, const char* pPayload)
{
    m_aCallbacks.emplace_back(eType, OString(pPayload));
    switch (eType)
    {
        case COKitCallbackType::INVALIDATE_TILES:
        {
            m_bTilesInvalidated = true;
            OString text(pPayload);
            if (!text.startsWith("EMPTY"))
            {
                cpo::uno::Sequence<OUString> aSeq = comphelper::string::convertCommaSeparated(
                    OUString::createFromAscii(pPayload));
                CPPUNIT_ASSERT(aSeq.getLength() >= 4);
                tools::Rectangle aInvalidationRect;
                aInvalidationRect.SetLeft(aSeq[0].toInt32());
                aInvalidationRect.SetTop(aSeq[1].toInt32());
                aInvalidationRect.setWidth(aSeq[2].toInt32());
                aInvalidationRect.setHeight(aSeq[3].toInt32());
                m_aInvalidations.push_back(aInvalidationRect);
                if (aSeq.getLength() >= 5)
                    m_aInvalidationParts.push_back(aSeq[4].toInt32());
            }
            else
            {
                // The payload is "EMPTY, <part>, <mode>".
                cpo::uno::Sequence<OUString> aSeq = comphelper::string::convertCommaSeparated(
                    OUString::createFromAscii(pPayload));
                if (aSeq.getLength() >= 3)
                    m_aWholePartInvalidations.emplace_back(aSeq[1].toInt32(),
                                                           aSeq[2].toInt32());
                editModeOfInvalidation = mpViewShell->getEditMode();
                partOfInvalidation = mpViewShell->getPart();
                invalidatedAll = true;
            }
        }
        break;
        case COKitCallbackType::GRAPHIC_SELECTION:
        {
            m_bGraphicSelectionInvalidated = true;
            m_ShapeSelection = OString(pPayload);
        }
        break;
        case COKitCallbackType::TEXT_SELECTION:
        {
            m_aTextSelections.push_back(OString(pPayload));
        }
        break;
        case COKitCallbackType::SHAPE_DRAG_PREVIEW:
        {
            m_ShapeDragPreview = OString(pPayload);
        }
        break;
        case COKitCallbackType::GRAPHIC_VIEW_SELECTION:
        {
            std::stringstream aStream(pPayload);
            boost::property_tree::ptree aTree;
            boost::property_tree::read_json(aStream, aTree);
            // The payload names the part by its identifier, the page's GUID.
            if (aTree.get_child("part").get_value<std::string>()
                == mpViewShell->getPartId().getStr())
                // Ignore callbacks which are for a different part.
                m_bGraphicViewSelectionInvalidated = true;
        }
        break;
        case COKitCallbackType::CURSOR_VISIBLE:
        {
            m_bCursorVisibleChanged = true;
            m_bCursorVisible = (std::string_view("true") == pPayload);
        }
        break;
        case COKitCallbackType::VIEW_LOCK:
        {
            std::stringstream aStream(pPayload);
            boost::property_tree::ptree aTree;
            boost::property_tree::read_json(aStream, aTree);
            m_bViewLock = aTree.get_child("rectangle").get_value<std::string>() != "EMPTY";
            if (aTree.get<bool>("changed", false))
                ++m_nViewLockChanged;
        }
        break;
        case COKitCallbackType::INVALIDATE_VIEW_CURSOR:
        {
            std::stringstream aStream(pPayload);
            boost::property_tree::ptree aTree;
            boost::property_tree::read_json(aStream, aTree);
            int nViewId = aTree.get_child("viewId").get_value<int>();
            m_aViewCursorInvalidations[nViewId] = true;
        }
        break;
        case COKitCallbackType::VIEW_CURSOR_VISIBLE:
        {
            std::stringstream aStream(pPayload);
            boost::property_tree::ptree aTree;
            boost::property_tree::read_json(aStream, aTree);
            const int nViewId = aTree.get_child("viewId").get_value<int>();
            m_aViewCursorVisibilities[nViewId] = std::string_view("true") == pPayload;
        }
        break;
        case COKitCallbackType::TEXT_VIEW_SELECTION:
        {
            m_bViewSelectionSet = true;
        }
        break;
        case COKitCallbackType::SLIDE_LINKS_CHANGED:
            ++m_nSlideLinksChanged;
            break;
        case COKitCallbackType::PRESENTATION_INFO:
            ++m_nPresentationInfoChanged;
            break;
        case COKitCallbackType::COMMENT:
        {
            m_aCommentCallbackResult.clear();
            std::stringstream aStream(pPayload);
            boost::property_tree::read_json(aStream, m_aCommentCallbackResult);
            m_aCommentCallbackResult = m_aCommentCallbackResult.get_child("comment");
        }
        break;
        case COKitCallbackType::STATE_CHANGED:
        {
            std::stringstream aStream(pPayload);
            if (!aStream.str().starts_with("{"))
            {
                m_aStateChanged.push_back(aStream.str());
                break;
            }

            boost::property_tree::ptree aTree;
            boost::property_tree::read_json(aStream, aTree);
            auto it = aTree.find("commandName");
            if (it == aTree.not_found())
            {
                break;
            }

            std::string aCommandName = it->second.get_value<std::string>();
            m_aStateChanges[aCommandName] = aTree;
            if (aCommandName == ".uno:TextEditLocked")
            {
                m_nTextEditLockedViewId = aTree.get_child("state.viewId").get_value<int>();
                m_aTextEditLockedReason = aTree.get_child("state.reason").get_value<std::string>();
            }
        }
        break;
        case COKitCallbackType::DOCUMENT_SIZE_CHANGED:
        {
            ++m_nDocumentSizeChanged;
        }
        break;
        case COKitCallbackType::JSDIALOG:
        {
            std::stringstream aStream(pPayload);
            boost::property_tree::ptree aTree;
            boost::property_tree::read_json(aStream, aTree);
            m_aJSDialogMessages.push_back(aTree);
            auto itKitWindowId = aTree.find("kitWindowId");
            auto itDialogId = aTree.find("id");
            if (itKitWindowId != aTree.not_found() && itDialogId != aTree.not_found())
                m_aJSDialogWindowIds[itDialogId->second.get_value<std::string>()]
                    = itKitWindowId->second.get_value<std::string>();

            // The notes pane sends the whole text of the notes it shows, as paragraphs.
            if (aTree.get("jsontype", std::string()) == "notespanel")
            {
                if (const boost::property_tree::ptree* pParagraphs = findNode(aTree, "paragraphs"))
                {
                    m_aNotesPanelText.clear();
                    bool bFirst = true;
                    for (const auto& rParagraph : *pParagraphs)
                    {
                        if (!bFirst)
                            m_aNotesPanelText += "\n";

                        bFirst = false;
                        m_aNotesPanelText += rParagraph.second.get("text", std::string());
                    }
                }
            }

            auto itData = aTree.find("data");
            if (itData == aTree.not_found())
                break;

            auto itControlId = itData->second.find("control_id");
            auto itActionType = itData->second.find("action_type");
            if (itControlId == itData->second.not_found() || itActionType == itData->second.not_found())
                break;

            m_aJSDialogActions.emplace_back(itControlId->second.get_value<std::string>(),
                                            itActionType->second.get_value<std::string>());
            if (itActionType->second.get_value<std::string>() == "select")
                ++m_aJSDialogSelectCounts[itControlId->second.get_value<std::string>()];
        }
        break;
        case COKitCallbackType::UNO_COMMAND_RESULT:
        {
            std::stringstream aStream(pPayload);
            if (!aStream.str().starts_with("{"))
                break;

            boost::property_tree::ptree aTree;
            boost::property_tree::read_json(aStream, aTree);
            m_aCommandResults.push_back(aTree);
        }
        break;
        case COKitCallbackType::HYPERLINK_CLICKED:
        {
            m_aHyperlinkClicked = OString(pPayload);
        }
        break;
        case COKitCallbackType::A11Y_FOCUS_CHANGED:
        {
            m_aA11yFocusedParagraph.clear();
            std::stringstream aStream(pPayload);
            boost::property_tree::read_json(aStream, m_aA11yFocusedParagraph);
        }
        break;
        default:
        break;
    }
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
