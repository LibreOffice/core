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

#include <memory>
#include <optional>
#include <com/sun/star/text/HoriOrientation.hpp>
#include <editeng/adjustitem.hxx>
#include <editeng/pgrditem.hxx>
#include <editeng/lrspitem.hxx>
#include <tgrditem.hxx>
#include <paratr.hxx>

#include <fmtline.hxx>
#include <lineinfo.hxx>
#include <charfmt.hxx>
#include <rootfrm.hxx>
#include <pagefrm.hxx>
#include <viewsh.hxx>
#include <viewopt.hxx>
#include <frmatr.hxx>
#include <txtfrm.hxx>
#include <ndtxt.hxx>
#include "inftxt.hxx"
#include "itrpaint.hxx"
#include "txtpaint.hxx"
#include <flyfrm.hxx>
#include "redlnitr.hxx"
#include <redline.hxx>
#include <swmodule.hxx>
#include <tabfrm.hxx>
#include <numrule.hxx>
#include <wrong.hxx>
#include <vcl/lineinfo.hxx>
#include <officecfg/Office/Writer.hxx>
#include <frmtool.hxx>
#include <VectorContext.hxx>
#include <VectorText.hxx>
#include <drawinglayer/primitive2d/Primitive2DContainer.hxx>
#include <drawinglayer/primitive2d/textprimitive2d.hxx>
#include <basegfx/polygon/b2dpolygon.hxx>

#include <EnhancedPDFExportHelper.hxx>

#include <IDocumentRedlineAccess.hxx>
#include <IDocumentSettingAccess.hxx>
#include <IDocumentStylePoolAccess.hxx>

#define REDLINE_DISTANCE 567/4
#define REDLINE_MINDIST  567/10

using namespace ::com::sun::star;

namespace
{
/// The X position of the change bar of rFrame, for a mark position eHor other than NONE.
SwTwips lcl_GetChangeBarX(const SwTextFrame& rFrame, sal_Int16 eHor,
                          std::optional<bool> oIsRightPage)
{
    if (text::HoriOrientation::INSIDE == eHor || text::HoriOrientation::OUTSIDE == eHor)
    {
        if (!oIsRightPage.has_value())
            oIsRightPage = rFrame.FindPageFrame()->OnRightPage();
        if (*oIsRightPage)
            eHor = eHor == text::HoriOrientation::INSIDE ? text::HoriOrientation::LEFT : text::HoriOrientation::RIGHT;
        else
            eHor = eHor == text::HoriOrientation::OUTSIDE ? text::HoriOrientation::LEFT : text::HoriOrientation::RIGHT;
    }
    const SwFrame* pTmpFrame = rFrame.FindTabFrame();
    if (!pTmpFrame)
        pTmpFrame = &rFrame;
    return text::HoriOrientation::LEFT == eHor ? pTmpFrame->getFrameArea().Left() - REDLINE_DISTANCE
                                               : pTmpFrame->getFrameArea().Right() + REDLINE_DISTANCE;
}

/// Change bars are hidden when changes are not shown or the layout hides them.
bool lcl_AreChangeBarsHidden(const SwTextFrame& rFrame)
{
    const IDocumentRedlineAccess& rIDRA = rFrame.GetDoc().getIDocumentRedlineAccess();
    return !IDocumentRedlineAccess::IsShowChanges(rIDRA.GetRedlineFlags())
           || rFrame.getRootFrame()->IsHideRedlines();
}

/// Whether the current line of rLine gets its line number and its change bar painted. Lines
/// of only fly portions are dummy lines, and they get none, except an empty last line.
bool lcl_IsPaintedLine(const SwTextIter& rLine)
{
    // A comment from SwTextFormatter::CalcRealHeight:
    // The dummy flag is set on lines that only contain flyportions. Unfortunately an empty
    // line can be at the end of a paragraph (empty paragraphs or behind a Shift-Return).
    return !rLine.GetCurr()->IsDummy()
           || (!rLine.GetCurr()->GetNext()
               && rLine.GetStart() >= TextFrameIndex(rLine.GetTextFrame()->GetText().getLength()));
}

/// Whether the first node of rFrame, which is a frame without lines, has a tracked change.
bool lcl_HasRedlineWithoutLines(const SwTextFrame& rFrame)
{
    return SwRedlineTable::npos
           != rFrame.GetDoc().getIDocumentRedlineAccess().GetRedlinePos(
               *rFrame.GetTextNodeFirst(), RedlineType::Any);
}
}

static bool bInitFont = true;

namespace {

class SwExtraPainter
{
    SwSaveClip m_aClip;
    SwRect m_aRect;
    const SwTextFrame* m_pTextFrame;
    SwViewShell *m_pSh;
    /// The device the text is measured on, and drawn on when there is no sink.
    OutputDevice& m_rOut;
    /// Takes what is drawn as primitives in place of m_rOut, when set.
    sw::vector::TextSink* m_pSink;
    std::unique_ptr<SwFont> m_pFnt;
    const SwLineNumberInfo &m_rLineInf;
    SwTwips m_nX;
    SwTwips m_nRedX;
    sal_Int32 m_nLineNr;
    sal_uInt16 m_nDivider;
    bool m_bGoLeft;
    bool IsClipChg() const { return m_aClip.IsChg(); }

    SwExtraPainter(const SwExtraPainter&) = delete;
    SwExtraPainter& operator=(const SwExtraPainter&) = delete;

public:
    SwExtraPainter( const SwTextFrame *pFrame, SwViewShell *pVwSh, OutputDevice& rOut,
        sw::vector::TextSink* pSink, const SwLineNumberInfo &rLnInf, const SwRect &rRct,
        sal_Int16 eHor, bool bLnNm );
    SwFont* GetFont() const { return m_pFnt.get(); }
    void IncLineNr() { ++m_nLineNr; }
    bool HasNumber() const {
        assert( m_rLineInf.GetCountBy() != 0 );
        if( m_rLineInf.GetCountBy() == 0 )
            return false;
        return !( m_nLineNr % static_cast<sal_Int32>(m_rLineInf.GetCountBy()) );
    }
    bool HasDivider() const {
        assert( m_rLineInf.GetDividerCountBy() != 0 );
        if( !m_nDivider || m_rLineInf.GetDividerCountBy() == 0 )
            return false;
        return !(m_nLineNr % m_rLineInf.GetDividerCountBy());
    }

    void PaintExtra( SwTwips nY, tools::Long nAsc, tools::Long nMax, bool bRed, const OUString* pRedlineText = nullptr );
    void PaintRedline( SwTwips nY, tools::Long nMax, sal_Int16 nWordSpacing = 0 );
};

}

SwExtraPainter::SwExtraPainter( const SwTextFrame *pFrame, SwViewShell *pVwSh,
                                OutputDevice& rOut, sw::vector::TextSink* pSink,
                                const SwLineNumberInfo &rLnInf, const SwRect &rRct,
                                sal_Int16 eHor, bool bLineNum )
    : m_aClip( !pSink && ( pVwSh->GetWin() || pFrame->IsUndersized() ) ? pVwSh->GetOut() : nullptr )
    , m_aRect( rRct )
    , m_pTextFrame( pFrame )
    , m_pSh( pVwSh )
    , m_rOut( rOut )
    , m_pSink( pSink )
    , m_rLineInf( rLnInf )
    , m_nX(0)
    , m_nRedX(0)
    , m_nLineNr( 1 )
    , m_nDivider(0)
    , m_bGoLeft(false)
{
    if( pFrame->IsUndersized() )
    {
        SwTwips nBottom = pFrame->getFrameArea().Bottom();
        if( m_aRect.Bottom() > nBottom )
            m_aRect.Bottom( nBottom );
    }
    std::optional<bool> oIsRightPage;
    {
        /* Initializes the Members necessary for line numbering:

            nDivider,   how often do we want a substring; 0 == never
            nX,         line number's x position
            pFnt,       line number's font
            nLineNr,    the first line number
            bLineNum is set back to false if the numbering is completely
            outside of the paint rect
        */
        m_nDivider = !m_rLineInf.GetDivider().isEmpty() ? m_rLineInf.GetDividerCountBy() : 0;
        m_nX = pFrame->getFrameArea().Left();
        SwCharFormat* pFormat = m_rLineInf.GetCharFormat( const_cast<IDocumentStylePoolAccess&>(pFrame->GetDoc().getIDocumentStylePoolAccess()) );
        assert(pFormat && "PaintExtraData without CharFormat");
        m_pFnt.reset( new SwFont(&pFormat->GetAttrSet(), &pFrame->GetDoc().getIDocumentSettingAccess()) );
        m_pFnt->Invalidate();
        m_pFnt->ChgPhysFnt(m_pSh, m_rOut);
        m_pFnt->SetVertical( 0_deg10, pFrame->IsVertical() );
    }

    if( bLineNum )
    {
        m_nLineNr += pFrame->GetAllLines() - pFrame->GetThisLines();
        LineNumberPosition ePos = m_rLineInf.GetPos();
        if( ePos != LINENUMBER_POS_LEFT && ePos != LINENUMBER_POS_RIGHT )
        {
            if( pFrame->FindPageFrame()->OnRightPage() )
            {
                oIsRightPage = true;
                ePos = ePos == LINENUMBER_POS_INSIDE ?
                        LINENUMBER_POS_LEFT : LINENUMBER_POS_RIGHT;
            }
            else
            {
                oIsRightPage = false;
                ePos = ePos == LINENUMBER_POS_OUTSIDE ?
                        LINENUMBER_POS_LEFT : LINENUMBER_POS_RIGHT;
            }
        }
        if( LINENUMBER_POS_LEFT == ePos )
        {
            m_bGoLeft = true;
            m_nX -= m_rLineInf.GetPosFromLeft();
        }
        else
        {
            m_bGoLeft = false;
            m_nX += pFrame->getFrameArea().Width() + m_rLineInf.GetPosFromLeft();
        }
    }
    if( eHor == text::HoriOrientation::NONE )
        return;

    m_nRedX = lcl_GetChangeBarX(*pFrame, eHor, oIsRightPage);
}

void SwExtraPainter::PaintExtra( SwTwips nY, tools::Long nAsc, tools::Long nMax, bool bRed, const OUString* pRedlineText )
{
    const OUString aTmp( pRedlineText
                             // Tracked change is stronger than the line number
                             ? *pRedlineText
                             : ( HasNumber()
                                 // Line number is stronger than the divider
                                 ? m_rLineInf.GetNumType().GetNumStr( m_nLineNr )
                                 : m_rLineInf.GetDivider() ) );

    // Get script type of line numbering:
    m_pFnt->SetActual( SwScriptInfo::WhichFont(0, aTmp) );

    if ( pRedlineText )
    {
        m_pFnt->SetColor(m_pSh->GetViewOptions()->GetNonPrintingCharacterColor());
        // don't strike out text in Insertions In Margin mode
        if ( !m_pSh->GetViewOptions()->IsShowChangesInMargin2() )
            m_pFnt->SetStrikeout( STRIKEOUT_SINGLE );
        m_pFnt->SetSize( Size( 0, 200), m_pFnt->GetActual() );
    }

    SwDrawTextInfo aDrawInf(m_pSh, m_rOut, aTmp, 0, aTmp.getLength());
    aDrawInf.SetPrimitiveSink(m_pSink);
    aDrawInf.SetSpace( 0 );
    aDrawInf.SetWrong( nullptr );
    aDrawInf.SetGrammarCheck( nullptr );
    aDrawInf.SetSmartTags( nullptr );
    aDrawInf.SetFrame( m_pTextFrame );
    aDrawInf.SetFont( m_pFnt.get() );
    aDrawInf.SetSnapToGrid( false );
    aDrawInf.SetIgnoreFrameRTL( true );

    bool bTooBig = m_pFnt->GetSize( m_pFnt->GetActual() ).Height() > nMax &&
                m_pFnt->GetHeight(m_pSh, m_rOut) > nMax;
    SwFont* pTmpFnt;
    if( bTooBig )
    {
        pTmpFnt = new SwFont( *GetFont() );
        if( nMax >= 20 )
        {
            nMax *= 17;
            nMax /= 20;
        }
        pTmpFnt->SetSize( Size( 0, nMax ), pTmpFnt->GetActual() );
    }
    else
        pTmpFnt = GetFont();
    Point aTmpPos( m_nX, nY );
    aTmpPos.AdjustY(nAsc );
    if ( pRedlineText )
    {
        Size aSize = pTmpFnt->GetTextSize_( aDrawInf );
        aTmpPos.AdjustX( -(aSize.Width()) - 200 );
    }
    bool bPaint = true;
    if( !IsClipChg() )
    {
        Size aSize = pTmpFnt->GetTextSize_( aDrawInf );
        if( m_bGoLeft )
            aTmpPos.AdjustX( -(aSize.Width()) );
        // calculate rectangle containing the line number
        SwRect aRct( Point( aTmpPos.X(),
                         aTmpPos.Y() - pTmpFnt->GetAscent(m_pSh, m_rOut)
                          ), aSize );
        if( !m_aRect.Contains( aRct ) )
        {
            if( aRct.Intersection( m_aRect ).IsEmpty() )
                bPaint = false;
            else
                m_aClip.ChgClip( m_aRect, m_pTextFrame );
        }
    }
    else if( m_bGoLeft )
        aTmpPos.AdjustX( -(pTmpFnt->GetTextSize_( aDrawInf ).Width()) );
    aDrawInf.SetPos( aTmpPos );
    if( bPaint )
        pTmpFnt->DrawText_( aDrawInf );

    if( bTooBig )
        delete pTmpFnt;
    if( bRed )
    {
        tools::Long nDiff = m_bGoLeft ? m_nRedX - m_nX : m_nX - m_nRedX;
        if( nDiff > REDLINE_MINDIST )
            PaintRedline( nY, nMax );
    }
}

// paint redline or word spacing indicator
void SwExtraPainter::PaintRedline( SwTwips nY, tools::Long nMax, sal_Int16 nWordSpacing )
{
    Point aStart( m_nRedX, nY );
    Point aEnd( m_nRedX, nY + nMax );

    if( !IsClipChg() )
    {
        SwRect aRct( aStart, aEnd );
        if( !m_aRect.Contains( aRct ) )
        {
            if( aRct.Intersection( m_aRect ).IsEmpty() )
                return;
            m_aClip.ChgClip( m_aRect, m_pTextFrame );
        }
    }

    if ( m_pSink )
    {
        // With a sink, every line drawn here is a change bar.
        m_pSink->addLines( basegfx::B2DPolyPolygon( basegfx::B2DPolygon{
                               basegfx::B2DPoint( aStart.X(), aStart.Y() ),
                               basegfx::B2DPoint( aEnd.X(), aEnd.Y() ) } ),
                           SwModule::get()->GetRedlineMarkColor() );
        return;
    }

    auto popIt = m_pSh->GetOut()->ScopedPush(vcl::PushFlags::LINECOLOR);
    m_pSh->GetOut()->SetLineColor(nWordSpacing ? COL_LIGHTRED : SwModule::get()->GetRedlineMarkColor());

    if ( nWordSpacing )
    {
        LineInfo aLineInfo;
        aLineInfo.SetStyle(LineStyle::Solid);
        aLineInfo.SetWidth( nWordSpacing * 2540/1440 );

        m_pSh->GetOut()->DrawLine( aStart, aEnd, aLineInfo );
    }
    else
        m_pSh->GetOut()->DrawLine( aStart, aEnd );
}

void SwTextFrame::PaintExtraData( const SwRect &rRect ) const
{
    if( getFrameArea().Top() > rRect.Bottom() || getFrameArea().Bottom() < rRect.Top() )
        return;

    PaintOutlineContentVisibilityButton();
    DrawExtraData( rRect, nullptr );
}

drawinglayer::primitive2d::Primitive2DContainer
SwTextFrame::CreateExtraDataPrimitives(const Point& rOrigin,
                                       const sw::vector::Context& rContext) const
{
    drawinglayer::primitive2d::Primitive2DContainer aPrimitives;
    if ( !getRootFrame()->GetCurrShell() || !::IsExtraData( GetDoc() ) )
        return aPrimitives;

    // The paragraphs the page gives line numbers or change bars to.
    const SwLineNumberInfo &rLineInfo = GetDoc().GetLineNumberInfo();
    const bool bLineInBody = rLineInfo.IsPaintLineNumbers();
    const bool bLineInFly = bLineInBody && rLineInfo.IsCountInFlys();
    const bool bRedLine = static_cast<sal_Int16>(SwModule::get()->GetRedlineMarkPos())
                          != text::HoriOrientation::NONE;
    if ( !bRedLine
         && ( IsInTab() || !( ( bLineInBody && IsInDocBody() ) || ( bLineInFly && IsInFly() ) ) ) )
        return aPrimitives;

    // The marks of every line are drawn: the area to draw covers the page and the frame.
    SwRect aDrawArea( getFrameArea() );
    if ( const SwPageFrame* pPage = FindPageFrame() )
        aDrawArea.Union( pPage->getFrameArea() );

    sw::vector::TextSink aSink(rOrigin, rContext);
    DrawExtraData( aDrawArea, &aSink );
    return aSink.take();
}

void SwTextFrame::DrawExtraData( const SwRect &rRect, sw::vector::TextSink* pSink ) const
{
    SwDoc const& rDoc(GetDoc());
    const SwLineNumberInfo &rLineInf = rDoc.GetLineNumberInfo();
    const SwFormatLineNumber &rLineNum = GetAttrSet()->GetLineNumber();
    bool bLineNum = !IsInTab() && rLineInf.IsPaintLineNumbers() &&
               ( !IsInFly() || rLineInf.IsCountInFlys() ) && rLineNum.IsCount();

    // Do not show line numbering in footnote.
    // if compatibility options are enabled.
    if (IsInFootnote())
    {
        const IDocumentSettingAccess& rIDSA = rDoc.getIDocumentSettingAccess();
        const bool bCompatMso13 = rIDSA.get(DocumentSettingId::TAB_OVER_SPACING); // MSO 2013+
        const bool bCompatMso10 = rIDSA.get(DocumentSettingId::TAB_OVER_MARGIN); // <= MSO 2010

        if (bCompatMso13 || bCompatMso10)
            bLineNum = false;
    }

    sal_Int16 eHor = static_cast<sal_Int16>(SwModule::get()->GetRedlineMarkPos());
    SwViewShell *pSh = getRootFrame()->GetCurrShell();
    // A primitive sink takes the marks that every view shows. The word spacing indicator is a
    // formatting mark of one view.
    bool bWordSpacingIndicator = !pSink
        && officecfg::Office::Writer::Content::Display::ShowWordSpacingIndicator::get()
        && pSh->GetViewOptions()->IsViewMetaChars();
    if (eHor != text::HoriOrientation::NONE
        && !bWordSpacingIndicator
        && lcl_AreChangeBarsHidden(*this))
    {
        eHor = text::HoriOrientation::NONE;
    }
    bool bRedLine = eHor != text::HoriOrientation::NONE;
    if ( !bLineNum && !bRedLine && !bWordSpacingIndicator )
        return;

    if( IsLocked() || IsHiddenNow() || !getFramePrintArea().Height() )
        return;

    SwSwapIfNotSwapped swap(const_cast<SwTextFrame *>(this));
    SwRect rOldRect( rRect );

    if ( IsVertical() )
        SwitchVerticalToHorizontal( const_cast<SwRect&>(rRect) );

    // A sink takes the marks as they are measured on the reference device, like the text.
    OutputDevice& rOut = pSink ? pSh->GetRefDev() : *pSh->GetOut();
    SwLayoutModeModifier aLayoutModeModifier( rOut );
    aLayoutModeModifier.Modify( false );
    // The paint info of the lines below sets the layout mode of the device of the view. With a
    // sink that device is not rOut, so its own layout mode is put back on return as well.
    std::optional<SwLayoutModeModifier> oViewLayoutMode;
    if ( pSink && pSh->GetOut() )
        oViewLayoutMode.emplace( *pSh->GetOut() );

    // #i16816# tagged pdf support
    SwTaggedPDFHelper aTaggedPDFHelper( nullptr, nullptr, nullptr, rOut );

    SwExtraPainter aExtra( this, pSh, rOut, pSink, rLineInf, rRect, eHor, bLineNum );

    if( HasPara() )
    {
        TextFrameLockGuard aLock(const_cast<SwTextFrame*>(this));

        const_cast<SwTextFrame*>(this)->EnsurePara();

        SwTextPaintInfo aInf( const_cast<SwTextFrame*>(this), rRect );

        aLayoutModeModifier.Modify( false );

        SwTextPainter  aLine( const_cast<SwTextFrame*>(this), &aInf );

        while( aLine.Y() + aLine.GetLineHeight() <= rRect.Top() )
        {
            if( !aLine.GetCurr()->IsDummy() &&
                ( rLineInf.IsCountBlankLines() ||
                  aLine.GetCurr()->HasContent() ) )
                aExtra.IncLineNr();
            if( !aLine.Next() )
            {
                const_cast<SwRect&>(rRect) = rOldRect;
                return;
            }
        }

        tools::Long nBottom = rRect.Bottom();

        // The marks drawn for any client take the same options whichever view is the current one.
        const SwViewOption& rOptions = pSink && !pSink->context().isForView()
                                           ? pSink->context().options()
                                           : *pSh->GetViewOptions();
        const bool bIsShowChangesInMargin = rOptions.IsShowChangesInMargin();
        do
        {
            if (lcl_IsPaintedLine(aLine))
            {
                SwTwips nExtraSpaceSize = aLine.GetCurr()->GetFirstPortion()->ExtraSpaceSize();
                if ( nExtraSpaceSize && bWordSpacingIndicator )
                    aExtra.PaintRedline( aLine.Y(), aLine.GetLineHeight(), nExtraSpaceSize );

                bool bRed = bRedLine && aLine.GetCurr()->HasRedline();
                if( rLineInf.IsCountBlankLines() || aLine.GetCurr()->HasContent() )
                {
                    bool bRedInMargin = bIsShowChangesInMargin && bRed;
                    bool bNum = bLineNum && ( aExtra.HasNumber() || aExtra.HasDivider() );
                    if( bRedInMargin || bNum )
                    {
                        SwTwips nTmpHeight, nTmpAscent;
                        aLine.CalcAscentAndHeight( nTmpAscent, nTmpHeight );
                        if ( bRedInMargin )
                        {
                            const OUString* pRedlineText = aLine.GetCurr()->GetRedlineText();
                            if( !pRedlineText->isEmpty() )
                            {
                                aExtra.PaintExtra( aLine.Y(), nTmpAscent,
                                    nTmpHeight, bRed, pRedlineText );
                                bRed = false;
                                bNum = false;
                            }
                        }
                        if ( bNum )
                        {
                            aExtra.PaintExtra( aLine.Y(), nTmpAscent, nTmpHeight, bRed );
                            bRed = false;
                        }
                    }
                    aExtra.IncLineNr();
                }
                if( bRed )
                    aExtra.PaintRedline( aLine.Y(), aLine.GetLineHeight() );
            }
        } while( aLine.Next() && aLine.Y() <= nBottom );
    }
    else
    {
        if (!lcl_HasRedlineWithoutLines(*this))
        {
            bRedLine = false;
        }

        if( bLineNum && rLineInf.IsCountBlankLines() &&
            ( aExtra.HasNumber() || aExtra.HasDivider() ) )
        {
            aExtra.PaintExtra( getFrameArea().Top()+getFramePrintArea().Top(), aExtra.GetFont()
                ->GetAscent( pSh, rOut ), getFramePrintArea().Height(), bRedLine );
        }
        else if( bRedLine )
            aExtra.PaintRedline( getFrameArea().Top()+getFramePrintArea().Top(), getFramePrintArea().Height() );
    }

    const_cast<SwRect&>(rRect) = rOldRect;

}

bool SwTextFrame::IsCutByUpper() const
{
    // The content reaches as far as the union frame, which is the frame widened by a negative
    // indent.
    SwRectFnSet aRectFnSet(*this);
    const SwRect aPaintArea(GetPaintArea());
    const SwRect aReach(UnionFrame());
    return aRectFnSet.XDiff(aRectFnSet.GetLeft(aPaintArea), aRectFnSet.GetLeft(aReach)) > 0
           || aRectFnSet.XDiff(aRectFnSet.GetRight(aReach), aRectFnSet.GetRight(aPaintArea)) > 0;
}

namespace
{
/// The mark position of the change bars of rFrame, which is formatted for them, or NONE when the
/// frame shows no change bars.
sal_Int16 lcl_FormatForChangeBars(const SwTextFrame& rFrame)
{
    const sal_Int16 eHor = static_cast<sal_Int16>(SwModule::get()->GetRedlineMarkPos());
    if (eHor == text::HoriOrientation::NONE || lcl_AreChangeBarsHidden(rFrame))
        return text::HoriOrientation::NONE;

    if (rFrame.IsLocked() || rFrame.IsHiddenNow() || !rFrame.getFramePrintArea().Height())
        return text::HoriOrientation::NONE;

    const_cast<SwTextFrame&>(rFrame).GetFormatted();
    return eHor;
}

/// The top of the print area of rFrame in document twips, where its first line starts. A frame
/// without lines has one change bar from there over the height of its print area.
SwTwips lcl_GetPrintAreaTop(const SwTextFrame& rFrame)
{
    return rFrame.getFrameArea().Top() + rFrame.getFramePrintArea().Top();
}
}

bool SwTextFrame::GetChangeBarLine(const Point& rPoint, SwTwips nTolerance, SwPosition& rStart,
                                   SwPosition& rEnd) const
{
    const sal_Int16 eHor = lcl_FormatForChangeBars(*this);
    if (eHor == text::HoriOrientation::NONE)
        return false;

    SwSwapIfNotSwapped swap(const_cast<SwTextFrame*>(this));
    Point aPoint(rPoint);
    if (IsVertical())
        SwitchVerticalToHorizontal(aPoint);

    if (std::abs(aPoint.X() - lcl_GetChangeBarX(*this, eHor, std::nullopt)) > nTolerance)
        return false;

    if (!HasPara())
    {
        const SwTwips nTop = lcl_GetPrintAreaTop(*this);
        if (aPoint.Y() < nTop || aPoint.Y() > nTop + getFramePrintArea().Height())
            return false;
        rStart = MapViewToModelPos(TextFrameIndex(0));
        rEnd = rStart;
        return true;
    }

    SwTextSizeInfo aInf(const_cast<SwTextFrame*>(this));
    SwTextCursor aLine(const_cast<SwTextFrame*>(this), &aInf);
    aLine.TwipsToLine(aPoint.Y());
    if (aPoint.Y() < aLine.Y() || aPoint.Y() > aLine.Y() + aLine.GetLineHeight()
        || !aLine.GetCurr()->HasRedline())
        return false;

    rStart = MapViewToModelPos(aLine.GetStart());
    rEnd = MapViewToModelPos(aLine.GetEnd());
    return true;
}

void SwTextFrame::GetChangeBars(SwTwips nTolerance, std::vector<SwRect>& rBars) const
{
    if (IsVertical())
        return;

    const sal_Int16 eHor = lcl_FormatForChangeBars(*this);
    if (eHor == text::HoriOrientation::NONE)
        return;

    const SwTwips nLeft = lcl_GetChangeBarX(*this, eHor, std::nullopt) - nTolerance;
    const SwTwips nWidth = 2 * nTolerance;
    if (!HasPara())
    {
        if (lcl_HasRedlineWithoutLines(*this))
            rBars.emplace_back(nLeft, lcl_GetPrintAreaTop(*this), nWidth,
                               getFramePrintArea().Height());
        return;
    }

    SwTextSizeInfo aInf(const_cast<SwTextFrame*>(this));
    SwTextIter aLine(const_cast<SwTextFrame*>(this), &aInf);
    do
    {
        if (lcl_IsPaintedLine(aLine) && aLine.GetCurr()->HasRedline())
            rBars.emplace_back(nLeft, aLine.Y(), nWidth, aLine.GetLineHeight());
    } while (aLine.Next());
}

SwRect SwTextFrame::GetPaintSwRect()
{
    // finger layout
    OSL_ENSURE( isFrameAreaPositionValid(), "+SwTextFrame::GetPaintSwRect: no Calc()" );

    SwRect aRet( getFramePrintArea() );
    if ( IsEmpty() || !HasPara() )
        aRet += getFrameArea().Pos();
    else
    {
        // We return the right paint rect. Use the calculated PaintOfst as the
        // left margin
        SwRepaint& rRepaint = GetPara()->GetRepaint();
        tools::Long l;

        if ( IsVertLR() && !IsVertLRBT()) // mba: the following line was added, but we don't need it for the existing directions; kept for IsVertLR(), but should be checked
            rRepaint.Chg( GetUpper()->getFrameArea().Pos() + GetUpper()->getFramePrintArea().Pos(), GetUpper()->getFramePrintArea().SSize() );

        if( rRepaint.GetOffset() )
            rRepaint.Left( rRepaint.GetOffset() );

        l = rRepaint.GetRightOfst();
        if( l && l > rRepaint.Right() )
             rRepaint.Right( l );
        rRepaint.SetOffset( 0 );
        aRet = rRepaint;

        // In case our left edge is the same as the body frame's left edge,
        // then extend the rectangle to include the page margin as well,
        // otherwise some font will be clipped.
        SwLayoutFrame* pBodyFrame = GetUpper();
        if (pBodyFrame->IsBodyFrame() && aRet.Left() == (pBodyFrame->getFrameArea().Left() + pBodyFrame->getFramePrintArea().Left()))
            if (SwLayoutFrame* pPageFrame = pBodyFrame->GetUpper())
                aRet.Left(pPageFrame->getFrameArea().Left());

        if ( IsRightToLeft() )
            SwitchLTRtoRTL( aRet );

        if ( IsVertical() )
            SwitchHorizontalToVertical( aRet );
    }
    ResetRepaint();

    return aRet;
}

bool SwTextFrame::PaintEmpty( const SwRect &rRect, bool bCheck ) const
{
    PaintParagraphStylesHighlighting();

    SwViewShell *pSh = getRootFrame()->GetCurrShell();
    if( pSh && ( pSh->GetViewOptions()->IsParagraph() || bInitFont ) )
    {
        bInitFont = false;
        SwTextFly aTextFly( this );
        aTextFly.SetTopRule();
        SwRect aRect;
        if( bCheck && aTextFly.IsOn() && aTextFly.IsAnyObj( aRect ) )
            return false;
        else if( pSh->GetWin() )
        {
            std::unique_ptr<SwFont> pFnt;
            RedlineType eRedline = RedlineType::None;
            const SwTextNode& rTextNode = *GetTextNodeForParaProps();
            if ( rTextNode.HasSwAttrSet() )
            {
                const SwAttrSet *pAttrSet = &( rTextNode.GetSwAttrSet() );
                pFnt.reset(new SwFont( pAttrSet, rTextNode.getIDocumentSettingAccess() ));
            }
            else
            {
                const SwFontObj& rFontAccess = rTextNode.GetLayoutTextFormatColl().GetFontObj(pSh);
                pFnt.reset(new SwFont( rFontAccess.GetFont() ));
            }

            const IDocumentRedlineAccess& rIDRA = rTextNode.getIDocumentRedlineAccess();
            if (IDocumentRedlineAccess::IsShowChanges(rIDRA.GetRedlineFlags())
                && !getRootFrame()->IsHideRedlines())
            {
                const SwRedlineTable::size_type nRedlPos = rIDRA.GetRedlinePos( rTextNode, RedlineType::Any );
                if( SwRedlineTable::npos != nRedlPos )
                {
                    SwAttrHandler aAttrHandler;
                    aAttrHandler.Init(  rTextNode.GetSwAttrSet(),
                                       *rTextNode.getIDocumentSettingAccess() );
                    SwRedlineItr aRedln(rTextNode, *pFnt, aAttrHandler, nRedlPos, SwRedlineItr::Mode::Show);
                    const SwRangeRedline* pRedline = rIDRA.GetRedlineTable()[nRedlPos];
                    // show redlining only on the inserted/deleted empty paragraph, but not on the next one
                    if ( rTextNode.GetIndex() != pRedline->End()->GetNodeIndex() )
                        eRedline = pRedline->GetType();
                    // except if the next empty paragraph starts a new redline (e.g. deletion after insertion)
                    else if ( nRedlPos + 1 < rIDRA.GetRedlineTable().size() )
                    {
                        const SwRangeRedline* pNextRedline = rIDRA.GetRedlineTable()[nRedlPos + 1];
                        if ( rTextNode.GetIndex() == pNextRedline->Start()->GetNodeIndex() )
                            eRedline = pNextRedline->GetType();
                    }
                }
            }

            if( pSh->GetViewOptions()->IsParagraph() && getFramePrintArea().Height() )
            {
                if( RTL_TEXTENCODING_SYMBOL == pFnt->GetCharSet( SwFontScript::Latin ) &&
                    pFnt->GetName( SwFontScript::Latin ) != numfunc::GetDefBulletFontname() )
                {
                    pFnt->SetFamily( FAMILY_DONTKNOW, SwFontScript::Latin );
                    pFnt->SetName( numfunc::GetDefBulletFontname(), SwFontScript::Latin );
                    pFnt->SetStyleName(OUString(), SwFontScript::Latin);
                    pFnt->SetCharSet( RTL_TEXTENCODING_SYMBOL, SwFontScript::Latin );
                }
                pFnt->SetVertical( 0_deg10, IsVertical() );
                SwFrameSwapper aSwapper( this, true );
                SwLayoutModeModifier aLayoutModeModifier( *pSh->GetOut() );
                aLayoutModeModifier.Modify( IsRightToLeft() );

                pFnt->Invalidate();
                pFnt->ChgPhysFnt( pSh, *pSh->GetOut() );
                Point aPos = getFrameArea().Pos() + getFramePrintArea().Pos();

                const SvxFirstLineIndentItem& rFirstLine(
                    GetTextNodeForParaProps()->GetSwAttrSet().GetFirstLineIndent());

                if (0.0 < rFirstLine.GetTextFirstLineOffset().m_dValue)
                {
                    aPos.AdjustX(rFirstLine.ResolveTextFirstLineOffset({}));
                }

                std::unique_ptr<SwSaveClip, o3tl::default_delete<SwSaveClip>> xClip;
                if( IsUndersized() )
                {
                    xClip.reset(new SwSaveClip( pSh->GetOut() ));
                    xClip->ChgClip( rRect );
                }

                aPos.AdjustY(pFnt->GetAscent( pSh, *pSh->GetOut() ) );

                if (GetTextNodeForParaProps()->GetSwAttrSet().GetParaGrid().GetValue() &&
                     IsInDocBody() )
                {
                    SwTextGridItem const*const pGrid(GetGridItem(FindPageFrame()));
                    if ( pGrid )
                    {
                        // center character in grid line
                        aPos.AdjustY(( pGrid->GetBaseHeight() -
                                      pFnt->GetHeight( pSh, *pSh->GetOut() ) ) / 2 );

                        if ( ! pGrid->GetRubyTextBelow() )
                            aPos.AdjustY(pGrid->GetRubyHeight() );
                    }
                }

                // Don't show the paragraph mark for collapsed paragraphs, when they are hidden
                // No paragraph marker in the non-last part of a split fly anchor, either.
                if ( EmptyHeight( ) > 1 && !HasNonLastSplitFlyDrawObj() )
                {
                    SwDrawTextInfo aDrawInf( pSh, *pSh->GetOut(), CH_PAR, 0, 1 );
                    aDrawInf.SetPos( aPos );
                    aDrawInf.SetSpace( 0 );
                    aDrawInf.SetKanaComp( 0 );
                    aDrawInf.SetWrong( nullptr );
                    aDrawInf.SetGrammarCheck( nullptr );
                    aDrawInf.SetSmartTags( nullptr );
                    aDrawInf.SetFrame( this );
                    aDrawInf.SetFont( pFnt.get() );
                    aDrawInf.SetSnapToGrid( false );

                    // show redline color and settings drawing a background pilcrow,
                    // but keep also other formattings (with neutral pilcrow color)
                    if ( eRedline != RedlineType::None )
                    {
                        pFnt->DrawText_( aDrawInf );
                        if ( eRedline == RedlineType::Delete )
                            pFnt->SetStrikeout( STRIKEOUT_NONE );
                        else
                            pFnt->SetUnderline( LINESTYLE_NONE );
                    }

                    pFnt->SetColor(pSh->GetViewOptions()->GetNonPrintingCharacterColor());
                    pFnt->DrawText_( aDrawInf );
                }
            }
            return true;
        }
    }
    else
        return true;
    return false;
}

void SwTextFrame::PaintSwFrame(vcl::RenderContext& rRenderContext, SwRect const& rRect, PaintFrameMode) const
{
    const_cast<SwTextFrame*>(this)->ResetRepaint();

    // #i16816# tagged pdf support
    SwViewShell *pSh = getRootFrame()->GetCurrShell();

    if( IsEmpty() && PaintEmpty( rRect, true ) )
        return;

    if( IsLocked() || IsHiddenNow() || ! getFramePrintArea().HasArea() )
        return;

    // It can happen that the IdleCollector withdrew my cached information
    if( !HasPara() )
    {
        OSL_ENSURE( isFrameAreaPositionValid(), "+SwTextFrame::PaintSwFrame: no Calc()" );

        // #i29062# pass info that we are currently
        // painting.
        const_cast<SwTextFrame*>(this)->GetFormatted( true );
        if( IsEmpty() )
        {
            PaintEmpty( rRect, false );
            return;
        }
        if( !HasPara() )
        {
            OSL_ENSURE( false, "+SwTextFrame::PaintSwFrame: missing format information" );
            return;
        }
    }

    // tdf140219-2.odt text frame with only fly portions and a follow is not
    // actually a paragraph - delay creating all structured elements to follow.
    bool const isPDFTaggingEnabled(!HasFollow() || GetPara()->HasContentPortions());
    ::std::optional<SwTaggedPDFHelper> oTaggedPDFHelperNumbering;
    if (isPDFTaggingEnabled)
    {
        Num_Info aNumInfo(*this);
        oTaggedPDFHelperNumbering.emplace(&aNumInfo, nullptr, nullptr, rRenderContext);
    }

    // Lbl unfortunately must be able to contain multiple numbering portions
    // that may be on multiple lines of text (but apparently always in the
    // master frame), so it gets complicated.
    ::std::optional<SwTaggedPDFHelper> oTaggedLabel;
    // Paragraph tag - if there is a list label, opening should be delayed.
    ::std::optional<SwTaggedPDFHelper> oTaggedParagraph;

    if (isPDFTaggingEnabled
        && (GetTextNodeForParaProps()->IsOutline()
            || !GetPara()->HasNumberingPortion(SwParaPortion::FootnoteToo)))
    {   // no Lbl needed => open paragraph tag now
        Frame_Info aFrameInfo(*this, false);
        oTaggedParagraph.emplace(nullptr, &aFrameInfo, nullptr, rRenderContext);
    }

    // We don't want to be interrupted while painting.
    // Do that after thr Format()!
    TextFrameLockGuard aLock(const_cast<SwTextFrame*>(this));

    // We only paint the part of the TextFrame which changed, is within the
    // range and was requested to paint.
    // One could think that the area rRect _needs_ to be painted, although
    // rRepaint is set. Indeed, we cannot avoid this problem from a formal
    // perspective. Luckily we can assume rRepaint to be empty when we need
    // paint the while Frame.
    SwParaPortion *pPara = const_cast<SwTextFrame*>(this)->EnsurePara();

    SwRepaint &rRepaint = pPara->GetRepaint();

    // Switch off recycling when in the FlyContentFrame.
    // A DrawRect is called for repainting the line anyways.
    if( rRepaint.GetOffset() )
    {
        const SwFlyFrame *pFly = FindFlyFrame();
        if( pFly && pFly->IsFlyInContentFrame() )
            rRepaint.SetOffset( 0 );
    }

    // Ge the String for painting. The length is of special interest.

    // Rectangle
    OSL_ENSURE( ! IsSwapped(), "A frame is swapped before Paint" );
    SwRect aOldRect( rRect );

    // Read before the frame is swapped.
    const bool bCutByUpper = IsCutByUpper();

    const bool bOnWin = pSh->GetWin() != nullptr;

    // Output loop: For each Line ... (which is still visible) ...
    // rRect is switched for a vertical and for a right-to-left frame, and put back below.
    DrawTextLines( const_cast<SwRect&>(rRect), bOnWin, bCutByUpper, oTaggedLabel,
                   oTaggedParagraph, isPDFTaggingEnabled, nullptr );

    if( rRepaint.HasArea() )
        rRepaint.Clear();

    PaintParagraphStylesHighlighting();

    const_cast<SwRect&>(rRect) = aOldRect;

    OSL_ENSURE( ! IsSwapped(), "A frame is swapped after Paint" );

    assert(!oTaggedLabel); // must have been closed if opened
    assert(!isPDFTaggingEnabled || oTaggedParagraph || rRect.GetIntersection(getFrameArea()) != getFrameArea()); // must have been created during complete paint (PDF export is always complete paint)
}

void SwTextFrame::DrawTextLines( SwRect& rRect, const bool bOnWin, const bool bCutByUpper,
                                 std::optional<SwTaggedPDFHelper>& roTaggedLabel,
                                 std::optional<SwTaggedPDFHelper>& roTaggedParagraph,
                                 const bool isPDFTaggingEnabled,
                                 sw::vector::TextSink* pSink ) const
{
    SwTextFrame* pThis = const_cast<SwTextFrame*>(this);
    SwSwapIfNotSwapped swap( pThis );

    if ( IsVertical() )
        SwitchVerticalToHorizontal( rRect );

    if ( IsRightToLeft() )
        SwitchRTLtoLTR( rRect );

    // With a sink the paint info measures on the reference device and hands every draw to the
    // sink. Without one it draws onto the output device of the view.
    std::optional<SwTextPaintInfo> oPaintInfo;
    if ( pSink )
        oPaintInfo.emplace( pThis, rRect, *pSink );
    else
        oPaintInfo.emplace( pThis, rRect );
    SwTextPaintInfo& rInf = *oPaintInfo;

    // The marks under wrong, ungrammatical and tagged words belong to the view.
    std::optional<sw::WrongListIterator> oIterWrong;
    std::optional<sw::WrongListIterator> oIterGrammar;
    std::optional<sw::WrongListIterator> oIterSmartTags;
    if ( !pSink )
    {
        // Each getter of the text node has a const and a non-const form, and the iterator takes
        // the const one.
        SwWrongList const* (SwTextNode::*pGetWrong)() const = &SwTextNode::GetWrong;
        SwWrongList const* (SwTextNode::*pGetGrammarCheck)() const = &SwTextNode::GetGrammarCheck;
        SwWrongList const* (SwTextNode::*pGetSmartTags)() const = &SwTextNode::GetSmartTags;
        oIterWrong.emplace( *this, pGetWrong );
        oIterGrammar.emplace( *this, pGetGrammarCheck );
        oIterSmartTags.emplace( *this, pGetSmartTags );
        if ( oIterWrong->LooksUseful() )
        {
            rInf.SetWrongList( &*oIterWrong );
        }
        if ( oIterGrammar->LooksUseful() )
        {
            rInf.SetGrammarCheckList( &*oIterGrammar );
        }
        if ( oIterSmartTags->LooksUseful() )
        {
            rInf.SetSmartTags( &*oIterSmartTags );
        }
    }
    rInf.GetTextFly().SetTopRule();

    SwTextPainter aLine( pThis, &rInf );
    // Optimization: if no free flying Frame overlaps into our line, the
    // SwTextFly just switches off
    rInf.GetTextFly().Relax();

    OutputDevice* pOut = rInf.GetOut();

    // A cell, a fly or a column can be narrower than this frame, and then the rect to paint in
    // ends before the frame does (SwFrame::GetPaintArea). Lines reaching past that end are cut
    // at it on the device: on a window, and on a printer and in a PDF as well. A sink takes the
    // lines whole.
    SwSaveClip aClip( !pSink && ( bOnWin || IsUndersized() || bCutByUpper ) ? pOut : nullptr );

    // Output loop: For each Line ... (which is still visible) ...
    //   adapt rRect (Top + 1, Bottom - 1)
    // Because the Iterator attaches the Lines without a gap to each other
    aLine.TwipsToLine( rRect.Top() + 1 );
    tools::Long nBottom = rRect.Bottom();

    // For a sink the drop cap is a part of the first line that holds text.
    bool bDropLineSeen = false;
    bool bDropDrawn = false;
    do
    {
        if ( pSink )
            pSink->startLine( aLine.GetLeftMargin(), aLine.GetLineWidth(),
                              aLine.GetCurr()->GetAscent(), aLine.GetCurr()->Height() );
        aLine.DrawTextLine( rRect, aClip, IsUndersized(), bCutByUpper, roTaggedLabel,
                            roTaggedParagraph, isPDFTaggingEnabled );
        if ( pSink && !bDropLineSeen && aLine.GetLength() )
        {
            bDropLineSeen = true;
            if ( aLine.IsPaintDrop() )
            {
                // Drawing the drop cap moves the walk to the line of the drop cap, so the
                // walk goes back to the line it drew last.
                const SwLineLayout* pDrawn = aLine.GetCurr();
                aLine.PaintDropPortion();
                bDropDrawn = true;
                aLine.Top();
                while ( aLine.GetCurr() != pDrawn && aLine.Next() )
                    ;
            }
        }

    } while( aLine.Next() && aLine.Y() <= nBottom );

    // Once is enough:
    if( aLine.IsPaintDrop() && !bDropDrawn )
        aLine.PaintDropPortion();
}

namespace
{
drawinglayer::primitive2d::TextPortionAlign alignOf(const SwTextFrame& rFrame)
{
    switch (rFrame.GetTextNodeForParaProps()->GetSwAttrSet().GetAdjust().GetAdjust())
    {
        case SvxAdjust::Right:
            return drawinglayer::primitive2d::TextPortionAlign::Right;
        case SvxAdjust::Center:
            return drawinglayer::primitive2d::TextPortionAlign::Center;
        case SvxAdjust::Block:
            return drawinglayer::primitive2d::TextPortionAlign::Block;
        default:
            return drawinglayer::primitive2d::TextPortionAlign::Left;
    }
}
}

drawinglayer::primitive2d::Primitive2DContainer
SwTextFrame::CreateTextPrimitives(
    const Point& rOrigin, const sw::vector::Context& rContext,
    drawinglayer::primitive2d::Primitive2DContainer& rOverObjects) const
{
    drawinglayer::primitive2d::Primitive2DContainer aPrimitives;
    SwViewShell* pShell = getRootFrame()->GetCurrShell();
    if (!pShell || IsLocked() || IsEmpty())
        return aPrimitives;

    SwTextFrame* pThis = const_cast<SwTextFrame*>(this);
    if (!HasPara())
    {
        pThis->GetFormatted(true);
        if (IsEmpty() || !HasPara())
            return aPrimitives;
    }

    TextFrameLockGuard aLock(pThis);

    // The lines are drawn whole: the area to draw covers the page and the frame, which can reach
    // past the page.
    SwRect aDrawArea(getFrameArea());
    aDrawArea.Union(UnionFrame());
    if (const SwPageFrame* pPage = FindPageFrame())
        aDrawArea.Union(pPage->getFrameArea());

    // Where the area the frame is painted in ends before the lines may reach, the lines are cut
    // at its edges, as when painting. A frame too small for its lines cuts them on every side,
    // and an upper narrower than the frame cuts them on the left and on the right.
    const bool bUndersized = IsUndersized();
    const bool bCutByUpper = IsCutByUpper();
    SwRect aMaskArea(aDrawArea);
    if (bUndersized)
        aMaskArea = GetPaintArea();
    else if (bCutByUpper)
    {
        SwRectFnSet aRectFnSet(*this);
        const SwRect aPaintArea(GetPaintArea());
        aRectFnSet.SetLeft(aMaskArea, aRectFnSet.GetLeft(aPaintArea));
        aRectFnSet.SetRight(aMaskArea, aRectFnSet.GetRight(aPaintArea));
    }

    {
        // The sink takes the print area as the line iterator measures it, so the frame is turned
        // before the sink is made.
        SwSwapIfNotSwapped aSwap(pThis);

        // The area the lines wrap in, as the line iterator measures it.
        SwRect aTextArea(getFramePrintArea());
        aTextArea.Pos(aTextArea.Pos() + getFrameArea().Pos());

        sw::vector::TextSink aSink(rOrigin, aTextArea, alignOf(*this), rContext);
        std::optional<SwTaggedPDFHelper> oTaggedLabel;
        std::optional<SwTaggedPDFHelper> oTaggedParagraph;
        DrawTextLines(aDrawArea, /*bOnWin=*/false, bCutByUpper, oTaggedLabel, oTaggedParagraph,
                      /*isPDFTaggingEnabled=*/false, &aSink);

        aPrimitives = aSink.take();
        rOverObjects = aSink.takeOverObjects();
    }

    if ((bUndersized || bCutByUpper) && !aPrimitives.empty())
        aPrimitives = drawinglayer::primitive2d::Primitive2DContainer{ sw::vector::createMask(
            aMaskArea, rOrigin, std::move(aPrimitives)) };

    return aPrimitives;
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
