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

#include <drawinglayer/processor2d/VectorResourceCache.hxx>

#include <basegfx/matrix/b2dhommatrixtools.hxx>
#include <basegfx/range/b2drange.hxx>
#include <basegfx/vector/b2dvector.hxx>
#include <drawinglayer/geometry/viewinformation2d.hxx>
#include <drawinglayer/primitive2d/bitmapprimitive2d.hxx>
#include <drawinglayer/primitive2d/drawinglayer_primitivetypes2d.hxx>
#include <drawinglayer/primitive2d/groupprimitive2d.hxx>
#include <drawinglayer/primitive2d/sceneprimitive2d.hxx>
#include <comphelper/random.hxx>
#include <officecfg/Office/Common.hxx>
#include <o3tl/hash_combine.hxx>
#include <sal/log.hxx>
#include <tools/json_writer.hxx>
#include <tools/stream.hxx>
#include <vcl/bitmap.hxx>
#include <vcl/cvtgrf.hxx>
#include <vcl/font/CharacterSubset.hxx>
#include <vcl/gfxlink.hxx>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <numbers>
#include <optional>
#include <utility>
#include <vector>

namespace drawinglayer
{
namespace
{
/// The graphic scaled down to rPixelSize, or nothing when it is not a still bitmap or not larger.
std::optional<Bitmap> fittedBitmap(const Graphic& rGraphic, const basegfx::B2DVector& rPixelSize)
{
    if (rGraphic.GetType() != GraphicType::Bitmap || rGraphic.IsAnimated()
        || rGraphic.getVectorGraphicData())
        return {};

    const Size aPixels = rGraphic.GetSizePixel();
    if (aPixels.IsEmpty())
        return {};

    // One scale for both sides keeps the proportions of the image. The side that needs more of its
    // pixels decides it.
    const double fScale = std::max(rPixelSize.getX() / aPixels.Width(),
                                   rPixelSize.getY() / aPixels.Height());
    if (fScale >= 1.0)
        return {};

    const Size aFitted(std::max<tools::Long>(1, std::lround(aPixels.Width() * fScale)),
                       std::max<tools::Long>(1, std::lround(aPixels.Height() * fScale)));
    Bitmap aBitmap(rGraphic.GetBitmap());
    if (!aBitmap.Scale(aFitted, BmpScaleFlag::BestQuality))
        return {};
    return aBitmap;
}

/// the scenes a cache holds at most
constexpr size_t gnMostScenes = 128;

/// the bytes the drawn pictures of scenes a cache holds take at most together
constexpr size_t gnScenePictureBytes = 16 * 1024 * 1024;

/// the bytes the biggest whole pictures of the scenes take at most together, four for each pixel
constexpr size_t gnWholePictureBytes = 32 * 1024 * 1024;

/// the last bitmap in rParts and in the groups among them, nullptr where there is none
const primitive2d::BitmapPrimitive2D* lastBitmapIn(const primitive2d::Primitive2DContainer& rParts)
{
    for (auto aIterator = rParts.rbegin(); aIterator != rParts.rend(); ++aIterator)
    {
        const primitive2d::BasePrimitive2D* pPart = aIterator->get();
        if (!pPart)
            continue;
        if (pPart->getPrimitive2DID() == PRIMITIVE2D_ID_BITMAPPRIMITIVE2D)
            return static_cast<const primitive2d::BitmapPrimitive2D*>(pPart);
        if (pPart->getPrimitive2DID() == PRIMITIVE2D_ID_GROUPPRIMITIVE2D)
            if (const primitive2d::BitmapPrimitive2D* pFound = lastBitmapIn(
                    static_cast<const primitive2d::GroupPrimitive2D*>(pPart)->getChildren()))
                return pFound;
    }
    return nullptr;
}
}

void VectorResourceCache::attachTo(Primitive2dJsonProcessor& rProcessor)
{
    rProcessor.setBitmapCache(maBitmapCache);
    rProcessor.setFontCache(maFontCache, maFaceByKey);
    rProcessor.setResourceCache(*this);
    rProcessor.setWritesScenePictures(scenePicturesNeeded());
}

void VectorResourceCache::noteViewDrawsScenes(sal_Int32 nViewId, bool bDrawsScenes)
{
    maViewDrawsScenes[nViewId] = bDrawsScenes;
}

void VectorResourceCache::keepViewsOnly(const std::set<sal_Int32>& rViewIds)
{
    std::erase_if(maViewDrawsScenes,
                  [&rViewIds](const auto& rEntry) { return !rViewIds.contains(rEntry.first); });
}

bool VectorResourceCache::scenePicturesNeeded() const
{
    return maViewDrawsScenes.empty()
           || std::any_of(maViewDrawsScenes.begin(), maViewDrawsScenes.end(),
                          [](const auto& rEntry) { return !rEntry.second; });
}

sal_Int64 VectorResourceCache::keepScene(const primitive2d::ScenePrimitive2D& rScene)
{
    if (auto aKnown = maSceneKeys.find(&rScene); aKnown != maSceneKeys.end())
    {
        maScenes[aKnown->second].mnUsed = ++mnSceneUses;
        return aKnown->second;
    }

    if (maScenes.size() >= gnMostScenes)
    {
        auto aOldest = std::ranges::min_element(
            maScenes, [](const auto& rOne, const auto& rOther)
            { return rOne.second.mnUsed < rOther.second.mnUsed; });
        maSceneKeys.erase(aOldest->second.mxScene.get());
        mnWholePictureBytes -= aOldest->second.wholeBytes();
        maScenes.erase(aOldest);
    }

    const sal_Int64 nKey = ++mnLastSceneKey;
    KeptScene& rKept = maScenes[nKey];
    rKept.mxScene = const_cast<primitive2d::ScenePrimitive2D*>(&rScene);
    rKept.mnUsed = ++mnSceneUses;
    maSceneKeys[&rScene] = nKey;
    return nKey;
}

bool VectorResourceCache::knowsScene(const primitive2d::ScenePrimitive2D& rScene) const
{
    return maSceneKeys.contains(&rScene);
}

namespace
{
/*
    How long a scene picture takes, guessed from the ones drawn before: a fixed part, which is
    mostly the 3D geometry every band of the picture walks, and a part per sample, a pixel having
    3 by 3 samples with antialiasing. Both are fitted to the last pictures, so the guess follows
    the speed of this engine as it is now - its build, its cores and the load of the machine.
    Where the last pictures had too alike numbers of samples to tell the two parts apart, the
    parts keep their shape and only follow the speed of the newest picture.
*/
class SceneTimeGuess
{
    // the samples and milliseconds of the last pictures, the oldest first
    std::vector<std::pair<double, double>> maLast;
    double mfFixed = 0.0;
    double mfPerSample = -1.0;

    static constexpr size_t nKept = 16;

public:
    bool known() const { return mfPerSample >= 0.0; }
    double fixed() const { return mfFixed; }
    double milliseconds(double fSamples) const { return mfFixed + mfPerSample * fSamples; }

    void took(double fSamples, double fMilliseconds)
    {
        if (fSamples <= 0.0)
            return;
        maLast.emplace_back(fSamples, fMilliseconds);
        if (maLast.size() > nKept)
            maLast.erase(maLast.begin());

        // a straight line through the last pictures, where their samples differ enough for it
        double fLeast(maLast.front().first);
        double fMost(fLeast);
        double fSumSamples(0.0);
        double fSumTime(0.0);
        for (const auto& [fOne, fTime] : maLast)
        {
            fLeast = std::min(fLeast, fOne);
            fMost = std::max(fMost, fOne);
            fSumSamples += fOne;
            fSumTime += fTime;
        }
        if (fMost >= 2.0 * fLeast)
        {
            const double fMeanSamples(fSumSamples / maLast.size());
            const double fMeanTime(fSumTime / maLast.size());
            double fCovariance(0.0);
            double fVariance(0.0);
            for (const auto& [fOne, fTime] : maLast)
            {
                fCovariance += (fOne - fMeanSamples) * (fTime - fMeanTime);
                fVariance += (fOne - fMeanSamples) * (fOne - fMeanSamples);
            }
            const double fPerSample(fCovariance / fVariance);
            const double fFixed(fMeanTime - fPerSample * fMeanSamples);
            if (fPerSample > 0.0 && fFixed >= 0.0)
            {
                mfPerSample = fPerSample;
                mfFixed = fFixed;
                return;
            }
        }

        // no line: the newest picture says how much faster or slower the engine is now
        if (!known())
        {
            mfPerSample = fMilliseconds / fSamples;
            return;
        }
        const double fGuessed(milliseconds(fSamples));
        if (fGuessed <= 0.0)
            return;
        // the newest picture counts half
        const double fFactor((1.0 + fMilliseconds / fGuessed) / 2.0);
        mfFixed *= fFactor;
        mfPerSample *= fFactor;
    }
};

SceneTimeGuess& sceneTimeGuess()
{
    static SceneTimeGuess aGuess;
    return aGuess;
}

// the most steps of a square root of two a picture of a lower quality gets smaller by
constexpr int nMostQualitySteps(4);
}

primitive2d::Primitive2DReference
VectorResourceCache::scenePicture(const primitive2d::ScenePrimitive2D& rScene, sal_Int32 nWidth,
                                  sal_Int32 nHeight, const basegfx::B2DRange& rPart,
                                  double fQuality, bool* pReduced)
{
    // the area the scene's own picture covers, and the part of it asked for
    basegfx::B2DRange aRange(0.0, 0.0, 1.0, 1.0);
    aRange.transform(rScene.getObjectTransformation());
    basegfx::B2DRange aPart(rPart);
    aPart.intersect(basegfx::B2DRange(0.0, 0.0, 1.0, 1.0));
    if (nWidth <= 0 || nHeight <= 0 || aRange.getWidth() <= 0.0 || aRange.getHeight() <= 0.0
        || aPart.getWidth() <= 0.0 || aPart.getHeight() <= 0.0)
        return {};

    // below the full quality we guess the time from the pictures drawn before: first we go without
    // antialiasing, then smaller, so the picture stays within the time its quality gives. We get
    // smaller only while that spares time, never for the fixed part, which no size changes.
    // Before the first picture there is nothing to guess from, so we only go without antialiasing
    bool bAntiAliased(true);
    bool bSmaller(false);
    if (fQuality < 1.0)
    {
        const SceneTimeGuess& rGuess(sceneTimeGuess());
        const double fLimit(std::max(0.0, fQuality) * sceneQualityTime);
        const double fPixels(double(nWidth) * nHeight);
        if (!rGuess.known() || rGuess.milliseconds(fPixels * 9.0) > fLimit)
            bAntiAliased = false;
        double fShrink(1.0);
        for (int nStep(0); !bAntiAliased && rGuess.known() && rGuess.fixed() < fLimit
                           && nStep < nMostQualitySteps
                           && rGuess.milliseconds(fPixels * fShrink * fShrink) > fLimit;
             ++nStep)
            fShrink /= std::numbers::sqrt2;
        bSmaller = fShrink < 1.0;
        nWidth = std::max<sal_Int32>(1, std::lround(nWidth * fShrink));
        nHeight = std::max<sal_Int32>(1, std::lround(nHeight * fShrink));
    }

    SAL_INFO("drawinglayer.vector", "draws a picture of a 3D scene, " << nWidth << "x" << nHeight
                                        << " pixels, part " << aPart << ", quality " << fQuality
                                        << (bAntiAliased ? "" : ", without antialiasing"));

    // a copy draws the picture, so the scene of the document keeps the picture it had
    const rtl::Reference<primitive2d::ScenePrimitive2D> xCopy(new primitive2d::ScenePrimitive2D(
        rScene.getChildren3D(), rScene.getSdrSceneAttribute(), rScene.getSdrLightingAttribute(),
        rScene.getObjectTransformation(), rScene.getViewInformation3D()));

    // the view puts the part onto the pixels asked for, and the scene draws only what of it lies
    // in the viewport
    basegfx::B2DRange aViewport(aPart);
    aViewport.transform(basegfx::utils::createScaleTranslateB2DHomMatrix(
        aRange.getWidth(), aRange.getHeight(), aRange.getMinX(), aRange.getMinY()));
    const double fScaleX(nWidth / aViewport.getWidth());
    const double fScaleY(nHeight / aViewport.getHeight());
    geometry::ViewInformation2D aView;
    aView.setViewTransformation(basegfx::utils::createScaleTranslateB2DHomMatrix(
        fScaleX, fScaleY, -aViewport.getMinX() * fScaleX, -aViewport.getMinY() * fScaleY));
    aView.setViewport(aViewport);
    aView.setUseAntiAliasing(bAntiAliased);
    primitive2d::Primitive2DContainer aParts;
    const auto aStart(std::chrono::steady_clock::now());
    xCopy->get2DDecomposition(aParts, aView);
    const double fMilliseconds(
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - aStart)
            .count());
    sceneTimeGuess().took(double(nWidth) * nHeight * (bAntiAliased ? 9.0 : 1.0), fMilliseconds);
    SAL_INFO("drawinglayer.vector", "the picture took " << fMilliseconds << " ms");
    const primitive2d::BitmapPrimitive2D* pBitmap = lastBitmapIn(aParts);
    if (!pBitmap)
        return {};
    if (pReduced)
        *pReduced = !bAntiAliased || bSmaller;
    return new primitive2d::BitmapPrimitive2D(pBitmap->getBitmap(), pBitmap->getTransform());
}

std::string VectorResourceCache::scenePictureAnswer(sal_Int64 nKey, sal_Int32 nWidth,
                                                    sal_Int32 nHeight,
                                                    const basegfx::B2DRange& rPart,
                                                    double fQuality) const
{
    auto aIterator = maScenes.find(nKey);
    if (aIterator == maScenes.end() || nWidth <= 0 || nHeight <= 0)
    {
        tools::JsonWriter aWriter;
        aWriter.put("type", "vectorrenderinggraphics");
        aWriter.put("picture", nKey);
        aWriter.put("error", "notfound");
        return aWriter.finishAndGetAsStdString();
    }
    aIterator->second.mnUsed = ++mnSceneUses;

    // a bigger picture is asked for in tiles, so one that comes bigger shrinks to the limit
    const double fMostPixels(
        officecfg::Office::Common::Drawinglayer::ScenePicturePixelLimit::get());
    if (double(nWidth) * nHeight > fMostPixels)
    {
        const double fShrink(std::sqrt(fMostPixels / (double(nWidth) * nHeight)));
        nWidth = std::max<sal_Int32>(1, nWidth * fShrink);
        nHeight = std::max<sal_Int32>(1, nHeight * fShrink);
    }

    // every view asks for the same sizes at the same zoom, so a picture drawn once serves them
    // all
    const OString aName(OString::number(nKey) + ":" + OString::number(nWidth) + ":"
                        + OString::number(nHeight) + ":" + OString::number(rPart.getMinX()) + ":"
                        + OString::number(rPart.getMinY()) + ":" + OString::number(rPart.getMaxX())
                        + ":" + OString::number(rPart.getMaxY()));
    if (auto aDrawn = maScenePictures.find(aName); aDrawn != maScenePictures.end())
    {
        aDrawn->second.mnUsed = ++mnSceneUses;
        return aDrawn->second.maAnswer;
    }

    const auto aStart(std::chrono::steady_clock::now());
    const KeptScene& rKeptScene(aIterator->second);
    const auto& rKept = static_cast<const primitive2d::ScenePrimitive2D&>(*rKeptScene.mxScene);
    const bool bWhole(rPart.equal(basegfx::B2DRange(0.0, 0.0, 1.0, 1.0)));
    Bitmap aBitmap;
    bool bDrawn(false);
    // a picture below the full quality stands in until the sharp one is asked for, so it is kept
    // neither for the next request nor as the whole picture
    bool bReduced(false);
    // where the picture lies, in parts of the area the scene's own picture covers
    basegfx::B2DRange aPlace(0.0, 0.0, 1.0, 1.0);
    if (bWhole && rKeptScene.maWhole.GetSizePixel().Width() >= nWidth
        && rKeptScene.maWhole.GetSizePixel().Height() >= nHeight)
    {
        // a smaller whole picture of a scene drawn bigger before is that one scaled down, which
        // takes a fraction of the time to draw it
        aBitmap = rKeptScene.maWhole;
        if (!aBitmap.Scale(Size(nWidth, nHeight), BmpScaleFlag::BestQuality))
            aBitmap = Bitmap();
        aPlace = rKeptScene.maWholePlace;
    }
    else
    {
        const primitive2d::Primitive2DReference xPicture(
            scenePicture(rKept, nWidth, nHeight, rPart, fQuality, &bReduced));
        if (const auto* pBitmap
            = static_cast<const primitive2d::BitmapPrimitive2D*>(xPicture.get()))
        {
            aBitmap = pBitmap->getBitmap();
            bDrawn = true;
            basegfx::B2DRange aRange(0.0, 0.0, 1.0, 1.0);
            aRange.transform(rKept.getObjectTransformation());
            aPlace.transform(pBitmap->getTransform());
            aPlace.transform(basegfx::utils::createScaleTranslateB2DHomMatrix(
                1.0 / aRange.getWidth(), 1.0 / aRange.getHeight(),
                -aRange.getMinX() / aRange.getWidth(), -aRange.getMinY() / aRange.getHeight()));
            if (bWhole && !bReduced)
                keepWholePicture(aIterator->second, aBitmap, aPlace);
        }
    }

    SvMemoryStream aStream;
    if (aBitmap.IsEmpty()
        || GraphicConverter::Export(aStream, Graphic(aBitmap), ConvertDataFormat::PNG)
               != ERRCODE_NONE)
    {
        tools::JsonWriter aWriter;
        aWriter.put("type", "vectorrenderinggraphics");
        aWriter.put("picture", nKey);
        aWriter.put("error", "conversionfailed");
        return aWriter.finishAndGetAsStdString();
    }

    // the time it took to draw, 0 for a picture scaled from one drawn before; the kept answer
    // takes none, it is given at once
    const sal_Int64 nMilliseconds(bDrawn ? std::chrono::duration_cast<std::chrono::milliseconds>(
                                               std::chrono::steady_clock::now() - aStart)
                                               .count()
                                         : 0);
    auto aAnswerWith = [&](sal_Int64 nTook)
    {
        tools::JsonWriter aWriter;
        aWriter.put("type", "vectorrenderinggraphics");
        aWriter.put("picture", nKey);
        {
            auto aArray = aWriter.startArray("place");
            aWriter.putSimpleValue(aPlace.getMinX());
            aWriter.putSimpleValue(aPlace.getMinY());
            aWriter.putSimpleValue(aPlace.getMaxX());
            aWriter.putSimpleValue(aPlace.getMaxY());
        }
        const Size aPixels(aBitmap.GetSizePixel());
        aWriter.put("width", sal_Int64(aPixels.Width()));
        aWriter.put("height", sal_Int64(aPixels.Height()));
        aWriter.put("mime", "image/png");
        aWriter.put("ms", nTook);
        if (bReduced)
            aWriter.put("reduced", true);
        std::string aAnswer = aWriter.finishAndGetAsStdString();
        aAnswer += '\n';
        aAnswer.append(static_cast<const char*>(aStream.GetData()), aStream.Tell());
        return aAnswer;
    };
    if (!bReduced)
        keepScenePicture(aName, aAnswerWith(0));
    return aAnswerWith(nMilliseconds);
}

void VectorResourceCache::keepWholePicture(const KeptScene& rScene, const Bitmap& rBitmap,
                                           const basegfx::B2DRange& rPlace) const
{
    const Size aSize(rBitmap.GetSizePixel());
    const Size aKeptSize(rScene.maWhole.GetSizePixel());
    if (aSize.Width() <= aKeptSize.Width() && aSize.Height() <= aKeptSize.Height())
        return;
    mnWholePictureBytes -= rScene.wholeBytes();
    rScene.maWhole = rBitmap;
    rScene.maWholePlace = rPlace;
    mnWholePictureBytes += rScene.wholeBytes();
    // the whole pictures of the scenes asked for least lately go first
    while (mnWholePictureBytes > gnWholePictureBytes)
    {
        const KeptScene* pOldest = nullptr;
        for (const auto& [nKey, rOther] : maScenes)
            if (&rOther != &rScene && rOther.wholeBytes()
                && (!pOldest || rOther.mnUsed < pOldest->mnUsed))
                pOldest = &rOther;
        if (!pOldest)
            break;
        mnWholePictureBytes -= pOldest->wholeBytes();
        pOldest->maWhole = Bitmap();
    }
}

void VectorResourceCache::keepScenePicture(const OString& rName, const std::string& rAnswer) const
{
    mnScenePictureBytes += rAnswer.size();
    maScenePictures[rName] = { rAnswer, ++mnSceneUses };
    while (mnScenePictureBytes > gnScenePictureBytes && maScenePictures.size() > 1)
    {
        auto aOldest = std::ranges::min_element(
            maScenePictures, [](const auto& rOne, const auto& rOther)
            { return rOne.second.mnUsed < rOther.second.mnUsed; });
        mnScenePictureBytes -= aOldest->second.maAnswer.size();
        maScenePictures.erase(aOldest);
    }
}

const Graphic* VectorResourceCache::findGraphic(sal_Int64 nChecksum) const
{
    for (const auto* pGraphics : { &maBitmapCache, &maInteractionGraphics,
                                   &maEarlierInteractionGraphics })
        if (auto aIterator = pGraphics->find(nChecksum); aIterator != pGraphics->end())
            return &aIterator->second;
    return nullptr;
}

void VectorResourceCache::keepInteractionGraphics(
    std::unordered_map<sal_Int64, Graphic>&& rGraphics)
{
    maEarlierInteractionGraphics = std::move(maInteractionGraphics);
    maInteractionGraphics = std::move(rGraphics);
}

void VectorResourceCache::dropInteractionGraphics()
{
    maInteractionGraphics.clear();
    maEarlierInteractionGraphics.clear();
}

void VectorResourceCache::writeGraphic(tools::JsonWriter& rWriter, sal_Int64 nChecksum) const
{
    rWriter.put("type", "vectorrenderinggraphics");
    rWriter.put("checksum", nChecksum);
    if (const Graphic* pGraphic = findGraphic(nChecksum))
        Primitive2dJsonProcessor::writeGraphicBase64(rWriter, *pGraphic);
    else
        rWriter.put("error", "notfound");
}

std::string VectorResourceCache::graphicAnswer(sal_Int64 nChecksum) const
{
    tools::JsonWriter aWriter;
    aWriter.put("type", "vectorrenderinggraphics");
    aWriter.put("checksum", nChecksum);
    const Graphic* pGraphic = findGraphic(nChecksum);
    if (!pGraphic)
    {
        aWriter.put("error", "notfound");
        return aWriter.finishAndGetAsStdString();
    }

    std::string aAnswer;
    const bool bEncoded = Primitive2dJsonProcessor::withGraphicBytes(
        *pGraphic,
        [&aWriter, &aAnswer](std::string_view rMimeType, const void* pData, std::size_t nSize)
        {
            aWriter.put("mime", rMimeType);
            aAnswer = aWriter.finishAndGetAsStdString();
            aAnswer.reserve(aAnswer.size() + 1 + nSize);
            aAnswer += '\n';
            aAnswer.append(static_cast<const char*>(pData), nSize);
        });
    if (!bEncoded)
    {
        aWriter.put("error", "conversionfailed");
        return aWriter.finishAndGetAsStdString();
    }
    return aAnswer;
}

void VectorResourceCache::writeFont(tools::JsonWriter& rWriter, sal_uInt64 nFontId) const
{
    rWriter.put("type", "vectorrenderingfont");
    rWriter.put("fontId", OString::number(nFontId, 16));

    auto aIterator = maFontCache.find(nFontId);
    if (aIterator == maFontCache.end())
        return;

    const BinaryDataContainer& rBytes = aIterator->second;
    rWriter.putBase64("data", "", rBytes.getData(), rBytes.getSize());
}

std::string VectorResourceCache::fontAnswer(sal_uInt64 nFontId) const
{
    tools::JsonWriter aWriter;
    aWriter.put("type", "vectorrenderingfont");
    aWriter.put("fontId", OString::number(nFontId, 16));
    std::string aAnswer = aWriter.finishAndGetAsStdString();

    auto aIterator = maFontCache.find(nFontId);
    if (aIterator == maFontCache.end())
        return aAnswer;

    const BinaryDataContainer& rBytes = aIterator->second;
    aAnswer.reserve(aAnswer.size() + 1 + rBytes.getSize());
    aAnswer += '\n';
    aAnswer.append(reinterpret_cast<const char*>(rBytes.getData()), rBytes.getSize());
    return aAnswer;
}

std::optional<FontSubset>
VectorResourceCache::subsetFont(sal_uInt64 nFontId, const std::set<sal_UCS4>& rCharacters) const
{
    auto aIterator = maFontCache.find(nFontId);
    if (aIterator == maFontCache.end())
        return {};

    FontSubset aSubset;
    aSubset.maBytes = font::subsetToCharacters(aIterator->second, rCharacters);
    if (aSubset.maBytes.isEmpty())
        return {};
    aSubset.mnFontId = aSubset.maBytes.calculateHash();
    aSubset.maRanges = font::characterRanges(rCharacters);
    return aSubset;
}

std::map<sal_uInt64, FontSubset> VectorResourceCache::subsetFonts(const ResourceUsage& rUsage) const
{
    std::map<sal_uInt64, FontSubset> aSubsets;
    for (const auto& [nFontId, rCharacters] : rUsage.maCharactersByFont)
    {
        if (std::optional<FontSubset> oSubset = subsetFont(nFontId, rCharacters))
            aSubsets.emplace(nFontId, std::move(*oSubset));
    }
    return aSubsets;
}

void VectorResourceCache::writeFontSubset(tools::JsonWriter& rWriter, const FontSubset& rSubset)
{
    rWriter.put("type", "vectorrenderingfont");
    rWriter.put("fontId", OString::number(rSubset.mnFontId, 16));
    {
        auto aRangeArray = rWriter.startArray("ranges");
        for (const auto& [nFirst, nLast] : rSubset.maRanges)
        {
            auto aRange = rWriter.startAnonArray();
            rWriter.putSimpleValue(sal_Int64(nFirst));
            rWriter.putSimpleValue(sal_Int64(nLast));
        }
    }
    rWriter.putBase64("data", "", rSubset.maBytes.getData(), rSubset.maBytes.getSize());
}

void VectorResourceCache::writeGraphicForPixelSize(tools::JsonWriter& rWriter,
                                                   sal_Int64 nChecksum,
                                                   const basegfx::B2DVector& rPixelSize) const
{
    const Graphic* pGraphic = findGraphic(nChecksum);
    const std::optional<Bitmap> oFitted
        = pGraphic ? fittedBitmap(*pGraphic, rPixelSize) : std::nullopt;
    if (!oFitted)
    {
        writeGraphic(rWriter, nChecksum);
        return;
    }

    rWriter.put("type", "vectorrenderinggraphics");
    rWriter.put("checksum", nChecksum);

    // A photo stays a JPEG image, which is far smaller than PNG for one. JPEG holds no alpha, so an
    // image with transparent parts is a PNG image.
    const Graphic& rGraphic = *pGraphic;
    const bool bJpeg = rGraphic.IsGfxLink()
                       && rGraphic.GetGfxLink().GetType() == GfxLinkType::NativeJpg
                       && !oFitted->HasAlpha();
    SvMemoryStream aStream;
    if (GraphicConverter::Export(aStream, Graphic(*oFitted),
                                 bJpeg ? ConvertDataFormat::JPG : ConvertDataFormat::PNG)
        != ERRCODE_NONE)
    {
        rWriter.put("error", "conversionfailed");
        return;
    }
    rWriter.putBase64("data", bJpeg ? "data:image/jpeg;base64," : "data:image/png;base64,",
              aStream.GetData(), aStream.Tell());
}

void VectorResourceCache::writeResources(tools::JsonWriter& rWriter, const ResourceUsage& rUsage,
                                         double fPixelsPerUnit,
                                         const std::map<sal_uInt64, FontSubset>& rSubsets) const
{
    {
        auto aGraphicArray = rWriter.startArray("graphics");
        for (const auto& [nChecksum, rDrawnSize] : rUsage.maDrawnSizeByGraphic)
        {
            auto aEntry = rWriter.startStruct();
            writeGraphicForPixelSize(rWriter, nChecksum,
                                     basegfx::B2DVector(rDrawnSize.getX() * fPixelsPerUnit,
                                                        rDrawnSize.getY() * fPixelsPerUnit));
        }
    }

    auto aFontArray = rWriter.startArray("fonts");
    for (const auto& rFont : rUsage.maCharactersByFont)
    {
        auto aEntry = rWriter.startStruct();
        if (auto aSubset = rSubsets.find(rFont.first); aSubset != rSubsets.end())
            writeFontSubset(rWriter, aSubset->second);
        else
            writeFont(rWriter, rFont.first);
    }
}

sal_Int32 VectorResourceCache::getEpoch() const
{
    // Only a document that serves vector content takes a number from the random sequence.
    if (mnEpoch == 0)
        const_cast<VectorResourceCache*>(this)->renewEpoch();
    return mnEpoch;
}

void VectorResourceCache::renewEpoch()
{
    // The clock is mixed in because the random seed stays the same across kit restarts. The loop
    // makes every renewal change the epoch.
    const sal_Int32 nOldEpoch = mnEpoch;
    do
    {
        sal_uInt32 nEpoch = sal_uInt32(comphelper::rng::uniform_int_distribution(1, SAL_MAX_INT32));
        o3tl::hash_combine(nEpoch, std::chrono::steady_clock::now().time_since_epoch().count());
        nEpoch &= SAL_MAX_INT32;
        mnEpoch = nEpoch == 0 ? 1 : sal_Int32(nEpoch);
    } while (mnEpoch == nOldEpoch);
}

} // namespace drawinglayer

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
