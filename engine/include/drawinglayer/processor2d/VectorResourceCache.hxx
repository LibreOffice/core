/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include <sal/config.h>
#include <basegfx/range/b2drange.hxx>
#include <drawinglayer/drawinglayerdllapi.h>
#include <drawinglayer/primitive2d/baseprimitive2d.hxx>
#include <drawinglayer/processor2d/Primitive2dJsonProcessor.hxx>
#include <rtl/ustring.hxx>
#include <sal/types.h>
#include <vcl/BinaryDataContainer.hxx>
#include <vcl/bitmap.hxx>
#include <vcl/graph.hxx>
#include <vcl/vclenum.hxx>

#include <map>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace basegfx
{
class B2DRange;
class B2DVector;
}
namespace tools
{
class JsonWriter;
}
namespace drawinglayer::primitive2d
{
class ScenePrimitive2D;
}

namespace drawinglayer
{
/// A font cut down to the characters of maRanges, each range the first and the last code point of a
/// run. The id is the hash of maBytes, so it differs from the id of the whole font.
struct FontSubset
{
    sal_uInt64 mnFontId = 0;
    std::vector<std::pair<sal_UCS4, sal_UCS4>> maRanges;
    BinaryDataContainer maBytes;
};

/** The graphics and fonts one document's vector primitives name, and the epoch of its versions.

    A primitive names a graphic by its checksum and a font by the hash of the font file. The client
    asks for the bytes separately, so each one is held from the time a primitive names it. Versions
    start at zero in every document, so a client compares versions only within one epoch.
 */
class DRAWINGLAYER_DLLPUBLIC VectorResourceCache
{
public:
    /// Let the processor store the graphics and fonts it writes into this cache.
    void attachTo(Primitive2dJsonProcessor& rProcessor);

    /// Write a graphic: type, checksum, and the image as a base64 data URL or an "error" reason.
    void writeGraphic(tools::JsonWriter& rWriter, sal_Int64 nChecksum) const;

    /// The answer to a graphic request: a line of JSON with type, checksum and the MIME type of
    /// the image as "mime", a newline, then the bytes of the image. A graphic that is not held or
    /// cannot be encoded is answered with the JSON alone, which has an "error" reason instead.
    std::string graphicAnswer(sal_Int64 nChecksum) const;

    /// Write a font: type, font id in hex, and the bytes of the font file in base64 if known.
    void writeFont(tools::JsonWriter& rWriter, sal_uInt64 nFontId) const;

    /// The answer to a font request: a line of JSON with type and font id in hex, a newline, then
    /// the bytes of the font file. A font that is not held is answered with the JSON alone.
    std::string fontAnswer(sal_uInt64 nFontId) const;

    /// The font with nFontId cut down to rCharacters, or nothing when the font is not held or
    /// cannot be cut down.
    std::optional<FontSubset> subsetFont(sal_uInt64 nFontId,
                                         const std::set<sal_UCS4>& rCharacters) const;

    /// The fonts of rUsage cut down to the characters drawn in each, by the id of the whole font.
    std::map<sal_uInt64, FontSubset> subsetFonts(const ResourceUsage& rUsage) const;

    /// Like writeFont for rSubset, with its code points as "ranges".
    static void writeFontSubset(tools::JsonWriter& rWriter, const FontSubset& rSubset);

    /// Like writeGraphic, with a still bitmap larger than rPixelSize scaled down to it, keeping its
    /// proportions.
    void writeGraphicForPixelSize(tools::JsonWriter& rWriter, sal_Int64 nChecksum,
                                  const basegfx::B2DVector& rPixelSize) const;

    /// Write the arrays "graphics" and "fonts" of rUsage, each graphic sized at fPixelsPerUnit. A
    /// font with an entry in rSubsets is written as that subset, any other font whole.
    void writeResources(tools::JsonWriter& rWriter, const ResourceUsage& rUsage,
                        double fPixelsPerUnit,
                        const std::map<sal_uInt64, FontSubset>& rSubsets) const;

    std::unordered_map<sal_Int64, Graphic>& getBitmapCache() { return maBitmapCache; }

    /// Takes rGraphics, the graphics a new ghost frame of the running interaction drew, in the
    /// place of those of the frame before last: they are held apart from the other graphics, so a
    /// drag leaves none behind.
    void keepInteractionGraphics(std::unordered_map<sal_Int64, Graphic>&& rGraphics);

    /// Forgets the graphics of the ghost frames, as the interaction ended.
    void dropInteractionGraphics();
    std::unordered_map<sal_uInt64, BinaryDataContainer>& getFontCache() { return maFontCache; }
    std::unordered_map<OUString, Primitive2dJsonProcessor::ResolvedFace>& getFaceByKey()
    {
        return maFaceByKey;
    }

    /// The key rScene is asked for by, the same one each time the same scene is written. The
    /// cache holds the scenes it gave out keys for lately, and the one asked for least lately goes
    /// first.
    sal_Int64 keepScene(const primitive2d::ScenePrimitive2D& rScene);

    /// Whether the cache holds a key for rScene already.
    bool knowsScene(const primitive2d::ScenePrimitive2D& rScene) const;

    /// The answer to a request for a picture of rPart of the scene of nKey, about nWidth by
    /// nHeight pixels. rPart is given in the unit square over the area the picture the scene is
    /// written with covers. The answer is a line of JSON with type, picture, "place", the part
    /// the image covers as left, top, right and bottom in that unit square, the size of the
    /// image and its MIME type as "mime", a newline, then the bytes of a PNG image. A scene that
    /// is not held is answered with the JSON alone, which has an "error" reason instead.
    /// fQuality is as for scenePicture; a picture drawn below the full quality to stay within its
    /// time has "reduced" set, and is not kept for the next request.
    std::string scenePictureAnswer(sal_Int64 nKey, sal_Int32 nWidth, sal_Int32 nHeight,
                                   const basegfx::B2DRange& rPart, double fQuality = 1.0) const;

    /// A picture of rPart of rScene, about nWidth by nHeight pixels, as a bitmap primitive placed
    /// where it lies. rPart is given in the unit square over the area the scene's own picture
    /// covers. Nothing where none can be drawn. fQuality is between 0 and 1: 1 is the full
    /// quality, below 1 the picture may take fQuality times sceneQualityTime milliseconds, and is
    /// drawn without antialiasing and smaller where that is needed to stay within that time.
    /// *pReduced, where given, tells whether it was.
    static primitive2d::Primitive2DReference
    scenePicture(const primitive2d::ScenePrimitive2D& rScene, sal_Int32 nWidth, sal_Int32 nHeight,
                 const basegfx::B2DRange& rPart, double fQuality = 1.0,
                 bool* pReduced = nullptr);

    /// the milliseconds of which a quality below 1 gives its part to a picture
    static constexpr double sceneQualityTime = 150.0;

    /// Notes whether the view nViewId draws 3D scenes itself, as its last request said.
    void noteViewDrawsScenes(sal_Int32 nViewId, bool bDrawsScenes);

    /// Forgets what the views not in rViewIds said, as they are gone.
    void keepViewsOnly(const std::set<sal_Int32>& rViewIds);

    /// Whether the content is written with pictures of its 3D scenes: true while a view that
    /// asks for it does not draw them itself, or while no view said anything.
    bool scenePicturesNeeded() const;

    /// The epoch, drawn on first use. It differs from the epoch of every other document.
    sal_Int32 getEpoch() const;

    /// Draw a new epoch. Clients then hold versions of another epoch and ask for the whole content.
    void renewEpoch();

private:
    /// the graphic with nChecksum, among the others or of a ghost frame, or nullptr
    const Graphic* findGraphic(sal_Int64 nChecksum) const;

    std::unordered_map<sal_Int64, Graphic> maBitmapCache;
    /// the graphics of the newest ghost frame of the running interaction, and of the frame before,
    /// which a client may still be fetching
    std::unordered_map<sal_Int64, Graphic> maInteractionGraphics;
    std::unordered_map<sal_Int64, Graphic> maEarlierInteractionGraphics;
    std::unordered_map<sal_uInt64, BinaryDataContainer> maFontCache;
    std::unordered_map<OUString, Primitive2dJsonProcessor::ResolvedFace> maFaceByKey;

    /// a scene with a key, and when it was given out or asked for last, and the biggest whole
    /// picture of it drawn, with where it lies in the unit square over the area of the scene's
    /// own picture
    struct KeptScene
    {
        primitive2d::Primitive2DReference mxScene;
        mutable sal_uInt64 mnUsed = 0;
        mutable Bitmap maWhole;
        mutable basegfx::B2DRange maWholePlace;

        size_t wholeBytes() const
        {
            return size_t(maWhole.GetSizePixel().Width()) * maWhole.GetSizePixel().Height() * 4;
        }
    };
    std::unordered_map<sal_Int64, KeptScene> maScenes;
    std::unordered_map<const primitive2d::BasePrimitive2D*, sal_Int64> maSceneKeys;
    sal_Int64 mnLastSceneKey = 0;
    mutable sal_uInt64 mnSceneUses = 0;

    /// keeps the answer with a picture of a scene under rName, and lets the ones asked for least
    /// lately go where they take more bytes than a cache keeps
    void keepScenePicture(const OString& rName, const std::string& rAnswer) const;

    /// keeps rBitmap as the whole picture of rScene where it is bigger than the one kept, and
    /// lets the whole pictures of the scenes asked for least lately go where they take more
    /// bytes than a cache keeps
    void keepWholePicture(const KeptScene& rScene, const Bitmap& rBitmap,
                          const basegfx::B2DRange& rPlace) const;
    mutable size_t mnWholePictureBytes = 0;

    /// an answer with a drawn picture of a scene, and when it was given last
    struct DrawnScenePicture
    {
        std::string maAnswer;
        mutable sal_uInt64 mnUsed = 0;
    };
    mutable std::unordered_map<OString, DrawnScenePicture> maScenePictures;
    mutable size_t mnScenePictureBytes = 0;

    /// for each view that asked for content, whether it draws 3D scenes itself
    std::unordered_map<sal_Int32, bool> maViewDrawsScenes;

    /// 0 until the epoch is first asked for.
    mutable sal_Int32 mnEpoch = 0;
};

} // namespace drawinglayer

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
