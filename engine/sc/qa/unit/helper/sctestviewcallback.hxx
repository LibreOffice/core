/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include <map>

#include <boost/property_tree/ptree.hpp>

#include <tools/gen.hxx>
#include <rtl/string.hxx>
#include <test/kitcallback.hxx>

#include "scqahelperdllapi.h"
#include <tabvwsh.hxx>

class SfxViewShell;

struct SCQAHELPER_DLLPUBLIC ScTestEditCursorMessage final
{
    tools::Rectangle m_aRelRect;
    Point m_aRefPoint;

    void clear();

    bool empty();

    void parseMessage(const char* pMessage);

    tools::Rectangle getBounds();
};

struct SCQAHELPER_DLLPUBLIC ScTestTextSelectionMessage
{
    std::vector<tools::Rectangle> m_aRelRects;
    Point m_aRefPoint;

    void clear();

    bool empty();

    void parseMessage(const char* pMessage);

    tools::Rectangle getBounds(size_t nIndex);
};
/// A view callback tracks callbacks invoked on one specific view.
class SCQAHELPER_DLLPUBLIC ScTestViewCallback final
{
    SfxViewShell* mpViewShell;
    int mnView;

public:
    bool m_bOwnCursorInvalidated;
    bool m_bViewCursorInvalidated;
    bool m_textCursorVisible;
    bool m_bTextViewSelectionInvalidated;
    bool m_bGraphicSelection;
    bool m_bGraphicViewSelection;
    bool m_bFullInvalidateTiles;
    bool m_bInvalidateTiles;
    std::vector<tools::Rectangle> m_aInvalidations;
    tools::Rectangle m_aCellCursorBounds;
    std::vector<int> m_aInvalidationsParts;
    std::vector<int> m_aInvalidationsMode;
    bool m_bViewLock;
    int m_nViewLockCount;
    OString m_sCellFormula;
    OString m_sReferenceMarks;
    boost::property_tree::ptree m_aCommentCallbackResult;
    ScTestEditCursorMessage m_aInvalidateCursorResult;
    ScTestTextSelectionMessage m_aTextSelectionResult;
    OString m_sTextSelectionStart;
    OString m_sTextSelectionEnd;
    OString m_sInvalidateHeader;
    OString m_sInvalidateSheetGeometry;
    /// Every sheet geometry invalidation payload the view received, oldest first.
    std::vector<OString> m_aSheetGeometryInvalidations;
    /// Every sheet inventory invalidation payload the view received, oldest first.
    std::vector<OString> m_aSheetInventoryInvalidations;
    /** Every sheet inventory delta the view received, oldest first. */
    std::vector<boost::property_tree::ptree> m_aSheetInventoryDeltas;
    /// Every text selection payload the view received, oldest first.
    std::vector<OString> m_aTextSelections;
    /// Every cell selection area payload the view received, oldest first.
    std::vector<OString> m_aCellSelectionAreas;
    /// Every cell auto fill area payload the view received, oldest first.
    std::vector<OString> m_aCellAutoFillAreas;
    boost::property_tree::ptree m_aCellSelection;
    /// The last cell cursor state payload the view received.
    boost::property_tree::ptree m_aCellCursorState;
    boost::property_tree::ptree m_aCellViewSelection;
    OString m_aHyperlinkClicked;
    /// Every mouse pointer name the view sent, oldest first.
    std::vector<OString> m_aMousePointers;
    OString m_ShapeSelection;
    /// The last drag preview the view received. It stays empty until the first one arrives.
    OString m_ShapeDragPreview;
    std::map<std::string, boost::property_tree::ptree> m_aStateChanges;
    /// Every CellRangeMarker state change the view received, oldest first.
    std::vector<boost::property_tree::ptree> m_aCellRangeMarkers;
    std::string decimalSeparator;
    /// The selection of the last formula bar update, as "start;end;startPara;endPara".
    OString m_sFormulabarSelection;
    TestKitCallbackWrapper m_callbackWrapper;

    ScTestViewCallback(bool bDeleteListenerOnDestruct = true);

    ~ScTestViewCallback();

    static void callback(COKitCallbackType eType, const char* pPayload, void* pData);

    void callbackImpl(COKitCallbackType eType, const char* pPayload);

    void ClearAllInvalids();

    SfxViewShell* getViewShell() { return mpViewShell; }
    ScTabViewShell* getTabViewShell() { return dynamic_cast<ScTabViewShell*>(mpViewShell); }
    int getViewID() { return mnView; }
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
