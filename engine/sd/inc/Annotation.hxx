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

#include <sal/config.h>
#include <sal/types.h>
#include <memory>

#include <com/sun/star/office/XAnnotation.hpp>
#include <comphelper/compbase.hxx>
#include <cppuhelper/propertysetmixin.hxx>
#include <svl/lstner.hxx>
#include <svx/annotation/Annotation.hxx>
#include <tools/gen.hxx>
#include <unotools/weakref.hxx>

#include "sdpage.hxx"
#include "sddllapi.h"

#include <basegfx/polygon/b2dpolygon.hxx>
#include <tools/color.hxx>

class SdrObject;
class SdrUndoAction;

namespace cpo::uno { template <typename > class Reference; }

namespace sd
{

rtl::Reference<sdr::annotation::Annotation> createAnnotation(SdPage* pPage);

std::unique_ptr<SdrUndoAction> CreateUndoInsertOrRemoveAnnotation(rtl::Reference<sdr::annotation::Annotation>& xAnnotation, bool bInsert);

class UNLESS_MERGELIBS(SAL_DLLPUBLIC_RTTI) Annotation final : public sdr::annotation::Annotation,
                                                            public SfxListener
{
public:
    explicit Annotation(const cpo::uno::Reference<cpo::uno::XComponentContext>& context, SdrPage* pPage);
    Annotation(const Annotation&) = delete;
    Annotation& operator=(const Annotation&) = delete;

    virtual ~Annotation();

    // css::beans::XPropertySet:
    virtual cpo::uno::Reference<css::beans::XPropertySetInfo> getPropertySetInfo() override;
    virtual void setPropertyValue(const OUString & aPropertyName, const cpo::uno::Any & aValue) override;
    virtual cpo::uno::Any getPropertyValue(const OUString & PropertyName) override;
    virtual void addPropertyChangeListener(const OUString & aPropertyName, const cpo::uno::Reference<css::beans::XPropertyChangeListener> & xListener) override;
    virtual void removePropertyChangeListener(const OUString & aPropertyName, const cpo::uno::Reference<css::beans::XPropertyChangeListener> & aListener) override;
    virtual void addVetoableChangeListener(const OUString & PropertyName, const cpo::uno::Reference<css::beans::XVetoableChangeListener> & aListener) override;
    virtual void removeVetoableChangeListener(const OUString & PropertyName, const cpo::uno::Reference<css::beans::XVetoableChangeListener> & aListener) override;

    // css::office::XAnnotation:
    virtual cpo::uno::Any getAnchor() override;
    SD_DLLPUBLIC virtual css::geometry::RealPoint2D getPosition() override;
    virtual void setPosition(const css::geometry::RealPoint2D & the_value) override;
    virtual css::geometry::RealSize2D getSize() override;
    virtual void setSize(const css::geometry::RealSize2D& _size) override;
    SD_DLLPUBLIC virtual OUString getAuthor() override;
    virtual void setAuthor(const OUString & the_value) override;
    SD_DLLPUBLIC virtual OUString getInitials() override;
    virtual void setInitials(const OUString & the_value) override;
    SD_DLLPUBLIC virtual css::util::DateTime getDateTime() override;
    virtual void setDateTime(const css::util::DateTime & the_value) override;
    SD_DLLPUBLIC virtual css::util::DateTime getDateTimeUTC() override;
    virtual void setDateTimeUTC(const css::util::DateTime & the_value) override;

    void createChangeUndo();
    rtl::Reference<sdr::annotation::Annotation> clone(SdrPage* pTargetPage) override;

    /// Ties the comment to a shape until the document is closed. When the top right corner of
    /// the shape moves, the comment moves by the same distance. The tie is not saved.
    SD_DLLPUBLIC void LinkToShape(SdrObject& rShape);

    virtual void Notify(SfxBroadcaster& rBroadcaster, const SfxHint& rHint) override;

private:
    void createChangeUndoImpl(std::unique_lock<std::mutex>& g);
    void FollowLinkedShape(const SdrObject& rShape);

    /// The shape the comment is tied to, or empty when it is tied to none.
    unotools::WeakReference<SdrObject> m_xLinkedShape;
    /// The top right corner of the linked shape the last time the comment was placed beside it.
    Point m_aLinkedShapeCorner;
};

}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
