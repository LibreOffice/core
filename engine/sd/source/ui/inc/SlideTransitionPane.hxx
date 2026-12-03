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

#include "SlideSorterViewShell.hxx"

#include "EventMultiplexer.hxx"
#include <svtools/valueset.hxx>
#include <sfx2/sidebar/ILayoutableWindow.hxx>
#include <sfx2/sidebar/PanelLayout.hxx>
#include <svl/lstner.hxx>
#include <vcl/idle.hxx>
#include <vcl/weld.hxx>

#include <vector>
#include <map>

class SdDrawDocument;
namespace com::sun::star::drawing { class XDrawView; }
namespace sdtools { class EventMultiplexerEvent; }

namespace sd
{
class TransitionPreset;
class ViewShellBase;

namespace impl
{
    struct TransitionEffect;
}

struct TransitionEntry
{
    OUString msIcon;
    OUString msLabel;
    size_t mnIndex = 0;
    std::vector<OUString> mnVariants;
    std::shared_ptr<TransitionPreset> mpPreset;
};

class SlideTransitionPane final : public PanelLayout
                          , public sfx2::sidebar::ILayoutableWindow
                          , public SfxListener
{
public:
    explicit SlideTransitionPane(
        weld::Widget* pParent,
        ViewShellBase & rBase);
    virtual ~SlideTransitionPane() override;

    // ILayoutableWindow
    virtual css::ui::LayoutSize GetHeightForWidth (const sal_Int32 nWidth) override;

    void onSelectionChanged();
    void onChangeCurrentPage();

private:
    void updateControls();
    void updateControlState();
    void updateVariants(std::shared_ptr<TransitionPreset> const& pPreset);
    void selectTransitionEntry(int nIndex);

    void updateSoundList();
    void openSoundFileDialog();

    impl::TransitionEffect getTransitionEffectFromControls() const;

    void applyToSelectedPages(bool bPreview);

    void addListener();
    void removeListener();

    virtual void Notify(SfxBroadcaster& rBroadcaster, const SfxHint& rHint) override;

    ::sd::slidesorter::SharedPageSelection getSelectedPages() const;

    void Initialize();

    DECL_LINK( ApplyToAllButtonClicked, weld::Button&, void );
    DECL_LINK( AutoPreviewClicked, weld::Toggleable&, void );

    DECL_LINK( TransitionSelected, weld::IconView&, bool );
    DECL_LINK( AdvanceSlideRadioButtonToggled, weld::Toggleable&, void );
    DECL_LINK( RepeatAfterRadioButtonToggled, weld::Toggleable&, void );
    DECL_LINK( AdvanceTimeModified, weld::MetricSpinButton&, void );
    DECL_LINK( RepeatAfterTimeModified, weld::MetricSpinButton&, void );
    DECL_LINK( VariantListBoxSelected, weld::ComboBox&, void );
    DECL_LINK( DurationModifiedHdl, weld::MetricSpinButton&, void );
    DECL_LINK( DurationLoseFocusHdl, weld::Widget&, void );
    DECL_LINK( SoundListBoxSelected, weld::ComboBox&, void );
    DECL_LINK( LoopSoundBoxChecked, weld::Toggleable&, void );
    DECL_LINK( EventMultiplexerListener, sdtools::EventMultiplexerEvent&, void );
    DECL_LINK(LateInitCallback, Timer *, void);
    DECL_LINK(UpdateControlsHdl, Timer *, void);

    ViewShellBase &   mrBase;
    SdDrawDocument *  mpDrawDoc;
    std::shared_ptr<sdtools::EventMultiplexer> mpEventMultiplexer;

    std::unique_ptr<weld::IconView> mxTransitionsIconView;
    std::unique_ptr<weld::ScrolledWindow> mxTransitionsScrollWindow;
    std::unique_ptr<weld::Frame> mxRepeatAutoFrame;
    std::unique_ptr<weld::ComboBox> mxLB_VARIANT;
    std::unique_ptr<weld::MetricSpinButton> mxCBX_duration;
    std::unique_ptr<weld::Label> mxFT_SOUND;
    std::unique_ptr<weld::ComboBox> mxLB_SOUND;
    std::unique_ptr<weld::CheckButton> mxCB_LOOP_SOUND;
    std::unique_ptr<weld::RadioButton> mxRB_ADVANCE_ON_MOUSE;
    std::unique_ptr<weld::RadioButton> mxRB_ADVANCE_AUTO;
    std::unique_ptr<weld::MetricSpinButton> mxMF_ADVANCE_AUTO_AFTER;
    std::unique_ptr<weld::RadioButton> mxRB_REPEAT_DISABLED;
    std::unique_ptr<weld::RadioButton> mxRB_REPEAT_AUTO;
    std::unique_ptr<weld::MetricSpinButton> mxMF_REPEAT_AUTO_AFTER;
    std::unique_ptr<weld::Button> mxPB_APPLY_TO_ALL;
    std::unique_ptr<weld::Button> mxPB_PLAY;
    std::unique_ptr<weld::CheckButton> mxCB_AUTO_PREVIEW;

    cpo::uno::Reference< css::drawing::XDrawView >             mxView;

    std::unordered_map<OUString, std::unique_ptr<TransitionEntry>> maTranstionMap;

    bool         mbHasSelection;
    bool         mbUpdatingControls;
    /// The position of the first sound in the sound list. The entries before it are no sounds.
    sal_Int32    mnFirstSoundEntry;

    std::vector<OUString>  maSoundList;
    mutable OUString maCurrentSoundFile;

    Timer maLateInitTimer;

    /// Brings the controls up to date with the selected slides once the notices about changes
    /// of the page, the selection or the document stop arriving.
    Idle maUpdateControlsIdle;

    bool mbInApplyToPages = false;
};

} //  namespace sd

// INCLUDED_SD_SOURCE_UI_ANIMATIONS_SLIDETRANSITIONPANE_HXX

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
