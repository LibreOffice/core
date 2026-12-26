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

#include <comphelper/fileformat.h>
#include <tools/stream.hxx>
#include <sfx2/docfile.hxx>
#include <svl/numformat.hxx>
#include <svl/zforlist.hxx>
#include <svl/zformat.hxx>
#include <comphelper/configuration.hxx>
#include <unotools/pathoptions.hxx>
#include <swtable.hxx>
#include <swtblfmt.hxx>
#include <com/sun/star/text/VertOrientation.hpp>
#include <swtypes.hxx>
#include <doc.hxx>
#include <poolfmt.hxx>
#include <tblafmt.hxx>
#include <cellatr.hxx>
#include <SwStyleNameMapper.hxx>
#include <hintids.hxx>
#include <strings.hrc>
#include "tblwordstylesdata.hxx"
#include <docsh.hxx>
#include <algorithm>
#include <span>
#include <o3tl/safeint.hxx>
#include <rtl/ustrbuf.hxx>
#include <rtl/character.hxx>
#include <o3tl/string_view.hxx>
#include <comphelper/diagnose_ex.hxx>
#include <comphelper/scopeguard.hxx>
#include <comphelper/processfactory.hxx>
#include <comphelper/propertysequence.hxx>
#include <comphelper/storagehelper.hxx>
#include <unotools/streamwrap.hxx>
#include <com/sun/star/document/XFilter.hpp>
#include <com/sun/star/document/XImporter.hpp>
#include <com/sun/star/embed/ElementModes.hpp>
#include <com/sun/star/embed/XStorage.hpp>
#include <com/sun/star/embed/XTransactedObject.hpp>
#include <com/sun/star/io/XOutputStream.hpp>
#include <com/sun/star/lang/XComponent.hpp>
#include <com/sun/star/lang/XMultiServiceFactory.hpp>
#include <fmtornt.hxx>
#include <editsh.hxx>
#include <fmtlsplt.hxx>
#include <fmtrowsplt.hxx>
#include <swmodule.hxx>
#include <sal/log.hxx>
#include <osl/diagnose.h>
#include <osl/thread.h>
#include <unotools/syslocale.hxx>
#include <i18nlangtag/languagetag.hxx>

#include <editeng/adjustitem.hxx>
#include <editeng/boxitem.hxx>
#include <editeng/brushitem.hxx>
#include <editeng/colritem.hxx>
#include <editeng/contouritem.hxx>
#include <editeng/crossedoutitem.hxx>
#include <editeng/fontitem.hxx>
#include <editeng/formatbreakitem.hxx>
#include <editeng/fhgtitem.hxx>
#include <editeng/justifyitem.hxx>
#include <editeng/legacyitem.hxx>
#include <editeng/lineitem.hxx>
#include <editeng/postitem.hxx>
#include <editeng/shdditem.hxx>
#include <editeng/udlnitem.hxx>
#include <editeng/wghtitem.hxx>
#include <svx/algitem.hxx>
#include <svx/rotmodit.hxx>
#include <legacyitem.hxx>
#include <unostyle.hxx>
#include <names.hxx>

#include <memory>
#include <utility>
#include <vector>

/*
 * XXX: BIG RED NOTICE! Changes MUST be binary file format compatible and MUST
 * be synchronized with Calc's ScAutoFormat sc/source/core/tool/autoform.cxx
 */

using ::editeng::SvxBorderLine;

// until SO5PF
const sal_uInt16 AUTOFORMAT_ID_X        = 9501;
const sal_uInt16 AUTOFORMAT_ID_358      = 9601;
const sal_uInt16 AUTOFORMAT_DATA_ID_X   = 9502;

// from SO5
//! In follow-up versions these IDs' values need to increase
const sal_uInt16 AUTOFORMAT_ID_504      = 9801;
const sal_uInt16 AUTOFORMAT_DATA_ID_504 = 9802;

const sal_uInt16 AUTOFORMAT_DATA_ID_552 = 9902;

// --- from 680/dr25 on: store strings as UTF-8
const sal_uInt16 AUTOFORMAT_ID_680DR25      = 10021;

// --- Bug fix to fdo#31005: Table Autoformats does not save/apply all properties (Writer and Calc)
const sal_uInt16 AUTOFORMAT_ID_31005      = 10041;
const sal_uInt16 AUTOFORMAT_DATA_ID_31005 = 10042;

// current version
const sal_uInt16 AUTOFORMAT_ID          = AUTOFORMAT_ID_31005;
const sal_uInt16 AUTOFORMAT_DATA_ID     = AUTOFORMAT_DATA_ID_31005;
const sal_uInt16 AUTOFORMAT_FILE_VERSION= SOFFICE_FILEFORMAT_50;

SwBoxAutoFormat* SwTableAutoFormat::s_pDefaultBoxAutoFormat = nullptr;

constexpr OUString AUTOTABLE_FORMAT_NAME = u"autotbl.fmt"_ustr;

namespace
{
    /// Begins a writer-specific data block. Call before serializing any writer-specific properties.
    sal_uInt64 BeginSwBlock(SvStream& rStream)
    {
        // We need to write down the offset of the end of the writer-specific data, so that
        // calc can skip it. We'll only have that value after writing the data, so we
        // write a placeholder value first, write the data, then jump back and write the
        // real offset.

        // Note that we explicitly use sal_uInt64 instead of sal_Size (which can be 32
        // or 64 depending on platform) to ensure 64-bit portability on this front. I don't
        // actually know if autotbl.fmt as a whole is portable, since that requires all serialization
        // logic to be written with portability in mind.
        sal_uInt64 whereToWriteEndOfSwBlock = rStream.Tell();

        rStream.WriteUInt64( 0 ); // endOfSwBlock

        return whereToWriteEndOfSwBlock;
    }

    /// Ends a writer-specific data block. Call after serializing writer-specific properties.
    /// Closes a corresponding BeginSwBlock call.
    void EndSwBlock(SvStream& rStream, sal_uInt64 whereToWriteEndOfSwBlock)
    {
        sal_uInt64 endOfSwBlock = rStream.Tell();
        rStream.Seek(whereToWriteEndOfSwBlock);
        rStream.WriteUInt64( endOfSwBlock );
        rStream.Seek(endOfSwBlock);
    }

    /**
    Helper class for writer-specific blocks. Begins a writer-specific block on construction,
    and closes it on destruction.

    See also: BeginSwBlock and EndSwBlock.
    */
    class WriterSpecificAutoFormatBlock
    {
    public:
        explicit WriterSpecificAutoFormatBlock(SvStream& rStream)
            : mrStream(rStream)
            , mnWhereToWriteEndOfBlock(BeginSwBlock(rStream))
        {
        }

        ~WriterSpecificAutoFormatBlock() { EndSwBlock(mrStream, mnWhereToWriteEndOfBlock); }

    private:
        WriterSpecificAutoFormatBlock(WriterSpecificAutoFormatBlock const&) = delete;
        WriterSpecificAutoFormatBlock& operator=(WriterSpecificAutoFormatBlock const&) = delete;

        SvStream& mrStream;
        sal_uInt64 mnWhereToWriteEndOfBlock;
    };

    /// Checks whether a writer-specific block exists (i.e. size is not zero)
    sal_Int64 WriterSpecificBlockExists(SvStream &stream)
    {
        sal_uInt64 endOfSwBlock = 0;
        stream.ReadUInt64( endOfSwBlock );

        // end-of-block pointing to itself indicates a zero-size block.
        return endOfSwBlock - stream.Tell();
    }
}

// Struct with version numbers of the Items

struct SwAfVersions : public AutoFormatVersions
{
public:
    sal_uInt16 m_nTextOrientationVersion;
    sal_uInt16 m_nVerticalAlignmentVersion;

    SwAfVersions();
    void Load( SvStream& rStream, sal_uInt16 nVer );
    static void Write(SvStream& rStream, sal_uInt16 fileVersion);
};

SwAfVersions::SwAfVersions()
:   m_nTextOrientationVersion(0),
    m_nVerticalAlignmentVersion(0)
{
}

void SwAfVersions::Load( SvStream& rStream, sal_uInt16 nVer )
{
    LoadBlockA(rStream, nVer);
    if (nVer >= AUTOFORMAT_ID_31005 && WriterSpecificBlockExists(rStream))
    {
        rStream.ReadUInt16( m_nTextOrientationVersion );
        rStream.ReadUInt16( m_nVerticalAlignmentVersion );
    }
    LoadBlockB(rStream, nVer);
}

void SwAfVersions::Write(SvStream& rStream, sal_uInt16 fileVersion)
{
    AutoFormatVersions::WriteBlockA(rStream, fileVersion);

    if (fileVersion >= SOFFICE_FILEFORMAT_50)
    {
        WriterSpecificAutoFormatBlock block(rStream);

        rStream.WriteUInt16(legacy::SvxFrameDirection::GetVersion(fileVersion));
        rStream.WriteUInt16(legacy::SwFormatVert::GetVersion(fileVersion));
    }

    AutoFormatVersions::WriteBlockB(rStream, fileVersion);
}

SwAutoFormatProps::SwAutoFormatProps()
:   m_aTextOrientation(std::make_unique<SvxFrameDirectionItem>(SvxFrameDirection::Environment, RES_FRAMEDIR)),
    m_aVerticalAlignment(std::make_unique<SwFormatVertOrient>(0, css::text::VertOrientation::NONE, css::text::RelOrientation::FRAME)),
    m_eSysLanguage(::GetAppLanguage()),
    m_eNumFormatLanguage(::GetAppLanguage())
{
    // need to set default instances for base class AutoFormatBase here
    // due to resource defines (e.g. RES_CHRATR_FONT) which are not available
    // in svx and different in the different usages of derivations
    m_aFont = std::make_unique<SvxFontItem>(*GetDfltAttr( RES_CHRATR_FONT ) );
    m_aHeight = std::make_unique<SvxFontHeightItem>(240, 100, RES_CHRATR_FONTSIZE );
    m_aWeight = std::make_unique<SvxWeightItem>(WEIGHT_NORMAL, RES_CHRATR_WEIGHT );
    m_aPosture = std::make_unique<SvxPostureItem>(ITALIC_NONE, RES_CHRATR_POSTURE );
    m_aCJKFont = std::make_unique<SvxFontItem>(*GetDfltAttr( RES_CHRATR_CJK_FONT ) );
    m_aCJKHeight = std::make_unique<SvxFontHeightItem>(240, 100, RES_CHRATR_CJK_FONTSIZE );
    m_aCJKWeight = std::make_unique<SvxWeightItem>(WEIGHT_NORMAL, RES_CHRATR_CJK_WEIGHT );
    m_aCJKPosture = std::make_unique<SvxPostureItem>(ITALIC_NONE, RES_CHRATR_CJK_POSTURE );
    m_aCTLFont = std::make_unique<SvxFontItem>(*GetDfltAttr( RES_CHRATR_CTL_FONT ) );
    m_aCTLHeight = std::make_unique<SvxFontHeightItem>(240, 100, RES_CHRATR_CTL_FONTSIZE );
    m_aCTLWeight = std::make_unique<SvxWeightItem>(WEIGHT_NORMAL, RES_CHRATR_CTL_WEIGHT );
    m_aCTLPosture = std::make_unique<SvxPostureItem>(ITALIC_NONE, RES_CHRATR_CTL_POSTURE );
    m_aUnderline = std::make_unique<SvxUnderlineItem>(LINESTYLE_NONE, RES_CHRATR_UNDERLINE );
    m_aOverline = std::make_unique<SvxOverlineItem>(LINESTYLE_NONE, RES_CHRATR_OVERLINE );
    m_aCrossedOut = std::make_unique<SvxCrossedOutItem>(STRIKEOUT_NONE, RES_CHRATR_CROSSEDOUT );
    m_aContour = std::make_unique<SvxContourItem>(false, RES_CHRATR_CONTOUR );
    m_aShadowed = std::make_unique<SvxShadowedItem>(false, RES_CHRATR_SHADOWED );
    m_aColor = std::make_unique<SvxColorItem>(COL_AUTO, RES_CHRATR_COLOR );
    m_aBox = std::make_unique<SvxBoxItem>(RES_BOX );
    m_aTLBR = std::make_unique<SvxLineItem>(0 );
    m_aBLTR = std::make_unique<SvxLineItem>(0 );
    m_aBackground = std::make_unique<SvxBrushItem>(RES_BACKGROUND );
    m_aAdjust = std::make_unique<SvxAdjustItem>(SvxAdjust::Left, RES_PARATR_ADJUST );
    m_aHorJustify = std::make_unique<SvxHorJustifyItem>(SvxCellHorJustify::Standard, 0);
    m_aVerJustify = std::make_unique<SvxVerJustifyItem>(SvxCellVerJustify::Standard, 0);
    m_aStacked = std::make_unique<SfxBoolItem>(0 );
    m_aMargin = std::make_unique<SvxMarginItem>( TypedWhichId<SvxMarginItem>(0) );
    m_aLinebreak = std::make_unique<SfxBoolItem>(0 );
    m_aRotateAngle = std::make_unique<SfxInt32Item>(0 );
    m_aRotateMode = std::make_unique<SvxRotateModeItem>(SVX_ROTATE_MODE_STANDARD, TypedWhichId<SvxRotateModeItem>(0) );

// FIXME - add attribute IDs for the diagonal line items
//    aTLBR( RES_... ),
//    aBLTR( RES_... ),
    m_aBox->SetAllDistances(55);
}

SwAutoFormatProps::SwAutoFormatProps(const SwAutoFormatProps& rNew)
:   AutoFormatBase(rNew),
    m_aTextOrientation(rNew.m_aTextOrientation->Clone()),
    m_aVerticalAlignment(rNew.m_aVerticalAlignment->Clone()),
    m_sNumFormatString( rNew.m_sNumFormatString ),
    m_eSysLanguage( rNew.m_eSysLanguage ),
    m_eNumFormatLanguage( rNew.m_eNumFormatLanguage )
{
}

SwAutoFormatProps::~SwAutoFormatProps()
{
}

SwAutoFormatProps& SwAutoFormatProps::operator=(const SwAutoFormatProps& rRef)
{
    // check self-assignment
    if(this == &rRef)
    {
        return *this;
    }

    // call baseclass implementation
    AutoFormatBase::operator=(rRef);

    // copy local members - this will use ::Clone() on all involved Items
    SetTextOrientation(rRef.GetTextOrientation());
    SetVerticalAlignment(rRef.GetVerticalAlignment());
    SetNumFormatString(rRef.GetNumFormatString());
    SetSysLanguage(rRef.GetSysLanguage());
    SetNumFormatLanguage(rRef.GetNumFormatLanguage());

    return *this;
}

bool SwAutoFormatProps::operator==(const SwAutoFormatProps& rRight) const
{
    return GetBackground().GetColor() == rRight.GetBackground().GetColor();
}

bool SwAutoFormatProps::Load( SvStream& rStream, const SwAfVersions& rVersions, sal_uInt16 nVer )
{
    LoadBlockA( rStream, rVersions, nVer );

    if (nVer >= AUTOFORMAT_DATA_ID_31005)
    {
        sal_Int64 const nSize(WriterSpecificBlockExists(rStream));
        if (0 < nSize && nSize < std::numeric_limits<sal_uInt16>::max())
        {
            legacy::SvxFrameDirection::Create(*m_aTextOrientation, rStream, rVersions.m_nTextOrientationVersion);
            // HORRIBLE HACK to read both 32-bit and 64-bit "long": abuse nSize
            legacy::SwFormatVert::Create(*m_aVerticalAlignment, rStream, /*rVersions.m_nVerticalAlignmentVersion*/ nSize);
        }
    }

    LoadBlockB( rStream, rVersions, nVer );

    if( 0 == rVersions.nNumFormatVersion )
    {
        sal_uInt16 eSys, eLge;
        // --- from 680/dr25 on: store strings as UTF-8
        rtl_TextEncoding eCharSet = (nVer >= AUTOFORMAT_ID_680DR25) ? RTL_TEXTENCODING_UTF8 : rStream.GetStreamEncoding();
        m_sNumFormatString = rStream.ReadUniOrByteString( eCharSet );
        rStream.ReadUInt16( eSys ).ReadUInt16( eLge );
        m_eSysLanguage = LanguageType(eSys);
        m_eNumFormatLanguage = LanguageType(eLge);
        if ( m_eSysLanguage == LANGUAGE_SYSTEM )      // from old versions (Calc)
            m_eSysLanguage = ::GetAppLanguage();
    }

    return ERRCODE_NONE == rStream.GetError();
}

bool SwAutoFormatProps::Save( SvStream& rStream, sal_uInt16 fileVersion ) const
{
    SaveBlockA( rStream, fileVersion );

    if (fileVersion >= SOFFICE_FILEFORMAT_50)
    {
        WriterSpecificAutoFormatBlock block(rStream);

        legacy::SvxFrameDirection::Store(*m_aTextOrientation, rStream, legacy::SvxFrameDirection::GetVersion(fileVersion));
        legacy::SwFormatVert::Store(*m_aVerticalAlignment, rStream, legacy::SwFormatVert::GetVersion(fileVersion));
    }

    SaveBlockB( rStream, fileVersion );

    // --- from 680/dr25 on: store strings as UTF-8
    write_uInt16_lenPrefixed_uInt8s_FromOUString(rStream, m_sNumFormatString,
        RTL_TEXTENCODING_UTF8);
    rStream.WriteUInt16( static_cast<sal_uInt16>(m_eSysLanguage) ).WriteUInt16( static_cast<sal_uInt16>(m_eNumFormatLanguage) );

    return ERRCODE_NONE == rStream.GetError();
}

void SwBoxAutoFormat::SetXObject(rtl::Reference<SwXTextCellStyle> const& xObject)
{
    m_xAutoFormatUnoObject = xObject.get();
}

SwTableAutoFormat::SwTableAutoFormat( const TableStyleName& aName )
    : m_aName( aName )
    , m_nStrResId( USHRT_MAX )
    , m_aKeepWithNextPara(std::make_shared<SvxFormatKeepItem>(false, RES_KEEP))
    , m_aRepeatHeading( 0 )
    , m_bLayoutSplit( true )
    , m_bRowSplit( true )
    , m_bCollapsingBorders(true)
    , m_aShadow(std::make_shared<SvxShadowItem>(RES_SHADOW))
    , m_bHidden( false )
    , m_bUserDefined( true )
{
    m_bInclFont = true;
    m_bInclJustify = true;
    m_bInclFrame = true;
    m_bInclBackground = true;
    m_bInclValueFormat = true;
    m_bInclWidthHeight = true;
}

SwTableAutoFormat::SwTableAutoFormat( const SwTableAutoFormat& rNew )
    : m_aShadow(std::make_shared<SvxShadowItem>(RES_SHADOW))
{
    for(SwBoxAutoFormat* & rp : m_aBoxAutoFormat)
        rp = nullptr;
    *this = rNew;
}

SwTableAutoFormat& SwTableAutoFormat::operator=( const SwTableAutoFormat& rNew )
{
    if (&rNew == this)
        return *this;

    for( sal_uInt8 n = 0; n < 16; ++n )
    {
        if( m_aBoxAutoFormat[ n ] )
            delete m_aBoxAutoFormat[ n ];

        SwBoxAutoFormat* pFormat = rNew.m_aBoxAutoFormat[ n ];
        if( pFormat )      // if is set -> copy
            m_aBoxAutoFormat[ n ] = new SwBoxAutoFormat( *pFormat );
        else            // else default
            m_aBoxAutoFormat[ n ] = nullptr;
    }

    m_aName = rNew.m_aName;
    m_nStrResId = rNew.m_nStrResId;
    m_aCachedUIName = rNew.m_aCachedUIName;
    m_aCachedUILanguage = rNew.m_aCachedUILanguage;
    m_bInclFont = rNew.m_bInclFont;
    m_bInclJustify = rNew.m_bInclJustify;
    m_bInclFrame = rNew.m_bInclFrame;
    m_bInclBackground = rNew.m_bInclBackground;
    m_bInclValueFormat = rNew.m_bInclValueFormat;
    m_bInclWidthHeight = rNew.m_bInclWidthHeight;

    m_aKeepWithNextPara.reset(rNew.m_aKeepWithNextPara->Clone());
    m_aRepeatHeading = rNew.m_aRepeatHeading;
    m_bLayoutSplit = rNew.m_bLayoutSplit;
    m_bRowSplit = rNew.m_bRowSplit;
    m_bCollapsingBorders = rNew.m_bCollapsingBorders;
    m_aShadow.reset(rNew.m_aShadow->Clone());
    m_bHidden = rNew.m_bHidden;
    m_bUserDefined = rNew.m_bUserDefined;

    return *this;
}

SwTableAutoFormat::~SwTableAutoFormat()
{
    SwBoxAutoFormat** ppFormat = m_aBoxAutoFormat;
    for( sal_uInt8 n = 0; n < 16; ++n, ++ppFormat )
        if( *ppFormat )
            delete *ppFormat;
}

void SwTableAutoFormat::DisableAll()
{
    SetFont(false);
    SetJustify(false);
    SetFrame(false);
    SetBackground(false);
    SetValueFormat(false);
    SetWidthHeight(false);
}

void SwTableAutoFormat::SetBoxFormat( const SwBoxAutoFormat& rNew, sal_uInt8 nPos )
{
    OSL_ENSURE( nPos < 16, "wrong area" );

    SwBoxAutoFormat* pFormat = m_aBoxAutoFormat[ nPos ];
    if( pFormat )      // if is set -> copy
        *m_aBoxAutoFormat[ nPos ] = rNew;
    else            // else set anew
        m_aBoxAutoFormat[ nPos ] = new SwBoxAutoFormat( rNew );
}

const SwBoxAutoFormat& SwTableAutoFormat::GetBoxFormat( sal_uInt8 nPos ) const
{
    OSL_ENSURE( nPos < 16, "wrong area" );

    SwBoxAutoFormat* pFormat = m_aBoxAutoFormat[ nPos ];
    if( pFormat )      // if is set -> copy
        return *pFormat;
    // else return the default
    return SwTableAutoFormat::GetDefaultBoxFormat();
}

SwBoxAutoFormat& SwTableAutoFormat::GetBoxFormat( sal_uInt8 nPos )
{
    SAL_WARN_IF(!(nPos < 16), "sw.core", "GetBoxFormat wrong area");

    SwBoxAutoFormat** pFormat = &m_aBoxAutoFormat[ nPos ];
    if( !*pFormat )
        *pFormat = new SwBoxAutoFormat(SwTableAutoFormat::GetDefaultBoxFormat());
    return **pFormat;
}

const SwBoxAutoFormat& SwTableAutoFormat::GetDefaultBoxFormat()
{
    if(!s_pDefaultBoxAutoFormat)
        s_pDefaultBoxAutoFormat = new SwBoxAutoFormat;

    return *s_pDefaultBoxAutoFormat;
}

void SwTableAutoFormat::UpdateFromSet( sal_uInt8 nPos,
                                    const SfxItemSet& rSet,
                                    SwTableAutoFormatUpdateFlags eFlags,
                                    SvNumberFormatter const * pNFormatr)
{
    OSL_ENSURE( nPos < 16, "wrong area" );

    SwBoxAutoFormat* pFormat = m_aBoxAutoFormat[ nPos ];
    if( !pFormat )     // if is set -> copy
    {
        pFormat = new SwBoxAutoFormat;
        m_aBoxAutoFormat[ nPos ] = pFormat;
    }

    SwAutoFormatProps& rBoxProps = pFormat->GetProps();

    if( SwTableAutoFormatUpdateFlags::Char & eFlags )
    {
        rBoxProps.SetFont( rSet.Get( RES_CHRATR_FONT ) );
        rBoxProps.SetHeight( rSet.Get( RES_CHRATR_FONTSIZE ) );
        rBoxProps.SetWeight( rSet.Get( RES_CHRATR_WEIGHT ) );
        rBoxProps.SetPosture( rSet.Get( RES_CHRATR_POSTURE ) );
        rBoxProps.SetCJKFont( rSet.Get( RES_CHRATR_CJK_FONT ) );
        rBoxProps.SetCJKHeight( rSet.Get( RES_CHRATR_CJK_FONTSIZE ) );
        rBoxProps.SetCJKWeight( rSet.Get( RES_CHRATR_CJK_WEIGHT ) );
        rBoxProps.SetCJKPosture( rSet.Get( RES_CHRATR_CJK_POSTURE ) );
        rBoxProps.SetCTLFont( rSet.Get( RES_CHRATR_CTL_FONT ) );
        rBoxProps.SetCTLHeight( rSet.Get( RES_CHRATR_CTL_FONTSIZE ) );
        rBoxProps.SetCTLWeight( rSet.Get( RES_CHRATR_CTL_WEIGHT ) );
        rBoxProps.SetCTLPosture( rSet.Get( RES_CHRATR_CTL_POSTURE ) );
        rBoxProps.SetUnderline( rSet.Get( RES_CHRATR_UNDERLINE ) );
        rBoxProps.SetOverline( rSet.Get( RES_CHRATR_OVERLINE ) );
        rBoxProps.SetCrossedOut( rSet.Get( RES_CHRATR_CROSSEDOUT ) );
        rBoxProps.SetContour( rSet.Get( RES_CHRATR_CONTOUR ) );
        rBoxProps.SetShadowed( rSet.Get( RES_CHRATR_SHADOWED ) );
        rBoxProps.SetColor( rSet.Get( RES_CHRATR_COLOR ) );
        rBoxProps.SetAdjust( rSet.Get( RES_PARATR_ADJUST ) );
    }
    if( !(SwTableAutoFormatUpdateFlags::Box & eFlags) )
        return;

    rBoxProps.SetBox( rSet.Get( RES_BOX ) );
// FIXME - add attribute IDs for the diagonal line items
//        rBoxProps.SetTLBR( (SvxLineItem&)rSet.Get( RES_... ) );
//        rBoxProps.SetBLTR( (SvxLineItem&)rSet.Get( RES_... ) );
    rBoxProps.SetBackground( rSet.Get( RES_BACKGROUND ) );
    rBoxProps.SetTextOrientation(rSet.Get(RES_FRAMEDIR));
    rBoxProps.SetVerticalAlignment(rSet.Get(RES_VERT_ORIENT));

    const SwTableBoxNumFormat* pNumFormatItem;
    const SvNumberformat* pNumFormat = nullptr;
    if( pNFormatr && (pNumFormatItem = rSet.GetItemIfSet( RES_BOXATR_FORMAT )) &&
        nullptr != (pNumFormat = pNFormatr->GetEntry( pNumFormatItem->GetValue() )) )
        rBoxProps.SetValueFormat( pNumFormat->GetFormatstring(),
                                pNumFormat->GetLanguage(),
                                ::GetAppLanguage());
    else
    {
        // default
        rBoxProps.SetValueFormat( OUString(), LANGUAGE_SYSTEM,
                              ::GetAppLanguage() );
    }

    // we cannot handle the rest, that's specific to StarCalc
}

void SwTableAutoFormat::UpdateToSet(const sal_uInt8 nPos, const bool bCellSpansToEndV, const bool bCellSpansToEndH, SfxItemSet& rSet,
                                 SwTableAutoFormatUpdateFlags eFlags, SvNumberFormatter* pNFormatr) const
{
    const SwAutoFormatProps& rChg = GetBoxFormat(nPos).GetProps();

    if( SwTableAutoFormatUpdateFlags::Char & eFlags )
    {
        const bool bDefinedOnly = bool(SwTableAutoFormatUpdateFlags::DefinedOnly & eFlags);
        auto put = [&rChg, &rSet, bDefinedOnly](AutoFormatItem eItem, const SfxPoolItem& rItem)
        {
            if (!bDefinedOnly || rChg.IsDefined(eItem))
                rSet.Put(rItem);
        };
        // With no CJK or CTL font of its own, a box format reuses the Western size, weight
        // and posture for those scripts; each of those follows its Western source's own
        // defined state.
        auto putAsWhich = [&rChg, &rSet, bDefinedOnly](AutoFormatItem eItem, const SfxPoolItem& rItem,
                                                        sal_uInt16 nWhich)
        {
            if (!bDefinedOnly || rChg.IsDefined(eItem))
                rSet.Put(rItem.CloneSetWhich(nWhich));
        };

        if( IsFont() )
        {
            put( AutoFormatItem::Font, rChg.GetFont() );
            put( AutoFormatItem::Height, rChg.GetHeight() );
            put( AutoFormatItem::Weight, rChg.GetWeight() );
            put( AutoFormatItem::Posture, rChg.GetPosture() );
            // do not insert empty CJK font
            const SvxFontItem& rCJKFont = rChg.GetCJKFont();
            if (!rCJKFont.GetStyleName().isEmpty())
            {
                put( AutoFormatItem::CJKFont, rChg.GetCJKFont() );
                put( AutoFormatItem::CJKHeight, rChg.GetCJKHeight() );
                put( AutoFormatItem::CJKWeight, rChg.GetCJKWeight() );
                put( AutoFormatItem::CJKPosture, rChg.GetCJKPosture() );
            }
            else
            {
                putAsWhich( AutoFormatItem::Height, rChg.GetHeight(), RES_CHRATR_CJK_FONTSIZE );
                putAsWhich( AutoFormatItem::Weight, rChg.GetWeight(), RES_CHRATR_CJK_WEIGHT );
                putAsWhich( AutoFormatItem::Posture, rChg.GetPosture(), RES_CHRATR_CJK_POSTURE );
            }
            // do not insert empty CTL font
            const SvxFontItem& rCTLFont = rChg.GetCTLFont();
            if (!rCTLFont.GetStyleName().isEmpty())
            {
                put( AutoFormatItem::CTLFont, rChg.GetCTLFont() );
                put( AutoFormatItem::CTLHeight, rChg.GetCTLHeight() );
                put( AutoFormatItem::CTLWeight, rChg.GetCTLWeight() );
                put( AutoFormatItem::CTLPosture, rChg.GetCTLPosture() );
            }
            else
            {
                putAsWhich( AutoFormatItem::Height, rChg.GetHeight(), RES_CHRATR_CTL_FONTSIZE );
                putAsWhich( AutoFormatItem::Weight, rChg.GetWeight(), RES_CHRATR_CTL_WEIGHT );
                putAsWhich( AutoFormatItem::Posture, rChg.GetPosture(), RES_CHRATR_CTL_POSTURE );
            }
            put( AutoFormatItem::Underline, rChg.GetUnderline() );
            put( AutoFormatItem::Overline, rChg.GetOverline() );
            put( AutoFormatItem::CrossedOut, rChg.GetCrossedOut() );
            put( AutoFormatItem::Contour, rChg.GetContour() );
            put( AutoFormatItem::Shadowed, rChg.GetShadowed() );
            put( AutoFormatItem::Color, rChg.GetColor() );
        }
        if( IsJustify() )
            put( AutoFormatItem::Adjust, rChg.GetAdjust() );
    }

    if( !(SwTableAutoFormatUpdateFlags::Box & eFlags) )
        return;

    if( IsFrame() )
    {
        SvxBoxItem aAutoFormatBox = rChg.GetBox();

        // No format box is adequate to specify the borders of single column/row tables (or cells
        // that span to the respective end), so combine first/last.
        if (bCellSpansToEndV || bCellSpansToEndH)
        {
            sal_uInt8 nLastRowOrColumnId = 15; //LAST_ROW_END_COLUMN
            if (!bCellSpansToEndV)
                nLastRowOrColumnId = (nPos / 4 * 4) + 3; //LAST COLUMN (3, 7, 11, 15)
            else if (!bCellSpansToEndH)
                nLastRowOrColumnId = (nPos % 4) + 12; //LAST ROW (12, 13, 14, 15)

            assert(nLastRowOrColumnId < 16);
            const SvxBoxItem& aLastAutoFormatBox(GetBoxFormat(nLastRowOrColumnId).GetProps().GetBox());
            if (bCellSpansToEndV)
                aAutoFormatBox.SetLine( aLastAutoFormatBox.GetLine(SvxBoxItemLine::BOTTOM), SvxBoxItemLine::BOTTOM );
            if (bCellSpansToEndH)
                aAutoFormatBox.SetLine( aLastAutoFormatBox.GetLine(SvxBoxItemLine::RIGHT), SvxBoxItemLine::RIGHT );
        }

        rSet.Put( aAutoFormatBox );
// FIXME - uncomment the lines to put the diagonal line items
//            rSet.Put( rChg.GetTLBR() );
//            rSet.Put( rChg.GetBLTR() );
    }
    if( IsBackground() )
        rSet.Put( rChg.GetBackground() );

    rSet.Put(rChg.GetTextOrientation());

    // Do not put a VertAlign when it has default value.
    // It prevents the export of default value by automatic cell-styles export.
    if (rChg.GetVerticalAlignment().GetVertOrient() != GetDefaultBoxFormat().GetProps().GetVerticalAlignment().GetVertOrient())
        rSet.Put(rChg.GetVerticalAlignment());

    if( !(IsValueFormat() && pNFormatr) )
        return;

    OUString sFormat;
    LanguageType eLng, eSys;
    rChg.GetValueFormat( sFormat, eLng, eSys );
    if( !sFormat.isEmpty() )
    {
        SvNumFormatType nType;
        bool bNew;
        sal_Int32 nCheckPos;
        sal_uInt32 nKey = pNFormatr->GetIndexPuttingAndConverting( sFormat, eLng,
                                                                eSys, nType, bNew, nCheckPos);
        rSet.Put( SwTableBoxNumFormat( nKey ));
    }
    else
        rSet.ClearItem( RES_BOXATR_FORMAT );

    // we cannot handle the rest, that's specific to StarCalc
}

void SwTableAutoFormat::RestoreTableProperties(SwTable &table) const
{
    SwTableFormat* pFormat = table.GetFrameFormat();
    if (!pFormat)
        return;

    SwDoc& rDoc = pFormat->GetDoc();

    SfxItemSet rSet(rDoc.GetAttrPool(), aTableSetRange);

    rSet.Put(SwFormatLayoutSplit(m_bLayoutSplit));
    rSet.Put(SfxBoolItem(RES_COLLAPSING_BORDERS, m_bCollapsingBorders));
    if ( m_aKeepWithNextPara->GetValue() )
        rSet.Put(*m_aKeepWithNextPara);
    rSet.Put(*m_aShadow);

    pFormat->SetFormatAttr(rSet);

    if (SwEditShell *pShell = rDoc.GetEditShell())
        rDoc.SetRowSplit(*pShell->getShellCursor(false), SwFormatRowSplit(m_bRowSplit));

    table.SetRowsToRepeat(m_aRepeatHeading);
}

void SwTableAutoFormat::StoreTableProperties(const SwTable &table)
{
    SwTableFormat* pFormat = table.GetFrameFormat();
    if (!pFormat)
        return;

    SwDoc& rDoc = pFormat->GetDoc();

    SwEditShell *pShell = rDoc.GetEditShell();
    std::unique_ptr<SwFormatRowSplit> pRowSplit(pShell ? SwDoc::GetRowSplit(*pShell->getShellCursor(false)) : nullptr);
    m_bRowSplit = pRowSplit && pRowSplit->GetValue();
    pRowSplit.reset();

    const SfxItemSet &rSet = pFormat->GetAttrSet();

    const SwFormatLayoutSplit &layoutSplit = rSet.Get(RES_LAYOUT_SPLIT);
    m_bLayoutSplit = layoutSplit.GetValue();
    m_bCollapsingBorders = rSet.Get(RES_COLLAPSING_BORDERS).GetValue();

    m_aKeepWithNextPara.reset(rSet.Get(RES_KEEP).Clone());
    m_aRepeatHeading = table.GetRowsToRepeat();
    m_aShadow.reset(rSet.Get(RES_SHADOW).Clone());
}

bool SwTableAutoFormat::FirstRowEndColumnIsRow()
{
    return GetBoxFormat(3).GetProps() == GetBoxFormat(2).GetProps();
}
bool SwTableAutoFormat::FirstRowStartColumnIsRow()
{
    return GetBoxFormat(0).GetProps() == GetBoxFormat(1).GetProps();
}
bool SwTableAutoFormat::LastRowEndColumnIsRow()
{
    return GetBoxFormat(14).GetProps() == GetBoxFormat(15).GetProps();
}
bool SwTableAutoFormat::LastRowStartColumnIsRow()
{
    return GetBoxFormat(12).GetProps() == GetBoxFormat(13).GetProps();
}
bool SwTableAutoFormat::HasHeaderRow() const
{   // Wild guessing for PDF export:
    // is first-odd different from odd-odd (or first-even from odd-even)?
    // It would be vastly better to do like SdrTableObj and have flags that
    // determine which "special" styles apply, instead of horrible guessing.
    return !(GetBoxFormat(2).GetProps() == GetBoxFormat(10).GetProps())
        || !(GetBoxFormat(1).GetProps() == GetBoxFormat(9).GetProps());
}
bool SwTableAutoFormat::HasHeaderColumn() const
{   // is even-first different from even-odd (or odd-first from odd-odd)?
    return !(GetBoxFormat(4).GetProps() == GetBoxFormat(6).GetProps())
        || !(GetBoxFormat(8).GetProps() == GetBoxFormat(10).GetProps());
}

bool SwTableAutoFormat::Load( SvStream& rStream, const SwAfVersions& rVersions )
{
    sal_uInt16  nVal = 0;
    rStream.ReadUInt16( nVal );
    bool bRet = ERRCODE_NONE == rStream.GetError();

    if( bRet && (nVal == AUTOFORMAT_DATA_ID_X ||
            (AUTOFORMAT_DATA_ID_504 <= nVal && nVal <= AUTOFORMAT_DATA_ID)) )
    {
        bool b;
        // --- from 680/dr25 on: store strings as UTF-8
        rtl_TextEncoding eCharSet = (nVal >= AUTOFORMAT_ID_680DR25) ? RTL_TEXTENCODING_UTF8 : rStream.GetStreamEncoding();
        m_aName = TableStyleName(rStream.ReadUniOrByteString( eCharSet ));
        if( AUTOFORMAT_DATA_ID_552 <= nVal )
        {
            rStream.ReadUInt16( m_nStrResId );
            // start from 3d because default is added via constructor
            if( m_nStrResId < sal_uInt16(SwPoolFormatId::TABLESTYLE_END - SwPoolFormatId::TABLESTYLE_3D) )
            {
                m_aName = TableStyleName(SwStyleNameMapper::GetUIName(SwPoolFormatId::TABLESTYLE_3D + m_nStrResId, ProgName(m_aName.toString())).toString());
            }
            else
                m_nStrResId = USHRT_MAX;
        }
        rStream.ReadCharAsBool( b ); m_bInclFont = b;
        rStream.ReadCharAsBool( b ); m_bInclJustify = b;
        rStream.ReadCharAsBool( b ); m_bInclFrame = b;
        rStream.ReadCharAsBool( b ); m_bInclBackground = b;
        rStream.ReadCharAsBool( b ); m_bInclValueFormat = b;
        rStream.ReadCharAsBool( b ); m_bInclWidthHeight = b;

        if (nVal >= AUTOFORMAT_DATA_ID_31005 && WriterSpecificBlockExists(rStream))
        {
            //this only exists for file format compat
            SvxFormatBreakItem aBreak(SvxBreak::NONE, RES_BREAK);
            legacy::SvxFormatBreak::Create(aBreak, rStream, AUTOFORMAT_FILE_VERSION);
            legacy::SvxFormatKeep::Create(*m_aKeepWithNextPara, rStream, AUTOFORMAT_FILE_VERSION);

            rStream.ReadUInt16( m_aRepeatHeading ).ReadCharAsBool( m_bLayoutSplit ).ReadCharAsBool( m_bRowSplit ).ReadCharAsBool( m_bCollapsingBorders );

            legacy::SvxShadow::Create(*m_aShadow, rStream, AUTOFORMAT_FILE_VERSION);
        }

        bRet = ERRCODE_NONE== rStream.GetError();

        for( sal_uInt8 i = 0; bRet && i < 16; ++i )
        {
            SwBoxAutoFormat* pFormat = new SwBoxAutoFormat;
            bRet = pFormat->GetProps().Load( rStream, rVersions, nVal );
            if( bRet )
                m_aBoxAutoFormat[ i ] = pFormat;
            else
            {
                delete pFormat;
                break;
            }
        }
    }
    m_bUserDefined = false;
    return bRet;
}

bool SwTableAutoFormat::Save( SvStream& rStream, sal_uInt16 fileVersion ) const
{
    rStream.WriteUInt16( AUTOFORMAT_DATA_ID );
    // --- from 680/dr25 on: store strings as UTF-8
    write_uInt16_lenPrefixed_uInt8s_FromOUString(rStream, m_aName.toString(),
        RTL_TEXTENCODING_UTF8 );
    rStream.WriteUInt16( m_nStrResId );
    rStream.WriteBool( m_bInclFont );
    rStream.WriteBool( m_bInclJustify );
    rStream.WriteBool( m_bInclFrame );
    rStream.WriteBool( m_bInclBackground );
    rStream.WriteBool( m_bInclValueFormat );
    rStream.WriteBool( m_bInclWidthHeight );

    {
        WriterSpecificAutoFormatBlock block(rStream);
        //this only exists for file format compat
        SvxFormatBreakItem aBreak(SvxBreak::NONE, RES_BREAK);
        legacy::SvxFormatBreak::Store(aBreak, rStream, legacy::SvxFormatBreak::GetVersion(fileVersion));
        legacy::SvxFormatKeep::Store(*m_aKeepWithNextPara, rStream, legacy::SvxFormatKeep::GetVersion(fileVersion));
        rStream.WriteUInt16( m_aRepeatHeading ).WriteBool( m_bLayoutSplit ).WriteBool( m_bRowSplit ).WriteBool( m_bCollapsingBorders );
        legacy::SvxShadow::Store(*m_aShadow, rStream, legacy::SvxShadow::GetVersion(fileVersion));
    }

    bool bRet = ERRCODE_NONE == rStream.GetError();

    for( int i = 0; bRet && i < 16; ++i )
    {
        const SwBoxAutoFormat* pFormat = m_aBoxAutoFormat[ i ];
        if (!pFormat)     // if not set -> write default
            pFormat = &SwTableAutoFormat::GetDefaultBoxFormat();
        bRet = pFormat->GetProps().Save( rStream, fileVersion );
    }
    return bRet;
}

OUString SwTableAutoFormat::GetTableTemplateCellSubName(const SwBoxAutoFormat& rBoxFormat) const
{
    sal_Int32 nIndex = 0;
    for (; nIndex < 16; ++nIndex)
        if (m_aBoxAutoFormat[nIndex] == &rBoxFormat) break;

    // box format doesn't belong to this table format
    if (16 <= nIndex)
        return OUString();

    const std::vector<sal_Int32> aTableTemplateMap = GetTableTemplateMap();
    for (size_t i=0; i < aTableTemplateMap.size(); ++i)
    {
        if (aTableTemplateMap[i] == nIndex)
            return "." + OUString::number(i + 1);
    }

    // box format doesn't belong to a table template
    return OUString();
}

/*
 * Mapping schema
 *          0            1            2           3           4           5
 *      +-----------------------------------------------------------------------+
 *   0  |   FRSC    |  FR       |  FREC     |           |           |  FRENC    |
 *      +-----------------------------------------------------------------------+
 *   1  |   FC      |  ER       |  EC       |           |           |  LC       |
 *      +-----------------------------------------------------------------------+
 *   2  |   OR      |  OC       |  BODY     |           |           |  BCKG     |
 *      +-----------------------------------------------------------------------+
 *   3  |           |           |           |           |           |           |
 *      +-----------------------------------------------------------------------+
 *   4  |           |           |           |           |           |           |
 *      +-----------------------------------------------------------------------+
 *   5  |   LRSC    |  LR       |  LREC     |           |           |  LRENC    |
 *      +-----------+-----------+-----------+-----------+-----------+-----------+
 * ODD  = 1, 3, 5, ...
 * EVEN = 2, 4, 6, ...
 */
const std::vector<sal_Int32> & SwTableAutoFormat::GetTableTemplateMap()
{
    static std::vector<sal_Int32> const aTableTemplateMap
    {
        1 , // FIRST_ROW              // FR
        13, // LAST_ROW               // LR
        4 , // FIRST_COLUMN           // FC
        7 , // LAST_COLUMN            // LC
        5 , // EVEN_ROWS              // ER
        8 , // ODD_ROWS               // OR
        6 , // EVEN_COLUMNS           // EC
        9 , // ODD_COLUMNS            // OC
        10, // BODY
        11, // BACKGROUND             // BCKG
        0 , // FIRST_ROW_START_COLUMN // FRSC
        3 , // FIRST_ROW_END_COLUMN   // FRENC
        12, // LAST_ROW_START_COLUMN  // LRSC
        15, // LAST_ROW_END_COLUMN    // LRENC
        2 , // FIRST_ROW_EVEN_COLUMN  // FREC
        14, // LAST_ROW_EVEN_COLUMN   // LREC
    };
    return aTableTemplateMap;
}

sal_uInt8 SwTableAutoFormat::CountPos(sal_uInt32 nCol, sal_uInt32 nCols, sal_uInt32 nRow,
                                      sal_uInt32 nRows)
{
    sal_uInt8 nRet = static_cast<sal_uInt8>(
        !nRow ? 0 : ((nRow + 1 == nRows) ? 12 : (4 * (1 + ((nRow - 1) & 1)))));
    nRet = nRet
           + static_cast<sal_uInt8>(!nCol ? 0 : (nCol + 1 == nCols ? 3 : (1 + ((nCol - 1) & 1))));
    return nRet;
}

sal_uInt8 SwTableAutoFormat::GetTableStyleRowRole(size_t nRow, size_t nRows,
                                                   const SwTableStyleSettings& rSettings)
{
    RowColRole eRole;
    if (!nRow)
        eRole = RowColRole::First;
    else if (nRow + 1 == nRows)
        eRole = RowColRole::Last;
    else
        eRole = (nRow - 1) & 1 ? RowColRole::BandB : RowColRole::BandA;

    if (eRole == RowColRole::First && !rSettings.m_bUseFirstRowStyle)
        eRole = RowColRole::BandA;
    else if (eRole == RowColRole::Last && !rSettings.m_bUseLastRowStyle)
        eRole = RowColRole::BandB;

    if ((eRole == RowColRole::BandA || eRole == RowColRole::BandB) && !rSettings.m_bUseRowBandingStyle)
        eRole = RowColRole::BandA;

    return static_cast<sal_uInt8>(eRole);
}

sal_uInt8 SwTableAutoFormat::GetTableStyleColRole(size_t nCol, size_t nCols,
                                                   const SwTableStyleSettings& rSettings)
{
    RowColRole eRole;
    if (!nCol)
        eRole = RowColRole::First;
    else if (nCol + 1 == nCols)
        eRole = RowColRole::Last;
    else
        eRole = (nCol - 1) & 1 ? RowColRole::BandB : RowColRole::BandA;

    if (eRole == RowColRole::First && !rSettings.m_bUseFirstColumnStyle)
        eRole = RowColRole::BandA;
    else if (eRole == RowColRole::Last && !rSettings.m_bUseLastColumnStyle)
        eRole = RowColRole::BandB;

    if ((eRole == RowColRole::BandA || eRole == RowColRole::BandB) && !rSettings.m_bUseColumnBandingStyle)
        eRole = RowColRole::BandA;

    return static_cast<sal_uInt8>(eRole);
}

OUString SwTableAutoFormat::MakeDocxStyleId(std::u16string_view rName)
{
    if (rName == u"Grid Table Light")
        return u"TableGridLight"_ustr;
    return OUString(rName).replaceAll(u" Accent ", u"-Accent").replaceAll(u" ", u"");
}

void SwTableAutoFormat::SetXObject(rtl::Reference<SwXTextTableStyle> const& xObject)
{
    m_xUnoTextTableStyle = xObject.get();
}

struct SwTableAutoFormatTable::Impl
{
    std::vector<std::unique_ptr<SwTableAutoFormat>> m_AutoFormats;

    Impl();
    Impl(const Impl& rOther);

    void Load();
    bool Save() const;

private:
    SAL_DLLPRIVATE bool Load(SvStream& rStream);
    SAL_DLLPRIVATE bool Save(SvStream& rStream) const;
};

size_t SwTableAutoFormatTable::size() const
{
    return m_pImpl->m_AutoFormats.size();
}

SwTableAutoFormat const& SwTableAutoFormatTable::operator[](size_t const i) const
{
    return *m_pImpl->m_AutoFormats[i];
}

SwTableAutoFormat      & SwTableAutoFormatTable::operator[](size_t const i)
{
    return *m_pImpl->m_AutoFormats[i];
}

void SwTableAutoFormatTable::AddAutoFormat(const SwTableAutoFormat& rTableStyle)
{
    // don't insert when we already have style of this name
    if (FindAutoFormat(rTableStyle.GetName()))
        return;

    InsertAutoFormat(size(), std::make_unique<SwTableAutoFormat>(rTableStyle));
}

void SwTableAutoFormatTable::InsertAutoFormat(size_t const i, std::unique_ptr<SwTableAutoFormat> pFormat)
{
    m_pImpl->m_AutoFormats.insert(m_pImpl->m_AutoFormats.begin() + i, std::move(pFormat));
}

void SwTableAutoFormatTable::EraseAutoFormat(size_t const i)
{
    m_pImpl->m_AutoFormats.erase(m_pImpl->m_AutoFormats.begin() + i);
}

void SwTableAutoFormatTable::EraseAutoFormat(const TableStyleName& rName)
{
    auto iter = std::find_if(m_pImpl->m_AutoFormats.begin(), m_pImpl->m_AutoFormats.end(),
        [&rName](const std::unique_ptr<SwTableAutoFormat>& rpFormat) { return rpFormat->GetName() == rName; });
    if (iter != m_pImpl->m_AutoFormats.end())
    {
        m_pImpl->m_AutoFormats.erase(iter);
        return;
    }
    SAL_INFO("sw.core", "SwTableAutoFormatTable::EraseAutoFormat, SwTableAutoFormat with given name not found");
}

std::unique_ptr<SwTableAutoFormat> SwTableAutoFormatTable::ReleaseAutoFormat(size_t const i)
{
    auto const iter(m_pImpl->m_AutoFormats.begin() + i);
    std::unique_ptr<SwTableAutoFormat> pRet(std::move(*iter));
    m_pImpl->m_AutoFormats.erase(iter);
    return pRet;
}

std::unique_ptr<SwTableAutoFormat> SwTableAutoFormatTable::ReleaseAutoFormat(const TableStyleName& rName)
{
    std::unique_ptr<SwTableAutoFormat> pRet;
    auto iter = std::find_if(m_pImpl->m_AutoFormats.begin(), m_pImpl->m_AutoFormats.end(),
        [&rName](const std::unique_ptr<SwTableAutoFormat>& rpFormat) { return rpFormat->GetName() == rName; });
    if (iter != m_pImpl->m_AutoFormats.end())
    {
        pRet = std::move(*iter);
        m_pImpl->m_AutoFormats.erase(iter);
    }
    return pRet;
}

const SwTableAutoFormat* SwTableAutoFormatTable::FindAutoFormat(const TableStyleName& rName) const
{
    for (const auto &rFormat : m_pImpl->m_AutoFormats)
    {
        if (rFormat->GetName() == rName)
            return rFormat.get();
    }

    return nullptr;
}

SwTableAutoFormat* SwTableAutoFormatTable::FindEditableAutoFormat(const TableStyleName& rName)
{
    // Search without write access: the styles are copied only when the name is found
    const auto& rFormats = std::as_const(m_pImpl)->m_AutoFormats;
    for (size_t i = 0; i < rFormats.size(); ++i)
    {
        if (rFormats[i]->GetName() == rName)
            return &(*this)[i]; // non-const operator[] ends the sharing
    }

    return nullptr;
}

const SwTableAutoFormat* SwTableAutoFormatTable::FindAutoFormatByUIName(const UIName& rUIName) const
{
    for (const auto &rFormat : m_pImpl->m_AutoFormats)
    {
        if (rFormat->GetUIName() == rUIName)
            return rFormat.get();
    }

    return nullptr;
}

namespace
{
struct CatalogNamePart
{
    std::u16string_view aEnglish;
    TranslateId aTranslateId;
};

// The families a built-in catalog style name starts with.
const CatalogNamePart g_aCatalogFamilies[] = {
    { u"Colorful Grid", STR_TABSTYLE_CATALOG_COLORFUL_GRID },
    { u"Colorful List", STR_TABSTYLE_CATALOG_COLORFUL_LIST },
    { u"Colorful Shading", STR_TABSTYLE_CATALOG_COLORFUL_SHADING },
    { u"Dark List", STR_TABSTYLE_CATALOG_DARK_LIST },
    { u"Grid Table", STR_TABSTYLE_CATALOG_GRID_TABLE },
    { u"Grid Table Light", STR_TABSTYLE_CATALOG_GRID_TABLE_LIGHT },
    { u"Light Grid", STR_TABSTYLE_CATALOG_LIGHT_GRID },
    { u"Light List", STR_TABSTYLE_CATALOG_LIGHT_LIST },
    { u"Light Shading", STR_TABSTYLE_CATALOG_LIGHT_SHADING },
    { u"List Table", STR_TABSTYLE_CATALOG_LIST_TABLE },
    { u"Medium Grid", STR_TABSTYLE_CATALOG_MEDIUM_GRID },
    { u"Medium List", STR_TABSTYLE_CATALOG_MEDIUM_LIST },
    { u"Medium Shading", STR_TABSTYLE_CATALOG_MEDIUM_SHADING },
    { u"Normal Table", STR_TABSTYLE_CATALOG_NORMAL_TABLE },
    { u"Plain Table", STR_TABSTYLE_CATALOG_PLAIN_TABLE },
    { u"Table 3D effects", STR_TABSTYLE_CATALOG_TABLE_3D_EFFECTS },
    { u"Table Classic", STR_TABSTYLE_CATALOG_TABLE_CLASSIC },
    { u"Table Colorful", STR_TABSTYLE_CATALOG_TABLE_COLORFUL },
    { u"Table Columns", STR_TABSTYLE_CATALOG_TABLE_COLUMNS },
    { u"Table Contemporary", STR_TABSTYLE_CATALOG_TABLE_CONTEMPORARY },
    { u"Table Elegant", STR_TABSTYLE_CATALOG_TABLE_ELEGANT },
    { u"Table Grid", STR_TABSTYLE_CATALOG_TABLE_GRID },
    { u"Table List", STR_TABSTYLE_CATALOG_TABLE_LIST },
    { u"Table Professional", STR_TABSTYLE_CATALOG_TABLE_PROFESSIONAL },
    { u"Table Simple", STR_TABSTYLE_CATALOG_TABLE_SIMPLE },
    { u"Table Subtle", STR_TABSTYLE_CATALOG_TABLE_SUBTLE },
    { u"Table Theme", STR_TABSTYLE_CATALOG_TABLE_THEME },
    { u"Table Web", STR_TABSTYLE_CATALOG_TABLE_WEB },
};

// The variant word that can follow the family and its number.
const CatalogNamePart g_aCatalogVariants[] = {
    { u"Light", STR_TABSTYLE_CATALOG_VARIANT_LIGHT },
    { u"Dark", STR_TABSTYLE_CATALOG_VARIANT_DARK },
    { u"Colorful", STR_TABSTYLE_CATALOG_VARIANT_COLORFUL },
};

bool lcl_IsNumber(std::u16string_view rToken)
{
    return !rToken.empty()
           && std::all_of(rToken.begin(), rToken.end(),
                          [](sal_Unicode c) { return rtl::isAsciiDigit(c); });
}
}

SwTableAutoFormat::CatalogGroup SwTableAutoFormat::GetCatalogGroup(const TableStyleName& rName)
{
    const OUString& rModelName = rName.toString();
    if (rModelName.startsWith("Plain Table ") || rModelName == "Table Grid"
        || rModelName == "Grid Table Light")
        return CatalogGroup::Plain;
    if (rModelName.startsWith("Grid Table "))
        return CatalogGroup::Grid;
    if (rModelName.startsWith("List Table "))
        return CatalogGroup::List;
    return CatalogGroup::None;
}

UIName SwTableAutoFormat::GetUIName() const
{
    // Composing the name takes several translated strings, and a style list looks up every
    // style by its shown name, so the name is composed once per UI language.
    const OUString aLanguage = SvtSysLocale().GetUILanguageTag().getBcp47();
    if (m_aCachedUILanguage != aLanguage)
    {
        m_aCachedUIName = GetUIName(m_aName);
        m_aCachedUILanguage = aLanguage;
    }
    return m_aCachedUIName;
}

UIName SwTableAutoFormat::GetUIName(const TableStyleName& rName)
{
    const OUString& rModelName = rName.toString();

    // The longest family that starts the name wins, so that "Grid Table Light" is one family
    // and not "Grid Table" with a variant.
    const CatalogNamePart* pFamily = nullptr;
    for (const CatalogNamePart& rFamily : g_aCatalogFamilies)
    {
        if (!rModelName.startsWith(rFamily.aEnglish))
            continue;
        if (rModelName.getLength() > sal_Int32(rFamily.aEnglish.size())
            && rModelName[rFamily.aEnglish.size()] != ' ')
            continue;
        if (!pFamily || rFamily.aEnglish.size() > pFamily->aEnglish.size())
            pFamily = &rFamily;
    }
    if (!pFamily)
        return UIName(rModelName);

    // What follows the family is a number, a variant and an accent, each of them optional
    // and in this order; anything else means the name is not from the catalog.
    std::vector<std::u16string_view> aTokens;
    std::u16string_view aRest = rModelName.subView(pFamily->aEnglish.size());
    for (size_t nPos = 0; nPos < aRest.size();)
    {
        aTokens.push_back(o3tl::getToken(aRest, u' ', nPos));
        if (aTokens.back().empty())
            aTokens.pop_back();
    }

    OUString aNumber;
    OUString aVariant;
    OUString aAccent;
    size_t nToken = 0;
    if (nToken < aTokens.size() && lcl_IsNumber(aTokens[nToken]))
    {
        aNumber = aTokens[nToken];
        ++nToken;
    }
    if (nToken < aTokens.size())
    {
        for (const CatalogNamePart& rVariant : g_aCatalogVariants)
        {
            if (aTokens[nToken] == rVariant.aEnglish)
            {
                aVariant = SwResId(rVariant.aTranslateId);
                ++nToken;
                break;
            }
        }
    }
    if (nToken + 1 < aTokens.size() && aTokens[nToken] == u"Accent"
        && lcl_IsNumber(aTokens[nToken + 1]))
    {
        aAccent = SwResId(STR_TABSTYLE_CATALOG_ACCENT).replaceFirst("%1", aTokens[nToken + 1]);
        nToken += 2;
    }
    if (nToken != aTokens.size())
        return UIName(rModelName);

    // The translation decides the order of the parts. A missing part leaves two spaces next
    // to each other, or one at an end, and those are collapsed and trimmed.
    const OUString aPattern = SwResId(STR_TABSTYLE_CATALOG_NAME)
                                  .replaceFirst("%FAMILY", SwResId(pFamily->aTranslateId))
                                  .replaceFirst("%NUMBER", aNumber)
                                  .replaceFirst("%VARIANT", aVariant)
                                  .replaceFirst("%ACCENT", aAccent);
    OUStringBuffer aUIName(aPattern.getLength());
    for (sal_Int32 i = 0; i < aPattern.getLength(); ++i)
    {
        if (aPattern[i] == ' ' && (aUIName.isEmpty() || aUIName[aUIName.getLength() - 1] == ' '))
            continue;
        aUIName.append(aPattern[i]);
    }
    if (!aUIName.isEmpty() && aUIName[aUIName.getLength() - 1] == ' ')
        aUIName.setLength(aUIName.getLength() - 1);
    return UIName(aUIName.makeStringAndClear());
}

SwTableAutoFormatTable::~SwTableAutoFormatTable() = default;

SwTableAutoFormatTable::SwTableAutoFormatTable(const SwTableAutoFormatTable&) = default;

SwTableAutoFormatTable::SwTableAutoFormatTable(SwTableAutoFormatTable&&) = default;

SwTableAutoFormatTable::SwTableAutoFormatTable() = default;

SwTableAutoFormatTable::Impl::Impl()
{
    std::unique_ptr<SwTableAutoFormat> pNew(new SwTableAutoFormat(
                TableStyleName(SwStyleNameMapper::GetUIName(SwPoolFormatId::TABLESTYLE_DEFAULT, ProgName()).toString())));

    sal_uInt8 i;

    Color aColor( COL_BLACK );
    SvxBoxItem aBox( RES_BOX );

    aBox.SetAllDistances(55);
    SvxBorderLine aLn( &aColor, SvxBorderLineWidth::VeryThin );
    aBox.SetLine( &aLn, SvxBoxItemLine::LEFT );
    aBox.SetLine( &aLn, SvxBoxItemLine::BOTTOM );

    for( i = 0; i <= 15; ++i )
    {
        aBox.SetLine( i <= 3 ? &aLn : nullptr, SvxBoxItemLine::TOP );
        aBox.SetLine( (3 == ( i & 3 )) ? &aLn : nullptr, SvxBoxItemLine::RIGHT );
        pNew->GetBoxFormat( i ).GetProps().SetBox( aBox );
    }

    pNew->SetUserDefined(false);
    m_AutoFormats.push_back(std::move(pNew));

    Load();
}

SwTableAutoFormatTable::Impl::Impl(const Impl& rOther)
{
    m_AutoFormats.reserve(rOther.m_AutoFormats.size());
    for (const auto& format : rOther.m_AutoFormats)
        m_AutoFormats.emplace_back(new SwTableAutoFormat(*format));
}

bool SwTableAutoFormatTable::Save() const
{
    return m_pImpl->Save();
}

namespace {

/// Writes one package part as a raw byte stream at the given path, creating any storage levels
/// the path needs along the way. The part's text arrives in pieces, which are written one
/// after the other.
void lcl_WriteWordStylesPackagePart(const cpo::uno::Reference<css::embed::XStorage>& xRoot,
                                     std::u16string_view sPath,
                                     std::span<const std::string_view> aPieces)
{
    // Every storage level from the root down to this part's own parent needs its own commit
    // for the part to actually persist - committing only the innermost one leaves the change
    // invisible to its parent storage.
    std::vector<cpo::uno::Reference<css::embed::XStorage>> aStorageChain{ xRoot };
    size_t nStart = 0;
    for (;;)
    {
        const size_t nSlash = sPath.find(u'/', nStart);
        if (nSlash == std::u16string_view::npos)
            break;
        const OUString sSegment(sPath.substr(nStart, nSlash - nStart));
        aStorageChain.push_back(
            aStorageChain.back()->openStorageElement(sSegment, css::embed::ElementModes::READWRITE));
        nStart = nSlash + 1;
    }

    const OUString sName(sPath.substr(nStart));
    cpo::uno::Reference<css::io::XStream> xPartStream
        = aStorageChain.back()->openStreamElement(sName, css::embed::ElementModes::READWRITE);
    cpo::uno::Reference<css::io::XOutputStream> xOut = xPartStream->getOutputStream();
    for (const std::string_view& sPiece : aPieces)
        xOut->writeBytes(cpo::uno::Sequence<sal_Int8>(
            reinterpret_cast<const sal_Int8*>(sPiece.data()), sPiece.size()));
    xOut->closeOutput();

    for (auto it = aStorageChain.rbegin(); it != aStorageChain.rend(); ++it)
    {
        cpo::uno::Reference<css::embed::XTransactedObject> xTransacted(*it, cpo::uno::UNO_QUERY);
        if (xTransacted.is())
            xTransacted->commit();
    }
}

/// The same for a part whose text is in one piece.
void lcl_WriteWordStylesPackagePart(const cpo::uno::Reference<css::embed::XStorage>& xRoot,
                                     std::u16string_view sPath, std::string_view sContent)
{
    lcl_WriteWordStylesPackagePart(xRoot, sPath, std::span<const std::string_view>(&sContent, 1));
}

/// Builds a minimal in-memory DOCX package from the embedded Word table style catalog (see
/// tblwordstylesdata.hxx) and returns it as a fresh, seekable input stream ready to hand to the
/// DOCX import filter.
cpo::uno::Reference<css::io::XInputStream> lcl_BuildWordTableStylesPackage()
{
    // The stream is owned here until the returned OSeekableInputStreamWrapper takes it over at
    // the end, so it stays alive for as long as the caller holds the returned reference, and
    // an exception on the way frees it.
    auto pMemStream = std::make_unique<SvMemoryStream>(64 * 1024, 64 * 1024);
    cpo::uno::Reference<css::io::XStream> xPackageStream(new utl::OStreamWrapper(*pMemStream));

    // A plain zip: the OFOPXML storage format would generate [Content_Types].xml and the
    // _rels parts itself from stream properties and refuses those names, while the parts
    // written here are already complete. The import filter opens the result as a zip too.
    cpo::uno::Reference<css::embed::XStorage> xRoot
        = comphelper::OStorageHelper::GetStorageOfFormatFromStream(
            ZIP_STORAGE_FORMAT_STRING, xPackageStream,
            css::embed::ElementModes::READWRITE | css::embed::ElementModes::TRUNCATE);

    static constexpr OUString sContentTypesXml
        = u"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
          u"<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
          u"<Default Extension=\"rels\" "
          u"ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
          u"<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
          u"<Override PartName=\"/word/document.xml\" "
          u"ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml."
          u"document.main+xml\"/>"
          u"<Override PartName=\"/word/styles.xml\" "
          u"ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml."
          u"styles+xml\"/>"
          u"<Override PartName=\"/word/theme/theme1.xml\" "
          u"ContentType=\"application/vnd.openxmlformats-officedocument.theme+xml\"/>"
          u"</Types>"_ustr;
    static constexpr OUString sRootRelsXml
        = u"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
          u"<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
          u"<Relationship Id=\"rId1\" "
          u"Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/"
          u"officeDocument\" Target=\"word/document.xml\"/>"
          u"</Relationships>"_ustr;
    static constexpr OUString sDocumentRelsXml
        = u"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
          u"<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
          u"<Relationship Id=\"rId1\" "
          u"Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" "
          u"Target=\"styles.xml\"/>"
          u"<Relationship Id=\"rId2\" "
          u"Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/theme\" "
          u"Target=\"theme/theme1.xml\"/>"
          u"</Relationships>"_ustr;

    auto toUtf8 = [](const OUString& s) { return OUStringToOString(s, RTL_TEXTENCODING_UTF8); };
    const OString aContentTypes = toUtf8(sContentTypesXml);
    const OString aRootRels = toUtf8(sRootRelsXml);
    const OString aDocumentRels = toUtf8(sDocumentRelsXml);

    lcl_WriteWordStylesPackagePart(xRoot, u"[Content_Types].xml",
                                    { aContentTypes.getStr(), o3tl::make_unsigned(aContentTypes.getLength()) });
    lcl_WriteWordStylesPackagePart(xRoot, u"_rels/.rels",
                                    { aRootRels.getStr(), o3tl::make_unsigned(aRootRels.getLength()) });
    lcl_WriteWordStylesPackagePart(xRoot, u"word/document.xml", sw::tblwordstylesdata::g_aDocumentXml);
    lcl_WriteWordStylesPackagePart(xRoot, u"word/styles.xml", sw::tblwordstylesdata::g_aStylesXml);
    lcl_WriteWordStylesPackagePart(xRoot, u"word/theme/theme1.xml", sw::tblwordstylesdata::g_aTheme1Xml);
    lcl_WriteWordStylesPackagePart(xRoot, u"word/_rels/document.xml.rels",
                                    { aDocumentRels.getStr(), o3tl::make_unsigned(aDocumentRels.getLength()) });

    cpo::uno::Reference<css::embed::XTransactedObject> xRootTransacted(xRoot, cpo::uno::UNO_QUERY);
    if (xRootTransacted.is())
        xRootTransacted->commit();

    pMemStream->Seek(0);
    return new utl::OSeekableInputStreamWrapper(pMemStream.release(), /*bOwner=*/true);
}

/// Loads Word's built-in table style catalog (embedded as a small DOCX package, see
/// tblwordstylesdata.hxx) through the ordinary DOCX import filter, appending each resulting
/// style to rTarget - the same conversion path a document defining its own custom table style
/// already goes through, so no theme or role resolution logic needs reimplementing here.
void lcl_LoadWordTableStylePresets(std::vector<std::unique_ptr<SwTableAutoFormat>>& rTarget)
{
    cpo::uno::Reference<css::lang::XMultiServiceFactory> xServiceFactory(
        comphelper::getProcessServiceFactory());
    cpo::uno::Reference<cpo::uno::XInterface> xInterface(
        xServiceFactory->createInstance(u"com.sun.star.comp.Writer.WriterFilter"_ustr),
        cpo::uno::UNO_SET_THROW);
    cpo::uno::Reference<css::document::XFilter> xFilter(xInterface, cpo::uno::UNO_QUERY_THROW);
    cpo::uno::Reference<css::document::XImporter> xImporter(xInterface, cpo::uno::UNO_QUERY_THROW);

    SfxObjectShellLock xDocSh(new SwDocShell(SfxObjectCreateMode::INTERNAL));
    if (!xDocSh->DoInitNew(SfxNewDocumentMacros::Disallow))
        return;

    cpo::uno::Reference<css::lang::XComponent> xDstDoc(xDocSh->GetModel(),
                                                        cpo::uno::UNO_QUERY_THROW);
    xImporter->setTargetDocument(xDstDoc);

    cpo::uno::Reference<css::io::XInputStream> xPackageStream = lcl_BuildWordTableStylesPackage();
    const cpo::uno::Sequence<css::beans::PropertyValue> aDescriptor(
        comphelper::InitPropertySequence({ { u"InputStream"_ustr, cpo::uno::Any(xPackageStream) } }));

    try
    {
        if (!xFilter->filter(aDescriptor))
            return;
    }
    catch (const cpo::uno::Exception&)
    {
        TOOLS_WARN_EXCEPTION("sw.core", "lcl_LoadWordTableStylePresets");
        return;
    }

    SwDoc* pImportedDoc = static_cast<SwDocShell*>(&xDocSh)->GetDoc();
    if (!pImportedDoc)
        return;

    // The imported document's own catalog starts as a copy of the module-wide one, so it
    // carries the built-in default style too; only the styles the import added are new.
    const SwTableAutoFormatTable& rImportedStyles = pImportedDoc->GetTableStyles();
    rTarget.reserve(rTarget.size() + rImportedStyles.size());
    for (size_t i = 0; i < rImportedStyles.size(); ++i)
    {
        const SwTableAutoFormat& rStyle = rImportedStyles[i];
        const bool bAlreadyPresent = std::any_of(rTarget.begin(), rTarget.end(),
            [&rStyle](const std::unique_ptr<SwTableAutoFormat>& rpExisting)
            { return rpExisting->GetName() == rStyle.GetName(); });
        if (bAlreadyPresent)
            continue;
        auto pPreset = std::make_unique<SwTableAutoFormat>(rStyle);
        // These are Word's built-in presets, not user-created styles, like the default one.
        pPreset->SetUserDefined(false);
        // The gallery offers the current generation of the catalog, the Plain, Grid and List
        // tables. The two older generations stay in the catalog for files that refer to
        // them, but are hidden like a hidden paragraph style.
        pPreset->SetHidden(pPreset->GetCatalogGroup() == SwTableAutoFormat::CatalogGroup::None);
        rTarget.push_back(std::move(pPreset));
    }
}

/// True while the Word table style catalog is being imported. Importing it runs the DOCX
/// filter on an internal document, and that document asks the module for the shared table
/// style catalog in turn, which is the very catalog still being built here.
bool g_bLoadingWordTableStylePresets = false;

}

void SwTableAutoFormatTable::Impl::Load()
{
    if (comphelper::IsFuzzing())
        return;
    OUString sNm(AUTOTABLE_FORMAT_NAME);
    SvtPathOptions aOpt;
    if( aOpt.SearchFile( sNm ))
    {
        SfxMedium aStream( sNm, StreamMode::STD_READ );
        Load( *aStream.GetInStream() );
        return;
    }

    // SearchFile() only ever finds a user-config or shared-config copy of this file; a
    // coolwsd kit's per-document jail has no seeded user profile to find one in, so fall back
    // to Word's own built-in table style catalog, embedded as a small DOCX package (see
    // tblwordstylesdata.hxx) rather than shipping our own separate style set.
    //
    // The internal document that import creates gets a catalog holding only the default
    // style built above; the styles it imports are copied into this one afterwards.
    if (g_bLoadingWordTableStylePresets)
        return;
    g_bLoadingWordTableStylePresets = true;
    comphelper::ScopeGuard aResetGuard([] { g_bLoadingWordTableStylePresets = false; });

    try
    {
        lcl_LoadWordTableStylePresets(m_AutoFormats);
    }
    catch (const cpo::uno::Exception&)
    {
        // A failed import leaves the catalog with just the default style.
        TOOLS_WARN_EXCEPTION("sw.core", "loading the built-in table style catalog");
    }
}

bool SwTableAutoFormatTable::Impl::Save() const
{
    if (comphelper::IsFuzzing())
        return false;
    SvtPathOptions aPathOpt;
    const OUString sNm( aPathOpt.GetUserConfigPath() + "/" + AUTOTABLE_FORMAT_NAME );
    SfxMedium aStream(sNm, StreamMode::STD_WRITE );
    bool bRes = Save( *aStream.GetOutStream() ) && aStream.Commit();
    // Drop now out of date default auto format table instance
    SwModule::get()->InvalidateAutoFormatTable();
    return bRes;
}

bool SwTableAutoFormatTable::Impl::Load( SvStream& rStream )
{
    bool bRet = ERRCODE_NONE == rStream.GetError();
    if (bRet)
    {
        // Attention: We need to read a general Header here
        sal_uInt16 nVal = 0;
        rStream.ReadUInt16( nVal );
        bRet = ERRCODE_NONE == rStream.GetError();

        if( bRet )
        {
            SwAfVersions aVersions;

            // Default version is 5.0, unless we detect an old format ID.
            sal_uInt16 nFileVers = SOFFICE_FILEFORMAT_50;
            if(nVal < AUTOFORMAT_ID_31005)
                nFileVers = SOFFICE_FILEFORMAT_40;

            if( nVal == AUTOFORMAT_ID_358 ||
                    (AUTOFORMAT_ID_504 <= nVal && nVal <= AUTOFORMAT_ID) )
            {
                sal_uInt8 nChrSet, nCnt;
                sal_uInt64 nPos = rStream.Tell();
                rStream.ReadUChar( nCnt ).ReadUChar( nChrSet );
                if( rStream.Tell() != nPos + nCnt )
                {
                    OSL_ENSURE( false, "The Header contains more or newer Data" );
                    rStream.Seek( nPos + nCnt );
                }
                rStream.SetStreamEncoding( static_cast<rtl_TextEncoding>(nChrSet) );
                rStream.SetVersion( nFileVers );
            }

            if( nVal == AUTOFORMAT_ID_358 || nVal == AUTOFORMAT_ID_X ||
                    (AUTOFORMAT_ID_504 <= nVal && nVal <= AUTOFORMAT_ID) )
            {
                aVersions.Load( rStream, nVal );        // Item versions

                sal_uInt16 nCount = 0;
                rStream.ReadUInt16( nCount );

                bRet = ERRCODE_NONE== rStream.GetError();
                if (bRet)
                {
                    const size_t nMinRecordSize = sizeof(sal_uInt16);
                    const size_t nMaxRecords = rStream.remainingSize() / nMinRecordSize;
                    if (nCount > nMaxRecords)
                    {
                        SAL_WARN("sw.core", "Parsing error: " << nMaxRecords <<
                                 " max possible entries, but " << nCount << " claimed, truncating");
                        nCount = nMaxRecords;
                    }
                    for (sal_uInt16 i = 0; i < nCount; ++i)
                    {
                        std::unique_ptr<SwTableAutoFormat> pNew(
                            new SwTableAutoFormat( TableStyleName() ));
                        bRet = pNew->Load( rStream, aVersions );
                        if( bRet )
                        {
                            m_AutoFormats.push_back(std::move(pNew));
                        }
                        else
                        {
                            break;
                        }
                    }
                }
            }
            else
            {
                bRet = false;
            }
        }
    }
    return bRet;
}

bool SwTableAutoFormatTable::Impl::Save( SvStream& rStream ) const
{
    bool bRet = ERRCODE_NONE == rStream.GetError();
    if (bRet)
    {
        rStream.SetVersion(AUTOFORMAT_FILE_VERSION);

        // Attention: We need to save a general Header here
        rStream.WriteUInt16( AUTOFORMAT_ID )
               .WriteUChar( 2 ) // Character count of the Header including this value
               .WriteUChar( GetStoreCharSet( ::osl_getThreadTextEncoding() ) );

        bRet = ERRCODE_NONE == rStream.GetError();
        if (!bRet)
            return false;

        // Write this version number for all attributes
        SwAfVersions::Write(rStream, AUTOFORMAT_FILE_VERSION);
        rStream.WriteUInt16( m_AutoFormats.size() - 1 );
        bRet = ERRCODE_NONE == rStream.GetError();

        for (size_t i = 1; bRet && i < m_AutoFormats.size(); ++i)
        {
            SwTableAutoFormat const& rFormat = *m_AutoFormats[i];
            bRet = rFormat.Save(rStream, AUTOFORMAT_FILE_VERSION);
        }
    }
    rStream.FlushBuffer();
    return bRet;
}

SwCellStyleTable::SwCellStyleTable()
{ }

SwCellStyleTable::~SwCellStyleTable()
{
}

size_t SwCellStyleTable::size() const
{
    return m_aCellStyles.size();
}

void SwCellStyleTable::clear()
{
    m_aCellStyles.clear();
}

SwCellStyleDescriptor SwCellStyleTable::operator[](size_t i) const
{
    return SwCellStyleDescriptor(m_aCellStyles[i]);
}

void SwCellStyleTable::AddBoxFormat(const SwBoxAutoFormat& rBoxFormat, const UIName& sName)
{
    m_aCellStyles.emplace_back(sName, std::make_unique<SwBoxAutoFormat>(rBoxFormat));
}

void SwCellStyleTable::RemoveBoxFormat(const OUString& sName)
{
    auto iter = std::find_if(m_aCellStyles.begin(), m_aCellStyles.end(),
        [&sName](const std::pair<UIName, std::unique_ptr<SwBoxAutoFormat>>& rStyle) { return rStyle.first == sName; });
    if (iter != m_aCellStyles.end())
    {
        m_aCellStyles.erase(iter);
        return;
    }
    SAL_INFO("sw.core", "SwCellStyleTable::RemoveBoxFormat, format with given name doesn't exists");
}

UIName SwCellStyleTable::GetBoxFormatName(const SwBoxAutoFormat& rBoxFormat) const
{
    for (size_t i=0; i < m_aCellStyles.size(); ++i)
    {
        if (m_aCellStyles[i].second.get() == &rBoxFormat)
            return m_aCellStyles[i].first;
    }

    // box format not found
    return UIName();
}

SwBoxAutoFormat* SwCellStyleTable::GetBoxFormat(const UIName& sName) const
{
    for (size_t i=0; i < m_aCellStyles.size(); ++i)
    {
        if (m_aCellStyles[i].first == sName)
            return m_aCellStyles[i].second.get();
    }

    return nullptr;
}

void SwCellStyleTable::ChangeBoxFormatName(std::u16string_view sFromName, const UIName& sToName)
{
    if (!GetBoxFormat(sToName))
    {
        SAL_INFO("sw.core", "SwCellStyleTable::ChangeBoxName, box with given name already exists");
        return;
    }
    for (size_t i=0; i < m_aCellStyles.size(); ++i)
    {
        if (m_aCellStyles[i].first == sFromName)
        {
            m_aCellStyles[i].first = sToName;
            // changed successfully
            return;
        }
    }
    SAL_INFO("sw.core", "SwCellStyleTable::ChangeBoxName, box with given name not found");
}
/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
