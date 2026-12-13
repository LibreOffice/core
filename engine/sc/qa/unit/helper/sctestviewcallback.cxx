/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "sctestviewcallback.hxx"

#include <boost/property_tree/json_parser.hpp>

#include <COKit/COKit.hxx>
#include <comphelper/kit.hxx>
#include <comphelper/string.hxx>
#include <test/unoapixml_test.hxx>
#include <sfx2/viewsh.hxx>
#include <sfx2/kit/helper.hxx>

using namespace com::sun::star;

void ScTestEditCursorMessage::clear()
{
    m_aRelRect.SetEmpty();
    m_aRefPoint = Point(-1, -1);
}

bool ScTestEditCursorMessage::empty()
{
    return m_aRelRect.IsEmpty() && m_aRefPoint.X() == -1 && m_aRefPoint.Y() == -1;
}

void ScTestEditCursorMessage::parseMessage(const char* pMessage)
{
    clear();
    if (!pMessage
        || !comphelper::COKit::isCompatFlagSet(comphelper::COKit::Compat::scPrintTwipsMsgs))
        return;

    std::stringstream aStream(pMessage);
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    std::string aVal;
    boost::property_tree::ptree::const_assoc_iterator it = aTree.find("refpoint");
    if (it != aTree.not_found())
        aVal = aTree.get_child("refpoint").get_value<std::string>();
    else
        return; // happens in testTextBoxInsert test

    cpo::uno::Sequence<OUString> aSeq
        = comphelper::string::convertCommaSeparated(OUString::createFromAscii(aVal));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), aSeq.getLength());
    m_aRefPoint.setX(aSeq[0].toInt32());
    m_aRefPoint.setY(aSeq[1].toInt32());

    aVal = aTree.get_child("relrect").get_value<std::string>();
    aSeq = comphelper::string::convertCommaSeparated(OUString::createFromAscii(aVal));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(4), aSeq.getLength());
    m_aRelRect.SetLeft(aSeq[0].toInt32());
    m_aRelRect.SetTop(aSeq[1].toInt32());
    m_aRelRect.setWidth(aSeq[2].toInt32());
    m_aRelRect.setHeight(aSeq[3].toInt32());
}

tools::Rectangle ScTestEditCursorMessage::getBounds()
{
    tools::Rectangle aBounds = m_aRelRect;
    aBounds.Move(m_aRefPoint.X(), m_aRefPoint.Y());
    return aBounds;
}

void ScTestTextSelectionMessage::clear()
{
    m_aRefPoint.setX(0);
    m_aRefPoint.setY(0);
    m_aRelRects.clear();
}

bool ScTestTextSelectionMessage::empty() { return m_aRelRects.empty(); }

void ScTestTextSelectionMessage::parseMessage(const char* pMessage)
{
    clear();
    if (!pMessage)
        return;

    std::string aStr(pMessage);
    if (aStr.find(",") == std::string::npos)
        return;

    size_t nRefDelimStart = aStr.find("::");
    std::string aRectListString
        = (nRefDelimStart == std::string::npos) ? aStr : aStr.substr(0, nRefDelimStart);
    std::string aRefPointString
        = (nRefDelimStart == std::string::npos)
              ? std::string("0, 0")
              : aStr.substr(nRefDelimStart + 2, aStr.length() - 2 - nRefDelimStart);
    cpo::uno::Sequence<OUString> aSeq
        = comphelper::string::convertCommaSeparated(OUString::createFromAscii(aRefPointString));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), aSeq.getLength());
    m_aRefPoint.setX(aSeq[0].toInt32());
    m_aRefPoint.setY(aSeq[1].toInt32());

    // The rectangles are separated by a semicolon, and the last one is followed by the end of
    // the string, so every piece up to and including the one that ends the string is taken.
    size_t nStart = 0;
    while (nStart <= aRectListString.length())
    {
        size_t nEnd = aRectListString.find(";", nStart);
        if (nEnd == std::string::npos)
            nEnd = aRectListString.length();

        std::string aRectString = aRectListString.substr(nStart, nEnd - nStart);
        aSeq = comphelper::string::convertCommaSeparated(OUString::createFromAscii(aRectString));
        CPPUNIT_ASSERT_EQUAL(sal_Int32(4), aSeq.getLength());
        tools::Rectangle aRect;
        aRect.SetLeft(aSeq[0].toInt32());
        aRect.SetTop(aSeq[1].toInt32());
        aRect.setWidth(aSeq[2].toInt32());
        aRect.setHeight(aSeq[3].toInt32());

        m_aRelRects.push_back(aRect);

        nStart = nEnd + 1;
    }
}

tools::Rectangle ScTestTextSelectionMessage::getBounds(size_t nIndex)
{
    if (nIndex >= m_aRelRects.size())
        return tools::Rectangle();

    tools::Rectangle aBounds = m_aRelRects[nIndex];
    aBounds.Move(m_aRefPoint.X(), m_aRefPoint.Y());
    return aBounds;
}

ScTestViewCallback::ScTestViewCallback(bool bDeleteListenerOnDestruct)
    : m_bOwnCursorInvalidated(false)
    , m_bViewCursorInvalidated(false)
    , m_textCursorVisible(false)
    , m_bTextViewSelectionInvalidated(false)
    , m_bGraphicSelection(false)
    , m_bGraphicViewSelection(false)
    , m_bFullInvalidateTiles(false)
    , m_bInvalidateTiles(false)
    , m_bViewLock(false)
    , m_nViewLockCount(0)
    , m_callbackWrapper(&callback, this)
{
    mpViewShell = SfxViewShell::Current();
    mpViewShell->setCOKitViewCallback(&m_callbackWrapper);
    mnView = KitHelper::getCurrentView();
    m_callbackWrapper.setKitViewId(mnView);
    if (!bDeleteListenerOnDestruct)
        mpViewShell = nullptr;
}

ScTestViewCallback::~ScTestViewCallback()
{
    if (mpViewShell)
    {
        KitHelper::setView(mnView);
        mpViewShell->setCOKitViewCallback(nullptr);
    }
}

void ScTestViewCallback::callback(COKitCallbackType eType, const char* pPayload, void* pData)
{
    static_cast<ScTestViewCallback*>(pData)->callbackImpl(eType, pPayload);
}

void ScTestViewCallback::callbackImpl(COKitCallbackType eType, const char* pPayload)
{
    switch (eType)
    {
        case COKitCallbackType::VIEW_CURSOR_VISIBLE:
        {
            boost::property_tree::ptree aTree;
            std::stringstream aStream(pPayload);
            boost::property_tree::read_json(aStream, aTree);
            m_textCursorVisible = aTree.get_child("visible").get_value<std::string>() == "true";
        }
        break;
        case COKitCallbackType::CELL_CURSOR:
        {
            m_bOwnCursorInvalidated = true;
            cpo::uno::Sequence<OUString> aSeq
                = comphelper::string::convertCommaSeparated(OUString::createFromAscii(pPayload));
            m_aCellCursorBounds = tools::Rectangle();
            if (aSeq.getLength() == 6)
            {
                m_aCellCursorBounds.SetLeft(aSeq[0].toInt32());
                m_aCellCursorBounds.SetTop(aSeq[1].toInt32());
                m_aCellCursorBounds.setWidth(aSeq[2].toInt32());
                m_aCellCursorBounds.setHeight(aSeq[3].toInt32());
            }
        }
        break;
        case COKitCallbackType::CELL_VIEW_CURSOR:
        {
            m_bViewCursorInvalidated = true;
        }
        break;
        case COKitCallbackType::TEXT_VIEW_SELECTION:
        {
            m_bTextViewSelectionInvalidated = true;
        }
        break;
        case COKitCallbackType::VIEW_LOCK:
        {
            std::stringstream aStream(pPayload);
            boost::property_tree::ptree aTree;
            boost::property_tree::read_json(aStream, aTree);
            m_bViewLock = aTree.get_child("rectangle").get_value<std::string>() != "EMPTY";
            ++m_nViewLockCount;
        }
        break;
        case COKitCallbackType::GRAPHIC_SELECTION:
        {
            m_bGraphicSelection = true;
            m_ShapeSelection = OString(pPayload);
        }
        break;
        case COKitCallbackType::SHAPE_DRAG_PREVIEW:
        {
            m_ShapeDragPreview = OString(pPayload);
        }
        break;
        case COKitCallbackType::GRAPHIC_VIEW_SELECTION:
        {
            m_bGraphicViewSelection = true;
        }
        break;
        case COKitCallbackType::INVALIDATE_TILES:
        {
            OString text(pPayload);
            if (text.startsWith("EMPTY"))
            {
                m_bFullInvalidateTiles = true;
            }
            else
            {
                cpo::uno::Sequence<OUString> aSeq = comphelper::string::convertCommaSeparated(
                    OUString::createFromAscii(pPayload));
                CPPUNIT_ASSERT(aSeq.getLength() == 4 || aSeq.getLength() == 6);
                tools::Rectangle aInvalidationRect;
                aInvalidationRect.SetLeft(aSeq[0].toInt32());
                aInvalidationRect.SetTop(aSeq[1].toInt32());
                aInvalidationRect.setWidth(aSeq[2].toInt32());
                aInvalidationRect.setHeight(aSeq[3].toInt32());
                m_aInvalidations.push_back(aInvalidationRect);
                if (aSeq.getLength() == 6)
                {
                    m_aInvalidationsParts.push_back(aSeq[4].toInt32());
                    m_aInvalidationsMode.push_back(aSeq[5].toInt32());
                }
                m_bInvalidateTiles = true;
            }
        }
        break;
        case COKitCallbackType::CELL_FORMULA:
        {
            m_sCellFormula = OString(pPayload);
        }
        break;
        case COKitCallbackType::REFERENCE_MARKS:
        {
            m_sReferenceMarks = OString(pPayload);
        }
        break;
        case COKitCallbackType::COMMENT:
        {
            m_aCommentCallbackResult.clear();
            std::stringstream aStream(pPayload);
            boost::property_tree::read_json(aStream, m_aCommentCallbackResult);
            m_aCommentCallbackResult = m_aCommentCallbackResult.get_child("comment");
        }
        break;
        case COKitCallbackType::INVALIDATE_HEADER:
        {
            m_sInvalidateHeader = OString(pPayload);
        }
        break;
        case COKitCallbackType::INVALIDATE_SHEET_GEOMETRY:
        {
            m_sInvalidateSheetGeometry = OString(pPayload);
            m_aSheetGeometryInvalidations.emplace_back(pPayload);
        }
        break;
        case COKitCallbackType::INVALIDATE_SHEET_INVENTORY:
        {
            m_aSheetInventoryInvalidations.emplace_back(pPayload);
        }
        break;
        case COKitCallbackType::SHEET_INVENTORY_DELTA:
        {
            std::stringstream aStream(pPayload);
            boost::property_tree::read_json(aStream, m_aSheetInventoryDeltas.emplace_back());
        }
        break;
        case COKitCallbackType::CELL_SELECTION:
        {
            m_aCellSelection.clear();
            std::stringstream aStream(pPayload);
            boost::property_tree::read_json(aStream, m_aCellSelection);
        }
        break;
        case COKitCallbackType::CELL_CURSOR_STATE:
        {
            m_aCellCursorState.clear();
            std::stringstream aStream(pPayload);
            boost::property_tree::read_json(aStream, m_aCellCursorState);
        }
        break;
        case COKitCallbackType::CELL_VIEW_SELECTION:
        {
            m_aCellViewSelection.clear();
            std::stringstream aStream(pPayload);
            boost::property_tree::read_json(aStream, m_aCellViewSelection);
        }
        break;
        case COKitCallbackType::INVALIDATE_VISIBLE_CURSOR:
        {
            m_aInvalidateCursorResult.parseMessage(pPayload);
        }
        break;
        case COKitCallbackType::HYPERLINK_CLICKED:
        {
            m_aHyperlinkClicked = OString(pPayload);
        }
        break;
        case COKitCallbackType::MOUSE_POINTER:
        {
            m_aMousePointers.emplace_back(pPayload);
        }
        break;
        case COKitCallbackType::TEXT_SELECTION:
        {
            m_aTextSelectionResult.parseMessage(pPayload);
            m_aTextSelections.emplace_back(pPayload);
        }
        break;
        case COKitCallbackType::TEXT_SELECTION_START:
        {
            m_sTextSelectionStart = OString(pPayload);
        }
        break;
        case COKitCallbackType::TEXT_SELECTION_END:
        {
            m_sTextSelectionEnd = OString(pPayload);
        }
        break;
        case COKitCallbackType::CELL_SELECTION_AREA:
        {
            m_aCellSelectionAreas.emplace_back(pPayload);
        }
        break;
        case COKitCallbackType::CELL_AUTO_FILL_AREA:
        {
            m_aCellAutoFillAreas.emplace_back(pPayload);
        }
        break;
        case COKitCallbackType::STATE_CHANGED:
        {
            std::stringstream aStream(pPayload);
            boost::property_tree::ptree aTree;
            std::string aCommandName;

            if (aStream.str().starts_with("{"))
            {
                boost::property_tree::read_json(aStream, aTree);
                auto it = aTree.find("commandName");
                if (it == aTree.not_found())
                {
                    break;
                }

                aCommandName = it->second.get_value<std::string>();
            }
            else
            {
                std::string aState = aStream.str();
                auto it = aState.find("=");
                if (it == std::string::npos)
                {
                    break;
                }
                aCommandName = aState.substr(0, it);
                aTree.put("state", aState.substr(it + 1));
            }

            m_aStateChanges[aCommandName] = aTree;
            if (aCommandName == "CellRangeMarker")
                m_aCellRangeMarkers.push_back(aTree);
        }
        break;
        case COKitCallbackType::JSDIALOG:
        {
            std::stringstream aStream(pPayload);
            boost::property_tree::ptree aTree;
            boost::property_tree::read_json(aStream, aTree);
            if (aTree.get_child("jsontype").get_value<std::string>() == "formulabar")
            {
                if (aTree.find("data") != aTree.not_found())
                {
                    if (aTree.get_child("data").find("separator")
                        != aTree.get_child("data").not_found())
                    {
                        decimalSeparator = aTree.get_child("data")
                                               .get_child("separator")
                                               .get_value<std::string>();
                    }
                    if (aTree.get_child("data").find("selection")
                        != aTree.get_child("data").not_found())
                    {
                        m_sFormulabarSelection = OString(aTree.get_child("data")
                                                             .get_child("selection")
                                                             .get_value<std::string>());
                    }
                }
            }
        }
        break;
        default:
        break;
    }
}

void ScTestViewCallback::ClearAllInvalids()
{
    m_bInvalidateTiles = false;
    m_aInvalidations.clear();
    m_aInvalidationsParts.clear();
    m_aInvalidationsMode.clear();
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
