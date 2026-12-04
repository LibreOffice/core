/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 * This file incorporates work covered by the following license notice:
 *
 *   Licensed to the Apache Software Foundation (ASF) under one or more
 *   contributor license agreements. See the NOTICE file distributed
 *   with this work for additional information regarding copyright
 *   ownership. The ASF licenses this file to you under the Apache
 *   License, Version 2.0 (the "License"); you may not use this file
 *   except in compliance with the License. You may obtain a copy of
 *   the License at http://www.apache.org/licenses/LICENSE-2.0 .
 */

#pragma once

#include <i18nlangtag/lang.h>
#include <svl/typedwhich.hxx>
#include <vcl/pdfwriter.hxx>
#include "swrect.hxx"
#include "swtypes.hxx"

#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace vcl
{
    class PDFExtOutDevData;
}
class OutputDevice;
class SvxLanguageItem;
class SwFrame;
class SwLinePortion;
class SwPageFrame;
class SwPrintData;
class SwTextPainter;
class SwEditShell;
class StringRangeEnumerator;
class SwTextAttr;
class SwTextNode;
struct SwPosition;
class SwTextPaintInfo;
class SwTextFrame;

/*
 * Mapping of OOo elements to tagged pdf elements:
 *
 * OOo element                              tagged pdf element
 * -----------                              ------------------
 *
 * Grouping elements:
 *
 * SwRootFrame                                Document
 *                                          Part
 *                                          Art
 * SwSection                                Sect
 * SwFootnoteContFrame and SwFlyFrame                Div
 * SwFormat "Quotations"                       BlockQuote
 * SwFormat "Caption"                          Caption
 * SwSection (TOC)                          TOC
 * SwTextNode in TOC                         TOCI
 * SwSection (Index)                        Index
 *
 * Block-Level Structure Elements:
 *
 * SwTextNode                                P
 * SwFormat "Heading"                          H
 * SwTextNode with Outline                   H1 - H6
 * SwTextNode with NumRule                   L, LI, LBody
 * SwTable                                  Table
 * SwRowFrame                                 TR
 * SwCellFrame in Headline row or
 * SwFtm "Table Heading"                    TH
 * SwCellFrame                                TD
 *
 * Inline-Level Structure Elements:
 *
 * SwTextPortion                             Span
 * SwFormat "Quotation"                        Quote
 * SwFootnoteFrame                                 Note
 *                                          Form
 *                                          Reference
 * SwFieldPortion (AuthorityField)            BibEntry
 * SwFormat "Source Text"                      Code
 * SwFootnotePortion, SwFieldPortion (RefField)    Link
 *
 * Illustration elements:
 *
 * SwFlyFrame with SwNoTextFrame                 Figure
 * SwFlyFrame with Math OLE Object            Formula
 *
 */

struct Num_Info
{
    const SwTextFrame& mrFrame;
    Num_Info( const SwTextFrame& rFrame ) : mrFrame( rFrame ) {};
};

struct Frame_Info
{
    const SwFrame& mrFrame;
    bool const m_isLink;

    Frame_Info(const SwFrame& rFrame, bool const isLink)
        : mrFrame(rFrame), m_isLink(isLink) {}
};

struct Por_Info
{
    const SwLinePortion& mrPor;
    const SwTextPainter& mrTextPainter;
    /** this can be used to generate multiple different SE for the same portion:
      FootnoteNum: 0-> Link 1-> Lbl
      Double: 0-> Warichu 1-> WP 2-> WT
      Ruby: 0-> Ruby 1-> RT 2-> RB
    */
    int const m_Mode;
    /// the element to enter, created before the portion paints, or -1 to create one
    const sal_Int32 m_nExistingId;

    Por_Info(const SwLinePortion& rPor, const SwTextPainter& rTextPainer, const int nMode,
             const sal_Int32 nExistingId = -1)
        : mrPor(rPor)
        , mrTextPainter(rTextPainer)
        , m_Mode(nMode)
        , m_nExistingId(nExistingId){};
};

struct lt_TableColumn
{
    bool operator()( tools::Long nVal1, tools::Long nVal2 ) const
    {
        return nVal1 + ( MINLAY - 1 ) < nVal2;
    }
};

// Analyses a given frame during painting and generates the appropriate
// structure elements.
class SwTaggedPDFHelper
{
    private:

    // opened by this helper, innermost last
    std::vector<sal_Int32> m_aOpenedTags;

    //  If an already existing tag is reopened for follows of flow frames,
    // this value stores the tag id which has to be restored.
    sal_Int32 m_nRestoreCurrentTag;

    vcl::PDFExtOutDevData* mpPDFExtOutDevData;

    const Num_Info* mpNumInfo;
    const Frame_Info* mpFrameInfo;
    const Por_Info* mpPorInfo;

    void OpenTagImpl(void const* pKey);
    sal_Int32 BeginTagImpl(void const* pKey, vcl::pdf::StructElement aTagRole,
                           const OUString& rTagName, sal_Int32 nExistingId = -1);
    void BeginTag(vcl::pdf::StructElement aTagRole, const OUString& rTagName,
        ::std::optional<vcl::pdf::PDFWriter::StructAttributeValue> oScope = {});
    void EndTag();
    void DeferTag();
    bool IsDeferredTagCurrent() const;
    void EndDeferredTag();
    void EndDeferredTags();

    void SetAttributes(vcl::pdf::StructElement eType,
        ::std::optional<vcl::pdf::PDFWriter::StructAttributeValue> oScope);

    // These functions are called by the c'tor, d'tor
    void BeginNumberedListStructureElements();
    void BeginBlockStructureElements();
    void BeginInlineStructureElements();
    void EndStructureElements();

    // what an open link or span leaves for this portion to do
    enum class Continuation
    {
        None, // nothing is open that covers it
        Whole, // the open tag covers it, so no new tag
        SpanInLink // the link goes on, but its properties do not
    };

    void EndCurrentAll();
    void EndCurrentSpan();
    void CreateCurrentSpan(SwTextPaintInfo const& rInf, OUString const& rStyleName);
    Continuation CheckContinuation(SwTextPaintInfo const& rInf, OUString const& rStyleName,
                                   SwTextAttr const* pInetFormatAttr);

    bool CheckReopenTag();
    void CheckRestoreTag() const;

    public:

    /// a Ruby's RB and RT, created before either sub-line paints so that they end up in that order
    static std::pair<sal_Int32, sal_Int32> CreateRubyKids(const OutputDevice& rOut,
                                                          const SwFrame& rFrame);

    // pFrameInfo != 0 => BeginBlockStructureElement
    // pPorInfo != 0 => BeginInlineStructureElement
    // pFrameInfo, pPorInfo = 0 => BeginNonStructureElement
    SwTaggedPDFHelper( const Num_Info* pNumInfo, const Frame_Info* pFrameInfo, const Por_Info* pPorInfo,
                       OutputDevice const & rOut );
    ~SwTaggedPDFHelper();
};

/*
 * Analyses the document structure and export Notes, Hyperlinks, References,
 * and Outline. Link ids created during pdf export are stored in
 * SwEnhancedPDFState, in order to use them during
 * tagged pdf output. Therefore the SwEnhancedPDFExportHelper is used
 * before painting. Unfortunately links from the EditEngine into the
 * Writer document require to be exported after they have been painted.
 * Therefore SwEnhancedPDFExportHelper also has to be used after the
 * painting process, the parameter bEditEngineOnly indicated that only
 * the bookmarks from the EditEngine have to be processed.
 */
class SwEnhancedPDFExportHelper
{
    private:

    SwEditShell& mrSh;
    OutputDevice& mrOut;

    std::unique_ptr<StringRangeEnumerator> mpRangeEnum;
    /** The problem is that numbers in StringRangeEnumerator aren't accordant
     * to real page numbers if mbSkipEmptyPages is true, because in this case
     * empty pages are excluded from a page range and numbers in
     * StringRangeEnumerator are shifted.
     *
     * maPageNumberMap[real_page_number] is either a corresponding page number
     * in a page range without empty pages, or -1 if this page is empty. */
    std::vector< sal_Int32 > maPageNumberMap;

    bool mbSkipEmptyPages;
    bool mbEditEngineOnly;

    const SwPrintData& mrPrintData;

    void EnhancedPDFExport(LanguageType const eLanguageDefault,
                           const TypedWhichId<SvxLanguageItem> nLanguageWhich);

    /// Exports bibliography entry links.
    void ExportAuthorityEntryLinks();

    /// Creates a destination, and remembers the node it points at, to name it once tagging is done.
    /// The target is either the node the cursor jumped to since rBeforeJump, or one known outright.
    sal_Int32 CreateDestination(const SwPageFrame* pCurrPage, const SwRect& rRect,
                                sal_Int32 nPageNum, const SwPosition& rBeforeJump);
    sal_Int32 CreateDestination(const SwPageFrame* pCurrPage, const SwRect& rRect,
                                sal_Int32 nPageNum, const SwTextNode* pTarget);

    sal_Int32 CalcOutputPageNum( const SwRect& rRect ) const;
    std::vector< sal_Int32 > CalcOutputPageNums( const SwRect& rRect ) const;

    void MakeHeaderFooterLinks( vcl::PDFExtOutDevData& rPDFExtOutDevData,
                                const SwTextNode& rTNd, const SwRect& rLinkRect,
                                sal_Int32 nDestId, const OUString& rURL,
                                bool bIntern, OUString const& rContent) const;

    public:

    SwEnhancedPDFExportHelper( SwEditShell& rSh,
                               OutputDevice& rOut,
                               const OUString& rPageRange,
                               bool bSkipEmptyPages,
                               bool bEditEngineOnly,
                               const SwPrintData& rPrintData );

    ~SwEnhancedPDFExportHelper();

    //scale and position rRectangle if we're scaling due to notes in margins.
    tools::Rectangle SwRectToPDFRect(const SwPageFrame* pCurrPage,
        const tools::Rectangle& rRectangle) const;

    static tools::Rectangle MapSwRectToPDFRect(const SwPageFrame* pCurrPage,
                                               const tools::Rectangle& rRectangle);
    static double GetSwRectToPDFRectScale();
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
