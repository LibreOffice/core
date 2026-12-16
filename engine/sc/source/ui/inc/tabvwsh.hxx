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

#include <formula/errorcodes.hxx>
#include <formula/opcode.hxx>
#include <svx/fmshell.hxx>
#include <svx/svdobjkind.hxx>
#include <svl/style.hxx>
#include <sfx2/viewsh.hxx>
#include <editeng/svxenum.hxx>
#include <o3tl/deleter.hxx>
#include <rtl/ref.hxx>
#include <scdllapi.h>
#include "dbfunc.hxx"
#include "target.hxx"
#include <shellids.hxx>
#include <tabprotection.hxx>
#include <com/sun/star/ui/dialogs/DialogClosedEvent.hpp>
#include <com/sun/star/sheet/XSpreadsheet.hpp>
#include <dragdata.hxx>

#include <memory>
#include <map>

namespace com::sun::star::drawing { class XShapes; }
namespace com::sun::star::table { struct CellRangeAddress; }

class SdrGrafObj;
class SdrObject;
class SdrOle2Obj;
namespace com::sun::star::drawing { class XShapes; }
namespace com::sun::star::table { struct CellRangeAddress; }
class ScTableSheetObj;
class ScChangeAction;
class SfxAbstractTabDialog;
class SfxBindings;
class SfxChildWindow;
class SvxNumberInfoItem;
struct SfxChildWinInfo;
class AbstractScInsertTableDlg;
class AbstractScMoveTableDlg;
class AbstractScTabBgColorDlg;
class AbstractScStringInputDlg;
class ScStyleSaveData;
class ScAuditingShell;
class ScDrawShell;
class ScDrawTextObjectBar;
class ScEditShell;
class ScInputHandler;
class ScPivotShell;
class ScDrawFormShell;
class ScCellShell;
class ScOleObjectShell;
class ScGraphicShell;
class ScMediaShell;
class ScChartShell;
class ScPageBreakShell;
class ScDPObject;
class ScNavigatorSettings;
class ScDrawTransferObj;
class ScCondFormatDlgData;
class ScDispatchProviderInterceptor;
class ScTableShell;
class ScTableSheetObj;

namespace sc {
    class SparklineShell;
}

struct ScHeaderFieldData;

namespace editeng { class SvxBorderLine; }

namespace svx {
    class ExtrusionBar;
    class FontworkBar;
}

enum ObjectSelectionType
{
    OST_NONE,
    OST_Cell,
    OST_Editing,
    OST_DrawText,
    OST_Drawing,
    OST_DrawForm,
    OST_Pivot,
    OST_Auditing,
    OST_OleObject,
    OST_Chart,
    OST_Graphic,
    OST_Media,
    OST_Sparkline,
    OST_Table,
};

class ScFormEditData;
class ScViewOptiChangesListener;
class SAL_DLLPUBLIC_RTTI ScTabViewShell : public SfxViewShell, public ScDBFunc
{
private:
    rtl::Reference<ScViewOptiChangesListener> mChangesListener;
    struct SendFormulabarUpdate
    {
        OUString m_aText;
        OUString m_aSelection;
        sal_uInt64 m_nShellId;
        OUString m_separator;
        std::chrono::steady_clock::time_point m_nTimeStamp;

        SendFormulabarUpdate()
            : m_nShellId(0)
        {
        }

        void Send();
    };

    SendFormulabarUpdate maSendFormulabarUpdate;

    ObjectSelectionType     eCurOST;
    sal_uInt16              nDrawSfxId;
    SdrObjKind              eFormObjKind;
    OUString                sDrawCustom;                // current custom shape type
    std::unique_ptr<ScDrawShell>         pDrawShell;
    std::unique_ptr<ScDrawTextObjectBar> pDrawTextShell;
    std::unique_ptr<ScEditShell>         pEditShell;
    std::unique_ptr<ScPivotShell>        pPivotShell;
    std::unique_ptr<sc::SparklineShell>  m_pSparklineShell;
    std::unique_ptr<ScTableShell>        m_pTableShell;
    std::unique_ptr<ScAuditingShell>     pAuditingShell;
    std::unique_ptr<ScDrawFormShell>     pDrawFormShell;
    std::unique_ptr<ScCellShell>         pCellShell;
    std::unique_ptr<ScOleObjectShell>    pOleObjectShell;
    std::unique_ptr<ScChartShell>        pChartShell;
    std::unique_ptr<ScGraphicShell>      pGraphicShell;
    std::unique_ptr<ScMediaShell>        pMediaShell;
    std::unique_ptr<ScPageBreakShell>    pPageBreakShell;
    std::unique_ptr<svx::ExtrusionBar>   pExtrusionBarShell;
    std::unique_ptr<svx::FontworkBar>    pFontworkBarShell;

    std::unique_ptr<FmFormShell> pFormShell;

    std::unique_ptr<ScFormEditData> mpFormEditData;
    std::unique_ptr<ScInputHandler, o3tl::default_delete<ScInputHandler>> mpInputHandler;              // for OLE input cell

    std::unique_ptr<::editeng::SvxBorderLine> pCurFrameLine;

    rtl::Reference<ScDispatchProviderInterceptor> xDisProvInterceptor;

    Point                   aWinPos;

    ScTabViewTarget         aTarget;
    std::unique_ptr<ScDPObject> pDialogDPObject;

    std::unique_ptr<ScNavigatorSettings> pNavSettings;

    // used in first Activate
    bool                    bFirstActivate;

    bool                    bActiveDrawSh;
    bool                    bActiveDrawTextSh;
    bool                    bActiveDrawFormSh;
    bool                    bActiveOleObjectSh;
    bool                    bActiveChartSh;
    bool                    bActiveGraphicSh;
    bool                    bActiveMediaSh;
    bool                    bActiveEditSh;

    bool                    bFormShellAtTop;            // does the FormShell need to be on top?

    bool                    bDontSwitch;                // Don't turn off EditShell
    bool                    bInFormatDialog;            // for GetSelectionText

    bool                    bReadOnly;                  // to detect status changes

    bool                    bIsActive;

    bool                    bForceFocusOnCurCell; // #i123629#

    bool                    bInPrepareClose;
    bool                    bInDispose;

    bool                    bMoveKeepEdit;

    sal_uInt16              nCurRefDlgId;

    bool                    bIsTabChangeInProgress;

    std::unique_ptr<SfxBroadcaster> pAccessibilityBroadcaster;

    // ugly hack for Add button in ScNameDlg
    std::map<OUString, ScRangeName> m_RangeMap;
    bool    mbInSwitch;
    OUString   maName;
    OUString   maScope;

    std::unique_ptr<ScDragData> m_pDragData;
    // temporary data for exchange in the used multi-dialog structure
    std::shared_ptr<ScCondFormatDlgData> m_pScCondFormatDlgData;

    // Chart insert wizard's mark to make sure it undoes the correct thing in COKit case
    UndoStackMark m_InsertWizardUndoMark = MARK_INVALID;

    /// Cell for the desktop "Go to First Error" button. Unused in COOL.
    ScAddress m_aRefErrorCell;

    void ShowRefErrorInfoBar(const ScAddress& rFormulaCell);
    void NotifyExpandRefsSkipped();

private:
    void    Construct( TriState nForceDesignMode );

    SfxShell*       GetMySubShell() const;

    void            DoReadUserData( std::u16string_view rData );
    void            DoReadUserDataSequence( const cpo::uno::Sequence< css::beans::PropertyValue >& rSettings );
    bool            IsSignatureLineSelected();
    bool            IsSignatureLineSigned();
    /// The selected image when it is the only selected object and has a QR code or barcode.
    const SdrGrafObj* GetSelectedQrCode();

    /// The tracked changes in the selection, or the one on top at the cursor.
    std::vector<ScChangeAction*> GetSelectedChangeActions();
    void            GotoChangeAction( bool bNext );
    void            SelectChangeAction( const ScChangeAction& rAction );
    void            InvalidateChangeActionSlots();

    DECL_LINK( SimpleRefClose, const OUString*, void );
    DECL_LINK( SimpleRefDone, const OUString&, void );
    DECL_LINK( SimpleRefAborted, const OUString&, void );
    DECL_LINK( SimpleRefChange, const OUString&, void );
    DECL_LINK( FormControlActivated, LinkParamNone*, void );
    DECL_LINK( DialogClosedHdl, css::ui::dialogs::DialogClosedEvent*, void );
    DECL_LINK( GoToRefErrorHdl, weld::Button&, void );

protected:
    virtual void    Activate(bool bMDI) override;
    virtual void    Deactivate(bool bMDI) override;
    virtual bool    PrepareClose( bool bUI = true ) override;

    virtual void    ShowCursor(bool bOn) override;

    virtual void    Move() override;     // notification

    virtual void    InnerResizePixel( const Point &rOfs, const Size &rSize, bool inplaceEditModeChange ) override; // new
    virtual void    OuterResizePixel( const Point &rOfs, const Size &rSize ) override;
    virtual void    SetZoomFactor( double fZoomX, double fZoomY ) override;

    virtual void    QueryObjAreaPixel( tools::Rectangle& rRect ) const override;

    virtual OUString GetSelectionText( bool bWholeWord = false, bool bOnlyASample = false ) override;
    virtual bool HasSelection(bool bMustHaveText) const override;

    virtual void    WriteUserData(OUString &, bool bBrowse = false) override;
    virtual void    ReadUserData(const OUString &, bool bBrowse = false) override;
    virtual void    WriteUserDataSequence (cpo::uno::Sequence < css::beans::PropertyValue >& ) override;
    virtual void    ReadUserDataSequence (const cpo::uno::Sequence < css::beans::PropertyValue >& ) override;

    virtual void    UIDeactivated( SfxInPlaceClient* pClient ) override;

    virtual bool    KeyInput( const KeyEvent &rKeyEvent ) override;
    virtual SdrView* GetDrawView() const override;
    virtual std::vector<OUString> GetParentContextNames() const override;

public:
                    SFX_DECL_INTERFACE(SCID_TABVIEW_SHELL)
                    SFX_DECL_VIEWFACTORY(ScTabViewShell);

private:
    /// SfxInterface initializer.
    static void InitInterface_Impl();

public:
                    /** -> Clone Method for Factory
                        Created from a general shell and inherit as much as possible */
                    ScTabViewShell(SfxViewFrame& rViewFrame, SfxViewShell* pOldSh);

    virtual         ~ScTabViewShell() override;

    weld::Window*   GetDialogParent();

    // Rename the Table at the cursor via a name-input dialog (SID_RENAME_CALCTABLE).
    void            ExecuteRenameCalcTable();

    SC_DLLPUBLIC bool IsRefInputMode() const;
    void            ExecuteInputDirect();

    void MarkWholeDBRangeAtCursor();

    void HandleDuplicateRecordsHighlight(const rtl::Reference<ScTableSheetObj>& ActiveSheet,
                                const css::table::CellRangeAddress& aRange,
                                bool bIncludesHeaders, bool bDuplicateRows,
                                const std::vector<int>& rSelectedEntries);
    void HandleDuplicateRecordsRemove(const rtl::Reference<ScTableSheetObj>& ActiveSheet,
                                const css::table::CellRangeAddress& aRange,
                                bool bIncludesHeaders, bool bDuplicateRows,
                                const std::vector<int>& rSelectedEntries,
                                sal_Int32* pnRemoved = nullptr, sal_Int32* pnRemaining = nullptr);
    rtl::Reference<ScTableSheetObj> GetRangeWithSheet(css::table::CellRangeAddress& rRangeData, bool& bHasData, bool bHasUnoArguments);
    void            ExtendSingleSelection(css::table::CellRangeAddress& rRangeData);

    const ScInputHandler* GetInputHandler() const { return mpInputHandler.get(); }
    ScInputHandler* GetInputHandler() { return mpInputHandler.get(); }
    SC_DLLPUBLIC const OUString* GetEditString() const;
    void            UpdateInputHandler( bool bForce = false, bool bStopEditing = true );
    void            UpdateInputHandlerCellAdjust( SvxCellHorJustify eJust );
    bool            TabKeyInput(const KeyEvent& rKEvt);
    bool            SfxKeyInput(const KeyEvent& rKEvt);

    void            SetActive();

    void            SetTabChangeInProgress(bool bState) { bIsTabChangeInProgress = bState; }
    bool            IsTabChangeInProgress() { return bIsTabChangeInProgress; }

    ::editeng::SvxBorderLine*   GetDefaultFrameLine() const { return pCurFrameLine.get(); }
    void            SetDefaultFrameLine(const ::editeng::SvxBorderLine* pLine );

    SC_DLLPUBLIC void Execute( SfxRequest& rReq );
    SC_DLLPUBLIC void GetState( SfxItemSet& rSet );

    void            ExecuteTable( SfxRequest& rReq );
    void            GetStateTable( SfxItemSet& rSet );

    void            WindowChanged();
    SC_DLLPUBLIC void ExecDraw(SfxRequest&);
    /// Creates the shape that the custom shape tool of nSlotId makes for rShapeType, in the
    /// default size, without inserting it. Null without a drawing view.
    rtl::Reference<SdrObject> MakeDefaultShape(sal_uInt16 nSlotId, const OUString& rShapeType);
    void            ExecDrawIns(SfxRequest& rReq);
    void            GetDrawState(SfxItemSet &rSet);
    void            GetDrawInsState(SfxItemSet &rSet);
    void            ExecGallery(const SfxRequest& rReq);
    void            ExecNavigatorWin(const SfxRequest& rReq);

    void            ExecChildWin(const SfxRequest& rReq);

    void            ExecImageMap( SfxRequest& rReq );
    void            GetImageMapState( SfxItemSet& rSet );

    void            ExecuteSave( SfxRequest& rReq );
    void            GetSaveState( SfxItemSet& rSet );
    void            ExecSearch( SfxRequest& rReq );

    void            ExecuteUndo(SfxRequest& rReq);
    void            GetUndoState(SfxItemSet &rSet);

    void            ExecuteObject(const SfxRequest& rReq);
    void            GetObjectState(SfxItemSet &rSet);

    void            ExecDrawOpt(const SfxRequest& rReq);
    void            GetDrawOptState(SfxItemSet &rSet);

    void            ExecStyle(SfxRequest& rReq);
    void            GetStyleState(SfxItemSet &rSet);

    void            UpdateDrawShell();
    SC_DLLPUBLIC void SetDrawShell( bool bActive );
    void            SetDrawTextShell( bool bActive );

    void            SetPivotShell( bool bActive );
    void            SetSparklineShell(bool bActive);
    void            SetTableShell(bool bActive);
    void            UpdateContextShells();
    void            SetDialogDPObject( std::unique_ptr<ScDPObject> pObj );
    const ScDPObject* GetDialogDPObject() const { return pDialogDPObject.get(); }

    void            SetDontSwitch(bool bFlag){bDontSwitch=bFlag;}

    void            SetAuditShell( bool bActive );
    void            SetDrawFormShell( bool bActive );
    void            SetEditShell(EditView* pView, bool bActive );
    void            SetOleObjectShell( bool bActive );
    void            SetChartShell( bool bActive );
    void            SetGraphicShell( bool bActive );
    void            SetMediaShell( bool bActive );

    void            SetDrawShellOrSub();
    void            SetCurSubShell( ObjectSelectionType eOST, bool bForce = false );

    void            SetFormShellAtTop( bool bSet );

    ObjectSelectionType GetCurObjectSelectionType() const { return eCurOST; }

    virtual ErrCode DoVerb(sal_Int32 nVerb) override;

    void            StopEditShell();
    void StopEditShellAndKillEditView(bool bNoPaint);
    bool            IsDrawTextShell() const;
    bool            IsAuditShell() const;

    void            SetDrawTextUndo( SfxUndoManager* pUndoMgr );

    void            FillFieldData( ScHeaderFieldData& rData );

    virtual void Notify( SfxBroadcaster& rBC, const SfxHint& rHint ) override;

    ScNavigatorSettings*    GetNavigatorSettings();

    // Drucken:
    virtual SfxPrinter*     GetPrinter( bool bCreate = false ) override;
    virtual sal_uInt16      SetPrinter( SfxPrinter* pNewPrinter,
                                          SfxPrinterChangeFlags nDiffFlags = SFX_PRINTER_ALL ) override;

    virtual bool            HasPrintOptionsPage() const override;
    virtual std::unique_ptr<SfxTabPage> CreatePrintOptionsPage(weld::Container* pPage, weld::DialogController* pController, const SfxItemSet &rOptions) override;

    void            ConnectObject( const SdrOle2Obj* pObj );
    SC_DLLPUBLIC void ActivateObject(SdrOle2Obj* pObj, sal_Int32 nVerb);
    void UpdateKitChangeTrackUser();
    void            SetInPlaceClientGridOffset(SfxInPlaceClient& rClient, SdrObject& rObject);
    void            UpdateInPlaceClientGridOffset();

    void            DeactivateOle();

    SAL_RET_MAYBENULL SC_DLLPUBLIC static ScTabViewShell* GetActiveViewShell();
    /// The Calc view with this id, or nullptr once that view is gone. Work deferred past the
    /// current call (a posted event, the callback of an async dialog) finds its view with it.
    SAL_RET_MAYBENULL static ScTabViewShell* GetViewShellOfId(ViewShellId nId);

    std::shared_ptr<SfxModelessDialogController> CreateRefDialogController(SfxBindings* pB, SfxChildWindow* pCW,
                                                    SfxChildWinInfo* pInfo,
                                                    weld::Window* pParent, sal_uInt16 nSlotId);

    void            UpdateOleZoom();

    virtual const FmFormShell* GetFormShell() const override { return pFormShell.get(); }
    virtual       FmFormShell* GetFormShell()       override { return pFormShell.get(); }

    void    InsertURL( const OUString& rName, const OUString& rURL, const OUString& rTarget,
                            sal_uInt16 nMode, const OUString& rTitle = OUString() );
    void    InsertURLButton( const OUString& rName, const OUString& rURL, const OUString& rTarget,
                            const Point* pInsPos );
    void    InsertURLField( const OUString& rName, const OUString& rURL, const OUString& rTarget,
                            const OUString& rTitle = OUString() );

    SC_DLLPUBLIC bool SelectObject( std::u16string_view rName );

    void    SetInFormatDialog(bool bFlag) {bInFormatDialog=bFlag;}

    void    ForceMove()     { Move(); }

    SC_DLLPUBLIC static std::unique_ptr<SvxNumberInfoItem> MakeNumberInfoItem( ScDocument& rDoc, const ScViewData& rViewData );

    static void UpdateNumberFormatter( const SvxNumberInfoItem&  rInfoItem );

    void    ExecuteCellFormatDlg( SfxRequest& rReq, const OUString &rTabPage);
    /// Whether this view may accept or reject tracked changes.
    bool    IsChangeManagementAllowed();

    bool    GetFunction( OUString& rFuncStr, FormulaError nErrCode );

    void    StartSimpleRefDialog( const OUString& rTitle, const OUString& rInitVal,
                                    bool bCloseOnButtonUp, bool bSingleCell, bool bMultiSelection );
    void    StopSimpleRefDialog();

    void    SetCurRefDlgId( sal_uInt16 nNew );

    void    AddAccessibilityObject( SfxListener& rObject );
    void    RemoveAccessibilityObject( SfxListener& rObject );
    void    BroadcastAccessibility( const SfxHint &rHint );
    bool    HasAccessibilityObjects() const;

    bool    ExecuteRetypePassDlg(ScPasswordHash eDesiredHash);
    void    ExecuteOnlyActiveSheetSavedDlg();

    void    FinishProtectTable();
    void    ExecProtectTable( SfxRequest& rReq );

    void    ExecGoToTab( SfxRequest& rReq, SfxBindings& rBindings );

    using ScTabView::ShowCursor;

    bool IsActive() const { return bIsActive; }
    OUString GetFormula(const ScAddress& rAddress);
    bool    UseSubTotal(ScRangeList* pRangeList);
    OUString DoAutoSum(bool& rRangeFinder, bool& rSubTotal, const OpCode eCode);

    // ugly hack to call Define Names from Manage Names
    void    SwitchBetweenRefDialogs(SfxModelessDialogController* pDialog);
    // #i123629#
    bool    GetForceFocusOnCurCell() const { return bForceFocusOnCurCell; }
    void SetForceFocusOnCurCell(bool bFlag) { bForceFocusOnCurCell=bFlag; }
    /// See SfxViewShell::getPart().
    int getPart() const override;
    /// See SfxViewShell::afterCallbackRegistered().
    void afterCallbackRegistered() override;
    /// See SfxViewShell::textEditContentChanged().
    void textEditContentChanged() override;
    /// See SfxViewShell::getKitPayload().
    std::optional<OString> getKitPayload(COKitCallbackType eType, int nViewId) const override;
    /// See SfxViewShell::NotifyCursor().
    void NotifyCursor(SfxViewShell* pViewShell) const override;
    /// See SfxViewShell::GetColorConfigColor().
    ::Color GetColorConfigColor(svtools::ColorConfigEntry nColorType) const override;
    /// Emits a COKitCallbackType::INVALIDATE_HEADER for all views whose current tab is equal to nCurrentTabIndex
    static void notifyAllViewsHeaderInvalidation(const SfxViewShell* pForViewShell, HeaderType eHeaderType, SCTAB nCurrentTabIndex);
    static bool isAnyEditViewInRange(const SfxViewShell* pForViewShell, bool bColumns, SCCOLROW nStart, SCCOLROW nEnd);
    /// Emits a COKitCallbackType::INVALIDATE_SHEET_GEOMETRY for all views whose current tab
    /// is equal to nCurrentTabIndex
    static void notifyAllViewsSheetGeomInvalidation(const SfxViewShell* pForViewShell, bool bColumns, bool bRows, bool bSizes,
                                                    bool bHidden, bool bFiltered, bool bGroups, SCTAB nCurrentTabIndex);
    /// Emits a COKitCallbackType::INVALIDATE_SHEET_INVENTORY for the sheet with the UUID rTabId
    /// to all views of rDocShell
    static void invalidateSheetInventory(const ScDocShell& rDocShell, const tools::Guid& rTabId);
    /**
     * Emits a COKitCallbackType::SHEET_INVENTORY_DELTA with rDelta to all
     * views of rDocShell
     */
    static void sendSheetInventoryDelta(const ScDocShell& rDocShell, const OString& rDelta);
    /// Drops the cached accumulated column or row positions of sheet nTab from index nStart on,
    /// in every view of the document of pForViewShell. The next position lookup recomputes them
    /// from the document.
    static void invalidateAllViewsKitPositions(const SfxViewShell* pForViewShell, bool bColumns,
                                               SCTAB nTab, SCCOLROW nStart);
    /// Tells every view on sheet nFirstTab or a later visible sheet that the whole geometry of
    /// its sheet changed, because a sheet was inserted, deleted or moved and the sheets from
    /// nFirstTab on carry new indexes. With bInvalidateTiles the tiles of those sheets are
    /// invalidated for rViewShell as well.
    static void notifyAllViewsTabsChanged(const ScTabViewShell& rViewShell, const ScDocument& rDoc,
                                          SCTAB nFirstTab, bool bInvalidateTiles = false);
    /// Drops all cached accumulated column and row positions of every sheet view holder table
    /// of nDefaultViewTab, in every view of the document.
    static void invalidateAllViewsKitSheetViewPositions(ScDocShell& rDocShell,
                                                        SCTAB nDefaultViewTab);
    void KitSendFormulabarUpdate(const EditView* pEditView, const OUString& rText, const ESelection& rSelection);
    cpo::uno::Reference<css::drawing::XShapes> getSelectedXShapes();
    SC_DLLPUBLIC static cpo::uno::Reference<css::datatransfer::XTransferable2> GetClipData(vcl::Window* pWin);

    void InitFormEditData(ScDocShell& rShell);
    void ClearFormEditData();
    ScFormEditData* GetFormEditData() { return mpFormEditData.get(); }

    virtual tools::Rectangle getKitVisibleArea() const override;
    virtual void setKitCellCursor(sal_Int32 nPart, const SfxCellPosition& rCell,
                                  const SfxCellPosition* pAnchor) override;

    const ScDragData& GetDragData() const { return *m_pDragData; }
    void SetDragObject(ScTransferObj* pCellObj, ScDrawTransferObj* pDrawObj);
    void ResetDragObject();
    void SetDragLink(const OUString& rDoc, const OUString& rTab, const OUString& rArea);
    void SetDragJump(ScDocument* pLocalDoc, const OUString& rTarget, const OUString& rText);

    void SetMoveKeepEdit(bool value) { bMoveKeepEdit = value; };
    bool GetMoveKeepEdit() { return bMoveKeepEdit; };

    void setScCondFormatDlgData(const std::shared_ptr<ScCondFormatDlgData>& rItem) { m_pScCondFormatDlgData = rItem; }
    const std::shared_ptr<ScCondFormatDlgData>& getScCondFormatDlgData() const { return m_pScCondFormatDlgData; }

    void SetInsertWizardUndoMark();

    DECL_LINK(SearchDialogHdl, SfxRequest&, void);

private:
    void ExecuteMoveTable( SfxRequest& rReq );
    void DoMoveTableFromDialog( SfxRequest& rReq, const VclPtr<AbstractScMoveTableDlg>& pDlg );
    void ExecuteInsertTable( SfxRequest& rReq );
    void DoInsertTableFromDialog( SfxRequest& rReq, const VclPtr<AbstractScInsertTableDlg>& pDlg );
    void ExecuteAppendOrRenameTable( SfxRequest& rReq );
    void ExecuteAppendOrRenameTableDialog( const VclPtr<AbstractScStringInputDlg>& pDlg, const std::shared_ptr<SfxRequest>& xReq, sal_uInt16 nSlot );
    bool DoAppendOrRenameTableDialog( sal_Int32 nResult, const VclPtr<AbstractScStringInputDlg>& pDlg, const std::shared_ptr<SfxRequest>& xReq, sal_uInt16 nSlot );
    void ExecuteSetTableBackgroundCol( SfxRequest& rReq );
    void ExecuteTableBackgroundDialog( const VclPtr<AbstractScTabBgColorDlg>& pDlg, const std::shared_ptr<SfxRequest>& xReq, Color aOldTabBgColor, sal_uInt16 nSlot );
    bool DoTableBackgroundDialog( sal_Int32 nResult, const VclPtr<AbstractScTabBgColorDlg>& pDlg, const std::shared_ptr<SfxRequest>& xReq, Color aOldTabBgColor, sal_uInt16 nSlot );
    void ExecuteApplyStyle(SfxRequest& rReq, SfxStyleSheetBasePool* pStylePool, SfxStyleSheetBase* pStyleSheet,
                           sal_uInt16 nSlotId, const OUString& aStyleName,
                           const std::shared_ptr<ScStyleSaveData>& rOldData,
                           const std::shared_ptr<ScStyleSaveData>& rNewData, SfxStyleFamily eFamily);
    void ExecuteStyleEdit(SfxRequest& rReq, SfxStyleSheetBase* pStyleSheet, sal_uInt16 nRetMask, sal_uInt16 nSlotId,
                            bool bAddUndo, bool bUndo,
                            const std::shared_ptr<ScStyleSaveData>& rOldData,
                            const std::shared_ptr<ScStyleSaveData>& rNewData,
                            SfxStyleFamily eFamily, bool bStyleToMarked, bool bListAction,
                            SdrObject* pEditObject, ESelection aSelection);
    void ExecuteStyleEditDialog(VclPtr<SfxAbstractTabDialog> pDlg,
                            SfxStyleSheetBase* pStyleSheet, sal_uInt16 nResult, sal_uInt16& rnRetMask,
                            std::shared_ptr<SfxItemSet> xOldSet, sal_uInt16 nSlotId,
                            bool& rbAddUndo,
                            ScStyleSaveData& rNewData, std::u16string_view aOldName);
    void ExecuteStyleEditPost(SfxRequest& rReq, SfxStyleSheetBase* pStyleSheet, sal_uInt16 nSlotId,
                            sal_uInt16 nRetMask, bool bAddUndo, bool bUndo, SfxStyleFamily eFamily,
                            ScStyleSaveData& rOldData, ScStyleSaveData& rNewData,
                            bool bStyleToMarked, bool bListAction,
                            SdrObject* pEditObject, ESelection aSelection);
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
