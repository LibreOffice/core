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
#include <com/sun/star/i18n/WordType.hpp>

#include <svl/itempool.hxx>
#include <editeng/editeng.hxx>
#include <editeng/editview.hxx>
#include <editeng/editdata.hxx>
#include <editeng/StripPortionsHelper.hxx>

#include <svl/style.hxx>
#include <svl/languageoptions.hxx>
#include <i18nlangtag/languagetag.hxx>

#include <editeng/outliner.hxx>
#include <outlundo.hxx>
#include <editeng/bulletinfo.hxx>
#include <editeng/outlobj.hxx>
#include <editeng/flditem.hxx>
#include <editeng/eeitem.hxx>
#include <editeng/numitem.hxx>
#include <vcl/window.hxx>
#include <vcl/event.hxx>
#include <vcl/ptrstyle.hxx>
#include <svl/itemset.hxx>
#include <svl/eitem.hxx>
#include <editeng/editstat.hxx>
#include <sal/log.hxx>
#include <osl/diagnose.h>
#include <tools/debug.hxx>
#include <impedit.hxx>

using namespace ::com::sun::star;

OutlinerView::OutlinerView(Outliner& rOut, vcl::Window* pWin)
    : m_rOwner(rOut)
    , m_pEditView(new EditView(rOut.GetEditEngine(), pWin))
{
}

OutlinerView::~OutlinerView()
{
}

void OutlinerView::DrawText_ToEditView( const tools::Rectangle& rRect, OutputDevice* pTargetDevice )
{
    // For the first Paint/KeyInput/Drop an empty Outliner is turned into
    // an Outliner with exactly one paragraph.
    if( m_rOwner.m_bFirstParaIsEmpty )
        m_rOwner.Insert( OUString() );

    // use TextHierarchyBreakupOutliner to get all text embedded to the
    // TextHierarchy.*Primitive2D groupings for better processing, plus
    // the correct paragraph countings
    TextHierarchyBreakupOutliner aHelper(m_rOwner);

    // hand that Helper over to DrawText_ToEditView at the EditEngine
    // for usage
    m_pEditView->DrawText_ToEditView( aHelper, rRect, pTargetDevice );
}

bool OutlinerView::PostKeyEvent( const KeyEvent& rKEvt, vcl::Window const * pFrameWin )
{
    // For the first Paint/KeyInput/Drop an empty Outliner is turned into
    // an Outliner with exactly one paragraph.
    if( m_rOwner.m_bFirstParaIsEmpty )
        m_rOwner.Insert( OUString() );

    m_pEditView->getImpl().FitSelectionIntoText();

    bool bKeyProcessed = false;
    ESelection aSel( m_pEditView->GetSelection() );
    bool bSelection = aSel.HasRange();
    vcl::KeyCode aKeyCode = rKEvt.GetKeyCode();
    KeyFuncType eFunc = aKeyCode.GetFunction();
    sal_uInt16 nCode = aKeyCode.GetCode();
    bool bReadOnly = IsReadOnly();

    if( bSelection && ( nCode != KEY_TAB ) && EditEngine::DoesKeyChangeText( rKEvt ) )
    {
        if ( ImpCalcSelectedPages( false ) && !m_rOwner.ImpCanDeleteSelectedPages( this ) )
            return true;
    }

    if ( eFunc != KeyFuncType::DONTKNOW )
    {
        switch ( eFunc )
        {
            case KeyFuncType::CUT:
            {
                if ( !bReadOnly )
                {
                    Cut();
                    bKeyProcessed = true;
                }
            }
            break;
            case KeyFuncType::COPY:
            {
                Copy();
                bKeyProcessed = true;
            }
            break;
            case KeyFuncType::PASTE:
            {
                if ( !bReadOnly )
                {
                    PasteSpecial();
                    bKeyProcessed = true;
                }
            }
            break;
            case KeyFuncType::DELETE:
            {
                if( !bReadOnly && !bSelection && ( m_rOwner.GetOutlinerMode() != OutlinerMode::TextObject ) )
                {
                    if (aSel.end.nIndex == m_rOwner.m_pEditEngine->GetTextLen(aSel.end.nPara))
                    {
                        if (aSel.end.nPara + 1 < m_rOwner.m_pEditEngine->GetParagraphCount()
                            && m_rOwner.m_pEditEngine->HasParaFlag(aSel.end.nPara + 1, ParaFlag::ISPAGE) )
                        {
                            if (!m_rOwner.ImpCanDeleteSelectedPages(this, aSel.end.nPara, 1))
                                return false;
                        }
                    }
                }
            }
            break;
            default:    // is then possibly edited below.
                        eFunc = KeyFuncType::DONTKNOW;
        }
    }
    if ( eFunc == KeyFuncType::DONTKNOW )
    {
        switch ( nCode )
        {
            case KEY_TAB:
            {
                if ( !bReadOnly && !aKeyCode.IsMod1() && !aKeyCode.IsMod2() )
                {
                    if ( ( m_rOwner.GetOutlinerMode() != OutlinerMode::TextObject ) &&
                         ( m_rOwner.GetOutlinerMode() != OutlinerMode::TitleObject ) &&
                         ( bSelection || !aSel.start.nIndex ) )
                    {
                        Indent( aKeyCode.IsShift() ? -1 : +1 );
                        bKeyProcessed = true;
                    }
                    else if ( ( m_rOwner.GetOutlinerMode() == OutlinerMode::TextObject ) &&
                              !bSelection && !aSel.end.nIndex && m_rOwner.ImplHasNumberFormat( aSel.end.nPara ) )
                    {
                        Indent( aKeyCode.IsShift() ? -1 : +1 );
                        bKeyProcessed = true;
                    }
                }
            }
            break;
            case KEY_BACKSPACE:
            {
                if (!bReadOnly && !bSelection && aSel.end.nPara && !aSel.end.nIndex)
                {
                    if( !m_rOwner.GetEditEngine().IsBulletVisible(aSel.end.nPara - 1)  )
                        return true;
                    if( !m_rOwner.GetEditEngine().GetNumberingDepth(aSel.end.nPara) )
                    {
                        if (!m_rOwner.ImpCanDeleteSelectedPages(this, aSel.end.nPara, 1))
                            return true;
                    }
                }
            }
            break;
            case KEY_RETURN:
            {
                if ( !bReadOnly )
                {
                    // Special treatment: hard return at the end of a paragraph,
                    // which has collapsed subparagraphs.

                    if( !aKeyCode.IsShift() )
                    {
                        // Don't let insert empty paragraph with numbering. Instead end numbering.
                        if (m_rOwner.GetEditEngine().GetNumberingDepth(aSel.end.nPara) > -1 &&
                            m_rOwner.m_pEditEngine->GetTextLen( aSel.end.nPara ) == 0)
                        {
                            ToggleBullets();
                            m_pEditView->ShowCursor();
                            return true;
                        }
                        // ImpGetCursor again???
                        if( !bSelection &&
                                aSel.end.nIndex == m_rOwner.m_pEditEngine->GetTextLen( aSel.end.nPara ) )
                        {
                            sal_Int32 nChildren = m_rOwner.GetChildCount(aSel.end.nPara);
                            if( nChildren && !m_rOwner.HasVisibleChildren(aSel.end.nPara))
                            {
                                m_rOwner.UndoActionStart( OLUNDO_INSERT );
                                sal_Int32 nTemp = aSel.end.nPara;
                                nTemp += nChildren;
                                nTemp++; // insert above next Non-Child
                                SAL_WARN_IF( nTemp < 0, "editeng", "OutlinerView::PostKeyEvent - overflow");
                                if (nTemp >= 0)
                                {
                                    m_rOwner.Insert( OUString(), nTemp, m_rOwner.GetEditEngine().GetNumberingDepth(aSel.end.nPara) );
                                    // Position the cursor
                                    ESelection aTmpSel(nTemp, 0);
                                    m_pEditView->SetSelection( aTmpSel );
                                }
                                m_pEditView->ShowCursor();
                                m_rOwner.UndoActionEnd();
                                bKeyProcessed = true;
                            }
                        }
                    }
                    if( !bKeyProcessed && !bSelection &&
                                !aKeyCode.IsShift() && aKeyCode.IsMod1() &&
                            ( aSel.end.nIndex == m_rOwner.m_pEditEngine->GetTextLen(aSel.end.nPara) ) )
                    {
                        m_rOwner.UndoActionStart( OLUNDO_INSERT );
                        sal_Int32 nTemp = aSel.end.nPara;
                        nTemp++;
                        m_rOwner.Insert( OUString(), nTemp, m_rOwner.GetEditEngine().GetNumberingDepth(aSel.end.nPara)+1 );

                        // Position the cursor
                        ESelection aTmpSel(nTemp, 0);
                        m_pEditView->SetSelection( aTmpSel );
                        m_pEditView->ShowCursor();
                        m_rOwner.UndoActionEnd();
                        bKeyProcessed = true;
                    }
                }
            }
            break;
        }
    }

    return bKeyProcessed || m_pEditView->PostKeyEvent( rKEvt, pFrameWin );
}

sal_Int32 OutlinerView::ImpCheckMousePos(const Point& rPosPix, MouseTarget& reTarget)
{
    sal_Int32 nPara = EE_PARA_MAX;

    Point aMousePosWin = m_pEditView->GetOutputDevice().PixelToLogic( rPosPix );
    if( !m_pEditView->GetOutputArea().Contains( aMousePosWin ) )
    {
        reTarget = MouseTarget::Outside;
    }
    else
    {
        reTarget = MouseTarget::Text;

        Point aPaperPos( aMousePosWin );
        tools::Rectangle aOutArea = m_pEditView->GetOutputArea();
        tools::Rectangle aVisArea = m_pEditView->GetVisArea();
        aPaperPos.AdjustX( -(aOutArea.Left()) );
        aPaperPos.AdjustX(aVisArea.Left() );
        aPaperPos.AdjustY( -(aOutArea.Top()) );
        aPaperPos.AdjustY(aVisArea.Top() );

        bool bBullet;
        if ( m_rOwner.IsTextPos( aPaperPos, 0, &bBullet ) )
        {
            Point aDocPos = m_rOwner.GetDocPos( aPaperPos );
            nPara = m_rOwner.m_pEditEngine->FindParagraph( aDocPos.Y() );

            if ( bBullet )
            {
                reTarget = MouseTarget::Bullet;
            }
            else
            {
                // Check for hyperlink
                const std::optional<SvxFieldItem> oFieldItem = m_pEditView->GetField( aMousePosWin );
                if ( oFieldItem && oFieldItem->GetField() && dynamic_cast< const SvxURLField* >(oFieldItem->GetField()) != nullptr )
                    reTarget = MouseTarget::Hypertext;
            }
        }
    }
    return nPara;
}

bool OutlinerView::MouseMove( const MouseEvent& rMEvt )
{
    if( ( m_rOwner.GetOutlinerMode() == OutlinerMode::TextObject ) || m_pEditView->getEditEngine().IsInSelectionMode())
        return m_pEditView->MouseMove( rMEvt );

    Point aMousePosWin( m_pEditView->GetOutputDevice().PixelToLogic( rMEvt.GetPosPixel() ) );
    if( !m_pEditView->GetOutputArea().Contains( aMousePosWin ) )
        return false;

    PointerStyle aPointer = GetPointer( rMEvt.GetPosPixel() );
    m_pEditView->GetWindow()->SetPointer( aPointer );
    return m_pEditView->MouseMove( rMEvt );
}


bool OutlinerView::MouseButtonDown( const MouseEvent& rMEvt )
{
    if ( m_rOwner.GetOutlinerMode() == OutlinerMode::TextObject )
        return m_pEditView->MouseButtonDown( rMEvt );

    // A press on a bullet selects its paragraph even while a selection is made, which a kit view
    // reports for as long as any text is selected.
    MouseTarget eTarget;
    sal_Int32 nPara = ImpCheckMousePos( rMEvt.GetPosPixel(), eTarget );
    if ( eTarget != MouseTarget::Bullet && m_pEditView->getEditEngine().IsInSelectionMode() )
        return m_pEditView->MouseButtonDown( rMEvt );

    if ( eTarget == MouseTarget::Outside )
        return false;

    PointerStyle aPointer = GetPointer( rMEvt.GetPosPixel() );
    m_pEditView->GetWindow()->SetPointer( aPointer );

    if ( eTarget == MouseTarget::Bullet )
    {
        bool bHasChildren = m_rOwner.HasChildren(nPara);
        // The outline view folds or unfolds the entry on a double click. Elsewhere every click
        // selects the paragraph with its visible children.
        if ( m_rOwner.GetOutlinerMode() == OutlinerMode::OutlineView && rMEvt.GetClicks() != 1 )
        {
            if ( rMEvt.GetClicks() == 2 && bHasChildren )
                ImpToggleExpand( nPara );
            return true;
        }

        sal_Int32 nEndPara = nPara;
        if ( bHasChildren && m_rOwner.HasVisibleChildren(nPara) )
            nEndPara += m_rOwner.GetChildCount( nPara );
        // The selection is inverted, so that EditEngine does not scroll
        ESelection aSel(nEndPara, EE_TEXTPOS_MAX, nPara, 0);
        m_pEditView->SetSelection( aSel );
        return true;
    }

    // special case for outliner view in impress, check if double click hits the page icon for toggle
    if( (nPara == EE_PARA_MAX) && (m_rOwner.GetOutlinerMode() == OutlinerMode::OutlineView) && (eTarget == MouseTarget::Text) && (rMEvt.GetClicks() == 2) )
    {
        ESelection aSel( m_pEditView->GetSelection() );
        nPara = aSel.start.nPara;
        if( m_rOwner.HasChildren(nPara)
            && m_rOwner.GetEditEngine().HasParaFlag(nPara, ParaFlag::ISPAGE) )
        {
            ImpToggleExpand( nPara );
        }
    }
    return m_pEditView->MouseButtonDown( rMEvt );
}


bool OutlinerView::MouseButtonUp( const MouseEvent& rMEvt )
{
    if ( ( m_rOwner.GetOutlinerMode() == OutlinerMode::TextObject ) || m_pEditView->getEditEngine().IsInSelectionMode() )
        return m_pEditView->MouseButtonUp( rMEvt );

    Point aMousePosWin( m_pEditView->GetOutputDevice().PixelToLogic( rMEvt.GetPosPixel() ) );
    if( !m_pEditView->GetOutputArea().Contains( aMousePosWin ) )
        return false;

    PointerStyle aPointer = GetPointer( rMEvt.GetPosPixel() );
    m_pEditView->GetWindow()->SetPointer( aPointer );

    return m_pEditView->MouseButtonUp( rMEvt );
}

void OutlinerView::ReleaseMouse()
{
    m_pEditView->ReleaseMouse();
}

void OutlinerView::ImpToggleExpand( sal_Int32 nPara )
{
    m_pEditView->SetSelection(ESelection(nPara, 0));
    ImplExpandOrCollaps( nPara, nPara, !m_rOwner.HasVisibleChildren( nPara ) );
    m_pEditView->ShowCursor();
}

void OutlinerView::Select( sal_Int32 nPara, bool bSelect )
{
    sal_Int32 nEnd = 0;
    if ( bSelect )
        nEnd = SAL_MAX_INT32;

    ESelection aSel( nPara, 0, nPara, nEnd );
    m_pEditView->SetSelection( aSel );
}

void OutlinerView::SetDepth(sal_Int32 nParagraph, sal_Int16 nDepth)
{
    m_rOwner.SetDepth(nParagraph, nDepth);
}

sal_Int16 OutlinerView::GetDepth() const
{
    ESelection aESelection = GetSelection();
    aESelection.Adjust();
    sal_Int16 nDepth = m_rOwner.GetDepth(aESelection.start.nPara);
    for (sal_Int32 nPara = aESelection.start.nPara + 1; nPara <= aESelection.end.nPara; ++nPara)
    {
        if (nDepth != m_rOwner.GetDepth(nPara))
            return -2;
    }
    return nDepth;
}

void OutlinerView::SetAttribs( const SfxItemSet& rAttrs )
{
    bool bUpdate = m_rOwner.m_pEditEngine->SetUpdateLayout( false );

    if( !m_rOwner.IsInUndo() && m_rOwner.IsUndoEnabled() )
        m_rOwner.UndoActionStart( OLUNDO_ATTR );

    ParaRange aSel = ImpGetSelectedParagraphs( false );

    m_pEditView->SetAttribs( rAttrs );

    // Update Bullet text
    for( sal_Int32 nPara= aSel.nStartPara; nPara <= aSel.nEndPara; nPara++ )
    {
        m_rOwner.ImplCheckNumBulletItem( nPara );
        m_rOwner.ImplCalcBulletText( nPara, false, false );

        if( !m_rOwner.IsInUndo() && m_rOwner.IsUndoEnabled() )
            m_rOwner.InsertUndo( std::make_unique<OutlinerUndoCheckPara>( &m_rOwner, nPara ) );
    }

    if( !m_rOwner.IsInUndo() && m_rOwner.IsUndoEnabled() )
        m_rOwner.UndoActionEnd();

    m_pEditView->SetEditEngineUpdateLayout( bUpdate );
}

ParaRange OutlinerView::ImpGetSelectedParagraphs( bool bIncludeHiddenChildren ) const
{
    ESelection aSel = m_pEditView->GetSelection();
    ParaRange aParas(aSel.start.nPara, aSel.end.nPara);
    aParas.Adjust();

    // Record the  invisible Children of the last Parents in the selection
    if ( bIncludeHiddenChildren )
    {
        if ( m_rOwner.HasHiddenChildren( aParas.nEndPara ) )
            aParas.nEndPara = aParas.nEndPara + m_rOwner.GetChildCount( aParas.nEndPara );
    }
    return aParas;
}

// TODO: Name should be changed!
void OutlinerView::AdjustDepth( short nDX )
{
    Indent( nDX );
}

void OutlinerView::Indent( short nDiff )
{
    if( !nDiff || ( ( nDiff > 0 ) && ImpCalcSelectedPages( true ) && !m_rOwner.ImpCanIndentSelectedPages( this ) ) )
        return;

    const bool bOutlinerView = bool(m_rOwner.m_pEditEngine->GetControlWord() & EEControlBits::OUTLINER);
    bool bUpdate = m_rOwner.m_pEditEngine->SetUpdateLayout( false );

    bool bUndo = !m_rOwner.IsInUndo() && m_rOwner.IsUndoEnabled();

    if( bUndo )
        m_rOwner.UndoActionStart( OLUNDO_DEPTH );

    sal_Int16 nMinDepth = -1;   // Optimization: avoid recalculate too many paragraphs if not really needed.

    ParaRange aSel = ImpGetSelectedParagraphs( true );
    for ( sal_Int32 nPara = aSel.nStartPara; nPara <= aSel.nEndPara; nPara++ )
    {
        sal_Int16 nOldDepth = m_rOwner.GetEditEngine().GetNumberingDepth( nPara );
        sal_Int16 nNewDepth = nOldDepth + nDiff;

        if( bOutlinerView && nPara )
        {
            const bool bPage = m_rOwner.GetEditEngine().HasParaFlag(nPara, ParaFlag::ISPAGE);
            if( (bPage && (nDiff == +1)) || (!bPage && (nDiff == -1) && (nOldDepth <= 0))  )
            {
                            // Notify App
                m_rOwner.m_nDepthChangedHdlPrevDepth = nOldDepth;
                ParaFlag nPrevFlags = m_rOwner.GetEditEngine().GetParaFlag(nPara);

                if( bPage )
                    m_rOwner.GetEditEngine().RemoveParaFlag( nPara, ParaFlag::ISPAGE );
                else
                    m_rOwner.GetEditEngine().SetParaFlag( nPara, ParaFlag::ISPAGE );

                m_rOwner.DepthChangedHdl(nPrevFlags, nPara);
                m_rOwner.m_pEditEngine->QuickMarkInvalid(ESelection(nPara, 0));

                if( bUndo )
                    m_rOwner.InsertUndo( std::make_unique<OutlinerUndoChangeParaFlags>( &m_rOwner, nPara, nPrevFlags, m_rOwner.GetEditEngine().GetParaFlag(nPara) ) );

                continue;
            }
        }

        // do not switch off numeration with tab
        if( (nOldDepth == 0) && (nNewDepth == -1) )
            continue;

        // do not indent if there is no numeration enabled
        if( nOldDepth == -1 )
            continue;

        if ( nNewDepth < Outliner::gnMinDepth )
            nNewDepth = Outliner::gnMinDepth;
        if ( nNewDepth > m_rOwner.m_nMaxDepth )
            nNewDepth = m_rOwner.m_nMaxDepth;

        if( nOldDepth < nMinDepth )
            nMinDepth = nOldDepth;
        if( nNewDepth < nMinDepth )
            nMinDepth = nNewDepth;

        if( nOldDepth != nNewDepth )
        {
            if ( ( nPara == aSel.nStartPara ) && aSel.nStartPara && ( m_rOwner.GetOutlinerMode() != OutlinerMode::TextObject ))
            {
                // Special case: the predecessor of an indented paragraph is
                // invisible and is now on the same level as the visible
                // paragraph. In this case, the next visible paragraph is
                // searched for and fluffed.
#ifdef DBG_UTIL
                DBG_ASSERT(m_rOwner.GetEditEngine().IsBulletVisible(aSel.nStartPara),"Selected Paragraph invisible ?!");
#endif
                sal_Int32 nPrevPara = aSel.nStartPara-1;

                if( !m_rOwner.GetEditEngine().IsBulletVisible(aSel.nStartPara-1) && ( m_rOwner.GetEditEngine().GetNumberingDepth(aSel.nStartPara-1) == nNewDepth ) )
                {
                    // Predecessor is collapsed and is on the same level
                    // => find next visible paragraph and expand it
                    nPrevPara = m_rOwner.GetParent( nPrevPara );
                    while( !m_rOwner.GetEditEngine().IsBulletVisible(nPrevPara) )
                        nPrevPara = m_rOwner.GetParent( nPrevPara );

                    m_rOwner.Expand( nPrevPara );
                    m_rOwner.InvalidateBullet(nPrevPara);
                }
            }

            m_rOwner.m_nDepthChangedHdlPrevDepth = nOldDepth;
            ParaFlag nPrevFlags = m_rOwner.GetEditEngine().GetParaFlag(nPara);

            m_rOwner.ImplInitDepth( nPara, nNewDepth, true );
            m_rOwner.ImplCalcBulletText( nPara, false, false );

            if ( m_rOwner.GetOutlinerMode() == OutlinerMode::OutlineObject )
                m_rOwner.ImplSetLevelDependentStyleSheet( nPara );

            // Notify App
            m_rOwner.DepthChangedHdl(nPrevFlags, nPara);
        }
        else
        {
            // Needs at least a repaint...
            m_rOwner.m_pEditEngine->QuickMarkInvalid(ESelection(nPara, 0));
        }
    }

    sal_Int32 nParas = m_rOwner.GetEditEngine().GetParagraphCount();
    for ( sal_Int32 n = aSel.nEndPara+1; n < nParas; n++ )
    {
        if ( m_rOwner.GetEditEngine().GetNumberingDepth(n) < nMinDepth )
            break;
        m_rOwner.ImplCalcBulletText( n, false, false );
    }

    if ( bUpdate )
    {
        m_pEditView->SetEditEngineUpdateLayout( true );
        m_pEditView->ShowCursor();
    }

    if( bUndo )
        m_rOwner.UndoActionEnd();
}

void OutlinerView::AdjustHeight( tools::Long nDY )
{
    m_pEditView->MoveParagraphs( nDY );
}

tools::Rectangle OutlinerView::GetVisArea() const
{
    return m_pEditView->GetVisArea();
}

void OutlinerView::Expand()
{
    ParaRange aParas = ImpGetSelectedParagraphs( false );
    ImplExpandOrCollaps( aParas.nStartPara, aParas.nEndPara, true );
}


void OutlinerView::Collapse()
{
    ParaRange aParas = ImpGetSelectedParagraphs( false );
    ImplExpandOrCollaps( aParas.nStartPara, aParas.nEndPara, false );
}


void OutlinerView::ExpandAll()
{
    ImplExpandOrCollaps( 0, m_rOwner.GetEditEngine().GetParagraphCount()-1, true );
}


void OutlinerView::CollapseAll()
{
    ImplExpandOrCollaps( 0, m_rOwner.GetEditEngine().GetParagraphCount()-1, false );
}

void OutlinerView::ImplExpandOrCollaps( sal_Int32 nStartPara, sal_Int32 nEndPara, bool bExpand )
{
    bool bUpdate = m_rOwner.SetUpdateLayout( false );

    bool bUndo = !m_rOwner.IsInUndo() && m_rOwner.IsUndoEnabled();
    if( bUndo )
        m_rOwner.UndoActionStart( bExpand ? OLUNDO_EXPAND : OLUNDO_COLLAPSE );

    for ( sal_Int32 nPara = nStartPara; nPara <= nEndPara; nPara++ )
    {
        bool bDone = bExpand ? m_rOwner.Expand( nPara ) : m_rOwner.Collapse( nPara );
        if( bDone )
        {
            // The line under the paragraph should disappear ...
            m_rOwner.m_pEditEngine->QuickMarkToBeRepainted( nPara );
        }
    }

    if( bUndo )
        m_rOwner.UndoActionEnd();

    if ( bUpdate )
    {
        m_rOwner.SetUpdateLayout( true );
        m_pEditView->ShowCursor();
    }
}

void OutlinerView::InsertText( const OutlinerParaObject& rParaObj )
{
    // Like Paste, only EditView::Insert, instead of EditView::Paste.
    // Actually not quite true that possible indentations must be corrected,
    // but that comes later by a universal import. The indentation level is
    // then determined right in the Inserted method.
    // Possible structure:
    // pImportInfo with DestPara, DestPos, nFormat, pParaObj...
    // Possibly problematic:
    // EditEngine, RTF => Splitting the area, later join together.

    if ( ImpCalcSelectedPages( false ) && !m_rOwner.ImpCanDeleteSelectedPages( this ) )
        return;

    m_rOwner.UndoActionStart( OLUNDO_INSERT );

    const bool bPrevUpdateLayout = m_rOwner.m_pEditEngine->SetUpdateLayout( false );
    sal_Int32 nStart, nParaCount;
    nParaCount = m_rOwner.m_pEditEngine->GetParagraphCount();
    sal_uInt16 nSize = ImpInitPaste( nStart );
    m_pEditView->InsertText( rParaObj.GetTextObject() );
    ImpPasted( nStart, nParaCount, nSize);
    m_pEditView->SetEditEngineUpdateLayout( bPrevUpdateLayout );

    m_rOwner.UndoActionEnd();

    m_pEditView->ShowCursor();
}


void OutlinerView::Cut()
{
    if ( !ImpCalcSelectedPages( false ) || m_rOwner.ImpCanDeleteSelectedPages( this ) ) {
        m_pEditView->Cut();
        // Chaining handling
        m_aEndCutPasteLink.Call(nullptr);
    }
}

void OutlinerView::PasteSpecial(SotClipboardFormatId format)
{
    Paste( true, format );
}

void OutlinerView::Paste( bool bUseSpecial, SotClipboardFormatId format)
{
    if ( ImpCalcSelectedPages( false ) && !m_rOwner.ImpCanDeleteSelectedPages( this ) )
        return;

    m_rOwner.UndoActionStart( OLUNDO_INSERT );

    const bool bPrevUpdateLayout = m_rOwner.m_pEditEngine->SetUpdateLayout( false );
    m_rOwner.m_bPasting = true;

    if ( bUseSpecial )
        m_pEditView->PasteSpecial(format);
    else
        m_pEditView->Paste();

    if ( m_rOwner.GetOutlinerMode() == OutlinerMode::OutlineObject )
    {
        const sal_Int32 nParaCount = m_rOwner.m_pEditEngine->GetParagraphCount();

        for( sal_Int32 nPara = 0; nPara < nParaCount; nPara++ )
            m_rOwner.ImplSetLevelDependentStyleSheet( nPara );
    }

    m_pEditView->SetEditEngineUpdateLayout( bPrevUpdateLayout );
    m_rOwner.UndoActionEnd();
    m_pEditView->ShowCursor();

    // Chaining handling
    // NOTE: We need to do this last because it pEditView may be deleted if a switch of box occurs
    m_aEndCutPasteLink.Call(nullptr);
}

void OutlinerView::CreateSelectionList (std::vector<sal_Int32> &aSelList)
{
    ParaRange aParas = ImpGetSelectedParagraphs( true );

    for ( sal_Int32 nPara = aParas.nStartPara; nPara <= aParas.nEndPara; nPara++ )
    {
        aSelList.push_back(nPara);
    }
}

ParaRange OutlinerView::GetSelectionRange() const
{
    return ImpGetSelectedParagraphs( true );
}

void OutlinerView::SetStyleSheet(const OUString& rStyleName)
{
    ParaRange aParas = ImpGetSelectedParagraphs(false);

    auto pStyle = m_rOwner.GetStyleSheetPool()->Find(rStyleName, SfxStyleFamily::Para);
    if (!pStyle)
        return;

    for (sal_Int32 nPara = aParas.nStartPara; nPara <= aParas.nEndPara; nPara++)
        m_rOwner.SetStyleSheet(nPara, static_cast<SfxStyleSheet*>(pStyle));
}

const SfxStyleSheet* OutlinerView::GetStyleSheet() const
{
    return m_pEditView->GetStyleSheet();
}

SfxStyleSheet* OutlinerView::GetStyleSheet()
{
    return m_pEditView->GetStyleSheet();
}

PointerStyle OutlinerView::GetPointer( const Point& rPosPixel )
{
    MouseTarget eTarget;
    ImpCheckMousePos( rPosPixel, eTarget );

    PointerStyle ePointerStyle = PointerStyle::Arrow;
    if ( eTarget == MouseTarget::Text )
    {
        ePointerStyle = GetOutliner().IsVertical() ? PointerStyle::TextVertical : PointerStyle::Text;
    }
    else if ( eTarget == MouseTarget::Hypertext )
    {
        ePointerStyle = PointerStyle::RefHand;
    }
    else if ( eTarget == MouseTarget::Bullet )
    {
        ePointerStyle = PointerStyle::Move;
    }

    return ePointerStyle;
}


sal_Int32 OutlinerView::ImpInitPaste( sal_Int32& rStart )
{
    m_rOwner.m_bPasting = true;
    ESelection aSelection( m_pEditView->GetSelection() );
    aSelection.Adjust();
    rStart = aSelection.start.nPara;
    sal_Int32 nSize = aSelection.end.nPara - aSelection.start.nPara + 1;
    return nSize;
}


void OutlinerView::ImpPasted( sal_Int32 nStart, sal_Int32 nPrevParaCount, sal_Int32 nSize)
{
    m_rOwner.m_bPasting = false;
    sal_Int32 nCurParaCount = m_rOwner.m_pEditEngine->GetParagraphCount();
    if( nCurParaCount < nPrevParaCount )
        nSize = nSize - ( nPrevParaCount - nCurParaCount );
    else
        nSize = nSize + ( nCurParaCount - nPrevParaCount );
    m_rOwner.ImpTextPasted( nStart, nSize );
}

bool OutlinerView::Command(const CommandEvent& rCEvt)
{
    return m_pEditView->Command(rCEvt);
}

void OutlinerView::SelectRange( sal_Int32 nFirst, sal_Int32 nCount )
{
    ESelection aSel(nFirst, 0, nFirst + nCount, EE_TEXTPOS_MAX);
    m_pEditView->SetSelection( aSel );
}


sal_Int32 OutlinerView::ImpCalcSelectedPages( bool bIncludeFirstSelected )
{
    ESelection aSel( m_pEditView->GetSelection() );
    aSel.Adjust();

    sal_Int32 nPages = 0;
    sal_Int32 nFirstPage = EE_PARA_MAX;
    sal_Int32 nStartPara = aSel.start.nPara;
    if ( !bIncludeFirstSelected )
        nStartPara++;   // All paragraphs after StartPara will be deleted
    for (sal_Int32 nPara = nStartPara; nPara <= aSel.end.nPara; nPara++)
    {
        if( m_rOwner.GetEditEngine().HasParaFlag(nPara, ParaFlag::ISPAGE) )
        {
            nPages++;
            if (nFirstPage == EE_PARA_MAX)
                nFirstPage = nPara;
        }
    }

    if( nPages )
    {
        m_rOwner.m_nDepthChangedHdlPrevDepth = nPages;
        m_rOwner.mnFirstSelPage = nFirstPage;
    }

    return nPages;
}


void OutlinerView::ToggleBullets()
{
    m_rOwner.UndoActionStart( OLUNDO_DEPTH );

    ESelection aSel( m_pEditView->GetSelection() );
    aSel.Adjust();

    const bool bUpdate = m_rOwner.m_pEditEngine->SetUpdateLayout( false );

    sal_Int16 nNewDepth = -2;
    const SvxNumRule* pDefaultBulletNumRule = nullptr;

    for (sal_Int32 nPara = aSel.start.nPara; nPara <= aSel.end.nPara; nPara++)
    {
        if( nNewDepth == -2 )
        {
            nNewDepth = (m_rOwner.GetDepth(nPara) == -1) ? 0 : -1;
            if ( nNewDepth == 0 )
            {
                // determine default numbering rule for bullets
                const ESelection aSelection(nPara, 0);
                const SfxItemSet aTmpSet(m_rOwner.m_pEditEngine->GetAttribs(aSelection));
                const SfxPoolItem& rPoolItem = aTmpSet.GetPool()->GetUserOrPoolDefaultItem( EE_PARA_NUMBULLET );
                const SvxNumBulletItem* pNumBulletItem = dynamic_cast< const SvxNumBulletItem* >(&rPoolItem);
                pDefaultBulletNumRule =  pNumBulletItem ? &pNumBulletItem->GetNumRule() : nullptr;
            }
        }

        m_rOwner.SetDepth( nPara, nNewDepth );

        if( nNewDepth == -1 )
        {
            const SfxItemSet& rAttrs = m_rOwner.GetParaAttribs( nPara );
            if ( rAttrs.GetItemState( EE_PARA_BULLETSTATE ) == SfxItemState::SET )
            {
                SfxItemSet aAttrs(rAttrs);
                aAttrs.ClearItem( EE_PARA_BULLETSTATE );
                m_rOwner.SetParaAttribs( nPara, aAttrs );
            }
        }
        else
        {
            if ( pDefaultBulletNumRule )
            {
                const SvxNumberFormat* pFmt = m_rOwner.GetNumberFormat( nPara );
                if ( !pFmt
                     || ( pFmt->GetNumberingType() != SVX_NUM_BITMAP
                          && pFmt->GetNumberingType() != SVX_NUM_CHAR_SPECIAL ) )
                {
                    SfxItemSet aAttrs( m_rOwner.GetParaAttribs( nPara ) );
                    SvxNumRule aNewNumRule( *pDefaultBulletNumRule );
                    aAttrs.Put( SvxNumBulletItem( std::move(aNewNumRule), EE_PARA_NUMBULLET ) );
                    m_rOwner.SetParaAttribs( nPara, aAttrs );
                }
            }
        }
    }

    const sal_Int32 nParaCount = m_rOwner.GetEditEngine().GetParagraphCount();
    m_rOwner.ImplCheckParagraphs(aSel.start.nPara, nParaCount);

    sal_Int32 nEndPara = (nParaCount > 0) ? nParaCount-1 : nParaCount;
    m_rOwner.m_pEditEngine->QuickMarkInvalid(ESelection(aSel.start.nPara, 0, nEndPara, 0));

    m_rOwner.m_pEditEngine->SetUpdateLayout( bUpdate );

    m_rOwner.UndoActionEnd();
}

bool OutlinerView::IsBulletOrNumbering(bool& bBullets, bool& bNumbering)
{
    //TODO: returns true if the same list is active in the selection,
    // sets bBullets/bNumbering if the related list type is found
    bool bBulletFound = false;
    bool bNumberingFound = false;

    ESelection aSel( m_pEditView->GetSelection() );
    aSel.Adjust();
    for (sal_Int32 nPara = aSel.start.nPara; nPara <= aSel.end.nPara; nPara++)
    {
        if (m_rOwner.GetDepth(nPara) < 0)
            return false;
        const SvxNumberFormat* pFmt = m_rOwner.GetNumberFormat(nPara);
        if (pFmt)
        {
            sal_Int16 nNumType = pFmt->GetNumberingType();
            if (nNumType != SVX_NUM_BITMAP && nNumType != SVX_NUM_CHAR_SPECIAL)
                bNumberingFound = true;
            else
                bBulletFound = true;
        }
    }
    if (bNumberingFound)
    {
        if (bBulletFound)
            return false;
        bNumbering = true;
    }
    else
        bBullets = true;
    return true;
}

void OutlinerView::ToggleBulletsNumbering(
    const bool bToggle,
    const bool bHandleBullets,
    const SvxNumRule* pNumRule )
{
    ESelection aSel( m_pEditView->GetSelection() );
    aSel.Adjust();

    bool bToggleOn = true;
    if ( bToggle )
    {
        bToggleOn = false;
        const sal_Int16 nBulletNumberingStatus( m_rOwner.GetBulletsNumberingStatus( aSel.start.nPara, aSel.end.nPara ) );
        if ( nBulletNumberingStatus != 0 && bHandleBullets )
        {
            // not all paragraphs have bullets and method called to toggle bullets --> bullets on
            bToggleOn = true;
        }
        else if ( nBulletNumberingStatus != 1 && !bHandleBullets )
        {
            // not all paragraphs have numbering and method called to toggle numberings --> numberings on
            bToggleOn = true;
        }
    }
    if ( bToggleOn )
    {
        // apply bullets/numbering for selected paragraphs
        ApplyBulletsNumbering( bHandleBullets, pNumRule, bToggle, true );
    }
    else
    {
        // switch off bullets/numbering for selected paragraphs
        SwitchOffBulletsNumbering( true );
    }
}

void OutlinerView::EnsureNumberingIsOn()
{
    m_rOwner.UndoActionStart(OLUNDO_DEPTH);

    ESelection aSel(m_pEditView->GetSelection());
    aSel.Adjust();

    const bool bUpdate = m_rOwner.m_pEditEngine->IsUpdateLayout();
    m_rOwner.m_pEditEngine->SetUpdateLayout(false);

    for (sal_Int32 nPara = aSel.start.nPara; nPara <= aSel.end.nPara; nPara++)
    {
        if (m_rOwner.GetDepth(nPara) == -1)
            m_rOwner.SetDepth(nPara, 0);
    }

    sal_Int32 nParaCount = m_rOwner.GetEditEngine().GetParagraphCount();
    m_rOwner.ImplCheckParagraphs(aSel.start.nPara, nParaCount);

    const sal_Int32 nEndPara = (nParaCount > 0) ? nParaCount-1 : nParaCount;
    m_rOwner.m_pEditEngine->QuickMarkInvalid(ESelection(aSel.start.nPara, 0, nEndPara, 0));

    m_rOwner.m_pEditEngine->SetUpdateLayout(bUpdate);

    m_rOwner.UndoActionEnd();
}

void OutlinerView::ApplyBulletsNumbering(
    const bool bHandleBullets,
    const SvxNumRule* pNewNumRule,
    const bool bCheckCurrentNumRuleBeforeApplyingNewNumRule,
    const bool bAtSelection )
{
    if (!m_rOwner.m_pEditEngine)
        return;

    m_rOwner.UndoActionStart(OLUNDO_DEPTH);
    const bool bUpdate = m_rOwner.m_pEditEngine->SetUpdateLayout(false);

    sal_Int32 nStartPara = 0;
    sal_Int32 nEndPara = 0;
    if ( bAtSelection )
    {
        ESelection aSel( m_pEditView->GetSelection() );
        aSel.Adjust();
        nStartPara = aSel.start.nPara;
        nEndPara = aSel.end.nPara;
    }
    else
    {
        nStartPara = 0;
        nEndPara = m_rOwner.GetEditEngine().GetParagraphCount() - 1;
    }

    for (sal_Int32 nPara = nStartPara; nPara <= nEndPara; ++nPara)
    {
        const sal_Int16 nDepth = m_rOwner.GetDepth(nPara);
        if ( nDepth == -1 )
        {
            m_rOwner.SetDepth( nPara, 0 );
        }

        const SfxItemSet& rAttrs = m_rOwner.GetParaAttribs(nPara);
        SfxItemSet aAttrs(rAttrs);
        aAttrs.Put(SfxBoolItem(EE_PARA_BULLETSTATE, true));

        // apply new numbering rule
        if ( pNewNumRule )
        {
            bool bApplyNumRule = false;
            if ( !bCheckCurrentNumRuleBeforeApplyingNewNumRule )
            {
                bApplyNumRule = true;
            }
            else
            {
                const SvxNumberFormat* pFmt = m_rOwner.GetNumberFormat(nPara);
                if (!pFmt)
                {
                    bApplyNumRule = true;
                }
                else
                {
                    sal_Int16 nNumType = pFmt->GetNumberingType();
                    if ( bHandleBullets
                         && nNumType != SVX_NUM_BITMAP && nNumType != SVX_NUM_CHAR_SPECIAL)
                    {
                        // Set to Normal bullet, old bullet type is Numbering bullet.
                        bApplyNumRule = true;
                    }
                    else if ( !bHandleBullets
                              && (nNumType == SVX_NUM_BITMAP || nNumType == SVX_NUM_CHAR_SPECIAL))
                    {
                        // Set to Numbering bullet, old bullet type is Normal bullet.
                        bApplyNumRule = true;
                    }
                }
            }

            if ( bApplyNumRule )
            {
                SvxNumRule aNewRule(*pNewNumRule);

                // Get old bullet space.
                {
                    const SvxNumBulletItem* pNumBulletItem = rAttrs.GetItemIfSet(EE_PARA_NUMBULLET, false);
                    if (pNumBulletItem)
                    {
                        // Use default value when has not contain bullet item.
                        ESelection aSelection(nPara, 0);
                        SfxItemSet aTmpSet(m_rOwner.m_pEditEngine->GetAttribs(aSelection));
                        pNumBulletItem = aTmpSet.GetItem(EE_PARA_NUMBULLET);
                    }

                    if (pNumBulletItem)
                    {
                        const sal_uInt16 nLevelCnt = std::min(pNumBulletItem->GetNumRule().GetLevelCount(), aNewRule.GetLevelCount());
                        for ( sal_uInt16 nLevel = 0; nLevel < nLevelCnt; ++nLevel )
                        {
                            const SvxNumberFormat* pOldFmt = pNumBulletItem->GetNumRule().Get(nLevel);
                            const SvxNumberFormat* pNewFmt = aNewRule.Get(nLevel);
                            if (pOldFmt && pNewFmt && (pOldFmt->GetFirstLineOffset() != pNewFmt->GetFirstLineOffset() || pOldFmt->GetAbsLSpace() != pNewFmt->GetAbsLSpace()))
                            {
                                SvxNumberFormat aNewFmtClone(*pNewFmt);
                                aNewFmtClone.SetFirstLineOffset(pOldFmt->GetFirstLineOffset());
                                aNewFmtClone.SetAbsLSpace(pOldFmt->GetAbsLSpace());
                                aNewRule.SetLevel(nLevel, &aNewFmtClone);
                            }
                        }
                    }
                }

                aAttrs.Put(SvxNumBulletItem(std::move(aNewRule), EE_PARA_NUMBULLET));
            }
        }
        m_rOwner.SetParaAttribs(nPara, aAttrs);
    }

    const sal_uInt16 nParaCount = static_cast<sal_uInt16>(m_rOwner.GetEditEngine().GetParagraphCount());
    m_rOwner.ImplCheckParagraphs( nStartPara, nParaCount );
    m_rOwner.m_pEditEngine->QuickMarkInvalid( ESelection( nStartPara, 0, nParaCount, 0 ) );

    m_rOwner.m_pEditEngine->SetUpdateLayout( bUpdate );

    m_rOwner.UndoActionEnd();
}


void OutlinerView::SwitchOffBulletsNumbering(
    const bool bAtSelection )
{
    sal_Int32 nStartPara = 0;
    sal_Int32 nEndPara = 0;
    if ( bAtSelection )
    {
        ESelection aSel( m_pEditView->GetSelection() );
        aSel.Adjust();
        nStartPara = aSel.start.nPara;
        nEndPara = aSel.end.nPara;
    }
    else
    {
        nStartPara = 0;
        nEndPara = m_rOwner.GetEditEngine().GetParagraphCount() - 1;
    }

    m_rOwner.UndoActionStart( OLUNDO_DEPTH );
    const bool bUpdate = m_rOwner.m_pEditEngine->SetUpdateLayout( false );

    for ( sal_Int32 nPara = nStartPara; nPara <= nEndPara; ++nPara )
    {
        m_rOwner.SetDepth( nPara, -1 );

        const SfxItemSet& rAttrs = m_rOwner.GetParaAttribs( nPara );
        if (rAttrs.GetItemState( EE_PARA_BULLETSTATE ) == SfxItemState::SET)
        {
            SfxItemSet aAttrs(rAttrs);
            aAttrs.ClearItem( EE_PARA_BULLETSTATE );

            if (m_rOwner.GetOutlinerMode() == OutlinerMode::OutlineObject)
            {
                // Outliner shape: also clear the SvxNumRule, so a next "switch on" will again
                // work with styles from the master page.
                aAttrs.ClearItem(EE_PARA_NUMBULLET);
            }

            m_rOwner.SetParaAttribs( nPara, aAttrs );
        }
    }

    const sal_uInt16 nParaCount = static_cast<sal_uInt16>(m_rOwner.GetEditEngine().GetParagraphCount());
    m_rOwner.ImplCheckParagraphs( nStartPara, nParaCount );
    m_rOwner.m_pEditEngine->QuickMarkInvalid( ESelection( nStartPara, 0, nParaCount, 0 ) );

    m_rOwner.m_pEditEngine->SetUpdateLayout( bUpdate );
    m_rOwner.UndoActionEnd();
}


void OutlinerView::RemoveAttribsKeepLanguages( bool bRemoveParaAttribs )
{
    RemoveAttribs( bRemoveParaAttribs, true /*keep language attribs*/ );
}

void OutlinerView::RemoveAttribs( bool bRemoveParaAttribs, bool bKeepLanguages )
{
    bool bUpdate = m_rOwner.SetUpdateLayout( false );
    m_rOwner.UndoActionStart( OLUNDO_ATTR );
    if (bKeepLanguages)
        m_pEditView->RemoveAttribsKeepLanguages( bRemoveParaAttribs );
    else
        m_pEditView->RemoveAttribs( bRemoveParaAttribs );
    if ( bRemoveParaAttribs )
    {
        // Loop through all paragraphs and set indentation and level
        ESelection aSel = m_pEditView->GetSelection();
        aSel.Adjust();
        for (sal_Int32 nPara = aSel.start.nPara; nPara <= aSel.end.nPara; nPara++)
        {
            m_rOwner.ImplInitDepth( nPara, m_rOwner.GetEditEngine().GetNumberingDepth(nPara), false );
        }
    }
    m_rOwner.UndoActionEnd();
    m_rOwner.SetUpdateLayout( bUpdate );
}


// ======================   Simple pass-through   =======================


void OutlinerView::InsertText( const OUString& rNew, bool bSelect )
{
    if( m_rOwner.m_bFirstParaIsEmpty )
        m_rOwner.Insert( OUString() );
    m_pEditView->InsertText( rNew, bSelect );
}

void OutlinerView::SetVisArea( const tools::Rectangle& rRect )
{
    m_pEditView->SetVisArea( rRect );
}


void OutlinerView::SetSelection( const ESelection& rSel )
{
    m_pEditView->SetSelection( rSel );
}

void OutlinerView::GetSelectionRectangles(std::vector<tools::Rectangle>& rLogicRects) const
{
    m_pEditView->GetSelectionRectangles(rLogicRects);
}

void OutlinerView::SetReadOnly( bool bReadOnly )
{
    m_pEditView->SetReadOnly( bReadOnly );
}

bool OutlinerView::IsReadOnly() const
{
    return m_pEditView->IsReadOnly();
}

bool OutlinerView::HasSelection() const
{
    return m_pEditView->HasSelection();
}

void OutlinerView::ShowCursor( bool bGotoCursor, bool bActivate )
{
    m_pEditView->ShowCursor( bGotoCursor, /*bForceVisCursor=*/true, bActivate );
}

void OutlinerView::HideCursor(bool bDeactivate)
{
    m_pEditView->HideCursor(bDeactivate);
}

bool OutlinerView::IsCursorVisible() const { return m_pEditView->IsCursorVisible(); }

void OutlinerView::SetWindow( vcl::Window* pWin )
{
    m_pEditView->SetWindow( pWin );
}

vcl::Window* OutlinerView::GetWindow() const
{
    return m_pEditView->GetWindow();
}

void OutlinerView::SetOutputArea( const tools::Rectangle& rRect )
{
    m_pEditView->SetOutputArea( rRect );
}

tools::Rectangle const & OutlinerView::GetOutputArea() const
{
    return m_pEditView->GetOutputArea();
}

OUString OutlinerView::GetSelected() const
{
    return m_pEditView->GetSelected();
}

void OutlinerView::StartSpeller(weld::Widget* pDialogParent)
{
    m_pEditView->StartSpeller(pDialogParent);
}

EESpellState OutlinerView::StartThesaurus(weld::Widget* pDialogParent)
{
    return m_pEditView->StartThesaurus(pDialogParent);
}

void OutlinerView::StartTextConversion(weld::Widget* pDialogParent,
    LanguageType nSrcLang, LanguageType nDestLang, const vcl::Font *pDestFont,
    sal_Int32 nOptions, bool bIsInteractive, bool bMultipleDoc )
{
    if (
        (LANGUAGE_KOREAN == nSrcLang && LANGUAGE_KOREAN == nDestLang) ||
        (LANGUAGE_CHINESE_SIMPLIFIED  == nSrcLang && LANGUAGE_CHINESE_TRADITIONAL == nDestLang) ||
        (LANGUAGE_CHINESE_TRADITIONAL == nSrcLang && LANGUAGE_CHINESE_SIMPLIFIED  == nDestLang)
       )
    {
        m_pEditView->StartTextConversion(pDialogParent, nSrcLang, nDestLang, pDestFont, nOptions, bIsInteractive, bMultipleDoc);
    }
    else
    {
        OSL_FAIL( "unexpected language" );
    }
}


sal_Int32 OutlinerView::StartSearchAndReplace( const SvxSearchItem& rSearchItem )
{
    return m_pEditView->StartSearchAndReplace( rSearchItem );
}

void OutlinerView::TransliterateText( TransliterationFlags nTransliterationMode )
{
    m_pEditView->TransliterateText( nTransliterationMode );
}

ESelection OutlinerView::GetSelection() const
{
    return m_pEditView->GetSelection();
}


void OutlinerView::Scroll( tools::Long nHorzScroll, tools::Long nVertScroll )
{
    m_pEditView->Scroll( nHorzScroll, nVertScroll );
}

void OutlinerView::SetControlWord( EVControlBits nWord )
{
    m_pEditView->SetControlWord( nWord );
}

EVControlBits OutlinerView::GetControlWord() const
{
    return m_pEditView->GetControlWord();
}

void OutlinerView::SetAnchorMode( EEAnchorMode eMode )
{
    m_pEditView->SetAnchorMode( eMode );
}

EEAnchorMode OutlinerView::GetAnchorMode() const
{
    return m_pEditView->GetAnchorMode();
}

void OutlinerView::Copy()
{
    m_pEditView->Copy();
}

void OutlinerView::InsertField( const SvxFieldItem& rFld )
{
    m_pEditView->InsertField( rFld );
}

std::optional<SvxFieldItem> OutlinerView::GetFieldUnderMousePointer() const
{
    return m_pEditView->GetFieldUnderMousePointer();
}

std::optional<SvxFieldItem> OutlinerView::GetFieldAtSelection(bool bAlsoCheckBeforeCursor) const
{
    return m_pEditView->GetFieldAtSelection(bAlsoCheckBeforeCursor);
}

void OutlinerView::SelectFieldAtCursor()
{
    m_pEditView->SelectFieldAtCursor();
}

void OutlinerView::InsertFieldAndSelect(const SvxFieldItem& rFld)
{
    m_pEditView->InsertFieldAndSelect(rFld);
}

void OutlinerView::SetInvalidateMore( sal_uInt16 nPixel )
{
    m_pEditView->SetInvalidateMore( nPixel );
}


sal_uInt16 OutlinerView::GetInvalidateMore() const
{
    return m_pEditView->GetInvalidateMore();
}


bool OutlinerView::IsCursorAtWrongSpelledWord()
{
    return m_pEditView->IsCursorAtWrongSpelledWord();
}


bool OutlinerView::IsWrongSpelledWordAtPos( const Point& rPosPixel )
{
    return m_pEditView->IsWrongSpelledWordAtPos( rPosPixel, /*bMarkIfWrong*/false );
}

bool OutlinerView::ExecuteSpellPopup(const Point& rPosPixel)
{
    return m_pEditView->ExecuteSpellPopup(rPosPixel);
}

void OutlinerView::Read( SvStream& rInput, EETextFormat eFormat, SvKeyValueIterator* pHTTPHeaderAttrs )
{
    sal_Int32 nOldParaCount = m_pEditView->getEditEngine().GetParagraphCount();
    ESelection aOldSel = m_pEditView->GetSelection();
    aOldSel.Adjust();

    m_pEditView->Read( rInput, eFormat, pHTTPHeaderAttrs );

    tools::Long nParaDiff = m_pEditView->getEditEngine().GetParagraphCount() - nOldParaCount;
    sal_Int32 nChangesStart = aOldSel.start.nPara;
    sal_Int32 nChangesEnd = nChangesStart + nParaDiff + (aOldSel.end.nPara-aOldSel.start.nPara);

    for ( sal_Int32 n = nChangesStart; n <= nChangesEnd; n++ )
    {
        if ( m_rOwner.GetOutlinerMode() == OutlinerMode::OutlineObject )
            m_rOwner.ImplSetLevelDependentStyleSheet( n );
    }

    m_rOwner.ImpFilterIndents( nChangesStart, nChangesEnd );
}

void OutlinerView::SetBackgroundColor( const Color& rColor )
{
    m_pEditView->SetBackgroundColor( rColor );
}

void OutlinerView::RegisterViewShell(OutlinerViewShell* pViewShell)
{
    m_pEditView->RegisterViewShell(pViewShell);
}

Color const & OutlinerView::GetBackgroundColor() const
{
    return m_pEditView->GetBackgroundColor();
}

SfxItemSet OutlinerView::GetAttribs()
{
    return m_pEditView->GetAttribs();
}

SvtScriptType OutlinerView::GetSelectedScriptType() const
{
    return m_pEditView->GetSelectedScriptType();
}

OUString OutlinerView::GetSurroundingText() const
{
    return m_pEditView->GetSurroundingText();
}

Selection OutlinerView::GetSurroundingTextSelection() const
{
    return m_pEditView->GetSurroundingTextSelection();
}

bool OutlinerView::DeleteSurroundingText(const Selection& rSelection)
{
    return m_pEditView->DeleteSurroundingText(rSelection);
}

// ===== some code for thesaurus sub menu within context menu

namespace {

bool isSingleScriptType( SvtScriptType nScriptType )
{
    sal_uInt8 nScriptCount = 0;

    if (nScriptType & SvtScriptType::LATIN)
        ++nScriptCount;
    if (nScriptType & SvtScriptType::ASIAN)
        ++nScriptCount;
    if (nScriptType & SvtScriptType::COMPLEX)
        ++nScriptCount;

    return nScriptCount == 1;
}

}

// returns: true if a word for thesaurus look-up was found at the current cursor position.
// The status string will be word + iso language string (e.g. "light#en-US")
bool GetStatusValueForThesaurusFromContext(
    OUString &rStatusVal,
    LanguageType &rLang,
    const EditView &rEditView )
{
    // get text and locale for thesaurus look up
    OUString aText;
    EditEngine& rEditEngine = rEditView.getEditEngine();
    ESelection aTextSel( rEditView.GetSelection() );
    if (!aTextSel.HasRange())
        aTextSel = rEditEngine.GetWord( aTextSel, i18n::WordType::DICTIONARY_WORD );
    aText = rEditEngine.GetText( aTextSel );
    aTextSel.Adjust();

    if (!isSingleScriptType(rEditEngine.GetScriptType(aTextSel)))
        return false;

    LanguageType nLang = rEditEngine.GetLanguage(aTextSel.start.nPara, aTextSel.start.nIndex).nLang;
    OUString aLangText( LanguageTag::convertToBcp47( nLang ) );

    // set word and locale to look up as status value
    rStatusVal  = aText + "#" + aLangText;
    rLang       = nLang;

    return aText.getLength() > 0;
}


void ReplaceTextWithSynonym( EditView &rEditView, const OUString &rSynonmText )
{
    // get selection to use
    ESelection aCurSel( rEditView.GetSelection() );
    if (!rEditView.HasSelection())
    {
        // select the same word that was used in GetStatusValueForThesaurusFromContext by calling GetWord.
        // (In the end both functions will call ImpEditEngine::SelectWord)
        rEditView.SelectCurrentWord( i18n::WordType::DICTIONARY_WORD );
        aCurSel = rEditView.GetSelection();
    }

    // replace word ...
    rEditView.InsertText( rSynonmText );
    rEditView.ShowCursor( true, false );
}


/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
