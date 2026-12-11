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

#pragma once

#include <map>
#include <memory>
#include <vector>
#include "expbase.hxx"
#include <editeng/fontitem.hxx>
#include <editeng/lineitem.hxx>
#include <tools/color.hxx>
#include <tools/solar.h>
#include <tools/stream.hxx>

class ScRTFExport : public ScExportBase
{
    std::unique_ptr<sal_uLong[]>  m_pCellX;     // cumulative range in a table
    std::map<OUString, sal_Int32> m_pFontTable;
    std::vector<Color> m_aBorderColors;
    SvMemoryStream m_aFontStrm;
    SvMemoryStream m_aColorStrm;
    SvMemoryStream m_aDocStrm;

    int                 AddFont( const SvxFontItem& rFontItem );
    sal_Int32           AddBorderColor( const Color& rColor );
    void                WriteBorder( const editeng::SvxBorderLine* pLine, const char* pKeyword );
    void                WriteTab( SCTAB nTab );
    void                WriteRow( SCTAB nTab, SCROW nRow );
    void                WriteCell( SCTAB nTab,  SCROW nRow, SCCOL nCol );
    void                WriteFontTable(const SvxFontItem& rFontItem, int nIndex);

public:

                        ScRTFExport( SvStream&, ScDocument*, const ScRange& );
    virtual             ~ScRTFExport() override;

    void                Write();
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
