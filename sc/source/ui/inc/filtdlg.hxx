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

#include <address.hxx>
#include "anyrefdg.hxx"
#include <queryparam.hxx>
#include <filterentries.hxx>
#include <queryentry.hxx>

#include <vcl/weld/Builder.hxx>
#include <vcl/weld/Button.hxx>
#include <vcl/weld/CheckButton.hxx>
#include <vcl/weld/ComboBox.hxx>
#include <vcl/weld/Container.hxx>
#include <vcl/weld/Expander.hxx>
#include <vcl/weld/Label.hxx>
#include <vcl/weld/ScrolledWindow.hxx>
#include <vcl/idle.hxx>

#include <memory>
#include <deque>
#include <vector>
#include <map>

class ScFilterOptionsMgr;
class ScViewData;
class ScDocument;
class ScQueryItem;

/// The widgets of one condition in the Standard Filter dialog, built from
/// standardfilterrow.ui into the list of conditions.
class ScFilterConditionRow
{
public:
    /// nRow counts from 0. The widget ids end with nRow + 1, such as field1 for the first row.
    ScFilterConditionRow(weld::Container* pParent, size_t nRow);
    ~ScFilterConditionRow();

    std::unique_ptr<weld::Builder> m_xBuilder;
    std::unique_ptr<weld::Container> m_xRow;
    std::unique_ptr<weld::Label> m_xFtConnect;
    std::unique_ptr<weld::Label> m_xFtField;
    std::unique_ptr<weld::Label> m_xFtCondition;
    std::unique_ptr<weld::Label> m_xFtValue;
    std::unique_ptr<weld::ComboBox> m_xLbConnect;
    std::unique_ptr<weld::ComboBox> m_xLbField;
    std::unique_ptr<weld::ComboBox> m_xLbCondition;
    std::unique_ptr<weld::ComboBox> m_xEdValue;
    std::unique_ptr<weld::ComboBox> m_xLbColor;
    std::unique_ptr<weld::Button> m_xBtnRemove;

private:
    weld::Container* m_pParent;
};

class ScFilterDlg : public ScAnyRefDlgController
{
    struct EntryList
    {
        ScFilterEntries maFilterEntries;
        size_t mnHeaderPos;

        EntryList(const EntryList&) = delete;
        const EntryList& operator=(const EntryList&) = delete;

        EntryList();
    };
    typedef std::map<SCCOL, std::unique_ptr<EntryList>> EntryListsMap;
public:
    ScFilterDlg(SfxBindings* pB, SfxChildWindow* pCW, weld::Window* pParent,
                ScViewData& rData,
                const SfxItemSet& rArgSet);
    virtual ~ScFilterDlg() override;

    virtual void    SetReference( const ScRange& rRef, ScDocument& rDoc ) override;

    virtual bool    IsRefInputMode() const override;
    virtual void    SetActive() override;

    virtual void    Close() override;

private:
    const OUString aStrUndefined;
    const OUString aStrNone;

    const OUString aStrEmpty;
    const OUString aStrNotEmpty;
    const OUString aStrColumn;
    const OUString aStrFontColor;
    const OUString aStrBackgroundColor;

    std::unique_ptr<ScFilterOptionsMgr> pOptionsMgr;

    const sal_uInt16        nWhichQuery;
    ScQueryParam        theQueryData;
    std::unique_ptr<ScQueryItem> pOutItem;
    ScViewData&         rViewData;
    ScDocument&         rDoc;
    SCTAB               nSrcTab;

    std::deque<bool>   maHasDates;
    std::deque<bool>   maRefreshExceptQuery;
    bool                bRefInputMode;

    EntryListsMap m_EntryLists;

    // Hack: RefInput control
    std::unique_ptr<Timer>  pTimer;

    std::unique_ptr<weld::Container> m_xConditions;
    std::unique_ptr<weld::ScrolledWindow> m_xScrollBar;
    std::unique_ptr<weld::Button> m_xBtnAddCondition;
    Idle maScrollToEndIdle;
    /// Row i shows the query entry i of theQueryData.
    std::vector<std::unique_ptr<ScFilterConditionRow>> maRows;
    std::unique_ptr<weld::Expander> m_xExpander;

    std::unique_ptr<weld::Button> m_xBtnClear;
    std::unique_ptr<weld::Button> m_xBtnOk;
    std::unique_ptr<weld::Button> m_xBtnCancel;

    std::unique_ptr<weld::CheckButton> m_xBtnCase;
    std::unique_ptr<weld::CheckButton> m_xBtnRegExp;
    std::unique_ptr<weld::CheckButton> m_xBtnHeader;
    std::unique_ptr<weld::CheckButton> m_xBtnUnique;
    std::unique_ptr<weld::CheckButton> m_xBtnCopyResult;
    std::unique_ptr<weld::ComboBox> m_xLbCopyArea;
    std::unique_ptr<formula::RefEdit> m_xEdCopyArea;
    std::unique_ptr<formula::RefButton> m_xRbCopyArea;
    std::unique_ptr<weld::CheckButton> m_xBtnDestPers;
    std::unique_ptr<weld::Label> m_xFtDbAreaLabel;
    std::unique_ptr<weld::Label> m_xFtDbArea;

private:
    void            Init            ();
    void            FillFieldList   ( weld::ComboBox& rField );
    void            AppendRow       ();
    void            RemoveRowsFrom  ( size_t nRow );
    void            RefreshRows     ();
    /// Sets the field, the condition and the value or colour of row nRow. nFieldSelPos is the
    /// position in the field list. With bShowEntry false the row shows the default condition
    /// and an empty value, otherwise the condition and value of query entry nRow.
    void            FillRow         ( size_t nRow, size_t nFieldSelPos, bool bShowEntry );
    void            UpdateAddCondition();
    void            UpdateConditionsHeight();
    size_t          FindRow         ( const weld::Widget& rWidget ) const;
    void            UpdateValueList ( size_t nList );
    void            UpdateHdrInValueList( size_t nList );
    void            ClearValueList  ( size_t nList );
    void            SetRowSensitive ( size_t nRow, bool bSensitive );
    /// Sets the first row and its query entry to the field none, the default condition and an
    /// empty value, with all widgets of the row enabled.
    void            ClearFirstRow   ();
    void            ClearEntriesFrom( size_t nEntry );
    void            UpdateColorList ( size_t nList );
    size_t          GetFieldSelPos  ( SCCOL nField );
    /// tdf#82008 - removes the query entry of row nRowToDelete and moves the later entries up by
    /// one. With bRemoveLastRow the last row goes too, otherwise it stays with an unused entry.
    void            RemoveQueryEntry( SCSIZE nRowToDelete, bool bRemoveLastRow );
    ScQueryItem*    GetOutputItem   ();
    void            SetValString    ( const OUString& rQueryStr,
                                      const ScQueryEntry::Item& rItem,
                                      OUString& rValStr );

    // Handler:
    DECL_LINK( ConnectSelectHdl, weld::ComboBox&, void );
    DECL_LINK( FieldSelectHdl, weld::ComboBox&, void );
    DECL_LINK( ConditionSelectHdl, weld::ComboBox&, void );
    DECL_LINK( ColorSelectHdl, weld::ComboBox&, void );
    DECL_LINK( ValModifyHdl, weld::ComboBox&, void );
    DECL_LINK( CheckBoxHdl,  weld::Toggleable&, void );
    DECL_LINK( BtnClearHdl,  weld::Button&, void );
    DECL_LINK( BtnRemoveHdl, weld::Button&, void );
    DECL_LINK( EndDlgHdl,    weld::Button&, void );
    DECL_LINK( BtnAddConditionHdl, weld::Button&, void );
    DECL_LINK( ScrollToEndHdl, Timer*, void );
    DECL_LINK( MoreExpandedHdl, weld::Expander&, void );

    // Hack: RefInput control
    DECL_LINK( TimeOutHdl, Timer*, void );
};

class ScSpecialFilterDlg : public ScAnyRefDlgController
{
public:
    ScSpecialFilterDlg(SfxBindings& rBindings, SfxChildWindow* pCW, weld::Window* pParent,
                       ScViewData& rData, const SfxItemSet& rArgSet);
    virtual ~ScSpecialFilterDlg() override;

    virtual void    SetReference( const ScRange& rRef, ScDocument& rDoc ) override;

    virtual bool    IsRefInputMode() const override;
    virtual void    SetActive() override;

    virtual void    Close() override;

private:
    const OUString m_aStrUndefined;

    std::unique_ptr<ScFilterOptionsMgr> m_pOptionsMgr;

    const sal_uInt16 m_nWhichQuery;
    const ScQueryParam m_theQueryData;
    std::unique_ptr<ScQueryItem> m_pOutItem;
    ScViewData& m_rViewData;
    ScDocument& m_rDoc;

    bool m_bRefInputMode;

    formula::RefEdit* m_pRefInputEdit;

    std::unique_ptr<weld::ComboBox> m_xLbFilterArea;
    std::unique_ptr<formula::RefEdit> m_xEdFilterArea;
    std::unique_ptr<formula::RefButton> m_xRbFilterArea;

    std::unique_ptr<weld::Expander> m_xExpander;
    std::unique_ptr<weld::CheckButton> m_xBtnCase;
    std::unique_ptr<weld::CheckButton> m_xBtnRegExp;
    std::unique_ptr<weld::CheckButton> m_xBtnHeader;
    std::unique_ptr<weld::CheckButton> m_xBtnUnique;
    std::unique_ptr<weld::CheckButton> m_xBtnCopyResult;
    std::unique_ptr<weld::ComboBox> m_xLbCopyArea;
    std::unique_ptr<formula::RefEdit> m_xEdCopyArea;
    std::unique_ptr<formula::RefButton> m_xRbCopyArea;
    std::unique_ptr<weld::CheckButton> m_xBtnDestPers;
    std::unique_ptr<weld::Label> m_xFtDbAreaLabel;
    std::unique_ptr<weld::Label> m_xFtDbArea;

    std::unique_ptr<weld::Button> m_xBtnOk;
    std::unique_ptr<weld::Button> m_xBtnCancel;

    std::unique_ptr<weld::Frame> m_xFilterFrame;

private:
    void            Init( const SfxItemSet& rArgSet );
    ScQueryItem*    GetOutputItem( const ScQueryParam& rParam,
                                    const ScRange& rSource );

    // Handler
    DECL_LINK( FilterAreaSelHdl, weld::ComboBox&, void );
    DECL_LINK( FilterAreaModHdl, formula::RefEdit&, void );
    DECL_LINK( EndDlgHdl,  weld::Button&, void );

    // RefInput control
    DECL_LINK( RefInputEditHdl, formula::RefEdit&, void );
    DECL_LINK( RefInputButtonHdl, formula::RefButton&, void );
    void RefInputHdl();
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
