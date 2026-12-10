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

#include <com/sun/star/document/XEventListener.hpp>

#include <rtl/ustring.hxx>
#include <tools/gen.hxx>

#include <comphelper/compbase.hxx>

#include <optional>

namespace com::sun::star::drawing { class XDrawView; }
namespace com::sun::star::office { class XAnnotationAccess; }
namespace com::sun::star::office { class XAnnotation; }

class SfxRequest;
class SdrObject;
class SdPage;
class SdDrawDocument;
struct ImplSVEvent;

namespace sdr::annotation { class Annotation; }
namespace sdtools { class EventMultiplexerEvent; }

namespace sd
{
class Annotation;
class ViewShellBase;
class View;
class DrawController;

typedef comphelper::WeakComponentImplHelper <
    css::document::XEventListener
    > AnnotationManagerImplBase;

class AnnotationManagerImpl : public AnnotationManagerImplBase
{
public:
    explicit AnnotationManagerImpl( ViewShellBase& rViewShellBase );

    void init();

    // WeakComponentImplHelper
    virtual void disposing (std::unique_lock<std::mutex>&) override;

    // XEventListener
    virtual void notifyEvent( const css::document::EventObject& Event ) override;
    virtual void disposing( const css::lang::EventObject& Source ) override;

    void ExecuteAnnotation (SfxRequest const & rRequest);
    void GetAnnotationState (SfxItemSet& rItemSet);

    void ExecuteInsertAnnotation(SfxRequest const & rReq);
    void ExecuteDeleteAnnotation(SfxRequest const & rReq);
    void ExecuteEditAnnotation(SfxRequest const & rReq);
    void ExecuteReplyToAnnotation(SfxRequest const & rReq);
    void ExecuteResolveAnnotation(SfxRequest const & rReq);

    void SelectNextAnnotation(bool bForward);

    void SelectAnnotation(rtl::Reference<sdr::annotation::Annotation> const& xAnnotation, bool bEdit = false);
    void GetSelectedAnnotation(rtl::Reference<sdr::annotation::Annotation>& xAnnotation);

    /**
     * Insert a new annotation on the current page. When oPosition holds a
     * value, the annotation is placed at that point (mm/100, top-left origin).
     * Otherwise, when shapes are selected, it is placed at the top right corner of the
     * selection. Without a selection the next free spot is found by scanning the page from
     * (0, 0).
     * When oSize holds a value (mm100), the annotation marker spans that
     * area; otherwise a small fixed marker is used. The explicit-position /
     * explicit-size paths are used by Online for click-to-place and
     * drag-to-area insertion on PDFs.
     */
    void InsertAnnotation(const OUString& rText, std::optional<Point> oPosition = {},
                          std::optional<Size> oSize = {});
    void DeleteAnnotation(rtl::Reference<sdr::annotation::Annotation> const& xAnnotation);
    void DeleteAnnotationsByAuthor( std::u16string_view sAuthor );
    void DeleteAllAnnotations();

    static Color GetColorDark(sal_uInt16 aAuthorIndex);
    static Color GetColorLight(sal_uInt16 aAuthorIndex);
    static Color GetColor(sal_uInt16 aAuthorIndex);

    void onSelectionChanged();

    void addListener();
    void removeListener();

    void invalidateSlots();

    DECL_LINK(EventMultiplexerListener, sdtools::EventMultiplexerEvent&, void);
    DECL_LINK(UpdateTagsHdl, void *, void);

    void UpdateTags(bool bSynchron = false);
    void SyncAnnotationObjects();

    SdPage* GetNextPage( SdPage const * pPage, bool bForward );

    SdPage* GetCurrentPage();

    /// Top left corner (mm/100) for a new annotation at the top right corner of the shapes
    /// selected on rPage, kept inside the page. Empty when no shape is selected.
    /// rpSingleShape is the selected shape when exactly one is selected, otherwise null.
    std::optional<Point> GetPositionBesideSelection(const SdPage& rPage,
                                                    SdrObject*& rpSingleShape) const;

    void ShowAnnotations(bool bShow);
    static bool isVisibleAnnotations();

private:
    ViewShellBase& mrBase;
    SdDrawDocument* mpDoc;

    rtl::Reference< ::sd::DrawController > mxView;
    rtl::Reference<SdPage> mxCurrentPage;
    rtl::Reference<sdr::annotation::Annotation> mxSelectedAnnotation;

    bool mbShowAnnotations;
    ImplSVEvent * mnUpdateTagsEvent;

    rtl::Reference<sdr::annotation::Annotation> GetAnnotationById(sal_uInt32 nAnnotationId);
};

OUString getAnnotationDateTimeString( const cpo::uno::Reference< css::office::XAnnotation >& xAnnotation );

SfxItemPool* GetAnnotationPool();

css::util::DateTime getCurrentDateTime();

/** Stamps the annotation with the wall clock its author reads and the moment that stands for. */
void stampWithCurrentTime(const cpo::uno::Reference<css::office::XAnnotation>& xAnnotation);

}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
