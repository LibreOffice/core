/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include <sal/config.h>
#include <drawinglayer/drawinglayerdllapi.h>
#include <drawinglayer/geometry/viewinformation2d.hxx>
#include <drawinglayer/primitive2d/Primitive2DContainer.hxx>
#include <basegfx/polygon/b2dpolypolygon.hxx>
#include <basegfx/matrix/b2dhommatrix.hxx>
#include <basegfx/range/b2drange.hxx>
#include <basegfx/vector/b2dvector.hxx>
#include <rtl/string.hxx>
#include <rtl/ustring.hxx>
#include <tools/color.hxx>

#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <vcl/BinaryDataContainer.hxx>
#include <vcl/vclenum.hxx>

class Bitmap;
class Graphic;
class GraphicAttr;

namespace basegfx
{
class B2DHomMatrix;
class BColorModifier;
}
namespace tools
{
class JsonWriter;
}
namespace drawinglayer::primitive2d
{
class BasePrimitive2D;
class ControlPrimitive2D;
class TextSimplePortionPrimitive2D;
class Primitive2DContainer;
class SvgGradientHelper;
}

namespace drawinglayer::attribute
{
class FillGradientAttribute;
class FillHatchAttribute;
class FillGraphicAttribute;
class LineAttribute;
class StrokeAttribute;
}

namespace drawinglayer
{
class VectorResourceCache;

/** The font attributes of text portions (family, cut, size, color, resolved face), each kept once
    under an id. An id stays valid for the life of the table, so content written at different times
    can name it.
 */
class DRAWINGLAYER_DLLPUBLIC TextStyleTable
{
public:
    /// The id of the style with these fields. A style that is not in the table yet is added.
    sal_Int32 idOf(const OString& rFields);
    /// The fields of the style with the id.
    const OString& fieldsOf(sal_Int32 nId) const { return maFields[nId]; }

private:
    std::unordered_map<OString, sal_Int32> maIds;
    std::vector<OString> maFields;
};

/// The characters drawn in each font, by font id, and the largest drawn size of each whole image,
/// uncropped, by checksum, in the units the content is written in.
struct ResourceUsage
{
    std::map<sal_uInt64, std::set<sal_UCS4>> maCharactersByFont;
    std::map<sal_Int64, basegfx::B2DVector> maDrawnSizeByGraphic;
};

/** Primitive processor that converts primitives into a JSON resolution independent representation. */
class DRAWINGLAYER_DLLPUBLIC Primitive2dJsonProcessor
{
public:
    explicit Primitive2dJsonProcessor(tools::JsonWriter& rWriter)
        : mrWriter(rWriter)
    {
    }
    virtual ~Primitive2dJsonProcessor();

    /// What a matrix maps, which decides which of its values are positions.
    enum class MatrixKind
    {
        /// The glyphs of a text portion. Only the translation is a position.
        Glyphs,
        /// The unit square onto an image. Its corners are positions.
        Image,
        /// The space of the children of a transformation onto its parent. The scale factor
        /// applies to the translation only.
        Children,
    };

    /// Set a scale factor applied to all coordinates for unit conversion.
    void setScaleFactor(double fScale) { mfScaleFactor = fScale; }
    double getScaleFactor() const { return mfScaleFactor; }

    /// Set ViewInformation2D (needed for field resolution)
    void setViewInformation2D(const drawinglayer::geometry::ViewInformation2D& rViewInfo)
    {
        maViewInformation2D = rViewInfo;
    }

    void
    decomposeAndWrite(const drawinglayer::primitive2d::Primitive2DContainer& rPrimitive2DSequence);

    static OString
    dumpAsJson(const drawinglayer::primitive2d::Primitive2DContainer& rPrimitive2DSequence);

    /// Write a Graphic as base64 data URL to a JsonWriter. A graphic that cannot be encoded gets
    /// an error attribute naming the reason instead of data.
    static void writeGraphicBase64(tools::JsonWriter& rWriter, const Graphic& rGraphic);

    /// Call rUse with the MIME type of rGraphic and its bytes in that type: the file the graphic
    /// was read from when it is a JPEG, PNG, SVG, GIF or WebP image, otherwise the graphic
    /// converted to PNG. Returns false, and rUse is not called, when that conversion fails.
    static bool withGraphicBytes(const Graphic& rGraphic,
                                 const std::function<void(std::string_view rMimeType,
                                                          const void* pData, std::size_t nSize)>&
                                     rUse);

    /// Set an external bitmap cache. Graphics encountered during
    /// processing are stored here keyed by their checksum.
    void setBitmapCache(std::unordered_map<sal_Int64, Graphic>& rCache);

    /// What a font key resolved to: the id of the face, and whether it falls
    /// short of the weight or slant asked for.
    struct ResolvedFace
    {
        sal_uInt64 mnFontId = 0;
        bool mbSyntheticBold = false;
        bool mbSyntheticItalic = false;
    };

    /// External caches: the font files text portions use, keyed by a
    /// content hash of the bytes, and what each font key resolved to, so a
    /// face is read, hashed and measured once.
    void setFontCache(std::unordered_map<sal_uInt64, BinaryDataContainer>& rCache,
                      std::unordered_map<OUString, ResolvedFace>& rFaceByKey);

    /// The cache the graphics and fonts of the written content go to, nullptr where none is
    /// set.
    void setResourceCache(VectorResourceCache& rCache) { mpResourceCache = &rCache; }
    VectorResourceCache* getResourceCache() const { return mpResourceCache; }

    /// The pixels for each written unit of the pictures of 3D scenes written along with the
    /// content, as a self-contained preview needs them; 0 where the content carries small first
    /// pictures of them.
    void setScenePixelsPerUnit(double fPixelsPerUnit) { mfScenePixelsPerUnit = fPixelsPerUnit; }
    double getScenePixelsPerUnit() const { return mfScenePixelsPerUnit; }

    /// The quality of the pictures of 3D scenes written along with the content, between 0 and 1:
    /// 1 is the full quality, less lets a picture be drawn faster and look less good.
    void setSceneQuality(double fQuality) { mfSceneQuality = fQuality; }
    double getSceneQuality() const { return mfSceneQuality; }

    /// Whether the pictures of 3D scenes are written along with the content; false where every
    /// client draws the scenes itself and asks for a picture only where it cannot.
    void setWritesScenePictures(bool bWrites) { mbWritesScenePictures = bWrites; }
    bool writesScenePictures() const { return mbWritesScenePictures; }

    /// Whether a 3D scene the resource cache has a key for already is written with its key and
    /// area alone, without a picture.
    void setWritesKnownScenesByKey(bool bByKey) { mbWritesKnownScenesByKey = bByKey; }
    bool writesKnownScenesByKey() const { return mbWritesKnownScenesByKey; }

    /// The children of the primitive the external writer is writing, written in place of its
    /// decomposition. They go to the next primitive written whole, so they are given last.
    void setChildren(drawinglayer::primitive2d::Primitive2DContainer&& rChildren)
    {
        moChildren = std::move(rChildren);
    }

    /// Writes the type and fields of a primitive defined outside drawinglayer, or of one written
    /// with more than its own fields, or returns false for a primitive it does not know. Its
    /// decomposition is written as children either way. It writes with the processor given, so
    /// fills come out in the form the processor writes them in.
    using ExternalPrimitiveWriter
        = std::function<bool(const drawinglayer::primitive2d::BasePrimitive2D&,
                             Primitive2dJsonProcessor&, tools::JsonWriter&, double fScaleFactor)>;

    void setExternalPrimitiveWriter(ExternalPrimitiveWriter aWriter)
    {
        maExternalPrimitiveWriter = std::move(aWriter);
    }

    /// Name the fill right under the text of the primitive being written by the external writer,
    /// which its text portions are written with, as inside a text block.
    void setChildTextSurface(const std::optional<Color>& roSurface, double fTransparency = 0.0)
    {
        moChildTextSurface = roSurface;
        mfChildTextSurfaceTransparency = fTransparency;
        mbChildTextSurfaceSet = true;
    }

    /// Write text portions compact. A portion names its font attributes in the table by id as
    /// "style". Text that is not rotated, sheared or stretched is placed by "x" and "y" in whole
    /// units. A window into the text that shows all of it is left out.
    void setTextStyles(TextStyleTable* pTable) { mpTextStyles = pTable; }
    /// The ids of the styles that the portions written so far name.
    const std::set<sal_Int32>& getUsedTextStyles() const { return maUsedTextStyles; }

    /// Collect the graphics and fonts the primitives written from here on draw with into
    /// pUsage. nullptr stops collecting.
    void setResourceUsage(ResourceUsage* pUsage) { mpResourceUsage = pUsage; }

    /// The id written for a font, by the id of the whole font. A font not in pFontIds is written
    /// by its own id. nullptr writes every font by its own id.
    void setFontIds(const std::map<sal_uInt64, sal_uInt64>* pFontIds) { mpFontIds = pFontIds; }

    /// Write each distinct string of the text portions once, among the portions written from
    /// here on until the next call. The first portion with a string writes it as "text" and
    /// gives it a number as "textId", counted from zero in the order the strings are written. A
    /// later portion with an equal string writes that number as "textRef" in place of "text".
    void startSharedTexts()
    {
        mbShareTexts = true;
        maSharedTexts.clear();
    }

    /// Write a gradient as the node sNodeName: its style, angle, border, offsets, steps and
    /// colour stops.
    void writeGradient(const drawinglayer::attribute::FillGradientAttribute& rGradient,
                       std::string_view sNodeName = "gradient");
    /// Write a hatch as the node "hatch", its distance scaled.
    void writeHatchScaled(const drawinglayer::attribute::FillHatchAttribute& rHatch);
    /// Write the graphic that fills the area rArea maps the unit square onto, as the node
    /// "fillGraphic".
    void writeFillGraphic(const drawinglayer::attribute::FillGraphicAttribute& rFillGraphic,
                          const basegfx::B2DHomMatrix& rArea);

protected:
    tools::JsonWriter& getWriter() { return mrWriter; }

    /** Everything written as a position in the coordinates of the content goes through these.
        They write plain numbers. A subclass can write positions relative to something else, the
        way Calc writes them relative to the cells of a sheet. Values arrive scaled, except the
        matrix, whose kind decides what the scale factor applies to.
     */
    virtual void putPosition(std::string_view sName, double fValue, bool bVertical);
    /// The origin of a compact text portion, in whole units.
    virtual void putTextOrigin(double fX, double fY);
    virtual void putRange(std::string_view sName, const basegfx::B2DRange& rRange, double fScale);
    /// A range in the coordinates of the primitive being written, which the plain writer writes
    /// in the coordinates of the part, through the transformations above the primitive.
    virtual void putPartRange(std::string_view sName, const basegfx::B2DRange& rRange);
    virtual void putPath(std::string_view sName, const basegfx::B2DPolyPolygon& rPolyPolygon);
    virtual void putMatrix(std::string_view sName, const basegfx::B2DHomMatrix& rMatrix,
                           MatrixKind eKind);
    /// Before and after the children of a transformation, which rTransform maps into the parent.
    virtual void beginChildren(const basegfx::B2DHomMatrix& rTransform);
    virtual void endChildren();

private:
    void processPrimitive(const drawinglayer::primitive2d::BasePrimitive2D& rPrimitive);

    /// Write matrix with all 6 components scaled
    void writeMatrixScaled(std::string_view sName, const basegfx::B2DHomMatrix& rMatrix);

    /// Write a form control of a kind the client draws itself as its model's values. False for
    /// any other kind, which goes as its decomposition.
    bool writeFormControl(const drawinglayer::primitive2d::ControlPrimitive2D& rControl);

    /// Write matrix with scale applied only to translation (e, f)
    void writeMatrixTranslationScaled(std::string_view sName, const basegfx::B2DHomMatrix& rMatrix);

    /// Scale a polypolygon by the scale factor
    basegfx::B2DPolyPolygon scalePolyPolygon(const basegfx::B2DPolyPolygon& rPolyPolygon);

    /// Write path and bounds, scaled
    void writePathScaled(const basegfx::B2DPolyPolygon& rPolyPolygon);

    void writeRange(std::string_view sName, const basegfx::B2DRange& rRange, double fScale);
    /// Write the range the primitive covers as "bounds", scaled. An empty range is left out.
    void writeBoundsScaled(const drawinglayer::primitive2d::BasePrimitive2D& rPrimitive);
    void writeLineAttributeScaled(const drawinglayer::attribute::LineAttribute& rLineAttribute);
    void writeStrokeAttributeScaled(const drawinglayer::attribute::StrokeAttribute& rStroke);
    /// Write the modifier's name and its parameters into the open node.
    void writeColorModifier(const basegfx::BColorModifier& rModifier);
    /// Write a graphic's draw mode and adjustments as color modifiers, in order. None if unchanged.
    void writeGraphicColorModifiers(const GraphicAttr& rAttributes);
    void
    writeTextPortionScaled(const drawinglayer::primitive2d::TextSimplePortionPrimitive2D& rPrim);
    /// Write the string of a text portion: as "text", or as the number of an equal string that
    /// an earlier portion wrote.
    void writeText(const OUString& rText);
    /// Write the font attributes of a portion: its size, colors, family, cut and face.
    void writeTextStyleFields(tools::JsonWriter& rWriter,
                              const drawinglayer::primitive2d::TextSimplePortionPrimitive2D& rPrim,
                              double fFontSize);

    void writeSvgGradientCommon(const drawinglayer::primitive2d::SvgGradientHelper& rGradient);
    /// Write a graphic that rImageTransform maps the unit square onto. bTurned says that the
    /// graphic is turned inside that square, so its width can lie along either side.
    void writeGraphicData(const Graphic& rGraphic, const basegfx::B2DHomMatrix& rImageTransform,
                          bool bTurned = false);
    void writeBitmapData(const Bitmap& rBitmap, const basegfx::B2DHomMatrix& rImageTransform);
    /// Grow the size recorded for the graphic with nChecksum to the size it is drawn at, where
    /// rImageTransform maps the unit square onto the whole image.
    void collectDrawnSize(sal_Int64 nChecksum, const basegfx::B2DHomMatrix& rImageTransform,
                          bool bTurned);

    tools::JsonWriter& mrWriter;
    std::unordered_map<sal_Int64, Graphic>* mpBitmapCache = nullptr;
    std::unordered_map<sal_uInt64, BinaryDataContainer>* mpFontCache = nullptr;
    std::unordered_map<OUString, ResolvedFace>* mpFaceByKey = nullptr;
    VectorResourceCache* mpResourceCache = nullptr;
    double mfScenePixelsPerUnit = 0.0;
    double mfSceneQuality = 1.0;
    bool mbWritesScenePictures = true;
    bool mbWritesKnownScenesByKey = false;
    std::optional<drawinglayer::primitive2d::Primitive2DContainer> moChildren;
    double mfScaleFactor = 1.0;
    drawinglayer::geometry::ViewInformation2D maViewInformation2D;
    /// The product of the transform primitives above the primitive being written, so a range
    /// of it can be given in the twips of the part. Identity at the top of the tree.
    basegfx::B2DHomMatrix maEnclosingTransformation;
    /// The fill right under the text of the text block being written, and the share of what
    /// lies behind that fill that shows through. The color is empty outside a text block, and
    /// inside one that sits on whatever the page shows there.
    std::optional<Color> moTextSurface;
    double mfTextSurfaceTransparency = 0.0;
    /// The surface the external writer named for the children of the primitive it wrote.
    std::optional<Color> moChildTextSurface;
    double mfChildTextSurfaceTransparency = 0.0;
    bool mbChildTextSurfaceSet = false;
    ExternalPrimitiveWriter maExternalPrimitiveWriter;
    TextStyleTable* mpTextStyles = nullptr;
    std::set<sal_Int32> maUsedTextStyles;
    ResourceUsage* mpResourceUsage = nullptr;
    const std::map<sal_uInt64, sal_uInt64>* mpFontIds = nullptr;
    /// True when a portion names an equal string of an earlier portion by its number.
    bool mbShareTexts = false;
    /// The distinct strings of the portions written since the shared texts were last started.
    /// The index of a string is the number it is named by.
    std::vector<OUString> maSharedTexts;
};

} // namespace drawinglayer

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
