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

#include <com/sun/star/io/XInputStream.hpp>
#include <com/sun/star/graphic/XGraphic.hpp>
#include <com/sun/star/drawing/BarCode.hpp>
#include <vcl/graph.hxx>
#include <svx/svdorect.hxx>
#include <basegfx/range/b2drange.hxx>
#include <svx/svdhdl.hxx>
#include <vcl/GraphicObject.hxx>
#include <svx/svxdllapi.h>
#include <o3tl/typed_flags_set.hxx>
#include <memory>

namespace sdr::properties { class GraphicProperties; }
namespace sdr::contact { class ViewObjectContactOfGraphic; }

/**
 * Options for GetTransformedGraphic()
 */
enum class SdrGrafObjTransformsAttrs
{
    NONE       = 0x00,
    MIRROR     = 0x01,
    ROTATE     = 0x02,
    ALL        = 0x03,
};
namespace o3tl
{
    template<> struct typed_flags<SdrGrafObjTransformsAttrs> : is_typed_flags<SdrGrafObjTransformsAttrs, 0x03> {};
}

class SdrGrafObjGeoData final : public SdrTextObjGeoData
{
public:
    bool                    bMirrored;

    SdrGrafObjGeoData()
    :   bMirrored(false)
    {
    }
};

class GraphicObject;
class SdrGraphicLink;
class SdrSvgPictureLink;

/**
 * This class represents an embedded or linked bitmap graphic object.
 */
/** The change a crop by one handle makes, worked out on the picture's unit square: the
    picture's mapping with its shear corrected, whether it had to be, the place facing the
    handle on the square, and the change itself as a mapping of the square onto the part of it
    that stays.
 */
struct SVXCORE_DLLPUBLIC SdrGrafCropChange
{
    basegfx::B2DHomMatrix maOriginal;
    bool mbShearCorrected = false;
    basegfx::B2DPoint maLocalStart;
    basegfx::B2DHomMatrix maChange;
};

class SVXCORE_DLLPUBLIC SdrGrafObj final : public SdrRectObj
{
    // to allow sdr::properties::GraphicProperties access to SetXPolyDirty()
    friend class sdr::properties::GraphicProperties;

    // to allow sdr::contact::ViewObjectContactOfGraphic access to ImpUpdateGraphicLink()
    friend class sdr::contact::ViewObjectContactOfGraphic;
    friend class SdrExchangeView; // Only for a ForceSwapIn() call.
    friend class SdrGraphicLink;
    friend class SdrSvgPictureLink;

    SAL_DLLPRIVATE virtual std::unique_ptr<sdr::contact::ViewContact> CreateObjectSpecificViewContact() override;
    SAL_DLLPRIVATE virtual std::unique_ptr<sdr::properties::BaseProperties> CreateObjectSpecificProperties() override;

    OUString m_aFileName; // If it's a Link, the filename can be found in here
    OUString m_aFilterName;
    std::unique_ptr<GraphicObject> mpGraphicObject; // In order to speed up output of bitmaps, especially rotated ones
    std::unique_ptr<GraphicObject> mpReplacementGraphicObject;
    SdrGraphicLink* m_pGraphicLink; // And here a pointer for linked graphics
    // The location of an SVG opened as a document of its own, and the first picture outside the
    // SVG that it refers to. Both are empty for any other graphic.
    OUString maSvgLocation;
    OUString maSvgFirstPictureUrl;
    // owned by the link manager while registered, null otherwise
    SdrSvgPictureLink* m_pSvgPictureLink;
    bool m_bMirrored:1; // True: the graphic is horizontal, which means it's mirrored along the y-axis

    // Flag for allowing text animation. Default is true.
    bool mbGrafAnimationAllowed:1;

    bool mbIsSignatureLine;
    OUString maSignatureLineId;
    OUString maSignatureLineSuggestedSignerName;
    OUString maSignatureLineSuggestedSignerTitle;
    OUString maSignatureLineSuggestedSignerEmail;
    OUString maSignatureLineSigningInstructions;
    bool mbIsSignatureLineShowSignDate;
    bool mbIsSignatureLineCanAddComment;
    bool mbSignatureLineIsSigned;
    cpo::uno::Reference<css::graphic::XGraphic> mpSignatureLineUnsignedGraphic;

    std::unique_ptr<css::drawing::BarCode> mpBarCode;
    SAL_DLLPRIVATE void                    ImpRegisterLink();
    SAL_DLLPRIVATE void                    ImpDeregisterLink();
    SAL_DLLPRIVATE void ImpRegisterSvgPictureLink();
    SAL_DLLPRIVATE void ImpDeregisterSvgPictureLink();
    SAL_DLLPRIVATE void ImpApplySvgLocation();
    SAL_DLLPRIVATE void                    ImpSetLinkedGraphic( const Graphic& rGraphic );
    SAL_DLLPRIVATE void onGraphicChanged();
    SAL_DLLPRIVATE GDIMetaFile             GetMetaFile(GraphicType &rGraphicType) const;

    // protected destructor
    SAL_DLLPRIVATE virtual ~SdrGrafObj() override;

    virtual rtl::Reference<SdrObject> implCloneSdrObject(SdrModel& rTargetModel) const override;

public:
    SdrGrafObj(SdrModel& rSdrModel);
    // Copy constructor
    SAL_DLLPRIVATE SdrGrafObj(SdrModel& rSdrModel, SdrGrafObj const & rSource);
    SdrGrafObj(
        SdrModel& rSdrModel,
        const Graphic& rGrf);
    SdrGrafObj(
        SdrModel& rSdrModel,
        const Graphic& rGrf,
        const tools::Rectangle& rRect);

    void                    SetGraphicObject( const GraphicObject& rGrfObj );
    const GraphicObject&    GetGraphicObject(bool bForceSwapIn = false) const;
    SAL_DLLPRIVATE const GraphicObject*    GetReplacementGraphicObject() const;
    // An exploded view of a pdf page as a draw document.
    SAL_DLLPRIVATE cpo::uno::Reference<css::lang::XComponent> GetReplacementGraphicModel() const;

    SAL_DLLPRIVATE void                    NbcSetGraphic(const Graphic& rGrf);
    void                    SetGraphic(const Graphic& rGrf);
    const Graphic&          GetGraphic() const;
    virtual OUString        getGraphicExtension() const override;

    Graphic                 GetTransformedGraphic( SdrGrafObjTransformsAttrs nTransformFlags = SdrGrafObjTransformsAttrs::ALL ) const;

    GraphicType             GetGraphicType() const;

    GraphicAttr             GetGraphicAttr( SdrGrafObjTransformsAttrs nTransformFlags = SdrGrafObjTransformsAttrs::ALL  ) const;

    // Keep ATM for SD.
    bool IsAnimated() const;
    bool IsEPS() const;

    SAL_DLLPRIVATE MapMode          GetGrafPrefMapMode() const;
    SAL_DLLPRIVATE Size             GetGrafPrefSize() const;

    SAL_DLLPRIVATE void                    SetGrafStreamURL( const OUString& rGraphicStreamURL );
    SAL_DLLPRIVATE OUString const &        GetGrafStreamURL() const;
    Size                    getOriginalSize() const;

private:
    SAL_DLLPRIVATE void                    ForceSwapIn() const;

public:
    void                    SetGraphicLink(const OUString& rFileName);
    void                    ReleaseGraphicLink();
    bool IsLinkedGraphic() const;

    /// Set the location of an SVG opened as a document of its own, and the first picture outside
    /// the SVG that it refers to. The SVG is shown with its location, and so with those pictures,
    /// once link updates are allowed.
    void SetSvgPictureLink(const OUString& rSvgLocation, const OUString& rFirstPictureUrl);

    const OUString& GetFileName() const { return m_aFileName;}

    void                    StartAnimation();

    SAL_DLLPRIVATE virtual void            TakeObjInfo(SdrObjTransformInfoRec& rInfo) const override;
    SAL_DLLPRIVATE virtual SdrObjKind      GetObjIdentifier() const override;

    SAL_DLLPRIVATE virtual OUString        TakeObjNameSingul() const override;
    SAL_DLLPRIVATE virtual OUString        TakeObjNamePlural() const override;

    SAL_DLLPRIVATE virtual sal_uInt32 GetHdlCount() const override;
    SAL_DLLPRIVATE virtual void AddToHdlList(SdrHdlList& rHdlList) const override;

    virtual void            NbcResize(const Point& rRef, double xFact, double yFact) override;
    SAL_DLLPRIVATE virtual void            NbcMirror(const Point& rRef1, const Point& rRef2) override;
    SAL_DLLPRIVATE virtual std::unique_ptr<SdrObjGeoData>  NewGeoData() const override;
    SAL_DLLPRIVATE virtual void            SaveGeoData(SdrObjGeoData& rGeo) const override;
    SAL_DLLPRIVATE virtual void            RestoreGeoData(const SdrObjGeoData& rGeo) override;

    bool                    HasGDIMetaFile() const;

    // react on model/page change
    SAL_DLLPRIVATE virtual void handlePageChange(SdrPage* pOldPage, SdrPage* pNewPage) override;

    bool isEmbeddedVectorGraphicData() const;
    GDIMetaFile getMetafileFromEmbeddedVectorGraphicData() const;

    SAL_DLLPRIVATE virtual rtl::Reference<SdrObject> DoConvertToPolyObj(bool bBezier, bool bAddText) const override;

    virtual void            AdjustToMaxRect( const tools::Rectangle& rMaxRect, bool bShrinkOnly = false ) override;

   SAL_DLLPRIVATE  virtual void            Notify( SfxBroadcaster& rBC, const SfxHint& rHint ) override;

    bool IsMirrored() const { return m_bMirrored;}

    /** Works out what a crop by that handle, taken to that place in the page's own unit, does
        on the unit square. */
    void cropChangeFor(SdrHdlKind eHandle, const basegfx::B2DPoint& rTo,
                       SdrGrafCropChange& rChange) const;

    /** Works out what a crop to a new window does on the unit square: the window given by two
        of its opposite corners, in the page's own unit, along the picture's axes. The corners
        may come in either order, since a picture that is turned over holds its axes the other
        way round from how they are seen. An edge within a twip of the window's present one is
        taken as that one, so an edge that stays where it is keeps its crop value. False where
        the window has no width or no height. */
    bool cropChangeForWindow(const basegfx::B2DPoint& rCorner,
                             const basegfx::B2DPoint& rOppositeCorner,
                             SdrGrafCropChange& rChange) const;

    /** The box the picture's window takes up before and after such a change, upright and
        unsheared, in the page's own unit. */
    static void cropWindowRanges(const SdrGrafCropChange& rChange, basegfx::B2DRange& rBefore,
                                 basegfx::B2DRange& rAfter);

    /** Applies such a change: moves the window and sets the crop values so that the graphic
        stays where it was and only the window changes. False where the picture shows no
        graphic to crop. */
    bool applyCropChange(const SdrGrafCropChange& rChange);
    SAL_DLLPRIVATE void SetMirrored( bool _bMirrored );

    virtual bool shouldKeepAspectRatio() const override { return true; }

    /// True for a QR code, which is square.
    virtual bool hasFixedAspectRatio() const override;

    // Access to GrafAnimationAllowed flag
    SAL_DLLPRIVATE void SetGrafAnimationAllowed(bool bNew);

    SAL_DLLPRIVATE cpo::uno::Reference< css::io::XInputStream > getInputStream() const;

    // #i103116# FullDrag support
    SAL_DLLPRIVATE virtual rtl::Reference<SdrObject> getFullDragClone() const override;

    // add handles for crop mode when selected
    SAL_DLLPRIVATE virtual void addCropHandles(SdrHdlList& rTarget) const override;

    // Signature Line
    void setIsSignatureLine(bool bIsSignatureLine) { mbIsSignatureLine = bIsSignatureLine; }
    bool isSignatureLine() const { return mbIsSignatureLine; }

    void setSignatureLineId(const OUString& rSignatureLineId)
    {
        maSignatureLineId = rSignatureLineId;
    }

    const OUString& getSignatureLineId() const { return maSignatureLineId; }

    void setSignatureLineSuggestedSignerName(const OUString& rSuggestedSignerName)
    {
        maSignatureLineSuggestedSignerName = rSuggestedSignerName;
    }

    const OUString& getSignatureLineSuggestedSignerName() const
    {
        return maSignatureLineSuggestedSignerName;
    }

    void setSignatureLineSuggestedSignerTitle(const OUString& rSuggestedSignerTitle)
    {
        maSignatureLineSuggestedSignerTitle = rSuggestedSignerTitle;
    }

    const OUString& getSignatureLineSuggestedSignerTitle() const
    {
        return maSignatureLineSuggestedSignerTitle;
    }

    void setSignatureLineSuggestedSignerEmail(const OUString& rSuggestedSignerEmail)
    {
        maSignatureLineSuggestedSignerEmail = rSuggestedSignerEmail;
    }
    const OUString& getSignatureLineSuggestedSignerEmail() const
    {
        return maSignatureLineSuggestedSignerEmail;
    }

    void setSignatureLineSigningInstructions(const OUString& rSigningInstructions)
    {
        maSignatureLineSigningInstructions = rSigningInstructions;
    }

    const OUString& getSignatureLineSigningInstructions() const
    {
        return maSignatureLineSigningInstructions;
    }

    void setSignatureLineShowSignDate(bool bIsSignatureLineShowSignDate)
    {
        mbIsSignatureLineShowSignDate = bIsSignatureLineShowSignDate;
    }

    bool isSignatureLineShowSignDate() const { return mbIsSignatureLineShowSignDate; }

    void setSignatureLineCanAddComment(bool bIsSignatureCanAddComment)
    {
        mbIsSignatureLineCanAddComment = bIsSignatureCanAddComment;
    }

    bool isSignatureLineCanAddComment() const { return mbIsSignatureLineCanAddComment; }

    cpo::uno::Reference<css::graphic::XGraphic> const & getSignatureLineUnsignedGraphic() const
    {
        return mpSignatureLineUnsignedGraphic;
    }

    void setSignatureLineUnsignedGraphic(const cpo::uno::Reference<css::graphic::XGraphic>& rGraphic)
    {
        mpSignatureLineUnsignedGraphic = rGraphic;
    }

    bool isSignatureLineSigned() const { return mbSignatureLineIsSigned; }

    void setSignatureLineIsSigned(bool bIsSigned) { mbSignatureLineIsSigned = bIsSigned; }

    // Qr Code
    void setQrCode(css::drawing::BarCode& rBarCode)
    {
        mpBarCode = std::make_unique<css::drawing::BarCode>(rBarCode);
    }

    css::drawing::BarCode* getQrCode() const
    {
        return mpBarCode.get();
    }

    /// Menu label for editing the code of this image, with a mnemonic: "Edit QR Code..." for
    /// type 0, "Edit Barcode..." for type 1 and "Edit..." for any other type. Empty when the
    /// image has no code.
    OUString getQrCodeEditLabel() const;
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
