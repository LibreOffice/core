/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the LibreOffice project.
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

#ifndef INCLUDED_SW_SOURCE_CORE_INC_DOCTXM_HXX
#define INCLUDED_SW_SOURCE_CORE_INC_DOCTXM_HXX

#include <tools/gen.hxx>
#include <hints.hxx>
#include <tox.hxx>
#include <section.hxx>

class  SwTOXInternational;
class  SwPageDesc;
class  SwTextNode;
class  SwTextFormatColl;
struct SwPosition;
struct SwTOXSortTabBase;

class SwTOXBaseSection final : public SwTOXBase, public SwSection
{
    std::vector<std::unique_ptr<SwTOXSortTabBase>> m_aSortArr;

    void UpdateMarks( const SwTOXInternational& rIntl,
             const SwTextNode* pOwnChapterNode,
             SwRootFrame const* pLayout );
    void UpdateOutline( const SwTextNode* pOwnChapterNode,
             SwRootFrame const* pLayout );
    void UpdateTemplate( const SwTextNode* pOwnChapterNode,
             SwRootFrame const* pLayout );
    void UpdateLinkedCharStyles( const SwTextNode* pOwnChapterNode,
             SwRootFrame const* pLayout );
    void UpdateContent( SwTOXElement eType,
             const SwTextNode* pOwnChapterNode,
             SwRootFrame const* pLayout );
    void UpdateTable( const SwTextNode* pOwnChapterNode,
             SwRootFrame const* pLayout );
    void UpdateSequence( const SwTextNode* pOwnChapterNode,
             SwRootFrame const* pLayout );
    void UpdateAuthorities( const SwTOXInternational& rIntl,
             SwRootFrame const* pLayout );

    // insert sorted into array for creation
    void InsertSorted(std::unique_ptr<SwTOXSortTabBase> pBase);

    // insert alpha delimiter at creation
    void InsertAlphaDelimiter( const SwTOXInternational& rIntl );

    // replace page num placeholder with actual page number
    void UpdatePageNum_( SwTextNode* pNd,
                         const std::vector<sal_uInt16>& rNums,
                         const std::vector<SwPageDesc*>& rDescs,
                         const std::vector<sal_uInt16>* pMainEntryNums,
                         const SwTOXInternational& rIntl );

    // get section for entering keywords
    Range GetKeyRange( const OUString& rStr, const OUString& rStrReading,
                       const SwTOXSortTabBase& rNew, sal_uInt16 nLevel,
                       const Range& rRange );

    // return text collection via name/ from format pool
    SwTextFormatColl* GetTextFormatColl( sal_uInt16 nLevel );
    virtual void SwClientNotify(const SwModify& rModify, const SfxHint& rHint) override;

public:
    SwTOXBaseSection(SwTOXBase const& rBase, SwSectionFormat & rFormat);
    virtual ~SwTOXBaseSection() override;

    // <_bNewTOX> : distinguish between the creation of a new table-of-content
    //              (true) or an update of a table-of-content (false)
    void Update( const SfxItemSet* pAttr = nullptr,
                 SwRootFrame const* pLayout = nullptr,
                 const bool        _bNewTOX = false );
    void UpdatePageNum();               // insert page numbering

    bool SetPosAtStartEnd( SwPosition& rPos ) const;

    // helper functions also used by SwTOXBaseContent
    static const SwTextNode* FindChapterNode(const SwNode& rNd, SwRootFrame const* const pLayout,
                                             sal_uInt8 const nLvl = 0,
                                             const bool bIsFromChapter = true);
    static bool IsHeadingContained(const SwTextNode* pChptrNd, const SwNode& rNd);
};

struct SwDefTOXBase_Impl
{
    std::unique_ptr<SwTOXBase> pContBase;
    std::unique_ptr<SwTOXBase> pIdxBase;
    std::unique_ptr<SwTOXBase> pUserBase;
    std::unique_ptr<SwTOXBase> pTableBase;
    std::unique_ptr<SwTOXBase> pObjBase;
    std::unique_ptr<SwTOXBase> pIllBase;
    std::unique_ptr<SwTOXBase> pAuthBase;
    std::unique_ptr<SwTOXBase> pBiblioBase;

    SwDefTOXBase_Impl()
    {
    }
};

#endif

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
