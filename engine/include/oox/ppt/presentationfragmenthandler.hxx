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

#ifndef INCLUDED_OOX_PPT_PRESENTATIONFRAGMENTHANDLER_HXX
#define INCLUDED_OOX_PPT_PRESENTATIONFRAGMENTHANDLER_HXX

#include <unordered_map>
#include <vector>

#include <com/sun/star/awt/Size.hpp>
#include <oox/core/contexthandler.hxx>
#include <oox/core/fragmenthandler.hxx>
#include <oox/core/fragmenthandler2.hxx>
#include <oox/drawingml/drawingmltypes.hxx>
#include <oox/ppt/customshowlistcontext.hxx>
#include <oox/ppt/comments.hxx>
#include <oox/ppt/slidepersist.hxx>
#include <rtl/ustring.hxx>
#include <sal/types.h>

namespace oox::core { class XmlFilterBase; }

namespace oox::ppt {

class PowerPointImport;

class PresentationFragmentHandler final : public ::oox::core::FragmentHandler2
{
public:
    PresentationFragmentHandler(::oox::core::XmlFilterBase& rFilter, const OUString& rFragmentPath);
    virtual ~PresentationFragmentHandler() noexcept override;
    virtual void finalizeImport() override;
    virtual ::oox::core::ContextHandlerRef onCreateContext( sal_Int32 aElementToken, const AttributeList& rAttribs ) override;

private:
    void importSlide( const ::oox::core::FragmentHandlerRef& rSlideFragmentHandler,
                        const oox::ppt::SlidePersistPtr& rPersist );
    void importSlide(sal_uInt32 nSlide, sal_Int32 nPagesImported, bool bImportNotes);
    void importMasterSlides();
    void importMasterSlide(const cpo::uno::Reference<css::frame::XModel>& xModel,
                           ::oox::ppt::PowerPointImport& rFilter,
                           const OUString& rMasterFragmentPath);
    void saveThemeToGrabBag(const oox::drawingml::ThemePtr& pThemePtr, sal_Int32 nThemeIdx);
    void saveColorMapToGrabBag(const oox::drawingml::ClrMapPtr& pClrMapPtr);
    /// Keeps the placeholders a slide master states for itself, which the model has no place for
    void saveMasterPlaceholdersToGrabBag(
        const cpo::uno::Reference<css::drawing::XDrawPage>& rxPage,
        const std::vector<css::beans::PropertyValue>& rPlaceholders);
    void saveLayoutColorMapToGrabBag(const oox::drawingml::ClrMapPtr& pClrMapPtr,
                                     sal_Int32 nMasterIndex);
    void importCustomSlideShow(std::vector<CustomShow>& rCustomShowList);
    static void importSlideNames(const ::oox::core::XmlFilterBase& rFilter, const std::vector<SlidePersistPtr>& rSlidePersist);
    void saveSections();

    struct SectionData
    {
        OUString maName;
        OUString maId;
        std::vector<sal_Int32> maSldIdList;
    };

    std::vector< OUString > maSlideMasterVector;
    std::vector< OUString > maSlidesVector;
    std::vector< OUString > maNotesMasterVector;
    std::unordered_map< sal_Int32, sal_Int32 > maSlideIdToIndexMap;
    std::vector< SectionData > maSectionList;
    ::oox::drawingml::TextListStylePtr mpTextListStyle;

    css::awt::Size              maSlideSize;
    css::awt::Size              maNotesSize;

    std::vector< CustomShow >   maCustomShowList;

    CommentAuthorList           maAuthorList;
    bool                        mbCommentAuthorsRead; // read commentAuthors.xml only once
    ModernCommentAuthorList maModernAuthorList;
    bool mbModernCommentAuthorsRead = false; // read authors.xml only once
    /// True when any slide took its comments from the older comment part.
    bool mbOlderCommentsRead = false;
    /// True when any slide took its comments from the newer comment part.
    bool mbModernCommentsRead = false;

    bool mbEmbedTrueTypeFonts = false;
    bool mbInSectionExtension = false;
};

}

#endif // INCLUDED_OOX_PPT_PRESENTATIONFRAGMENTHANDLER_HXX

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
