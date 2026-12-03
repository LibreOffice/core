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

#include "fuconstr.hxx"
#include <svx/svdotext.hxx>
#include <unotools/weakref.hxx>

class FontList;
class OutlinerView;

namespace sd {

/**
 * Base class for text functions
 */
class FuText
    : public FuConstruct
{
public:

    static rtl::Reference<FuPoor> Create( ViewShell& rViewSh, ::sd::Window* pWin, ::sd::View* pView, SdDrawDocument& rDoc, SfxRequest& rReq );
    virtual void DoExecute( SfxRequest& rReq ) override;

    virtual bool KeyInput(const KeyEvent& rKEvt) override;
    virtual bool MouseMove(const MouseEvent& rMEvt) override;
    virtual bool MouseButtonUp(const MouseEvent& rMEvt) override;
    virtual bool MouseButtonDown(const MouseEvent& rMEvt) override;
    virtual bool RequestHelp(const HelpEvent& rHEvt) override;
    virtual void ReceiveRequest(SfxRequest& rReq) override;
    virtual void DoubleClick(const MouseEvent& rMEvt) override;

    virtual void Activate() override;           ///< activates the function
    virtual void Deactivate() override;         ///< deactivates the function

    /// Begins the edit of the text object of the function. The caret goes to the end of the text
    /// with bCaretAtEnd, and otherwise to the press rMEvt when it is on the text.
    void SetInEditMode(const MouseEvent& rMEvt, bool bQuickDrag, bool bCaretAtEnd = false);
    /// Takes that text, inserted just now for this function, as the one it made itself, and
    /// edits it: leaving it goes back to the selection, and a text left empty goes again.
    void    EditCreatedText(SdrTextObj& rText);
    void    DeleteDefaultText();
    /// True for an empty placeholder on a slide whose prompt goes when an edit begins on it: a
    /// title, an outline, a text or a notes placeholder.
    static bool RemovesPrompt(SdrObject& rObject);
    /// Removes the prompt of rObject, for which RemovesPrompt is true, from rOutliner, which
    /// holds the text of an edit begun on it.
    static void RemovePrompt(::Outliner& rOutliner, SdrObject& rObject);
    SdrTextObj* GetTextObj() { return mxTextObj.get().get(); }

    virtual rtl::Reference<SdrObject> CreateDefaultObject(const sal_uInt16 nID, const ::tools::Rectangle& rRectangle) override;
    /// Makes the text object CreateDefaultObject makes for the text function of nSlotId in rView,
    /// with no edit running on it.
    static rtl::Reference<SdrObject> MakeDefaultTextObject(::sd::View& rView, SfxItemPool& rPool,
                                                           sal_uInt16 nSlotId, sal_uInt16 nID,
                                                           const ::tools::Rectangle& rRectangle);

    /** is called when the current function should be aborted. <p>
        This is used when a function gets a KEY_ESCAPE but can also
        be called directly.

        @returns true if an active function was aborted
    */
    virtual bool cancel() override;

    static void ChangeFontSize( bool, OutlinerView*, const FontList*, ::sd::View* );

    void InvalidateBindings();


protected:
    FuText (ViewShell& rViewSh,
        ::sd::Window* pWin,
        ::sd::View* pView,
        SdDrawDocument& rDoc,
        SfxRequest& rReq);

private:
    virtual void disposing() override;

    ::unotools::WeakReference<SdrTextObj>
                        mxTextObj;
    bool                bFirstObjCreated;
    bool                bJustEndedEdit;

    SfxRequest&         rRequest;

    /// True when an edit begun without a press puts the caret at the end of the text.
    bool BeginsWithCaretAtEnd() const;

    static void ImpSetAttributesForNewTextObject(SdrTextObj* pTxtObj, sal_uInt16 nSlotId,
                                                 SfxItemPool& rPool);
    static void ImpSetAttributesFitToSize(SdrTextObj* pTxtObj, SfxItemPool& rPool);
    static void ImpSetAttributesFitToSizeVertical(SdrTextObj* pTxtObj, SfxItemPool& rPool);
};

} // end of namespace sd

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
