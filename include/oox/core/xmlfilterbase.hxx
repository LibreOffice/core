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

#ifndef INCLUDED_OOX_CORE_XMLFILTERBASE_HXX
#define INCLUDED_OOX_CORE_XMLFILTERBASE_HXX

#include <memory>
#include <string_view>

#include <com/sun/star/uno/Reference.hxx>
#include <oox/core/filterbase.hxx>
#include <oox/core/relations.hxx>
#include <oox/dllapi.h>
#include <oox/helper/storagebase.hxx>
#include <rtl/ustring.hxx>
#include <sal/types.h>

namespace com::sun::star {
    namespace document { class XDocumentProperties; }
    namespace drawing { class XShape; }
    namespace io { class XOutputStream; }
    namespace uno { class XComponentContext; }
    namespace xml::dom { class XDocument; }
    namespace xml::sax { class XFastSAXSerializable; }
}

namespace oox {
    namespace drawingml { class Theme; }
    namespace drawingml::chart { class ChartConverter; }
    namespace drawingml::chart { class ChartStyleConverter; }
    namespace drawingml::table {
        class TableStyleList;
        typedef std::shared_ptr< TableStyleList > TableStyleListPtr;
    }
    namespace vml { class Drawing; }
}

namespace rtl { template <class reference_type> class Reference; }

namespace sax_fastparser {
    class FastSerializerHelper;

    typedef std::shared_ptr< FastSerializerHelper > FSHelperPtr;
}

namespace oox::drawingml
{
class Shape;
}

namespace oox::core {

class FragmentHandler;
class FastParser;

struct XmlFilterBaseImpl;

using ShapePairs
    = std::unordered_map<std::shared_ptr<drawingml::Shape>, css::uno::Reference<css::drawing::XShape>>;
using NamedShapePairs = std::unordered_map<OUString, ShapePairs>;

class OOX_DLLPUBLIC XmlFilterBase : public FilterBase
{
public:
    /// @throws css::uno::RuntimeException
    explicit            XmlFilterBase(
                            const css::uno::Reference< css::uno::XComponentContext >& rxContext );

    virtual             ~XmlFilterBase() override;

    /** Has to be implemented by each filter, returns the current theme. */
    virtual const ::oox::drawingml::Theme* getCurrentTheme() const = 0;

    /** May be implemented by filters which handle Diagrams, default returns empty ptr */
    virtual std::shared_ptr<::oox::drawingml::Theme> getCurrentThemePtr() const;

    /** Has to be implemented by each filter to return the collection of VML shapes. */
    virtual ::oox::vml::Drawing* getVmlDrawing() = 0;

    /** Has to be implemented by each filter, returns a filter-specific chart
        converter object, that should be global per imported document. */
    virtual ::oox::drawingml::chart::ChartConverter* getChartConverter() = 0;
    //virtual ::oox::drawingml::chart::ChartStyleConverter* getChartStyleConverter() = 0;

    /** Helper to switch chart data table - specifically for xlsx imports */
    virtual void useInternalChartDataTable( bool /*bInternal*/ ) { }

    /** Has to be implemented by each filter to return the table style list. */
    virtual ::oox::drawingml::table::TableStyleListPtr getTableStyles() = 0;


    OUString getFragmentPathFromFirstTypeFromOfficeDoc( std::u16string_view rPart );

    /** Imports a fragment using the passed fragment handler, which contains
        the full path to the fragment stream.

        @return  True, if the fragment could be imported.
     */
    bool importFragment( const rtl::Reference<FragmentHandler>& rxHandler );
    bool importFragment( const rtl::Reference<FragmentHandler>& rxHandler, FastParser& rParser );

    /** Imports a fragment into an xml::dom::XDocument.

        @param rFragmentPath path to fragment

        @return a non-empty reference to the XDocument, if the
        fragment could be imported.
     */
    css::uno::Reference< css::xml::dom::XDocument> importFragment( const OUString& rFragmentPath );

    /** Imports a fragment from an xml::dom::XDocument using the
        passed fragment handler

        @param rxHandler fragment handler; path to fragment is
        ignored, input source is the rxSerializer

        @param rxSerializer usually retrieved from a
        xml::dom::XDocument, will get serialized into rxHandler

        @return true, if the fragment could be imported.
     */
    bool importFragment( const ::rtl::Reference< FragmentHandler >& rxHandler,
                         const css::uno::Reference< css::xml::sax::XFastSAXSerializable >& rxSerializer );

    /** Imports the relations fragment associated with the specified fragment.

        @return  The relations collection of the specified fragment.
     */
    RelationsRef        importRelations( const OUString& rFragmentPath );

    /** Adds new relation.

        @param rType
            Relation type.

        @param rTarget
            Relation target.

        @return  Added relation Id.
     */
    OUString     addRelation( const OUString& rType, std::u16string_view rTarget );

    /** Adds new relation to part's relations.

        @param rPartName
            Part name the relations are related to. The relations will be stored in <rPartName::path>/_rels/<rPartName::name>.rels.

        @param rType
            Relation type.

        @param rTarget
            Relation target.

        @return  Added relation Id.
     */
    OUString     addRelation( const css::uno::Reference< css::io::XOutputStream >& rOutputStream, const OUString& rType, std::u16string_view rTarget, bool bExternal = false );

    /** Opens and returns the specified output stream from the base storage with specified media type.

        @param rStreamName
            The name of the embedded storage stream. The name may contain
            slashes to open streams from embedded substorages. If base stream
            access has been enabled in the storage, the base stream can be
            accessed by passing an empty string as stream name.

        @param rMediaType
            The media type string, used in [Content_Types].xml stream in base
            storage.

        @return The opened output stream.
     */
    css::uno::Reference< css::io::XOutputStream >
                        openFragmentStream(
                            const OUString& rStreamName,
                            const OUString& rMediaType );

    /** Opens specified output stream from the base storage with specified
        media type and returns new fast serializer for that stream.

        @param rStreamName
            The name of the embedded storage stream. The name may contain
            slashes to open streams from embedded substorages. If base stream
            access has been enabled in the storage, the base stream can be
            accessed by passing an empty string as stream name.

        @param rMediaType
            The media type string, used in [Content_Types].xml stream in base
            storage.

        @param bNoHeader
            If true, do not include a header line in the output. If false,
            potentially include a header line based on the media type string.

        @return newly created serializer helper.
     */
    ::sax_fastparser::FSHelperPtr
                        openFragmentStreamWithSerializer(
                            const OUString& rStreamName,
                            const OUString& rMediaType,
                            bool bNoHeader = false);

    /** Returns new unique ID for exported document.

        @return newly created ID.
     */
    sal_Int32 GetUniqueId() { return mnMaxDocId++; }

    sal_Int32 GetMaxDocId() { return mnMaxDocId; }

    void SetMaxDocId(sal_Int32 maxDocId) { mnMaxDocId = maxDocId; }

    /** Write the document properties into the current OPC package.

        @param xProperties  The document properties to export.
     */
    void exportDocumentProperties( const css::uno::Reference< css::document::XDocumentProperties >& xProperties, bool bSecurityOptOpenReadOnly );

    /** Write the customXml entries we are preserving (xlsx and pptx only). */
    void exportCustomFragments(const sax_fastparser::FSHelperPtr& pFS);

    /** Read the data file of a chart from the given package path into the OOXEmbeddings GrabBag. */
    void importChartEmbedding(const OUString& rFragmentPath);

    /** Mark that a chart links to the data file under the given package path. Returns the package
        path the file is written under, which can differ from rPath when rPath is taken already.
        Returns an empty string when the chart gets no link. rMediaType receives the media type
        of the file. */
    OUString linkChartEmbedding(const OUString& rPath, OUString& rMediaType);

    /** Reserve the given package path for a part of this export. Returns false, and reserves
        nothing if the path is reserved already. Paths that differ only in case are the same path. */
    bool reservePartPath(const OUString& rPath);

    /** Write the linked embedded data files the charts into the package. */
    void exportChartEmbeddings();

    /** Read the document properties and also the customXml entries (xlsx and pptx only). */
    void importDocumentProperties();

    static void putPropertiesToDocumentGrabBag(const css::uno::Reference<css::lang::XComponent>& xDstDoc,
                                               const comphelper::SequenceAsHashMap& rProperties);

    static FastParser* createParser();

    bool isMSO2007Document() const;
    bool isMSODocument() const;

    /// Signal that an MSO 2007-created SmartArt was found, need to warn the
    /// user about it.
    void setMissingExtDrawing();

    void setDiagramFontHeights(const std::shared_ptr<NamedShapePairs>& pDiagramFontHeights);
    std::shared_ptr<NamedShapePairs> getDiagramFontHeights();

    void checkDocumentProperties(
            const css::uno::Reference<css::document::XDocumentProperties>& xDocProps);

    OUString getNamespaceURL(sal_Int32 nNSID) const;

    sal_Int32 getNewDrawingUniqueId() { return ++mnDrawingMLCount; }
    sal_Int32 getNewVMLUniqueId() { return ++mnVmlCount; }
    sal_Int32 getNewChartUniqueId() { return ++mnChartCount; }
    sal_Int32 getNewOLEUniqueId() { return ++mnOLECount; }

protected:
    virtual css::uno::Reference< css::io::XInputStream >
        implGetInputStream( comphelper::SequenceAsHashMap& rMediaDesc ) const override;

    virtual css::uno::Reference< css::io::XStream >
        implGetOutputStream( comphelper::SequenceAsHashMap& rMediaDesc ) const override;

    virtual bool implFinalizeExport(comphelper::SequenceAsHashMap& rMediaDescriptor) override;

private:
    virtual StorageRef  implCreateStorage(
                            const css::uno::Reference< css::io::XInputStream >& rxInStream ) const override;
    virtual StorageRef  implCreateStorage(
                            const css::uno::Reference< css::io::XStream >& rxOutStream ) const override;

    void importCustomFragments(css::uno::Reference<css::embed::XStorage> const & xDocumentStorage);

private:
    ::std::unique_ptr< XmlFilterBaseImpl > mxImpl;
    sal_Int32 mnRelId;
    sal_Int32 mnMaxDocId;
    bool mbMSO2007;
    bool mbMSO;

    sal_Int32 mnDrawingMLCount = 0;
    sal_Int32 mnVmlCount = 0;
    sal_Int32 mnChartCount = 0;
    sal_Int32 mnOLECount = 0;

protected:
    bool mbMissingExtDrawing;
};

} // namespace oox::core

#endif

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
