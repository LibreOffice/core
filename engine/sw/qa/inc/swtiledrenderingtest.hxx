/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#ifndef INCLUDED_SW_QA_INC_SWTILEDRENDERINGTEST_HXX
#define INCLUDED_SW_QA_INC_SWTILEDRENDERINGTEST_HXX

#include "swmodeltestbase.hxx"

#include <test/kitcallback.hxx>

#include "swqahelperdllapi.h"

/// Testsuite for the SwXTextDocument methods implementing the vcl::ITiledRenderable interface.
class SWQAHELPER_DLLPUBLIC SwTiledRenderingTest : public SwModelTestBase
{
public:
    SwTiledRenderingTest();
    virtual void setUp() override;
    virtual void tearDown() override;

protected:
    SwXTextDocument* createDoc(const char* pName = nullptr);
    void setupCOKitViewCallback(SfxViewShell* pViewShell);
    static void callback(COKitCallbackType eType, const char* pPayload, void* pData);
    void callbackImpl(COKitCallbackType eType, const char* pPayload);
    // First invalidation.
    tools::Rectangle m_aInvalidation;
    /// Union of all invalidations.
    tools::Rectangle m_aInvalidations;
    /// Every invalidation, in the order of arrival.
    std::vector<tools::Rectangle> m_aInvalidationList;
    Size m_aDocumentSize;
    OString m_aTextSelection;
    OString m_sTextSelectionStart;
    OString m_sTextSelectionEnd;
    bool m_bFound;
    std::vector<OString> m_aSearchResultSelection;
    std::vector<int> m_aSearchResultPart;
    int m_nSelectionBeforeSearchResult;
    int m_nSelectionAfterSearchResult;
    int m_nInvalidations;
    int m_nRedlineTableSizeChanged;
    int m_nRedlineTableEntryModified;
    int m_nTrackedChangeIndex;
    bool m_bFullInvalidateSeen;
    tools::Rectangle m_aCursorRectangle;
    OString m_sHyperlinkText;
    OString m_sHyperlinkLink;
    OString m_aFormFieldButton;
    OString m_aContentControl;
    std::vector<OString> m_aContentControls; // every payload, m_aContentControl is the last
    OString m_ShapeSelection;
    /// The last drag preview the view received. It stays empty until the first one arrives.
    OString m_ShapeDragPreview;
    struct
    {
        std::string text;
        std::string rect;
    } m_aTooltip;
    TestKitCallbackWrapper m_callbackWrapper;
};

#endif // INCLUDED_SW_QA_INC_SWTILEDRENDERINGTEST_HXX

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
