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

#ifndef INCLUDED_OOX_EXPORT_DRAWINGML_HXX
#define INCLUDED_OOX_EXPORT_DRAWINGML_HXX

#include <array>
#include <map>
#include <optional>
#include <stack>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <com/sun/star/beans/PropertyState.hpp>
#include <docmodel/theme/ThemeStyleRef.hxx>
#include <cpo/uno/Any.hxx>
#include <cpo/uno/Reference.hxx>
#include <cpo/uno/Sequence.hxx>
#include <com/sun/star/style/ParagraphAdjust.hpp>
#include <com/sun/star/drawing/Hatch.hpp>
#include <com/sun/star/i18n/ScriptType.hpp>
#include <oox/dllapi.h>
#include <oox/drawingml/drawingmltypes.hxx>
#include <oox/export/utils.hxx>
#include <rtl/string.hxx>
#include <rtl/ustring.hxx>
#include <sal/types.h>
#include <sax/fshelper.hxx>
#include <svx/msdffdef.hxx>
#include <vcl/checksum.hxx>
#include <vcl/graph.hxx>
#include <tools/gen.hxx>
#include <tools/color.hxx>
#include <vcl/mapmod.hxx>
#include <svx/EnhancedCustomShape2d.hxx>
#include <basegfx/utils/bgradient.hxx>

class Graphic;
class SdrObjCustomShape;
enum class SvxDateFormat;
enum class SvxTimeFormat;

namespace com::sun::star {
namespace awt {
    struct FontDescriptor;
    struct Gradient2;
}
namespace beans {
    struct PropertyValue;
    class XPropertySet;
    class XPropertyState;
}
namespace drawing {
    class XShape;
    struct EnhancedCustomShapeParameterPair;
    struct EnhancedCustomShapeParameter;
}
namespace graphic {
    class XGraphic;
}
namespace style {
    struct LineSpacing;
}
namespace text {
    class XTextContent;
    class XTextRange;
    class XTextFrame;
}
namespace io {
    class XOutputStream;
}
namespace frame {
    class XModel;
}
}
namespace cpo::uno { class XInterface; }

struct EscherConnectorListEntry;
class OutlinerParaObject;
namespace tools { class Rectangle; }

namespace tools {
    class PolyPolygon;
}

namespace oox {
namespace core {
    class XmlFilterBase;
}

namespace drawingml {

class OOX_DLLPUBLIC URLTransformer
{
public:
    virtual ~URLTransformer();

    virtual OUString getTransformedString(const OUString& rURL) const;

    virtual bool isExternalURL(const OUString& rURL) const;

    virtual sal_Int32 getExternalLinkIndex(const OUString& rUrl) const;
};

// Our rotation is counter-clockwise and is in 100ths of a degree.
// drawingML rotation is clockwise and is in 60000ths of a degree.
inline sal_Int32 ExportRotateClockwisify(Degree100 input)
{
    return ((21600000 - to<Degree60000>(input).get()) % 21600000);
}

/// Interface to be implemented by the parent exporter that knows how to handle shape text.
class OOX_DLLPUBLIC DMLTextExport
{
public:
    virtual void WriteOutliner(const OutlinerParaObject& rParaObj) = 0;
    /// Write the contents of the textbox that is associated to this shape.
    virtual void WriteTextBox(cpo::uno::Reference<css::drawing::XShape> xShape) = 0;
    ///  Get textbox which belongs to the shape.
    virtual cpo::uno::Reference<css::text::XTextFrame> GetUnoTextFrame(
        cpo::uno::Reference<css::drawing::XShape> xShape) = 0;
protected:
    DMLTextExport() {}
    virtual ~DMLTextExport() {}
};

constexpr std::u16string_view getComponentDir(DocumentType eDocumentType)
{
    switch (eDocumentType)
    {
        case DOCUMENT_DOCX: return u"word";
        case DOCUMENT_PPTX: return u"ppt";
        case DOCUMENT_XLSX: return u"xl";
    }

    return u"";
}

constexpr std::u16string_view getRelationCompPrefix(DocumentType eDocumentType)
{
    switch (eDocumentType)
    {
        case DOCUMENT_DOCX: return u"";
        case DOCUMENT_PPTX:
        case DOCUMENT_XLSX: return u"../";
    }

    return u"";
}

class OOX_DLLPUBLIC GraphicExportCache
{
private:
    std::stack<sal_Int32> mnImageCounter;
    std::stack<std::unordered_map<BitmapChecksum, OUString>> maExportGraphics;
    std::stack<sal_Int32> mnWdpImageCounter;
    std::stack<std::map<OUString, OUString>> maWdpCache;

    GraphicExportCache() = default;
public:
    static GraphicExportCache& get();

    void push()
    {
        mnImageCounter.push(1);
        maExportGraphics.emplace();
        mnWdpImageCounter.push(1);
        maWdpCache.emplace();
    }

    void pop()
    {
        mnImageCounter.pop();
        maExportGraphics.pop();
        mnWdpImageCounter.pop();
        maWdpCache.pop();
    }

    bool hasExportGraphics()
    {
        return !maExportGraphics.empty();
    }

    void addExportGraphics(BitmapChecksum aChecksum, OUString const& sPath)
    {
        maExportGraphics.top()[aChecksum] = sPath;
    }

    OUString findExportGraphics(BitmapChecksum aChecksum)
    {
        OUString sPath;
        if (!hasExportGraphics())
            return sPath;

        auto aIterator = maExportGraphics.top().find(aChecksum);
        if (aIterator != maExportGraphics.top().end())
            sPath = aIterator->second;
        return sPath;
    }

    sal_Int32 nextImageCount()
    {
        sal_Int32 nCount = mnImageCounter.top();
        mnImageCounter.top()++;
        return nCount;
    }

    bool hasWdpCache()
    {
        return !maWdpCache.empty();
    }

    OUString findWdpID(OUString const& rFileId)
    {
        OUString aPath;
        if (!hasWdpCache())
            return aPath;
        auto aCachedItem = maWdpCache.top().find(rFileId);
        if (aCachedItem != maWdpCache.top().end())
            aPath = aCachedItem->second;
        return aPath;
    }

    void addToWdpCache(OUString const& rFileId, OUString const& rId)
    {
        if (hasWdpCache())
            maWdpCache.top()[rFileId] = rId;
    }

    sal_Int32 nextWdpImageCount()
    {
        sal_Int32 nCount = mnWdpImageCounter.top();
        mnWdpImageCounter.top()++;
        return nCount;
    }
};

class OOX_DLLPUBLIC GraphicExport
{
private:
    sax_fastparser::FSHelperPtr mpFS;
    oox::core::XmlFilterBase* mpFilterBase;
    DocumentType meDocumentType;

    OUString writeNewEntryToStorage(const Graphic& rGraphic, bool bRelPathToMedia);
    OUString writeNewSvgEntryToStorage(const Graphic& rGraphic, bool bRelPathToMedia);

public:
    enum class TypeHint
    {
        Detect,
        SVG
    };

    GraphicExport(sax_fastparser::FSHelperPtr pFS, ::oox::core::XmlFilterBase* pFilterBase, DocumentType eDocumentType)
        : mpFS(std::move(pFS))
        , mpFilterBase(pFilterBase)
        , meDocumentType(eDocumentType)
    {}

    // bReturnPath:
    //   false: it calls addRelation and returns the new RelationID.
    //   true: it writes no relation and returns the relativePath of the Image
    // version using true can be used to export existing DiagramImageRels
    OUString writeToStorage(Graphic const& rGraphic, bool bRelPathToMedia = false, TypeHint eHint = TypeHint::Detect, bool bReturnPath = false);

    void writeBlip(Graphic const& rGraphic, std::vector<model::BlipEffect> const& rEffects);
    void writeSvgExtension(OUString const& rSvgRelId);
};

struct WriteRunInput
{
    bool bIsField = false;
    bool bCheckDirect = false;
    bool bOverridingCharHeight = false;
    sal_Int32 nCharHeight = -1;
    sal_Int16 nScriptType = css::i18n::ScriptType::LATIN;
    bool bUseTextSchemeColors = false;
    /// Set while the default of a list style level is written. The default is taken from the
    /// first run of a paragraph, and a few of that run's properties belong to the run alone.
    bool bIsLevelDefault = false;
    /// Set for the run that holds a line break. Such a run carries the look of the text around
    /// it and shows none of that text itself.
    bool bIsLineBreak = false;
    cpo::uno::Reference<css::beans::XPropertySet> xShapePropSet;
};

class DrawingML
{

private:
    /// To specify where write eg. the images to (like 'ppt', or 'word' - according to the OPC).
    DocumentType meDocumentType;
    /// Parent exporter, used for text callback.
    DMLTextExport* mpTextExport;

    // The distances the format leaves text from the edges of a shape that names none.
    static constexpr const sal_Int32 mconstDefaultLeftRightInset = 254;
    static constexpr const sal_Int32 mconstDefaultTopBottomInset = 127;
    // The distances a shape is read with where a file names none of its own, which is what a
    // reader arrives at when the attribute is left out.
    static constexpr const sal_Int32 mconstReadLeftRightInset = 250;
    static constexpr const sal_Int32 mconstReadTopBottomInset = 125;

protected:
    cpo::uno::Any                             mAny;
    ::sax_fastparser::FSHelperPtr             mpFS;
    ::oox::core::XmlFilterBase*               mpFB;
    /// If set, this is the parent of the currently handled shape.
    cpo::uno::Reference<css::drawing::XShape> m_xParent;
    bool                                      mbIsBackgroundDark;

    /// True when exporting presentation placeholder shape.
    bool mbPlaceholder;

    /// True while a layout is written: the one part whose areas both take a value from the page
    /// behind them and hand one to the pages in front of them.
    bool mbWritingALayoutPart = false;

    /// The alignment of the paragraphs of a Fontwork shape, which the engine takes from the shape,
    /// not from the paragraphs; set while the text of such a shape is written.
    std::optional<css::style::ParagraphAdjust> moFontworkParaAdjust;
    /// True while the text of a Fontwork is written whose run colours follow the shape, so that
    /// a run with a colour of its own is written with it.
    bool mbFontworkRunColorsFollowShape = false;

    /// True when DiagramReplacementVisualization is exported
    bool mbDiagaramExport;
    bool mbDiagaramReplacementExport;
    bool mbDiagramModelTextExport;
    /// The transformation last written in a Diagram's drawing, offset, size and turn in EMU and
    /// 60000ths of a degree
    sal_Int32 mnDiagramShapeX = 0;
    sal_Int32 mnDiagramShapeY = 0;
    sal_Int32 mnDiagramShapeCx = 0;
    sal_Int32 mnDiagramShapeCy = 0;
    sal_Int32 mnDiagramShapeRotation = 0;
    /// True from the writing of that transformation until the frame of the shape's text is
    /// written from it
    bool mbDiagramShapeTransformationWritten = false;
    sal_Int32 mnDiagramModelTextParagraph;
    sal_Int32 mnDiagramModelTextParagraphCount;
    /// True where the Point whose text is written had its text set by hand (custT)
    bool mbDiagramModelCustomText = false;

    bool mbEmbedFonts = false;

    bool GetProperty( const cpo::uno::Reference< css::beans::XPropertySet >& rXPropSet, const OUString& aName );
    bool GetPropertyAndState( const cpo::uno::Reference< css::beans::XPropertySet >& rXPropSet,
                  const cpo::uno::Reference< css::beans::XPropertyState >& rXPropState,
                  const OUString& aName, css::beans::PropertyState& eState );
    bool GetDirectProperty(const cpo::uno::Reference<css::beans::XPropertySet>& rXPropSet,
                           const cpo::uno::Reference<css::beans::XPropertyState>& rXPropState,
                           const OUString& aName);
    /** Returns the pitch and the family a text holds, as the one number the format states them
        in, taking the two named properties. It is zero where the text holds neither. */
    sal_Int32 GetFontPitchFamily(const cpo::uno::Reference<css::beans::XPropertySet>& rXPropSet,
                                 const OUString& rPitchName, const OUString& rFamilyName);
    /** Writes one font of a text as the named element, giving it the typeface along with the
        pitch and the family taken from the two named properties. */
    void WriteFontElement(sal_Int32 nElement, const OUString& rTypeface,
                          const cpo::uno::Reference<css::beans::XPropertySet>& rXPropSet,
                          const OUString& rPitchName, const OUString& rFamilyName);
    /** The type the field of a run has in a:fld, such as slidenum, or an empty string for a run
        that is no field. For a URL field it is the text the link shows, and bIsURLField is set.
    */
    OUString GetFieldType( const cpo::uno::Reference< css::text::XTextRange >& rRun, bool& bIsURLField );
    /** Gets OOXML datetime field type from LO Date format

        @param eDate LO Date format
    */
    static OUString GetDatetimeTypeFromDate(SvxDateFormat eDate);
    /** Gets OOXML datetime field type from LO Time format

        @param eTime LO Time format
    */
    static OUString GetDatetimeTypeFromTime(SvxTimeFormat eTime);
    /** Gets OOXML datetime field type from combination of LO Time and Date formats

        @param eDate LO Date format
        @param eTime LO Time format
    */
    OOX_DLLPUBLIC static OUString GetDatetimeTypeFromDateTime(SvxDateFormat eDate, SvxTimeFormat eTime);

    /// Output the media (including copying a video from vnd.sun.star.Package: to the output if necessary).
    void WriteMediaNonVisualProperties(const cpo::uno::Reference<css::drawing::XShape>& xShape);

    void WriteStyleReference( sal_Int32 nTokenId, model::ThemeStyleRef const& rStyleRef );
    void WriteFontReference( model::ThemeFontRef const& rFontRef );

    OUString GetComponentDir() const;
    OUString GetRelationCompPrefix() const;

    static bool EqualGradients( const css::awt::Gradient2& rGradient1, const css::awt::Gradient2& rGradient2 );
    bool IsFontworkShape(const cpo::uno::Reference< css::beans::XPropertySet >& rXShapePropSet);

    /** Writes a color of an effect. A color that needs the style of the theme to resolve, like
        phClr, is written as its final color. */
    void WriteEffectColor(model::ComplexColor const& rColor);
    void WriteShadowEffect(const cpo::uno::Reference<css::beans::XPropertySet>& rXPropSet);
    /// The shadow a shape is drawn with, which is none of the shape's own where it has no shadow.
    model::OuterShadowEffect
    GetShadowEffect(const cpo::uno::Reference<css::beans::XPropertySet>& rXPropSet);
    bool WriteTextGlowEffect(const cpo::uno::Reference<css::beans::XPropertySet>& rXPropSet);
    /** Writes an outer shadow for shadowed text, and nothing for text that is not shadowed. */
    bool WriteTextShadowEffect(const cpo::uno::Reference<css::beans::XPropertySet>& rXPropSet);
    // pTokenX / pTokenY: a guide or adjustment name to write instead of the resolved number
    void WriteCustomGeometryPoint(const css::drawing::EnhancedCustomShapeParameterPair& rParamPair,
                                  const EnhancedCustomShape2d& rCustomShape2d,
                                  const bool bReplaceGeoWidth, const bool bReplaceGeoHeight,
                                  const OString* pTokenX = nullptr,
                                  const OString* pTokenY = nullptr);
    // pCoordTokens: two entries (x, y) per pair of rPairs; an empty entry means the resolved
    // number is written
    bool WriteCustomGeometrySegment(
        const sal_Int16 eCommand, const sal_Int32 nCount,
        const cpo::uno::Sequence<css::drawing::EnhancedCustomShapeParameterPair>& rPairs,
        sal_Int32& rnPairIndex, double& rfCurrentX, double& rfCurrentY, bool& rbCurrentValid,
        const EnhancedCustomShape2d& rCustomShape2d, const bool bReplaceGeoWidth,
        const bool bReplaceGeoHeight, const std::vector<OString>* pCoordTokens = nullptr,
        const std::map<sal_Int32, std::array<OString, 4>>* pQuadrantArcs = nullptr);

public:
    OOX_DLLPUBLIC DrawingML(::sax_fastparser::FSHelperPtr pFS, ::oox::core::XmlFilterBase* pFB, DocumentType eDocumentType = DOCUMENT_PPTX, DMLTextExport* pTextExport = nullptr);

    /** Writes one effect as an element of its own. An effect list holds the effects of a shape
        or of a style, in the order the schema gives them. */
    void WriteBlurEffect(model::BlurEffect const& rBlur);
    void WriteGlowEffect(model::GlowEffect const& rGlow);
    void WriteInnerShadowEffect(model::InnerShadowEffect const& rInnerShadow);
    void WriteOuterShadowEffect(model::OuterShadowEffect const& rShadow);
    void WriteReflectionEffect(model::ReflectionEffect const& rReflection);
    void WriteSoftEdgeEffect(model::SoftEdgeEffect const& rSoftEdge);

    void SetFS(const ::sax_fastparser::FSHelperPtr& pFS) { mpFS = pFS; }
    const ::sax_fastparser::FSHelperPtr& GetFS() const { return mpFS; }
    ::oox::core::XmlFilterBase* GetFB() { return mpFB; }
    DocumentType GetDocumentType() const { return meDocumentType; }
    /// The application-specific text exporter callback, if there is one.
    DMLTextExport* GetTextExport() { return mpTextExport; }

    /// get/set mbDiagaramReplacementExport
    void setDiagaramReplacementExport(bool bNew) { mbDiagaramReplacementExport = bNew; }
    bool isDiagaramReplacementExport() const { return mbDiagaramReplacementExport;}

    void SetParent(const cpo::uno::Reference<css::drawing::XShape>& xShape) { m_xParent = xShape; }
    /// get/set mbDiagaramExport
    void setDiagaramExport(bool bNew) { mbDiagaramExport = bNew; }
    bool isDiagaramExport() const { return mbDiagaramExport;}

    // True while the text of the data model of a Diagram is written
    // nParagraph gives the first of the nCount paragraphs of the shape that represent the Point
    // being written, and -1 that the shape represents the Point with all its paragraphs.
    // bCustomText says the Point had its text set by hand (custT).
    void setDiagramModelTextExport(bool bNew, sal_Int32 nParagraph = -1, sal_Int32 nCount = 1,
                                   bool bCustomText = false)
    {
        mbDiagramModelTextExport = bNew;
        mnDiagramModelTextParagraph = nParagraph;
        mnDiagramModelTextParagraphCount = nCount;
        mbDiagramModelCustomText = bCustomText;
    }
    bool isDiagramModelTextExport() const { return mbDiagramModelTextExport; }

    void SetBackgroundDark(bool bIsDark) { mbIsBackgroundDark = bIsDark; }
    void SetWritingALayoutPart(bool bLayoutPart) { mbWritingALayoutPart = bLayoutPart; }

    /// If bRelPathToMedia is true add "../" to image folder path while adding the image relationship
    OOX_DLLPUBLIC OUString writeGraphicToStorage(const Graphic &rGraphic , bool bRelPathToMedia = false, GraphicExport::TypeHint eHint = GraphicExport::TypeHint::Detect);

    /// specialized version of writeGraphicToStorage for writing existing DiagramImageRels, look for
    // DomMapFlag::OOXDrawingImageRels and DomMapFlag::OOXDataImageRels. It writes data for *existing*
    // relations that were imported and not touched. It returns the path of the image, *not* a new
    // relation ID. That way already existing images can be re-used and shared.
    OOX_DLLPUBLIC OUString writeImageRelToStorage(const Graphic &rGraphic);

    void WriteColor( ::Color nColor, sal_Int32 nAlpha = MAX_PERCENT );
    void WriteColor( const OUString& sColorSchemeName, const cpo::uno::Sequence< css::beans::PropertyValue >& aTransformations, sal_Int32 nAlpha = MAX_PERCENT );
    void WriteColor( const ::Color nColor, const cpo::uno::Sequence< css::beans::PropertyValue >& aTransformations, sal_Int32 nAlpha = MAX_PERCENT );
    void WriteColorTransformations( const cpo::uno::Sequence< css::beans::PropertyValue >& aTransformations, sal_Int32 nAlpha = MAX_PERCENT );
    void WriteGradientStop(double fOffset, const basegfx::BColor& rColor, const basegfx::BColor& rAlpha);
    void WriteLineArrow( const cpo::uno::Reference< css::beans::XPropertySet >& rXPropSet, bool bLineStart );
    void WriteConnectorConnections( sal_Int32 nStartGlueId, sal_Int32 nEndGlueId, sal_Int32 nStartID, sal_Int32 nEndID );

    bool WriteCharColor(const cpo::uno::Reference<css::beans::XPropertySet>& xPropertySet);
    bool WriteSchemeColor(OUString const& rPropertyName, const cpo::uno::Reference<css::beans::XPropertySet>& xPropertySet, bool bUseTextSchemeColors = false);

    void WriteSolidFill( ::Color nColor, sal_Int32 nAlpha = MAX_PERCENT );
    void WriteSolidFill( const OUString& sSchemeName, const cpo::uno::Sequence< css::beans::PropertyValue >& aTransformations, sal_Int32 nAlpha = MAX_PERCENT );
    void WriteSolidFill( const ::Color nColor, const cpo::uno::Sequence< css::beans::PropertyValue >& aTransformations, sal_Int32 nAlpha = MAX_PERCENT );
    void WriteSolidFill( const cpo::uno::Reference< css::beans::XPropertySet >& rXPropSet );
    OOX_DLLPUBLIC void WriteGradientFill( const cpo::uno::Reference< css::beans::XPropertySet >& rXPropSet );

    /* New API for WriteGradientFill:
       If a BGradient is given, it will be used. Else, the 'Fix' entry will be used for
       Color or Transparency. That way, less Pseudo(Color|Transparency)Gradients have to be
       created at caller side.
       NOTE: Giving no Gradient at all (both nullptr) is an error.
    */
    void WriteGradientFill(
        const basegfx::BGradient* pColorGradient, sal_Int32 nFixColor,
        const basegfx::BGradient* pTransparenceGradient, double fFixTransparence = 0.0);

    void WriteGrabBagGradientFill( const cpo::uno::Sequence< css::beans::PropertyValue >& aGradientStops, const basegfx::BGradient& rGradient);

    void WriteBlipOrNormalFill(const cpo::uno::Reference<css::beans::XPropertySet>& rXPropSet,
                               const OUString& rURLPropName, const css::awt::Size& rSize = {});
    OOX_DLLPUBLIC void WriteBlipFill(const cpo::uno::Reference<css::beans::XPropertySet>& rXPropSet,
                       const OUString& sURLPropName, const css::awt::Size& rSize = {});
    void WriteBlipFill(const cpo::uno::Reference<css::beans::XPropertySet>& rXPropSet,
                       const css::awt::Size& rSize, const OUString& sURLPropName,
                       sal_Int32 nXmlNamespace);

    void WriteXGraphicBlipFill(cpo::uno::Reference<css::beans::XPropertySet> const & rXPropSet,
                               cpo::uno::Reference<css::graphic::XGraphic> const & rxGraphic,
                               sal_Int32 nXmlNamespace, bool bWriteMode,
                               bool bRelPathToMedia = false, css::awt::Size const& rSize = {});

    void WritePattFill( const cpo::uno::Reference< css::beans::XPropertySet >& rXPropSet );
    void WritePattFill(const cpo::uno::Reference<css::beans::XPropertySet>& rXPropSet,
            const css::drawing::Hatch& rHatch);

    void WriteGraphicCropProperties(cpo::uno::Reference<css::beans::XPropertySet> const & rxPropertySet,
                                    Size const & rOriginalSize, MapMode const & rMapMode);

    void WriteSrcRectXGraphic(cpo::uno::Reference<css::beans::XPropertySet> const & rxPropertySet,
                              cpo::uno::Reference<css::graphic::XGraphic> const & rxGraphic);

    OOX_DLLPUBLIC void WriteOutline( const cpo::uno::Reference< css::beans::XPropertySet >& rXPropSet,
                              cpo::uno::Reference< css::frame::XModel> const & xModel = nullptr );

    void WriteXGraphicStretch(cpo::uno::Reference<css::beans::XPropertySet> const & rXPropSet,
                              cpo::uno::Reference<css::graphic::XGraphic> const & rxGraphic);

    void WriteXGraphicTile(cpo::uno::Reference<css::beans::XPropertySet> const& rXPropSet,
                           cpo::uno::Reference<css::graphic::XGraphic> const& rxGraphic,
                           css::awt::Size const& rSize);

    void WriteXGraphicCustomPosition(cpo::uno::Reference<css::beans::XPropertySet> const& rXPropSet,
                                     cpo::uno::Reference<css::graphic::XGraphic> const& rxGraphic,
                                     css::awt::Size const& rSize);

    void WriteLinespacing(const css::style::LineSpacing& rLineSpacing, float fFirstCharHeight);

    void WriteXGraphicBlip(cpo::uno::Reference<css::beans::XPropertySet> const & rXPropSet,
                               cpo::uno::Reference<css::graphic::XGraphic> const & rxGraphic,
                               bool bRelPathToMedia);

    void WriteImageBrightnessContrastTransparence(cpo::uno::Reference<css::beans::XPropertySet> const & rXPropSet);

    void WriteXGraphicBlipMode(cpo::uno::Reference<css::beans::XPropertySet> const& rXPropSet,
                               cpo::uno::Reference<css::graphic::XGraphic> const& rxGraphic,
                               css::awt::Size const& rSize);

    OOX_DLLPUBLIC void WriteShapeTransformation(const cpo::uno::Reference< css::drawing::XShape >& rXShape,
                  sal_Int32 nXmlNamespace, bool bFlipH = false, bool bFlipV = false, bool bSuppressRotation = false, bool bSuppressFlipping = false, bool bFlippedBeforeRotation = false);
    void WriteTransformation(const cpo::uno::Reference< css::drawing::XShape >& xShape, const tools::Rectangle& rRectangle,
                  sal_Int32 nXmlNamespace, bool bFlipH = false, bool bFlipV = false, sal_Int32 nRotation = 0, bool bIsGroupShape = false);

    /** rXListStyle, when set, is a style whose paragraph and character properties are written as
        the first level of the list style of the text body.
    */
    void WriteText( const cpo::uno::Reference< cpo::uno::XInterface >& rXIface, bool bBodyPr, bool bText = true, sal_Int32 nXmlNamespace = 0, bool bWritePropertiesAsLstStyles = false,
                    const cpo::uno::Reference<css::beans::XPropertySet>& rXListStyle = nullptr);

    /** Writes a paragraph with no text, carrying the properties text put in it would get. */
    void WriteTextlessParagraph(const cpo::uno::Reference<cpo::uno::XInterface>& rXIface);
    /// Writes the lines of a text, one paragraph each, into the text body open at the moment
    OOX_DLLPUBLIC void WriteTextLines(std::u16string_view aText);

    void WriteBodyProps(
            const cpo::uno::Reference< cpo::uno::XInterface >& rXIface,
            sal_Int32 nXmlNamespace, bool bIsFontworkShape,
            sal_Int32 nTop, sal_Int32 nBottom, sal_Int32 nLeft, sal_Int32 nRight);

    /// Writes one list level inside the list styles container.
    void WriteLstStyle(const cpo::uno::Reference<css::text::XTextContent>& rParagraph,
                       bool& rbOverridingCharHeight, sal_Int32& rnCharHeight,
                       const cpo::uno::Reference<css::beans::XPropertySet>& rXShapePropSet,
                       sal_Int32 nElement);
    /** Populates the lstStyle with the shape's text run and paragraph properties */
    void WriteLstStyles(const cpo::uno::Reference<css::text::XTextContent>& rParagraph,
                       bool& rbOverridingCharHeight, sal_Int32& rnCharHeight,
                       const cpo::uno::Reference<css::beans::XPropertySet>& rXShapePropSet);
    void WriteParagraph( const cpo::uno::Reference< css::text::XTextContent >& rParagraph,
                         bool& rbOverridingCharHeight, sal_Int32& rnCharHeight, const cpo::uno::Reference< css::beans::XPropertySet >& rXShapePropSet);
    /** Writes paragraph properties

        @returns true if any paragraph properties were written
    */
    bool WriteParagraphProperties(const cpo::uno::Reference< css::text::XTextContent >& rParagraph, float fFirstCharHeight, sal_Int32 nElement);
    /** Writes the bullet of a paragraph. With bAutoColorIsTextColor an automatic bullet colour is
        written as the colour of the text, otherwise as black or white against the background.

        @returns false if the level has no numbering, and nothing was written
    */
    bool WriteParagraphNumbering(const cpo::uno::Reference< css::beans::XPropertySet >& rXPropSet, float fFirstCharHeight,
                                  sal_Int16 nLevel, bool bAutoColorIsTextColor = false );
    /// Writes nElement (spcBef or spcAft) with a spacing of nMargin in 1/100 mm
    void WriteParagraphSpacing(sal_Int32 nElement, sal_Int32 nMargin);
    /** Opens the level nElement (lvl1pPr to lvl9pPr) of a list style and writes the paragraph
        properties of the style rXStyle into it. nLevel is the outline level whose numbering the
        style holds, or -1 for a style without numbering. The element is left open for the
        default run properties.
    */
    OOX_DLLPUBLIC void WriteListStyleLevelProperties(const cpo::uno::Reference<css::beans::XPropertySet>& rXStyle,
                                                     sal_Int32 nElement, sal_Int16 nLevel);
    /// Writes the level nElement of a list style, with the paragraph and default run properties
    /// of the style rXStyle. nLevel is as for WriteListStyleLevelProperties.
    OOX_DLLPUBLIC void WriteListStyleLevel(const cpo::uno::Reference<css::beans::XPropertySet>& rXStyle,
                                           sal_Int32 nElement, sal_Int16 nLevel);
    void WriteParagraphTabStops(const cpo::uno::Reference<css::beans::XPropertySet>& rXPropSet);
    void WriteRun( const cpo::uno::Reference< css::text::XTextRange >& rRun,
                   bool& rbOverridingCharHeight, sal_Int32& rnCharHeight,
                   const cpo::uno::Reference< css::beans::XPropertySet >& rXShapePropSet,
                   bool bParagraphHasNoText);

    OOX_DLLPUBLIC void WriteRunProperties(const cpo::uno::Reference< css::beans::XPropertySet >& rRun, sal_Int32 nElement, WriteRunInput& rRunInput);

    void WritePresetShape( const OString& pShape , std::vector< std::pair<sal_Int32,sal_Int32>> & rAvList );
    OOX_DLLPUBLIC void WritePresetShape( const OString& pShape );
    void WritePresetShape( const OString& pShape, MSO_SPT eShapeType, bool bPredefinedHandlesUsed, const css::beans::PropertyValue& rProp );
    bool WriteCustomGeometry(
        const cpo::uno::Reference<css::drawing::XShape>& rXShape,
        const SdrObjCustomShape& rSdrObjCustomShape);
    void WriteEmptyCustomGeometry();
    /** Writes a graphic object's clip polygon as the shape's own geometry.

        Returns false when the shape has no clip polygon, so that the caller can write the geometry
        it would have written anyway.
     */
    OOX_DLLPUBLIC bool WriteGraphicClipCustomGeometry(
        const cpo::uno::Reference<css::beans::XPropertySet>& rXPropSet,
        const css::awt::Size& rSize);
    void WritePolyPolygon(const cpo::uno::Reference<css::drawing::XShape>& rXShape,
                          const bool bClosed);
    OOX_DLLPUBLIC void WriteFill(const cpo::uno::Reference<css::beans::XPropertySet>& xPropSet,
                   const css::awt::Size& rSize = {});
    /** Whether the shape names any of the theme references a style block is made of.

        A shape that names none of them has no style block, because the four references a block
        must stand on would then all be made up, and a made-up reference to the font of the theme
        is read back as text of a colour the shape never stated. */
    static bool HasShapeStyle( const cpo::uno::Reference< css::beans::XPropertySet >& rXPropSet );
    void WriteShapeStyle( const cpo::uno::Reference< css::beans::XPropertySet >& rXPropSet );
    /** @param bStatesItsStyle true where the caller writes the style the shape takes, so that
        effects the style gives can be left to it. */
    OOX_DLLPUBLIC void WriteShapeEffects( const cpo::uno::Reference< css::beans::XPropertySet >& rXPropSet,
                                          bool bStatesItsStyle = false );
    void WriteShapeEffect( std::u16string_view sName, const cpo::uno::Sequence< css::beans::PropertyValue >& aEffectProps );
    /** Populates scene3d tag
        @param rXPropSet Prop set
        @param bIsText True if the 3D effects are for a text body, false if it is for a shape
     */
    OOX_DLLPUBLIC void Write3DEffects(const cpo::uno::Reference<css::beans::XPropertySet>& rXPropSet, bool bIsText);
    // Writes the extrusion of a custom shape as scene3d and sp3d; returns false, with nothing
    // written, when the shape has no extrusion switched on or when the 3D grab bag of the shape
    // (or of its text, bIsText) holds the 3D a file brought along, which is replayed instead.
    OOX_DLLPUBLIC bool WriteExtrusion3D(const cpo::uno::Reference<css::beans::XPropertySet>& rXPropSet, bool bIsText);
    void WriteArtisticEffect( const cpo::uno::Reference< css::beans::XPropertySet >& rXPropSet );
    OString WriteWdpPicture( const OUString& rFileId, const cpo::uno::Sequence< sal_Int8 >& rPictureData );

    // Diagram helpers
    OOX_DLLPUBLIC void WriteDiagram(const cpo::uno::Reference<css::drawing::XShape>& rXShape,
                                    sal_Int32 nDiagramId, sal_Int32 nShapeId = -1);
    void writeDiagramImageRels(const cpo::uno::Sequence<cpo::uno::Sequence<cpo::uno::Any>>& xRelSeq,
                               const cpo::uno::Reference<css::io::XOutputStream>& xOutStream);
    void writeDiagramHlinkRels(const cpo::uno::Sequence<cpo::uno::Sequence<cpo::uno::Any>>& xRelSeq,
                               const cpo::uno::Reference<css::io::XOutputStream>& xOutStream);

    static void WriteFromTo(const cpo::uno::Reference<css::drawing::XShape>& rXShape, const css::awt::Size& aPageSize,
                            const sax_fastparser::FSHelperPtr& pDrawing);

    static bool IsGroupShape( const cpo::uno::Reference< css::drawing::XShape >& rXShape );
    OOX_DLLPUBLIC sal_Int32 getBulletMarginIndentation (const cpo::uno::Reference< css::beans::XPropertySet >& rXPropSet,sal_Int16 nLevel, std::u16string_view propName);

    // A Helper to decide the script type for given text in order to call WriteRunProperties.
    static sal_Int16 GetScriptType(const OUString& rStr);

    static sal_Unicode SubstituteBullet( sal_Unicode cBulletId, css::awt::FontDescriptor& rFontDesc );

    static ::Color ColorWithIntensity( sal_uInt32 nColor, sal_uInt32 nIntensity );

    static const char* GetAlignment( css::style::ParagraphAdjust nAlignment, bool bPlaceHolder = false );

    sax_fastparser::FSHelperPtr     CreateOutputStream (
                                        const OUString& sFullStream,
                                        std::u16string_view sRelativeStream,
                                        const cpo::uno::Reference< css::io::XOutputStream >& xParentRelation,
                                        const OUString& sContentType,
                                        const OUString& sRelationshipType,
                                        OUString* pRelationshipId,
                                        bool bNoHeader = false); // Don't write a <?xml... header line

    OOX_DLLPUBLIC std::shared_ptr<GraphicExport> createGraphicExport();
};

}
}

#endif

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
