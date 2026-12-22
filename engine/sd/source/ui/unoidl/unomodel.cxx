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

#include <algorithm>
#include <iterator>
#include <memory>
#include <optional>
#include <set>

#include <com/sun/star/presentation/XPresentation.hpp>

#include <com/sun/star/drawing/FillStyle.hpp>
#include <com/sun/star/drawing/LineStyle.hpp>
#include <com/sun/star/lang/DisposedException.hpp>
#include <com/sun/star/lang/IndexOutOfBoundsException.hpp>
#include <com/sun/star/lang/ServiceNotRegisteredException.hpp>
#include <com/sun/star/lang/Locale.hpp>
#include <com/sun/star/awt/FontSlant.hpp>
#include <com/sun/star/awt/FontUnderline.hpp>
#include <com/sun/star/awt/XDevice.hpp>
#include <com/sun/star/document/IndexedPropertyValues.hpp>
#include <com/sun/star/document/XDocumentProperties.hpp>
#include <com/sun/star/beans/PropertyAttribute.hpp>
#include <com/sun/star/util/XTheme.hpp>
#include <com/sun/star/animations/AnimationFill.hpp>
#include <com/sun/star/animations/AnimationRestart.hpp>
#include <com/sun/star/animations/AnimationEndSync.hpp>
#include <com/sun/star/animations/AnimationCalcMode.hpp>
#include <com/sun/star/animations/AnimationAdditiveMode.hpp>
#include <com/sun/star/animations/AnimationNodeType.hpp>
#include <com/sun/star/animations/AnimationTransformType.hpp>
#include <com/sun/star/animations/AnimationColorSpace.hpp>
#include <com/sun/star/animations/Event.hpp>
#include <com/sun/star/animations/EventTrigger.hpp>
#include <com/sun/star/animations/Timing.hpp>
#include <com/sun/star/animations/TransitionType.hpp>
#include <com/sun/star/animations/TransitionSubType.hpp>
#include <com/sun/star/animations/ValuePair.hpp>
#include <com/sun/star/animations/XAnimate.hpp>
#include <com/sun/star/animations/XAnimateMotion.hpp>
#include <com/sun/star/animations/XAnimateColor.hpp>
#include <com/sun/star/animations/XAnimateTransform.hpp>
#include <com/sun/star/animations/XCommand.hpp>
#include <com/sun/star/animations/XIterateContainer.hpp>
#include <com/sun/star/animations/XTimeContainer.hpp>
#include <com/sun/star/animations/XTransitionFilter.hpp>
#include <com/sun/star/presentation/EffectCommands.hpp>
#include <com/sun/star/presentation/EffectNodeType.hpp>
#include <com/sun/star/presentation/EffectPresetClass.hpp>
#include <com/sun/star/presentation/ParagraphTarget.hpp>
#include <com/sun/star/presentation/ShapeAnimationSubType.hpp>
#include <com/sun/star/presentation/TextAnimationType.hpp>


#include <com/sun/star/embed/Aspects.hpp>
#include <com/sun/star/embed/ElementModes.hpp>
#include <com/sun/star/embed/StorageFactory.hpp>
#include <com/sun/star/embed/StorageFormats.hpp>
#include <com/sun/star/embed/XHierarchicalStorageAccess.hpp>
#include <com/sun/star/io/XInputStream.hpp>
#include <com/sun/star/io/XStream.hpp>
#include <cpo/uno/Sequence.hxx>

#include <animations/animationnodehelper.hxx>

#include <officecfg/Office/Common.hxx>
#include <officecfg/Office/Impress.hxx>
#include <comphelper/base64.hxx>
#include <comphelper/dispatchcommand.hxx>
#include <comphelper/indexedpropertyvalues.hxx>
#include <comphelper/kit.hxx>
#include <comphelper/propertysequence.hxx>
#include <comphelper/propertyvalue.hxx>
#include <comphelper/scopeguard.hxx>
#include <comphelper/sequence.hxx>
#include <comphelper/servicehelper.hxx>
#include <cppuhelper/supportsservice.hxx>
#include <comphelper/processfactory.hxx>
#include <comphelper/profilezone.hxx>
#include <avmedia/mediaitem.hxx>
#include <comphelper/mediamimetype.hxx>
#include <comphelper/storagehelper.hxx>
#include <SdSoundLink.hxx>
#include <com/sun/star/io/XInputStream.hpp>

#include <sal/log.hxx>
#include <editeng/unofield.hxx>
#include <notifydocumentevent.hxx>
#include <tpaction.hxx>
#include <unomodel.hxx>
#include <sdhtmlfilter.hxx>
#include "unopool.hxx"
#include <sfx2/kit/ParsedCommand.hxx>
#include <sfx2/kit/helper.hxx>
#include <sfx2/dispatch.hxx>
#include <sfx2/event.hxx>
#include <sfx2/viewfrm.hxx>
#include <sfx2/msg.hxx>
#include <sfx2/msgpool.hxx>
#include <sfx2/viewsh.hxx>
#include <svl/style.hxx>
#include <svl/cryptosign.hxx>
#include <vcl/svapp.hxx>
#include <vcl/unohelp.hxx>
#include <rtl/strbuf.hxx>
#include <Outliner.hxx>
#include <COKit/COKit.hxx>

#include <editeng/UnoForbiddenCharsTable.hxx>
#include <svx/svdoutl.hxx>
#include <o3tl/any.hxx>
#include <o3tl/safeint.hxx>
#include <o3tl/string_view.hxx>
#include <o3tl/test_info.hxx>
#include <o3tl/unit_conversion.hxx>
#include <svx/ShapeLook.hxx>
#include <svx/UnoNamespaceMap.hxx>
#include <svx/svdlayer.hxx>
#include <svx/svdsob.hxx>
#include <svx/svdundo.hxx>
#include <svx/svdomedia.hxx>
#include <svx/svdomeas.hxx>
#include <svx/svdoedge.hxx>
#include <svx/svdocapt.hxx>
#include <svx/sxcecitm.hxx>
#include <svx/sxcgitm.hxx>
#include <svx/sxcllitm.hxx>
#include <svx/sxctitm.hxx>
#include <svx/sxekitm.hxx>
#include <svx/sxelditm.hxx>
#include <svx/sxenditm.hxx>
#include <svx/sdmetitm.hxx>
#include <svx/compatflags.hxx>
#include <svx/svdglue.hxx>
#include <svx/svdograf.hxx>
#include <svx/sdgcpitm.hxx>
#include <svx/svditer.hxx>
#include <svx/seclabel/SecLabelStore.hxx>
#include <svx/unoapi.hxx>
#include <svx/svdopage.hxx>
#include <svx/svdtext.hxx>
#include <svx/svdopath.hxx>
#include <svx/svdoashp.hxx>
#include <svx/svdhdl.hxx>
#include <svtools/colorcfg.hxx>
#include <basegfx/polygon/b2dpolygontools.hxx>
#include <drawinglayer/primitive2d/PolygonHairlinePrimitive2D.hxx>
#include <svx/sxmbritm.hxx>
#include <svx/sxmlhitm.hxx>
#include <svx/sxmtfitm.hxx>
#include <svx/sxmtpitm.hxx>
#include <svx/sxmtritm.hxx>
#include <svx/xlnwtit.hxx>
#include <svx/xfillit0.hxx>
#include <svx/xflclit.hxx>
#include <svx/xlineit0.hxx>
#include <svx/xlnclit.hxx>
#include <svl/eitem.hxx>
#include <unotools/syslocale.hxx>
#include <unotools/localedatawrapper.hxx>
#include <drawinglayer/primitive2d/pagepreviewprimitive2d.hxx>
#include <svx/unofill.hxx>
#include <svx/sdrpagewindow.hxx>
#include <svx/sdrpaintwindow.hxx>
#include <editeng/fontitem.hxx>
#include <toolkit/awt/vclxdevice.hxx>
#include <svx/svdetc.hxx>
#include <svx/svdpool.hxx>
#include <svx/svdpagv.hxx>
#include <svx/svdedxv.hxx>
#include <svtools/unoimap.hxx>
#include <svx/unoshape.hxx>
#include <svx/insertfilehelper.hxx>
#include <editeng/unonrule.hxx>
#include <editeng/editobj.hxx>
#include <editeng/outlobj.hxx>
#include <PlaceholderDecoration.hxx>
#include <editeng/eeitem.hxx>
#include <i18nlangtag/languagetag.hxx>
#include <unotools/datetime.hxx>
#include <unotools/docinfohelper.hxx>
#include <tools/datetimeutils.hxx>
#include <sax/tools/converter.hxx>
#include <xmloff/autolayout.hxx>
#include <xmloff/xmltoken.hxx>
#include <rtl/math.hxx>
#include <tools/helpers.hxx>
#include <iomanip>
#include <tools/json_writer.hxx>
#include <TransitionPreset.hxx>

// Support creation of GraphicStorageHandler and EmbeddedObjectResolver
#include <svx/xmleohlp.hxx>
#include <xmloff/xmlgrhlp.hxx>
#include <DesignTemplates.hxx>
#include <DrawDocShell.hxx>
#include <ViewShellBase.hxx>
#include "UnoDocumentSettings.hxx"

#include <A11yObjectName.hxx>
#include <Annotation.hxx>
#include <CustomAnimationEffect.hxx>
#include <CustomAnimationPreset.hxx>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>
#include <com/sun/star/frame/XStorable.hpp>
#include <drawdoc.hxx>
#include <SlideSectionManager.hxx>
#include <UndoSlideSection.hxx>
#include <sdmod.hxx>
#include <sdresid.hxx>
#include <sdpage.hxx>
#include <anminfo.hxx>

#include <strings.hrc>
#include <strings.hxx>
#include <unolayer.hxx>
#include <unopage.hxx>
#include "unocpres.hxx"
#include "unoobj.hxx"
#include <stlpool.hxx>
#include "unopback.hxx"
#include <unokywds.hxx>

#include <FrameView.hxx>
#include <ClientView.hxx>
#include <DrawViewShell.hxx>
#include <futext.hxx>
#include <ViewShell.hxx>
#include <View.hxx>
#include <Window.hxx>
#include <optsitem.hxx>
#include <SlideLink.hxx>
#include <SlideContentHash.hxx>
#include <SlideLinkManager.hxx>
#include <SlideshowLayerRenderer.hxx>

#include <vcl/pdfextoutdevdata.hxx>
#include <vcl/pdf/PDFNote.hxx>

#include <com/sun/star/presentation/AnimationSpeed.hpp>
#include <com/sun/star/presentation/ClickAction.hpp>
#include <svx/sdr/contact/viewobjectcontact.hxx>
#include <svx/sdr/contact/viewcontact.hxx>
#include <svx/sdr/contact/displayinfo.hxx>

#include <com/sun/star/office/XAnnotation.hpp>
#include <com/sun/star/office/XAnnotationAccess.hpp>
#include <com/sun/star/office/XAnnotationEnumeration.hpp>
#include <com/sun/star/geometry/RealPoint2D.hpp>
#include <com/sun/star/util/DateTime.hpp>

#include <drawinglayer/primitive2d/backgroundcolorprimitive2d.hxx>
#include <drawinglayer/primitive2d/structuretagprimitive2d.hxx>
#include <drawinglayer/processor2d/Primitive2dJsonProcessor.hxx>
#include <drawinglayer/processor2d/baseprocessor2d.hxx>
#include <drawinglayer/processor2d/processor2dtools.hxx>
#include <drawinglayer/geometry/viewinformation2d.hxx>
#include <svx/VectorObjectContent.hxx>
#include <svx/svdoole2.hxx>
#include <Client.hxx>
#include <basegfx/matrix/b2dhommatrixtools.hxx>
#include <basegfx/polygon/b2dpolypolygontools.hxx>
#include <basegfx/numeric/ftools.hxx>
#include <vcl/canvastools.hxx>
#include <basegfx/polygon/b2dpolygon.hxx>
#include <basegfx/polygon/b2dpolypolygon.hxx>
#include <basegfx/vector/b2enums.hxx>
#include <vcl/graph.hxx>
#include <vcl/GraphicAttributes.hxx>
#include <unordered_map>
#include <unordered_set>

#include <sfx2/kit/componenthelpers.hxx>
#include <sfx2/kit/ControlHandler.hxx>
#include <tools/gen.hxx>
#include <tools/debug.hxx>
#include <tools/urlobj.hxx>
#include <comphelper/diagnose_ex.hxx>
#include <tools/UnitConversion.hxx>
#include <svx/ColorSets.hxx>
#include <docmodel/theme/Theme.hxx>

#include <frozen/bits/defines.h>
#include <frozen/bits/elsa_std.h>
#include <frozen/unordered_map.h>
#include <SlideSorter.hxx>
#include <SlideSorterViewShell.hxx>
#include <controller/SlideSorterController.hxx>
#include <controller/SlsPageSelector.hxx>

#include <app.hrc>
#include <svx/svxids.hrc>
#include <slideshow.hxx>

using namespace ::cppu;
using namespace ::com::sun::star;
using namespace ::sd;
using namespace ::cpo;
using namespace ::cpo::uno;

namespace
{
/// Whether this product wrote the file that rModel was read from, going by the generator the
/// file names. The generator starts with the name of the product, up to the first slash.
bool isLastWrittenByThisProduct(SfxBaseModel& rModel)
{
    const uno::Reference<document::XDocumentProperties> xProperties
        = rModel.getDocumentProperties();
    if (!xProperties.is())
        return false;

    const OUString aOwnGenerator = utl::DocInfoHelper::GetGeneratorString();
    const OUString aFileGenerator = xProperties->getGenerator();
    const std::u16string_view aProduct = o3tl::getToken(aOwnGenerator, 0, '/');
    return !aProduct.empty() && o3tl::getToken(aFileGenerator, 0, '/') == aProduct;
}

const TranslateId aTypeResIds[SdLinkTargetType::Count] =
{
    STR_SD_PAGE,            // SdLinkTargetType::Page
    STR_NOTES_MODE,         // SdLinkTargetType::Notes
    STR_HANDOUT,            // SdLinkTargetType::Handout
    STR_MASTERPAGE_NAME,    // SdLinkTargetType::MasterPage
};

const TranslateId aClickActionResIds[] =
{
    STR_CLICK_ACTION_NONE,             // ClickAction_NONE
    STR_CLICK_ACTION_PREVPAGE,         // ClickAction_PREVPAGE
    STR_CLICK_ACTION_NEXTPAGE,         // ClickAction_NEXTPAGE
    STR_CLICK_ACTION_FIRSTPAGE,        // ClickAction_FIRSTPAGE
    STR_CLICK_ACTION_LASTPAGE,         // ClickAction_LASTPAGE
    STR_CLICK_ACTION_BOOKMARK,         // ClickAction_BOOKMARK
    STR_CLICK_ACTION_DOCUMENT,         // ClickAction_DOCUMENT
    STR_CLICK_ACTION_INVISIBLE,        // ClickAction_INVISIBLE
    STR_CLICK_ACTION_SOUND,            // ClickAction_SOUND
    STR_CLICK_ACTION_VERB,             // ClickAction_VERB
    STR_CLICK_ACTION_VANISH,           // ClickAction_VANISH
    STR_CLICK_ACTION_PROGRAM,          // ClickAction_PROGRAM
    STR_CLICK_ACTION_MACRO,            // ClickAction_MACRO
    STR_CLICK_ACTION_STOPPRESENTATION, // ClickAction_STOPPRESENTATION
};

static_assert(SAL_N_ELEMENTS(aClickActionResIds)
              == static_cast<size_t>(presentation::ClickAction_STOPPRESENTATION) + 1,
              "aClickActionResIds is missing an entry for a presentation::ClickAction value");
}

TranslateId SdTPAction::GetClickActionSdResId( presentation::ClickAction eCA )
{
    auto nIndex = static_cast<size_t>(eCA);
    assert(nIndex < SAL_N_ELEMENTS(aClickActionResIds) && "ClickAction out of range");
    return aClickActionResIds[nIndex];
}

class SdUnoForbiddenCharsTable : public SvxUnoForbiddenCharsTable,
                                 public SfxListener
{
public:
    explicit SdUnoForbiddenCharsTable(SdrModel* pModel);
    virtual ~SdUnoForbiddenCharsTable() override;

    // SfxListener
    virtual void Notify( SfxBroadcaster& rBC, const SfxHint& rHint ) noexcept override;
protected:
    virtual void onChange() override;

private:
    SdrModel*   mpModel;
};

namespace {

class SlideBackgroundInfo
{
public:
    SlideBackgroundInfo(const uno::Reference<drawing::XDrawPage>& xDrawPage,
                        const uno::Reference<drawing::XDrawPage>& xMasterPage);
    bool slideHasOwnBackground() const { return mbIsCustom; }
    bool hasBackground() const { return bHasBackground; }
    bool isSolidColor() const { return mbIsSolidColor; }
    ::Color getFillColor() const;
    sal_Int32 getFillTransparency() const;
    OString getFillColorAsRGBA() const;
private:
    bool getFillStyleImpl(const uno::Reference<drawing::XDrawPage>& xDrawPage);
private:
    uno::Reference<beans::XPropertySet> mxBackground;
    bool mbIsCustom;
    bool bHasBackground;
    bool mbIsSolidColor;
    drawing::FillStyle maFillStyle;
};

SlideBackgroundInfo::SlideBackgroundInfo(
        const uno::Reference<drawing::XDrawPage>& xDrawPage,
        const uno::Reference<drawing::XDrawPage>& xMasterPage)
    : mbIsCustom(false)
    , bHasBackground(false)
    , mbIsSolidColor(false)
    , maFillStyle(drawing::FillStyle_NONE)
{
    mbIsCustom = getFillStyleImpl(xDrawPage);
    bHasBackground = mbIsCustom;
    if (!bHasBackground)
    {
        bHasBackground = getFillStyleImpl(xMasterPage);
    }
    if (bHasBackground)
    {
        if (maFillStyle == drawing::FillStyle_SOLID)
        {
            OUString sGradientName;
            mxBackground->getPropertyValue(u"FillTransparenceGradientName"_ustr) >>= sGradientName;
            if (sGradientName.isEmpty())
            {
                mbIsSolidColor = true;
            }
        }
    }
}

sal_Int32 SlideBackgroundInfo::getFillTransparency() const
{
    if (!mxBackground.is())
        return 0;
    sal_Int32 nFillTransparency = 0;
    mxBackground->getPropertyValue(u"FillTransparence"_ustr) >>= nFillTransparency;
    return nFillTransparency;
}

::Color SlideBackgroundInfo::getFillColor() const
{
    if (!mxBackground.is())
        return {};
    if (sal_Int32 nFillColor; mxBackground->getPropertyValue(u"FillColor"_ustr) >>= nFillColor)
    {
        return ::Color(ColorTransparency, nFillColor & 0xffffff);
    }
    return {};
}

OString SlideBackgroundInfo::getFillColorAsRGBA() const
{
    ::Color aColor = getFillColor();
    OString sColor = aColor.AsRGBHEXString().toUtf8();
    sal_uInt32 nAlpha = std::round((100 - getFillTransparency()) * 255 / 100.0);
    std::stringstream ss;
    ss << std::hex << std::uppercase << std::setfill ('0') << std::setw(2) << nAlpha;
    sColor += ss.str().c_str();
    return sColor;
}

bool SlideBackgroundInfo::getFillStyleImpl(const uno::Reference<drawing::XDrawPage>& xDrawPage)
{
    if( xDrawPage.is() )
    {
        uno::Reference< beans::XPropertySet > xPropSet( xDrawPage, uno::UNO_QUERY );
        if( xPropSet.is() )
        {
            uno::Reference< beans::XPropertySet > xBackground;
            if (xPropSet->getPropertySetInfo()->hasPropertyByName(u"Background"_ustr))
                xPropSet->getPropertyValue( u"Background"_ustr ) >>= xBackground;
            if( xBackground.is() )
            {
                drawing::FillStyle aFillStyle;
                if( xBackground->getPropertyValue( u"FillStyle"_ustr ) >>= aFillStyle )
                {
                    maFillStyle = aFillStyle;
                    if (aFillStyle != drawing::FillStyle_NONE)
                    {
                        mxBackground = std::move(xBackground);
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

using namespace ::css::animations;
using namespace ::css::beans;
using namespace ::css::container;
using namespace ::xmloff::token;
using namespace ::css::presentation;

template <typename T, std::size_t N>
constexpr auto mapEnumToString(std::pair<T, std::string_view> const (&items)[N])
{
    return frozen::make_unordered_map<T, std::string_view, N>(items);
}

constexpr auto constTransitionTypeToString = mapEnumToString<sal_Int16>({
    { animations::TransitionType::BARWIPE, "BarWipe" }, // Wipe
    { animations::TransitionType::PINWHEELWIPE, "PineWheelWipe" }, // Wheel
    { animations::TransitionType::SLIDEWIPE, "SlideWipe" }, // Cover, Uncover
    { animations::TransitionType::RANDOMBARWIPE, "RandomBarWipe" }, // Bars
    { animations::TransitionType::CHECKERBOARDWIPE, "CheckerBoardWipe" }, // Checkers
    { animations::TransitionType::FOURBOXWIPE, "FourBoxWipe" }, // Shape
    { animations::TransitionType::IRISWIPE, "IrisWipe" }, // Box
    { animations::TransitionType::FANWIPE, "FanWipe" }, // Wedge
    { animations::TransitionType::BLINDSWIPE, "BlindWipe"}, // Venetian
    { animations::TransitionType::FADE, "Fade"},
    { animations::TransitionType::DISSOLVE, "Dissolve"},
    { animations::TransitionType::PUSHWIPE, "PushWipe"}, // Comb
    { animations::TransitionType::ELLIPSEWIPE, "EllipseWipe"}, // Shape
    { animations::TransitionType::BARNDOORWIPE, "BarnDoorWipe"}, // Split
    { animations::TransitionType::WATERFALLWIPE, "WaterfallWipe"}, // Diagonal
    { animations::TransitionType::MISCSHAPEWIPE, "MiscShapeWipe"},
    { animations::TransitionType::ZOOM, "Zoom"}
});

constexpr auto constTransitionSubTypeToString = mapEnumToString<sal_Int16>({
    { animations::TransitionSubType::LEFTTORIGHT, "LeftToRight" },
    { animations::TransitionSubType::TOPTOBOTTOM, "TopToBottom" },
    { animations::TransitionSubType::EIGHTBLADE, "8Blade" },
    { animations::TransitionSubType::FOURBLADE, "4Blade" },
    { animations::TransitionSubType::THREEBLADE, "3Blade" },
    { animations::TransitionSubType::TWOBLADEVERTICAL, "2BladeVertical" },
    { animations::TransitionSubType::ONEBLADE, "1Blade" },
    { animations::TransitionSubType::FROMTOPLEFT, "FromTopLeft" },
    { animations::TransitionSubType::FROMTOPRIGHT, "FromTopRight"},
    { animations::TransitionSubType::FROMBOTTOMLEFT, "FromBottomLeft"},
    { animations::TransitionSubType::FROMBOTTOMRIGHT, "FromBottomRight"},
    { animations::TransitionSubType::VERTICAL, "Vertical"},
    { animations::TransitionSubType::HORIZONTAL, "Horizontal"},
    { animations::TransitionSubType::DOWN, "Down"},
    { animations::TransitionSubType::ACROSS, "Across"},
    { animations::TransitionSubType::CORNERSOUT, "CornersOut"},
    { animations::TransitionSubType::DIAMOND, "Diamond"},
    { animations::TransitionSubType::CIRCLE, "Circle"},
    { animations::TransitionSubType::RECTANGLE, "Rectangle"},
    { animations::TransitionSubType::CENTERTOP, "CenterTop"},
    { animations::TransitionSubType::CROSSFADE, "CrossFade"},
    { animations::TransitionSubType::FADEOVERCOLOR, "FadeOverColor"},
    { animations::TransitionSubType::FROMLEFT, "FromLeft"},
    { animations::TransitionSubType::FROMRIGHT, "FromRight"},
    { animations::TransitionSubType::FROMTOP, "FromTop"},
    { animations::TransitionSubType::HORIZONTALLEFT, "HorizontalLeft"},
    { animations::TransitionSubType::HORIZONTALRIGHT, "HorizontalRight"},
    { animations::TransitionSubType::COMBVERTICAL, "CombVertical"},
    { animations::TransitionSubType::COMBHORIZONTAL, "CombHorizontal"},
    { animations::TransitionSubType::TOPLEFT, "TopLeft"},
    { animations::TransitionSubType::TOPRIGHT, "TopRight"},
    { animations::TransitionSubType::BOTTOMRIGHT, "BottomRight"},
    { animations::TransitionSubType::BOTTOMLEFT, "BottomLeft"},
    { animations::TransitionSubType::TOPCENTER, "TopCenter"},
    { animations::TransitionSubType::RIGHTCENTER, "RightCenter"},
    { animations::TransitionSubType::BOTTOMCENTER, "BottomCenter"},
    { animations::TransitionSubType::FANOUTHORIZONTAL, "FanOutHorizontal"},
    { animations::TransitionSubType::CORNERSIN, "CornersIn"},
    { animations::TransitionSubType::HEART, "Heart"},
    { animations::TransitionSubType::ROTATEIN, "RotateIn"},
    { animations::TransitionSubType::AIRPLANE, "Airplane"},
    { animations::TransitionSubType::MORPH, "Morph"},
    { animations::TransitionSubType::MORPHBYWORD, "MorphByWord"},
    { animations::TransitionSubType::MORPHBYCHARACTER, "MorphByCharacter"},
    { animations::TransitionSubType::DRAPE, "Drape"},
    { animations::TransitionSubType::CURTAINS, "Curtains"}
});

constexpr auto constAnimationNodeTypeToString = mapEnumToString<sal_Int16>({
    { AnimationNodeType::ANIMATE, "Animate" },
    { AnimationNodeType::ANIMATECOLOR, "AnimateColor" },
    { AnimationNodeType::ANIMATEMOTION, "AnimateMotion" },
    { AnimationNodeType::ANIMATEPHYSICS, "Animate" },
    { AnimationNodeType::ANIMATETRANSFORM, "AnimateTransform" },
    { AnimationNodeType::AUDIO, "Audio" },
    { AnimationNodeType::COMMAND, "Command" },
    { AnimationNodeType::CUSTOM, "Custom" },
    { AnimationNodeType::ITERATE, "Iterate" },
    { AnimationNodeType::PAR, "Par" },
    { AnimationNodeType::SEQ, "Seq" },
    { AnimationNodeType::SET, "Set" },
    { AnimationNodeType::TRANSITIONFILTER, "TransitionFilter" },
});

constexpr auto constCommandToString = mapEnumToString<sal_Int16>({
    { EffectCommands::CUSTOM, "Custom" },
    { EffectCommands::VERB, "Verb" },
    { EffectCommands::PLAY, "Play" },
    { EffectCommands::TOGGLEPAUSE, "TogglePause" },
    { EffectCommands::STOP, "Stop" },
    { EffectCommands::STOPAUDIO, "StopAudio" },
});

constexpr auto constFillToString = mapEnumToString<sal_Int16>({
    { AnimationFill::DEFAULT, "Default" },
    { AnimationFill::REMOVE, "Remove" },
    { AnimationFill::FREEZE, "Freeze" },
    { AnimationFill::HOLD, "Hold" },
    { AnimationFill::TRANSITION, "Transition" },
    { AnimationFill::AUTO, "Auto" },
});

constexpr auto constRestartToString = mapEnumToString<sal_Int16>({
    { AnimationRestart::DEFAULT, "Default" },
    { AnimationRestart::ALWAYS, "Always" },
    { AnimationRestart::WHEN_NOT_ACTIVE, "WhenNotActive" },
    { AnimationRestart::NEVER, "Never" },
});

constexpr auto constEndSyncToString = mapEnumToString<sal_Int16>({
    { AnimationEndSync::FIRST, "First" },
    { AnimationEndSync::LAST, "Last" },
    { AnimationEndSync::ALL, "All" },
    { AnimationEndSync::MEDIA, "Media" },
});

constexpr auto constCalcModeToString = mapEnumToString<sal_Int16>({
    { AnimationCalcMode::DISCRETE, "Discrete" },
    { AnimationCalcMode::LINEAR, "Linear" },
    { AnimationCalcMode::PACED, "Paced" },
    { AnimationCalcMode::SPLINE, "Spline" },
});

constexpr auto constAdditiveModeToString = mapEnumToString<sal_Int16>({
    { AnimationAdditiveMode::BASE, "Base" },
    { AnimationAdditiveMode::SUM, "Sum" },
    { AnimationAdditiveMode::REPLACE, "Replace" },
    { AnimationAdditiveMode::MULTIPLY, "Multiply" },
    { AnimationAdditiveMode::NONE, "None" },
});

constexpr auto constEffectPresetClassToString = mapEnumToString<sal_Int16>({
    { EffectPresetClass::CUSTOM, "Custom" },
    { EffectPresetClass::ENTRANCE, "Entrance" },
    { EffectPresetClass::EXIT, "Exit" },
    { EffectPresetClass::EMPHASIS, "Emphasis" },
    { EffectPresetClass::MOTIONPATH, "MotionPath" },
    { EffectPresetClass::OLEACTION, "OleAction" },
    { EffectPresetClass::MEDIACALL, "MediaCall" },
});

constexpr auto constEffectNodeTypeToString = mapEnumToString<sal_Int16>({
    { EffectNodeType::DEFAULT, "Default" },
    { EffectNodeType::ON_CLICK, "OnClick" },
    { EffectNodeType::WITH_PREVIOUS, "WithPrevious" },
    { EffectNodeType::AFTER_PREVIOUS, "AfterPrevious" },
    { EffectNodeType::MAIN_SEQUENCE, "MainSequence" },
    { EffectNodeType::TIMING_ROOT, "TimingRoot" },
    { EffectNodeType::INTERACTIVE_SEQUENCE, "InteractiveSequence" },
});

constexpr auto constEventTriggerToString = mapEnumToString<sal_Int16>({
    { EventTrigger::BEGIN_EVENT, "BeginEvent" },
    { EventTrigger::END_EVENT, "EndEvent" },
    { EventTrigger::NONE, "None" },
    { EventTrigger::ON_BEGIN, "OnBegin" },
    { EventTrigger::ON_CLICK, "OnClick" },
    { EventTrigger::ON_DBL_CLICK, "OnDblClick" },
    { EventTrigger::ON_END, "OnEnd" },
    { EventTrigger::ON_MOUSE_ENTER, "OnMouseEnter" },
    { EventTrigger::ON_MOUSE_LEAVE, "OnMouseLeave" },
    { EventTrigger::ON_NEXT, "OnNext" },
    { EventTrigger::ON_PREV, "OnPrev" },
    { EventTrigger::ON_STOP_AUDIO, "OnStopAudio" },
    { EventTrigger::REPEAT, "Repeat" },
});

constexpr auto constTimingToString = mapEnumToString<Timing>({
    { Timing_INDEFINITE, "indefinite" },
    { Timing_MEDIA, "media" },
});

constexpr auto constTransformTypeToString = mapEnumToString<sal_Int16>({
    { AnimationTransformType::TRANSLATE, "Translate" },
    { AnimationTransformType::SCALE, "Scale" },
    { AnimationTransformType::ROTATE, "Rotate" },
    { AnimationTransformType::SKEWX, "SkewX" },
    { AnimationTransformType::SKEWY, "SkewY" },
});

constexpr auto constSubItemToString = mapEnumToString<sal_Int16>({
    { ShapeAnimationSubType::AS_WHOLE, "AsWhole" },
    { ShapeAnimationSubType::ONLY_BACKGROUND, "OnlyBackground" },
    { ShapeAnimationSubType::ONLY_TEXT, "OnlyText" },
});

constexpr auto constIterateTypeToString = mapEnumToString<sal_Int16>({
    { TextAnimationType::BY_PARAGRAPH, "ByParagraph" },
    { TextAnimationType::BY_WORD, "ByWord" },
    { TextAnimationType::BY_LETTER, "ByLetter" },
});

constexpr auto constFillStyleToString = mapEnumToString<drawing::FillStyle>({
    { drawing::FillStyle_NONE, "None" },
    { drawing::FillStyle_SOLID, "Solid" },
    { drawing::FillStyle_BITMAP, "Bitmap" },
    { drawing::FillStyle_GRADIENT, "Gradient" },
    { drawing::FillStyle_HATCH, "Hatch" },
});

constexpr auto constLineStyleToString = mapEnumToString<drawing::LineStyle>({
    { drawing::LineStyle_NONE, "None" },
    { drawing::LineStyle_SOLID, "Solid" },
    { drawing::LineStyle_DASH, "Dash" },
});


constexpr auto constAttributeNameToXMLEnum
    = frozen::make_unordered_map<std::string_view, XMLTokenEnum>({
        { "X", XML_X },
        { "Y", XML_Y },
        { "Width", XML_WIDTH },
        { "Height", XML_HEIGHT },
        { "Rotate", XML_ROTATE },
        { "SkewX", XML_SKEWX },
        { "FillColor", XML_FILL_COLOR },
        { "FillStyle", XML_FILL },
        { "LineColor", XML_STROKE_COLOR },
        { "LineStyle",XML_STROKE  },
        { "CharColor", XML_COLOR },
        { "CharRotation", XML_TEXT_ROTATION_ANGLE },
        { "CharWeight", XML_FONT_WEIGHT },
        { "CharUnderline", XML_TEXT_UNDERLINE },
        { "CharFontName", XML_FONT_FAMILY },
        { "CharHeight", XML_FONT_SIZE },
        { "CharPosture", XML_FONT_STYLE },
        { "Visibility", XML_VISIBILITY },
        { "Opacity", XML_OPACITY },
        { "DimColor", XML_DIM },
});

class AnimationsExporter
{
public:
    AnimationsExporter(::tools::JsonWriter& rWriter,
                       const Reference<drawing::XDrawPage>& xDrawPage, bool bAllyState);
    void exportAnimations();
    void exportTriggers() const;
    [[nodiscard]] bool hasEffects() const { return mbHasEffects; }

private:
    void exportNode(const Reference<XAnimationNode>& xNode);
    void exportNodeImpl(const Reference<XAnimationNode>& xNode);
    void exportContainer(const Reference<XTimeContainer>& xContainer);

    void exportAnimate(const Reference<XAnimate>& xAnimate);
    void exportCommand(const Reference<XCommand>& xCommand);
    void exportTarget(const Any& rTarget);

    void convertValue(XMLTokenEnum eAttributeName, OStringBuffer& sTmp, const Any& rValue) const;
    void convertTiming(OStringBuffer& sTmp, const Any& rValue);

    void appendTrigger(const cpo::uno::Any& rTarget, const OString& rTriggerHash);
    void exportTriggersImpl(const uno::Reference<drawing::XShapes>& xShapes) const;

private:
    ::tools::JsonWriter& mrWriter;
    Reference<drawing::XDrawPage> mxDrawPage;
    Reference<XPropertySet> mxPageProps;
    Reference<XAnimationNode> mxRootNode;
    bool mbHasEffects;
    bool mbAllyState;
    std::unordered_map<SdrObject*, OString> maEventTriggerSet;
};

AnimationsExporter::AnimationsExporter(::tools::JsonWriter& rWriter,
                                       const Reference<drawing::XDrawPage>& xDrawPage,
                                       bool bAllyState)
    : mrWriter(rWriter)
    , mxDrawPage(xDrawPage)
    , mbHasEffects(false)
    , mbAllyState(bAllyState)
{
    if (!mxDrawPage.is())
        return;

    try
    {
        mxPageProps = Reference<XPropertySet>(xDrawPage, UNO_QUERY);
        if (!mxPageProps.is())
            return;

        Reference<XAnimationNodeSupplier> xAnimNodeSupplier(mxDrawPage, UNO_QUERY);
        if (!xAnimNodeSupplier.is())
            return;

        Reference<XAnimationNode> xRootNode = xAnimNodeSupplier->getAnimationNode();
        if (xRootNode.is())
        {
            // first check if there are no animations
            Reference<XEnumerationAccess> xEnumerationAccess(xRootNode, UNO_QUERY_THROW);
            Reference<XEnumeration> xEnumeration(xEnumerationAccess->createEnumeration(),
                                                 cpo::uno::UNO_SET_THROW);
            if (xEnumeration->hasMoreElements())
            {
                // first child node may be an empty main sequence, check this
                Reference<XAnimationNode> xMainNode(xEnumeration->nextElement(), UNO_QUERY_THROW);
                Reference<XEnumerationAccess> xMainEnumerationAccess(xMainNode, UNO_QUERY_THROW);
                Reference<XEnumeration> xMainEnumeration(
                    xMainEnumerationAccess->createEnumeration(), cpo::uno::UNO_SET_THROW);

                // only export if the main sequence is not empty or if there are additional
                // trigger sequences
                mbHasEffects
                    = xMainEnumeration->hasMoreElements() || xEnumeration->hasMoreElements();
            }
        }
        if (mbHasEffects)
            mxRootNode = std::move(xRootNode);
    }
    catch (const RuntimeException&)
    {
        TOOLS_WARN_EXCEPTION("sd", "unomodel: AnimationsExporter");
    }
}

template <typename EnumT, size_t N>
constexpr bool convertEnum(OStringBuffer& rBuffer, EnumT nValue,
                           const frozen::unordered_map<EnumT, std::string_view, N>& rMap)
{
    auto iterator = rMap.find(nValue);
    if (iterator == rMap.end())
        return false;
    rBuffer.append(iterator->second);
    return true;
}

void convertDouble(OStringBuffer& rBuffer, double fValue)
{
        ::rtl::math::doubleToStringBuffer(rBuffer, fValue, rtl_math_StringFormat_Automatic,
                                          rtl_math_DecimalPlaces_Max, '.', true);
}

void convertBool(OStringBuffer& rBuffer, bool bValue)
{
    rBuffer.append( bValue );
}

void convertPath(OStringBuffer& sTmp, const Any& rPath)
{
    OUString aStr;
    rPath >>= aStr;
    sTmp = aStr.toUtf8();
}

void convertColor(OStringBuffer& rBuffer, sal_Int32 nColor)
{
    OUStringBuffer aUBuffer;
    ::sax::Converter::convertColor(aUBuffer, nColor);
    rBuffer.append(aUBuffer.makeStringAndClear().toUtf8());
}

void convertColor(OStringBuffer& rBuffer, const Any& rValue)
{
    sal_Int32 nColor = 0;
    if (rValue >>= nColor)
    {
        convertColor(rBuffer, nColor);
    }
    else
    {
        Sequence<double> aHSL;
        if ((rValue >>= aHSL) && (aHSL.getLength() == 3))
        {
            rBuffer.append("hsl(" + OString::number(aHSL[0]) + ","
                           + OString::number(aHSL[1] * 100.0) + "%,"
                           + OString::number(aHSL[2] * 100.0) + "%)");
        }
    }
}

bool isValidNode(const Reference<XAnimationNode>& xNode)
{
    if (xNode.is())
    {
        sal_Int16 nNodeType = xNode->getType();
        auto iterator = constAnimationNodeTypeToString.find(nNodeType);
        return iterator != constAnimationNodeTypeToString.end();
    }
    return false;
}

SdrObject* getObjectForShape(uno::Reference<drawing::XShape> const& xShape)
{
    if (!xShape.is())
        return nullptr;
    SvxShape* pShape = comphelper::getFromUnoTunnel<SvxShape>(xShape);
    if (pShape)
        return pShape->GetSdrObject();
    return nullptr;
}

SdrObject* getTargetObject(const cpo::uno::Any& aTargetAny)
{
    SdrObject* pObject = nullptr;
    uno::Reference<drawing::XShape> xShape;

    if ((aTargetAny >>= xShape) && xShape.is())
    {
        pObject = getObjectForShape(xShape);
    }
    else // if target is not a shape - could be paragraph target containing a shape
    {
        presentation::ParagraphTarget aParagraphTarget;
        if ((aTargetAny >>= aParagraphTarget) && aParagraphTarget.Shape.is())
        {
            pObject = getObjectForShape(aParagraphTarget.Shape);
        }
    }

    return pObject;
}

bool isNodeTargetInShapeGroup(const Reference<XAnimationNode>& xNode)
{
    Reference<XAnimate> xAnimate(xNode, UNO_QUERY);
    if (xAnimate.is())
    {
        SdrObject* pObject = getTargetObject(xAnimate->getTarget());
        if (pObject)
            return pObject->getParentSdrObjectFromSdrObject() != nullptr;
    }
    return false;
}

bool isNodeTargetAGroup(const Reference<XAnimationNode>& xNode)
{
    Reference<XAnimate> xAnimate(xNode, UNO_QUERY);
    if (xAnimate.is())
    {
        SdrObject* pObject = getTargetObject(xAnimate->getTarget());
        if (pObject)
            return pObject->getChildrenOfSdrObject() != nullptr;
    }
    return false;
}

bool isEffectValidForTarget(const Reference<XAnimationNode>& xNode)
{
    const Sequence<NamedValue> aUserData(xNode->getUserData());
    for (const auto& rValue : aUserData)
    {
        if (!IsXMLToken(rValue.Name, XML_PRESET_ID))
            continue;

        OUString aPresetId;
        if (rValue.Value >>= aPresetId)
        {
            if (constNonValidEffectsForGroupSet.find(aPresetId.toUtf8())
                != constNonValidEffectsForGroupSet.end())
            {
                // it's in the list, so we need to check if the effect target is a group or not
                Reference<XTimeContainer> xContainer(xNode, UNO_QUERY);
                if (xContainer.is())
                {
                    Reference<XEnumerationAccess> xEnumerationAccess(xContainer, UNO_QUERY);
                    Reference<XEnumeration> xEnumeration = xEnumerationAccess->createEnumeration();

                    // target is the same for all children, check the first one
                    if (xEnumeration.is() && xEnumeration->hasMoreElements())
                    {
                        Reference<XAnimationNode> xChildNode(xEnumeration->nextElement(),
                                                             UNO_QUERY);
                        if (isNodeTargetAGroup(xChildNode))
                            return false;
                    }
                }
            }
        }
        // preset id found and checked, we can exit
        break;
    }
    return true;
}

void AnimationsExporter::exportAnimations()
{
    if (!mxDrawPage.is() || !mxPageProps.is() || !mxRootNode.is() || !hasEffects())
        return;

    if (isValidNode(mxRootNode))
    {
        auto aNode = mrWriter.startNode("root");
        exportNodeImpl(mxRootNode);
    }
}

void AnimationsExporter::exportNode(const Reference<XAnimationNode>& xNode)
{
    // afaics, when a shape is part of a group any applied effect is ignored
    // moreover, some kind of effect, like the ones based on color animations,
    // is ignored when applied to a group
    if (!isValidNode(xNode) || isNodeTargetInShapeGroup(xNode) || !isEffectValidForTarget(xNode))
        return;
    auto aStruct = mrWriter.startStruct();
    exportNodeImpl(xNode);
}

void AnimationsExporter::exportNodeImpl(const Reference<XAnimationNode>& xNode)
{
    try
    {
        std::string sId = GetInterfaceHash(xNode);
        mrWriter.put("id", sId);
        sal_Int16 nNodeType = xNode->getType();
        auto iterator = constAnimationNodeTypeToString.find(nNodeType);
        assert(iterator != constAnimationNodeTypeToString.end() && "must be previously checked with isValidNode");
        mrWriter.put("nodeName", iterator->second);

        // common properties
        OStringBuffer sTmp;
        Any aTemp;
        double fTemp = 0;
        sal_Int16 nTemp;

        aTemp = xNode->getBegin();
        if (aTemp.hasValue())
        {
            convertTiming(sTmp, aTemp);
            mrWriter.put("begin", sTmp.makeStringAndClear());
        }
        aTemp = xNode->getDuration();
        if (aTemp.hasValue())
        {
            if (aTemp >>= fTemp)
            {
                convertDouble(sTmp, fTemp);
                sTmp.append('s');
                mrWriter.put("dur", sTmp.makeStringAndClear());
            }
            else
            {
                Timing eTiming;
                if (aTemp >>= eTiming)
                {
                    mrWriter.put("dur", eTiming == Timing_INDEFINITE ? "indefinite" : "media");
                }
            }
        }
        aTemp = xNode->getEnd();
        if (aTemp.hasValue())
        {
            convertTiming(sTmp, aTemp);
            mrWriter.put("end", sTmp.makeStringAndClear());
        }
        nTemp = xNode->getFill();
        if (nTemp != AnimationFill::DEFAULT)
        {
            convertEnum(sTmp, nTemp, constFillToString);
            mrWriter.put("fill", sTmp.makeStringAndClear());
        }
        nTemp = xNode->getFillDefault();
        if (nTemp != AnimationFill::INHERIT)
        {
            convertEnum(sTmp, nTemp, constFillToString);
            mrWriter.put("fillDefault", sTmp.makeStringAndClear());
        }
        nTemp = xNode->getRestart();
        if (nTemp != AnimationRestart::DEFAULT)
        {
            convertEnum(sTmp, nTemp, constRestartToString);
            mrWriter.put("restart", sTmp.makeStringAndClear());
        }
        nTemp = xNode->getRestartDefault();
        if (nTemp != AnimationRestart::INHERIT)
        {
            convertEnum(sTmp, nTemp, constRestartToString);
            mrWriter.put("restartDefault", sTmp.makeStringAndClear());
        }
        fTemp = xNode->getAcceleration();
        if (fTemp != 0.0)
        {
            convertDouble(sTmp, fTemp);
            mrWriter.put("accelerate", sTmp.makeStringAndClear());
        }
        fTemp = xNode->getDecelerate();
        if (fTemp != 0.0)
        {
            convertDouble(sTmp, fTemp);
            mrWriter.put("decelerate", sTmp.makeStringAndClear());
        }
        bool bTemp = xNode->getAutoReverse();
        if (bTemp)
        {
            convertBool(sTmp, bTemp);
            mrWriter.put("autoreverse", sTmp.makeStringAndClear());
        }
        aTemp = xNode->getRepeatCount();
        if (aTemp.hasValue())
        {
            Timing eTiming;
            if ((aTemp >>= eTiming) && (eTiming == Timing_INDEFINITE))
            {
                mrWriter.put("repeatCount", "indefinite");
            }
            else if (aTemp >>= fTemp)
            {
                convertDouble(sTmp, fTemp);
                mrWriter.put("repeatCount", sTmp.makeStringAndClear());
            }
        }
        aTemp = xNode->getRepeatDuration();
        if (aTemp.hasValue())
        {
            Timing eTiming;
            if ((aTemp >>= eTiming) && (eTiming == Timing_INDEFINITE))
            {
                mrWriter.put("repeatDur", "indefinite");
            }
            else if (aTemp >>= fTemp)
            {
                convertDouble(sTmp, fTemp);
                mrWriter.put("repeatDur", sTmp.makeStringAndClear());
            }
        }
        aTemp = xNode->getEndSync();
        if (aTemp.hasValue() && (aTemp >>= nTemp))
        {
            convertEnum(sTmp, nTemp, constEndSyncToString);
            mrWriter.put("endSync", sTmp.makeStringAndClear());
        }

        sal_Int16 nContainerNodeType = EffectNodeType::DEFAULT;
        const Sequence<NamedValue> aUserData(xNode->getUserData());
        for (const auto& rValue : aUserData)
        {
            if (IsXMLToken(rValue.Name, XML_NODE_TYPE))
            {
                if ((rValue.Value >>= nContainerNodeType)
                    && (nContainerNodeType != EffectNodeType::DEFAULT))
                {
                    convertEnum(sTmp, nContainerNodeType, constEffectNodeTypeToString);
                    mrWriter.put("nodeType", sTmp.makeStringAndClear());
                }
            }
            else if (IsXMLToken(rValue.Name, XML_PRESET_ID))
            {
                OUString aPresetId;
                if (rValue.Value >>= aPresetId)
                {
                    mrWriter.put("presetId", aPresetId);

                    // The visibility before the effect: the opposite of what its set node sets.
                    Any aVisibility = CustomAnimationEffect(xNode).getProperty(
                        AnimationNodeType::SET, u"Visibility", EValue::To);
                    if (aVisibility.hasValue())
                        mrWriter.put("initVisible",
                                     !anim::getVisibilityPropertyForAny(aVisibility));

                    if (mbAllyState)
                    {
                        CustomAnimationPresetPtr pPreset
                            = CustomAnimationPresets::getCustomAnimationPresets()
                                  .getEffectDescriptor(aPresetId);
                        if (pPreset)
                            mrWriter.put("presetLabel", pPreset->getLabel());
                    }
                }
            }
            else if (IsXMLToken(rValue.Name, XML_PRESET_SUB_TYPE))
            {
                OUString aPresetSubType;
                if (rValue.Value >>= aPresetSubType)
                {
                    mrWriter.put("presetSubType", aPresetSubType);
                }
            }
            else if (IsXMLToken(rValue.Name, XML_PRESET_CLASS))
            {
                sal_Int16 nEffectPresetClass = sal_uInt16(0);
                if (rValue.Value >>= nEffectPresetClass)
                {
                    convertEnum(sTmp, nEffectPresetClass, constEffectPresetClassToString);
                    mrWriter.put("presetClass", sTmp.makeStringAndClear());
                }
            }
            else if (IsXMLToken(rValue.Name, XML_MASTER_ELEMENT))
            {
                Reference<cpo::uno::XInterface> xMaster;
                rValue.Value >>= xMaster;
                if (xMaster.is())
                {
                    const std::string aIdentifier(GetInterfaceHash(xMaster));
                    if (!aIdentifier.empty())
                        mrWriter.put("masterElement", aIdentifier);
                }
            }
            else if (IsXMLToken(rValue.Name, XML_GROUP_ID))
            {
                sal_Int32 nGroupId = 0;
                if (rValue.Value >>= nGroupId)
                    mrWriter.put("groupId", nGroupId);
            }
            else
            {
                OUString aTmp;
                if (rValue.Value >>= aTmp)
                    mrWriter.put(rValue.Name, aTmp);
            }
        }

        switch (nNodeType)
        {
            case AnimationNodeType::PAR:
            case AnimationNodeType::SEQ:
            case AnimationNodeType::ITERATE:
            {
                Reference<XTimeContainer> xContainer(xNode, UNO_QUERY_THROW);
                exportContainer(xContainer);
            }
            break;

            case AnimationNodeType::ANIMATE:
            case AnimationNodeType::SET:
            case AnimationNodeType::ANIMATEMOTION:
            case AnimationNodeType::ANIMATEPHYSICS:
            case AnimationNodeType::ANIMATECOLOR:
            case AnimationNodeType::ANIMATETRANSFORM:
            case AnimationNodeType::TRANSITIONFILTER:
            {
                Reference<XAnimate> xAnimate(xNode, UNO_QUERY_THROW);
                exportAnimate(xAnimate);
            }
            break;
            case AnimationNodeType::AUDIO:
            {
                SAL_WARN("sd", "AnimationsExporter::exportNode(): Audio Node not supported.");
            }
            break;
            case AnimationNodeType::COMMAND:
            {
                Reference<XCommand> xCommand(xNode, UNO_QUERY_THROW);
                exportCommand(xCommand);
            }
            break;
            default:
            {
                OSL_FAIL(
                    "sd unomodel: AnimationsExporter::exportNode(), invalid AnimationNodeType!");
            }
        }
    }
    catch (const RuntimeException&)
    {
        TOOLS_WARN_EXCEPTION("sd", "unomodel: AnimationsExporter");
    }
}

void AnimationsExporter::convertTiming(OStringBuffer& sTmp, const Any& rValue)
{
    if (!rValue.hasValue())
        return;

    if (auto pSequence = o3tl::tryAccess<Sequence<Any>>(rValue))
    {
        const sal_Int32 nLength = pSequence->getLength();
        sal_Int32 nElement;
        const Any* pAny = pSequence->getConstArray();

        OStringBuffer sTmp2;

        for (nElement = 0; nElement < nLength; nElement++, pAny++)
        {
            if (!sTmp.isEmpty())
                sTmp.append(';');
            convertTiming(sTmp2, *pAny);
            sTmp.append(sTmp2);
            sTmp2.setLength(0);
        }
    }
    else if (auto x = o3tl::tryAccess<double>(rValue))
    {
        sTmp.append(*x);
        sTmp.append('s');
    }
    else if (auto pTiming = o3tl::tryAccess<Timing>(rValue))
    {
        const auto svTiming = (*pTiming == Timing_MEDIA)
                                  ? constTimingToString.at(Timing_MEDIA)
                                  : constTimingToString.at(Timing_INDEFINITE);
        sTmp.append(svTiming);
    }
    else if (auto pEvent = o3tl::tryAccess<Event>(rValue))
    {
        OStringBuffer sTmp2;

        if (pEvent->Trigger != EventTrigger::NONE)
        {
            if (pEvent->Source.hasValue())
            {
                // hash must not start with a digit or on client it is parsed as a time in seconds
                const OString sTriggerHash("id" + getAnimationTargetName(pEvent->Source));
                sTmp.append(sTriggerHash);
                sTmp.append('.');
                appendTrigger(pEvent->Source, sTriggerHash);
            }

            convertEnum(sTmp2, pEvent->Trigger, constEventTriggerToString);

            sTmp.append(sTmp2);
            sTmp2.setLength(0);
        }

        if (pEvent->Offset.hasValue())
        {
            convertTiming(sTmp2, pEvent->Offset);

            if (!sTmp.isEmpty())
                sTmp.append('+');

            sTmp.append(sTmp2);
            sTmp2.setLength(0);
        }
    }
    else
    {
        OSL_FAIL("sd.unomodel: AnimationsExporter::convertTiming, invalid value type!");
    }
}

void AnimationsExporter::appendTrigger(const cpo::uno::Any& rTarget, const OString& rTriggerHash)
{
    cpo::uno::Reference<cpo::uno::XInterface> xRef;
    rTarget >>= xRef;

    uno::Reference<drawing::XShape> xShape(xRef, uno::UNO_QUERY);
    if (!xShape.is())
    {
        if (auto xParagraphTarget = o3tl::tryAccess<css::presentation::ParagraphTarget>(rTarget))
        {
            xShape = xParagraphTarget->Shape;
        }
    }
    if (xShape.is())
    {
        auto* pObject = SdrObject::getSdrObjectFromXShape(xShape);
        maEventTriggerSet[pObject] = rTriggerHash;
    }
}

void AnimationsExporter::exportTriggersImpl(const uno::Reference<drawing::XShapes>& xShapes) const
{
    if (!xShapes.is())
        return;

    sal_Int32 nCount = xShapes->getCount();
    for (sal_Int32 i = 0; i < nCount; ++i)
    {
        auto xShape = xShapes->getShapeByIndex(i);
        if (!xShape.is())
            continue;

        auto* pObject = SdrObject::getSdrObjectFromXShape(xShape);
        if (maEventTriggerSet.find(pObject) == maEventTriggerSet.end())
            continue;
        {
            auto aShape = mrWriter.startStruct();
            mrWriter.put("hash", maEventTriggerSet.at(pObject));
            {
                auto const& rRectangle = pObject->GetLogicRect();
                auto aRectangle
                    = o3tl::convert(rRectangle, o3tl::Length::mm100, o3tl::Length::twip);
                auto aRect = mrWriter.startNode("bounds");
                mrWriter.put("x", aRectangle.Left());
                mrWriter.put("y", aRectangle.Top());
                mrWriter.put("width", aRectangle.GetWidth());
                mrWriter.put("height", aRectangle.GetHeight());
            }
        }
    }
}

void AnimationsExporter::exportTriggers() const
{
    uno::Reference<drawing::XShapes> const xShapes(mxDrawPage, uno::UNO_QUERY_THROW);
    if (!xShapes.is())
        return;

    auto aTriggerList = mrWriter.startArray("triggers");
    exportTriggersImpl(xShapes);
}

void AnimationsExporter::convertValue(XMLTokenEnum eAttributeName, OStringBuffer& sTmp,
                                      const Any& rValue) const
{
    if (!rValue.hasValue())
        return;

    if (auto pValuePair = o3tl::tryAccess<ValuePair>(rValue))
    {
        OStringBuffer sTmp2;
        convertValue(eAttributeName, sTmp, pValuePair->First);
        sTmp.append(',');
        convertValue(eAttributeName, sTmp2, pValuePair->Second);
        sTmp.append(sTmp2);
    }
    else if (auto pSequence = o3tl::tryAccess<Sequence<Any>>(rValue))
    {
        const sal_Int32 nLength = pSequence->getLength();
        sal_Int32 nElement;
        const Any* pAny = pSequence->getConstArray();

        OStringBuffer sTmp2;

        for (nElement = 0; nElement < nLength; nElement++, pAny++)
        {
            if (!sTmp.isEmpty())
                sTmp.append(';');
            convertValue(eAttributeName, sTmp2, *pAny);
            sTmp.append(sTmp2);
            sTmp2.setLength(0);
        }
    }
    else
    {
        switch (eAttributeName)
        {
            case XML_X:
            case XML_Y:
            case XML_WIDTH:
            case XML_HEIGHT:
            case XML_ANIMATETRANSFORM:
            case XML_ANIMATEMOTION:
            case XML_ANIMATEPHYSICS:
            {
                if (auto sValue = o3tl::tryAccess<OUString>(rValue))
                {
                    sTmp.append(sValue->toUtf8());
                }
                else if (auto aValue = o3tl::tryAccess<double>(rValue))
                {
                    sTmp.append(*aValue);
                }
                else
                {
                    OSL_FAIL("sd::AnimationsExporter::convertValue(), invalid value type!");
                }
                return;
            }
            case XML_SKEWX:
            case XML_ROTATE:
            case XML_OPACITY:
            case XML_TRANSITIONFILTER:
                if (auto aValue = o3tl::tryAccess<double>(rValue))
                {
                    sTmp.append(*aValue);
                }
                break;
            case XML_TEXT_ROTATION_ANGLE:
                if (auto aValue = o3tl::tryAccess<sal_Int16>(rValue))
                {
                    // on win and armv7 platforms compiler complains
                    // that append(sal_Int16) is ambiguous
                    sTmp.append(static_cast<sal_Int32>(*aValue));
                }
                break;
            case XML_FILL_COLOR:
            case XML_STROKE_COLOR:
            case XML_DIM:
            case XML_COLOR:
            {
                convertColor(sTmp, rValue);
            }
            break;
            case XML_FILL:
                if (auto aValue = o3tl::tryAccess<drawing::FillStyle>(rValue))
                {
                    convertEnum(sTmp, *aValue, constFillStyleToString);
                }
                break;
            case XML_STROKE:
                if (auto aValue = o3tl::tryAccess<drawing::LineStyle>(rValue))
                {
                    convertEnum(sTmp, *aValue, constLineStyleToString);
                }
                break;
            case XML_FONT_SIZE:
                // The size relative to the text's, 1 as is. PPTX import stores a float, so the
                // value goes through a conversion.
                if (double fValue = 0; rValue >>= fValue)
                    convertDouble(sTmp, fValue);
                break;
            case XML_FONT_WEIGHT:
                // The weight as the FontWeight number of the text portions.
                if (auto aValue = o3tl::tryAccess<float>(rValue))
                    sTmp.append(static_cast<sal_Int32>(vcl::unohelper::ConvertFontWeight(*aValue)));
                break;
            case XML_FONT_STYLE:
                if (auto aValue = o3tl::tryAccess<awt::FontSlant>(rValue))
                {
                    switch (*aValue)
                    {
                        case awt::FontSlant_ITALIC:
                        case awt::FontSlant_REVERSE_ITALIC:
                            sTmp.append("italic");
                            break;
                        case awt::FontSlant_OBLIQUE:
                        case awt::FontSlant_REVERSE_OBLIQUE:
                            sTmp.append("oblique");
                            break;
                        default:
                            sTmp.append("normal");
                            break;
                    }
                }
                break;
            case XML_TEXT_UNDERLINE:
                if (auto aValue = o3tl::tryAccess<sal_Int16>(rValue))
                    sTmp.append(*aValue == awt::FontUnderline::NONE ? "none" : "solid");
                break;
            case XML_FONT_FAMILY:
                if (auto aValue = o3tl::tryAccess<OUString>(rValue))
                    sTmp.append(aValue->toUtf8());
                break;
            case XML_VISIBILITY:
                if (auto aValue = o3tl::tryAccess<bool>(rValue))
                {
                    OUString sValue = *aValue ? GetXMLToken(XML_VISIBLE) : GetXMLToken(XML_HIDDEN);
                    sTmp.append(sValue.toUtf8());
                }
                break;
            default:
                OSL_FAIL("unomodel: AnimationsExporter::convertValue(), invalid AttributeName!");
        }
    }
}

void AnimationsExporter::exportContainer(const Reference<XTimeContainer>& xContainer)
{
    try
    {
        const sal_Int32 nNodeType = xContainer->getType();

        if (nNodeType == AnimationNodeType::ITERATE)
        {
            OStringBuffer sTmp;
            Reference<XIterateContainer> xIter(xContainer, UNO_QUERY_THROW);

            Any aTemp(xIter->getTarget());
            if (aTemp.hasValue())
                exportTarget(aTemp);
            sal_Int16 nTemp = xIter->getSubItem();
            if (nTemp)
            {
                convertEnum(sTmp, nTemp, constSubItemToString);
                mrWriter.put("subItem", sTmp.makeStringAndClear());
            }
            nTemp = xIter->getIterateType();
            if (nTemp)
            {
                convertEnum(sTmp, nTemp, constIterateTypeToString);
                mrWriter.put("iterateType", sTmp.makeStringAndClear());
            }
            double fTemp = xIter->getIterateInterval();
            if (fTemp != 0)
            {
                // In seconds, as the durations of the other nodes are.
                OStringBuffer aInterval;
                convertDouble(aInterval, fTemp);
                aInterval.append('s');
                mrWriter.put("iterateInterval", aInterval.makeStringAndClear());
            }
        }

        auto anArray = mrWriter.startArray("children");

        Reference<XEnumerationAccess> xEnumerationAccess(xContainer, UNO_QUERY_THROW);
        Reference<XEnumeration> xEnumeration(xEnumerationAccess->createEnumeration(),
                                             cpo::uno::UNO_SET_THROW);
        while (xEnumeration->hasMoreElements())
        {
            Reference<XAnimationNode> xChildNode(xEnumeration->nextElement(), UNO_QUERY_THROW);
            exportNode(xChildNode);
        }
    }
    catch (const RuntimeException&)
    {
        TOOLS_WARN_EXCEPTION("sd", "unomodel: AnimationsExporter");
    }
}

void AnimationsExporter::exportCommand(const Reference<XCommand>& xCommand)
{
    Any aTarget(xCommand->getTarget());
    if (aTarget.hasValue())
        exportTarget(aTarget);

    OStringBuffer sTmp;
    convertEnum(sTmp, xCommand->getCommand(), constCommandToString);
    mrWriter.put("command", sTmp.makeStringAndClear());

    // A play command from PPTX can start the media at a time, in seconds.
    Sequence<NamedValue> aParameters;
    if (xCommand->getParameter() >>= aParameters)
    {
        for (const NamedValue& rParameter : aParameters)
        {
            double fMediaTime = 0;
            if (rParameter.Name == "MediaTime" && (rParameter.Value >>= fMediaTime))
                mrWriter.put("mediaTime", fMediaTime);
        }
    }
}

void AnimationsExporter::exportTarget(const Any& rTarget)
{
    mrWriter.put("targetElement", getAnimationTargetName(rTarget));
    SdrObject* pObject = getTargetObject(rTarget);
    if (!pObject)
        return;

    mrWriter.put("title", pObject->GetTitle());
    if (mbAllyState)
        mrWriter.put("objectName", sd::GetA11yObjectName(*pObject));
}

void AnimationsExporter::exportAnimate(const Reference<XAnimate>& xAnimate)
{
    try
    {
        const sal_Int16 nNodeType = xAnimate->getType();

        OStringBuffer sTmp;
        sal_Int16 nTemp;
        bool bTemp;

        Any aTemp(xAnimate->getTarget());
        if (aTemp.hasValue())
            exportTarget(aTemp);
        nTemp = xAnimate->getSubItem();
        if (nTemp)
        {
            convertEnum(sTmp, nTemp, constSubItemToString);
            mrWriter.put("subItem", sTmp.makeStringAndClear());
        }

        XMLTokenEnum eAttributeName = XML_TOKEN_INVALID;
        if (nNodeType == AnimationNodeType::TRANSITIONFILTER)
        {
            eAttributeName = XML_TRANSITIONFILTER;
        }
        else if (nNodeType == AnimationNodeType::ANIMATETRANSFORM)
        {
            eAttributeName = XML_ANIMATETRANSFORM;
        }
        else if (nNodeType == AnimationNodeType::ANIMATEMOTION)
        {
            eAttributeName = XML_ANIMATEMOTION;
        }
        else if (nNodeType == AnimationNodeType::ANIMATEPHYSICS)
        {
            eAttributeName = XML_ANIMATEPHYSICS;
        }
        else
        {
            OString sTemp(xAnimate->getAttributeName().toUtf8());
            if (!sTemp.isEmpty())
            {
                auto iterator = constAttributeNameToXMLEnum.find(sTemp);
                if (iterator != constAttributeNameToXMLEnum.end())
                {
                    eAttributeName = iterator->second;
                    mrWriter.put("attributeName", sTemp);
                }
                else
                {
                    mrWriter.put("attributeName", "invalid");
                }
            }
        }

        Sequence<Any> aValues(xAnimate->getValues());
        if (aValues.hasElements())
        {
            aTemp <<= aValues;
            convertValue(eAttributeName, sTmp, aTemp);
            mrWriter.put("values", sTmp.makeStringAndClear());
        }
        else
        {
            aTemp = xAnimate->getFrom();
            if (aTemp.hasValue())
            {
                convertValue(eAttributeName, sTmp, aTemp);
                mrWriter.put("from", sTmp.makeStringAndClear());
            }

            aTemp = xAnimate->getBy();
            if (aTemp.hasValue())
            {
                convertValue(eAttributeName, sTmp, aTemp);
                mrWriter.put("by", sTmp.makeStringAndClear());
            }

            aTemp = xAnimate->getTo();
            if (aTemp.hasValue())
            {
                convertValue(eAttributeName, sTmp, aTemp);
                mrWriter.put("to", sTmp.makeStringAndClear());
            }
        }

        if (nNodeType != AnimationNodeType::SET)
        {
            const Sequence<double> aKeyTimes(xAnimate->getKeyTimes());
            if (aKeyTimes.hasElements())
            {
                for (const auto& rKeyTime : aKeyTimes)
                {
                    if (!sTmp.isEmpty())
                        sTmp.append(';');

                    sTmp.append(rKeyTime);
                }
                mrWriter.put("keyTimes", sTmp.makeStringAndClear());
            }

            OUString sTemp(xAnimate->getFormula());
            if (!sTemp.isEmpty())
            {
                mrWriter.put("formula", sTemp);
            }

            if ((nNodeType != AnimationNodeType::TRANSITIONFILTER)
                && (nNodeType != AnimationNodeType::AUDIO))
            {
                // calcMode  = "discrete | linear | paced | spline"
                nTemp = xAnimate->getCalcMode();
                if (((nNodeType == AnimationNodeType::ANIMATEMOTION)
                     && (nTemp != AnimationCalcMode::PACED))
                    || ((nNodeType != AnimationNodeType::ANIMATEMOTION)
                        && (nTemp != AnimationCalcMode::LINEAR)))
                {
                    convertEnum(sTmp, nTemp, constCalcModeToString);
                    mrWriter.put("calcMode", sTmp.makeStringAndClear());
                }

                bTemp = xAnimate->getAccumulate();
                if (bTemp)
                {
                    mrWriter.put("accumulate", "sum");
                }

                nTemp = xAnimate->getAdditive();
                if (nTemp != AnimationAdditiveMode::REPLACE)
                {
                    convertEnum(sTmp, nTemp, constAdditiveModeToString);
                    mrWriter.put("additive", sTmp.makeStringAndClear());
                }
            }

            const Sequence<TimeFilterPair> aTimeFilter(xAnimate->getTimeFilter());
            if (aTimeFilter.hasElements())
            {
                for (const auto& rPair : aTimeFilter)
                {
                    if (!sTmp.isEmpty())
                        sTmp.append(';');

                    sTmp.append(OString::number(rPair.Time) + ","
                                + OString::number(rPair.Progress));
                }
                mrWriter.put("keySplines", sTmp.makeStringAndClear());
            }
        }

        switch (nNodeType)
        {
            case AnimationNodeType::ANIMATE:
            case AnimationNodeType::SET:
                // All data is exported by the common code above. These node
                // types carry no type-specific properties to add here.
                break;
            case AnimationNodeType::ANIMATEMOTION:
            {
                Reference<XAnimateMotion> xAnimateMotion(xAnimate, UNO_QUERY_THROW);

                aTemp = xAnimateMotion->getPath();
                if (aTemp.hasValue())
                {
                    convertPath(sTmp, aTemp);
                    mrWriter.put("path", sTmp.makeStringAndClear());
                }
            }
            break;
            case AnimationNodeType::ANIMATEPHYSICS:
            {
                SAL_WARN(
                    "sd",
                    "unomodel: AnimationsExporter::exportAnimate(): AnimatePhysics not supported");
            }
            break;
            case AnimationNodeType::ANIMATECOLOR:
            {
                Reference<XAnimateColor> xAnimateColor(xAnimate, UNO_QUERY_THROW);

                nTemp = xAnimateColor->getColorInterpolation();
                mrWriter.put("colorInterpolation",
                             (nTemp == AnimationColorSpace::RGB) ? "rgb" : "hsl");

                bTemp = xAnimateColor->getDirection();
                mrWriter.put("colorInterpolationDirection",
                             bTemp ? "clockwise" : "counterClockwise");
            }
            break;
            case AnimationNodeType::ANIMATETRANSFORM:
            {
                mrWriter.put("attributeName", "transform");

                Reference<XAnimateTransform> xTransform(xAnimate, UNO_QUERY_THROW);
                nTemp = xTransform->getTransformType();
                convertEnum(sTmp, nTemp, constTransformTypeToString);
                mrWriter.put("transformType", sTmp.makeStringAndClear());
            }
            break;
            case AnimationNodeType::TRANSITIONFILTER:
            {
                Reference<XTransitionFilter> xTransitionFilter(xAnimate, UNO_QUERY);

                sal_Int16 nTransition = xTransitionFilter->getTransition();
                convertEnum(sTmp, nTransition, constTransitionTypeToString);
                mrWriter.put("transitionType", sTmp.makeStringAndClear());

                sal_Int16 nSubtype = xTransitionFilter->getSubtype();
                if (nSubtype != TransitionSubType::DEFAULT)
                {
                    convertEnum(sTmp, nSubtype, constTransitionSubTypeToString);
                    mrWriter.put("transitionSubType", sTmp.makeStringAndClear());
                }

                bTemp = xTransitionFilter->getMode();
                if (!bTemp)
                    mrWriter.put("transitionMode", "out");

                bTemp = xTransitionFilter->getDirection();
                if (!bTemp)
                    mrWriter.put("transitionDirection", "reverse");

                if ((nTransition == TransitionType::FADE)
                    && ((nSubtype == TransitionSubType::FADETOCOLOR)
                        || (nSubtype == TransitionSubType::FADEFROMCOLOR)))
                {
                    sal_Int32 nColor = xTransitionFilter->getFadeColor();
                    convertColor(sTmp, nColor);
                    mrWriter.put("transitionFadeColor", sTmp.makeStringAndClear());
                }
            }
            break;
            default:
            {
                SAL_WARN("sd",
                         "unomodel: AnimationsExporter::exportAnimate(): not supported node type: "
                             << nNodeType);
            }
        }
    }
    catch (const cpo::uno::Exception&)
    {
        TOOLS_WARN_EXCEPTION("sd", "unomodel: AnimationsExporter");
    }
}

/// Returns a snapshot of one SdrText's paragraphs. Text that is still being
/// typed lives in the object's editing outliner rather than in the stored
/// paragraph object, so an active edit session is snapshotted from there.
/// An empty result means the text carries no paragraphs.
std::optional<OutlinerParaObject> getTextParagraphSnapshot(const SdrTextObj* pTextObj,
                                                           const SdrText* pText)
{
    if (!pText)
        return std::nullopt;
    if (pTextObj->IsInEditMode() && pText == pTextObj->getActiveText())
    {
        if (std::optional<OutlinerParaObject> oEdited = pTextObj->CreateEditOutlinerParaObject())
            return oEdited;
    }
    const OutlinerParaObject* pStored = pText->GetOutlinerParaObject();
    if (!pStored)
        return std::nullopt;
    return *pStored;
}

// The placeholder role of an object on a slide, as a stable name for the
// document-structure JSON. Empty for a plain object with no placeholder role.
OUString lcl_PresObjKindName(PresObjKind eKind)
{
    switch (eKind)
    {
        case PresObjKind::Title:
            return u"Title"_ustr;
        case PresObjKind::Outline:
            return u"Outline"_ustr;
        case PresObjKind::Text:
            return u"Text"_ustr;
        case PresObjKind::Graphic:
            return u"Graphic"_ustr;
        case PresObjKind::Object:
            return u"Object"_ustr;
        case PresObjKind::Chart:
            return u"Chart"_ustr;
        case PresObjKind::OrgChart:
            return u"OrgChart"_ustr;
        case PresObjKind::Table:
            return u"Table"_ustr;
        case PresObjKind::Page:
            return u"Page"_ustr;
        case PresObjKind::Handout:
            return u"Handout"_ustr;
        case PresObjKind::Notes:
            return u"Notes"_ustr;
        case PresObjKind::PagePreview:
            return u"PagePreview"_ustr;
        case PresObjKind::Header:
            return u"Header"_ustr;
        case PresObjKind::Footer:
            return u"Footer"_ustr;
        case PresObjKind::DateTime:
            return u"DateTime"_ustr;
        case PresObjKind::SlideNumber:
            return u"SlideNumber"_ustr;
        case PresObjKind::Calc:
            return u"Calc"_ustr;
        case PresObjKind::Media:
            return u"Media"_ustr;
        case PresObjKind::NONE:
            break;
    }
    return OUString();
}

/// The speaker notes of the given slide, one line per paragraph, or an empty string when the
/// slide has none.
OUString lcl_GetSlideNotes(SdDrawDocument* pDrawDoc, sal_uInt16 nPage)
{
    SdPage* pNotesPage = pDrawDoc->GetSdPage(nPage, PageKind::Notes);
    SdrTextObj* pNotesObj
        = pNotesPage ? DynCastSdrTextObj(pNotesPage->GetPresObj(PresObjKind::Notes)) : nullptr;
    // A placeholder still marked empty holds notes while someone types into it.
    if (!pNotesObj || !pNotesObj->HasText()
        || (pNotesObj->IsEmptyPresObj() && !pNotesObj->IsInEditMode()))
        return OUString();

    std::optional<OutlinerParaObject> oParagraphs
        = getTextParagraphSnapshot(pNotesObj, pNotesObj->getText(0));
    if (!oParagraphs)
        return OUString();

    const EditTextObject& rTextObject = oParagraphs->GetTextObject();
    OUStringBuffer aNotes;
    for (sal_Int32 nPara = 0; nPara < rTextObject.GetParagraphCount(); ++nPara)
    {
        if (nPara > 0)
            aNotes.append("\n");
        aNotes.append(rTextObject.GetText(nPara));
    }
    return aNotes.makeStringAndClear();
}

void GetDocStructureSlides(::tools::JsonWriter& rJsonWriter, const SdXImpressDocument* pDoc,
                           const std::map<OUString, OUString>& rArguments)
{
    auto it = rArguments.find(u"filter"_ustr);
    if (it != rArguments.end())
    {
        // If filter is present but we are filtering not to slide information
        if (!it->second.equals(u"slides"_ustr))
            return;
    }

    sal_uInt16 nPageCount = pDoc->GetDoc()->GetSdPageCount(PageKind::Standard);
    sal_uInt16 nMasterPageCount = pDoc->GetDoc()->GetMasterSdPageCount(PageKind::Standard);

    rJsonWriter.put("SlideCount", nPageCount);
    rJsonWriter.put("MasterSlideCount", nMasterPageCount);

    // write data of every master slide
    if (nMasterPageCount > 0)
    {
        auto aMasterPagesNode = rJsonWriter.startNode("MasterSlides");
        for (int nMPId = 0; nMPId < nMasterPageCount; nMPId++)
        {
            auto aMasterPageNode = rJsonWriter.startNode("MasterSlide " + std::to_string(nMPId));
            SdPage* pMaster = pDoc->GetDoc()->GetMasterSdPage(nMPId, PageKind::Standard);
            rJsonWriter.put("Name", pMaster->GetName());
            // The color set and font scheme the master carries, when it has
            // one. A deck's look follows its masters, so the theme names tell
            // a reader of this structure about the deck's design.
            if (auto const& pTheme = pMaster->getSdrPageProperties().getTheme())
                rJsonWriter.put("Theme", pTheme->GetName());
        }
    }

    // write data of every slide
    if (nPageCount > 0)
    {
        auto aPagesNode = rJsonWriter.startNode("Slides");
        for (int nPId = 0; nPId < nPageCount; nPId++)
        {
            auto aPageNode = rJsonWriter.startNode("Slide " + std::to_string(nPId));
            SdPage* pPageStandard = pDoc->GetDoc()->GetSdPage(nPId, PageKind::Standard);

            // Slide Name
            rJsonWriter.put("SlideName", pPageStandard->GetName());

            // MasterSlide Name
            const FmFormPage* pMasterPage
                = dynamic_cast<const FmFormPage*>(&pPageStandard->TRG_GetMasterPage());

            if (pMasterPage)
            {
                rJsonWriter.put("MasterSlideName", pMasterPage->GetName());
            }

            // Layout id, and name.
            AutoLayout nLayout = pPageStandard->GetAutoLayout();
            rJsonWriter.put("LayoutId", static_cast<int>(nLayout));
            rJsonWriter.put("LayoutName", SdPage::autoLayoutToString(nLayout));

            // Speaker notes, when the slide has any.
            const OUString aNotes = lcl_GetSlideNotes(pDoc->GetDoc(), nPId);
            if (!aNotes.isEmpty())
                rJsonWriter.put("Notes", aNotes);

            // Every Objects in the page
            int nObjCount = pPageStandard->GetObjCount();
            rJsonWriter.put("ObjectCount", nObjCount);

            if (nObjCount > 0)
            {
                auto aObjectsNode = rJsonWriter.startNode("Objects");
                for (int nOId = 0; nOId < nObjCount; nOId++)
                {
                    auto aObjectNode = rJsonWriter.startNode("Objects " + std::to_string(nOId));
                    SdrObject* pSdrObj = pPageStandard->GetObj(nOId);
                    // The object's placeholder role, and whether the
                    // placeholder still shows only its prompt text - together
                    // they say which layout slots hold content and which are
                    // still empty.
                    const OUString aKindName
                        = lcl_PresObjKindName(pPageStandard->GetPresObjKind(pSdrObj));
                    if (!aKindName.isEmpty())
                        rJsonWriter.put("Kind", aKindName);
                    if (pSdrObj->IsEmptyPresObj())
                        rJsonWriter.put("Empty", true);
                    SdrTextObj* pSdrTxtObj = DynCastSdrTextObj(pSdrObj);
                    if (pSdrTxtObj && pSdrTxtObj->HasText())
                    {
                        sal_Int32 nTextCount = pSdrTxtObj->getTextCount();
                        rJsonWriter.put("TextCount", nTextCount);
                        if (nTextCount > 0)
                        {
                            auto aTextsNode = rJsonWriter.startNode("Texts");
                            for (int nTId = 0; nTId < nTextCount; nTId++)
                            {
                                auto aTextNode
                                    = rJsonWriter.startNode("Text " + std::to_string(nTId));
                                std::optional<OutlinerParaObject> oParagraphs
                                    = getTextParagraphSnapshot(pSdrTxtObj,
                                                               pSdrTxtObj->getText(nTId));
                                if (!oParagraphs)
                                    continue;

                                const EditTextObject& rTextObject = oParagraphs->GetTextObject();
                                sal_Int32 nParaCount = rTextObject.GetParagraphCount();

                                rJsonWriter.put("ParaCount", nParaCount);
                                auto aParasNode = rJsonWriter.startArray("Paragraphs");
                                for (int nParaId = 0; nParaId < nParaCount; nParaId++)
                                {
                                    OUString aParaStr(rTextObject.GetText(nParaId));

                                    rJsonWriter.putSimpleValue(aParaStr);
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

/// Writes the text of every slide as markdown into a "BodyText" node, one
/// "## Slide N: <name>" section per slide, which ends with the slide's speaker
/// notes when it has any. Reads the live document, so
/// unsaved edits and text still being typed are reflected. Whole slides are
/// appended until the size cap is reached, so a truncated result ends at a
/// slide boundary.
void GetDocStructureSlidesText(::tools::JsonWriter& rJsonWriter, const SdXImpressDocument* pDoc)
{
    auto aBodyNode = rJsonWriter.startNode("BodyText");
    rJsonWriter.put("format", "markdown");

    SdDrawDocument* pDrawDoc = pDoc->GetDoc();
    const sal_uInt16 nPageCount = pDrawDoc ? pDrawDoc->GetSdPageCount(PageKind::Standard) : 0;

    OUStringBuffer aBody;
    bool bTruncated = false;
    sal_uInt16 nIncludedSlides = 0;
    for (sal_uInt16 nPage = 0; nPage < nPageCount; ++nPage)
    {
        SdPage* pPageStandard = pDrawDoc->GetSdPage(nPage, PageKind::Standard);

        OUStringBuffer aSlideBuffer("## Slide " + OUString::number(nPage + 1) + ": "
                                    + pPageStandard->GetName() + "\n");
        const int nObjCount = pPageStandard->GetObjCount();
        for (int nObj = 0; nObj < nObjCount; ++nObj)
        {
            SdrTextObj* pTextObj = DynCastSdrTextObj(pPageStandard->GetObj(nObj));
            if (!pTextObj || !pTextObj->HasText())
                continue;
            // An empty presentation object shows only its placeholder prompt
            // (like "Click to add Title"), not document content. One with an
            // active edit session is kept: the flag is cleared only when the
            // edit ends, while the typed text already lives in the editing
            // outliner.
            if (pTextObj->IsEmptyPresObj() && !pTextObj->IsInEditMode())
                continue;

            const sal_Int32 nTextCount = pTextObj->getTextCount();
            for (sal_Int32 nText = 0; nText < nTextCount; ++nText)
            {
                std::optional<OutlinerParaObject> oParagraphs
                    = getTextParagraphSnapshot(pTextObj, pTextObj->getText(nText));
                if (!oParagraphs)
                    continue;

                const EditTextObject& rTextObject = oParagraphs->GetTextObject();
                const sal_Int32 nParaCount = rTextObject.GetParagraphCount();
                aSlideBuffer.append("\n");
                for (sal_Int32 nPara = 0; nPara < nParaCount; ++nPara)
                    aSlideBuffer.append(rTextObject.GetText(nPara) + "\n");
            }
        }

        const OUString aNotes = lcl_GetSlideNotes(pDrawDoc, nPage);
        if (!aNotes.isEmpty())
            aSlideBuffer.append("\nSpeaker notes:\n" + aNotes + "\n");

        const OUString aSlideText = aSlideBuffer.makeStringAndClear();
        if (aBody.getLength() + aSlideText.getLength() > KitHelper::AIBodyTextMaxChars)
        {
            bTruncated = true;
            // A single slide can exceed the cap on its own; a hard-cut head
            // of that slide is more useful than an empty result.
            if (nIncludedSlides == 0)
            {
                aBody.append(aSlideText.subView(0, KitHelper::AIBodyTextMaxChars));
                ++nIncludedSlides;
            }
            break;
        }
        aBody.append(aSlideText + "\n");
        ++nIncludedSlides;
    }

    // Emit the truncation flag and an explicit instruction before the text,
    // so the model acts on it rather than overlooking a flag buried after a
    // large body of markdown.
    rJsonWriter.put("truncated", bTruncated);
    if (bTruncated)
        rJsonWriter.put("note",
                        "The presentation is large, so only the first "
                            + OUString::number(nIncludedSlides) + " of "
                            + OUString::number(nPageCount)
                            + " slides are included here. Tell the user the summary covers only "
                              "those slides.");
    rJsonWriter.put("text", aBody.makeStringAndClear());
}

} // end anonymous namespace

SdUnoForbiddenCharsTable::SdUnoForbiddenCharsTable( SdrModel* pModel )
: SvxUnoForbiddenCharsTable( pModel->GetForbiddenCharsTable() ), mpModel( pModel )
{
    StartListening( *pModel );
}

void SdUnoForbiddenCharsTable::onChange()
{
    if( mpModel )
    {
        mpModel->ReformatAllTextObjects();
    }
}

SdUnoForbiddenCharsTable::~SdUnoForbiddenCharsTable()
{
    SolarMutexGuard g;

    if( mpModel )
        EndListening( *mpModel );
}

void SdUnoForbiddenCharsTable::Notify( SfxBroadcaster&, const SfxHint& rHint ) noexcept
{
    if (rHint.GetId() != SfxHintId::ThisIsAnSdrHint)
        return;
    const SdrHint* pSdrHint = static_cast<const SdrHint*>( &rHint );
    if( SdrHintKind::ModelCleared == pSdrHint->GetKind() )
    {
        mpModel = nullptr;
    }
}

const sal_uInt16 WID_MODEL_LANGUAGE           =  1;
const sal_uInt16 WID_MODEL_TABSTOP            =  2;
const sal_uInt16 WID_MODEL_VISAREA            =  3;
const sal_uInt16 WID_MODEL_MAPUNIT            =  4;
const sal_uInt16 WID_MODEL_FORBCHARS          =  5;
const sal_uInt16 WID_MODEL_CONTFOCUS          =  6;
const sal_uInt16 WID_MODEL_DSGNMODE           =  7;
const sal_uInt16 WID_MODEL_BASICLIBS          =  8;
const sal_uInt16 WID_MODEL_RUNTIMEUID         =  9;
const sal_uInt16 WID_MODEL_BUILDID            = 10;
const sal_uInt16 WID_MODEL_HASVALIDSIGNATURES = 11;
const sal_uInt16 WID_MODEL_DIALOGLIBS         = 12;
const sal_uInt16 WID_MODEL_FONTS              = 13;
const sal_uInt16 WID_MODEL_INTEROPGRABBAG     = 14;
const sal_uInt16 WID_MODEL_THEME = 15;
const sal_uInt16 WID_MODEL_ALLOWLINKUPDATE    = 16;
const sal_uInt16 WID_MODEL_SLIDESECTIONS      = 17;
const sal_uInt16 WID_MODEL_ANIMATIONSOUNDLINK = 18;
const sal_uInt16 WID_MODEL_SLIDELINKS         = 19;

static const SvxItemPropertySet* ImplGetDrawModelPropertySet()
{
    // Attention: the first parameter HAS TO BE sorted!!!
    const static SfxItemPropertyMapEntry aDrawModelPropertyMap_Impl[] =
    {
        { u"BuildId"_ustr,                WID_MODEL_BUILDID,            ::cppu::UnoType<OUString>::get(),                      0, 0},
        { sUNO_Prop_CharLocale,           WID_MODEL_LANGUAGE,           ::cppu::UnoType<lang::Locale>::get(),                                  0, 0},
        { sUNO_Prop_TabStop,              WID_MODEL_TABSTOP,            ::cppu::UnoType<sal_Int32>::get(),                                     0, 0},
        { sUNO_Prop_VisibleArea,          WID_MODEL_VISAREA,            ::cppu::UnoType<awt::Rectangle>::get(),                                0, 0},
        { sUNO_Prop_MapUnit,              WID_MODEL_MAPUNIT,            ::cppu::UnoType<sal_Int16>::get(),                                     beans::PropertyAttribute::READONLY, 0},
        { sUNO_Prop_ForbiddenCharacters,  WID_MODEL_FORBCHARS,          cppu::UnoType<i18n::XForbiddenCharacters>::get(), beans::PropertyAttribute::READONLY, 0},
        { sUNO_Prop_AutomContFocus,       WID_MODEL_CONTFOCUS,          cppu::UnoType<bool>::get(),                                                 0, 0},
        { sUNO_Prop_ApplyFrmDsgnMode,     WID_MODEL_DSGNMODE,           cppu::UnoType<bool>::get(),                                                 0, 0},
        { u"BasicLibraries"_ustr,         WID_MODEL_BASICLIBS,          cppu::UnoType<script::XLibraryContainer>::get(),  beans::PropertyAttribute::READONLY, 0},
        { u"DialogLibraries"_ustr,        WID_MODEL_DIALOGLIBS,         cppu::UnoType<script::XLibraryContainer>::get(),  beans::PropertyAttribute::READONLY, 0},
        { sUNO_Prop_RuntimeUID,           WID_MODEL_RUNTIMEUID,         ::cppu::UnoType<OUString>::get(),                      beans::PropertyAttribute::READONLY, 0},
        { sUNO_Prop_HasValidSignatures,   WID_MODEL_HASVALIDSIGNATURES, ::cppu::UnoType<bool>::get(),                      beans::PropertyAttribute::READONLY, 0},
        { sUNO_Prop_AllowLinkUpdate,      WID_MODEL_ALLOWLINKUPDATE,    ::cppu::UnoType<bool>::get(),                      beans::PropertyAttribute::READONLY, 0},
        { u"Fonts"_ustr,                  WID_MODEL_FONTS,              cppu::UnoType<cpo::uno::Sequence<cpo::uno::Any>>::get(),                     beans::PropertyAttribute::READONLY, 0},
        { sUNO_Prop_InteropGrabBag,       WID_MODEL_INTEROPGRABBAG,     cppu::UnoType<cpo::uno::Sequence< beans::PropertyValue >>::get(),       0, 0},
        { u"SlideSections"_ustr,          WID_MODEL_SLIDESECTIONS,      cppu::UnoType<cpo::uno::Sequence< beans::PropertyValue >>::get(),       0, 0},
        { u"SlideLinks"_ustr,             WID_MODEL_SLIDELINKS,         cppu::UnoType<cpo::uno::Sequence< beans::PropertyValue >>::get(),       0, 0},
        { u"HasExternalAnimationSoundLink"_ustr, WID_MODEL_ANIMATIONSOUNDLINK, cppu::UnoType<bool>::get(),       0, 0},
        { sUNO_Prop_Theme,                WID_MODEL_THEME,              cppu::UnoType<util::XTheme>::get(),       0, 0},
    };
    static SvxItemPropertySet aDrawModelPropertySet_Impl( aDrawModelPropertyMap_Impl, SdrObject::GetGlobalDrawObjectItemPool() );
    return &aDrawModelPropertySet_Impl;
}

// this ctor is used from the DocShell
SdXImpressDocument::SdXImpressDocument(::sd::DrawDocShell* pShell, bool bClipBoard)
:   SfxBaseModel( pShell ),
    mpDocShell( pShell ),
    mpDoc( pShell ? pShell->GetDoc() : nullptr ),
    mbDisposed(false),
    mbImpressDoc( pShell && pShell->GetDoc() && pShell->GetDoc()->GetDocumentType() == DocumentType::Impress ),
    mbClipBoard( bClipBoard ),
    mpPropSet( ImplGetDrawModelPropertySet() ),
    mbPaintTextEdit( true )
{
    if( mpDoc )
    {
        StartListening( *mpDoc );
    }
    else
    {
        OSL_FAIL("DocShell is invalid");
    }
}

SdXImpressDocument::SdXImpressDocument(SdDrawDocument* pDoc, bool bClipBoard)
:   SfxBaseModel( nullptr ),
    mpDocShell( nullptr ),
    mpDoc( pDoc ),
    mbDisposed(false),
    mbImpressDoc( pDoc && pDoc->GetDocumentType() == DocumentType::Impress ),
    mbClipBoard( bClipBoard ),
    mpPropSet( ImplGetDrawModelPropertySet() ),
    mbPaintTextEdit( true )
{
    if( mpDoc )
    {
        StartListening( *mpDoc );
    }
    else
    {
        OSL_FAIL("SdDrawDocument is invalid");
    }
}

/***********************************************************************
*                                                                      *
***********************************************************************/
SdXImpressDocument::~SdXImpressDocument() noexcept
{
}

// XInterface
cpo::uno::Any SdXImpressDocument::queryInterface( const cpo::uno::Type & rType )
{
    cpo::uno::Any aAny;

    if (rType == cppu::UnoType<lang::XServiceInfo>::get())
        aAny <<= uno::Reference<lang::XServiceInfo>(this);
    else if (rType == cppu::UnoType<beans::XPropertySet>::get())
        aAny <<= uno::Reference<beans::XPropertySet>(this);
    else if (rType == cppu::UnoType<lang::XMultiServiceFactory>::get())
        aAny <<= uno::Reference<lang::XMultiServiceFactory>(this);
    else if (rType == cppu::UnoType<drawing::XDrawPageDuplicator>::get())
        aAny <<= uno::Reference<drawing::XDrawPageDuplicator>(this);
    else if (rType == cppu::UnoType<drawing::XLayerSupplier>::get())
        aAny <<= uno::Reference<drawing::XLayerSupplier>(this);
    else if (rType == cppu::UnoType<drawing::XMasterPagesSupplier>::get())
        aAny <<= uno::Reference<drawing::XMasterPagesSupplier>(this);
    else if (rType == cppu::UnoType<drawing::XDrawPagesSupplier>::get())
        aAny <<= uno::Reference<drawing::XDrawPagesSupplier>(this);
    else if (rType == cppu::UnoType<presentation::XHandoutMasterSupplier>::get())
        aAny <<= uno::Reference<presentation::XHandoutMasterSupplier>(this);
    else if (rType == cppu::UnoType<document::XLinkTargetSupplier>::get())
        aAny <<= uno::Reference<document::XLinkTargetSupplier>(this);
    else if (rType == cppu::UnoType<style::XStyleFamiliesSupplier>::get())
        aAny <<= uno::Reference<style::XStyleFamiliesSupplier>(this);
    else if (rType == cppu::UnoType<css::ucb::XAnyCompareFactory>::get())
        aAny <<= uno::Reference<css::ucb::XAnyCompareFactory>(this);
    else if (rType == cppu::UnoType<view::XRenderable>::get())
        aAny <<= uno::Reference<view::XRenderable>(this);
    else if (mbImpressDoc && rType == cppu::UnoType<presentation::XPresentationSupplier>::get())
        aAny <<= uno::Reference< presentation::XPresentationSupplier >(this);
    else if (mbImpressDoc && rType == cppu::UnoType<presentation::XCustomPresentationSupplier>::get())
        aAny <<= uno::Reference< presentation::XCustomPresentationSupplier >(this);
    else
        return SfxBaseModel::queryInterface(rType);

    return aAny;
}

void SdXImpressDocument::acquire() noexcept
{
    SfxBaseModel::acquire();
}

void SdXImpressDocument::release() noexcept
{
    if (osl_atomic_decrement( &m_refCount ) != 0)
        return;

    // restore reference count:
    osl_atomic_increment( &m_refCount );
    if(!mbDisposed)
    {
        try
        {
            dispose();
        }
        catch (const cpo::uno::RuntimeException&)
        {
            // don't break throw ()
            TOOLS_WARN_EXCEPTION( "sd", "" );
        }
    }
    SfxBaseModel::release();
}

// XUnoTunnel
const cpo::uno::Sequence< sal_Int8 > & SdXImpressDocument::getUnoTunnelId() noexcept
{
    static const comphelper::UnoIdInit theSdXImpressDocumentUnoTunnelId;
    return theSdXImpressDocumentUnoTunnelId.getSeq();
}

sal_Int64 SdXImpressDocument::getSomething( const cpo::uno::Sequence< sal_Int8 >& rIdentifier )
{
    if (comphelper::isUnoTunnelId<SdrModel>(rIdentifier))
        return comphelper::getSomething_cast(mpDoc);

    if (comphelper::isUnoTunnelId<SfxObjectShell>(rIdentifier))
        return comphelper::getSomething_cast(mpDocShell);

    return comphelper::getSomethingImpl(rIdentifier, this,
                                        comphelper::FallbackToGetSomethingOf<SfxBaseModel>{});
}

// XTypeProvider
cpo::uno::Sequence< cpo::uno::Type > SdXImpressDocument::getTypes(  )
{
    ::SolarMutexGuard aGuard;

    if( !maTypeSequence.hasElements() )
    {
        cpo::uno::Sequence< cpo::uno::Type > aTypes( SfxBaseModel::getTypes() );
        aTypes = comphelper::concatSequences(aTypes,
            cpo::uno::Sequence {
                cppu::UnoType<beans::XPropertySet>::get(),
                cppu::UnoType<lang::XServiceInfo>::get(),
                cppu::UnoType<lang::XMultiServiceFactory>::get(),
                cppu::UnoType<drawing::XDrawPageDuplicator>::get(),
                cppu::UnoType<drawing::XLayerSupplier>::get(),
                cppu::UnoType<drawing::XMasterPagesSupplier>::get(),
                cppu::UnoType<drawing::XDrawPagesSupplier>::get(),
                cppu::UnoType<document::XLinkTargetSupplier>::get(),
                cppu::UnoType<style::XStyleFamiliesSupplier>::get(),
                cppu::UnoType<css::ucb::XAnyCompareFactory>::get(),
                cppu::UnoType<view::XRenderable>::get() });
        if( mbImpressDoc )
        {
            aTypes = comphelper::concatSequences(aTypes,
                cpo::uno::Sequence {
                    cppu::UnoType<presentation::XPresentationSupplier>::get(),
                    cppu::UnoType<presentation::XCustomPresentationSupplier>::get(),
                    cppu::UnoType<presentation::XHandoutMasterSupplier>::get() });
        }
        maTypeSequence = std::move(aTypes);
    }

    return maTypeSequence;
}

cpo::uno::Sequence< sal_Int8 > SdXImpressDocument::getImplementationId(  )
{
    return cpo::uno::Sequence<sal_Int8>();
}

sal_Int32 SdXImpressDocument::getVectorEpoch() const
{
    return maVectorResources.getEpoch();
}

/// The key the vector content state of a page is filed under: the page's GUID, which the part id
/// spells out. It names the same page however the page list around it changes.
static const tools::Guid& vectorPartKeyOf(const SdrPage& rPage) { return rPage.GetGuid(); }

bool SdXImpressDocument::isVectorObjectChangedSince(const SdrPage& rPage, sal_uInt64 nObjectId,
                                                    svx::vector::Version nSince) const
{
    const VectorPartState* pState = maVectorParts.find(vectorPartKeyOf(rPage));
    if (!pState)
        return false;
    const auto& rObjectVersions = pState->maObjectChangeVersions;
    auto aObjectIterator = rObjectVersions.find(nObjectId);
    return aObjectIterator != rObjectVersions.end() && aObjectIterator->second > nSince;
}

std::unordered_set<sal_uInt64> SdXImpressDocument::takeVectorDirtyObjects(const SdrPage& rPage)
{
    VectorPartState* pState = maVectorParts.find(vectorPartKeyOf(rPage));
    if (!pState)
        return {};

    std::unordered_set<sal_uInt64> aDirty;
    aDirty.swap(pState->maDirtyObjects);
    return aDirty;
}

bool SdXImpressDocument::recordVectorObjectContent(const SdrPage& rPage, sal_uInt64 nObjectId,
                                                   const VectorObjectContent& rContent)
{
    VectorPartState& rState = maVectorParts.get(vectorPartKeyOf(rPage));
    auto aIterator = rState.maObjectContent.find(nObjectId);
    if (aIterator != rState.maObjectContent.end() && aIterator->second == rContent)
        return false;

    rState.maObjectContent[nObjectId] = rContent;
    rState.maObjectChangeVersions[nObjectId] = rState.maVerTracker.countUp();
    return true;
}

const SdXImpressDocument::VectorObjectContent*
SdXImpressDocument::findVectorObjectContent(const SdrPage& rPage, sal_uInt64 nObjectId) const
{
    const VectorPartState* pState = maVectorParts.find(vectorPartKeyOf(rPage));
    if (!pState)
        return nullptr;
    auto aContent = pState->maObjectContent.find(nObjectId);
    return aContent != pState->maObjectContent.end() ? &aContent->second : nullptr;
}

void SdXImpressDocument::noteVectorObjectWritten(const SdrPage& rPage, sal_uInt64 nObjectId,
                                                 const VectorObjectContent& rContent)
{
    maVectorParts.get(vectorPartKeyOf(rPage)).maObjectContent[nObjectId] = rContent;
}

void SdXImpressDocument::forgetVectorObject(const SdrPage& rPage, sal_uInt64 nObjectId)
{
    VectorPartState* pState = maVectorParts.find(vectorPartKeyOf(rPage));
    if (!pState)
        return;

    pState->maObjectContent.erase(nObjectId);
    pState->maObjectChangeVersions.erase(nObjectId);
}

void SdXImpressDocument::countUpVectorOrder(const SdrPage& rPage)
{
    if (VectorPartState* pState = maVectorParts.find(vectorPartKeyOf(rPage)))
        pState->maVerTracker.countUpOrder();
}

std::vector<sal_uInt64> SdXImpressDocument::getVectorRecordedIds(const SdrPage& rPage) const
{
    const VectorPartState* pState = maVectorParts.find(vectorPartKeyOf(rPage));
    if (!pState)
        return {};

    std::vector<sal_uInt64> aIds;
    aIds.reserve(pState->maObjectContent.size());
    for (const auto& rRecorded : pState->maObjectContent)
        aIds.push_back(rRecorded.first);
    return aIds;
}

bool SdXImpressDocument::recordVectorPaintOrder(const SdrPage& rPage,
                                                const std::vector<sal_uInt64>& rOrder)
{
    VectorPartState& rState = maVectorParts.get(vectorPartKeyOf(rPage));
    const bool bMoved = rState.moPaintOrder.has_value() && *rState.moPaintOrder != rOrder;
    rState.moPaintOrder = rOrder;
    if (bMoved)
        rState.maVerTracker.countUpOrder();
    return bMoved;
}

std::unordered_set<sal_uInt64>
SdXImpressDocument::recordVectorParents(const SdrPage& rPage,
                                        std::unordered_map<sal_uInt64, sal_uInt64>&& rParentOf)
{
    VectorPartState& rState = maVectorParts.get(vectorPartKeyOf(rPage));
    std::unordered_set<sal_uInt64> aChanged;
    if (rState.moParentOf)
    {
        const std::unordered_map<sal_uInt64, sal_uInt64>& rBefore = *rState.moParentOf;
        for (const auto& [nObject, nParent] : rParentOf)
        {
            const auto aBefore = rBefore.find(nObject);
            if (aBefore == rBefore.end())
                aChanged.insert(nParent);
            else if (aBefore->second != nParent)
            {
                aChanged.insert(nParent);
                aChanged.insert(aBefore->second);
            }
        }
        for (const auto& [nObject, nParent] : rBefore)
            if (!rParentOf.contains(nObject))
                aChanged.insert(nParent);
        // the page is no group, its own entry is looked at on its own terms
        aChanged.erase(0);
    }
    rState.moParentOf = std::move(rParentOf);
    return aChanged;
}

namespace
{
/// The id of the entry that stands for the page itself. The unique id of an object counts up
/// from 1, so zero names no object, and an object that sits directly on the page already gives
/// zero as its parent.
constexpr sal_Int64 constPageEntryId = 0;

/// The parent an entry names when it sits under nothing. No entry carries this id, so a walk
/// up the parents ends here.
constexpr sal_Int64 constNoParentId = -1;

/// The id of the entry carrying the text of the edit running in the view with the given id.
/// An object's unique id counts up from 1, the page is zero and minus one stands for no parent,
/// so these start below that and collide with none of them. Several views can edit at once,
/// even the same object, so the id comes from the view.
constexpr sal_Int64 textEditEntryId(sal_Int32 nViewId) { return -2 - sal_Int64(nViewId); }
constexpr sal_uInt64 textEditEntryKey(sal_Int32 nViewId)
{
    return sal_uInt64(textEditEntryId(nViewId));
}

/// True for the key of an entry that carries a running text edit. An object's unique id counts
/// up from 1 and the page is zero, so such an entry is the only one with a negative id.
constexpr bool isTextEditEntryKey(sal_uInt64 nKey) { return sal_Int64(nKey) < 0; }

/// The page list a vector-rendering part index addresses.
constexpr sal_Int32 constVectorModeSlides = 0;
constexpr sal_Int32 constVectorModeMasterPages = 1;
constexpr sal_Int32 constVectorModeNotesPages = 2;

/// The page the vector view draws the object on: its own, or for an object on the page of a chart
/// active in place, the page that holds the chart.
const SdrPage* pageDrawnOn(const SdrObject& rObject)
{
    const SdrObject* pOutermost = &rObject;
    while (const SdrObject* pHolder = svx::vector::holderOf(*pOutermost))
        pOutermost = pHolder;
    return pOutermost->getSdrPageFromSdrObject();
}

/// The views render the changed part from vector primitives only if
/// they asked for them, so each view's callback handler decides itself
/// whether to push a delta. The part is named by its id, the page GUID.
void notifyViewsVectorPartChanged(const SfxObjectShell* pDocShell, const SdrPage& rPage,
                                  sal_Int32 nMode)
{
    KitHelper::notifyVectorPartChanged(pDocShell, rPage.GetGuid().getString(), nMode);
}

/// Position of a master page in the master-page list of the standard
/// pages, or -1 when the document does not hold it.
sal_Int32 findMasterPageIndex(SdDrawDocument& rDocument, const SdPage* pMasterPage)
{
    const sal_uInt16 nCount = rDocument.GetMasterSdPageCount(PageKind::Standard);
    for (sal_uInt16 nIndex = 0; nIndex < nCount; ++nIndex)
    {
        if (rDocument.GetMasterSdPage(nIndex, PageKind::Standard) == pMasterPage)
            return nIndex;
    }
    return -1;
}

/// True when the master object is not painted behind a slide: a layout prototype such as the
/// title or outline placeholder, a text placeholder of the master such as the subtitle of a
/// layout, or an empty presentation object with neither fill nor line. All of these hold for
/// every slide that uses the master.
bool isHiddenBehindSlide(const SdrObject& rObject)
{
    if (rObject.IsNotVisibleAsMaster())
        return true;
    // A page object on a master shows a page in the master's own view only, which is what the
    // office does with it as well.
    if (dynamic_cast<const SdrPageObj*>(&rObject))
        return true;
    if (rObject.IsEmptyPresObj() && !(rObject.HasFillStyle() || rObject.HasLineStyle()))
        return true;
    // A text placeholder of the master holds its prompt text, which is shown only while the
    // master is edited, the same as SdPage::checkVisibility does. The header, the footer, the
    // date and the slide number are shown behind the slide as the slide's settings say.
    if (rObject.GetObjInventor() == SdrInventor::Default
        && rObject.GetObjIdentifier() == SdrObjKind::Text)
    {
        const SdPage* pPage = dynamic_cast<const SdPage*>(rObject.getSdrPageFromSdrObject());
        if (pPage && pPage->IsMasterPage())
        {
            const PresObjKind eKind = pPage->GetPresObjKind(const_cast<SdrObject*>(&rObject));
            if (eKind != PresObjKind::NONE && eKind != PresObjKind::Header
                && eKind != PresObjKind::Footer && eKind != PresObjKind::DateTime
                && eKind != PresObjKind::SlideNumber)
                return true;
        }
    }
    // A member of a group that is hidden is hidden with it.
    const SdrObject* pParent = svx::vector::holderOf(rObject);
    return pParent && isHiddenBehindSlide(*pParent);
}

/// True when the object, or a member of it when it is a group, holds text with a field. A field
/// resolves against the page being drawn, so the object looks different behind each slide.
bool hasTextField(const SdrObject& rObject)
{
    if (const SdrTextObj* pTextObject = DynCastSdrTextObj(&rObject))
    {
        // A table holds one text per cell, so every text of the object is asked.
        for (sal_Int32 nText = 0; nText < pTextObject->getTextCount(); ++nText)
        {
            const SdrText* pText = pTextObject->getText(nText);
            const OutlinerParaObject* pParaObject
                = pText ? pText->GetOutlinerParaObject() : nullptr;
            if (pParaObject && pParaObject->GetTextObject().HasField())
                return true;
        }
    }
    if (const SdrObjList* pChildren = svx::vector::membersOf(rObject))
    {
        for (size_t i = 0; i < pChildren->GetObjCount(); ++i)
        {
            const SdrObject* pChild = pChildren->GetObj(i);
            if (pChild && hasTextField(*pChild))
                return true;
        }
    }
    return false;
}

/// True when the master object looks different behind each slide, so each slide carries its
/// own copy of it: the header, footer, date and slide number placeholders, and any object whose
/// text holds a field.
bool isSlideDependent(const SdPage& rMasterPage, SdrObject& rObject)
{
    switch (rMasterPage.GetPresObjKind(&rObject))
    {
        case PresObjKind::Header:
        case PresObjKind::Footer:
        case PresObjKind::DateTime:
        case PresObjKind::SlideNumber:
            return true;
        default:
            return hasTextField(rObject);
    }
}

/// True when the slide shows the master placeholder of that kind. The header, footer, date and
/// slide number are turned on and off per slide.
bool slideShowsPlaceholder(const SdPage& rPage, PresObjKind eKind)
{
    const sd::HeaderFooterSettings& rSettings = rPage.getHeaderFooterSettings();
    switch (eKind)
    {
        case PresObjKind::Header:
            return rSettings.mbHeaderVisible;
        case PresObjKind::Footer:
            return rSettings.mbFooterVisible;
        case PresObjKind::DateTime:
            return rSettings.mbDateTimeVisible;
        case PresObjKind::SlideNumber:
            return rSettings.mbSlideNumberVisible;
        default:
            return true;
    }
}

/// A part index paired with the mode that says which page list the index addresses.
struct VectorPartAddress
{
    sal_Int32 mnPart = 0;
    sal_Int32 mnMode = 0;
};

/// The part and mode a request names the page by, or nothing for a page vector rendering does
/// not serve. A slide and its notes page sit next to each other in the document's own list, so
/// one index names either in its own list. A master page is named by its place in the master
/// list.
std::optional<VectorPartAddress> partAndModeOfPage(const SdPage* pPage)
{
    if (!pPage || pPage->GetPageNum() == 0)
        return {};

    if (pPage->GetPageKind() == PageKind::Notes && !pPage->IsMasterPage())
        return VectorPartAddress{ sal_Int32((pPage->GetPageNum() - 1) / 2),
                                  constVectorModeNotesPages };

    if (pPage->GetPageKind() != PageKind::Standard)
        return {};

    if (!pPage->IsMasterPage())
        return VectorPartAddress{ sal_Int32((pPage->GetPageNum() - 1) / 2),
                                  constVectorModeSlides };

    auto& rDocument = static_cast<SdDrawDocument&>(pPage->getSdrModelFromSdrPage());
    const sal_Int32 nMasterPart = findMasterPageIndex(rDocument, pPage);
    if (nMasterPart >= 0)
        return VectorPartAddress{ nMasterPart, constVectorModeMasterPages };

    return {};
}

/// Marks the object and, when it is a group, everything inside it.
void markSubtreeDirty(SdXImpressDocument::VectorPartState& rState, const SdrObject* pObject)
{
    rState.maDirtyObjects.insert(svx::vector::idOf(*pObject));

    if (const SdrObjList* pChildren = svx::vector::membersOf(*pObject))
    {
        for (size_t i = 0; i < pChildren->GetObjCount(); ++i)
        {
            if (const SdrObject* pChild = pChildren->GetObj(i))
                markSubtreeDirty(rState, pChild);
        }
    }
}

/// Forgets what was recorded for the object and everything inside it.
void forgetSubtree(SdXImpressDocument::VectorPartState& rState, const SdrObject* pObject)
{
    rState.maObjectContent.erase(svx::vector::idOf(*pObject));
    rState.maObjectChangeVersions.erase(svx::vector::idOf(*pObject));
    rState.maDirtyObjects.erase(svx::vector::idOf(*pObject));

    if (const SdrObjList* pChildren = svx::vector::membersOf(*pObject))
    {
        for (size_t i = 0; i < pChildren->GetObjCount(); ++i)
        {
            if (const SdrObject* pChild = pChildren->GetObj(i))
                forgetSubtree(rState, pChild);
        }
    }
}

/// Marks the objects a change touched, so the next write looks at them again and counts the
/// part's version up for those that differ. A hint for a group covers the objects inside it,
/// and an object that moves marks the groups above it, whose boxes move with it. An insertion
/// or a removal shows in the paint order, which the next write compares as a whole, so it is
/// the write that counts the version up for it.
void recordObjectChange(SdXImpressDocument::VectorPartState& rState, const SdrObject* pObject,
                        SdrHintKind eKind)
{
    if (eKind == SdrHintKind::ObjectRemoved)
    {
        forgetSubtree(rState, pObject);
        return;
    }

    markSubtreeDirty(rState, pObject);

    for (const SdrObject* pParent = pObject->getParentSdrObjectFromSdrObject(); pParent;
         pParent = pParent->getParentSdrObjectFromSdrObject())
        rState.maDirtyObjects.insert(svx::vector::idOf(*pParent));
}

/// Marks the page entry for comparison. The next write compares it against what was written
/// last and counts the version up only when it differs, so a property set to its current value
/// is not sent.
void recordMasterChange(SdXImpressDocument::VectorPartState& rState)
{
    rState.mbPageDirty = true;
}

/// The state of the part of rPage while a client may hold the part, and nullptr for a part that
/// no answer served yet or that was forgotten since. The first answer for such a part carries
/// the whole part and builds every entry from the document, so a change is recorded only for a
/// part that is served.
SdXImpressDocument::VectorPartState* servedPartOf(
    svx::vector::PartTable<tools::Guid, SdXImpressDocument::VectorPartState>& rVectorParts,
    const SdrPage& rPage)
{
    SdXImpressDocument::VectorPartState* pState = rVectorParts.find(vectorPartKeyOf(rPage));
    if (!pState || !pState->maVerTracker.isServed())
        return nullptr;
    return pState;
}

// A slide's presentation info changed, so tell every view of the document.
// The payload names the reason, "gifupdate" or "videoupdate", and the changed part.
void notifyViewsPresentationInfoChanged(const SfxObjectShell* pDocShell, sal_Int32 nPart,
                                        std::string_view aReason)
{
    if (!comphelper::COKit::isActive() || !pDocShell)
        return;

    ::tools::JsonWriter aWriter;
    aWriter.put("reason", aReason);
    aWriter.put("part", nPart);
    const OString aPayload = aWriter.finishAndGetAsOString();

    SfxViewShell* pShell = SfxViewShell::GetFirst(false);
    while (pShell)
    {
        if (pShell->GetObjectShell() == pDocShell)
            pShell->viewCallback(COKitCallbackType::PRESENTATION_INFO, aPayload);
        pShell = SfxViewShell::GetNext(*pShell, false);
    }
}

/// The notes page of a slide shows the slide in its page object, so a change on the slide is a
/// change of that object, recorded on the part of the notes page. The write that follows compares
/// the object and counts the version up only when what it shows really differs.
void recordSlidePreviewChange(
    SdDrawDocument& rDocument, const SfxObjectShell* pDocShell,
    svx::vector::PartTable<tools::Guid, SdXImpressDocument::VectorPartState>& rVectorParts,
    sal_Int32 nSlide)
{
    if (nSlide < 0 || nSlide >= rDocument.GetSdPageCount(PageKind::Notes))
        return;

    SdPage* pNotesPage = rDocument.GetSdPage(sal_uInt16(nSlide), PageKind::Notes);
    const SdPage* pSlide = rDocument.GetSdPage(sal_uInt16(nSlide), PageKind::Standard);
    if (!pNotesPage || !pSlide)
        return;

    SdXImpressDocument::VectorPartState* pState = servedPartOf(rVectorParts, *pNotesPage);
    if (!pState)
        return;

    // Every page object on the notes page that shows the slide, whether or not it is the one
    // the layout placed there.
    bool bShown = false;
    for (size_t i = 0; i < pNotesPage->GetObjCount(); ++i)
    {
        const auto* pPageObject = dynamic_cast<const SdrPageObj*>(pNotesPage->GetObj(i));
        if (!pPageObject || pPageObject->GetReferencedPage() != pSlide)
            continue;
        pState->maDirtyObjects.insert(pPageObject->GetUniqueID());
        bShown = true;
    }
    if (bShown)
        notifyViewsVectorPartChanged(pDocShell, *pNotesPage, constVectorModeNotesPages);
}

/// A master change shows on every page that uses the master, so raise those pages' versions,
/// remember it and tell the views. A slide master serves the slides and a notes master the
/// notes pages. A master's page number is a place in the master list, so it names no page.
void bumpMasterChangeForUsers(
    SdDrawDocument& rDocument, const SfxObjectShell* pDocShell,
    svx::vector::PartTable<tools::Guid, SdXImpressDocument::VectorPartState>& rVectorParts,
    const SdPage* pMasterPage, const SdrObject* pChangedObject = nullptr)
{
    const PageKind ePageKind = pMasterPage->GetPageKind();
    if (ePageKind != PageKind::Standard && ePageKind != PageKind::Notes)
        return;
    const sal_Int32 nMode
        = ePageKind == PageKind::Standard ? constVectorModeSlides : constVectorModeNotesPages;

    const sal_uInt16 nPageCount = rDocument.GetSdPageCount(ePageKind);
    for (sal_uInt16 nPage = 0; nPage < nPageCount; ++nPage)
    {
        const SdPage* pUserPage = rDocument.GetSdPage(nPage, ePageKind);
        if (pUserPage && pUserPage->TRG_HasMasterPage()
            && &pUserPage->TRG_GetMasterPage() == pMasterPage)
        {
            if (SdXImpressDocument::VectorPartState* pState
                = servedPartOf(rVectorParts, *pUserPage))
            {
                if (pChangedObject)
                {
                    // A slide draws its master from the master part, so a changed master
                    // object reaches it through that part. What the slide carries of the
                    // master is its own copy of each placeholder that reads differently on
                    // each slide, so the changed object is looked at again on the slide and
                    // the version moves only when such a copy changed. A notes page still
                    // carries its master inline, so its version moves outright.
                    if (nMode != constVectorModeSlides)
                        recordMasterChange(*pState);
                    markSubtreeDirty(*pState, pChangedObject);
                }
                else
                {
                    // The master's own properties changed. Its background travels with the
                    // page entry of every page that uses it.
                    recordMasterChange(*pState);
                }
                notifyViewsVectorPartChanged(pDocShell, *pUserPage, nMode);
            }
            if (nMode == constVectorModeSlides)
                recordSlidePreviewChange(rDocument, pDocShell, rVectorParts, nPage);
        }
    }
}

/// Invalidates the pages at the indexes in rPages whole on every view of the document, whatever
/// mode the view is in. nMode is the edit mode of the page list that holds the pages. A slide shows
/// on its notes page too, through the slide preview there, so for slides the notes pages at the
/// same indexes are invalidated in the notes mode as well.
void invalidatePagesWhole(const SfxObjectShell* pDocShell, const std::vector<sal_uInt16>& rPages,
                          int nMode)
{
    SfxViewShell* pShell = SfxViewShell::GetFirst(false);
    while (pShell)
    {
        if (pShell->GetObjectShell() == pDocShell)
        {
            for (const sal_uInt16 nPage : rPages)
            {
                pShell->viewInvalidateTilesCallback(nullptr, nPage, nMode);
                if (nMode == constVectorModeSlides)
                    pShell->viewInvalidateTilesCallback(nullptr, nPage,
                                                        constVectorModeNotesPages);
            }
        }
        pShell = SfxViewShell::GetNext(*pShell, false);
    }
}

/// The master changed, and it shows on every page that uses it. Each such page is invalidated on
/// every view of the document, in the edit mode of the page list that holds it, whatever mode the
/// view is in. pChangedArea is the area of the master that changed, in 1/100 mm, or nullptr when
/// the master's own properties changed, such as its background, and the whole page changed. A
/// slide master shows on the notes page of each of its slides too, through the slide preview
/// there, so the preview on those notes pages is invalidated in the notes mode. A notes master
/// shows on its notes pages only.
void invalidateTilesOfMasterUsers(SdDrawDocument& rDocument, const SfxObjectShell* pDocShell,
                                  const SdPage* pMasterPage,
                                  const tools::Rectangle* pChangedArea = nullptr)
{
    if (!comphelper::COKit::isActive() || !pDocShell)
        return;

    const PageKind ePageKind = pMasterPage->GetPageKind();
    if (ePageKind != PageKind::Standard && ePageKind != PageKind::Notes)
        return;
    const int nMode
        = ePageKind == PageKind::Standard ? constVectorModeSlides : constVectorModeNotesPages;

    // The area to invalidate on a page that uses the master, in twips. It is absent when the whole
    // page is invalidated.
    std::optional<tools::Rectangle> oArea;
    if (pChangedArea)
        oArea = o3tl::convert(*pChangedArea, o3tl::Length::mm100, o3tl::Length::twip);

    // Each page that uses the master, with the area of the slide preview on its notes page for a
    // slide. The preview area is absent when the whole notes page is invalidated.
    std::vector<std::pair<sal_uInt16, std::optional<tools::Rectangle>>> aUserPages;
    const sal_uInt16 nPageCount = rDocument.GetSdPageCount(ePageKind);
    for (sal_uInt16 nPage = 0; nPage < nPageCount; ++nPage)
    {
        const SdPage* pUserPage = rDocument.GetSdPage(nPage, ePageKind);
        if (!pUserPage || !pUserPage->TRG_HasMasterPage()
            || &pUserPage->TRG_GetMasterPage() != pMasterPage)
            continue;
        std::optional<tools::Rectangle> oPreviewArea;
        if (pChangedArea && nMode == constVectorModeSlides)
        {
            SdPage* pNotesPage = rDocument.GetSdPage(nPage, PageKind::Notes);
            if (SdrObject* pPreview = pNotesPage ? pNotesPage->GetPresObj(PresObjKind::Page)
                                                 : nullptr)
                oPreviewArea = o3tl::convert(pPreview->GetCurrentBoundRect(),
                                             o3tl::Length::mm100, o3tl::Length::twip);
        }
        aUserPages.emplace_back(nPage, oPreviewArea);
    }
    if (aUserPages.empty())
        return;

    SfxViewShell* pShell = SfxViewShell::GetFirst(false);
    while (pShell)
    {
        if (pShell->GetObjectShell() == pDocShell)
        {
            for (const auto& [nPage, oPreviewArea] : aUserPages)
            {
                pShell->viewInvalidateTilesCallback(oArea ? &*oArea : nullptr, nPage, nMode);
                if (nMode == constVectorModeSlides)
                    pShell->viewInvalidateTilesCallback(oPreviewArea ? &*oPreviewArea : nullptr,
                                                        nPage, constVectorModeNotesPages);
            }
        }
        pShell = SfxViewShell::GetNext(*pShell, false);
    }
}
}

void SdXImpressDocument::invalidatePageWhole(const SdPage& rPage)
{
    if (!mpDocShell)
        return;

    const auto oPart = partAndModeOfPage(&rPage);
    if (!oPart || oPart->mnMode == constVectorModeMasterPages)
        return;

    invalidatePagesWhole(mpDocShell, { sal_uInt16(oPart->mnPart) }, oPart->mnMode);
}

void SdXImpressDocument::notifyTextEditChanged(const SdrObject& rEdited)
{
    if (!mpDoc || !mpDocShell)
        return;

    const SdPage* pPage = dynamic_cast<const SdPage*>(pageDrawnOn(rEdited));
    const auto oPart = partAndModeOfPage(pPage);
    if (!oPart)
        return;

    // The write that follows looks at the text and counts the version up when it moved, which
    // is what makes the client take the delta rather than drop it as one it already holds.
    notifyViewsVectorPartChanged(mpDocShell, *pPage, oPart->mnMode);
}

bool SdXImpressDocument::takeVectorPageDirty(const SdrPage& rPage)
{
    VectorPartState* pState = maVectorParts.find(vectorPartKeyOf(rPage));
    if (!pState)
        return true;
    VectorPartState& rState = *pState;
    const bool bDirty = rState.mbPageDirty || !rState.moPageContent;
    rState.mbPageDirty = false;
    return bDirty;
}

bool SdXImpressDocument::recordVectorPageContent(const SdrPage& rPage,
                                                 const VectorObjectContent& rContent,
                                                 const OString& rMasterPartId,
                                                 const std::vector<sal_Int32>& rMasterHiddenLayers)
{
    VectorPartState& rState = maVectorParts.get(vectorPartKeyOf(rPage));
    const bool bMoved = rState.moPageContent
                        && (!(*rState.moPageContent == rContent)
                            || rState.maPageMasterPartId != rMasterPartId
                            || rState.maPageMasterHiddenLayers != rMasterHiddenLayers);
    rState.moPageContent = rContent;
    rState.maPageMasterPartId = rMasterPartId;
    rState.maPageMasterHiddenLayers = rMasterHiddenLayers;
    if (bMoved)
        rState.mnMasterChangeVersion = rState.maVerTracker.countUp();
    return bMoved;
}

bool SdXImpressDocument::isVectorMasterChangedSince(const SdrPage& rPage,
                                                    svx::vector::Version nSince) const
{
    const VectorPartState* pState = maVectorParts.find(vectorPartKeyOf(rPage));
    return pState && pState->mnMasterChangeVersion > nSince;
}

void SdXImpressDocument::Notify( SfxBroadcaster& rBC, const SfxHint& rHint )
{
    // a style passes the changes of its parents on, so this hears every change of the attributes
    // new shapes take from it
    if (const auto aStyle = std::find_if(maShapeStyleKeys.begin(), maShapeStyleKeys.end(),
                                         [&rBC](const auto& rKnown) { return rKnown.first == &rBC; });
        aStyle != maShapeStyleKeys.end())
    {
        if (rHint.GetId() == SfxHintId::Dying)
            maShapeStyleKeys.erase(aStyle);
        else if (rHint.GetId() == SfxHintId::DataChanged)
            shapeStyleChanged(*aStyle->first);
        return;
    }

    if (mpDoc && rHint.GetId() == SfxHintId::ThisIsAnSfxEventHint)
    {
        // The content hash on each slide describes the slide as the document was last written.
        switch (static_cast<const SfxEventHint&>(rHint).GetEventId())
        {
            case SfxEventHintId::LoadFinished:
                // The hashes a file holds describe its slides when this product wrote the file.
                // Another program may have changed a slide and left the hash, so the hashes of
                // a file it wrote are dropped. A slide that holds no hash gets one when its
                // hash is first asked for.
                if (!isLastWrittenByThisProduct(*this))
                    sd::ClearSlideContentHashes(*mpDoc);
                break;
            case SfxEventHintId::SaveDoc:
            case SfxEventHintId::SaveAsDoc:
            case SfxEventHintId::SaveToDoc:
                // The hashes are made anew for the write.
                sd::UpdateSlideContentHashes(*mpDoc, /*bOnlyMissing=*/false);
                break;
            default:
                break;
        }
    }

    if( mpDoc )
    {
        const auto* pAnimationsHint = rHint.GetId() == SfxHintId::NONE
                                          ? dynamic_cast<const SdAnimationsChangedHint*>(&rHint)
                                          : nullptr;
        if (pAnimationsHint)
        {
            // the motion paths travel with the objects they move, and an effect that came,
            // went or changed may have been on any object of the slide, so all are looked at
            // again and the ones whose paths stand still are found equal and not sent
            const SdPage& rPage = pAnimationsHint->GetPage();
            if (const auto oPart = partAndModeOfPage(&rPage);
                oPart && oPart->mnMode == constVectorModeSlides)
            {
                SdXImpressDocument::VectorPartState& rState
                    = maVectorParts.get(vectorPartKeyOf(rPage));
                for (const rtl::Reference<SdrObject>& pObject : rPage)
                    markSubtreeDirty(rState, pObject.get());
                notifyViewsVectorPartChanged(mpDocShell, rPage, oPart->mnMode);
            }
        }
        else if (rHint.GetId() == SfxHintId::ThisIsAnSdrHint)
        {
            const SdrHint* pSdrHint = static_cast<const SdrHint*>( &rHint );
            if( hasEventListeners() )
            {
                document::EventObject aEvent;
                if( SvxUnoDrawMSFactory::createEvent( mpDoc, pSdrHint, aEvent ) )
                    notifyEvent( aEvent );
            }

            // A changed, inserted or removed object changes the vector
            // content of its slide, so count that slide's version up.
            const SdrHintKind eKind = pSdrHint->GetKind();
            if (eKind == SdrHintKind::ObjectChange
                || eKind == SdrHintKind::ObjectInserted
                || eKind == SdrHintKind::ObjectRemoved)
            {
                if (const SdrObject* pObject = pSdrHint->GetObject())
                {
                    const SdPage* pPage
                        = dynamic_cast<const SdPage*>(pObject->getSdrPageFromSdrObject());
                    if (pPage && pPage->IsMasterPage())
                    {
                        // A master page follows its source until an edit, and this change is
                        // one, so the master page becomes the document's own design.
                        sd::SlideLink::MarkOwnDesignOnEdit(*mpDoc, *pPage);

                        // The master shows on every page that uses it, and a
                        // slide master is a part of its own in master view.
                        bumpMasterChangeForUsers(*mpDoc, mpDocShell, maVectorParts, pPage,
                                                 pObject);
                        // An object that comes or goes also appears on, or leaves, every page
                        // that uses the master, so its area is invalidated on those pages.
                        if (eKind != SdrHintKind::ObjectChange)
                        {
                            const ::tools::Rectangle aArea = pObject->GetCurrentBoundRect();
                            invalidateTilesOfMasterUsers(*mpDoc, mpDocShell, pPage, &aArea);
                        }

                        if (pPage->GetPageKind() == PageKind::Standard)
                        {
                            if (VectorPartState* pState = servedPartOf(maVectorParts, *pPage))
                            {
                                recordObjectChange(*pState, pObject, eKind);
                                notifyViewsVectorPartChanged(mpDocShell, *pPage,
                                                             constVectorModeMasterPages);
                            }

                            // The master videos of every slide using this master changed.
                            if (dynamic_cast<const SdrMediaObj*>(pObject))
                                notifyViewsPresentationInfoChanged(mpDocShell, 0, "videoupdate");
                        }
                    }
                    else if (const auto oPart = partAndModeOfPage(pPage))
                    {
                        // A page keeps the content its source gave it until an edit, and
                        // this change is one, so the link of the slide is marked as edited.
                        if (oPart->mnMode == constVectorModeSlides)
                            sd::SlideLink::MarkEdited(*mpDoc, oPart->mnPart);

                        if (VectorPartState* pState = servedPartOf(maVectorParts, *pPage))
                        {
                            recordObjectChange(*pState, pObject, eKind);
                            notifyViewsVectorPartChanged(mpDocShell, *pPage, oPart->mnMode);
                        }

                        // An animated image or a video came, went or moved,
                        // so re-send the presentation info. A move arrives
                        // coalesced, and only the slides have such info.
                        if (oPart->mnMode == constVectorModeSlides)
                        {
                            recordSlidePreviewChange(*mpDoc, mpDocShell, maVectorParts,
                                                     oPart->mnPart);
                            if (const SdrGrafObj* pGraphicObject
                                    = dynamic_cast<const SdrGrafObj*>(pObject))
                            {
                                if (pGraphicObject->GetGraphic().IsAnimated())
                                    notifyViewsPresentationInfoChanged(mpDocShell, oPart->mnPart,
                                                                       "gifupdate");
                            }
                            else if (dynamic_cast<const SdrMediaObj*>(pObject))
                            {
                                notifyViewsPresentationInfoChanged(mpDocShell, oPart->mnPart,
                                                                   "videoupdate");
                            }
                        }
                    }
                }
            }
            else if (eKind == SdrHintKind::BeginEdit || eKind == SdrHintKind::EndEdit)
            {
                // The entry carrying the text comes and goes with the edit, so the set of
                // entries moved, and the object it runs on starts and stops hiding its own
                // text. An edit that changes no text says nothing else, so both are noted here.
                if (const SdrObject* pObject = pSdrHint->GetObject())
                {
                    const SdPage* pPage
                        = dynamic_cast<const SdPage*>(pObject->getSdrPageFromSdrObject());
                    const auto oPart = partAndModeOfPage(pPage);
                    VectorPartState* pState
                        = oPart ? servedPartOf(maVectorParts, *pPage) : nullptr;
                    if (pState)
                    {
                        pState->maVerTracker.countUpOrder();
                        recordObjectChange(*pState, pObject, SdrHintKind::ObjectChange);
                        notifyViewsVectorPartChanged(mpDocShell, *pPage, oPart->mnMode);
                    }
                }
            }
            else if (eKind == SdrHintKind::PageOrderChange)
            {
                // This hint also announces a change to the page's own
                // properties, such as its background fill. The background
                // travels with the master page content, so it is
                // remembered as a master change.
                const SdPage* pPage = dynamic_cast<const SdPage*>(pSdrHint->GetPage());
                if (pPage && !pPage->IsInserted())
                {
                    // The page left the document, so its recorded content is dropped. For a
                    // part that is served the version and the push mark stay, because an undo
                    // or a redo brings the same page back under the same id, and its versions
                    // keep counting from where they were. A part that no client holds is
                    // dropped with its versions, and it starts above them when it comes back.
                    const tools::Guid& rKey = vectorPartKeyOf(*pPage);
                    if (maVectorParts.isServed(rKey))
                        maVectorParts.keepVersionsOnly(rKey);
                    else
                        maVectorParts.forget(rKey);

                    // A master page that left the document is the document's own design no
                    // more, so one that comes in later under its identifier follows its source.
                    if (pPage->IsMasterPage() && pPage->GetPageKind() == PageKind::Standard)
                        mpDoc->GetSlideLinkManager().ForgetOwnDesign(*pPage);
                }
                else if (pPage && pPage->IsMasterPage())
                {
                    // A changed background is an edit of the master page as well.
                    sd::SlideLink::MarkOwnDesignOnEdit(*mpDoc, *pPage);

                    bumpMasterChangeForUsers(*mpDoc, mpDocShell, maVectorParts, pPage);
                    invalidateTilesOfMasterUsers(*mpDoc, mpDocShell, pPage);

                    // In master view the master is the page itself, so its
                    // background is part of its own master-page content.
                    if (pPage->GetPageKind() == PageKind::Standard)
                    {
                        if (VectorPartState* pState = servedPartOf(maVectorParts, *pPage))
                        {
                            recordMasterChange(*pState);
                            notifyViewsVectorPartChanged(mpDocShell, *pPage,
                                                         constVectorModeMasterPages);
                        }
                    }
                }
                else if (const auto oPart = partAndModeOfPage(pPage))
                {
                    // The link list names the master page of each linked slide, and this hint
                    // also announces a slide that takes another master page.
                    if (oPart->mnMode == constVectorModeSlides)
                        mpDoc->GetSlideLinkManager().NotifyLinksIfChanged();

                    // The background travels with the page entry.
                    if (VectorPartState* pState = servedPartOf(maVectorParts, *pPage))
                    {
                        recordMasterChange(*pState);
                        notifyViewsVectorPartChanged(mpDocShell, *pPage, oPart->mnMode);
                    }
                    if (oPart->mnMode == constVectorModeSlides)
                        recordSlidePreviewChange(*mpDoc, mpDocShell, maVectorParts, oPart->mnPart);
                }
            }

            if( pSdrHint->GetKind() == SdrHintKind::ModelCleared )
            {
                if( mpDoc )
                    EndListening( *mpDoc );
                mpDoc = nullptr;
                mpDocShell = nullptr;
            }
        }
        else
        {
            // did our SdDrawDocument just died?
            if(rHint.GetId() == SfxHintId::Dying)
            {
                // yes, so we ask for a new one
                if( mpDocShell )
                {
                    SdDrawDocument *pNewDoc = mpDocShell->GetDoc();

                    // is there a new one?
                    if( pNewDoc != mpDoc )
                    {
                        mpDoc = pNewDoc;
                        if(mpDoc)
                            StartListening( *mpDoc );
                    }
                }
            }
        }
    }
    SfxBaseModel::Notify( rBC, rHint );
}

namespace
{
/// Serializes a Draw or Impress page to JSON primitives. The page is named by its part id, the
/// page GUID, in the page list nMode names.
class VectorContentWriter
{
    static constexpr double constTwipConversionFactor
        = o3tl::convert(1.0, o3tl::Length::mm100, o3tl::Length::twip);

public:
    VectorContentWriter(SdDrawDocument* pDocument, SdXImpressDocument* pModel, OString aPartId,
                        sal_Int32 nMode = constVectorModeSlides)
        : mpDocument(pDocument)
        , mpModel(pModel)
        , maPartId(std::move(aPartId))
        , mnMode(nMode)
    {
    }

    /// A since-version other than Version::Whole asks for a delta against that version rather
    /// than the full page. Set before writing.
    void setSinceVersion(svx::vector::Version nSinceVersion) { mnSinceVersion = nSinceVersion; }

    bool isDelta() const { return mnSinceVersion != svx::vector::Version::Whole; }

    /// The page is written as a thumbnail, as a slide show shows it, with images of nDpi pixels
    /// to the inch.
    void setThumbnail(sal_Int32 nDpi)
    {
        mbThumbnail = true;
        mnThumbnailDpi = nDpi;
    }

    /// The page the request names, or nullptr when the document holds no such page or the mode
    /// is one this writer does not serve. Resolved once, and later calls return the same page.
    SdPage* resolvePage()
    {
        if (!mbResolved)
        {
            mpPage = resolveCurrentPage();
            mbResolved = true;
        }
        return mpPage;
    }

    /// Compares the objects, the page entry and the text edit entries of the page against what
    /// was written last, and counts the part's version up for what differs. A change only marks
    /// what it touched as possibly different, and this comparison decides whether the version
    /// moves.
    void resolve(tools::JsonWriter& rWriter, SdPage* pPage)
    {
        setupProcessor(rWriter, pPage);
        resolveDirtyObjects(pPage);
        resolvePageContent(pPage);
        resolveTextEditEntry(pPage);
    }

    /// Writes the entries of the page as the "objects" array.
    void writeEntries(tools::JsonWriter& rWriter, SdPage* pPage)
    {
        // The page is the first painted object: its entry carries the background, the page
        // fill and the master page content, and the objects on the page follow it. A delta
        // carries the page entry whenever that content changed after the client's version.
        auto aObjectsArray = rWriter.startArray("objects");
        if (!isDelta() || mpModel->isVectorMasterChangedSince(*pPage, mnSinceVersion))
            writePageEntry(rWriter, pPage);
        writePageObjects(rWriter, pPage);

        // The text of a running edit is the last entry, so it draws over the object it runs on.
        // It changes with every keystroke, so a delta always carries it while an edit runs.
        writeTextEditEntry(rWriter, pPage);
    }

    /// Writes the entry of an object that is on no page yet, as drawn on that page, into the
    /// open array, as an object of the page would be written once inserted. The pictures of its
    /// 3D scenes have fScenePixelsPerTwip pixels to the twip, or their small first size at 0, and
    /// the quality fSceneQuality. The graphics it draws go into pGraphics where given, else among
    /// the others of the document.
    void writeObjectOnNoPage(tools::JsonWriter& rWriter, SdPage* pPage, SdrObject& rObject,
                             double fScenePixelsPerTwip = 0.0,
                             std::unordered_map<sal_Int64, Graphic>* pGraphics = nullptr,
                             double fSceneQuality = 1.0)
    {
        setupProcessor(rWriter, pPage);
        if (pGraphics)
            moProcessor->setBitmapCache(*pGraphics);
        // an object on no page is shown as it comes, so it brings the pictures of its scenes
        moProcessor->setWritesScenePictures(true);
        moProcessor->setWritesKnownScenesByKey(false);
        moProcessor->setScenePixelsPerUnit(fScenePixelsPerTwip);
        moProcessor->setSceneQuality(fSceneQuality);
        writeObjectEntry(rWriter, rObject, 0, contentOf(rObject));
        moProcessor->setSceneQuality(1.0);
    }

    /// Writes the entries a text object that is on no page yet would have on that page, with an
    /// edit of the view nViewId just begun on it, into the open array: its own, which shows none
    /// of its text, and the one carrying the edit.
    void writeTextEditOnNoPage(tools::JsonWriter& rWriter, SdPage* pPage, SdrTextObj& rObject,
                               sal_Int32 nViewId)
    {
        setupProcessor(rWriter, pPage);
        // the edit comes first, since the object grows to it
        const svx::vector::ObjectContent aEdit(
            svx::vector::emptyTextEditContentOf(rObject, maViewInformation));
        SdXImpressDocument::VectorObjectContent aContent(contentOf(rObject));
        aContent.mbTextEdit = true;
        writeObjectEntry(rWriter, rObject, 0, aContent);
        writeEditEntry(rWriter, nViewId, aEdit);
    }

    /// Writes the entries a shape that is on no page yet would have on that page into the open
    /// array: its own, and after it the one an edit of the view nViewId would have just begun on
    /// it, with the text it holds.
    void writeShapeOnNoPage(tools::JsonWriter& rWriter, SdPage* pPage, SdrTextObj& rObject,
                            sal_Int32 nViewId)
    {
        setupProcessor(rWriter, pPage);
        writeObjectEntry(rWriter, rObject, 0, contentOf(rObject));
        writeEditEntry(rWriter, nViewId,
                       svx::vector::emptyTextEditContentOf(rObject, maViewInformation));
    }

    /// Writes the entry of the edit of the view nViewId with that content into the open array.
    void writeEditEntry(tools::JsonWriter& rWriter, sal_Int32 nViewId,
                        const svx::vector::ObjectContent& rEdit)
    {
        auto pEntryNode = rWriter.startStruct();
        rWriter.put("id", textEditEntryId(nViewId));
        svx::vector::writeTextEditEntry(rWriter, nViewId, rEdit, *moProcessor);
    }

    /// Writes a self-contained thumbnail of the page. The versions and records of the part stay
    /// as they are. Each graphic is scaled down to its drawn size, and each font cut down to the
    /// characters drawn.
    void writeThumbnail(tools::JsonWriter& rWriter, SdPage* pPage)
    {
        // The text names a cut-down font by the id of its bytes, so a first write collects the
        // characters of every font. The objects are built once and the second write reuses them.
        drawinglayer::ResourceUsage aUsage;
        tools::JsonWriter aCollectingWriter;
        setupProcessor(aCollectingWriter, pPage);
        moProcessor->setResourceUsage(&aUsage);
        // a 3D scene is drawn at the pixels of the preview, which is self-contained
        moProcessor->setWritesScenePictures(true);
        moProcessor->setScenePixelsPerUnit(mnThumbnailDpi / 1440.0);
        writeThumbnailObjects(aCollectingWriter, pPage);
        // Only the usage is kept from the first write, its text is dropped.
        (void)aCollectingWriter.finishAndGetAsOString();

        const drawinglayer::VectorResourceCache& rResources = mpModel->getVectorResources();
        const std::map<sal_uInt64, drawinglayer::FontSubset> aSubsets
            = rResources.subsetFonts(aUsage);
        std::map<sal_uInt64, sal_uInt64> aFontIds;
        for (const auto& [nFontId, rSubset] : aSubsets)
            aFontIds.emplace(nFontId, rSubset.mnFontId);

        setupProcessor(rWriter, pPage);
        moProcessor->setFontIds(&aFontIds);
        moProcessor->setWritesScenePictures(true);
        moProcessor->setScenePixelsPerUnit(mnThumbnailDpi / 1440.0);
        rWriter.put("type", "vectorthumbnail");
        rWriter.put("mode", mnMode);
        rWriter.put("partId", maPartId);
        writeThumbnailObjects(rWriter, pPage);
        // The content is written in twips, 1440 to the inch.
        rResources.writeResources(rWriter, aUsage, mnThumbnailDpi / 1440.0, aSubsets);
    }

    void writeThumbnailObjects(tools::JsonWriter& rWriter, SdPage* pPage)
    {
        auto aObjectsArray = rWriter.startArray("objects");
        writePageEntry(rWriter, pPage);
        writePageObjects(rWriter, pPage);
    }

    /// Answer a request for a page the document does not hold with the header alone. A client
    /// whose page list has not caught up with a mode switch asks for a part that is not there,
    /// and an answer it can read lets it drop the request and ask again.
    void writeMissingPage(tools::JsonWriter& rWriter)
    {
        svx::vector::writeAnswerHeader(rWriter, /*bDelta*/ false, mnMode, maPartId,
                                       mpModel->getVectorEpoch());
    }

    void writeHeader(tools::JsonWriter& rWriter, SdPage* pPage)
    {
        svx::vector::writeAnswerHeader(rWriter, isDelta(), mnMode, pPage->GetGuid().getString(),
                                       mpModel->getVectorEpoch());
    }

    /// The order array lists every painted object id on the page in paint order: the page entry
    /// first, then each object with the objects inside a group right after the group. It is
    /// the authoritative object set and ordering for the part.
    void writeObjectOrder(tools::JsonWriter& rWriter, SdPage* pPage)
    {
        const std::vector<SdrObject*>& rObjects = partObjects(pPage);

        auto aOrderArray = rWriter.startArray("order");
        rWriter.putSimpleValue(constPageEntryId);
        for (const SdrObject* pObject : rObjects)
            rWriter.putSimpleValue(sal_Int64(svx::vector::idOf(*pObject)));

        // The text of a running edit is last, so it draws over the object it runs on. Several
        // views can be editing at once, so there is one entry for each of them.
        for (const EditingView& rView : views(pPage))
        {
            if (rView.mpView)
                rWriter.putSimpleValue(textEditEntryId(rView.mnViewId));
        }
    }

private:
    /// The page the part id names, in the list the mode names. A slide is served in the slides
    /// mode, a notes page in the notes mode and a slide master in the master mode. A page id
    /// that names any other page, or a page of another kind than the mode asks for, names
    /// nothing.
    SdPage* resolvePageById()
    {
        const tools::Guid aGuid(maPartId);
        // A part id names a page in the one form the document writes it in.
        if (aGuid.isEmpty() || aGuid.getString() != maPartId)
            return nullptr;
        SdPage* pPage = mpDocument->GetPageByGuid(aGuid);
        const auto oAddress = partAndModeOfPage(pPage);
        if (!oAddress || oAddress->mnMode != mnMode)
            return nullptr;
        return pPage;
    }

    /// The page the request names, or nullptr for a mode this writer does not serve or a page id
    /// that names no page of that list.
    SdPage* resolveCurrentPage()
    {
        if (mnMode != constVectorModeSlides && mnMode != constVectorModeMasterPages
            && mnMode != constVectorModeNotesPages)
            return nullptr;
        return resolvePageById();
    }

    /// The view information the part is decomposed with. One payload serves every view, so
    /// nothing a view chooses goes in.
    drawinglayer::geometry::ViewInformation2D viewInformationFor(SdPage* pPage)
    {
        drawinglayer::geometry::ViewInformation2D aViewInformation;
        cpo::uno::Reference<css::drawing::XDrawPage> xDrawPage(pPage->getUnoPage());
        if (xDrawPage.is())
            aViewInformation.setVisualizedPage(xDrawPage);

        // The automatic color resolves against the page fill. Without one it is the document
        // background, which each view chooses, so the color stays automatic for the reader.
        aViewInformation.setAutoColor(pPage->GetPageBackgroundColor(COL_AUTO));

        // Some content is kept for an editing view alone: the prompt of an empty placeholder
        // and the stand-in graphic of an empty picture. The drawing layer empties the wrapper
        // holding it unless the output says it is such a view, and the payload serves one, so
        // the content travels. A thumbnail shows the page as a slide show does, without it.
        aViewInformation.setEditViewActive(!mbThumbnail);

        // While a text edit runs, the object it runs on hides its own text and the entry for the
        // edit carries what has been typed so far. Saying the edit is active is what makes the
        // object hide it, so the text is not drawn twice. A thumbnail has no entry for the edit,
        // so the object draws the text the document holds.
        aViewInformation.setTextEditActive(!mbThumbnail && anyViewIsEditing(pPage));
        return aViewInformation;
    }

    void setupProcessor(tools::JsonWriter& rWriter, SdPage* pPage)
    {
        moProcessor.emplace(rWriter);
        moProcessor->setScaleFactor(constTwipConversionFactor);
        // the primitives svx defines, a shape filled with the slide background for one, and the
        // 3D scenes inside other objects
        moProcessor->setExternalPrimitiveWriter(&svx::vector::writeVectorPrimitive);
        mpModel->getVectorResources().attachTo(*moProcessor);
        // what changed is shown at once in the view that asked, so its 3D scenes come at the
        // pixels of that view; a whole part comes with small pictures, which serve the previews
        if (isDelta())
        {
            moProcessor->setScenePixelsPerUnit(mpModel->scenePixelsPerTwip());
            moProcessor->setWritesKnownScenesByKey(true);
        }

        maViewInformation = viewInformationFor(pPage);
        moProcessor->setViewInformation2D(maViewInformation);
    }

    /// The entry that stands for the page itself. It is drawn first and holds what lies
    /// behind the objects: the document background of the view and the fill the page or its
    /// master page carries. Its id is zero, which no object takes, and its box is the page.
    ///
    /// A slide carries its own background and page fill and names the master part it draws
    /// under itself, so the master travels once rather than as a copy on every slide. The
    /// master objects that look different behind each slide, the header, footer, date and slide
    /// number and anything holding a field, are objects of the slide, rendered for it. Any other
    /// page carries the master content inline, since its master is not served as a part.
    void writePageEntry(tools::JsonWriter& rWriter, SdPage* pPage)
    {
        auto pPageNode = rWriter.startStruct();
        rWriter.put("id", constPageEntryId);
        rWriter.put("name", pPage->GetName());
        // An object on the page gives zero as its parent, which is this entry, so it reads as
        // a child of the page. The page sits under nothing and names no parent of its own, so
        // a walk up the parents of an entry ends at it.
        rWriter.put("parent", constNoParentId);
        rWriter.put("kind", "page");

        // The surface the page holds behind its objects. Without one, the objects sit on the
        // document background of the view. A fill that lets the document background show
        // through keeps its transparency apart from its color, since the document background
        // is a setting of the view and not part of the document.
        if (const std::optional<DraftFill> oSurface = pageSurface(pPage))
        {
            rWriter.put("backdrop", Concat2View("#" + oSurface->aColor.AsRGBHexString().toUtf8()));
            if (oSurface->fTransparency != 0.0)
                rWriter.put("backdropTransparency", oSurface->fTransparency);
        }

        const tools::Rectangle aBox(
            Point(0, 0), Size(tools::Long(pPage->GetWidth() * constTwipConversionFactor),
                              tools::Long(pPage->GetHeight() * constTwipConversionFactor)));
        svx::vector::writeEntryBox(rWriter, aBox, svx::vector::boxTransformation(aBox));

        const drawinglayer::primitive2d::Primitive2DContainer& rContent
            = pageContent(pPage).maPrimitives;
        if (!maPageMasterPartId.isEmpty())
        {
            rWriter.put("masterPartId", maPageMasterPartId);
            // The master layers this page hides. The document keeps them as the set of master
            // layers the page shows.
            if (!maPageMasterHiddenLayers.empty())
            {
                auto aLayerArray = rWriter.startArray("masterHiddenLayers");
                for (const sal_Int32 nLayer : maPageMasterHiddenLayers)
                    rWriter.putSimpleValue(nLayer);
            }
        }
        auto aPrimArray = rWriter.startArray("primitives");
        if (!rContent.empty())
            moProcessor->decomposeAndWrite(rContent);
    }

    /// What the page entry carries behind the objects, built once per write: the page's own
    /// background and fill, and the master content inline for a page whose master is not
    /// served as a part. The master a slide draws under is remembered by its part id.
    const SdXImpressDocument::VectorObjectContent& pageContent(SdPage* pPage)
    {
        if (!moPageContent)
        {
            SdXImpressDocument::VectorObjectContent aContent;
            // A thumbnail stands on its own, so its page entry carries the master inline.
            if (const SdPage* pMasterPage = mbThumbnail ? nullptr : servedMasterOf(pPage))
            {
                pageOwnPrimitives(pPage, aContent.maPrimitives);
                maPageMasterPartId = pMasterPage->GetGuid().getString();
                maPageMasterHiddenLayers = hiddenMasterLayersOf(pPage);
            }
            else
                pageContentPrimitives(pPage, aContent.maPrimitives);

            svx::vector::decomposeForComparison(aContent, maViewInformation);
            aContent.maPaintedBox
                = tools::Rectangle(Point(0, 0), Size(pPage->GetWidth(), pPage->GetHeight()));
            moPageContent = std::move(aContent);
        }
        return *moPageContent;
    }

    /// Compares the page entry when a change marked it, or for a full response, and counts the
    /// part's version up only when it differs from what was written last.
    void resolvePageContent(SdPage* pPage)
    {
        // A full response also repairs a page the client holds, so the entry is compared again.
        const bool bDirty = mpModel->takeVectorPageDirty(*pPage);
        if (!bDirty && isDelta())
            return;
        const SdXImpressDocument::VectorObjectContent& rContent = pageContent(pPage);
        mpModel->recordVectorPageContent(*pPage, rContent, maPageMasterPartId,
                                         maPageMasterHiddenLayers);
    }

    /// The ids of the master layers the page does not show. Turning the master background or
    /// the master objects off for a page removes their layer from the set the page shows.
    std::vector<sal_Int32> hiddenMasterLayersOf(const SdPage* pPage) const
    {
        std::vector<sal_Int32> aHidden;
        if (!pPage->TRG_HasMasterPage())
            return aHidden;
        const SdrLayerIDSet& rVisible = pPage->TRG_GetMasterPageVisibleLayers();
        const SdrLayerAdmin& rLayerAdmin = mpDocument->GetLayerAdmin();
        for (sal_uInt16 nLayerPosition = 0; nLayerPosition < rLayerAdmin.GetLayerCount();
             ++nLayerPosition)
        {
            const SdrLayerID nId = rLayerAdmin.GetLayer(nLayerPosition)->GetID();
            if (!rVisible.IsSet(nId))
                aHidden.push_back(sal_Int32(nId.get()));
        }
        return aHidden;
    }

    /// True when the object is drawn behind the page the part stands for rather than being an
    /// object of that page. A slide's copy of a master placeholder is such an object: it lives
    /// on the master and the slide fills it in.
    bool isBehindThePage(const SdrObject& rObject) const
    {
        if (mnMode == constVectorModeMasterPages)
            return false;
        const SdPage* pObjectPage
            = dynamic_cast<const SdPage*>(rObject.getSdrPageFromSdrObject());
        return pObjectPage && pObjectPage->IsMasterPage();
    }

    /// The master a slide draws under itself, served as a part of its own, or nullptr for a
    /// page whose master is not served as a part: a master page, a notes page, or a page
    /// without a master.
    static const SdPage* servedMasterOf(SdPage* pPage)
    {
        if (pPage->IsMasterPage() || pPage->GetPageKind() != PageKind::Standard
            || !pPage->TRG_HasMasterPage())
            return nullptr;
        return dynamic_cast<const SdPage*>(&pPage->TRG_GetMasterPage());
    }

    /// The fill the page holds behind its objects, as one color with its transparency kept
    /// apart. For a page with a master it is the fill the page carries, or the one of its
    /// master when the page carries none and shows the background layer of its master. A
    /// master page holds its own fill only when it has a style sheet, and the handout master,
    /// master page 0, holds none. Empty when no fill is painted.
    static std::optional<DraftFill> pageSurface(const SdPage* pPage)
    {
        const SdrPageProperties* pProperties = nullptr;
        if (pPage->TRG_HasMasterPage())
            pProperties = pPage->getCorrectSdrPageProperties();
        else if (pPage->IsMasterPage() && pPage->GetPageNum() != 0
                 && pPage->getSdrPageProperties().GetStyleSheet())
            pProperties = &pPage->getSdrPageProperties();

        if (!pProperties)
            return {};
        return GetDraftFill(pProperties->GetItemSet());
    }

    /// Appends what the object paints on screen to rContent. An object hidden on screen paints
    /// nothing, and a group paints its members one by one, so a hidden member is left out too.
    static void appendShownPrimitives(SdrObject& rObject,
                                      drawinglayer::primitive2d::Primitive2DContainer& rContent)
    {
        if (!rObject.IsVisible())
            return;

        const SdrObjList* pMembers
            = rObject.GetObjIdentifier() == SdrObjKind::Group ? rObject.GetSubList() : nullptr;
        if (!pMembers || pMembers->GetObjCount() == 0)
        {
            rObject.GetViewContact().getViewIndependentPrimitive2DContainer(rContent);
            return;
        }

        for (size_t i = 0; i < pMembers->GetObjCount(); ++i)
        {
            if (SdrObject* pMember = pMembers->GetObj(i))
                appendShownPrimitives(*pMember, rContent);
        }
    }

    /// What is the page's own behind its objects, in paint order: the document background of the
    /// view and the fill the page or its master page carries.
    static void pageOwnPrimitives(SdPage* pPage,
                                  drawinglayer::primitive2d::Primitive2DContainer& rContent)
    {
        // ViewContactOfSdrPage fixed child order:
        //   0=Background, 1=Shadow, 2=Fill, 3=MasterPage

        // Children 0 and 2 both paint the document background color. That color is a setting
        // of the view and not part of the document, so one background primitive with the
        // automatic color stands for both. A background the document does carry, from the page
        // or from its master page, comes after it and paints over it.
        rContent.push_back(
            new drawinglayer::primitive2d::BackgroundColorPrimitive2D(COL_AUTO.getBColor()));

        // Child 3 paints the fill the page carries, or the fill of its master page while the
        // page shows the background layer of its master. On a master page it paints the fill of
        // the master itself.
        pPage->GetViewContact().GetViewContact(3).getViewIndependentPrimitive2DContainer(rContent);
    }

    /// What lies behind the objects of a page, in paint order: the document background of the
    /// view, the fill the page or its master page carries, and the master page content, with
    /// the master placeholders the page does not show left out.
    static void pageContentPrimitives(SdPage* pPage,
                                      drawinglayer::primitive2d::Primitive2DContainer& rContent)
    {
        pageOwnPrimitives(pPage, rContent);
        if (!pPage->TRG_HasMasterPage())
            return;

        SdPage* pMasterPage = dynamic_cast<SdPage*>(&pPage->TRG_GetMasterPage());
        if (!pMasterPage)
            return;

        // A page shows the master objects on the layers it keeps of its master, which
        // "Display Master Objects" toggles.
        const SdrLayerIDSet& rVisible = pPage->TRG_GetMasterPageVisibleLayers();
        for (size_t i = 0; i < pMasterPage->GetObjCount(); ++i)
        {
            SdrObject* pObject = pMasterPage->GetObj(i);
            if (!pObject || isHiddenBehindSlide(*pObject) || !rVisible.IsSet(pObject->GetLayer())
                || !slideShowsPlaceholder(*pPage, pMasterPage->GetPresObjKind(pObject)))
                continue;

            appendShownPrimitives(*pObject, rContent);
        }
    }

    /// What a page object shows: the page it stands for, drawn as it presents and fitted into
    /// the object's box. The drawing layer decomposes such an object to a yellow outline that
    /// stands in for the page, so the content is built from the page here.
    static drawinglayer::primitive2d::Primitive2DContainer
    pagePreviewContent(const SdrPageObj& rPageObject)
    {
        drawinglayer::primitive2d::Primitive2DContainer aPreview;
        SdPage* pShown = dynamic_cast<SdPage*>(rPageObject.GetReferencedPage());
        if (!pShown)
            return aPreview;

        drawinglayer::primitive2d::Primitive2DContainer aPageContent;
        pageContentPrimitives(pShown, aPageContent);
        for (size_t i = 0; i < pShown->GetObjCount(); ++i)
        {
            if (SdrObject* pObject = pShown->GetObj(i))
                appendShownPrimitives(*pObject, aPageContent);
        }
        if (aPageContent.empty())
            return aPreview;

        const basegfx::B2DRange aBox
            = vcl::unotools::b2DRectangleFromRectangle(rPageObject.GetCurrentBoundRect());
        basegfx::B2DHomMatrix aTransform;
        aTransform.set(0, 0, aBox.getWidth());
        aTransform.set(1, 1, aBox.getHeight());
        aTransform.set(0, 2, aBox.getMinX());
        aTransform.set(1, 2, aBox.getMinY());

        // The objects of the shown page sit on the fill of that page, not on the fill of the
        // page that holds the preview.
        std::optional<Color> oSurface;
        double fSurfaceTransparency = 0.0;
        if (const std::optional<DraftFill> oFill = pageSurface(pShown))
        {
            oSurface = oFill->aColor;
            fSurfaceTransparency = oFill->fTransparency;
        }
        aPreview.push_back(new drawinglayer::primitive2d::PagePreviewPrimitive2D(
            GetXDrawPageForSdrPage(pShown), aTransform, double(pShown->GetWidth()),
            double(pShown->GetHeight()), std::move(aPageContent), oSurface,
            fSurfaceTransparency));

        // The office frames a page object in the color it draws the boundaries of a document
        // in, so the preview reads as a page.
        const Color aFrameColor(
            svtools::ColorConfig().GetColorValue(svtools::DOCBOUNDARIES).nColor);
        basegfx::B2DPolygon aOutline(basegfx::utils::createUnitPolygon());
        aOutline.transform(aTransform);
        aPreview.push_back(new drawinglayer::primitive2d::PolygonHairlinePrimitive2D(
            std::move(aOutline), aFrameColor.getBColor()));
        return aPreview;
    }

    /// Every object the list paints, in paint order: each object followed by the objects
    /// inside it when it is a group, depth first. An object hidden on screen is left out, and
    /// so is everything inside it.
    static void collectPaintedObjects(const SdrObjList& rList, std::vector<SdrObject*>& rObjects)
    {
        for (size_t i = 0; i < rList.GetObjCount(); ++i)
        {
            SdrObject* pObject = rList.GetObj(i);
            if (!pObject || !pObject->IsVisible())
                continue;
            rObjects.push_back(pObject);
            if (const SdrObjList* pChildren = svx::vector::membersOf(*pObject))
                collectPaintedObjects(*pChildren, rObjects);
        }
    }

    /// Every object the part paints, in paint order. A slide that names a master part paints
    /// the master's placeholders it fills in, the header, the footer, the date and the slide
    /// number, so those come first as objects of the slide, rendered for it. Any other page
    /// paints its own objects alone.
    static void collectPartObjects(SdPage* pPage, std::vector<SdrObject*>& rObjects)
    {
        if (servedMasterOf(pPage))
        {
            SdPage* pMasterPage = dynamic_cast<SdPage*>(&pPage->TRG_GetMasterPage());
            for (size_t i = 0; pMasterPage && i < pMasterPage->GetObjCount(); ++i)
            {
                SdrObject* pObject = pMasterPage->GetObj(i);
                if (!pObject || !pObject->IsVisible() || isHiddenBehindSlide(*pObject)
                    || !isSlideDependent(*pMasterPage, *pObject)
                    || !slideShowsPlaceholder(*pPage, pMasterPage->GetPresObjKind(pObject)))
                    continue;
                // A group is slide dependent through a member that holds a field, and the
                // master names every member of such a group as the slide's to supply, so the
                // slide carries the members along with the group.
                rObjects.push_back(pObject);
                if (const SdrObjList* pChildren = svx::vector::membersOf(*pObject))
                    collectPaintedObjects(*pChildren, rObjects);
            }
        }

        collectPaintedObjects(*pPage, rObjects);
    }

    /// One entry per view of the document, saying which of them is running a text edit on the
    /// page. A view that is not editing it is named too, so what it last had recorded can be
    /// forgotten.
    struct EditingView
    {
        sal_Int32 mnViewId = -1;
        SdrObjEditView* mpView = nullptr;
    };

    /// The painted objects of the part, collected once per write.
    const std::vector<SdrObject*>& partObjects(SdPage* pPage)
    {
        if (!moPartObjects)
        {
            moPartObjects.emplace();
            // The page entry of a thumbnail draws the whole master, the placeholders the slide
            // fills in among it, so the objects are the page's own.
            if (mbThumbnail)
                collectPaintedObjects(*pPage, *moPartObjects);
            else
                collectPartObjects(pPage, *moPartObjects);
        }
        return *moPartObjects;
    }

    /// The views of the document and the edit each runs on this page, collected once per write.
    const std::vector<EditingView>& views(SdPage* pPage)
    {
        if (!moViews)
            moViews = viewsOfDocument(pPage);
        return *moViews;
    }

    std::vector<EditingView> viewsOfDocument(SdPage* pPage) const
    {
        std::vector<EditingView> aViews;
        if (!mpModel->GetDocShell())
            return aViews;

        SfxViewShell* pShell = SfxViewShell::GetFirst(false);
        while (pShell)
        {
            if (pShell->GetObjectShell() == mpModel->GetDocShell())
            {
                EditingView aView;
                aView.mnViewId = sal_Int32(pShell->GetViewShellId().get());

                // The main view shell is the one that edits the slide. An edit in the outline
                // or the notes pane of the same base is not mirrored here.
                ::sd::ViewShellBase* pBase = dynamic_cast<::sd::ViewShellBase*>(pShell);
                std::shared_ptr<::sd::ViewShell> pViewShell
                    = pBase ? pBase->GetMainViewShell() : nullptr;
                SdrObjEditView* pView = pViewShell ? pViewShell->GetView() : nullptr;

                // An object active in place, such as a chart, runs its text edit in a view of
                // its own.
                if (!pView || !pView->IsTextEdit())
                    pView = svx::vector::inPlaceTextEditOf(*pShell);

                // Only an edit running on this page belongs in this page's payload.
                if (pView && pView->IsTextEdit())
                {
                    const SdrObject* pEdited = pView->GetTextEditObject();
                    if (pEdited && pageDrawnOn(*pEdited) == pPage)
                        aView.mpView = pView;
                }

                aViews.push_back(aView);
            }
            pShell = SfxViewShell::GetNext(*pShell, false);
        }

        return aViews;
    }

    /// True when any view is running a text edit on the page.
    bool anyViewIsEditing(SdPage* pPage)
    {
        const std::vector<EditingView>& rViews = views(pPage);
        return std::any_of(rViews.begin(), rViews.end(),
                           [](const EditingView& rView) { return rView.mpView != nullptr; });
    }

    /*
        True while the document is being signed and a view of it has chosen the certificate.
        The document is read-only then, and what is selected may still be moved and resized,
        since that is how the signature line is placed on the page.
    */
    bool isBeingSigned() const
    {
        SfxObjectShell* pShell = mpModel->GetDocShell();
        if (!pShell || !pShell->IsSignPDF())
            return false;

        for (SfxViewShell* pView = SfxViewShell::GetFirst(false); pView;
             pView = SfxViewShell::GetNext(*pView, false))
        {
            if (pView->GetObjectShell() == pShell && pView->GetSignPDFCertificate().Is())
                return true;
        }

        return false;
    }

    /// What is written for one object: its primitives, the box it paints and the mapping of the
    /// unit rectangle onto it. The objects inside a group draw the group's content, so a group
    /// with members has no primitives of its own.
    SdXImpressDocument::VectorObjectContent contentOf(SdrObject& rObject)
    {
        SdXImpressDocument::VectorObjectContent aContent;

        const SdrObjList* pChildren = svx::vector::membersOf(rObject);
        if (!pChildren || pChildren->GetObjCount() == 0)
        {
            // A page object shows the page it stands for. One that stands for no page keeps
            // the outline the drawing layer gives it.
            if (const auto* pPageObject = dynamic_cast<const SdrPageObj*>(&rObject))
                aContent.maPrimitives = pagePreviewContent(*pPageObject);

            // The aids that mark out a placeholder, its dashed boundary and the name of the
            // area, travel in an array of their own. A master page is only ever looked at as
            // a page being worked on, so its thumbnail draws the prompt text of an empty
            // placeholder while leaving the aids to the view that edits the page. An object
            // drawn behind the page rather than on it is marked out where it lives, on the
            // master, so it brings none of them here.
            // A thumbnail shows the page as a slide show does, without them.
            if (!mbThumbnail)
            {
                aContent.maAids
                    = sd::createPlaceholderDecoration(rObject, isBehindThePage(rObject));
            }
        }

        svx::vector::describeObject(rObject, aContent, maViewInformation);
        aContent.mbSigning = isBeingSigned();
        if (!mbThumbnail)
            aContent.maMotionPaths = motionPathsOf(rObject);
        // An edit begun on an empty placeholder starts with the prompt removed, and the entry
        // carries the look of that edit.
        SdrTextObj* pText = DynCastSdrTextObj(&rObject);
        if (!mbThumbnail && !aContent.mbTextEdit && pText && sd::FuText::RemovesPrompt(rObject))
        {
            aContent.mpEmptyEdit = std::make_shared<const svx::vector::ObjectContent>(
                svx::vector::emptyTextEditContentOf(
                    *pText, maViewInformation, [&rObject](SdrOutliner& rOutliner)
                    { sd::FuText::RemovePrompt(rOutliner, rObject); }));
        }
        return aContent;
    }

    /// The motion paths of the object on a slide, see ObjectContent::maMotionPaths.
    static std::vector<svx::vector::ObjectContent::MotionPath> motionPathsOf(SdrObject& rObject)
    {
        std::vector<svx::vector::ObjectContent::MotionPath> aPaths;
        SdPage* pPage = dynamic_cast<SdPage*>(rObject.getSdrPageFromSdrObject());
        if (!pPage || pPage->IsMasterPage() || pPage->GetPageKind() != PageKind::Standard
            || !pPage->hasAnimationNode())
            return aPaths;

        // the path is measured from the middle of what moves, which the client knows
        const basegfx::B2DHomMatrix aInTwips(basegfx::utils::createScaleB2DHomMatrix(
            o3tl::convert(1.0, o3tl::Length::mm100, o3tl::Length::twip),
            o3tl::convert(1.0, o3tl::Length::mm100, o3tl::Length::twip)));
        const Reference<drawing::XShape> xShape(rObject.getUnoShape());
        for (const sd::CustomAnimationEffectPtr& pEffect :
             pPage->getMainSequence()->getMotionPathsOf(xShape))
        {
            svx::vector::ObjectContent::MotionPath aPath;
            aPath.maPath = pEffect->getMotionPath();
            if (!aPath.maPath.count())
                continue;
            aPath.maPath.transform(aInTwips);
            presentation::ParagraphTarget aParagraph;
            if (pEffect->getTarget() >>= aParagraph)
                aPath.mnParagraph = aParagraph.Paragraph;
            aPaths.push_back(std::move(aPath));
        }
        return aPaths;
    }

    /// Looks again at the objects a change marked and counts the part's version up only for
    /// those whose content really differs from what was written last. An object the page no
    /// longer holds is forgotten.
    void resolveDirtyObjects(SdPage* pPage)
    {
        std::unordered_set<sal_uInt64> aDirty
            = mpModel->takeVectorDirtyObjects(*pPage);

        const std::vector<SdrObject*>& rObjects = partObjects(pPage);

        // A full response also repairs a page the client holds, so every recorded object is
        // compared again. That also catches a change that came without a hint.
        if (!isDelta())
        {
            for (const SdrObject* pObject : rObjects)
            {
                if (mpModel->findVectorObjectContent(*pPage, svx::vector::idOf(*pObject)))
                    aDirty.insert(svx::vector::idOf(*pObject));
            }
        }

        // The paint order is compared as a whole. Raising an object above another announces a
        // change on that object alone and its own content stands still, so the order is the
        // only place the move shows. A group that lost or gained a member is looked at with it,
        // the other groups keep their content.
        std::vector<sal_uInt64> aOrder;
        aOrder.reserve(rObjects.size());
        std::unordered_map<sal_uInt64, sal_uInt64> aParentOf;
        for (const SdrObject* pObject : rObjects)
        {
            aOrder.push_back(svx::vector::idOf(*pObject));
            const SdrObject* pParent = svx::vector::holderOf(*pObject);
            aParentOf.emplace(svx::vector::idOf(*pObject),
                              pParent ? svx::vector::idOf(*pParent) : 0);
        }
        const std::unordered_set<sal_uInt64> aRegrouped
            = mpModel->recordVectorParents(*pPage, std::move(aParentOf));
        if (mpModel->recordVectorPaintOrder(*pPage, aOrder))
            aDirty.insert(aRegrouped.begin(), aRegrouped.end());

        std::unordered_map<sal_uInt64, SdrObject*> aObjectById;
        for (SdrObject* pObject : rObjects)
            aObjectById.emplace(svx::vector::idOf(*pObject), pObject);

        // An object under edit is compared like any other, because what is typed rides on the
        // entry for the edit and the object's own look stands still until something moves it.
        for (const sal_uInt64 nObjectId : aDirty)
        {
            const auto aFound = aObjectById.find(nObjectId);
            if (aFound == aObjectById.end())
            {
                mpModel->forgetVectorObject(*pPage, nObjectId);
                continue;
            }

            const auto aInserted
                = maResolvedContent.emplace(nObjectId, contentOf(*aFound->second));
            mpModel->recordVectorObjectContent(*pPage, nObjectId, aInserted.first->second);
        }
    }

    /// The entry that carries the text of a running text edit, into the open objects array.
    /// The object it runs on hides its own text, so this is what shows what has been typed.
    void writeTextEditEntry(tools::JsonWriter& rWriter, SdPage* pPage)
    {
        for (const EditingView& rView : views(pPage))
        {
            if (!rView.mpView)
                continue;

            // A delta carries an entry only when a keystroke moved its text, so the model
            // change that follows a pause in the typing adds nothing to it.
            if (isDelta()
                && !mpModel->isVectorObjectChangedSince(*pPage, textEditEntryKey(rView.mnViewId),
                                                        mnSinceVersion))
            {
                continue;
            }

            // An edit whose text is empty still gets its entry, with an empty primitive list.
            // The order names the entry for as long as the edit runs, and a client that holds
            // the text from before the last deletion replaces it with nothing.
            auto pEntryNode = rWriter.startStruct();
            rWriter.put("id", textEditEntryId(rView.mnViewId));
            svx::vector::writeTextEditEntry(rWriter, rView.mnViewId, textEditContentOf(rView),
                                            *moProcessor);
        }
    }

    /// The content of the entry carrying the view's running edit, laid out once per write. The
    /// comparison that decides whether the entry travels and the write that follows both read
    /// it, and laying out a long edit is what a keystroke costs.
    const SdXImpressDocument::VectorObjectContent& textEditContentOf(const EditingView& rView)
    {
        auto aFound = maTextEditContent.find(rView.mnViewId);
        if (aFound != maTextEditContent.end())
            return aFound->second;

        auto aAdded = maTextEditContent.emplace(
            rView.mnViewId, svx::vector::textEditContentOf(*rView.mpView, maViewInformation));
        return aAdded.first->second;
    }

    /// Looks at the text of a running edit and counts the part's version up when it moved, the
    /// way a changed object does. An edit that has ended leaves nothing recorded behind it. An
    /// entry that comes or goes changes the set of entries, so the order travels with it.
    void resolveTextEditEntry(SdPage* pPage)
    {
        bool bEntriesChanged = false;
        std::unordered_set<sal_uInt64> aLiveKeys;
        for (const EditingView& rView : views(pPage))
        {
            const sal_uInt64 nKey = textEditEntryKey(rView.mnViewId);
            aLiveKeys.insert(nKey);
            const bool bRecorded = mpModel->findVectorObjectContent(*pPage, nKey) != nullptr;

            // A view that stopped editing, or moved to another page, leaves nothing behind.
            if (!rView.mpView)
                mpModel->forgetVectorObject(*pPage, nKey);
            else
                mpModel->recordVectorObjectContent(*pPage, nKey, textEditContentOf(rView));
            bEntriesChanged |= bRecorded != (rView.mpView != nullptr);
        }

        // A view that closed while its edit ran is gone from the list of views, so its entry
        // is dropped by the key rather than by the view.
        for (const sal_uInt64 nKey : mpModel->getVectorRecordedIds(*pPage))
        {
            if (isTextEditEntryKey(nKey) && !aLiveKeys.contains(nKey))
            {
                mpModel->forgetVectorObject(*pPage, nKey);
                bEntriesChanged = true;
            }
        }

        if (bEntriesChanged)
            mpModel->countUpVectorOrder(*pPage);
    }

    /// One entry per painted object on the page, into the open objects array, in the order the
    /// paint visits them.
    void writePageObjects(tools::JsonWriter& rWriter, SdPage* pPage)
    {
        const std::vector<SdrObject*>& rObjects = partObjects(pPage);

        for (SdrObject* pObject : rObjects)
        {
            // A delta carries full content only for the objects that changed after the client's
            // version. The rest stay in the order list. An object a text edit runs on says so in
            // the content compared, so beginning and ending an edit carries it.
            if (isDelta()
                && !mpModel->isVectorObjectChangedSince(*pPage, svx::vector::idOf(*pObject),
                                                        mnSinceVersion))
            {
                continue;
            }

            // The content compared in this write is written. An object not compared is
            // unchanged since its record, so the record is written. Only an object with no
            // record is built here.
            const sal_uInt64 nObjectId = svx::vector::idOf(*pObject);
            const SdXImpressDocument::VectorObjectContent* pContent = nullptr;
            // A thumbnail is built with view information of its own, so it builds every object
            // and leaves the records alone.
            const auto aResolved = maResolvedContent.find(nObjectId);
            if (aResolved != maResolvedContent.end())
                pContent = &aResolved->second;
            else if (!mbThumbnail)
                pContent = mpModel->findVectorObjectContent(*pPage, nObjectId);
            if (!pContent)
            {
                pContent
                    = &maResolvedContent.emplace(nObjectId, contentOf(*pObject)).first->second;
                // What was written is what the client holds from here on, so a later change to
                // the object is compared against this.
                if (!mbThumbnail)
                    mpModel->noteVectorObjectWritten(*pPage, nObjectId, *pContent);
            }

            const SdrObject* pParent = svx::vector::holderOf(*pObject);
            writeObjectEntry(rWriter, *pObject, pParent ? svx::vector::idOf(*pParent) : 0,
                             *pContent);
        }
    }

    /// An object with an empty decomposition still gets an entry, with an empty primitive
    /// list. The object set then always matches the ids the order array carries, and content
    /// that became empty replaces what a client has cached.
    void writeObjectEntry(tools::JsonWriter& rWriter, const SdrObject& rObject,
                          sal_uInt64 nParentId,
                          const SdXImpressDocument::VectorObjectContent& rContent)
    {
        auto pObjectNode = rWriter.startStruct();
        rWriter.put("id", sal_Int64(svx::vector::idOf(rObject)));
        rWriter.put("name", rContent.maName);
        writeProperties(rWriter, rObject);
        // The group the object sits in, 0 for an object directly on the page.
        rWriter.put("parent", sal_Int64(nParentId));
        if (rContent.moLayer)
            rWriter.put("layer", *rContent.moLayer);
        // A placeholder that holds no content of its own yet.
        if (rContent.mbEmptyPlaceholder)
            rWriter.put("emptyPlaceholder", true);
        // An object of the page's layout, which deleting does not simply take away: it empties
        // it, or switches it off on the master.
        if (const SdPage* pLayoutPage
            = dynamic_cast<const SdPage*>(rObject.getSdrPageFromSdrObject());
            pLayoutPage
            && pLayoutPage->GetPresObjKind(const_cast<SdrObject*>(&rObject)) != PresObjKind::NONE)
            rWriter.put("placeholder", true);
        // A text edit is running on the object, so it is showing none of its own text and the
        // entry for the edit carries what has been typed.
        if (rContent.mbTextEdit)
            rWriter.put("textEdit", true);

        const SdPage* pObjectPage = dynamic_cast<const SdPage*>(rObject.getSdrPageFromSdrObject());
        if (mnMode == constVectorModeMasterPages && pObjectPage)
        {
            // In master view the master is the page itself, so its entries say what a slide
            // does with them: left out, taken from the slide's own copy, or drawn as the
            // master carries it when neither is set.
            if (isHiddenBehindSlide(rObject))
                rWriter.put("hiddenBehindSlide", true);
            else if (isSlideDependent(*pObjectPage, const_cast<SdrObject&>(rObject)))
                rWriter.put("slideDependent", true);
        }
        else if (isBehindThePage(rObject))
        {
            // The slide's copy of a master placeholder.
            rWriter.put("masterContent", true);
        }

        svx::vector::writeEntryGeometry(rWriter, rContent, *moProcessor);
    }

    /// The "properties" node of an object: the color of its fill and of its line, as #rrggbb,
    /// each written only where that style is solid. The node is left out when neither is, and
    /// for a group, since its members carry their own fill and line.
    static void writeProperties(tools::JsonWriter& rWriter, const SdrObject& rObject)
    {
        if (rObject.getChildrenOfSdrObject())
            return;
        const SfxItemSet& rSet = rObject.GetMergedItemSet();
        const bool bSolidFill = rSet.Get(XATTR_FILLSTYLE).GetValue() == drawing::FillStyle_SOLID;
        const bool bSolidLine = rSet.Get(XATTR_LINESTYLE).GetValue() == drawing::LineStyle_SOLID;
        if (!bSolidFill && !bSolidLine)
            return;
        auto aProperties = rWriter.startNode("properties");
        if (bSolidFill)
            rWriter.put("fillColor",
                        "#" + rSet.Get(XATTR_FILLCOLOR).GetColorValue().AsRGBHexString());
        if (bSolidLine)
            rWriter.put("lineColor",
                        "#" + rSet.Get(XATTR_LINECOLOR).GetColorValue().AsRGBHexString());
    }

    SdDrawDocument* mpDocument;
    SdXImpressDocument* mpModel;
    OString maPartId;
    sal_Int32 mnMode;
    svx::vector::Version mnSinceVersion = svx::vector::Version::Whole;
    bool mbThumbnail = false;
    sal_Int32 mnThumbnailDpi = 0;
    bool mbResolved = false;
    SdPage* mpPage = nullptr;
    drawinglayer::geometry::ViewInformation2D maViewInformation;
    std::optional<drawinglayer::Primitive2dJsonProcessor> moProcessor;
    /// The content of the text edit entry of each editing view, by view id, for this write.
    std::unordered_map<sal_Int32, SdXImpressDocument::VectorObjectContent> maTextEditContent;
    /// The content built for an object in this write, by object id.
    std::unordered_map<sal_uInt64, SdXImpressDocument::VectorObjectContent> maResolvedContent;
    /// The page entry's content, the master part it names and the layers of that master it
    /// leaves out, built once per write.
    std::optional<SdXImpressDocument::VectorObjectContent> moPageContent;
    OString maPageMasterPartId;
    std::vector<sal_Int32> maPageMasterHiddenLayers;
    /// The painted objects of the part and the views of the document, collected once per write.
    std::optional<std::vector<SdrObject*>> moPartObjects;
    std::optional<std::vector<EditingView>> moViews;
};

} // anonymous namespace

bool SdXImpressDocument::supportsCommand(const KitParsedCommand& rParsed)
{
    const std::string_view& rCommand = rParsed.aName;
    if (rCommand == "VectorThumbnail" || rCommand == "ExtractDocumentStructure"
        || rCommand == "GetDesignTemplates" || rCommand == "GetDesignTemplateDesigns"
        || rCommand == "SecurityLabel" || rCommand == "ShapeGhost"
        || rCommand == "BeginInteraction" || rCommand == "InteractionGhost"
        || rCommand == "EndInteraction"
        || rCommand == "ReserveObjectIds" || rCommand == "ShapeStyleKey"
        || rCommand == "SlideContentHashes")
        return true;
    return false;
}

namespace
{
// Reads the thumbnail image embedded in a template document and returns it as a
// base64 PNG data URL. Returns an empty string when the document has no
// thumbnail or cannot be opened.
OUString lcl_ReadTemplateThumbnailDataUrl(const OUString& rUrl)
{
    try
    {
        uno::Reference<lang::XSingleServiceFactory> xFactory
            = embed::StorageFactory::create(comphelper::getProcessComponentContext());
        cpo::uno::Sequence<beans::PropertyValue> aDescriptor{ comphelper::makePropertyValue(
            u"StorageFormat"_ustr, sal_Int32(embed::StorageFormats::PACKAGE)) };
        cpo::uno::Sequence<cpo::uno::Any> aArgs{ cpo::uno::Any(rUrl),
                                                 cpo::uno::Any(embed::ElementModes::READ),
                                                 cpo::uno::Any(aDescriptor) };
        uno::Reference<embed::XHierarchicalStorageAccess> xStorage
            = xFactory->createInstanceWithArguments(aArgs)
                  .queryThrow<embed::XHierarchicalStorageAccess>();

        uno::Reference<io::XStream> xStream = xStorage->openStreamElementByHierarchicalName(
            u"Thumbnails/thumbnail.png"_ustr, embed::ElementModes::READ);
        uno::Reference<io::XInputStream> xInput = xStream.is() ? xStream->getInputStream()
                                                               : uno::Reference<io::XInputStream>();
        if (!xInput.is())
            return OUString();

        std::vector<sal_Int8> aBytes;
        cpo::uno::Sequence<sal_Int8> aChunk;
        sal_Int32 nRead = 0;
        do
        {
            nRead = xInput->readBytes(aChunk, 16384);
            aBytes.insert(aBytes.end(), aChunk.getConstArray(), aChunk.getConstArray() + nRead);
        } while (nRead > 0);
        xInput->closeInput();

        if (aBytes.empty())
            return OUString();

        OUStringBuffer aBase64;
        comphelper::Base64::encode(
            aBase64, cpo::uno::Sequence<sal_Int8>(aBytes.data(),
                                                  static_cast<sal_Int32>(aBytes.size())));
        return u"data:image/png;base64,"_ustr + aBase64.makeStringAndClear();
    }
    catch (const cpo::uno::Exception&)
    {
        return OUString();
    }
}
}

/*
    The answer to .uno:ReserveObjectIds?Count=50: that many object ids reserved for the current
    view, between one and 1000, as the first and the count; the rest follow the first. No other
    object takes them, so the client gives the objects it creates one each, and they keep it. The
    ids travel in 32 bits, so none are reserved where they would not fit.
*/
void SdXImpressDocument::writeReservedObjectIds(::tools::JsonWriter& rJsonWriter, sal_Int32 nCount)
{
    rJsonWriter.put("commandName", ".uno:ReserveObjectIds");
    auto aValues = rJsonWriter.startNode("commandValues");
    sd::DrawViewShell* pShell
        = mpDocShell ? dynamic_cast<sd::DrawViewShell*>(mpDocShell->GetViewShell()) : nullptr;
    const sal_uInt32 nWanted(std::clamp<sal_Int32>(nCount, 1, 1000));
    sal_uInt64 nFirst(0);
    if (pShell)
        nFirst = pShell->ReserveObjectIds(nWanted);
    const bool bFits(pShell && nFirst + nWanted <= SAL_MAX_UINT32);
    rJsonWriter.put("first", bFits ? nFirst : sal_uInt64(0));
    rJsonWriter.put("count", bFits ? nWanted : sal_uInt32(0));
}

/*
    The answer to .uno:ShapeGhost?Shape=BasicShapes.rectangle and the like: the view makes the
    default object of that shape, which is inserted nowhere, and the answer carries its size and
    how it is drawn, for the client to show it while the shape is dragged out. The key of the
    attributes the shape took goes along, which tells whether a kept look still holds. A shape of
    no known group gets an answer without an object.

    A shape of a group comes with the entry of this view's edit begun on it as well, with no text.
    For Shape=Text the object is the text the text tool makes, with this view's edit just begun on
    it, so the client can show it before the engine made it, and type into it: its entries come as
    a text dragged out gets them, the least height of one empty line and the default width, and
    under "grows" as a click makes one, which grows in width too.
*/
void SdXImpressDocument::writeShapeGhost(::tools::JsonWriter& rJsonWriter,
                                         std::u16string_view aShape)
{
    rJsonWriter.put("commandName", ".uno:ShapeGhost");
    auto aValues = rJsonWriter.startNode("commandValues");
    rJsonWriter.put("shape", OUString(aShape));

    sd::DrawViewShell* pShell
        = mpDocShell ? dynamic_cast<sd::DrawViewShell*>(mpDocShell->GetViewShell()) : nullptr;
    if (!pShell)
        return;

    if (aShape == u"Text")
    {
        writeTextGhost(rJsonWriter, *pShell);
        return;
    }

    const std::optional<std::pair<sal_uInt16, OUString>> oShape
        = svx::vector::customShapeOf(aShape);

    // a dimension line or a connector is no custom shape; its look carries the measurement it
    // lays out, or the numbers its run is worked out from, and its command names its slot
    const bool bShape(oShape.has_value());
    const SfxSlot* pSlot
        = bShape ? nullptr
                 : SfxSlotPool::GetSlotPool(pShell->GetViewFrame()).GetUnoSlot(OUString(aShape));

    const OUString aType(bShape ? oShape->second : OUString());
    const rtl::Reference<SdrObject> xDescribed(
        bShape ? pShell->MakeDefaultShape(oShape->first, aType)
               : pSlot ? pShell->MakeDefaultLineObject(pSlot->GetSlotId())
                       : rtl::Reference<SdrObject>());
    SdrObject* pObject = xDescribed.get();
    SdPage* pPage = pShell->GetActualPage();
    if (!pObject || !pPage)
        return;

    // the look holds as long as the attributes of new shapes stay as they are
    rJsonWriter.put("styleKey", shapeStyleKeyOf(*pShell));

    // some shapes are always as wide as high, as the custom shape tool makes them
    rJsonWriter.put("asWideAsHigh", SdrObjCustomShape::doConstructOrthogonal(aType));

    // the client maps it from its own box onto the dragged one, so the box goes along in twips;
    // a shape made as wide as high does not start at the corner of the page
    const ::tools::Rectangle aRectangle(pObject->GetLogicRect());
    rJsonWriter.put("x", o3tl::convert(aRectangle.Left(), o3tl::Length::mm100, o3tl::Length::twip));
    rJsonWriter.put("y", o3tl::convert(aRectangle.Top(), o3tl::Length::mm100, o3tl::Length::twip));
    rJsonWriter.put("width", o3tl::convert(aRectangle.GetWidth(), o3tl::Length::mm100,
                                           o3tl::Length::twip));
    rJsonWriter.put("height", o3tl::convert(aRectangle.GetHeight(), o3tl::Length::mm100,
                                            o3tl::Length::twip));
    // the entry the object will have once inserted, which the client can take as created; a
    // shape holds text, so the entry of this view's edit begun on it comes after it, for the
    // client to edit the shape it took as created at once
    auto aObjects = rJsonWriter.startArray("objects");
    VectorContentWriter aWriter(mpDoc, this, OString());
    SdrTextObj* pText = bShape ? DynCastSdrTextObj(pObject) : nullptr;
    if (!pText)
    {
        aWriter.writeObjectOnNoPage(rJsonWriter, pPage, *pObject);
        return;
    }
    // the edit is laid out as a render for the client lays out a running one
    comphelper::COKit::setVectorRendering(true);
    comphelper::ScopeGuard aVectorRenderingGuard(
        [] { comphelper::COKit::setVectorRendering(false); });
    aWriter.writeShapeOnNoPage(rJsonWriter, pPage, *pText,
                               sal_Int32(pShell->GetViewShellBase().GetViewShellId().get()));
}

void SdXImpressDocument::writeTextGhost(::tools::JsonWriter& rJsonWriter,
                                        sd::DrawViewShell& rShell)
{
    SdPage* pPage = rShell.GetActualPage();
    if (!pPage)
        return;

    rJsonWriter.put("styleKey", shapeStyleKeyOf(rShell));
    const sal_Int32 nViewId(rShell.GetViewShellBase().GetViewShellId().get());
    // the edit is laid out as a render for the client lays out a running one
    comphelper::COKit::setVectorRendering(true);
    comphelper::ScopeGuard aVectorRenderingGuard(
        [] { comphelper::COKit::setVectorRendering(false); });
    const auto aWriteText = [&](bool bGrows) {
        const rtl::Reference<SdrObject> xText(rShell.MakeDefaultTextObject(bGrows));
        SdrTextObj* pText = DynCastSdrTextObj(xText.get());
        if (!pText)
            return;
        {
            auto aObjects = rJsonWriter.startArray("objects");
            VectorContentWriter aWriter(mpDoc, this, OString());
            aWriter.writeTextEditOnNoPage(rJsonWriter, pPage, *pText, nViewId);
        }
        // the box the object grew to in the edit
        const ::tools::Rectangle aRectangle(pText->GetLogicRect());
        rJsonWriter.put("x",
                        o3tl::convert(aRectangle.Left(), o3tl::Length::mm100, o3tl::Length::twip));
        rJsonWriter.put("y",
                        o3tl::convert(aRectangle.Top(), o3tl::Length::mm100, o3tl::Length::twip));
        rJsonWriter.put("width", o3tl::convert(aRectangle.GetWidth(), o3tl::Length::mm100,
                                               o3tl::Length::twip));
        rJsonWriter.put("height", o3tl::convert(aRectangle.GetHeight(), o3tl::Length::mm100,
                                                o3tl::Length::twip));
    };

    aWriteText(false);
    auto aGrows = rJsonWriter.startNode("grows");
    aWriteText(true);
}

/*
    A changed style makes the looks a client keeps of shapes wrong, so each view whose new shapes
    take that style gets the new key at once, as the state of .uno:ShapeStyleKey.
*/
void SdXImpressDocument::shapeStyleChanged(SfxStyleSheet& rStyle)
{
    OString& rKey = maShapeStyleKeys[&rStyle];
    const OString aKey = sd::DrawViewShell::GetShapeStyleKey(&rStyle);
    // a change of a style that leaves its attributes as they were leaves the key as well
    if (aKey == rKey)
        return;
    rKey = aKey;

    for (SfxViewShell* pViewShell = SfxViewShell::GetFirst(); pViewShell;
         pViewShell = SfxViewShell::GetNext(*pViewShell))
    {
        if (pViewShell->GetObjectShell() != mpDocShell)
            continue;
        auto* pBase = dynamic_cast<sd::ViewShellBase*>(pViewShell);
        auto* pShell = pBase ? dynamic_cast<sd::DrawViewShell*>(pBase->GetMainViewShell().get())
                             : nullptr;
        if (pShell && pShell->GetNewShapeStyle() == &rStyle)
            pViewShell->viewCallback(COKitCallbackType::STATE_CHANGED,
                                     ".uno:ShapeStyleKey=" + aKey);
    }
}

OString SdXImpressDocument::shapeStyleKeyOf(sd::DrawViewShell& rShell)
{
    SfxStyleSheet* pStyle = rShell.GetNewShapeStyle();
    if (!pStyle)
        return sd::DrawViewShell::GetShapeStyleKey(nullptr);
    // the key holds until the style tells of a change
    const auto aKnown = maShapeStyleKeys.find(pStyle);
    if (aKnown != maShapeStyleKeys.end())
        return aKnown->second;
    StartListening(*pStyle);
    return maShapeStyleKeys.emplace(pStyle, sd::DrawViewShell::GetShapeStyleKey(pStyle))
        .first->second;
}

vcl::IVectorParts* SdXImpressDocument::getVectorPartsInterface() { return this; }

bool SdXImpressDocument::answerVectorCommand(::tools::JsonWriter& rJsonWriter,
                                             std::string_view rCommand)
{
    // A page is named by its part id, the page GUID, and no mode named means the slides.
    return svx::vector::answerPartCommand(
        rCommand, maVectorResources,
        [this, &rJsonWriter](const svx::vector::PartRequest& rRequest)
        {
            writeVectorPrimitives(rJsonWriter, rRequest.maPartId,
                                  rRequest.moMode.value_or(constVectorModeSlides),
                                  rRequest.mnSinceVersion, /*bPush*/ false);
        });
}

std::vector<OString> SdXImpressDocument::getVectorPartIds() { return {}; }

void SdXImpressDocument::forgetVectorPart(std::string_view rPartId)
{
    // A part id names a page in the one form the document writes it in.
    const tools::Guid aGuid(rPartId);
    const OString aWritten = aGuid.getString();
    if (std::string_view(aWritten) != rPartId)
        return;
    // The table starts a part made later above the versions of this one, so a version a client
    // held before names no content a part serves later.
    maVectorParts.forget(aGuid);
}

void SdXImpressDocument::resendVectorObjects(const std::vector<sal_uInt64>& rObjectIds)
{
    if (!mpDoc)
        return;

    for (const sal_uInt64 nObjectId : rObjectIds)
    {
        // the object is looked for on the slides, the notes pages and the master pages
        const SdrObject* pObject = nullptr;
        for (sal_uInt16 nPage = 0; !pObject && nPage < mpDoc->GetPageCount(); ++nPage)
            pObject = mpDoc->GetPage(nPage)->FindObjectByUniqueID(nObjectId);
        for (sal_uInt16 nPage = 0; !pObject && nPage < mpDoc->GetMasterPageCount(); ++nPage)
            pObject = mpDoc->GetMasterPage(nPage)->FindObjectByUniqueID(nObjectId);
        if (!pObject)
            continue;

        const SdrPage* pPage = pObject->getSdrPageFromSdrObject();
        VectorPartState* pState = pPage ? servedPartOf(maVectorParts, *pPage) : nullptr;
        const std::optional<VectorPartAddress> oPart(
            partAndModeOfPage(static_cast<const SdPage*>(pPage)));
        if (!pState || !oPart)
            continue;

        // what was written last of the object and of the groups it lies in is forgotten, so the
        // next write takes them as new and counts the version of the part up for them
        for (const SdrObject* pOne = pObject; pOne; pOne = pOne->getParentSdrObjectFromSdrObject())
        {
            const sal_uInt64 nId(svx::vector::idOf(*pOne));
            pState->maObjectContent.erase(nId);
            pState->maDirtyObjects.insert(nId);
        }
        notifyViewsVectorPartChanged(mpDocShell, *pPage, oPart->mnMode);
    }
}

std::string SdXImpressDocument::getVectorResource(std::string_view rCommand)
{
    return svx::vector::answerResourceCommand(rCommand, maVectorResources);
}

namespace
{
/// The flat outline of a custom shape in twips, as a path of the vector content names its points.
void writeFlatOutline(::tools::JsonWriter& rJsonWriter, const SdrObjCustomShape& rShape)
{
    basegfx::B2DPolyPolygon aOutline(rShape.GetLineGeometry(true));
    const double fTwips(o3tl::convert(1.0, o3tl::Length::mm100, o3tl::Length::twip));
    aOutline.transform(basegfx::utils::createScaleB2DHomMatrix(fTwips, fTwips));

    auto aPolygons = rJsonWriter.startArray("outline");
    for (const basegfx::B2DPolygon& rPolygon : aOutline)
    {
        auto aPolygon = rJsonWriter.startStruct();
        if (rPolygon.isClosed())
            rJsonWriter.put("closed", true);
        auto aPoints = rJsonWriter.startArray("points");
        for (sal_uInt32 nPoint = 0; nPoint < rPolygon.count(); ++nPoint)
        {
            auto aPointNode = rJsonWriter.startStruct();
            const basegfx::B2DPoint aPoint(rPolygon.getB2DPoint(nPoint));
            rJsonWriter.put("x", basegfx::fround<sal_Int64>(aPoint.getX()));
            rJsonWriter.put("y", basegfx::fround<sal_Int64>(aPoint.getY()));
            if (rPolygon.isPrevControlPointUsed(nPoint))
            {
                const basegfx::B2DPoint aBehind(rPolygon.getPrevControlPoint(nPoint));
                rJsonWriter.put("behindX", basegfx::fround<sal_Int64>(aBehind.getX()));
                rJsonWriter.put("behindY", basegfx::fround<sal_Int64>(aBehind.getY()));
            }
            if (rPolygon.isNextControlPointUsed(nPoint))
            {
                const basegfx::B2DPoint aAhead(rPolygon.getNextControlPoint(nPoint));
                rJsonWriter.put("aheadX", basegfx::fround<sal_Int64>(aAhead.getX()));
                rJsonWriter.put("aheadY", basegfx::fround<sal_Int64>(aAhead.getY()));
            }
        }
    }
}
}

void SdXImpressDocument::setClientZoom(int nTilePixelWidth, int /*nTilePixelHeight*/,
                                       int nTileTwipWidth, int /*nTileTwipHeight*/)
{
    SfxViewShell* pViewShell = SfxViewShell::Current();
    if (!pViewShell || nTilePixelWidth <= 0 || nTileTwipWidth <= 0)
        return;
    maPixelsPerTwip[sal_Int32(pViewShell->GetViewShellId().get())]
        = double(nTilePixelWidth) / nTileTwipWidth;
}

double SdXImpressDocument::scenePixelsPerTwip() const
{
    SfxViewShell* pViewShell = SfxViewShell::Current();
    if (!pViewShell)
        return 0.0;
    const auto aFound = maPixelsPerTwip.find(sal_Int32(pViewShell->GetViewShellId().get()));
    return aFound == maPixelsPerTwip.end() ? 0.0 : aFound->second;
}

/*
    A drag of the client that runs on copies of the objects: .uno:BeginInteraction?Ids=12,15
    makes the copies for the view, .uno:EndInteraction drops them. While they are held, the
    setters of that view change the copies instead of the objects, and .uno:InteractionGhost
    answers the copies as the vector content writes objects, with their own ids, marked as
    interaction data, so the client draws them during the drag and never takes them as the page.
    A custom shape adds its flat outline, which is all a point of it acts on, also where the shape
    shows an extrusion. Each answer repeats the Generation the client asked with, which tells an
    answer to an older drag from one to the running one. PixelsPerTwip names the zoom the client
    shows the copies at, and the picture of a 3D scene is drawn at it, with the Quality between 0
    and 1 the client asks, 1 where it asks none.
*/
void SdXImpressDocument::writeInteraction(::tools::JsonWriter& rJsonWriter,
                                          std::string_view aCommand,
                                          const std::map<OUString, OUString>& rParameters)
{
    const auto aParameter = rParameters.find(u"Generation"_ustr);
    const sal_Int64 nGeneration(aParameter == rParameters.end() ? 0
                                                                : aParameter->second.toInt64());
    sd::DrawViewShell* pShell
        = mpDocShell ? dynamic_cast<sd::DrawViewShell*>(mpDocShell->GetViewShell()) : nullptr;
    ::sd::View* pView = pShell ? pShell->GetView() : nullptr;

    const OString aName(aCommand.substr(0, aCommand.find('?')));
    rJsonWriter.put("commandName", aName);
    auto aValues = rJsonWriter.startNode("commandValues");
    rJsonWriter.put("generation", nGeneration);
    if (!pView || SfxViewShell::IsCurrentKitViewReadOnly())
        return;

    if (aName == ".uno:BeginInteraction")
    {
        std::vector<sal_uInt64> aIds;
        const auto aIdsParameter = rParameters.find(u"Ids"_ustr);
        if (aIdsParameter != rParameters.end())
        {
            sal_Int32 nIndex = 0;
            do
            {
                const std::u16string_view aId(
                    o3tl::getToken(aIdsParameter->second, 0, ',', nIndex));
                if (!aId.empty())
                    aIds.push_back(static_cast<sal_uInt64>(o3tl::toInt64(aId)));
            } while (nIndex >= 0);
        }
        pView->BeginCloneInteraction(aIds);
        auto aCopied = rJsonWriter.startArray("ids");
        for (const rtl::Reference<SdrObject>& rClone : pView->GetInteractionClones())
            rJsonWriter.putSimpleValue(static_cast<sal_Int64>(rClone->GetUniqueID()));
        return;
    }

    if (aName == ".uno:EndInteraction")
    {
        pView->EndCloneInteraction();
        getVectorResources().dropInteractionGraphics();
        return;
    }

    SdPage* pPage = pShell->GetActualPage();
    if (!pPage)
        return;
    rJsonWriter.put("interaction", true);
    {
        auto aObjects = rJsonWriter.startArray("objects");
        VectorContentWriter aWriter(mpDoc, this, OString());
        // a 3D scene is drawn at the pixels the client shows it at
        const auto aPixels = rParameters.find(u"PixelsPerTwip"_ustr);
        const double fPixelsPerTwip(aPixels == rParameters.end() ? 0.0
                                                                 : aPixels->second.toDouble());
        const auto aQuality = rParameters.find(u"Quality"_ustr);
        const double fQuality(aQuality == rParameters.end()
                                  ? 1.0
                                  : std::clamp(aQuality->second.toDouble(), 0.0, 1.0));
        // a turned scene has a new picture in each frame, so the frames keep theirs apart
        std::unordered_map<sal_Int64, Graphic> aGraphics;
        for (const rtl::Reference<SdrObject>& rClone : pView->GetInteractionClones())
            aWriter.writeObjectOnNoPage(rJsonWriter, pPage, *rClone, fPixelsPerTwip, &aGraphics,
                                        fQuality);
        getVectorResources().keepInteractionGraphics(std::move(aGraphics));
    }
    auto aOutlines = rJsonWriter.startArray("outlines");
    for (const rtl::Reference<SdrObject>& rClone : pView->GetInteractionClones())
    {
        const auto* pShape = dynamic_cast<const SdrObjCustomShape*>(rClone.get());
        if (!pShape)
            continue;
        auto aOutline = rJsonWriter.startStruct();
        rJsonWriter.put("id", static_cast<sal_Int64>(pShape->GetUniqueID()));
        writeFlatOutline(rJsonWriter, *pShape);
    }
}

void SdXImpressDocument::getCommandValues(::tools::JsonWriter& rJsonWriter,
                                          const KitParsedCommand& rParsed)
{
    const std::string_view& rCommand = rParsed.aRawCommand;
    if (answerVectorCommand(rJsonWriter, rCommand))
        return;

    std::map<OUString, OUString> aMap
        = KitHelper::parseCommandParameters(OUString::fromUtf8(rCommand));

    if (o3tl::starts_with(rCommand, ".uno:ReserveObjectIds"))
    {
        writeReservedObjectIds(rJsonWriter, aMap[u"Count"_ustr].toInt32());
        return;
    }

    if (o3tl::starts_with(rCommand, ".uno:ShapeStyleKey"))
    {
        // the key of the attributes new shapes of the current view take, empty without a view
        rJsonWriter.put("commandName", ".uno:ShapeStyleKey");
        auto aValues = rJsonWriter.startNode("commandValues");
        sd::DrawViewShell* pShell
            = mpDocShell ? dynamic_cast<sd::DrawViewShell*>(mpDocShell->GetViewShell()) : nullptr;
        rJsonWriter.put("styleKey", pShell ? shapeStyleKeyOf(*pShell) : OString());
        return;
    }

    if (o3tl::starts_with(rCommand, ".uno:SlideContentHashes"))
    {
        // The content hash that every slide holds, each with the identifier of its slide, in
        // slide order. No slide is listed when the hashes could not be made. With update=true
        // every hash is made anew first.
        auto aSlides = rJsonWriter.startArray("slides");
        if (!mpDoc)
            return;
        if (rParsed.get("update") == std::string_view("true"))
            sd::UpdateSlideContentHashes(*mpDoc, /*bOnlyMissing=*/false);
        const sd::SlideSectionManager& rSections = mpDoc->GetSectionManager();
        sal_Int32 nSlide = 0;
        for (const sd::SlideContentHash& rSlide : sd::GetSlideContentHashes(*mpDoc))
        {
            auto aSlide = rJsonWriter.startStruct();
            rJsonWriter.put("guid", rSlide.maGuid);
            rJsonWriter.put("hash", rSlide.maHash);
            // The master page the slide uses, by its identifier.
            const SdPage* pPage
                = mpDoc->GetSdPage(static_cast<sal_uInt16>(nSlide), PageKind::Standard);
            if (pPage && pPage->TRG_HasMasterPage())
                rJsonWriter.put("master", pPage->TRG_GetMasterPage().GetGuid().getOUString());
            // The section that holds the slide, by its identifier, empty for a slide outside
            // any section. A slide in a section with no identifier names none.
            const sal_Int32 nSection = rSections.GetSectionIndexForSlide(nSlide++);
            if (nSection < 0)
                rJsonWriter.put("section", OUString());
            else if (!rSections.GetSection(nSection).maId.isEmpty())
                rJsonWriter.put("section", rSections.GetSection(nSection).maId);
        }
        return;
    }

    if (o3tl::starts_with(rCommand, ".uno:ShapeGhost"))
    {
        writeShapeGhost(rJsonWriter, aMap[u"Shape"_ustr]);
        return;
    }

    if (o3tl::starts_with(rCommand, ".uno:BeginInteraction")
        || o3tl::starts_with(rCommand, ".uno:InteractionGhost")
        || o3tl::starts_with(rCommand, ".uno:EndInteraction"))
    {
        writeInteraction(rJsonWriter, rCommand, aMap);
        return;
    }

    if (o3tl::starts_with(rCommand, ".uno:VectorThumbnail"))
    {
        // The slide is named by its index. No index names no slide.
        sal_Int32 nPart = -1;
        if (auto aIterator = aMap.find(u"part"_ustr); aIterator != aMap.end())
            nPart = aIterator->second.toInt32();

        // 200 pixels to the inch stay sharp when the thumbnail is shown large. The clamp keeps
        // every image within what a client can decode.
        sal_Int32 nDpi = 200;
        if (auto aIterator = aMap.find(u"dpi"_ustr); aIterator != aMap.end())
            nDpi = std::clamp<sal_Int32>(aIterator->second.toInt32(), 10, 600);
        writeVectorThumbnail(rJsonWriter, nPart, nDpi);
        return;
    }

    if (o3tl::starts_with(rCommand, ".uno:SecurityLabel"))
    {
        // The document's STANAG marking (empty when unlabelled), for the browser's
        // read-only classification banner. Rendered with the label's provisioned policy.
        rJsonWriter.put("commandName", ".uno:SecurityLabel");
        const cpo::uno::Reference<css::frame::XModel> xModel
            = mpDocShell ? mpDocShell->GetModel() : nullptr;
        const OUString aMarking = xModel.is() ? svx::seclabel::readMarking(xModel) : OUString();
        auto aValues = rJsonWriter.startNode("commandValues");
        rJsonWriter.put("marking", aMarking);
        // Whether this document's format can carry a label; the browser hides the
        // command and its button when false (only OOXML supports the customXml part).
        rJsonWriter.put("supported", xModel.is() && svx::seclabel::modelSupportsLabel(xModel));
        return;
    }

    if (o3tl::starts_with(rCommand, ".uno:ExtractDocumentStructure"))
    {
        OUString aFilter;
        if (auto it = aMap.find(u"filter"_ustr); it != aMap.end())
            aFilter = it->second;

        auto aStructureNode = rJsonWriter.startNode("DocStructure");
        if (aFilter == "text" || aFilter.startsWith("text,"))
            GetDocStructureSlidesText(rJsonWriter, this);
        else
            GetDocStructureSlides(rJsonWriter, this, aMap);
    }
    else if (o3tl::starts_with(rCommand, ".uno:GetDesignTemplateDesigns"))
    {
        // One template's slide layouts and design masters, read from the
        // template document. Deriving them loads the document, so they are
        // queried per template on demand instead of for the whole list at once.
        // This is a separate command from the template list so the two replies
        // are told apart by their command name, not by parsing the query. The
        // layouts are the distinct layouts the example slides cover. The masters
        // are the designs the deck can be themed with, each with the part it
        // plays, so the model can put each slide on the design that fits its
        // role.
        auto itName = aMap.find(u"name"_ustr);
        if (itName != aMap.end())
        {
            // The command name echoes the query so the reply matches the request
            // that asked for this particular template.
            rJsonWriter.put("commandName", rCommand);
            auto aValues = rJsonWriter.startNode("commandValues");

            OUString aTemplateUrl;
            for (const auto& [rName, rUrl] : sd::CollectDesignTemplates())
            {
                if (rName.equalsIgnoreAsciiCase(itName->second))
                {
                    aTemplateUrl = rUrl;
                    break;
                }
            }

            SdDrawDocument* pTemplate
                = (!aTemplateUrl.isEmpty() && mpDoc) ? mpDoc->OpenBookmarkDoc(aTemplateUrl)
                                                     : nullptr;
            if (pTemplate)
            {
                {
                    auto aLayoutsNode = rJsonWriter.startArray("layouts");
                    std::set<AutoLayout> aSeenLayouts;
                    const sal_uInt16 nSlides = pTemplate->GetSdPageCount(PageKind::Standard);
                    for (sal_uInt16 i = 0; i < nSlides; ++i)
                    {
                        SdPage* pSlide = pTemplate->GetSdPage(i, PageKind::Standard);
                        if (!pSlide || !aSeenLayouts.insert(pSlide->GetAutoLayout()).second)
                            continue;
                        rJsonWriter.putSimpleValue(
                            SdPage::autoLayoutToString(pSlide->GetAutoLayout()));
                    }
                }
                {
                    auto aMastersNode = rJsonWriter.startArray("masters");
                    for (const auto& rMaster : sd::CollectDesignTemplateMasters(*pTemplate))
                    {
                        auto aEntry = rJsonWriter.startStruct();
                        rJsonWriter.put("name", rMaster.maName);
                        // A master that plays no part reports as "other" and is
                        // not offered to the model as a part.
                        rJsonWriter.put("role", sd::DesignRoleToWireName(rMaster.meRole));
                        // Whether the part came from the template's declared
                        // manifest or from the name-and-example heuristic. This
                        // tells a template author whether their manifest was
                        // read.
                        rJsonWriter.put("source",
                                        rMaster.mbDeclared ? "declared" : "inferred");
                    }
                }
                // A declared manifest may also carry an image art-direction
                // sentence and content budgets. They are reported only when the
                // manifest states them, so a template with no manifest leaves
                // them out and the server keeps its own defaults.
                if (std::optional<sd::AIDesignManifest> oManifest
                    = sd::ReadAIDesignManifest(*pTemplate))
                {
                    if (!oManifest->maArtDirection.isEmpty())
                        rJsonWriter.put("artDirection", oManifest->maArtDirection);
                    if (oManifest->moMaxSlides || oManifest->moMaxItemsPerBullets
                        || oManifest->moMaxItemLength || oManifest->moMaxTitleLength)
                    {
                        auto aBudgets = rJsonWriter.startNode("budgets");
                        if (oManifest->moMaxSlides)
                            rJsonWriter.put("maxSlides", *oManifest->moMaxSlides);
                        if (oManifest->moMaxItemsPerBullets)
                            rJsonWriter.put("maxItemsPerBullets",
                                            *oManifest->moMaxItemsPerBullets);
                        if (oManifest->moMaxItemLength)
                            rJsonWriter.put("maxItemLength", *oManifest->moMaxItemLength);
                        if (oManifest->moMaxTitleLength)
                            rJsonWriter.put("maxTitleLength", *oManifest->moMaxTitleLength);
                    }
                }
                mpDoc->CloseBookmarkDoc();
            }
        }
    }
    else if (o3tl::starts_with(rCommand, ".uno:GetDesignTemplates"))
    {
        // The design templates the user can pick from to style a generated
        // deck: the bundled set plus any preset templates, each with its
        // thumbnail as a PNG data URL. Wrapped as commandName plus
        // commandValues, the shape every commandvalues response carries.
        rJsonWriter.put("commandName", ".uno:GetDesignTemplates");
        auto aValues = rJsonWriter.startNode("commandValues");
        auto aTemplatesNode = rJsonWriter.startArray("templates");
        for (const auto& [rName, rTemplateUrl] : sd::CollectDesignTemplates())
        {
            auto aEntry = rJsonWriter.startStruct();
            rJsonWriter.put("name", rName);
            const OUString aThumbnail = lcl_ReadTemplateThumbnailDataUrl(rTemplateUrl);
            if (!aThumbnail.isEmpty())
                rJsonWriter.put("thumbnail", aThumbnail);
        }
    }
}

void SdXImpressDocument::pushVectorPrimitivesDelta(::tools::JsonWriter& rJsonWriter,
                                                   std::string_view rPartId, int nMode)
{
    writeVectorPrimitives(rJsonWriter, OString(rPartId), nMode, svx::vector::Version::Whole,
                          /*bPush*/ true);
}

void SdXImpressDocument::writeVectorPrimitives(::tools::JsonWriter& rJsonWriter,
                                               const OString& rPartId, sal_Int32 nMode,
                                               svx::vector::Version nSinceVersion, bool bPush)
{
    if (!mpDoc)
        return;

    // This reader draws from the model, so an open edit has to broadcast.
    mpDoc->SetDrawnFromModel(true);

    // This render is not the view's own. The text edit measures a selection while it is
    // decomposed, and the flag keeps that measurement from reaching the client as the view's
    // selection.
    comphelper::COKit::setVectorRendering(true);
    comphelper::ScopeGuard aVectorRenderingGuard(
        [] { comphelper::COKit::setVectorRendering(false); });

    VectorContentWriter aContentWriter(mpDoc, this, rPartId, nMode);
    SdPage* pPage = aContentWriter.resolvePage();

    if (!pPage)
    {
        // A push writes nothing for a page that is not there. A pull gets the header alone.
        if (!bPush)
            aContentWriter.writeMissingPage(rJsonWriter);
        return;
    }

    // A push goes to the clients that hold the part, so it writes nothing for a part the model
    // holds no state of. A pull makes the state.
    VectorPartState* pState = bPush ? maVectorParts.find(vectorPartKeyOf(*pPage))
                                    : &maVectorParts.get(vectorPartKeyOf(*pPage));
    if (!pState)
        return;

    svx::vector::PartCallbacks aCallbacks;
    aCallbacks.maResolve = [&](svx::vector::Version nFrom)
    {
        aContentWriter.setSinceVersion(nFrom);
        aContentWriter.resolve(rJsonWriter, pPage);
    };
    aCallbacks.maWriteHeader
        = [&](bool /*bDelta*/) { aContentWriter.writeHeader(rJsonWriter, pPage); };
    aCallbacks.maWriteOrder = [&]() { aContentWriter.writeObjectOrder(rJsonWriter, pPage); };
    aCallbacks.maWriteEntries
        = [&](svx::vector::Version /*nFrom*/) { aContentWriter.writeEntries(rJsonWriter, pPage); };

    svx::vector::writePart(rJsonWriter, pState->maVerTracker, nSinceVersion, bPush, aCallbacks);
}

void SdXImpressDocument::writeVectorThumbnail(::tools::JsonWriter& rJsonWriter, sal_Int32 nPart,
                                              sal_Int32 nDpi)
{
    SdPage* pPage = nullptr;
    if (mpDoc && nPart >= 0 && nPart < mpDoc->GetSdPageCount(PageKind::Standard))
        pPage = mpDoc->GetSdPage(sal_uInt16(nPart), PageKind::Standard);
    if (!pPage)
    {
        rJsonWriter.put("type", "vectorthumbnail");
        rJsonWriter.put("part", nPart);
        rJsonWriter.put("error", "nopage");
        return;
    }

    // The flag marks this write as a render, so a text edit reports only the view's own selection.
    comphelper::COKit::setVectorRendering(true);
    comphelper::ScopeGuard aVectorRenderingGuard(
        [] { comphelper::COKit::setVectorRendering(false); });

    rJsonWriter.put("part", nPart);
    rJsonWriter.put("dpi", nDpi);
    VectorContentWriter aContentWriter(mpDoc, this, pPage->GetGuid().getString(),
                                       constVectorModeSlides);
    aContentWriter.setThumbnail(nDpi);
    if (SdPage* pThumbnailPage = aContentWriter.resolvePage())
        aContentWriter.writeThumbnail(rJsonWriter, pThumbnailPage);
}

/******************************************************************************
*                                                                             *
******************************************************************************/
SdPage* SdXImpressDocument::InsertSdPage( sal_uInt16 nPage, bool bDuplicate )
{
    sal_uInt16 nPageCount = mpDoc->GetSdPageCount( PageKind::Standard );
    SdrLayerAdmin& rLayerAdmin = mpDoc->GetLayerAdmin();
    SdrLayerID aBckgrnd = rLayerAdmin.GetLayerID(sUNO_LayerName_background);
    SdrLayerID aBckgrndObj = rLayerAdmin.GetLayerID(sUNO_LayerName_background_objects);

    rtl::Reference<SdPage> pStandardPage;

    if( 0 == nPageCount )
    {
        // this is only used for clipboard where we only have one page
        pStandardPage = mpDoc->AllocSdPage(false);

        Size aDefSize(21000, 29700);   // A4 portrait orientation
        pStandardPage->SetSize( aDefSize );
        mpDoc->InsertPage(pStandardPage.get(), 0);
    }
    else
    {
        // here we determine the page after which we should insert
        const sal_uInt16 nPreviousPage = std::min(static_cast<sal_uInt16>(nPageCount - 1), nPage);
        SdPage* pPreviousStandardPage = mpDoc->GetSdPage(nPreviousPage, PageKind::Standard);

        // A slide after the canvas page is made like the slide that follows it, as the canvas
        // page is no slide to take the size and the master page from. The canvas page itself is
        // not duplicated.
        SdPage* pTemplateStandardPage = pPreviousStandardPage;
        if (pPreviousStandardPage->IsCanvasPage())
        {
            if (bDuplicate)
                return nullptr;
            if (nPreviousPage + 1 < nPageCount)
                pTemplateStandardPage = mpDoc->GetSdPage(nPreviousPage + 1, PageKind::Standard);
        }
        SdPage* pTemplateNotesPage
            = static_cast<SdPage*>(mpDoc->GetPage(pTemplateStandardPage->GetPageNum() + 1));

        SdrLayerIDSet aVisibleLayers = pTemplateStandardPage->TRG_GetMasterPageVisibleLayers();
        bool bIsPageBack = aVisibleLayers.IsSet( aBckgrnd );
        bool bIsPageObj = aVisibleLayers.IsSet( aBckgrndObj );

        // AutoLayouts must be ready
        mpDoc->StopWorkStartupDelay();

        /* First we create a standard page and then a notes page. It is
           guaranteed, that after a standard page the corresponding notes page
           follows. */

        sal_uInt16 nStandardPageNum = pPreviousStandardPage->GetPageNum() + 2;
        sal_uInt16 nNotesPageNum = nStandardPageNum + 1;

        /**************************************************************
        * standard page
        **************************************************************/
        if( bDuplicate )
            pStandardPage = static_cast<SdPage*>( pTemplateStandardPage->CloneSdrPage(*mpDoc).get() );
        else
            pStandardPage = mpDoc->AllocSdPage(false);

        pStandardPage->SetSize( pTemplateStandardPage->GetSize() );
        pStandardPage->SetBorder( pTemplateStandardPage->GetLeftBorder(),
                                    pTemplateStandardPage->GetUpperBorder(),
                                    pTemplateStandardPage->GetRightBorder(),
                                    pTemplateStandardPage->GetLowerBorder() );
        pStandardPage->SetOrientation( pTemplateStandardPage->GetOrientation() );
        pStandardPage->SetName(OUString());

        // insert page after current page
        mpDoc->InsertPage(pStandardPage.get(), nStandardPageNum);

        if( !bDuplicate )
        {
            // use MasterPage of the template page
            pStandardPage->TRG_SetMasterPage(pTemplateStandardPage->TRG_GetMasterPage());
            pStandardPage->SetLayoutName( pTemplateStandardPage->GetLayoutName() );
            pStandardPage->SetAutoLayout(AUTOLAYOUT_NONE, true );
        }

        aBckgrnd = rLayerAdmin.GetLayerID(sUNO_LayerName_background);
        aBckgrndObj = rLayerAdmin.GetLayerID(sUNO_LayerName_background_objects);
        aVisibleLayers.Set(aBckgrnd, bIsPageBack);
        aVisibleLayers.Set(aBckgrndObj, bIsPageObj);
        pStandardPage->TRG_SetMasterPageVisibleLayers(aVisibleLayers);

        /**************************************************************
        * notes page
        **************************************************************/
        rtl::Reference<SdPage> pNotesPage;

        if( bDuplicate )
            pNotesPage = static_cast<SdPage*>( pTemplateNotesPage->CloneSdrPage(*mpDoc).get() );
        else
            pNotesPage = mpDoc->AllocSdPage(false);

        pNotesPage->SetSize( pTemplateNotesPage->GetSize() );
        pNotesPage->SetBorder( pTemplateNotesPage->GetLeftBorder(),
                                pTemplateNotesPage->GetUpperBorder(),
                                pTemplateNotesPage->GetRightBorder(),
                                pTemplateNotesPage->GetLowerBorder() );
        pNotesPage->SetOrientation( pTemplateNotesPage->GetOrientation() );
        pNotesPage->SetName(OUString());
        pNotesPage->SetPageKind(PageKind::Notes);

        // insert page after current page
        mpDoc->InsertPage(pNotesPage.get(), nNotesPageNum);

        if( !bDuplicate )
        {
            // use MasterPage of the template page
            pNotesPage->TRG_SetMasterPage(pTemplateNotesPage->TRG_GetMasterPage());
            pNotesPage->SetLayoutName( pTemplateNotesPage->GetLayoutName() );
            pNotesPage->SetAutoLayout(AUTOLAYOUT_NOTES, true );
        }
    }

    SetModified();

    return pStandardPage.get();
}

void SdXImpressDocument::SetModified() noexcept
{
    if( mpDoc )
        mpDoc->SetChanged();
}

// XModel
void SdXImpressDocument::lockControllers(  )
{
    ::SolarMutexGuard aGuard;

    if( nullptr == mpDoc )
        throw lang::DisposedException();

    mpDoc->setLock(true);
}

void SdXImpressDocument::unlockControllers(  )
{
    ::SolarMutexGuard aGuard;

    if( nullptr == mpDoc )
        throw lang::DisposedException();

    if( mpDoc->isLocked() )
    {
        mpDoc->setLock(false);
    }
}

bool SdXImpressDocument::hasControllersLocked(  )
{
    ::SolarMutexGuard aGuard;

    if( nullptr == mpDoc )
        throw lang::DisposedException();

    return mpDoc->isLocked();
}

uno::Reference < container::XIndexAccess > SdXImpressDocument::getViewData()
{
    ::SolarMutexGuard aGuard;

    if( nullptr == mpDoc )
        throw lang::DisposedException();

    uno::Reference < container::XIndexAccess > xRet( SfxBaseModel::getViewData() );

    if( !xRet.is() )
    {
        const std::vector<std::unique_ptr<sd::FrameView>> &rList = mpDoc->GetFrameViewList();

        if( !rList.empty() )
        {
            xRet = new comphelper::IndexedPropertyValuesContainer();

            uno::Reference < container::XIndexContainer > xCont( xRet, uno::UNO_QUERY );
            DBG_ASSERT( xCont.is(), "SdXImpressDocument::getViewData() failed for OLE object" );
            if( xCont.is() )
            {
                for( sal_uInt32 i = 0, n = rList.size(); i < n; i++ )
                {
                    ::sd::FrameView* pFrameView = rList[ i ].get();

                    cpo::uno::Sequence< beans::PropertyValue > aSeq;
                    pFrameView->WriteUserDataSequence( aSeq );
                    xCont->insertByIndex( i, cpo::uno::Any( aSeq ) );
                }
            }
        }
    }

    return xRet;
}

void SdXImpressDocument::setViewData( const uno::Reference < container::XIndexAccess >& xData )
{
    ::SolarMutexGuard aGuard;

    if( nullptr == mpDoc )
        throw lang::DisposedException();

    SfxBaseModel::setViewData( xData );
    if( !(mpDocShell && (mpDocShell->GetCreateMode() == SfxObjectCreateMode::EMBEDDED) && xData.is()) )
        return;

    const sal_Int32 nCount = xData->getCount();

    std::vector<std::unique_ptr<sd::FrameView>> &rViews = mpDoc->GetFrameViewList();

    rViews.clear();

    cpo::uno::Sequence< beans::PropertyValue > aSeq;
    for( sal_Int32 nIndex = 0; nIndex < nCount; nIndex++ )
    {
        if( xData->getByIndex( nIndex ) >>= aSeq )
        {
            std::unique_ptr<::sd::FrameView> pFrameView(new ::sd::FrameView( mpDoc ));
            pFrameView->ReadUserDataSequence( aSeq );
            rViews.push_back( std::move(pFrameView) );
        }
    }
}

// XDrawPageDuplicator
uno::Reference< drawing::XDrawPage > SdXImpressDocument::duplicate( const uno::Reference< drawing::XDrawPage >& xPage )
{
    ::SolarMutexGuard aGuard;

    if( nullptr == mpDoc )
        throw lang::DisposedException();

    // get pPage from xPage and determine the Id (nPos ) afterwards
    SvxDrawPage* pSvxPage = comphelper::getFromUnoTunnel<SvxDrawPage>( xPage );
    if( pSvxPage )
    {
        SdPage* pPage = static_cast<SdPage*>( pSvxPage->GetSdrPage() );
        sal_uInt16 nPos = pPage->GetPageNum();
        nPos = ( nPos - 1 ) / 2;
        pPage = InsertSdPage( nPos, true );
        if( pPage )
        {
            uno::Reference< drawing::XDrawPage > xDrawPage( pPage->getUnoPage() );
            return xDrawPage;
        }
    }

    uno::Reference< drawing::XDrawPage > xDrawPage;
    return xDrawPage;
}

// XDrawPagesSupplier
uno::Reference< drawing::XDrawPages > SdXImpressDocument::getDrawPages()
{
    ::SolarMutexGuard aGuard;

    return getSdDrawPages();
}

rtl::Reference< SdDrawPagesAccess > SdXImpressDocument::getSdDrawPages()
{
    if( nullptr == mpDoc )
        throw lang::DisposedException();

    rtl::Reference< SdDrawPagesAccess > xDrawPages( mxDrawPagesAccess );

    if( !xDrawPages.is() )
    {
        initializeDocument();
        xDrawPages = new SdDrawPagesAccess(*this);
        mxDrawPagesAccess = xDrawPages.get();
    }

    return xDrawPages;
}

// XMasterPagesSupplier
uno::Reference< drawing::XDrawPages > SdXImpressDocument::getMasterPages()
{
    ::SolarMutexGuard aGuard;

    if( nullptr == mpDoc )
        throw lang::DisposedException();

    rtl::Reference< SdMasterPagesAccess > xMasterPages( mxMasterPagesAccess );

    if( !xMasterPages.is() )
    {
        if ( !hasControllersLocked() )
            initializeDocument();
        xMasterPages = new SdMasterPagesAccess(*this);
        mxMasterPagesAccess = xMasterPages.get();
    }

    return xMasterPages;
}

// XLayerManagerSupplier
uno::Reference< container::XNameAccess > SdXImpressDocument::getLayerManager(  )
{
    ::SolarMutexGuard aGuard;

    if( nullptr == mpDoc )
        throw lang::DisposedException();

    rtl::Reference< SdLayerManager >  xLayerManager( mxLayerManager );

    if( !xLayerManager.is() )
    {
        xLayerManager = new SdLayerManager(*this);
        mxLayerManager = xLayerManager.get();
    }

    return xLayerManager;
}

// XCustomPresentationSupplier
uno::Reference< container::XNameContainer > SdXImpressDocument::getCustomPresentations()
{
    ::SolarMutexGuard aGuard;

    if( nullptr == mpDoc )
        throw lang::DisposedException();

    rtl::Reference< SdXCustomPresentationAccess >  xCustomPres( mxCustomPresentationAccess );

    if( !xCustomPres.is() )
    {
        xCustomPres = new SdXCustomPresentationAccess(*this);
        mxCustomPresentationAccess = xCustomPres.get();
    }

    return xCustomPres;
}

// XPresentationSupplier
uno::Reference< presentation::XPresentation > SdXImpressDocument::getPresentation()
{
    return getSlideShow();
}

rtl::Reference< sd::SlideShow > SdXImpressDocument::getSlideShow()
{
    ::SolarMutexGuard aGuard;

    if( nullptr == mpDoc )
        throw lang::DisposedException();

    return mpDoc->getSlideShow();
}

// XHandoutMasterSupplier
uno::Reference< drawing::XDrawPage > SdXImpressDocument::getHandoutMasterPage()
{
    ::SolarMutexGuard aGuard;

    if( nullptr == mpDoc )
        throw lang::DisposedException();

    uno::Reference< drawing::XDrawPage > xPage;

    initializeDocument();
    SdPage* pPage = mpDoc->GetMasterSdPage(0, PageKind::Handout);
    if (pPage)
        xPage.set(pPage->getUnoPage());
    return xPage;
}

// XMultiServiceFactory ( SvxFmMSFactory )

cpo::uno::Reference<cpo::uno::XInterface> SdXImpressDocument::create(
    OUString const & aServiceSpecifier, OUString const & referer)
{
    ::SolarMutexGuard aGuard;

    if( nullptr == mpDoc )
        throw lang::DisposedException();

    if( aServiceSpecifier == "com.sun.star.drawing.DashTable" )
    {
        if( !mxDashTable.is() )
            mxDashTable = SvxUnoDashTable_createInstance( mpDoc );

        return mxDashTable;
    }
    if( aServiceSpecifier == "com.sun.star.drawing.GradientTable" )
    {
        if( !mxGradientTable.is() )
            mxGradientTable = SvxUnoGradientTable_createInstance( mpDoc );

        return mxGradientTable;
    }
    if( aServiceSpecifier == "com.sun.star.drawing.HatchTable" )
    {
        if( !mxHatchTable.is() )
            mxHatchTable = SvxUnoHatchTable_createInstance( mpDoc );

        return mxHatchTable;
    }
    if( aServiceSpecifier == "com.sun.star.drawing.BitmapTable" )
    {
        if( !mxBitmapTable.is() )
            mxBitmapTable = SvxUnoBitmapTable_createInstance( mpDoc );

        return mxBitmapTable;
    }
    if( aServiceSpecifier == "com.sun.star.drawing.TransparencyGradientTable" )
    {
        if( !mxTransGradientTable.is() )
            mxTransGradientTable = SvxUnoTransGradientTable_createInstance( mpDoc );

        return mxTransGradientTable;
    }
    if( aServiceSpecifier == "com.sun.star.drawing.MarkerTable" )
    {
        if( !mxMarkerTable.is() )
            mxMarkerTable = SvxUnoMarkerTable_createInstance( mpDoc );

        return mxMarkerTable;
    }
    if( aServiceSpecifier == "com.sun.star.text.NumberingRules" )
    {
        return uno::Reference< cpo::uno::XInterface >( SvxCreateNumRule( mpDoc ), uno::UNO_QUERY );
    }
    if( aServiceSpecifier == "com.sun.star.drawing.Background" )
    {
        return uno::Reference<cpo::uno::XInterface>(cppu::getXWeak(new SdUnoPageBackground(mpDoc)));
    }

    if( aServiceSpecifier == "com.sun.star.drawing.Defaults" )
    {
        if( !mxDrawingPool.is() )
            mxDrawingPool = SdUnoCreatePool( mpDoc );

        return mxDrawingPool;

    }

    if ( aServiceSpecifier == sUNO_Service_ImageMapRectangleObject )
    {
        return SvUnoImageMapRectangleObject_createInstance( ImplGetSupportedMacroItems() );
    }

    if ( aServiceSpecifier == sUNO_Service_ImageMapCircleObject )
    {
        return SvUnoImageMapCircleObject_createInstance( ImplGetSupportedMacroItems() );
    }

    if ( aServiceSpecifier == sUNO_Service_ImageMapPolygonObject )
    {
        return SvUnoImageMapPolygonObject_createInstance( ImplGetSupportedMacroItems() );
    }

    if( aServiceSpecifier == "com.sun.star.document.Settings" ||
        ( !mbImpressDoc && ( aServiceSpecifier == "com.sun.star.drawing.DocumentSettings" ) ) ||
        (  mbImpressDoc && ( aServiceSpecifier == "com.sun.star.presentation.DocumentSettings" ) ) )
    {
        return sd::DocumentSettings_createInstance( this );
    }

    if( aServiceSpecifier == "com.sun.star.text.TextField.DateTime" ||
        aServiceSpecifier == "com.sun.star.text.textfield.DateTime" )
    {
        return cppu::getXWeak(new SvxUnoTextField(text::textfield::Type::DATE));
    }

    if( aServiceSpecifier == "com.sun.star.presentation.TextField.Header" ||
        aServiceSpecifier == "com.sun.star.presentation.textfield.Header" )
    {
        return cppu::getXWeak(new SvxUnoTextField(text::textfield::Type::PRESENTATION_HEADER));
    }

    if( aServiceSpecifier == "com.sun.star.presentation.TextField.Footer" ||
        aServiceSpecifier == "com.sun.star.presentation.textfield.Footer" )
    {
        return cppu::getXWeak(new SvxUnoTextField(text::textfield::Type::PRESENTATION_FOOTER));
    }

    if( aServiceSpecifier == "com.sun.star.presentation.TextField.DateTime" ||
        aServiceSpecifier == "com.sun.star.presentation.textfield.DateTime" )
    {
        return cppu::getXWeak(new SvxUnoTextField(text::textfield::Type::PRESENTATION_DATE_TIME));
    }

    if( aServiceSpecifier == "com.sun.star.text.TextField.PageName" ||
        aServiceSpecifier == "com.sun.star.text.textfield.PageName" )
    {
        return cppu::getXWeak(new SvxUnoTextField(text::textfield::Type::PAGE_NAME));
    }

    if (aServiceSpecifier == "com.sun.star.text.TextField.DocInfo.Custom" ||
        aServiceSpecifier == "com.sun.star.text.textfield.DocInfo.Custom")
    {
        return cppu::getXWeak(new SvxUnoTextField(text::textfield::Type::DOCINFO_CUSTOM));
    }

    if( aServiceSpecifier == "com.sun.star.xml.NamespaceMap" )
    {
        static const sal_uInt16 aWhichIds[] = { SDRATTR_XMLATTRIBUTES, EE_CHAR_XMLATTRIBS, EE_PARA_XMLATTRIBS, 0 };

        return svx::NamespaceMap_createInstance( aWhichIds, &mpDoc->GetItemPool() );
    }

    // Support creation of GraphicStorageHandler and EmbeddedObjectResolver
    if (aServiceSpecifier == "com.sun.star.document.ExportGraphicStorageHandler")
    {
        return cppu::getXWeak(new SvXMLGraphicHelper(SvXMLGraphicHelperMode::Write));
    }

    if (aServiceSpecifier == "com.sun.star.document.ImportGraphicStorageHandler")
    {
        return cppu::getXWeak(new SvXMLGraphicHelper(SvXMLGraphicHelperMode::Read));
    }

    if( aServiceSpecifier == "com.sun.star.document.ExportEmbeddedObjectResolver" )
    {
        comphelper::IEmbeddedHelper* pPersist = mpDoc->GetPersist();
        if( nullptr == pPersist )
            throw lang::DisposedException();

        return cppu::getXWeak(new SvXMLEmbeddedObjectHelper( *pPersist, SvXMLEmbeddedObjectHelperMode::Write ));
    }

    if( aServiceSpecifier == "com.sun.star.document.ImportEmbeddedObjectResolver" )
    {
        comphelper::IEmbeddedHelper* pPersist = mpDoc->GetPersist();
        if( nullptr == pPersist )
            throw lang::DisposedException();

        return cppu::getXWeak(new SvXMLEmbeddedObjectHelper( *pPersist, SvXMLEmbeddedObjectHelperMode::Read ));
    }

    uno::Reference< cpo::uno::XInterface > xRet;

    if (std::u16string_view aType; aServiceSpecifier.startsWith("com.sun.star.presentation.", &aType))
    {
        SdrObjKind nType;
        // create a shape wrapper
        if( o3tl::starts_with(aType, u"TitleTextShape" ) )
        {
            nType = SdrObjKind::Text;
        }
        else if( o3tl::starts_with(aType, u"OutlinerShape" ) )
        {
            nType = SdrObjKind::Text;
        }
        else if( o3tl::starts_with(aType, u"SubtitleShape" ) )
        {
            nType = SdrObjKind::Text;
        }
        else if( o3tl::starts_with(aType, u"GraphicObjectShape" ) )
        {
            nType = SdrObjKind::Graphic;
        }
        else if( o3tl::starts_with(aType, u"PageShape" ) )
        {
            nType = SdrObjKind::Page;
        }
        else if( o3tl::starts_with(aType, u"OLE2Shape" ) )
        {
            nType = SdrObjKind::OLE2;
        }
        else if( o3tl::starts_with(aType, u"ChartShape" ) )
        {
            nType = SdrObjKind::OLE2;
        }
        else if( o3tl::starts_with(aType, u"CalcShape" ) )
        {
            nType = SdrObjKind::OLE2;
        }
        else if( o3tl::starts_with(aType, u"TableShape" ) )
        {
            nType = SdrObjKind::Table;
        }
        else if( o3tl::starts_with(aType, u"OrgChartShape" ) )
        {
            nType = SdrObjKind::OLE2;
        }
        else if( o3tl::starts_with(aType, u"NotesShape" ) )
        {
            nType = SdrObjKind::Text;
        }
        else if( o3tl::starts_with(aType, u"HandoutShape" ) )
        {
            nType = SdrObjKind::Page;
        }
        else if( o3tl::starts_with(aType, u"FooterShape" ) )
        {
            nType = SdrObjKind::Text;
        }
        else if( o3tl::starts_with(aType, u"HeaderShape" ) )
        {
            nType = SdrObjKind::Text;
        }
        else if( o3tl::starts_with(aType, u"SlideNumberShape" ) )
        {
            nType = SdrObjKind::Text;
        }
        else if( o3tl::starts_with(aType, u"DateTimeShape" ) )
        {
            nType = SdrObjKind::Text;
        }
        else if( o3tl::starts_with(aType, u"MediaShape" ) )
        {
            nType = SdrObjKind::Media;
        }
        else
        {
            throw lang::ServiceNotRegisteredException();
        }

        // create the API wrapper
        rtl::Reference<SvxShape> pShape = CreateSvxShapeByTypeAndInventor(nType, SdrInventor::Default, referer);

        // set shape type
        if( pShape && !mbClipBoard )
            pShape->SetShapeType(aServiceSpecifier);

        xRet = cppu::getXWeak(pShape.get());
    }
    else if ( aServiceSpecifier == "com.sun.star.drawing.TableShape" )
    {
        rtl::Reference<SvxShape> pShape = CreateSvxShapeByTypeAndInventor( SdrObjKind::Table, SdrInventor::Default, referer );
        if( pShape && !mbClipBoard )
            pShape->SetShapeType(aServiceSpecifier);

        xRet = cppu::getXWeak(pShape.get());
    }
    else
    {
        xRet = SvxFmMSFactory::createInstance( aServiceSpecifier );
    }

    uno::Reference< drawing::XShape > xShape( xRet, uno::UNO_QUERY );
    SvxShape* pShape = xShape.is() ? comphelper::getFromUnoTunnel<SvxShape>(xShape) : nullptr;
    if (pShape)
    {
        xRet.clear();
        new SdXShape( pShape, this );
        xRet = xShape;
        xShape.clear();
    }

    return xRet;
}

uno::Reference< cpo::uno::XInterface > SdXImpressDocument::createInstance( const OUString& aServiceSpecifier )
{
    return create(aServiceSpecifier, u""_ustr);
}

cpo::uno::Reference<cpo::uno::XInterface>
SdXImpressDocument::createInstanceWithArguments(
    OUString const & ServiceSpecifier,
    cpo::uno::Sequence<cpo::uno::Any> const & Arguments)
{
    OUString arg;
    if ((ServiceSpecifier == "com.sun.star.drawing.GraphicObjectShape"
         || ServiceSpecifier == "com.sun.star.drawing.FrameShape"
         || ServiceSpecifier == "com.sun.star.drawing.OLE2Shape"
         || ServiceSpecifier == "com.sun.star.drawing.MediaShape"
         || ServiceSpecifier == "com.sun.star.presentation.MediaShape")
        && Arguments.getLength() == 1 && (Arguments[0] >>= arg))
    {
        return create(ServiceSpecifier, arg);
    }
    return SvxFmMSFactory::createInstanceWithArguments(
        ServiceSpecifier, Arguments);
}

cpo::uno::Sequence< OUString > SdXImpressDocument::getAvailableServiceNames()
{
    ::SolarMutexGuard aGuard;

    if( nullptr == mpDoc )
        throw lang::DisposedException();

    const cpo::uno::Sequence< OUString > aSNS_ORG( SvxFmMSFactory::getAvailableServiceNames() );

    cpo::uno::Sequence< OUString > aSNS_Common{ u"com.sun.star.drawing.DashTable"_ustr,
                                           u"com.sun.star.drawing.GradientTable"_ustr,
                                           u"com.sun.star.drawing.HatchTable"_ustr,
                                           u"com.sun.star.drawing.BitmapTable"_ustr,
                                           u"com.sun.star.drawing.TransparencyGradientTable"_ustr,
                                           u"com.sun.star.drawing.MarkerTable"_ustr,
                                           u"com.sun.star.text.NumberingRules"_ustr,
                                           u"com.sun.star.drawing.Background"_ustr,
                                           u"com.sun.star.document.Settings"_ustr,
                                           sUNO_Service_ImageMapRectangleObject,
                                           sUNO_Service_ImageMapCircleObject,
                                           sUNO_Service_ImageMapPolygonObject,
                                           u"com.sun.star.xml.NamespaceMap"_ustr,

                                           // Support creation of GraphicStorageHandler and EmbeddedObjectResolver
                                           u"com.sun.star.document.ExportGraphicStorageHandler"_ustr,
                                           u"com.sun.star.document.ImportGraphicStorageHandler"_ustr,
                                           u"com.sun.star.document.ExportEmbeddedObjectResolver"_ustr,
                                           u"com.sun.star.document.ImportEmbeddedObjectResolver"_ustr,
                                           u"com.sun.star.drawing.TableShape"_ustr };

    cpo::uno::Sequence< OUString > aSNS_Specific;

    if(mbImpressDoc)
        aSNS_Specific = { u"com.sun.star.presentation.TitleTextShape"_ustr,
                          u"com.sun.star.presentation.OutlinerShape"_ustr,
                          u"com.sun.star.presentation.SubtitleShape"_ustr,
                          u"com.sun.star.presentation.GraphicObjectShape"_ustr,
                          u"com.sun.star.presentation.ChartShape"_ustr,
                          u"com.sun.star.presentation.PageShape"_ustr,
                          u"com.sun.star.presentation.OLE2Shape"_ustr,
                          u"com.sun.star.presentation.TableShape"_ustr,
                          u"com.sun.star.presentation.OrgChartShape"_ustr,
                          u"com.sun.star.presentation.NotesShape"_ustr,
                          u"com.sun.star.presentation.HandoutShape"_ustr,
                          u"com.sun.star.presentation.DocumentSettings"_ustr,
                          u"com.sun.star.presentation.FooterShape"_ustr,
                          u"com.sun.star.presentation.HeaderShape"_ustr,
                          u"com.sun.star.presentation.SlideNumberShape"_ustr,
                          u"com.sun.star.presentation.DateTimeShape"_ustr,
                          u"com.sun.star.presentation.CalcShape"_ustr,
                          u"com.sun.star.presentation.MediaShape"_ustr };
    else
        aSNS_Specific = { u"com.sun.star.drawing.DocumentSettings"_ustr };

    return comphelper::concatSequences( aSNS_ORG, aSNS_Common, aSNS_Specific );
}

// lang::XServiceInfo
OUString SdXImpressDocument::getImplementationName()
{
    return u"SdXImpressDocument"_ustr;
    /* // Matching the .component information:
       return mbImpressDoc
           ? OUString("com.sun.star.comp.Draw.PresentationDocument")
           : OUString("com.sun.star.comp.Draw.DrawingDocument");
    */
}

bool SdXImpressDocument::supportsService( const OUString& ServiceName )
{
    return cppu::supportsService(this, ServiceName);
}

cpo::uno::Sequence< OUString > SdXImpressDocument::getSupportedServiceNames()
{
    ::SolarMutexGuard aGuard;

    return { u"com.sun.star.document.OfficeDocument"_ustr,
             u"com.sun.star.drawing.GenericDrawingDocument"_ustr,
             u"com.sun.star.drawing.DrawingDocumentFactory"_ustr,
             mbImpressDoc?u"com.sun.star.presentation.PresentationDocument"_ustr:u"com.sun.star.drawing.DrawingDocument"_ustr };
}

// XPropertySet
uno::Reference< beans::XPropertySetInfo > SdXImpressDocument::getPropertySetInfo(  )
{
    ::SolarMutexGuard aGuard;
    return mpPropSet->getPropertySetInfo();
}

void SdXImpressDocument::setPropertyValue( const OUString& aPropertyName, const cpo::uno::Any& aValue )
{
    ::SolarMutexGuard aGuard;

    if( nullptr == mpDoc )
        throw lang::DisposedException();

    const SfxItemPropertyMapEntry* pEntry = mpPropSet->getPropertyMapEntry(aPropertyName);

    switch( pEntry ? pEntry->nWID : -1 )
    {
        case WID_MODEL_LANGUAGE:
        {
            lang::Locale aLocale;
            if(!(aValue >>= aLocale))
                throw lang::IllegalArgumentException();

            mpDoc->SetLanguage( LanguageTag::convertToLanguageType(aLocale), EE_CHAR_LANGUAGE );
            break;
        }
        case WID_MODEL_TABSTOP:
        {
            sal_Int32 nValue = 0;
            if(!(aValue >>= nValue) || nValue < 0 )
                throw lang::IllegalArgumentException();

            mpDoc->SetDefaultTabulator(static_cast<sal_uInt16>(nValue));
            break;
        }
        case WID_MODEL_VISAREA:
            {
                SfxObjectShell* pEmbeddedObj = mpDoc->GetDocSh();
                if( !pEmbeddedObj )
                    break;

                awt::Rectangle aVisArea;
                if( !(aValue >>= aVisArea) || (aVisArea.Width < 0) || (aVisArea.Height < 0) )
                    throw lang::IllegalArgumentException();

                sal_Int32 nRight, nTop;
                if (o3tl::checked_add(aVisArea.X, aVisArea.Width, nRight) || o3tl::checked_add(aVisArea.Y, aVisArea.Height, nTop))
                    throw lang::IllegalArgumentException();

                pEmbeddedObj->SetVisArea(::tools::Rectangle(aVisArea.X, aVisArea.Y, nRight, nTop));
            }
            break;
        case WID_MODEL_CONTFOCUS:
            {
                bool bFocus = false;
                if( !(aValue >>= bFocus ) )
                    throw lang::IllegalArgumentException();
                mpDoc->SetAutoControlFocus( bFocus );
            }
            break;
        case WID_MODEL_DSGNMODE:
            {
                bool bMode = false;
                if( !(aValue >>= bMode ) )
                    throw lang::IllegalArgumentException();
                mpDoc->SetOpenInDesignMode( bMode );
            }
            break;
        case WID_MODEL_BUILDID:
            aValue >>= maBuildId;
            return;
        case WID_MODEL_MAPUNIT:
        case WID_MODEL_BASICLIBS:
        case WID_MODEL_RUNTIMEUID: // is read-only
        case WID_MODEL_DIALOGLIBS:
        case WID_MODEL_FONTS:
            throw beans::PropertyVetoException();
        case WID_MODEL_INTEROPGRABBAG:
            setGrabBagItem(aValue);
            break;
        case WID_MODEL_SLIDESECTIONS:
        {
            cpo::uno::Sequence<beans::PropertyValue> aSections;
            if (aValue >>= aSections)
                mpDoc->GetSectionManager().SetSectionsFromPropertyValues(aSections);
            break;
        }
        case WID_MODEL_SLIDELINKS:
        {
            cpo::uno::Sequence<beans::PropertyValue> aLinks;
            if (aValue >>= aLinks)
                mpDoc->GetSlideLinkManager().SetLinksFromPropertyValues(aLinks);
            break;
        }
        case WID_MODEL_ANIMATIONSOUNDLINK:
        {
            bool bHasLink = false;
            if (aValue >>= bHasLink)
                mpDoc->SetMaybeHasAnimationSoundLinks(bHasLink);
            break;
        }
        case WID_MODEL_THEME:
            getSdrModelFromUnoModel().setTheme(model::Theme::FromAny(aValue));
            break;
        default:
            throw beans::UnknownPropertyException( aPropertyName, static_cast<cppu::OWeakObject*>(this));
    }

    SetModified();
}

cpo::uno::Any SdXImpressDocument::getPropertyValue( const OUString& PropertyName )
{
    ::SolarMutexGuard aGuard;

    cpo::uno::Any aAny;
    if( nullptr == mpDoc )
        throw lang::DisposedException();

    const SfxItemPropertyMapEntry* pEntry = mpPropSet->getPropertyMapEntry(PropertyName);

    switch( pEntry ? pEntry->nWID : -1 )
    {
        case WID_MODEL_LANGUAGE:
        {
            LanguageType eLang = mpDoc->GetLanguage( EE_CHAR_LANGUAGE );
            aAny <<= LanguageTag::convertToLocale( eLang);
            break;
        }
        case WID_MODEL_TABSTOP:
            aAny <<= static_cast<sal_Int32>(mpDoc->GetDefaultTabulator());
            break;
        case WID_MODEL_VISAREA:
            {
                SfxObjectShell* pEmbeddedObj = mpDoc->GetDocSh();
                if( !pEmbeddedObj )
                    break;

                const ::tools::Rectangle& aRect = pEmbeddedObj->GetVisArea();
                awt::Rectangle aVisArea( aRect.Left(), aRect.Top(), aRect.getOpenWidth(), aRect.getOpenHeight() );
                aAny <<= aVisArea;
            }
            break;
        case WID_MODEL_MAPUNIT:
            {
                SfxObjectShell* pEmbeddedObj = mpDoc->GetDocSh();
                if( !pEmbeddedObj )
                    break;

                sal_Int16 nMeasureUnit = 0;
                SvxMapUnitToMeasureUnit( pEmbeddedObj->GetMapUnit(), nMeasureUnit );
                aAny <<= nMeasureUnit;
        }
        break;
        case WID_MODEL_FORBCHARS:
        {
            aAny <<= getForbiddenCharsTable();
        }
        break;
        case WID_MODEL_CONTFOCUS:
            aAny <<= mpDoc->GetAutoControlFocus();
            break;
        case WID_MODEL_DSGNMODE:
            aAny <<= mpDoc->GetOpenInDesignMode();
            break;
        case WID_MODEL_BASICLIBS:
            aAny <<= mpDocShell->GetBasicContainer();
            break;
        case WID_MODEL_DIALOGLIBS:
            aAny <<= mpDocShell->GetDialogContainer();
            break;
        case WID_MODEL_RUNTIMEUID:
            aAny <<= getRuntimeUID();
            break;
        case WID_MODEL_BUILDID:
            return cpo::uno::Any( maBuildId );
        case WID_MODEL_HASVALIDSIGNATURES:
            aAny <<= hasValidSignatures();
            break;
        case WID_MODEL_ALLOWLINKUPDATE:
        {
            comphelper::EmbeddedObjectContainer& rEmbeddedObjectContainer = mpDocShell->getEmbeddedObjectContainer();
            aAny <<= rEmbeddedObjectContainer.getUserAllowsLinkUpdate();
            break;
        }
        case WID_MODEL_FONTS:
            {
                cpo::uno::Sequence<cpo::uno::Any> aSeq;
                int nSeqIndex = 0;

                sal_uInt16 const aWhichIds[] { EE_CHAR_FONTINFO, EE_CHAR_FONTINFO_CJK,
                                               EE_CHAR_FONTINFO_CTL };

                const SfxItemPool& rPool = mpDoc->GetPool();

                for(sal_uInt16 nWhichId : aWhichIds)
                {
                    ItemSurrogates aSurrogates = rPool.GetItemSurrogates(nWhichId);
                    const sal_uInt32 nItems(aSurrogates.size());

                    aSeq.realloc( aSeq.getLength() + nItems*5 + 5 );
                    auto pSeq = aSeq.getArray();

                    for (const SfxPoolItem* pItem : aSurrogates)
                    {
                        const SvxFontItem *pFont = static_cast<const SvxFontItem *>(pItem);

                        pSeq[nSeqIndex++] <<= pFont->GetFamilyName();
                        pSeq[nSeqIndex++] <<= pFont->GetStyleName();
                        pSeq[nSeqIndex++] <<= sal_Int16(pFont->GetFamily());
                        pSeq[nSeqIndex++] <<= sal_Int16(pFont->GetPitch());
                        pSeq[nSeqIndex++] <<= sal_Int16(pFont->GetCharSet());
                    }

                    const SvxFontItem& rFont = static_cast<const SvxFontItem&>(rPool.GetUserOrPoolDefaultItem( nWhichId ));

                    pSeq[nSeqIndex++] <<= rFont.GetFamilyName();
                    pSeq[nSeqIndex++] <<= rFont.GetStyleName();
                    pSeq[nSeqIndex++] <<= sal_Int16(rFont.GetFamily());
                    pSeq[nSeqIndex++] <<= sal_Int16(rFont.GetPitch());
                    pSeq[nSeqIndex++] <<= sal_Int16(rFont.GetCharSet());

                }

                aAny <<= aSeq;
                break;
            }
        case WID_MODEL_INTEROPGRABBAG:
            getGrabBagItem(aAny);
            break;
        case WID_MODEL_SLIDESECTIONS:
            aAny <<= mpDoc->GetSectionManager().GetSectionsAsPropertyValues();
            break;
        case WID_MODEL_SLIDELINKS:
            aAny <<= mpDoc->GetSlideLinkManager().GetLinksAsPropertyValues();
            break;
        case WID_MODEL_ANIMATIONSOUNDLINK:
            aAny <<= mpDoc->MaybeHasAnimationSoundLinks();
            break;
        case WID_MODEL_THEME:
            if (auto const& pTheme = getSdrModelFromUnoModel().getTheme())
                pTheme->ToAny(aAny);
            break;
        default:
            throw beans::UnknownPropertyException( PropertyName, static_cast<cppu::OWeakObject*>(this));
    }

    return aAny;
}

void SdXImpressDocument::addPropertyChangeListener( const OUString& , const uno::Reference< beans::XPropertyChangeListener >&  ) {}
void SdXImpressDocument::removePropertyChangeListener( const OUString& , const uno::Reference< beans::XPropertyChangeListener >&  ) {}
void SdXImpressDocument::addVetoableChangeListener( const OUString& , const uno::Reference< beans::XVetoableChangeListener >&  ) {}
void SdXImpressDocument::removeVetoableChangeListener( const OUString& , const uno::Reference< beans::XVetoableChangeListener >&  ) {}

// XLinkTargetSupplier
uno::Reference< container::XNameAccess > SdXImpressDocument::getLinks()
{
    ::SolarMutexGuard aGuard;

    if( nullptr == mpDoc )
        throw lang::DisposedException();

    rtl::Reference< SdDocLinkTargets > xLinks( mxLinks );
    if( !xLinks.is() )
    {
        xLinks = new SdDocLinkTargets( *this );
        mxLinks = xLinks.get();
    }
    return xLinks;
}

// XStyleFamiliesSupplier
uno::Reference< style::XStyleFamilies > SdXImpressDocument::getStyleFamilies(  )
{
    ::SolarMutexGuard aGuard;

    if( nullptr == mpDoc )
        throw lang::DisposedException();

    return static_cast<SdStyleSheetPool*>(mpDoc->GetStyleSheetPool());
}

// XAnyCompareFactory
uno::Reference< css::ucb::XAnyCompare > SdXImpressDocument::createAnyCompareByName( const OUString& )
{
    return SvxCreateNumRuleCompare();
}

// XRenderable
sal_Int32 SdXImpressDocument::getRendererCount( const cpo::uno::Any& rSelection,
                                                         const cpo::uno::Sequence< beans::PropertyValue >&  )
{
    ::SolarMutexGuard aGuard;
    sal_Int32   nRet = 0;

    if( nullptr == mpDoc )
        throw lang::DisposedException();

    if (mpDocShell)
    {
        uno::Reference< frame::XModel > xModel;

        rSelection >>= xModel;

        if( xModel == mpDocShell->GetModel() )
            nRet = mpDoc->GetSdPageCount( PageKind::Standard );
        else
        {
            uno::Reference< drawing::XShapes > xShapes;

            rSelection >>= xShapes;

            if( xShapes.is() && xShapes->getCount() )
                nRet = 1;
        }
    }
    return nRet;
}

cpo::uno::Sequence< beans::PropertyValue > SdXImpressDocument::getRenderer( sal_Int32 , const cpo::uno::Any& ,
                                                                                const cpo::uno::Sequence< beans::PropertyValue >& rxOptions )
{
    ::SolarMutexGuard aGuard;

    if( nullptr == mpDoc )
        throw lang::DisposedException();

    bool bExportNotesPages = false;
    for( const auto& rOption : rxOptions )
    {
        if ( rOption.Name == "ExportNotesPages" )
            rOption.Value >>= bExportNotesPages;
    }
    cpo::uno::Sequence< beans::PropertyValue > aRenderer;
    if (mpDocShell)
    {
        awt::Size aPageSize;
        if ( bExportNotesPages )
        {
            Size aNotesPageSize = mpDoc->GetSdPage( 0, PageKind::Notes )->GetSize();
            aPageSize = awt::Size( aNotesPageSize.Width(), aNotesPageSize.Height() );
        }
        else
        {
            const ::tools::Rectangle aVisArea( mpDocShell->GetVisArea( embed::Aspects::MSOLE_DOCPRINT ) );
            aPageSize = awt::Size( aVisArea.GetWidth(), aVisArea.GetHeight() );
        }
        aRenderer = { comphelper::makePropertyValue(u"PageSize"_ustr, aPageSize) };
    }
    return aRenderer;
}

namespace {

class ImplRenderPaintProc : public sdr::contact::ViewObjectContactRedirector
{
    const SdrLayerAdmin&    rLayerAdmin;
    SdrPageView*            pSdrPageView;

public:
    bool IsVisible  ( const SdrObject* pObj ) const;
    bool IsPrintable( const SdrObject* pObj ) const;

    ImplRenderPaintProc(const SdrLayerAdmin& rLA, SdrPageView* pView);

    // all default implementations just call the same methods at the original. To do something
    // different, override the method and at least do what the method does.
    virtual void createRedirectedPrimitive2DSequence(
        const sdr::contact::ViewObjectContact& rOriginal,
        const sdr::contact::DisplayInfo& rDisplayInfo,
        drawinglayer::primitive2d::Primitive2DDecompositionVisitor& rVisitor) override;
};

}

ImplRenderPaintProc::ImplRenderPaintProc(const SdrLayerAdmin& rLA, SdrPageView *const pView)
    : rLayerAdmin(rLA)
    , pSdrPageView(pView)
{
}

static sal_Int32 ImplPDFGetBookmarkPage( const OUString& rBookmark, SdDrawDocument const & rDoc )
{
    sal_Int32 nPage = -1;

    OUString aBookmark( rBookmark );

    if( rBookmark.startsWith("#") )
        aBookmark = rBookmark.copy( 1 );

    // is the bookmark a page ?
    bool        bIsMasterPage;
    sal_uInt16  nPgNum = rDoc.GetPageByName( aBookmark, bIsMasterPage );

    if ( nPgNum == SDRPAGE_NOTFOUND )
    {
        // is the bookmark an object ?
        SdrObject* pObj = rDoc.GetObj( aBookmark );
        if (pObj)
            nPgNum = pObj->getSdrPageFromSdrObject()->GetPageNum();
    }
    if ( nPgNum != SDRPAGE_NOTFOUND )
        nPage = ( nPgNum - 1 ) / 2;
    return nPage;
}

static void ImplPDFExportComments( const uno::Reference< drawing::XDrawPage >& xPage, vcl::PDFExtOutDevData& rPDFExtOutDevData )
{
    try
    {
        uno::Reference< office::XAnnotationAccess > xAnnotationAccess( xPage, uno::UNO_QUERY_THROW );
        uno::Reference< office::XAnnotationEnumeration > xAnnotationEnumeration( xAnnotationAccess->createAnnotationEnumeration() );

        while( xAnnotationEnumeration->hasMoreElements() )
        {
            uno::Reference<office::XAnnotation> xAnnotation(xAnnotationEnumeration->nextElement());

            geometry::RealPoint2D aRealPoint2D(xAnnotation->getPosition());
            geometry::RealSize2D aRealSize2D(xAnnotation->getSize());

            Point aPoint(aRealPoint2D.X * 100.0, aRealPoint2D.Y * 100.0);
            Size aSize(aRealSize2D.Width * 100.0, aRealSize2D.Height * 100.0);

            Point aPopupPoint(aPoint.X(), aPoint.Y());
            Size aPopupSize(aSize.Width() * 10.0, aSize.Height() * 10.0);

            uno::Reference<text::XText> xText(xAnnotation->getTextRange());

            vcl::pdf::PDFNote aNote;
            aNote.maTitle = xAnnotation->getAuthor();
            aNote.maContents = xText->getString();
            aNote.maModificationDate = xAnnotation->getDateTime();
            auto* pAnnotation = dynamic_cast<sd::Annotation*>(xAnnotation.get());

            if (pAnnotation && pAnnotation->IsThreaded())
            {
                aNote.mnAnnotationId = pAnnotation->GetId();
                aNote.mnParentId = pAnnotation->GetParentId();
                aNote.mbResolved = pAnnotation->IsResolved();
            }

            if (pAnnotation && pAnnotation->getCreationInfo().meType != sdr::annotation::AnnotationType::None)
            {
                sdr::annotation::CreationInfo const& rCreation = pAnnotation->getCreationInfo();
                aNote.maPolygons = rCreation.maPolygons;
                aNote.maAnnotationColor = rCreation.maColor;
                aNote.maInteriorColor = rCreation.maFillColor;
                aNote.mfWidth = rCreation.mnWidth;
                switch (rCreation.meType)
                {
                    case sdr::annotation::AnnotationType::Square:
                        aNote.meType = vcl::pdf::PDFAnnotationSubType::Square; break;
                    case sdr::annotation::AnnotationType::Circle:
                        aNote.meType = vcl::pdf::PDFAnnotationSubType::Circle; break;
                    case sdr::annotation::AnnotationType::Polygon:
                        aNote.meType = vcl::pdf::PDFAnnotationSubType::Polygon; break;
                    case sdr::annotation::AnnotationType::Ink:
                        aNote.meType = vcl::pdf::PDFAnnotationSubType::Ink; break;
                    case sdr::annotation::AnnotationType::Highlight:
                        aNote.meType = vcl::pdf::PDFAnnotationSubType::Highlight; break;
                    case sdr::annotation::AnnotationType::Line:
                        aNote.meType = vcl::pdf::PDFAnnotationSubType::Line; break;
                    case sdr::annotation::AnnotationType::FreeText:
                        aNote.meType = vcl::pdf::PDFAnnotationSubType::FreeText; break;
                    default:
                        aNote.meType = vcl::pdf::PDFAnnotationSubType::Text;
                        break;
                }
            }

            rPDFExtOutDevData.CreateNote(::tools::Rectangle(aPoint, aSize), aNote,
                                         ::tools::Rectangle(aPopupPoint, aPopupSize));
        }
    }
    catch (const cpo::uno::Exception&)
    {
    }
}

static void ImplPDFExportShapeInteraction( const uno::Reference< drawing::XShape >& xShape, SdDrawDocument& rDoc, vcl::PDFExtOutDevData& rPDFExtOutDevData )
{
    // the click action of the shape itself, a group has one too
    {
        if( xShape.is() )
        {
            Size        aPageSize( rDoc.GetSdPage( 0, PageKind::Standard )->GetSize() );
            Point aPoint( 0, 0 );
            ::tools::Rectangle   aPageRect( aPoint, aPageSize );

            awt::Point  aShapePos( xShape->getPosition() );
            awt::Size   aShapeSize( xShape->getSize() );
            ::tools::Rectangle   aLinkRect( Point( aShapePos.X, aShapePos.Y ), Size( aShapeSize.Width, aShapeSize.Height ) );

            OUString title;
            xShape->getPropertyValue(u"Title"_ustr) >>= title;
            OUString description;
            xShape->getPropertyValue(u"Description"_ustr) >>= description;
            OUString const altText(title.isEmpty()
                ? description
                : description.isEmpty()
                    ? title
                    : OUString::Concat(title) + OUString::Concat("\n") + OUString::Concat(description));

            // Handle linked videos.
            if (xShape->getShapeType() == "com.sun.star.drawing.MediaShape" || xShape->getShapeType() == "com.sun.star.presentation.MediaShape")
            {
                OUString aMediaURL;
                xShape->getPropertyValue(u"MediaURL"_ustr) >>= aMediaURL;
                if (!aMediaURL.isEmpty())
                {
                    SdrObject const*const pSdrObj(SdrObject::getSdrObjectFromXShape(xShape));
                    OUString const mimeType(xShape->getPropertyValue(u"MediaMimeType"_ustr).get<OUString>());
                    sal_Int32 nScreenId = rPDFExtOutDevData.CreateScreen(aLinkRect, altText, mimeType, rPDFExtOutDevData.GetCurrentPageNumber(), pSdrObj);
                    if (aMediaURL.startsWith("vnd.sun.star.Package:"))
                    {
                        OUString aTempFileURL;
                        xShape->getPropertyValue(u"PrivateTempFileURL"_ustr) >>= aTempFileURL;
                        rPDFExtOutDevData.SetScreenStream(nScreenId, aTempFileURL);
                    }
                    else
                        rPDFExtOutDevData.SetScreenURL(nScreenId, aMediaURL);
                }
            }

            presentation::ClickAction eCa;
            cpo::uno::Any aAny( xShape->getPropertyValue( u"OnClick"_ustr ) );
            if ( aAny >>= eCa )
            {
                // the link describes itself with the shape's alternative text, else with the action
                OUString const linkText(altText.isEmpty()
                    ? SdResId(SdTPAction::GetClickActionSdResId(eCa))
                    : altText);
                // the link is tagged with the shape
                SdrObject const*const pLinkObj(SdrObject::getSdrObjectFromXShape(xShape));
                switch ( eCa )
                {
                    case presentation::ClickAction_LASTPAGE :
                    {
                        sal_Int32 nCount = rDoc.GetSdPageCount( PageKind::Standard );
                        sal_Int32 nDestId = rPDFExtOutDevData.CreateDest( aPageRect, nCount - 1, vcl::pdf::PDFWriter::DestAreaType::FitRectangle );
                        sal_Int32 nLinkId = rPDFExtOutDevData.CreateLink(aLinkRect, linkText, -1, pLinkObj);
                        rPDFExtOutDevData.SetLinkDest( nLinkId, nDestId );
                    }
                    break;
                    case presentation::ClickAction_FIRSTPAGE :
                    {
                        sal_Int32 nDestId = rPDFExtOutDevData.CreateDest( aPageRect, 0, vcl::pdf::PDFWriter::DestAreaType::FitRectangle );
                        sal_Int32 nLinkId = rPDFExtOutDevData.CreateLink(aLinkRect, linkText, -1, pLinkObj);
                        rPDFExtOutDevData.SetLinkDest( nLinkId, nDestId );
                    }
                    break;
                    case presentation::ClickAction_PREVPAGE :
                    {
                        sal_Int32 nDestPage = rPDFExtOutDevData.GetCurrentPageNumber();
                        if ( nDestPage )
                            nDestPage--;
                        sal_Int32 nDestId = rPDFExtOutDevData.CreateDest( aPageRect, nDestPage, vcl::pdf::PDFWriter::DestAreaType::FitRectangle );
                        sal_Int32 nLinkId = rPDFExtOutDevData.CreateLink(aLinkRect, linkText, -1, pLinkObj);
                        rPDFExtOutDevData.SetLinkDest( nLinkId, nDestId );
                    }
                    break;
                    case presentation::ClickAction_NEXTPAGE :
                    {
                        sal_Int32 nDestPage = rPDFExtOutDevData.GetCurrentPageNumber() + 1;
                        sal_Int32 nLastPage = rDoc.GetSdPageCount( PageKind::Standard ) - 1;
                        if ( nDestPage > nLastPage )
                            nDestPage = nLastPage;
                        sal_Int32 nDestId = rPDFExtOutDevData.CreateDest( aPageRect, nDestPage, vcl::pdf::PDFWriter::DestAreaType::FitRectangle );
                        sal_Int32 nLinkId = rPDFExtOutDevData.CreateLink(aLinkRect, linkText, -1, pLinkObj);
                        rPDFExtOutDevData.SetLinkDest( nLinkId, nDestId );
                    }
                    break;

                    case presentation::ClickAction_PROGRAM :
                    case presentation::ClickAction_BOOKMARK :
                    case presentation::ClickAction_DOCUMENT :
                    {
                        OUString aBookmark;
                        xShape->getPropertyValue( u"Bookmark"_ustr ) >>= aBookmark;
                        if( !aBookmark.isEmpty() )
                        {
                            switch( eCa )
                            {
                                case presentation::ClickAction_DOCUMENT :
                                case presentation::ClickAction_PROGRAM :
                                {
                                    sal_Int32 nLinkId = rPDFExtOutDevData.CreateLink(aLinkRect, linkText, -1, pLinkObj);
                                    rPDFExtOutDevData.SetLinkURL( nLinkId, aBookmark );
                                }
                                break;
                                case presentation::ClickAction_BOOKMARK :
                                {
                                    sal_Int32 nPage = ImplPDFGetBookmarkPage( aBookmark, rDoc );
                                    if ( nPage != -1 )
                                    {
                                        sal_Int32 nDestId = rPDFExtOutDevData.CreateDest( aPageRect, nPage, vcl::pdf::PDFWriter::DestAreaType::FitRectangle );
                                        sal_Int32 nLinkId = rPDFExtOutDevData.CreateLink(aLinkRect, linkText, -1, pLinkObj);
                                        rPDFExtOutDevData.SetLinkDest( nLinkId, nDestId );
                                    }
                                }
                                break;
                                default:
                                    break;
                            }
                        }
                    }
                    break;

                    case presentation::ClickAction_STOPPRESENTATION :
                    case presentation::ClickAction_SOUND :
                    case presentation::ClickAction_INVISIBLE :
                    case presentation::ClickAction_VERB :
                    case presentation::ClickAction_VANISH :
                    case presentation::ClickAction_MACRO :
                    default :
                    break;
                }
            }
        }
    }
    // the links of the members come after the one of the group, so that they are on top of it
    // and a click on a member follows its own link, as in the slide show
    if ( xShape->getShapeType() == "com.sun.star.drawing.GroupShape" )
    {
        uno::Reference< container::XIndexAccess > xIndexAccess( xShape, uno::UNO_QUERY );
        if ( xIndexAccess.is() )
        {
            sal_Int32 i, nCount = xIndexAccess->getCount();
            for ( i = 0; i < nCount; i++ )
            {
                uno::Reference< drawing::XShape > xSubShape( xIndexAccess->getByIndex( i ), uno::UNO_QUERY );
                if ( xSubShape.is() )
                    ImplPDFExportShapeInteraction( xSubShape, rDoc, rPDFExtOutDevData );
            }
        }
    }
}

void ImplRenderPaintProc::createRedirectedPrimitive2DSequence(
    const sdr::contact::ViewObjectContact& rOriginal,
    const sdr::contact::DisplayInfo& rDisplayInfo,
    drawinglayer::primitive2d::Primitive2DDecompositionVisitor& rVisitor)
{
    SdrObject* pObject = rOriginal.GetViewContact().TryToGetSdrObject();
    if(!pObject)
    {
        // not an object, maybe a page
        sdr::contact::ViewObjectContactRedirector::createRedirectedPrimitive2DSequence(rOriginal, rDisplayInfo, rVisitor);
        return;
    }
    SdrPage* pSdrPage(pObject->getSdrPageFromSdrObject());
    if(!pSdrPage)
        return;
    if(!pSdrPage->checkVisibility(rOriginal, rDisplayInfo, false))
        return;
    if(!IsVisible(pObject) || !IsPrintable(pObject))
        return;

    sdr::contact::ViewObjectContactRedirector::createRedirectedPrimitive2DSequence(rOriginal, rDisplayInfo, rVisitor);
}

bool ImplRenderPaintProc::IsVisible( const SdrObject* pObj ) const
{
    bool bVisible = true;
    SdrLayerID nLayerId = pObj->GetLayer();
    if( pSdrPageView )
    {
        const SdrLayer* pSdrLayer = rLayerAdmin.GetLayerPerID( nLayerId );
        if ( pSdrLayer )
        {
            const OUString& aLayerName = pSdrLayer->GetName();
            bVisible = pSdrPageView->IsLayerVisible( aLayerName );
        }
    }
    return bVisible;
}
bool ImplRenderPaintProc::IsPrintable( const SdrObject* pObj ) const
{
    bool bPrintable = true;
    SdrLayerID nLayerId = pObj->GetLayer();
    if( pSdrPageView )
    {
        const SdrLayer* pSdrLayer = rLayerAdmin.GetLayerPerID( nLayerId );
        if ( pSdrLayer )
        {
            const OUString& aLayerName = pSdrLayer->GetName();
            bPrintable = pSdrPageView->IsLayerPrintable( aLayerName );
        }
    }
    return bPrintable;

}

namespace
{
    sal_Int16 CalcOutputPageNum(vcl::PDFExtOutDevData const * pPDFExtOutDevData, SdDrawDocument const *pDoc, sal_Int16 nPageNumber)
    {
        //export all pages, simple one to one case
        if (pPDFExtOutDevData && pPDFExtOutDevData->GetIsExportHiddenSlides())
            return nPageNumber-1;
        //check all preceding pages, and only count non-hidden ones
        sal_Int16 nRet = 0;
        for (sal_Int16 i = 0; i < nPageNumber-1; ++i)
        {
           if (!pDoc->GetSdPage(i, PageKind::Standard)->IsExcluded())
                ++nRet;
        }
        return nRet;
    }
}

void SdXImpressDocument::render( sal_Int32 nRenderer, const cpo::uno::Any& rSelection,
                                          const cpo::uno::Sequence< beans::PropertyValue >& rxOptions )
{
    ::SolarMutexGuard aGuard;

    if( nullptr == mpDoc )
        throw lang::DisposedException();

    if (!mpDocShell)
        return;

    uno::Reference< awt::XDevice >  xRenderDevice;
    const sal_Int32                 nPageNumber = nRenderer + 1;
    PageKind                        ePageKind = PageKind::Standard;
    bool                        bExportNotesPages = false;

    for( const auto& rOption : rxOptions )
    {
        if ( rOption.Name == "RenderDevice" )
            rOption.Value >>= xRenderDevice;
        else if ( rOption.Name == "ExportNotesPages" )
        {
            rOption.Value >>= bExportNotesPages;
            if ( bExportNotesPages )
                ePageKind = PageKind::Notes;
        }
    }

    if( !(xRenderDevice.is() && nPageNumber && ( nPageNumber <= mpDoc->GetSdPageCount( ePageKind ) )) )
        return;

    VCLXDevice* pDevice = dynamic_cast<VCLXDevice*>( xRenderDevice.get() );
    VclPtr< OutputDevice> pOut = pDevice ? pDevice->GetOutputDevice() : VclPtr< OutputDevice >();

    if( !pOut )
        return;

    vcl::PDFExtOutDevData* pPDFExtOutDevData = dynamic_cast<vcl::PDFExtOutDevData* >( pOut->GetExtOutDevData() );

    if ( mpDoc->GetSdPage(static_cast<sal_Int16>(nPageNumber)-1, PageKind::Standard)->IsExcluded() &&
        !(pPDFExtOutDevData && pPDFExtOutDevData->GetIsExportHiddenSlides()) )
        return;

    if (pPDFExtOutDevData)
    {
        css::lang::Locale const docLocale(
            LanguageTag(mpDoc->GetLanguage(EE_CHAR_LANGUAGE)).getLocale());
        pPDFExtOutDevData->SetDocumentLocale(docLocale);
    }

    ::sd::ClientView aView( mpDocShell, pOut );
    ::tools::Rectangle aVisArea( Point(), mpDoc->GetSdPage( static_cast<sal_uInt16>(nPageNumber) - 1, ePageKind )->GetSize() );
    vcl::Region                       aRegion( aVisArea );

    ::sd::ViewShell* pOldViewSh = mpDocShell->GetViewShell();
    ::sd::View* pOldSdView = pOldViewSh ? pOldViewSh->GetView() : nullptr;

    if  ( pOldSdView )
        pOldSdView->SdrEndTextEdit();

    aView.SetHlplVisible( false );
    aView.SetGridVisible( false );
    aView.SetBordVisible( false );
    aView.SetPageVisible( false );
    aView.SetGlueVisible( false );

    pOut->SetMapMode(MapMode(MapUnit::Map100thMM));
    pOut->IntersectClipRegion( aVisArea );

    uno::Reference< frame::XModel > xModel;
    rSelection >>= xModel;

    if( xModel == mpDocShell->GetModel() )
    {
        aView.ShowSdrPage( mpDoc->GetSdPage( static_cast<sal_uInt16>(nPageNumber) - 1, ePageKind ));
        SdrPageView* pPV = aView.GetSdrPageView();

        if( pOldSdView )
        {
            SdrPageView* pOldPV = pOldSdView->GetSdrPageView();
            if( pPV && pOldPV )
            {
                pPV->SetVisibleLayers( pOldPV->GetVisibleLayers() );
                pPV->SetPrintableLayers( pOldPV->GetPrintableLayers() );
            }
        }

        ImplRenderPaintProc aImplRenderPaintProc( mpDoc->GetLayerAdmin(),
            pPV);

        // background color for outliner :o
        SdPage* pPage = pPV ? static_cast<SdPage*>(pPV->GetPage()) : nullptr;
        if( pPage )
        {
            SdrOutliner& rOutl = mpDoc->GetDrawOutliner();
            bool bScreenDisplay(true);

            // #i75566# printing; suppress AutoColor BackgroundColor generation
            // for visibility reasons by giving GetPageBackgroundColor()
            // the needed hint
            // #i75566# PDF export; suppress AutoColor BackgroundColor generation (see printing)
            if (pOut && ((OUTDEV_PRINTER == pOut->GetOutDevType())
                    || (OUTDEV_PDF == pOut->GetOutDevType())))
                bScreenDisplay = false;

            // #i75566# Name change GetBackgroundColor -> GetPageBackgroundColor and
            // hint value if screen display. Only then the AutoColor mechanisms shall be applied
            rOutl.SetBackgroundColor( pPage->GetPageBackgroundColor( pPV, bScreenDisplay ) );
        }

        // produce link annots for media shapes before painting them
        if ( pPDFExtOutDevData && pPage )
        {
            try
            {
                cpo::uno::Any aAny;
                rtl::Reference< SvxDrawPage > xPage( pPage->getUnoPage() );
                if ( xPage.is() )
                {
                    if ( pPDFExtOutDevData->GetIsExportNotes() )
                        ImplPDFExportComments( xPage, *pPDFExtOutDevData );
                    uno::Reference< beans::XPropertySet > xPagePropSet( cppu::getXWeak(xPage.get()), uno::UNO_QUERY );
                    if( xPagePropSet.is() )
                    {
                        // exporting object interactions to pdf

                        // if necessary, the master page interactions will be exported first
                        bool bIsBackgroundObjectsVisible = false;   // #i39428# IsBackgroundObjectsVisible not available for Draw
                        if ( mbImpressDoc && xPagePropSet->getPropertySetInfo()->hasPropertyByName( u"IsBackgroundObjectsVisible"_ustr ) )
                            xPagePropSet->getPropertyValue( u"IsBackgroundObjectsVisible"_ustr ) >>= bIsBackgroundObjectsVisible;
                        if ( bIsBackgroundObjectsVisible && !pPDFExtOutDevData->GetIsExportNotesPages() )
                        {
                            uno::Reference< drawing::XMasterPageTarget > xMasterPageTarget( cppu::getXWeak(xPage.get()), uno::UNO_QUERY );
                            if ( xMasterPageTarget.is() )
                            {
                                uno::Reference< drawing::XDrawPage > xMasterPage = xMasterPageTarget->getMasterPage();
                                if ( xMasterPage.is() )
                                {
                                    sal_Int32 i, nCount = xMasterPage->getCount();
                                    for ( i = 0; i < nCount; i++ )
                                    {
                                        uno::Reference< drawing::XShape > xShape = xMasterPage->getShapeByIndex( i );
                                        if ( xShape )
                                            ImplPDFExportShapeInteraction( xShape, *mpDoc, *pPDFExtOutDevData );
                                    }
                                }
                            }
                        }

                        // exporting slide page object interactions
                        sal_Int32 i, nCount = xPage->getCount();
                        for ( i = 0; i < nCount; i++ )
                        {
                            uno::Reference< drawing::XShape > xShape = xPage->getShapeByIndex( i );
                            if ( xShape )
                                ImplPDFExportShapeInteraction( xShape, *mpDoc, *pPDFExtOutDevData );
                        }

                        // exporting transition effects to pdf
                        if ( mbImpressDoc && !pPDFExtOutDevData->GetIsExportNotesPages() && pPDFExtOutDevData->GetIsExportTransitionEffects() )
                        {
                            static constexpr OUString sEffect( u"Effect"_ustr );
                            static constexpr OUString sSpeed ( u"Speed"_ustr );
                            sal_Int32 nTime = 800;
                            presentation::AnimationSpeed aAs;
                            if ( xPagePropSet->getPropertySetInfo( )->hasPropertyByName( sSpeed ) )
                            {
                                aAny = xPagePropSet->getPropertyValue( sSpeed );
                                if ( aAny >>= aAs )
                                {
                                    switch( aAs )
                                    {
                                        case presentation::AnimationSpeed_SLOW : nTime = 1500; break;
                                        case presentation::AnimationSpeed_FAST : nTime = 300; break;
                                        default:
                                        case presentation::AnimationSpeed_MEDIUM : nTime = 800;
                                    }
                                }
                            }
                            presentation::FadeEffect eFe;
                            vcl::pdf::PDFWriter::PageTransition eType = vcl::pdf::PDFWriter::PageTransition::Regular;
                            if ( xPagePropSet->getPropertySetInfo( )->hasPropertyByName( sEffect ) )
                            {
                                aAny = xPagePropSet->getPropertyValue( sEffect );
                                if ( aAny >>= eFe )
                                {
                                    switch( eFe )
                                    {
                                        case presentation::FadeEffect_HORIZONTAL_LINES :
                                        case presentation::FadeEffect_HORIZONTAL_CHECKERBOARD :
                                        case presentation::FadeEffect_HORIZONTAL_STRIPES : eType = vcl::pdf::PDFWriter::PageTransition::BlindsHorizontal; break;

                                        case presentation::FadeEffect_VERTICAL_LINES :
                                        case presentation::FadeEffect_VERTICAL_CHECKERBOARD :
                                        case presentation::FadeEffect_VERTICAL_STRIPES : eType = vcl::pdf::PDFWriter::PageTransition::BlindsVertical; break;

                                        case presentation::FadeEffect_UNCOVER_TO_RIGHT :
                                        case presentation::FadeEffect_UNCOVER_TO_UPPERRIGHT :
                                        case presentation::FadeEffect_ROLL_FROM_LEFT :
                                        case presentation::FadeEffect_FADE_FROM_UPPERLEFT :
                                        case presentation::FadeEffect_MOVE_FROM_UPPERLEFT :
                                        case presentation::FadeEffect_FADE_FROM_LEFT :
                                        case presentation::FadeEffect_MOVE_FROM_LEFT : eType = vcl::pdf::PDFWriter::PageTransition::WipeLeftToRight; break;

                                        case presentation::FadeEffect_UNCOVER_TO_BOTTOM :
                                        case presentation::FadeEffect_UNCOVER_TO_LOWERRIGHT :
                                        case presentation::FadeEffect_ROLL_FROM_TOP :
                                        case presentation::FadeEffect_FADE_FROM_UPPERRIGHT :
                                        case presentation::FadeEffect_MOVE_FROM_UPPERRIGHT :
                                        case presentation::FadeEffect_FADE_FROM_TOP :
                                        case presentation::FadeEffect_MOVE_FROM_TOP : eType = vcl::pdf::PDFWriter::PageTransition::WipeTopToBottom; break;

                                        case presentation::FadeEffect_UNCOVER_TO_LEFT :
                                        case presentation::FadeEffect_UNCOVER_TO_LOWERLEFT :
                                        case presentation::FadeEffect_ROLL_FROM_RIGHT :

                                        case presentation::FadeEffect_FADE_FROM_LOWERRIGHT :
                                        case presentation::FadeEffect_MOVE_FROM_LOWERRIGHT :
                                        case presentation::FadeEffect_FADE_FROM_RIGHT :
                                        case presentation::FadeEffect_MOVE_FROM_RIGHT : eType = vcl::pdf::PDFWriter::PageTransition::WipeRightToLeft; break;

                                        case presentation::FadeEffect_UNCOVER_TO_TOP :
                                        case presentation::FadeEffect_UNCOVER_TO_UPPERLEFT :
                                        case presentation::FadeEffect_ROLL_FROM_BOTTOM :
                                        case presentation::FadeEffect_FADE_FROM_LOWERLEFT :
                                        case presentation::FadeEffect_MOVE_FROM_LOWERLEFT :
                                        case presentation::FadeEffect_FADE_FROM_BOTTOM :
                                        case presentation::FadeEffect_MOVE_FROM_BOTTOM : eType = vcl::pdf::PDFWriter::PageTransition::WipeBottomToTop; break;

                                        case presentation::FadeEffect_OPEN_VERTICAL : eType = vcl::pdf::PDFWriter::PageTransition::SplitHorizontalInward; break;
                                        case presentation::FadeEffect_CLOSE_HORIZONTAL : eType = vcl::pdf::PDFWriter::PageTransition::SplitHorizontalOutward; break;

                                        case presentation::FadeEffect_OPEN_HORIZONTAL : eType = vcl::pdf::PDFWriter::PageTransition::SplitVerticalInward; break;
                                        case presentation::FadeEffect_CLOSE_VERTICAL : eType = vcl::pdf::PDFWriter::PageTransition::SplitVerticalOutward; break;

                                        case presentation::FadeEffect_FADE_TO_CENTER : eType = vcl::pdf::PDFWriter::PageTransition::BoxInward; break;
                                        case presentation::FadeEffect_FADE_FROM_CENTER : eType = vcl::pdf::PDFWriter::PageTransition::BoxOutward; break;

                                        case presentation::FadeEffect_NONE : eType = vcl::pdf::PDFWriter::PageTransition::Regular; break;

                                        case presentation::FadeEffect_RANDOM :
                                        case presentation::FadeEffect_DISSOLVE :
                                        default: eType = vcl::pdf::PDFWriter::PageTransition::Dissolve; break;
                                    }
                                }
                            }

                            if ( xPagePropSet->getPropertySetInfo( )->hasPropertyByName( sEffect ) ||
                                xPagePropSet->getPropertySetInfo( )->hasPropertyByName( sSpeed ) )
                            {
                                pPDFExtOutDevData->SetPageTransition( eType, nTime );
                            }
                        }
                    }
                }
            }
            catch (const cpo::uno::Exception&)
            {
            }
        }

        aView.SdrPaintView::CompleteRedraw(pOut, aRegion, &aImplRenderPaintProc);

        if (pPDFExtOutDevData && pPage)
        {
            try
            {
                Size        aPageSize( mpDoc->GetSdPage( 0, PageKind::Standard )->GetSize() );
                Point aPoint( 0, 0 );
                ::tools::Rectangle   aPageRect( aPoint, aPageSize );

                // resolving links found in this page by the method ImpEditEngine::Paint
                std::vector< vcl::PDFExtOutDevBookmarkEntry >& rBookmarks = pPDFExtOutDevData->GetBookmarks();
                for ( const auto& rBookmark : rBookmarks )
                {
                    sal_Int32 nPage = ImplPDFGetBookmarkPage( rBookmark.aBookmark, *mpDoc );
                    if ( nPage != -1 )
                    {
                        if ( rBookmark.nLinkId != -1 )
                            pPDFExtOutDevData->SetLinkDest( rBookmark.nLinkId, pPDFExtOutDevData->CreateDest( aPageRect, nPage, vcl::pdf::PDFWriter::DestAreaType::FitRectangle ) );
                        else
                            pPDFExtOutDevData->DescribeRegisteredDest( rBookmark.nDestId, aPageRect, nPage, vcl::pdf::PDFWriter::DestAreaType::FitRectangle );
                    }
                    else
                        pPDFExtOutDevData->SetLinkURL( rBookmark.nLinkId, rBookmark.aBookmark );
                }
                rBookmarks.clear();
                //---> #i56629, #i40318
                //get the page name, will be used as outline element in PDF bookmark pane
                OUString aPageName = mpDoc->GetSdPage( static_cast<sal_uInt16>(nPageNumber) - 1 , PageKind::Standard )->GetName();
                if( !aPageName.isEmpty() )
                {
                    // Destination PageNum
                    const sal_Int32 nDestPageNum = CalcOutputPageNum(pPDFExtOutDevData, mpDoc, nPageNumber);

                    // insert the bookmark to this page into the NamedDestinations
                    if( pPDFExtOutDevData->GetIsExportNamedDestinations() )
                        pPDFExtOutDevData->CreateNamedDest(aPageName, aPageRect, nDestPageNum);

                    // add the name to the outline, (almost) same code as in sc/source/ui/unoobj/docuno.cxx
                    // issue #i40318.

                    if( pPDFExtOutDevData->GetIsExportBookmarks() )
                    {
                        // Destination Export
                        const sal_Int32 nDestId =
                            pPDFExtOutDevData->CreateDest(aPageRect , nDestPageNum);

                        // Create a new outline item:
                        pPDFExtOutDevData->CreateOutlineItem( -1 , aPageName, nDestId );
                    }
                }
                //<--- #i56629, #i40318
            }
            catch (const cpo::uno::Exception&)
            {
            }

        }
    }
    else
    {
        uno::Reference< drawing::XShapes > xShapes;
        rSelection >>= xShapes;

        if( xShapes.is() && xShapes->getCount() )
        {
            SdrPageView* pPV = nullptr;

            ImplRenderPaintProc  aImplRenderPaintProc( mpDoc->GetLayerAdmin(),
                            pOldSdView ? pOldSdView->GetSdrPageView() : nullptr);

            for( sal_uInt32 i = 0, nCount = xShapes->getCount(); i < nCount; i++ )
            {
                uno::Reference< drawing::XShape > xShape = xShapes->getShapeByIndex( i );

                if( xShape.is() )
                {
                    SdrObject* pObj = SdrObject::getSdrObjectFromXShape( xShape );
                    if( pObj && pObj->getSdrPageFromSdrObject()
                        && aImplRenderPaintProc.IsVisible( pObj )
                            && aImplRenderPaintProc.IsPrintable( pObj ) )
                    {
                        if( !pPV )
                            pPV = aView.ShowSdrPage( pObj->getSdrPageFromSdrObject() );

                        if( pPV )
                            aView.MarkObj( pObj, pPV );
                    }
                }
            }
            aView.DrawMarkedObj(*pOut);
        }
    }
}

DrawViewShell* SdXImpressDocument::GetViewShell()
{
    if (!mpDocShell)
    {
        return nullptr;
    }

    DrawViewShell* pViewSh = dynamic_cast<DrawViewShell*>(mpDocShell->GetViewShell());
    if (!pViewSh)
    {
        SAL_WARN("sd", "DrawViewShell not available!");
        return nullptr;
    }
    return pViewSh;
}

namespace
{
/// Draws the embedded documents active in place on the page that draw their own content, as they
/// are being edited, in every view of the document on that page. The tiles show the window of an
/// object active in place as empty otherwise. rTile is the area of the tile, in 1/100 mm.
void paintInPlaceContents(VirtualDevice& rDevice, const sd::DrawViewShell& rViewShell,
                          const tools::Rectangle& rTile)
{
    const SfxViewShell* pThisView = rViewShell.GetViewShell();
    if (!pThisView)
        return;

    drawinglayer::geometry::ViewInformation2D aViewInformation;
    aViewInformation.setViewTransformation(rDevice.GetViewTransformation());
    std::unique_ptr<drawinglayer::processor2d::BaseProcessor2D> pProcessor;
    for (SfxViewShell* pView = SfxViewShell::GetFirst(); pView;
         pView = SfxViewShell::GetNext(*pView))
    {
        if (pView->GetDocId() != pThisView->GetDocId() || pView->getPart() != pThisView->getPart())
            continue;
        const sd::Client* pClient = dynamic_cast<const sd::Client*>(pView->GetIPClient());
        const SdrOle2Obj* pObject = pClient ? pClient->GetSdrOle2Obj() : nullptr;
        // the content is built only for a tile that shows the object
        if (!pObject || !pObject->GetCurrentBoundRect().Overlaps(rTile))
            continue;
        std::optional<drawinglayer::primitive2d::Primitive2DContainer> oContent
            = svx::vector::inPlaceContentOf(*pObject);
        if (!oContent)
            continue;
        if (!pProcessor)
            pProcessor = drawinglayer::processor2d::createProcessor2DFromOutputDevice(
                rDevice, aViewInformation);
        pProcessor->process(*oContent);
    }
}
}

void SdXImpressDocument::paintTile( VirtualDevice& rDevice,
                            int nOutputWidth, int nOutputHeight,
                            int nTilePosX, int nTilePosY,
                            ::tools::Long nTileWidth, ::tools::Long nTileHeight )
{
    DrawViewShell* pViewSh = GetViewShell();
    if (!pViewSh)
        return;

    // we need to skip tile invalidation for controls on rendering
    comphelper::COKit::TiledPaintingGuard aTiledPaintingGuard(
        pViewSh->GetViewShellBase().GetDocId());

    // Setup drawing layer to work properly. Since we use a custom VirtualDevice
    // for the drawing, SdrPaintView::BeginCompleteRedraw() will call FindPaintWindow()
    // unsuccessfully and use a temporary window that doesn't keep state. So patch
    // the existing SdrPageWindow to use a temporary, and this way the state will be kept.
    // Well, at least that's how I understand it based on Writer's RenderContextGuard,
    // as the drawing layer classes lack documentation.
    SdrPageWindow* patchedPageWindow = nullptr;
    SdrPaintWindow* previousPaintWindow = nullptr;
    std::unique_ptr<SdrPaintWindow> temporaryPaintWindow;
    if(SdrView* pDrawView = pViewSh->GetDrawView())
    {
        if(SdrPageView* pSdrPageView = pDrawView->GetSdrPageView())
        {
            pSdrPageView->SetApplicationDocumentColor(pViewSh->GetViewOptions().mnDocBackgroundColor);
            patchedPageWindow = pSdrPageView->FindPageWindow(*getDocWindow()->GetOutDev());
            temporaryPaintWindow.reset(new SdrPaintWindow(*pDrawView, rDevice));
            if (patchedPageWindow)
                previousPaintWindow = patchedPageWindow->patchPaintWindow(*temporaryPaintWindow);
        }
    }

    // Scaling. Must convert from pixels to twips. We know
    // that VirtualDevices use a DPI of 96.
    // We specifically calculate these scales first as we're still
    // in TWIPs, and might as well minimize the number of conversions.
    const double scale = conversionFract(o3tl::Length::px, o3tl::Length::twip);
    double scaleX = double(nOutputWidth) / nTileWidth * scale;
    double scaleY = double(nOutputHeight) / nTileHeight * scale;

    // svx seems to be the only component that works natively in
    // 100th mm rather than TWIP. It makes most sense just to
    // convert here and in getDocumentSize, and leave the tiled
    // rendering API working in TWIPs.
    ::tools::Long nTileWidthHMM = convertTwipToMm100( nTileWidth );
    ::tools::Long nTileHeightHMM = convertTwipToMm100( nTileHeight );
    int nTilePosXHMM = convertTwipToMm100( nTilePosX );
    int nTilePosYHMM = convertTwipToMm100( nTilePosY );

    MapMode aMapMode = rDevice.GetMapMode();
    aMapMode.SetMapUnit( MapUnit::Map100thMM );
    aMapMode.SetOrigin( Point( -nTilePosXHMM,
                               -nTilePosYHMM) );
    aMapMode.SetScaleX( scaleX );
    aMapMode.SetScaleY( scaleY );

    rDevice.SetMapMode( aMapMode );

    rDevice.SetOutputSizePixel( Size(nOutputWidth, nOutputHeight), /*bErase*/false );

    Point aPoint(nTilePosXHMM, nTilePosYHMM);
    Size aSize(nTileWidthHMM, nTileHeightHMM);
    ::tools::Rectangle aRect(aPoint, aSize);

    SdrView* pView = pViewSh->GetDrawView();
    if (comphelper::COKit::isActive())
        pView->SetPaintTextEdit(mbPaintTextEdit);

    pViewSh->GetView()->CompleteRedraw(&rDevice, vcl::Region(aRect));

    if (comphelper::COKit::isActive())
        pView->SetPaintTextEdit(true);

    paintInPlaceContents(rDevice, *pViewSh,
                         o3tl::convert(tools::Rectangle(Point(nTilePosX, nTilePosY),
                                                        Size(nTileWidth, nTileHeight)),
                                       o3tl::Length::twip, o3tl::Length::mm100));

    KitChartHelper::PaintAllChartsOnTile(rDevice, nOutputWidth, nOutputHeight,
                                         nTilePosX, nTilePosY, nTileWidth, nTileHeight);
    KitStarMathHelper::PaintAllInPlaceOnTile(rDevice, nOutputWidth, nOutputHeight, nTilePosX,
                                             nTilePosY, nTileWidth, nTileHeight);

    if(patchedPageWindow != nullptr)
        patchedPageWindow->unpatchPaintWindow(previousPaintWindow);

    // Draw Form controls
    SdrView* pDrawView = pViewSh->GetDrawView();
    SdrPageView* pPageView = pDrawView->GetSdrPageView();
    if (pPageView != nullptr)
    {
        SdrPage* pPage = pPageView->GetPage();
        ::sd::Window* pActiveWin = pViewSh->GetActiveWindow();
        ::tools::Rectangle aTileRect(Point(nTilePosX, nTilePosY), Size(nTileWidth, nTileHeight));
        Size aOutputSize(nOutputWidth, nOutputHeight);
        KitControlHandler::paintControlTile(pPage, pDrawView, *pActiveWin, rDevice, aOutputSize, aTileRect);
    }
}

OString SdXImpressDocument::getViewRenderState(const SfxViewShell* pViewShell)
{
    OStringBuffer aState;
    DrawViewShell* pView = nullptr;

    if (const ViewShellBase* pShellBase = dynamic_cast<const ViewShellBase*>(pViewShell))
        pView = dynamic_cast<DrawViewShell*>(pShellBase->GetMainViewShell().get());
    else
        pView = GetViewShell();

    if (pView)
    {
        const SdViewOptions& pVOpt = pView->GetViewOptions();
        if (mpDoc && mpDoc->GetOnlineSpell())
            aState.append('S');
        if (!ThemeColors::UseOnlyWhiteDocBackground())
        {
            // The dark background is asked for by name. Without the index the answer follows the
            // appearance mode of the process, which is one setting for every view, so a light view
            // would be the one marked here.
            if (pVOpt.mnDocBackgroundColor
                == svtools::ColorConfig::GetDefaultColor(svtools::DOCCOLOR, 1))
                aState.append('D');
        }
        aState.append(';');

        OString aThemeName = OUStringToOString(pVOpt.msColorSchemeName, RTL_TEXTENCODING_UTF8);
        aState.append(aThemeName);
    }
    return aState.makeStringAndClear();
}

void SdXImpressDocument::selectPart(int nPart, int nSelect)
{
    DrawViewShell* pViewSh = GetViewShell();
    if (!pViewSh)
        return;

    // Extending the selection must leave the current part alone
    pViewSh->SelectPage(nPart, nSelect, /*bUpdateCurrentPage=*/false);
}

void SdXImpressDocument::moveSelectedParts(int nPosition, bool bDuplicate, int nIntoSection)
{
    // Duplicating is currently unsupported.
    if (bDuplicate)
        return;

    DrawViewShell* pViewSh = GetViewShell();
    if (!pViewSh)
        return;

    // In any master view the parts are the masters, and the position is one in the master list.
    // MovePages() moves slides by slide positions, and the slide sorter starts no page drag in a
    // master view either.
    if (pViewSh->GetEditMode() != EditMode::Page)
        return;

    auto pSlideSorter
        = sd::slidesorter::SlideSorterViewShell::GetSlideSorter(pViewSh->GetViewShellBase());
    sd::slidesorter::SharedPageSelection pSelectedPage
        = pSlideSorter ? pSlideSorter->GetPageSelection() : nullptr;
    if (!pSelectedPage)
        return;

    // The canvas page stays the first slide and does not move, see SdDrawDocument::MovePages().
    std::vector<SdPage*> aSelectedPages;
    std::copy_if(pSelectedPage->begin(), pSelectedPage->end(), std::back_inserter(aSelectedPages),
                 [](const SdPage* pPage) { return !pPage->IsCanvasPage(); });
    if (aSelectedPages.empty())
        return;

    sd::SlideSectionManager& rSectionMgr = mpDoc->GetSectionManager();
    const sal_Int32 nSectionCount = rSectionMgr.GetSectionCount();
    const sal_uInt16 nPageCount = mpDoc->GetSdPageCount(PageKind::Standard);

    // The position is the slide the moved slides go after, -1 for the start. A client sends the
    // position it shows, which another view may have removed meanwhile.
    if (nPosition < -1 || nPosition >= nPageCount)
        return;

    // A section is a boundary between slides, and stays where it is when some of its slides move
    // away: it then starts at the first of its slides that stays.
    //
    // A section whose slides all move goes with them when they land between two sections or after
    // the last slide, so that it keeps its name and its slides at the new place. When they land
    // inside another section they join that section, and the section they left is removed.
    //
    // With nIntoSection set, the first moved slide becomes the start of that section, and the
    // moved slides join it.
    //
    // The canvas page stays the first slide and belongs to whichever section comes first, so it
    // is the start of a section only while that section has no other slide.

    std::set<SdPage*> aMovedPages(aSelectedPages.begin(), aSelectedPages.end());

    struct SectionAnchor
    {
        SdPage* pPage;
        OUString aName;
        OUString aId;
    };
    std::vector<SectionAnchor> aAnchors;
    bool bCanvasPageInSection = false;

    if (nSectionCount > 0)
    {
        const bool bIntoSection = nIntoSection >= 0 && nIntoSection < nSectionCount;
        bCanvasPageInSection
            = mpDoc->HasCanvasPage() && rSectionMgr.GetSection(0).mnStartIndex == 0;

        // The moved slides land in front of the first slide after the position that stays. They
        // land between two sections when a section starts at that slide, or when no slide follows.
        bool bBetweenSections = !bIntoSection;
        for (sal_Int32 p = nPosition + 1; bBetweenSections && p < nPageCount; ++p)
        {
            SdPage* pPage = mpDoc->GetSdPage(static_cast<sal_uInt16>(p), PageKind::Standard);
            if (pPage->IsCanvasPage() || aMovedPages.contains(pPage))
                continue;
            bBetweenSections = rSectionMgr.IsSectionStart(p)
                               || (p == 1 && bCanvasPageInSection);
            break;
        }

        for (sal_Int32 s = 0; s < nSectionCount; ++s)
        {
            const sd::SlideSection& rSec = rSectionMgr.GetSection(s);
            sal_Int32 nStart = rSec.mnStartIndex;
            sal_Int32 nEnd = (s + 1 < nSectionCount)
                ? rSectionMgr.GetSection(s + 1).mnStartIndex
                : static_cast<sal_Int32>(nPageCount);

            SdPage* pStayingPage = nullptr;
            SdPage* pMovedPage = nullptr;
            SdPage* pCanvasPage = nullptr;
            for (sal_Int32 p = nStart; p < nEnd && !pStayingPage; ++p)
            {
                SdPage* pPage = mpDoc->GetSdPage(
                    static_cast<sal_uInt16>(p), PageKind::Standard);
                if (pPage->IsCanvasPage())
                    pCanvasPage = pPage;
                else if (!aMovedPages.contains(pPage))
                    pStayingPage = pPage;
                else if (!pMovedPage)
                    pMovedPage = pPage;
            }

            SdPage* pAnchor = pStayingPage;
            if (!pAnchor && bBetweenSections)
                pAnchor = pMovedPage;
            if (!pAnchor)
                pAnchor = pCanvasPage;

            aAnchors.push_back({ pAnchor, rSec.maName, rSec.maId });
        }

        if (bIntoSection)
            aAnchors[nIntoSection].pPage = aSelectedPages[0];
    }

    const bool bUndo = mpDoc->IsUndoEnabled();
    if (bUndo && nSectionCount > 0)
        mpDoc->BegUndo(SdResId(STR_UNDO_MOVEPAGES));

    auto pSectionUndo = (bUndo && nSectionCount > 0)
        ? std::make_unique<sd::UndoSlideSection>(*mpDoc, SdResId(STR_UNDO_MOVEPAGES))
        : nullptr;

    const bool bMoved = mpDoc->MovePages(nPosition, aSelectedPages);
    bool bSectionsChanged = false;

    // The new page order leaves only the current page selected in the document, and that is
    // the selection clients show. The slide sorter takes the same selection, so the next move
    // takes the pages the clients show as selected.
    pSlideSorter->GetSlideSorter().GetController().GetPageSelector().GetCoreSelection();

    if (nSectionCount > 0)
    {
        sal_uInt16 nNewPageCount = mpDoc->GetSdPageCount(PageKind::Standard);

        std::vector<sd::SlideSection> aNewSections;
        for (const auto& rAnchor : aAnchors)
        {
            if (!rAnchor.pPage)
                continue;

            for (sal_uInt16 p = 0; p < nNewPageCount; ++p)
            {
                if (mpDoc->GetSdPage(p, PageKind::Standard) == rAnchor.pPage)
                {
                    sd::SlideSection aSec;
                    aSec.maName = rAnchor.aName;
                    aSec.maId = rAnchor.aId;
                    aSec.mnStartIndex = static_cast<sal_Int32>(p);
                    aNewSections.push_back(aSec);
                    break;
                }
            }
        }

        std::sort(aNewSections.begin(), aNewSections.end(),
                  [](const sd::SlideSection& a, const sd::SlideSection& b) {
                      return a.mnStartIndex < b.mnStartIndex;
                  });

        // The section that comes first takes the canvas page.
        if (bCanvasPageInSection && !aNewSections.empty())
            aNewSections[0].mnStartIndex = 0;

        auto aOldSections = rSectionMgr.GetSectionsSnapshot();
        bool bChanged = (aNewSections.size() != aOldSections.size());
        if (!bChanged)
        {
            // Two sections of the same size that change places leave every start index as it was,
            // so the name and the identifier are compared as well.
            for (size_t i = 0; i < aNewSections.size(); ++i)
            {
                if (aNewSections[i].mnStartIndex != aOldSections[i].mnStartIndex
                    || aNewSections[i].maId != aOldSections[i].maId
                    || aNewSections[i].maName != aOldSections[i].maName)
                {
                    bChanged = true;
                    break;
                }
            }
        }

        if (bChanged)
            rSectionMgr.RestoreSectionsSnapshot(aNewSections);
        bSectionsChanged = bChanged;
    }

    if (pSectionUndo)
    {
        // A drop on the place the slides already have is no step to undo.
        if (bMoved || bSectionsChanged)
            mpDoc->AddUndo(std::move(pSectionUndo));
        mpDoc->EndUndo();
    }
}

std::string SdXImpressDocument::getPartInfo(int nPart)
{
    DrawViewShell* pViewSh = GetViewShell();
    if (!pViewSh)
        return {};

    // In master view the parts are the master pages, so describe the master page at
    // that index, the same list getPartName and getPartHash read in that mode.
    SdPage* pSdPage = isMasterViewMode() ? mpDoc->GetMasterSdPage(nPart, pViewSh->GetPageKind())
                                         : mpDoc->GetSdPage(nPart, pViewSh->GetPageKind());
    const sal_Int16 nMasterPageCount= pViewSh->GetDoc()->GetMasterSdPageCount(pViewSh->GetPageKind());

    ::tools::JsonWriter jsonWriter;

    jsonWriter.put("masterPageCount", nMasterPageCount);
    jsonWriter.put("mode", getEditMode());
    jsonWriter.put("gridSnapEnabled", pViewSh->GetDrawView()->IsGridSnap());
    jsonWriter.put("gridVisible", pViewSh->GetDrawView()->IsGridVisible());

    // Below information is useful when grid snapping is enabled. It let's to calculate the points we can snap to.
    const Size gridCoarse = pViewSh->GetDrawView()->GetGridCoarse();
    const Size innerDots = pViewSh->GetDrawView()->GetGridFine();
    jsonWriter.put("gridCoarseWidth", gridCoarse.getWidth());
    jsonWriter.put("gridCoarseHeight", gridCoarse.getHeight());
    jsonWriter.put("innerSpacesX", innerDots.getWidth() ? gridCoarse.getWidth() / innerDots.getWidth() : 0);
    jsonWriter.put("innerSpacesY", innerDots.getHeight() ? gridCoarse.getHeight() / innerDots.getHeight() : 0);

    if (pSdPage)
        pSdPage->GetPageInfo(jsonWriter);
    else
        SAL_WARN("sd", "getPartInfo request for SdPage " << nPart << " that does not exist!");

    return jsonWriter.finishAndGetAsStdString();
}

namespace
{
// The page at the given index of the page list a mode addresses, independently of any view's
// current edit mode: 0 the standard slides, 1 the master pages, 2 the notes pages, 3 the
// notes master pages, 4 the handout master page. Null past the end of that list and for an
// unknown mode.
SdPage* getPageByIndexAndMode(SdDrawDocument& rDoc, int nPart, int nMode)
{
    if (nPart < 0)
        return nullptr;

    switch (nMode)
    {
        case 0:
            if (nPart < rDoc.GetSdPageCount(PageKind::Standard))
                return rDoc.GetSdPage(nPart, PageKind::Standard);
            break;
        case 1:
            if (nPart < rDoc.GetMasterSdPageCount(PageKind::Standard))
                return rDoc.GetMasterSdPage(nPart, PageKind::Standard);
            break;
        case 2:
            if (nPart < rDoc.GetSdPageCount(PageKind::Notes))
                return rDoc.GetSdPage(nPart, PageKind::Notes);
            break;
        case 3:
            if (nPart < rDoc.GetMasterSdPageCount(PageKind::Notes))
                return rDoc.GetMasterSdPage(nPart, PageKind::Notes);
            break;
        case 4:
            if (nPart < rDoc.GetMasterSdPageCount(PageKind::Handout))
                return rDoc.GetMasterSdPage(nPart, PageKind::Handout);
            break;
        default:
            break;
    }

    return nullptr;
}
}

OString SdXImpressDocument::getPartId(int nPart, int nMode)
{
    if (!mpDoc)
        return OString();

    SdPage* pPage = getPageByIndexAndMode(*mpDoc, nPart, nMode);
    return pPage ? pPage->GetGuid().getString() : OString();
}

int SdXImpressDocument::getPartIndex(std::string_view rPartId, int nMode)
{
    if (!mpDoc)
        return -1;

    // The identifier is the page's GUID; a value that is not one names no page.
    const tools::Guid aGuid(rPartId);
    if (aGuid.isEmpty())
        return -1;

    for (int nIndex = 0;; ++nIndex)
    {
        SdPage* pPage = getPageByIndexAndMode(*mpDoc, nIndex, nMode);
        if (!pPage)
            return -1;
        if (pPage->GetGuid() == aGuid)
            return nIndex;
    }
}

void SdXImpressDocument::setPart( int nPart, bool bAllowChangeFocus )
{
    DrawViewShell* pViewSh = GetViewShell();
    if (!pViewSh)
        return;

    pViewSh->SwitchPage( nPart, bAllowChangeFocus );
}

int SdXImpressDocument::getParts()
{
    if (!mpDoc)
        return 0;

    if (isMasterViewMode())
        return mpDoc->GetMasterSdPageCount(PageKind::Standard);

    return mpDoc->GetSdPageCount(PageKind::Standard);
}

int SdXImpressDocument::getPart()
{
    DrawViewShell* pViewSh = GetViewShell();
    if (!pViewSh)
        return 0;

    return pViewSh->GetViewShellBase().getPart();
}

OUString SdXImpressDocument::getPartName(int nPart)
{
    SdPage* pPage;
    if (isMasterViewMode())
        pPage = mpDoc->GetMasterSdPage(nPart, PageKind::Standard);
    else
        pPage = mpDoc->GetSdPage(nPart, PageKind::Standard);

    if (!pPage)
    {
        SAL_WARN("sd", "DrawViewShell not available!");
        return OUString();
    }

    return pPage->GetName();
}

OUString SdXImpressDocument::getPartHash(int nPart)
{
    SdPage* pPage;
    if (isMasterViewMode())
        pPage = mpDoc->GetMasterSdPage(nPart, PageKind::Standard);
    else
        pPage = mpDoc->GetSdPage(nPart, PageKind::Standard);

    if (!pPage)
    {
        SAL_WARN("sd", "DrawViewShell not available!");
        return OUString();
    }

    uno::Reference<drawing::XDrawPage> xDrawPage(pPage->getUnoPage());
    return OUString::fromUtf8(GetInterfaceHash(xDrawPage));
}

bool SdXImpressDocument::isMasterViewMode()
{
    DrawViewShell* pViewSh = GetViewShell();
    if (!pViewSh)
        return false;

    if (pViewSh->GetDispatcher())
    {
        SfxPoolItemHolder aResult;
        pViewSh->GetDispatcher()->QueryState(SID_SLIDE_MASTER_MODE, aResult);
        const SfxBoolItem* isMasterViewMode(static_cast<const SfxBoolItem*>(aResult.getItem()));
        if (isMasterViewMode && isMasterViewMode->GetValue())
            return true;
    }
    return false;
}

VclPtr<vcl::Window> SdXImpressDocument::getDocWindow()
{
    SolarMutexGuard aGuard;
    DrawViewShell* pViewShell = GetViewShell();
    if (!pViewShell)
        return {};

    if (VclPtr<vcl::Window> pWindow = KitHelper::getInPlaceDocWindow(pViewShell->GetViewShell()))
        return pWindow;

    return pViewShell->GetActiveWindow();
}

void SdXImpressDocument::setPartMode( COKitPartMode ePartMode )
{
    DrawViewShell* pViewSh = GetViewShell();
    if (!pViewSh)
        return;

    PageKind aPageKind( PageKind::Standard );
    switch ( ePartMode )
    {
    case COKitPartMode::SLIDES:
        break;
    case COKitPartMode::NOTES:
        aPageKind = PageKind::Notes;
        break;
    }
    pViewSh->SetPageKind( aPageKind );
    //TODO do the same as setEditMode and then can probably remove the TODOs
    //from doc_setPartMode
}

int SdXImpressDocument::getEditMode()
{
    DrawViewShell* pViewSh = GetViewShell();
    if (!pViewSh)
        return 0;

    return pViewSh->GetViewShellBase().getEditMode();
}

void SdXImpressDocument::setDrawnFromModel(bool bDrawnFromModel)
{
    if (mpDoc)
        mpDoc->SetDrawnFromModel(bDrawnFromModel);
}

// What the model remembers of each object is a cache. It spares the compare that decides whether
// a change is one a client can see, and the rebuild of an entry that a full response writes
// again. Without it a dirty object counts as changed and travels once more, and a full response
// builds every entry anew. The versions stay, so a client that holds the part is still answered
// from where it stands.
bool SdXImpressDocument::dropCaches()
{
    for (auto& rPart : maVectorParts)
    {
        rPart.second.maObjectContent.clear();
        rPart.second.moPageContent.reset();
    }
    return true;
}

void SdXImpressDocument::dumpState(rtl::OStringBuffer& rState)
{
    size_t nObjects = 0;
    for (const auto& rPart : maVectorParts)
        nObjects += rPart.second.maObjectContent.size();
    rState.append("\nSdXImpressDocument vector content:\t");
    rState.append(sal_Int64(nObjects));
    rState.append(" objects in ");
    rState.append(sal_Int32(maVectorParts.size()));
    rState.append(" parts, new parts start at version ");
    rState.append(sal_Int64(maVectorParts.getFloor().get()));
    rState.append("\nSdXImpressDocument shape style keys held:\t");
    rState.append(sal_Int32(maShapeStyleKeys.size()));
}

OUString SdXImpressDocument::getCacheName() const { return u"SdXImpressDocument"_ustr; }

void SdXImpressDocument::setEditMode(int nMode)
{
    SolarMutexGuard aGuard;

    DrawViewShell* pViewSh = GetViewShell();
    if (!pViewSh)
        return;

    pViewSh->GetViewShellBase().setEditMode(nMode);
}

Size SdXImpressDocument::getDocumentSize()
{
    DrawViewShell* pViewSh = GetViewShell();
    if (!pViewSh)
        return Size();

    SdrView *pSdrView = pViewSh->GetView();
    if (!pSdrView)
        return Size();

    SdrPageView* pCurPageView = pSdrView->GetSdrPageView();
    if (!pCurPageView)
        return Size();

    Size aSize = pCurPageView->GetPageRect().GetSize();
    // Convert the size in 100th mm to TWIP
    // See paintTile above for further info.
    return o3tl::convert(aSize, o3tl::Length::mm100, o3tl::Length::twip);
}

Size SdXImpressDocument::getPartSize(int part)
{
    if (part < 0 || part > 0xFFFF)
        return Size(0,0);

    const sal_uInt16 nSlideIndex = static_cast<sal_uInt16>(part);
    SdPage* pPage = nullptr;
    if (mpDoc)
    {
        if (isMasterViewMode())
            pPage = mpDoc->GetMasterSdPage(nSlideIndex, PageKind::Standard);
        else
        {
            DrawViewShell* pViewSh = GetViewShell();
            PageKind ePageKind = pViewSh ? pViewSh->GetPageKind() : PageKind::Standard;
            pPage = mpDoc->GetSdPage(nSlideIndex, ePageKind);
        }
    }

    if (pPage == nullptr)
        return Size(0,0);

    Size aRectSize(pPage->GetWidth() + 1, pPage->GetHeight() + 1);
    return o3tl::convert(aRectSize, o3tl::Length::mm100, o3tl::Length::twip);
}

void SdXImpressDocument::getAllPartSize(::tools::JsonWriter& rJsonWriter)
{
    auto aArray = rJsonWriter.startArray("parts");
    const int nParts = getParts();
    for (int i = 0; i < nParts; ++i)
    {
        const Size aSize = getPartSize(i);
        auto aItem = rJsonWriter.startStruct();
        rJsonWriter.put("width", aSize.getWidth());
        rJsonWriter.put("height", aSize.getHeight());
    }
}

void SdXImpressDocument::getPostIts(::tools::JsonWriter& rJsonWriter)
{
    auto commentsNode = rJsonWriter.startNode("comments");
    if (!mpDoc)
        return;
    // Return annotations on master pages too ?
    const sal_uInt16 nMaxPages = mpDoc->GetPageCount();
    for (sal_uInt16 nPage = 0; nPage < nMaxPages; ++nPage)
    {
        SdrPage* pPage = mpDoc->GetPage(nPage);

        for (auto const& xAnnotation : pPage->getAnnotations())
        {
            sal_uInt32 nID = xAnnotation->GetId();
            OString nodeName = "comment" + OString::number(nID);
            auto commentNode = rJsonWriter.startNode(nodeName);
            rJsonWriter.put("id", nID);
            rJsonWriter.put("author", xAnnotation->getAuthor());
            rJsonWriter.put("dateTime", utl::toISO8601(xAnnotation->getDateTime()));
            // The moment the annotation was written in UTC, when it is known. dateTime beside it
            // is the author's wall clock with no zone.
            const util::DateTime aDateTimeUTC = xAnnotation->getDateTimeUTC();
            if (aDateTimeUTC.Year != 0)
                rJsonWriter.put("dateTimeUtc", DateTimeToOString(DateTime(aDateTimeUTC)));
            uno::Reference<text::XText> xText(xAnnotation->getTextRange());
            rJsonWriter.put("text", xText->getString());
            rJsonWriter.put("part", pPage->GetGuid().getString());
            geometry::RealPoint2D const aPoint = xAnnotation->getPosition();
            geometry::RealSize2D const aSize = xAnnotation->getSize();
            ::tools::Rectangle aRectangle(Point(aPoint.X * 100.0, aPoint.Y * 100.0), Size(aSize.Width * 100.0, aSize.Height * 100.0));
            aRectangle = o3tl::toTwips(aRectangle, o3tl::Length::mm100);
            OString sRectangle = aRectangle.toString();
            rJsonWriter.put("rectangle", sRectangle.getStr());
            if (xAnnotation->IsThreaded())
            {
                rJsonWriter.put("threaded", "true");
                rJsonWriter.put("resolved", xAnnotation->IsResolved() ? "true" : "false");
                rJsonWriter.put("parentId", xAnnotation->GetParentId());
            }
        }
    }
}

void SdXImpressDocument::initializeForTiledRendering(const cpo::uno::Sequence<css::beans::PropertyValue>& rArguments)
{
    SolarMutexGuard aGuard;

    OUString sThemeName;
    OUString sBackgroundThemeName;

    if (DrawViewShell* pViewShell = GetViewShell())
    {
        DrawView* pDrawView = pViewShell->GetDrawView();
        for (const beans::PropertyValue& rValue : rArguments)
        {
            if (rValue.Name == ".uno:ShowBorderShadow" && rValue.Value.has<bool>())
                pDrawView->SetPageShadowVisible(rValue.Value.get<bool>());
            else if (rValue.Name == ".uno:Author" && rValue.Value.has<OUString>())
                pViewShell->GetViewShell()->SetKitAuthor(rValue.Value.get<OUString>());
            else if (rValue.Name == ".uno:FocusRingColor" && rValue.Value.has<OUString>())
                pViewShell->GetViewShell()->SetKitFocusRingColor(
                    ::Color::STRtoRGB(rValue.Value.get<OUString>()));
            else if (rValue.Name == ".uno:SpellOnline" && rValue.Value.has<bool>())
                mpDoc->SetOnlineSpell(rValue.Value.get<bool>());
            else if (rValue.Name == ".uno:ChangeTheme" && rValue.Value.has<OUString>())
                sThemeName = rValue.Value.get<OUString>();
            else if (rValue.Name == ".uno:InvertBackground" && rValue.Value.has<OUString>())
                sBackgroundThemeName = rValue.Value.get<OUString>();
        }

        // Disable comments
        SdOptions* pOptions = SdModule::get()->GetSdOptions(mpDoc->GetDocumentType());
        pOptions->SetShowComments(false);

        pViewShell->SetRuler(false);
        pViewShell->SetScrollBarsVisible(false);

        if (sd::Window* pWindow = pViewShell->GetActiveWindow())
        {
            // get the full page size in pixels
            pWindow->EnableMapMode();
            Size aSize(pWindow->LogicToPixel(pDrawView->GetSdrPageView()->GetPage()->GetSize()));
            // Disable map mode, so that it's possible to send mouse event
            // coordinates in logic units
            pWindow->EnableMapMode(false);

            // arrange UI elements again with new view size
            pViewShell->GetParentWindow()->SetSizePixel(aSize);
            pViewShell->Resize();
        }

        // Forces all images to be swapped in synchronously, this
        // ensures that images are available when paintTile is called
        // (whereas with async loading images start being loaded after
        //  we have painted the tile, resulting in an invalidate, followed
        //  by the tile being rerendered - which is wasteful and ugly).
        pDrawView->SetSwapAsynchron(false);
    }

    // when the "This document may contain formatting or content that cannot
    // be saved..." dialog appears, it is auto-cancelled with tiled rendering,
    // causing 'Save' being disabled; so let's always save to the original
    // format
    auto xChanges = comphelper::ConfigurationChanges::create();
    officecfg::Office::Common::Save::Document::WarnAlienFormat::set(false, xChanges);

    if (!o3tl::IsRunningUnitTest() || !comphelper::COKit::isActive())
        officecfg::Office::Impress::MultiPaneGUI::SlideSorterBar::Visible::ImpressView::set(true,xChanges);
    xChanges->commit();

    // if we know what theme the user wants, then we can dispatch that now early
    if (!sThemeName.isEmpty())
    {
        cpo::uno::Sequence<css::beans::PropertyValue> aPropertyValues(comphelper::InitPropertySequence(
        {
            { u"NewTheme"_ustr, cpo::uno::Any(sThemeName) }
        }));
        comphelper::dispatchCommand(u".uno:ChangeTheme"_ustr, aPropertyValues);
    }
    if (!sBackgroundThemeName.isEmpty())
    {
        cpo::uno::Sequence<css::beans::PropertyValue> aPropertyValues(comphelper::InitPropertySequence(
        {
            { u"NewTheme"_ustr, cpo::uno::Any(sBackgroundThemeName) }
        }));
        comphelper::dispatchCommand(u".uno:InvertBackground"_ustr, aPropertyValues);
    }

    // Tell the view the document background color of its theme.
    if (DrawViewShell* pViewShell = GetViewShell())
    {
        ViewShellBase& rBase = pViewShell->GetViewShellBase();
        rBase.viewCallback(COKitCallbackType::DOCUMENT_BACKGROUND_COLOR,
                           rBase.GetViewOptions().mnDocBackgroundColor.AsRGBHexString().toUtf8());
    }
}

void SdXImpressDocument::postKeyEvent(COKitKeyEventType eType, int nCharCode, int nKeyCode)
{
    SolarMutexGuard aGuard;
    VclPtr<vcl::Window> pWindow(getDocWindow());

    // A view that draws from its objects works its form controls in the client, so the keys go to
    // the document window, also where a control window inside it took the focus.
    DrawViewShell* pViewShell = GetViewShell();
    const SfxViewShell* pSfxViewShell = pViewShell ? pViewShell->GetViewShell() : nullptr;
    if (pWindow && pSfxViewShell && pSfxViewShell->drawsFromObjects()
        && pWindow.get() == pViewShell->GetActiveWindow())
    {
        const VclPtr<vcl::Window> pFocused(pWindow->GetFocusedWindow());
        if (pFocused && pFocused != pWindow && pWindow->IsWindowOrChild(pFocused))
            pWindow->GrabFocus();
    }

    KitHelper::postKeyEventAsync(pWindow, eType, nCharCode, nKeyCode);
}

void SdXImpressDocument::postMouseEvent(COKitMouseEventType eType, int nX, int nY, int nCount,
                                        int nButtons, int nModifier)
{
    SolarMutexGuard aGuard;

    DrawViewShell* pViewShell = GetViewShell();
    if (!pViewShell)
        return;

    constexpr double fScale = o3tl::convert(1.0, o3tl::Length::twip, o3tl::Length::px);

    if (KitHelper::testInPlaceComponentMouseEventHit(
            pViewShell->GetViewShell(), eType, nX, nY, nCount, nButtons, nModifier, fScale, fScale))
        return;

    // try to forward mouse event to control
    const Point aPointTwip(nX, nY);
    const Point aPointHMM = o3tl::convert(aPointTwip, o3tl::Length::twip, o3tl::Length::mm100);
    SdrView* pDrawView = pViewShell->GetDrawView();
    SdrPageView* pPageView = pDrawView->GetSdrPageView();
    if (!pPageView)
    {
        return;
    }

    SdrPage* pPage = pPageView->GetPage();
    ::sd::Window* pActiveWin = pViewShell->GetActiveWindow();
    if (!pActiveWin)
    {
        return;
    }

    // a view that draws from the objects draws the form controls itself and has no live ones,
    // so the click goes to the view, which selects them and offers their menu as the office does
    SfxViewShell* pSfxViewShell = pViewShell->GetViewShell();
    const bool bDrawsFromObjects(pSfxViewShell && pSfxViewShell->drawsFromObjects());

    if (!bDrawsFromObjects
        && KitControlHandler::postMouseEvent(pPage, pDrawView, *pActiveWin, eType, aPointHMM,
                                             nCount, nButtons, nModifier))
        return;

    KitMouseEventData aMouseEventData(eType, aPointHMM, nCount, MouseEventModifiers::SIMPLECLICK,
                                      nButtons, nModifier);
    aMouseEventData.mbKitDrag = true;
    KitHelper::postMouseEventAsync(pViewShell->GetActiveWindow(), aMouseEventData);
}

void SdXImpressDocument::setTextSelection(COKitSetTextSelectionType eType, int nX, int nY)
{
    SolarMutexGuard aGuard;

    DrawViewShell* pViewShell = GetViewShell();
    if (!pViewShell)
        return;

    KitChartHelper aChartHelper(pViewShell->GetViewShell());
    if (aChartHelper.setTextSelection(eType, nX, nY))
        return;

    Point aPoint(convertTwipToMm100(nX), convertTwipToMm100(nY));
    switch (eType)
    {
    case COKitSetTextSelectionType::START:
        pViewShell->SetCursorMm100Position(aPoint, /*bPoint=*/false, /*bClearMark=*/false);
        break;
    case COKitSetTextSelectionType::END:
        pViewShell->SetCursorMm100Position(aPoint, /*bPoint=*/true, /*bClearMark=*/false);
        break;
    case COKitSetTextSelectionType::RESET:
        pViewShell->SetCursorMm100Position(aPoint, /*bPoint=*/true, /*bClearMark=*/true);
        break;
    default:
        assert(false);
        break;
    }
}

uno::Reference<datatransfer::XTransferable> SdXImpressDocument::getSelection()
{
    SolarMutexGuard aGuard;

    DrawViewShell* pViewShell = GetViewShell();
    if (!pViewShell)
        return uno::Reference<datatransfer::XTransferable>();

    return pViewShell->GetSelectionTransferable();
}

void SdXImpressDocument::setGraphicSelection(COKitSetGraphicSelectionType eType, int nX, int nY)
{
    SolarMutexGuard aGuard;

    DrawViewShell* pViewShell = GetViewShell();
    if (!pViewShell)
        return;

    constexpr double fScale = o3tl::convert(1.0, o3tl::Length::twip, o3tl::Length::px);

    KitChartHelper aChartHelper(pViewShell->GetViewShell());
    if (aChartHelper.setGraphicSelection(eType, nX, nY, fScale, fScale))
        return;

    Point aPoint(convertTwipToMm100(nX), convertTwipToMm100(nY));
    switch (eType)
    {
    case COKitSetGraphicSelectionType::START:
        pViewShell->SetGraphicMm100Position(/*bStart=*/true, aPoint);
        break;
    case COKitSetGraphicSelectionType::END:
        pViewShell->SetGraphicMm100Position(/*bStart=*/false, aPoint);
        break;
    default:
        assert(false);
        break;
    }
}

void SdXImpressDocument::resetSelection()
{
    SolarMutexGuard aGuard;

    DrawViewShell* pViewShell = GetViewShell();
    if (!pViewShell)
        return;

    SdrView* pSdrView = pViewShell->GetView();
    if (!pSdrView)
        return;

    if (pSdrView->IsTextEdit())
    {
        // Reset the editeng selection.
        pSdrView->UnmarkAll();
        // Finish editing.
        pSdrView->SdrEndTextEdit();
    }
    // Reset graphic selection.
    pSdrView->UnmarkAll();
}

void SdXImpressDocument::insertFiles(const std::vector<vcl::InsertFile>& rFiles)
{
    SolarMutexGuard aGuard;

    DrawViewShell* pViewShell = GetViewShell();
    if (!pViewShell)
        return;

    ::sd::View* pView = pViewShell->GetView();
    if (!pView)
        return;

    SfxDispatcher& rDispatcher = *pViewShell->GetViewFrame()->GetDispatcher();
    pView->BegUndo(SdResId(STR_INSERTGRAPHIC));
    for (const vcl::InsertFile& rFile : rFiles)
        svx::DispatchInsertFile(rDispatcher, rFile);
    pView->EndUndo();
}

void SdXImpressDocument::setPageZoom(int nPageZoom)
{
    SolarMutexGuard aGuard;
    DrawViewShell* pViewShell = GetViewShell();
    if (!pViewShell)
        return;
    pViewShell->RememberPageZoom(nPageZoom);
}

void SdXImpressDocument::setClientVisibleArea(const ::tools::Rectangle& rRectangle)
{
    SolarMutexGuard aGuard;

    DrawViewShell* pViewShell = GetViewShell();
    if (!pViewShell)
        return;

    pViewShell->GetViewShellBase().setKitVisibleArea(rRectangle);

    if (pViewShell->getCurrentPage()->IsCanvasPage())
        pViewShell->RememberCanvasPageVisArea(rRectangle);
}

void SdXImpressDocument::setClipboard(const uno::Reference<datatransfer::clipboard::XClipboard>& xClipboard)
{
    SolarMutexGuard aGuard;

    DrawViewShell* pViewShell = GetViewShell();
    if (!pViewShell)
        return;

    pViewShell->GetActiveWindow()->SetClipboard(xClipboard);
}

bool SdXImpressDocument::isMimeTypeSupported()
{
    SolarMutexGuard aGuard;
    DrawViewShell* pViewShell = GetViewShell();
    if (!pViewShell)
        return false;

    TransferableDataHelper aDataHelper(TransferableDataHelper::CreateFromSystemClipboard(pViewShell->GetActiveWindow()));
    return EditEngine::HasValidData(aDataHelper.GetTransferable());
}

PointerStyle SdXImpressDocument::getPointer()
{
    SolarMutexGuard aGuard;
    DrawViewShell* pViewShell = GetViewShell();
    if (!pViewShell)
        return PointerStyle::Arrow;

    Window* pWindow = pViewShell->GetActiveWindow();
    if (!pWindow)
        return PointerStyle::Arrow;

    return pWindow->GetPointer();
}

uno::Reference< i18n::XForbiddenCharacters > SdXImpressDocument::getForbiddenCharsTable()
{
    rtl::Reference<SdUnoForbiddenCharsTable> xRef = mxForbiddenCharacters.get();
    if( !xRef )
    {
        xRef = new SdUnoForbiddenCharsTable( mpDoc );
        mxForbiddenCharacters = xRef.get();
    }
    return xRef;
}

void SdXImpressDocument::initializeDocument()
{
    if( mbClipBoard )
        return;

    switch( mpDoc->GetPageCount() )
    {
    case 1:
    {
        // nasty hack to detect clipboard document
        mbClipBoard = true;
        break;
    }
    case 0:
    {
        mpDoc->CreateFirstPages();
        mpDoc->StopWorkStartupDelay();
        break;
    }
    }
}

// The visible slide a bookmark click action names, or null when it names none.
static SdPage* getBookmarkSlide(SdrObject* pObject)
{
    SdAnimationInfo* pInfo = pObject ? SdDrawDocument::GetAnimationInfo(pObject) : nullptr;
    auto* pDoc = pInfo ? dynamic_cast<SdDrawDocument*>(&pObject->getSdrModelFromSdrObject()) : nullptr;
    if (!pDoc)
        return nullptr;

    bool bIsMasterPage = false;
    const sal_uInt16 nPageNum = pDoc->GetPageByName(pInfo->GetBookmark(), bIsMasterPage);
    if (nPageNum == SDRPAGE_NOTFOUND || bIsMasterPage)
        return nullptr;

    auto* pPage = static_cast<SdPage*>(pDoc->GetPage(nPageNum));
    if (pPage->GetPageKind() != PageKind::Standard || pPage->IsExcluded())
        return nullptr;

    return pPage;
}

void SdXImpressDocument::getShapeClickAction(const uno::Reference<drawing::XShape>& xShape,
                                             ::tools::JsonWriter& rJsonWriter) const
{
    bool bIsShapeVisible = true;
    if (!xShape)
        return;

    if (!xShape->getPropertySetInfo()->hasPropertyByName( u"Visible"_ustr ))
        return;
    xShape->getPropertyValue(u"Visible"_ustr) >>= bIsShapeVisible;

    if (!bIsShapeVisible)
        return;

    if (!xShape->getPropertySetInfo()->hasPropertyByName( u"OnClick"_ustr ))
        return;

    presentation::ClickAction eClickAction = presentation::ClickAction_NONE;
    xShape->getPropertyValue(u"OnClick"_ustr) >>= eClickAction;

    if (eClickAction != presentation::ClickAction_NONE)
    {
        auto* pObject = SdrObject::getSdrObjectFromXShape(xShape);
        if (!pObject)
            return;

        auto aShape = rJsonWriter.startStruct();

        sal_Int32 nVerb = 0;
        OUString sBookmark;

        if (xShape->getPropertySetInfo()->hasPropertyByName( u"Bookmark"_ustr ))
            xShape->getPropertyValue(u"Bookmark"_ustr) >>= sBookmark;

        {
            auto const& rRectangle = pObject->GetLogicRect();
            auto aRectangle = o3tl::convert(rRectangle, o3tl::Length::mm100, o3tl::Length::twip);
            auto aRect = rJsonWriter.startNode("bounds");
            rJsonWriter.put("x", aRectangle.Left());
            rJsonWriter.put("y", aRectangle.Top());
            rJsonWriter.put("width", aRectangle.GetWidth());
            rJsonWriter.put("height", aRectangle.GetHeight());
        }

        {
            auto aInteraction = rJsonWriter.startNode("clickAction");
            switch (eClickAction)
            {
            case presentation::ClickAction_BOOKMARK:
                rJsonWriter.put("action", "bookmark");
                rJsonWriter.put("bookmark", sBookmark);
                // The hash of the slide to jump to, the same one the slide reports itself.
                if (SdPage* pTarget = getBookmarkSlide(pObject))
                {
                    auto* pTargetSlide = dynamic_cast<SdGenericDrawPage*>(pTarget->getUnoPage().get());
                    if (pTargetSlide)
                        rJsonWriter.put("targetSlide", GetInterfaceHash(cppu::getXWeak(pTargetSlide)));
                }
                break;
            case presentation::ClickAction_DOCUMENT:
                rJsonWriter.put("action", "document");
                rJsonWriter.put("document", sBookmark);
                break;

            case presentation::ClickAction_PREVPAGE:
                rJsonWriter.put("action", "prevpage");
                break;
            case presentation::ClickAction_NEXTPAGE:
                rJsonWriter.put("action", "nextpage");
                break;

            case presentation::ClickAction_FIRSTPAGE:
                rJsonWriter.put("action", "firstpage");
                break;
            case presentation::ClickAction_LASTPAGE:
                rJsonWriter.put("action", "lastpage");
                break;

            case presentation::ClickAction_SOUND:
            {
                rJsonWriter.put("action", "sound");

                OUString aUrl = sBookmark;
                OUString aMimeType;
                if (SdSoundLink(sBookmark).isEmbedded())
                {
                    aUrl = getOrCreateSoundUrl(sBookmark, aMimeType);
                    if (aMimeType.isEmpty())
                        aMimeType = comphelper::GuessMediaMimeType(aUrl);
                    // The copy has an id, so it can be served in place of the file URL.
                    rJsonWriter.put("id", "sound" + OUString::number(pObject->GetUniqueID()));
                }

                rJsonWriter.put("sound", aUrl);
                if (!aMimeType.isEmpty())
                    rJsonWriter.put("mimeType", aMimeType);
                break;
            }

            case presentation::ClickAction_VERB:
                rJsonWriter.put("action", "verb");
                xShape->getPropertyValue(u"Verb"_ustr) >>= nVerb;
                rJsonWriter.put("verb", nVerb);
                break;

            case presentation::ClickAction_PROGRAM:
                rJsonWriter.put("action", "program");
                rJsonWriter.put("program", sBookmark);
                break;

            case presentation::ClickAction_MACRO:
                rJsonWriter.put("action", "macro");
                rJsonWriter.put("macro", sBookmark);
                break;

            case presentation::ClickAction_STOPPRESENTATION:
                rJsonWriter.put("action", "stoppresentation");
                break;

            default:
                break;
            }
        }
    }
}

static void getTextHyperlinkInteractions(const uno::Reference<drawing::XShape>& xShape,
                                         ::tools::JsonWriter& rJsonWriter)
{
    SdrObject* pObject = SdrObject::getSdrObjectFromXShape(xShape);
    SdrTextObj* pTextObj = DynCastSdrTextObj(pObject);
    if (!pTextObj)
        return;

    OutlinerParaObject* pOutlinerParaObject = pTextObj->GetOutlinerParaObject();
    if (!pOutlinerParaObject
        || !pOutlinerParaObject->GetTextObject().HasField(css::text::textfield::Type::URL))
        return;

    // Lay the text out in the model's shared draw outliner so we can query the
    // bounding rectangle of each field.
    SdrOutliner& rOutliner = pTextObj->getSdrModelFromSdrObject().GetDrawOutliner(pTextObj);
    tools::Rectangle aTextRect;
    pTextObj->TakeTextRect(rOutliner, aTextRect, false, nullptr);

    const EditEngine& rEditEngine = rOutliner.GetEditEngine();
    for (sal_Int32 nPara = 0; nPara < rEditEngine.GetParagraphCount(); ++nPara)
    {
        for (const EFieldInfo& rFieldInfo : rEditEngine.GetFieldInfo(nPara))
        {
            const SvxFieldData* pField
                = rFieldInfo.pFieldItem ? rFieldInfo.pFieldItem->GetField() : nullptr;
            const auto* pURLField = dynamic_cast<const SvxURLField*>(pField);
            if (!pURLField)
                continue;

            // The field occupies a single (dummy) character in the text, map its
            // bounds from text-relative to page coordinates and convert to twips.
            tools::Rectangle aCharRect = rEditEngine.GetCharacterBounds(rFieldInfo.aPosition);
            aCharRect.Move(aTextRect.Left(), aTextRect.Top());
            auto aRect = o3tl::convert(aCharRect, o3tl::Length::mm100, o3tl::Length::twip);

            auto aShape = rJsonWriter.startStruct();
            {
                auto aBounds = rJsonWriter.startNode("bounds");
                rJsonWriter.put("x", aRect.Left());
                rJsonWriter.put("y", aRect.Top());
                rJsonWriter.put("width", aRect.GetWidth());
                rJsonWriter.put("height", aRect.GetHeight());
            }
            auto aInteraction = rJsonWriter.startNode("clickAction");
            rJsonWriter.put("action", "document");
            rJsonWriter.put("document", pURLField->GetURL());
        }
    }

    rOutliner.Clear();
}

OUString SdXImpressDocument::getOrCreateAnimatedGifUrl(const SdrGrafObj& rGraphicObject) const
{
    if (!mpAnimatedGifTempFiles)
        mpAnimatedGifTempFiles = std::make_unique<avmedia::AnimatedGifTempFiles>();
    return mpAnimatedGifTempFiles->getOrCreate(rGraphicObject.GetUniqueID(),
                                               rGraphicObject.GetGraphic());
}

OUString SdXImpressDocument::getOrCreateSoundUrl(const OUString& rPackageUrl,
                                                  OUString& rMimeType) const
{
    // Every use of the same package sound shares one file.
    auto it = maSoundCache.find(rPackageUrl);
    if (it != maSoundCache.end() && it->second.mpTempFile)
    {
        rMimeType = it->second.maMimeType;
        return it->second.maUrl;
    }

    ::comphelper::LifecycleProxy aProxy;
    uno::Reference<io::XInputStream> xStream;
    OUString aMimeType;
    try
    {
        uno::Reference<embed::XStorage> const xStorage(mpDoc->GetDocumentStorage());
        if (!xStorage.is())
            return OUString();
        uno::Reference<io::XStream> const xPackageStream(
            ::comphelper::OStorageHelper::GetStreamAtPackageURL(
                xStorage, rPackageUrl, embed::ElementModes::READ, aProxy));
        if (!xPackageStream.is())
            return OUString();
        xStream = xPackageStream->getInputStream();
        uno::Reference<beans::XPropertySet> const xStreamProps(xPackageStream, uno::UNO_QUERY);
        if (xStreamProps.is())
            xStreamProps->getPropertyValue(u"MediaType"_ustr) >>= aMimeType;
    }
    catch (const uno::Exception&)
    {
        TOOLS_INFO_EXCEPTION("sd", "reading the click action sound " << rPackageUrl);
        return OUString();
    }
    if (!xStream.is())
        return OUString();

    OUString aExtension;
    const sal_Int32 nLastDot = rPackageUrl.lastIndexOf('.');
    if (nLastDot > rPackageUrl.lastIndexOf('/') && nLastDot + 1 < rPackageUrl.getLength())
        aExtension = rPackageUrl.copy(nLastDot);

    OUString aTempFileUrl;
    if (!avmedia::CreateMediaTempFile(xStream, aTempFileUrl, aExtension))
        return OUString();

    SoundTempFile aEntry;
    aEntry.maMimeType = aMimeType;
    aEntry.maUrl = aTempFileUrl;
    aEntry.mpTempFile = std::make_shared<avmedia::MediaTempFile>(aTempFileUrl);
    maSoundCache[rPackageUrl] = std::move(aEntry);
    rMimeType = aMimeType;
    return aTempFileUrl;
}

namespace
{
// The videos of rPage, without its background video when bWithBackgroundVideo is false.
void writeVideos(::tools::JsonWriter& rJsonWriter, SdPage& rPage, std::string_view aName,
                 bool bWithBackgroundVideo = true)
{
    auto aVideoList = rJsonWriter.startArray(aName);
    SdrObjListIter aIterator(&rPage, SdrIterMode::DeepWithGroups);
    while (aIterator.IsMore())
    {
        auto* pObject = aIterator.Next();
        if (pObject->GetObjIdentifier() == SdrObjKind::Media
            && (bWithBackgroundVideo || !rPage.IsBackgroundVideo(*pObject)))
        {
            auto aVideosNode = rJsonWriter.startStruct();
            auto* pMediaObject = static_cast<SdrMediaObj*>(pObject);
            auto const& rRectangle = pMediaObject->GetLogicRect();
            auto aRectangle = o3tl::convert(rRectangle, o3tl::Length::mm100, o3tl::Length::twip);
            rJsonWriter.put("id", pMediaObject->GetUniqueID());
            rJsonWriter.put("url", pMediaObject->getTempURL());
            const avmedia::MediaItem& rMediaItem = pMediaObject->getMediaProperties();
            rJsonWriter.put("loop", rMediaItem.isLoop());
            rJsonWriter.put("mute", rMediaItem.isMute());
            rJsonWriter.put("hasPoster", !rMediaItem.getGraphic().IsNone());
            rJsonWriter.put("x", aRectangle.Left());
            rJsonWriter.put("y", aRectangle.Top());
            rJsonWriter.put("width", aRectangle.GetWidth());
            rJsonWriter.put("height", aRectangle.GetHeight());
        }
    }
}
}

std::string SdXImpressDocument::getPresentationInfo(bool bAllyState) const
{
    ::tools::JsonWriter aJsonWriter;

    // The largest page this document shows, in 1/100 mm while the slides below fill it in. A
    // hidden page stays out of it, which keeps out the canvas page, a large square board
    // carrying a preview of every other page.
    Size aDocSize;

    try
    {
        rtl::Reference<SdDrawPagesAccess> xDrawPages = const_cast<SdXImpressDocument*>(this)->getSdDrawPages();

        sd::PresentationSettings const& rSettings = mpDoc->getPresentationSettings();

        const bool bIsEndless = rSettings.mbEndless;
        aJsonWriter.put("isEndless", bIsEndless);

        if (bIsEndless) {
            const sal_Int32 nPauseTimeout = rSettings.mnPauseTimeout;
            aJsonWriter.put("loopAndRepeatDuration", nPauseTimeout);
        }

        // Section data for COOL slide panel
        {
            sd::SlideSectionManager& rSectionMgr = mpDoc->GetSectionManager();
            if (rSectionMgr.GetSectionCount() > 0)
                rSectionMgr.WriteSectionsJson(aJsonWriter, "sections");
        }

        auto aSlideList = aJsonWriter.startArray("slides");
        sal_Int32 nSlideCount = xDrawPages->getCount();
        for (sal_Int32 i = 0; i < nSlideCount; ++i)
        {
            SdGenericDrawPage* pSlide(xDrawPages->getSdDrawPageByIndex(i));
            SdPage* pPage = SdPage::getImplementation(pSlide);
            if (!pPage)
            {
                SAL_WARN("sd", "slide: " << i << " is disposed, skipping");
                continue;
            }

            bool bIsVisible = true; // default visible
            pSlide->getPropertyValue(u"Visible"_ustr) >>= bIsVisible;

            if (!bIsVisible)
            {
                auto aSlideNode = aJsonWriter.startStruct();
                std::string sSlideHash = GetInterfaceHash(cppu::getXWeak(pSlide));
                aJsonWriter.put("hash", sSlideHash);
                aJsonWriter.put("index", i);
                aJsonWriter.put("hidden", true);
                aJsonWriter.put("part", pPage->GetGuid().getString());
                aJsonWriter.put("guid", pPage->GetGuid().getOUString());
                aJsonWriter.put("name", pPage->GetRealName());
            }
            else
            {
                auto aSlideNode = aJsonWriter.startStruct();
                std::string sSlideHash = GetInterfaceHash(cppu::getXWeak(pSlide));
                aJsonWriter.put("hash", sSlideHash);
                aJsonWriter.put("index", i);
                aJsonWriter.put("part", pPage->GetGuid().getString());
                aJsonWriter.put("guid", pPage->GetGuid().getOUString());

                aJsonWriter.put("name", pPage->GetRealName());

                const Size aSlizeSize = const_cast<SdXImpressDocument*>(this)->getPartSize(i);
                aJsonWriter.put("slideWidth", aSlizeSize.getWidth());
                aJsonWriter.put("slideHeight", aSlizeSize.getHeight());

                // Each side counts one unit more than the page bounds, the same way the size
                // reported for this slide does.
                aDocSize.setWidth(std::max(aDocSize.getWidth(), pPage->GetWidth() + 1));
                aDocSize.setHeight(std::max(aDocSize.getHeight(), pPage->GetHeight() + 1));

                if (bAllyState)
                {
                    OUStringBuffer aHtml;
                    SdrOutliner* pOutliner = mpDoc->GetInternalOutliner();
                    if (pOutliner)
                    {
                        SdHTMLFilter::ExportPage(pOutliner, pPage, aHtml);
                        aJsonWriter.put("a11y", aHtml.makeStringAndClear());
                        pOutliner->Clear();
                    }
                }

                bool bIsDrawPageEmpty = pSlide->getCount() == 0;
                aJsonWriter.put("empty", bIsDrawPageEmpty);

                // Notes
                SdPage* pNotesPage = mpDoc->GetSdPage((pPage->GetPageNum() - 1) >> 1, PageKind::Notes);
                if (pNotesPage)
                {
                    SdrObject* pItObj = nullptr;
                    SdrObject* pNotes = pNotesPage->GetPresObj(PresObjKind::Notes);

                    if (!pNotes)
                    {
                        for (size_t nNote = 0; nNote < pNotesPage->GetObjCount(); nNote++)
                        {
                            pItObj = pNotesPage->GetObj(nNote);

                            if (pItObj && pItObj->HasText() &&
                                (pItObj->GetObjIdentifier() == SdrObjKind::Text
                                 || pItObj->GetObjIdentifier() == SdrObjKind::TitleText
                                 || pItObj->GetObjIdentifier() == SdrObjKind::OutlineText))
                            {
                                pNotes = pItObj;
                                break;
                            }
                        }
                    }

                    if (pNotes)
                    {
                        OutlinerParaObject* pPara = pNotes->GetOutlinerParaObject();
                        if (pPara)
                        {
                            const EditTextObject& rText = pPara->GetTextObject();
                            aJsonWriter.put("notes", rText.GetText(LINEEND_LF));

                            OUStringBuffer aNotesHtml;
                            SdrOutliner* pNotesOutliner = mpDoc->GetInternalOutliner();
                            if (pNotesOutliner)
                            {
                                SdHTMLFilter::ExportTextObject(pNotesOutliner, pPara, aNotesHtml);
                                aJsonWriter.put("notesHtml", aNotesHtml.makeStringAndClear());
                                pNotesOutliner->Clear();
                            }
                        }
                    }
                }

                SdMasterPage* pMasterPage = nullptr;
                SdrPage* pVisibleMasterPage = nullptr;
                SdDrawPage* pMasterPageTarget(dynamic_cast<SdDrawPage*>(pSlide));
                if (pMasterPageTarget)
                {
                    pMasterPage = pMasterPageTarget->getSdMasterPage();
                    if (pMasterPage)
                    {
                        std::string sMPHash = GetInterfaceHash(cppu::getXWeak(pMasterPage));
                        aJsonWriter.put("masterPage", sMPHash);

                        bool bBackgroundObjectsVisibility = true; // default visible
                        pSlide->getPropertyValue(u"IsBackgroundObjectsVisible"_ustr) >>= bBackgroundObjectsVisibility;
                        aJsonWriter.put("masterPageObjectsVisibility", bBackgroundObjectsVisibility);
                        if (bBackgroundObjectsVisibility)
                            pVisibleMasterPage = pMasterPage->GetSdrPage();
                    }
                }

                bool bBackgroundVisibility = true; // default visible
                pSlide->getPropertyValue(u"IsBackgroundVisible"_ustr)  >>= bBackgroundVisibility;
                SlideBackgroundInfo aSlideBackgroundInfo(pSlide, static_cast<SvxDrawPage*>(pMasterPage));
                // The slide's own background shows even while the master background is hidden.
                if (aSlideBackgroundInfo.hasBackground()
                    && (bBackgroundVisibility || aSlideBackgroundInfo.slideHasOwnBackground()))
                {
                    auto aBackgroundNode = aJsonWriter.startNode("background");
                    aJsonWriter.put("isCustom", aSlideBackgroundInfo.slideHasOwnBackground());
                    if (aSlideBackgroundInfo.isSolidColor())
                    {
                        aJsonWriter.put("fillColor", aSlideBackgroundInfo.getFillColorAsRGBA());
                    }
                }

                writeVideos(aJsonWriter, *pPage, "videos");
                // A background of the slide's own shows in place of the background video of the
                // master page.
                if (pVisibleMasterPage)
                    writeVideos(aJsonWriter, static_cast<SdPage&>(*pVisibleMasterPage),
                                "masterVideos", !pPage->HasOwnBackground());

                {
                    auto aGifList = aJsonWriter.startArray("gifs");
                    SdrObjListIter aIterator(pPage, SdrIterMode::DeepWithGroups);
                    while (aIterator.IsMore())
                    {
                        auto* pObject = aIterator.Next();
                        auto* pGraphicObject = dynamic_cast<SdrGrafObj*>(pObject);
                        if (!pGraphicObject)
                            continue;

                        const OUString aUrl = getOrCreateAnimatedGifUrl(*pGraphicObject);
                        if (aUrl.isEmpty())
                            continue;

                        auto aGifNode = aJsonWriter.startStruct();
                        auto const& rRectangle = pGraphicObject->GetSnapRect();
                        auto aRectangle = o3tl::convert(rRectangle, o3tl::Length::mm100, o3tl::Length::twip);
                        aJsonWriter.put("id", static_cast<sal_Int64>(pGraphicObject->GetUniqueID()));
                        aJsonWriter.put("url", aUrl);
                        // The checksum changes when the image behind the shape is
                        // replaced, so the client can tell a new image from a move.
                        aJsonWriter.put(
                            "checksum",
                            static_cast<sal_Int64>(pGraphicObject->GetGraphic().GetChecksum()));
                        aJsonWriter.put("mimeType", "image/gif");
                        aJsonWriter.put("x", aRectangle.Left());
                        aJsonWriter.put("y", aRectangle.Top());
                        aJsonWriter.put("width", aRectangle.GetWidth());
                        aJsonWriter.put("height", aRectangle.GetHeight());

                        const GraphicAttr aGraphicAttr
                            = pGraphicObject->GetGraphicAttr(SdrGrafObjTransformsAttrs::MIRROR);
                        if (aGraphicAttr.IsMirrored())
                            aJsonWriter.put("mirror",
                                            static_cast<sal_Int32>(aGraphicAttr.GetMirrorFlags()));
                    }
                }

                uno::Reference<drawing::XShapes> const xShapes(cppu::getXWeak(pSlide), uno::UNO_QUERY_THROW);
                if (xShapes.is())
                {
                    auto aInteractions = aJsonWriter.startArray("interactions");
                    auto count = xShapes->getCount();
                    for (auto j = 0; j < count; j++)
                    {
                        auto xShape = xShapes->getShapeByIndex(j);
                        if (!xShape.is())
                        {
                            continue;
                        }

                        getShapeClickAction(xShape, aJsonWriter);
                        getTextHyperlinkInteractions(xShape, aJsonWriter);
                    }
                }

                sal_Int32 nTransitionType = 0;
                pSlide->getPropertyValue(u"TransitionType"_ustr) >>= nTransitionType;

                if (nTransitionType != 0)
                {
                    auto iterator = constTransitionTypeToString.find(nTransitionType);

                    if (iterator != constTransitionTypeToString.end())
                    {
                        aJsonWriter.put("transitionType", iterator->second);

                        sal_Int32 nTransitionSubtype = 0;
                        pSlide->getPropertyValue(u"TransitionSubtype"_ustr) >>= nTransitionSubtype;

                        if (nTransitionSubtype != animations::TransitionSubType::DEFAULT)
                        {
                            auto iteratorSubType = constTransitionSubTypeToString.find(nTransitionSubtype);
                            if (iteratorSubType != constTransitionSubTypeToString.end())
                                aJsonWriter.put("transitionSubtype", iteratorSubType->second);
                            else
                                SAL_WARN("sd", "Transition sub-type unknown: " << nTransitionSubtype);
                        }

                        if (bAllyState)
                        {
                            const TransitionPresetList& rList = TransitionPreset::getTransitionPresetList();
                            auto aTransition = std::find_if(rList.begin(), rList.end(),
                                                            [nTransitionType,
                                                             nTransitionSubtype](const TransitionPresetPtr& rxPreset) {
                                                                return (rxPreset->getTransition() == nTransitionType)
                                                                    && (rxPreset->getSubtype() == nTransitionSubtype);
                                                            });

                            if (aTransition != rList.end())
                            {
                                aJsonWriter.put("transitionLabel", (*aTransition)->getSetLabel());
                            }
                        }

                        bool nTransitionDirection = false;
                        pSlide->getPropertyValue(u"TransitionDirection"_ustr) >>= nTransitionDirection;
                        aJsonWriter.put("transitionDirection", nTransitionDirection);

                        // fade color
                        if ((nTransitionType == TransitionType::FADE)
                                && ((nTransitionSubtype == TransitionSubType::FADETOCOLOR)
                                    || (nTransitionSubtype == TransitionSubType::FADEFROMCOLOR)
                                    || (nTransitionSubtype == TransitionSubType::FADEOVERCOLOR)))
                        {
                            sal_Int32 nFadeColor = 0;
                            pSlide->getPropertyValue(u"TransitionFadeColor"_ustr) >>= nFadeColor;
                            OUStringBuffer sTmpBuf;
                            ::sax::Converter::convertColor(sTmpBuf, nFadeColor);
                            aJsonWriter.put("transitionFadeColor", sTmpBuf.makeStringAndClear());
                        }
                    }

                    double nTransitionDuration(0.0);
                    if( pSlide->getPropertySetInfo()->hasPropertyByName( u"TransitionDuration"_ustr ) &&
                        (pSlide->getPropertyValue( u"TransitionDuration"_ustr ) >>= nTransitionDuration ) && nTransitionDuration != 0.0 )
                    {
                        // convert transitionDuration time to ms
                        aJsonWriter.put("transitionDuration", nTransitionDuration * 1000);
                    }
                }

                // The sound that starts with the slide. The slideshow plays a sound from inside the
                // document, as a copy in a file of its own.
                if (pPage->IsStopSound())
                    aJsonWriter.put("stopSound", true);
                else if (pPage->IsSoundOn() && pPage->GetSoundLink().isEmbedded())
                {
                    OUString aMimeType;
                    const OUString aUrl = getOrCreateSoundUrl(pPage->GetSoundFile(), aMimeType);
                    if (!aUrl.isEmpty())
                    {
                        if (aMimeType.isEmpty())
                            aMimeType = comphelper::GuessMediaMimeType(aUrl);
                        auto aSoundNode = aJsonWriter.startNode("transitionSound");
                        // The copy has an id, so it can be served in place of the file URL.
                        aJsonWriter.put("id", "transitionsound" + sSlideHash);
                        aJsonWriter.put("url", aUrl);
                        if (!aMimeType.isEmpty())
                            aJsonWriter.put("mimeType", aMimeType);
                        aJsonWriter.put("loop", pPage->IsLoopSound());
                    }
                }

                sal_Int32 nChange(0);
                if( pSlide->getPropertySetInfo()->hasPropertyByName( u"Change"_ustr ) &&
                        (pSlide->getPropertyValue( u"Change"_ustr ) >>= nChange ) && nChange == 1 )
                {
                    double fSlideDuration(0);
                    if( pSlide->getPropertySetInfo()->hasPropertyByName( u"HighResDuration"_ustr ) &&
                            (pSlide->getPropertyValue( u"HighResDuration"_ustr ) >>= fSlideDuration) )
                    {
                        // convert slide duration time to ms
                        aJsonWriter.put("nextSlideDuration", fSlideDuration * 1000);
                    }
                }


                AnimationsExporter aAnimationExporter(aJsonWriter, pSlide, bAllyState);
                if (aAnimationExporter.hasEffects())
                {
                    {
                        auto aAnimationsNode = aJsonWriter.startNode("animations");
                        aAnimationExporter.exportAnimations();
                    }
                    aAnimationExporter.exportTriggers();
                }
            }
        }
    }
    catch (cpo::uno::Exception& )
    {
        TOOLS_WARN_EXCEPTION("sd", "SdXImpressDocument::getSlideShowInfo ... maybe some property can't be retrieved");
    }

    // The slides array closes with the block above, so the size goes in here, in twips. A
    // document whose pages are all hidden leaves the size empty, and then the page the view
    // has on screen answers for the document.
    if (aDocSize.IsEmpty())
        aDocSize = const_cast<SdXImpressDocument*>(this)->getDocumentSize();
    else
        aDocSize = o3tl::convert(aDocSize, o3tl::Length::mm100, o3tl::Length::twip);
    aJsonWriter.put("docWidth", aDocSize.getWidth());
    aJsonWriter.put("docHeight", aDocSize.getHeight());

    return aJsonWriter.finishAndGetAsStdString();
}

namespace
{
bool isRequestedSlideValid(SdDrawDocument* mpDoc, sal_Int32 nSlideNumber, const std::string& slideHash)
{
    try
    {
        SdXImpressDocument* pDoc = mpDoc->getUnoModel();
        rtl::Reference<SdDrawPagesAccess> xDrawPages = pDoc->getSdDrawPages();
        SdGenericDrawPage* pSlide(xDrawPages->getSdDrawPageByIndex(nSlideNumber));
        if (pSlide)
        {
            return slideHash == GetInterfaceHash(cppu::getXWeak(pSlide));
        }
    }
    catch (cpo::uno::Exception&)
    {
        TOOLS_WARN_EXCEPTION( "sd", "SdXImpressDocument::createKitSlideRenderer: failed" );
    }
    return false;
}
}

bool SdXImpressDocument::createSlideRenderer(
    const OString& rSlideHash,
    sal_Int32 nSlideNumber, sal_Int32& nViewWidth, sal_Int32& nViewHeight,
    bool bRenderBackground, bool bRenderMasterPage)
{
    std::string sSlideHash(rSlideHash);
    if (!isRequestedSlideValid(mpDoc, nSlideNumber, sSlideHash))
        return false;

    SdPage* pPage = mpDoc->GetSdPage(sal_uInt16(nSlideNumber), PageKind::Standard);
    if (!pPage)
        return false;

    mpSlideshowLayerRenderer.reset(new SlideshowLayerRenderer(*pPage, rSlideHash, bRenderBackground, bRenderMasterPage));
    Size aDesiredSize(nViewWidth, nViewHeight);
    Size aCalculatedSize = mpSlideshowLayerRenderer->calculateAndSetSizePixel(aDesiredSize);
    nViewWidth = aCalculatedSize.Width();
    nViewHeight = aCalculatedSize.Height();
    return true;
}

bool SdXImpressDocument::renderNextSlideLayer(unsigned char* pBuffer, bool& bIsBitmapLayer, double& rScale, std::string& rJsonMsg)
{
    bool bDone = true;

    if (!mpSlideshowLayerRenderer)
        return bDone;

    bool bOK = mpSlideshowLayerRenderer->render(pBuffer, bIsBitmapLayer, rScale, rJsonMsg);

    if (bOK)
    {
        bDone = false;
    }

    return bDone;
}

bool SdXImpressDocument::getSlideLinks(tools::JsonWriter& rJsonWriter)
{
    if (!mpDoc)
        return false;

    mpDoc->GetSlideLinkManager().WriteLinks(rJsonWriter);
    return true;
}

sal_Int32 SdXImpressDocument::refreshSlideLink(
    const OUString& rUnit, const OUString& rId, const OUString& rSourceName,
    const OUString& rFileUrl, const OUString& rLastModifiedTime, const OUString& rName,
    std::vector<OString>* pNotUpdated, bool bKeepUnits, const std::vector<OUString>& rKeepSlides)
{
    const std::optional<sd::SlideLinkKind> oKind = sd::ParseSlideLinkKind(rUnit);
    if (!mpDoc || !oKind)
        return -1;

    return mpDoc->GetSlideLinkManager().Refresh(*oKind, rId, rSourceName, rFileUrl,
                                                rLastModifiedTime, rName, pNotUpdated, bKeepUnits,
                                                rKeepSlides);
}

sal_Int32 SdXImpressDocument::refreshSlideLinks(const OUString& rSourceName,
                                                const OUString& rFileUrl,
                                                const OUString& rLastModifiedTime,
                                                std::vector<OString>* pNotUpdated, bool bKeepUnits,
                                                const std::vector<OUString>& rKeepSlides)
{
    if (!mpDoc)
        return -1;

    return mpDoc->GetSlideLinkManager().RefreshSource(rSourceName, rFileUrl, rLastModifiedTime,
                                                      pNotUpdated, bKeepUnits, rKeepSlides);
}

bool SdXImpressDocument::breakSlideLink(const OUString& rUnit, const OUString& rId, bool bDeep)
{
    const std::optional<sd::SlideLinkKind> oKind = sd::ParseSlideLinkKind(rUnit);
    if (!mpDoc || !oKind)
        return false;

    return mpDoc->GetSlideLinkManager().Break(*oKind, rId, bDeep);
}

bool SdXImpressDocument::addSlideLinkSource(const OUString& rSourceName, const OUString& rName)
{
    return mpDoc && mpDoc->GetSlideLinkManager().AddSource(rSourceName, rName);
}

bool SdXImpressDocument::removeSlideLinkSource(const OUString& rSourceName)
{
    return mpDoc && mpDoc->GetSlideLinkManager().RemoveSource(rSourceName);
}

namespace
{
/// Names the standard pages the given indices ask for, by the name each carries in the
/// document. An empty list names every page, which is what an insert of a whole deck and a
/// write of a whole document both ask for. False when an index names no page of it, or when
/// the document holds no page at all.
bool collectPageNames(SdDrawDocument& rDoc, const std::vector<sal_Int32>& rPages,
                      std::vector<OUString>& rNames)
{
    const sal_uInt16 nPageCount = rDoc.GetSdPageCount(PageKind::Standard);
    if (rPages.empty())
    {
        for (sal_uInt16 nPage = 0; nPage < nPageCount; ++nPage)
            rNames.push_back(rDoc.GetSdPage(nPage, PageKind::Standard)->GetName());
    }
    else
    {
        for (const sal_Int32 nPage : rPages)
        {
            if (nPage < 0 || nPage >= static_cast<sal_Int32>(nPageCount))
                return false;

            rNames.push_back(
                rDoc.GetSdPage(static_cast<sal_uInt16>(nPage), PageKind::Standard)->GetName());
        }
    }

    return !rNames.empty();
}
} // namespace

bool SdXImpressDocument::insertPagesFromFile(const OUString& rFileUrl, const OString& rJsonOptions)
{
    if (!mpDoc || rFileUrl.isEmpty())
        return false;

    sal_Int32 nAt = -1;
    bool bLink = false;
    OUString aSourceName;
    OUString aLastModifiedTime;
    OUString aAs;
    OUString aSourceId;
    OUString aSourceUnitName;
    std::vector<sal_Int32> aPages;
    std::vector<sal_Int32> aSourcePositions;
    try
    {
        std::stringstream aStream((std::string(rJsonOptions)));
        boost::property_tree::ptree aTree;
        boost::property_tree::read_json(aStream, aTree);
        nAt = aTree.get<sal_Int32>("at", -1);
        bLink = aTree.get<bool>("link", false);
        aSourceName = OStringToOUString(aTree.get<std::string>("source", ""),
                                        RTL_TEXTENCODING_UTF8);
        aLastModifiedTime = OStringToOUString(aTree.get<std::string>("lastModifiedTime", ""),
                                              RTL_TEXTENCODING_UTF8);
        aAs = OStringToOUString(aTree.get<std::string>("as", "slides"), RTL_TEXTENCODING_UTF8);
        aSourceId = OStringToOUString(aTree.get<std::string>("sourceId", ""),
                                      RTL_TEXTENCODING_UTF8);
        aSourceUnitName = OStringToOUString(aTree.get<std::string>("sourceName", ""),
                                            RTL_TEXTENCODING_UTF8);
        if (auto oPages = aTree.get_child_optional("slides"))
        {
            for (const auto& rPage : *oPages)
                aPages.push_back(rPage.second.get_value<sal_Int32>());
        }
        if (auto oPositions = aTree.get_child_optional("sourcePositions"))
        {
            for (const auto& rPosition : *oPositions)
            {
                const sal_Int32 nPosition = rPosition.second.get_value<sal_Int32>();
                if (nPosition < 1)
                    return false;

                aSourcePositions.push_back(nPosition);
            }
        }
    }
    catch (const boost::property_tree::ptree_error&)
    {
        return false;
    }

    // A link names the source document by the persistent link of that document, any text the
    // storage resolves to it, so an insert that asks for links needs one to record.
    if (bLink && aSourceName.isEmpty())
        return false;

    // The pages of a source section go in as a section of their own. A linked section holds a
    // copy of the slides of its source section, each read by the identifier of its source slide,
    // so its pages are linked to no position.
    const bool bSection = aAs == "section";
    const bool bPresentation = aAs == "presentation";
    if (!bSection && !bPresentation && aAs != "slides")
        return false;
    if (bSection
        && (!aSourcePositions.empty() || sd::SlideLink::NormaliseGuid(aSourceId).isEmpty()
            || !sd::SlideLink::IsReadableSourceString(aSourceUnitName)
            || !sd::SlideLink::IsReadableSourceString(aLastModifiedTime)))
        return false;

    // A whole presentation is every page of the file in the sections of the file, so it names
    // no pages, no positions and no unit of the source. "sourceName" is the name of the source
    // document.
    if (bPresentation
        && (!aPages.empty() || !aSourcePositions.empty() || !aSourceId.isEmpty()
            || !sd::SlideLink::IsReadableSourceString(aSourceUnitName)
            || !sd::SlideLink::IsReadableSourceString(aLastModifiedTime)))
        return false;

    // A file that cannot be read inserts nothing, with no dialog about it.
    SdDrawDocument* pSource = mpDoc->OpenBookmarkDoc(rFileUrl, /*bNoDialogs=*/true);
    if (!pSource)
        return false;

    comphelper::ScopeGuard aCloseSource([this] { mpDoc->CloseBookmarkDoc(); });

    std::vector<OUString> aBookmarkList;
    if (!collectPageNames(*pSource, aPages, aBookmarkList))
        return false;

    // The standard page of slide S sits at page position 2*S+1; a position past the last page
    // appends at the end.
    sal_uInt16 nInsertPos = 0xFFFF;
    if (nAt >= 0 && nAt < mpDoc->GetSdPageCount(PageKind::Standard))
        nInsertPos = static_cast<sal_uInt16>(2 * nAt + 1);
    const sal_uInt16 nFirstSlide = nInsertPos == 0xFFFF
                                       ? mpDoc->GetSdPageCount(PageKind::Standard)
                                       : static_cast<sal_uInt16>(nAt);

    // The slides, their links and their section are one undo step.
    SfxUndoManager* pUndoManager = mpDoc->beginUndoAction();
    comphelper::ScopeGuard aLeaveUndo([this, pUndoManager]
                                      { mpDoc->endUndoAction(/*bUndo=*/false, pUndoManager); });

    // The pages go in one by one, and the links are announced once they are all in place.
    const sd::SlideLinkManager::HoldAnnouncement aHold(mpDoc->GetSlideLinkManager());

    const sal_Int32 nInsertedCount
        = sd::SlideLink::InsertPages(*mpDoc, *pSource, aBookmarkList,
                                     InsertBookmarkOptions::ForSlideImport(),
                                     nInsertPos);
    if (nInsertedCount < 0)
        return false;

    // The slides stay in when they cannot be linked, as pages of this document alone.
    sd::SlideLinkManager& rLinks = mpDoc->GetSlideLinkManager();
    if (bLink
        && !rLinks.LinkInsertedPages(*pSource, aBookmarkList, nFirstSlide, nInsertedCount,
                                     aSourcePositions, aSourceName, aLastModifiedTime))
        SAL_WARN("sd", "the inserted slides could not be linked to their source");

    if (bSection)
    {
        // The slides stay in when the section cannot be added, as pages linked one by one.
        bool bAdded = false;
        if (bLink)
            bAdded = rLinks.LinkInsertedSection(nFirstSlide, nInsertedCount,
                                                { aSourceId, aSourceUnitName }, aSourceName,
                                                aLastModifiedTime);
        else
            bAdded = mpDoc->GetSectionManager().AddInsertedSection(
                nFirstSlide, nInsertedCount,
                aSourceUnitName.isEmpty() ? SdResId(STR_DEFAULT_SLIDE_SECTION_NAME)
                                          : aSourceUnitName);
        SAL_WARN_IF(!bAdded, "sd", "the inserted slides could not be added as a section");
    }

    if (bPresentation)
    {
        // The slides stay in when the sections cannot be added, as pages linked one by one.
        bool bAdded = false;
        if (bLink)
            bAdded
                = rLinks.LinkInsertedPresentation(*pSource, nFirstSlide, nInsertedCount,
                                                  aSourceUnitName, aSourceName, aLastModifiedTime);
        else
        {
            // The sections of the file go over the pages read from it, which are every page of
            // the file when all of them went in.
            const std::vector<sd::SlideSectionRun> aRuns
                = pSource->GetSectionManager().GetSlideRuns(aSourceUnitName);
            bAdded = !mpDoc->GetSectionManager()
                          .AddInsertedSections(nFirstSlide, nInsertedCount, aRuns)
                          .empty();
        }
        SAL_WARN_IF(!bAdded, "sd",
                    "the inserted slides could not be added as the sections of a presentation");
    }

    return true;
}

sal_Int32 SdXImpressDocument::getSlideIndexOfGuid(const OUString& rGuid)
{
    if (!mpDoc)
        return -1;

    return sd::SlideLink::GetPageIndex(*mpDoc, rGuid);
}

bool SdXImpressDocument::exportPages(const std::vector<sal_Int32>& rPages, const OUString& rFileUrl)
{
    if (!mpDoc || !mpDocShell || rFileUrl.isEmpty())
        return false;

    // The pages are named to the copy below the way an insert from a file names them, by the
    // name each page carries in this document.
    std::vector<OUString> aPageNames;
    if (!collectPageNames(*mpDoc, rPages, aPageNames))
        return false;

    // A copy of a slide holds the content hash the slide holds, so every slide gets its hash
    // before the copies are made.
    sd::UpdateSlideContentHashes(*mpDoc, /*bOnlyMissing=*/true);

    // The pages go into a presentation of their own, which starts out with the one page a new
    // document holds and loses it once the pages of this one are in.
    rtl::Reference<::sd::DrawDocShell> xShell(
        new ::sd::DrawDocShell(SfxObjectCreateMode::STANDARD, false, mpDoc->GetDocumentType()));
    SfxObjectShellLock xLock(xShell.get());
    xShell->DoInitNew(SfxNewDocumentMacros::Disallow);
    // The shell serves this one write and is closed again whichever way the function ends.
    comphelper::ScopeGuard aCloseShell([&xShell] { xShell->DoClose(); });

    SdDrawDocument* pTarget = xShell->GetDoc();
    if (!pTarget)
        return false;

    pTarget->CreateFirstPages();
    pTarget->StopWorkStartupDelay();

    // The pages travel with the design they carry here, and they keep the name that design
    // holds in this presentation. The master page the new document starts with is named
    // "Default", as most designs are, so it is moved to a name that neither presentation uses
    // and leaves the name to the design that arrives.
    if (SdPage* pStockMaster = pTarget->GetMasterSdPage(0, PageKind::Standard))
    {
        const OUString aStockName
            = SdDrawDocument::GetBaseLayoutName(pStockMaster->GetLayoutName());
        pTarget->RenameLayoutTemplate(
            pStockMaster->GetLayoutName(),
            SdDrawDocument::GetUnusedLayoutName(
                *pTarget, mpDoc, {}, SdDrawDocument::GenerateNewLayoutName(aStockName)));
    }

    const sal_uInt16 nPagesBefore = pTarget->GetSdPageCount(PageKind::Standard);
    InsertBookmarkOptions aOptions = InsertBookmarkOptions::ForSlideImport();
    if (!pTarget->InsertFileAsPage(aPageNames, /*pExchangeList=*/nullptr, aOptions,
                                   /*nInsertPos=*/0xFFFF, mpDocShell, /*oScaleObjects=*/true))
        return false;

    // The pages a new document starts with sit before the ones that were inserted, and the
    // written presentation holds the pages that were asked for and no others. A slide is a
    // standard page and the notes page that follows it, so both go: the notes page moves into
    // the place the standard page left.
    for (sal_uInt16 nPage = nPagesBefore; nPage > 0; --nPage)
    {
        const sal_uInt16 nPageNum
            = pTarget->GetSdPage(nPage - 1, PageKind::Standard)->GetPageNum();
        pTarget->RemovePage(nPageNum);
        if (nPageNum < pTarget->GetPageCount())
            pTarget->RemovePage(nPageNum);
    }

    // The master page the new document started with has lost the page that used it.
    pTarget->RemoveUnnecessaryMasterPages(nullptr, false, /*bUndo=*/false);

    const sal_uInt16 nWritten = pTarget->GetSdPageCount(PageKind::Standard);
    if (aPageNames.size() == static_cast<size_t>(nWritten))
    {
        for (sal_uInt16 nPage = 0; nPage < nWritten; ++nPage)
        {
            SdPage* pPage = pTarget->GetSdPage(nPage, PageKind::Standard);
            if (!pPage)
                continue;

            pPage->SetFileName(sd::SlideLink::OriginReference());
            pPage->SetBookmarkName(aPageNames[nPage]);
        }

        // The written presentation carries the sections of the pages it holds, under the
        // identifiers and names they have here, trimmed to the written pages. Each section is
        // written once and starts on the first written page of it, so a page of it written apart
        // from the others falls into the section written before it.
        const sd::SlideSectionManager& rSections = mpDoc->GetSectionManager();
        std::vector<sd::SlideSection> aWrittenSections;
        std::set<sal_Int32> aWrittenSectionIndices;
        for (sal_uInt16 nPage = 0; nPage < nWritten; ++nPage)
        {
            const sal_Int32 nSection
                = rSections.GetSectionIndexForSlide(rPages.empty() ? nPage : rPages[nPage]);
            if (nSection >= 0 && aWrittenSectionIndices.insert(nSection).second)
            {
                sd::SlideSection aSection = rSections.GetSection(nSection);
                aSection.mnStartIndex = nPage;
                aWrittenSections.push_back(std::move(aSection));
            }
        }
        if (!aWrittenSections.empty())
            pTarget->GetSectionManager().RestoreSectionsSnapshot(aWrittenSections);
    }

    try
    {
        uno::Reference<frame::XStorable> xStorable(xShell->GetModel(), uno::UNO_QUERY_THROW);
        xStorable->storeToURL(rFileUrl, {});
    }
    catch (const cpo::uno::Exception&)
    {
        TOOLS_WARN_EXCEPTION("sd", "writing the pages of a presentation out failed");
        return false;
    }

    return true;
}

SdrModel& SdXImpressDocument::getSdrModelFromUnoModel() const
{
    OSL_ENSURE(GetDoc(), "No SdrModel in draw/Impress, should not happen");
    return *GetDoc(); // TTTT should be reference
}

void SdXImpressDocument::dispose()
{
    if( mbDisposed )
        return;

    ::SolarMutexGuard aGuard;

    for (const auto& rKnown : maShapeStyleKeys)
        EndListening(*rKnown.first);
    maShapeStyleKeys.clear();

    if( mpDoc )
    {
        EndListening( *mpDoc );
        mpDoc = nullptr;
    }

    // Drop the extracted animated GIF and sound files so they are removed from the jail.
    mpAnimatedGifTempFiles.reset();
    maSoundCache.clear();

    // Call the base class dispose() before setting the mbDisposed flag
    // to true.  The reason for this is that if close() has not yet been
    // called this is done in SfxBaseModel::dispose().  At the end of
    // that dispose() is called again.  It is important to forward this
    // second dispose() to the base class, too.
    // As a consequence the following code has to be able to be run twice.
    SfxBaseModel::dispose();
    mbDisposed = true;

    rtl::Reference< SdDocLinkTargets > xLinks( mxLinks );
    if( xLinks.is() )
    {
        xLinks->dispose();
        xLinks = nullptr;
    }

    rtl::Reference< SdDrawPagesAccess > xDrawPagesAccess( mxDrawPagesAccess );
    if( xDrawPagesAccess.is() )
    {
        xDrawPagesAccess->dispose();
        xDrawPagesAccess = nullptr;
    }

    rtl::Reference< SdMasterPagesAccess > xMasterPagesAccess( mxMasterPagesAccess );
    if( xDrawPagesAccess.is() )
    {
        xMasterPagesAccess->dispose();
        xMasterPagesAccess = nullptr;
    }

    rtl::Reference< SdLayerManager > xLayerManager( mxLayerManager );
    if( xLayerManager.is() )
    {
        xLayerManager->dispose();
        xLayerManager = nullptr;
    }

    mxDashTable = nullptr;
    mxGradientTable = nullptr;
    mxHatchTable = nullptr;
    mxBitmapTable = nullptr;
    mxTransGradientTable = nullptr;
    mxMarkerTable = nullptr;
    mxDrawingPool = nullptr;
    mpDocShell = nullptr;
}

SdDrawPagesAccess::SdDrawPagesAccess( SdXImpressDocument& rMyModel )  noexcept
:   mpModel( &rMyModel)
{
}

SdDrawPagesAccess::~SdDrawPagesAccess() noexcept
{
}

// XIndexAccess
sal_Int32 SdDrawPagesAccess::getCount()
{
    ::SolarMutexGuard aGuard;

    if( nullptr == mpModel )
        throw lang::DisposedException();

    return mpModel->mpDoc->GetSdPageCount( PageKind::Standard );
}

cpo::uno::Any SdDrawPagesAccess::getByIndex( sal_Int32 Index )
{
    return cpo::uno::Any(getDrawPageByIndex(Index));
}

uno::Reference<drawing::XDrawPage> SdDrawPagesAccess::getDrawPageByIndex( sal_Int32 Index )
{
    return getSdDrawPageByIndex(Index);
}

SdGenericDrawPage* SdDrawPagesAccess::getSdDrawPageByIndex( sal_Int32 Index )
{
    ::SolarMutexGuard aGuard;

    if( nullptr == mpModel )
        throw lang::DisposedException();

    if( (Index < 0) || (Index >= mpModel->mpDoc->GetSdPageCount( PageKind::Standard ) ) )
        throw lang::IndexOutOfBoundsException();

    SdPage* pPage = mpModel->mpDoc->GetSdPage( static_cast<sal_uInt16>(Index), PageKind::Standard );
    if( pPage )
        return dynamic_cast<SdGenericDrawPage*>( pPage->getUnoPage().get() );

    return nullptr;
}

// XNameAccess
cpo::uno::Any SdDrawPagesAccess::getByName( const OUString& aName )
{
    ::SolarMutexGuard aGuard;

    if( nullptr == mpModel )
        throw lang::DisposedException();

    if( !aName.isEmpty() )
    {
        const sal_uInt16 nCount = mpModel->mpDoc->GetSdPageCount( PageKind::Standard );
        sal_uInt16 nPage;
        for( nPage = 0; nPage < nCount; nPage++ )
        {
            SdPage* pPage = mpModel->mpDoc->GetSdPage( nPage, PageKind::Standard );
            if(nullptr == pPage)
                continue;

            if( aName == SdDrawPage::getPageApiName( pPage ) )
            {
                cpo::uno::Any aAny;
                uno::Reference< drawing::XDrawPage > xDrawPage( pPage->getUnoPage() );
                aAny <<= xDrawPage;
                return aAny;
            }
        }
    }

    throw container::NoSuchElementException();
}

cpo::uno::Sequence< OUString > SdDrawPagesAccess::getElementNames()
{
    ::SolarMutexGuard aGuard;

    if( nullptr == mpModel )
        throw lang::DisposedException();

    const sal_uInt16 nCount = mpModel->mpDoc->GetSdPageCount( PageKind::Standard );
    cpo::uno::Sequence< OUString > aNames( nCount );
    OUString* pNames = aNames.getArray();

    sal_uInt16 nPage;
    for( nPage = 0; nPage < nCount; nPage++ )
    {
        SdPage* pPage = mpModel->mpDoc->GetSdPage( nPage, PageKind::Standard );
        *pNames++ = SdDrawPage::getPageApiName( pPage );
    }

    return aNames;
}

bool SdDrawPagesAccess::hasByName( const OUString& aName )
{
    ::SolarMutexGuard aGuard;

    if( nullptr == mpModel )
        throw lang::DisposedException();

    const sal_uInt16 nCount = mpModel->mpDoc->GetSdPageCount( PageKind::Standard );
    sal_uInt16 nPage;
    for( nPage = 0; nPage < nCount; nPage++ )
    {
        SdPage* pPage = mpModel->mpDoc->GetSdPage( nPage, PageKind::Standard );
        if(nullptr == pPage)
            continue;

        if( aName == SdDrawPage::getPageApiName( pPage ) )
            return true;
    }

    return false;
}

// XElementAccess
cpo::uno::Type SdDrawPagesAccess::getElementType()
{
    return cppu::UnoType<drawing::XDrawPage>::get();
}

bool SdDrawPagesAccess::hasElements()
{
    return getCount() > 0;
}

// XDrawPages

/**
 * Creates a new page with model at the specified position.
 * @returns corresponding SdDrawPage
 */
uno::Reference< drawing::XDrawPage > SdDrawPagesAccess::insertNewByIndex( sal_Int32 nIndex )
{
    ::SolarMutexGuard aGuard;
    comphelper::ProfileZone aZone("insertNewByIndex");

    if( nullptr == mpModel )
        throw lang::DisposedException();

    if( mpModel->mpDoc )
    {
        SdPage* pPage = mpModel->InsertSdPage( static_cast<sal_uInt16>(nIndex), false );
        if( pPage )
        {
            uno::Reference< drawing::XDrawPage > xDrawPage( pPage->getUnoPage() );
            return xDrawPage;
        }
    }
    uno::Reference< drawing::XDrawPage > xDrawPage;
    return xDrawPage;
}

/**
 * Removes the specified SdDrawPage from the model and the internal list. It
 * only works, if there is at least one *normal* page in the model after
 * removing this page.
 */
void SdDrawPagesAccess::remove( const uno::Reference< drawing::XDrawPage >& xPage )
{
    ::SolarMutexGuard aGuard;

    if( nullptr == mpModel || mpModel->mpDoc == nullptr )
        throw lang::DisposedException();

    SdDrawDocument& rDoc = *mpModel->mpDoc;

    sal_uInt16 nPageCount = rDoc.GetSdPageCount( PageKind::Standard );
    if( nPageCount > 1 )
    {
        // get pPage from xPage and determine the Id (nPos ) afterwards
        SdDrawPage* pSvxPage = comphelper::getFromUnoTunnel<SdDrawPage>( xPage );
        if( pSvxPage )
        {
            SdPage* pPage = static_cast<SdPage*>(pSvxPage->GetSdrPage());
            // The only slide besides the canvas page stays, see SdDrawDocument::RemovePage().
            const bool bOnlySlideLeft = pPage && rDoc.IsOnlySlideBesidesCanvasPage(*pPage);
            if(pPage && ( pPage->GetPageKind() == PageKind::Standard ) && !bOnlySlideLeft)
            {
                sal_uInt16 nPage = pPage->GetPageNum();

                SdPage* pNotesPage = static_cast< SdPage* >( rDoc.GetPage( nPage+1 ) );

                bool bUndo = rDoc.IsUndoEnabled();
                if( bUndo )
                {
                    // Add undo actions and delete the pages.  The order of adding
                    // the undo actions is important.
                    rDoc.BegUndo( SdResId( STR_UNDO_DELETEPAGES ) );
                    if (pNotesPage)
                    {
                        rDoc.AddUndo(SdrUndoFactory::CreateUndoDeletePage(*pNotesPage));
                    }
                    rDoc.AddUndo(SdrUndoFactory::CreateUndoDeletePage(*pPage));
                }

                rDoc.RemovePage( nPage ); // the page
                if (pNotesPage)
                {
                    rDoc.RemovePage( nPage ); // the notes page
                }

                if( bUndo )
                {
                    rDoc.EndUndo();
                }
            }
        }
    }

    mpModel->SetModified();
}

// XServiceInfo

OUString SdDrawPagesAccess::getImplementationName(  )
{
    return u"SdDrawPagesAccess"_ustr;
}

bool SdDrawPagesAccess::supportsService( const OUString& ServiceName )
{
    return cppu::supportsService(this, ServiceName);
}

cpo::uno::Sequence< OUString > SdDrawPagesAccess::getSupportedServiceNames(  )
{
    return { u"com.sun.star.drawing.DrawPages"_ustr };
}

// XComponent
void SdDrawPagesAccess::dispose(  )
{
    mpModel = nullptr;
}

void SdDrawPagesAccess::addEventListener( const uno::Reference< lang::XEventListener >&  )
{
    OSL_FAIL( "not implemented!" );
}

void SdDrawPagesAccess::removeEventListener( const uno::Reference< lang::XEventListener >&  )
{
    OSL_FAIL( "not implemented!" );
}


SdMasterPagesAccess::SdMasterPagesAccess( SdXImpressDocument& rMyModel ) noexcept
:   mpModel(&rMyModel)
{
}

SdMasterPagesAccess::~SdMasterPagesAccess() noexcept
{
}

// XComponent
void SdMasterPagesAccess::dispose(  )
{
    mpModel = nullptr;
}

void SdMasterPagesAccess::addEventListener( const uno::Reference< lang::XEventListener >&  )
{
    OSL_FAIL( "not implemented!" );
}

void SdMasterPagesAccess::removeEventListener( const uno::Reference< lang::XEventListener >&  )
{
    OSL_FAIL( "not implemented!" );
}

// XIndexAccess
sal_Int32 SdMasterPagesAccess::getCount()
{
    ::SolarMutexGuard aGuard;

    if( nullptr == mpModel->mpDoc )
        throw lang::DisposedException();

    return mpModel->mpDoc->GetMasterSdPageCount(PageKind::Standard);
}

/**
 * Provides a drawing::XDrawPage interface for accessing the Masterpage at the
 * specified position in the model.
 */
cpo::uno::Any SdMasterPagesAccess::getByIndex( sal_Int32 Index )
{
    return cpo::uno::Any(getDrawPageByIndex(Index));
}

Reference<drawing::XDrawPage> SdMasterPagesAccess::getDrawPageByIndex( sal_Int32 Index )
{
    ::SolarMutexGuard aGuard;
    comphelper::ProfileZone aZone("SdMasterPagesAccess::getByIndex");

    if( nullptr == mpModel )
        throw lang::DisposedException();

    if( (Index < 0) || (Index >= mpModel->mpDoc->GetMasterSdPageCount( PageKind::Standard ) ) )
        throw lang::IndexOutOfBoundsException();

    SdPage* pPage = mpModel->mpDoc->GetMasterSdPage( static_cast<sal_uInt16>(Index), PageKind::Standard );
    if( pPage )
    {
        return pPage->getUnoPage();
    }

    return {};
}

// XElementAccess
cpo::uno::Type SdMasterPagesAccess::getElementType()
{
    return cppu::UnoType<drawing::XDrawPage>::get();
}

bool SdMasterPagesAccess::hasElements()
{
    return getCount() > 0;
}

// XDrawPages
uno::Reference< drawing::XDrawPage > SdMasterPagesAccess::insertNewByIndex( sal_Int32 nInsertPos )
{
    return insertNewImpl(nInsertPos, std::nullopt);
}

// XDrawPages2
uno::Reference< drawing::XDrawPage > SdMasterPagesAccess::insertNamedNewByIndex( sal_Int32 nInsertPos, const OUString& sName )
{
    return insertNewImpl(nInsertPos, sName);
}

rtl::Reference< SvxDrawPage > SdMasterPagesAccess::insertNewImpl( sal_Int32 nInsertPos, std::optional<OUString> oPageName )
{
    ::SolarMutexGuard aGuard;

    if( nullptr == mpModel )
        throw lang::DisposedException();

    rtl::Reference< SvxDrawPage > xDrawPage;

    SdDrawDocument* pDoc = mpModel->mpDoc;
    if( pDoc )
    {
        // calculate internal index and check for range errors
        const sal_Int32 nMPageCount = pDoc->GetMasterPageCount();
        nInsertPos = nInsertPos * 2 + 1;
        if( nInsertPos < 0 || nInsertPos > nMPageCount )
            nInsertPos = nMPageCount;

        // now generate a unique name for the new masterpage
        OUString aPrefix;
        if (oPageName)
            aPrefix = *oPageName;
        else
        {
            const OUString aStdPrefix( SdResId(STR_LAYOUT_DEFAULT_NAME) );
            aPrefix = aStdPrefix;

            bool bUnique = true;

            std::vector<OUString> aPageNames;
            for (sal_Int32 nMaster = 1; nMaster < nMPageCount; ++nMaster)
            {
                const SdPage* pPage = static_cast<const SdPage*>(pDoc->GetMasterPage(static_cast<sal_uInt16>(nMaster)));
                if (!pPage)
                    continue;
                aPageNames.push_back(pPage->GetName());
                if (aPageNames.back() == aPrefix)
                    bUnique = false;
            }

            sal_Int32 i = 0;
            while (!bUnique)
            {
                aPrefix = aStdPrefix + " " + OUString::number(++i);
                bUnique = std::find(aPageNames.begin(), aPageNames.end(), aPrefix) == aPageNames.end();
            }
        }
        OUString aLayoutName = aPrefix + SD_LT_SEPARATOR + STR_LAYOUT_OUTLINE;

        // create styles
        static_cast<SdStyleSheetPool*>(pDoc->GetStyleSheetPool())->CreateLayoutStyleSheets( aPrefix );

        // get the first page for initial size and border settings
        SdPage* pPage = mpModel->mpDoc->GetSdPage( sal_uInt16(0), PageKind::Standard );
        SdPage* pRefNotesPage = mpModel->mpDoc->GetSdPage( sal_uInt16(0), PageKind::Notes);

        // create and insert new draw masterpage
        rtl::Reference<SdPage> pMPage = mpModel->mpDoc->AllocSdPage(true);
        pMPage->SetSize( pPage->GetSize() );
        pMPage->SetBorder( pPage->GetLeftBorder(),
                           pPage->GetUpperBorder(),
                           pPage->GetRightBorder(),
                           pPage->GetLowerBorder() );
        if (oPageName)
            // no need to update the page URLs on a brand new page
            pMPage->SetName(*oPageName, /*bUpdatePageRelativeURLs*/false);
        pMPage->SetLayoutName( aLayoutName );
        pDoc->InsertMasterPage(pMPage.get(),  static_cast<sal_uInt16>(nInsertPos));

        {
            // ensure default MasterPage fill
            pMPage->EnsureMasterPageDefaultBackground();
        }

        xDrawPage = pMPage->getUnoPage();

        // create and insert new notes masterpage
        rtl::Reference<SdPage> pMNotesPage = mpModel->mpDoc->AllocSdPage(true);
        pMNotesPage->SetSize( pRefNotesPage->GetSize() );
        pMNotesPage->SetPageKind(PageKind::Notes);
        pMNotesPage->SetBorder( pRefNotesPage->GetLeftBorder(),
                                pRefNotesPage->GetUpperBorder(),
                                pRefNotesPage->GetRightBorder(),
                                pRefNotesPage->GetLowerBorder() );
        pMNotesPage->SetLayoutName( aLayoutName );
        pDoc->InsertMasterPage(pMNotesPage.get(),  static_cast<sal_uInt16>(nInsertPos) + 1);
        pMNotesPage->SetAutoLayout(AUTOLAYOUT_NOTES, true, true);
        mpModel->SetModified();
    }

    return xDrawPage;
}

/**
 * Removes the specified SdMasterPage from the model and the internal list. It
 * only works, if there is no *normal* page using this page as MasterPage in
 * the model.
 */
void SdMasterPagesAccess::remove( const uno::Reference< drawing::XDrawPage >& xPage )
{
    ::SolarMutexGuard aGuard;

    if( nullptr == mpModel || mpModel->mpDoc == nullptr )
        throw lang::DisposedException();

    SdMasterPage* pSdPage = comphelper::getFromUnoTunnel<SdMasterPage>( xPage );
    if(pSdPage == nullptr)
        return;

    SdPage* pPage = dynamic_cast< SdPage* > (pSdPage->GetSdrPage());

    DBG_ASSERT( pPage && pPage->IsMasterPage(), "SdMasterPage is not masterpage?");

    if( !pPage || !pPage->IsMasterPage() || (mpModel->mpDoc->GetMasterPageUserCount(pPage) > 0))
        return; //Todo: this should be excepted

    // only standard pages can be removed directly
    if( pPage->GetPageKind() != PageKind::Standard )
        return;

    sal_uInt16 nPage = pPage->GetPageNum();

    SdDrawDocument& rDoc = *mpModel->mpDoc;

    SdPage* pNotesPage = static_cast< SdPage* >( rDoc.GetMasterPage( nPage+1 ) );

    bool bUndo = rDoc.IsUndoEnabled();
    if( bUndo )
    {
        // Add undo actions and delete the pages.  The order of adding
        // the undo actions is important.
        rDoc.BegUndo( SdResId( STR_UNDO_DELETEPAGES ) );
        rDoc.AddUndo(SdrUndoFactory::CreateUndoDeletePage(*pNotesPage));
        rDoc.AddUndo(SdrUndoFactory::CreateUndoDeletePage(*pPage));
    }

    // remove both pages
    rDoc.RemoveMasterPage( nPage );
    rDoc.RemoveMasterPage( nPage );

    if( bUndo )
    {
        rDoc.EndUndo();
    }
}

// XServiceInfo

OUString SdMasterPagesAccess::getImplementationName(  )
{
    return u"SdMasterPagesAccess"_ustr;
}

bool SdMasterPagesAccess::supportsService( const OUString& ServiceName )
{
    return cppu::supportsService(this, ServiceName);
}

cpo::uno::Sequence< OUString > SdMasterPagesAccess::getSupportedServiceNames(  )
{
    return { u"com.sun.star.drawing.MasterPages"_ustr };
}

SdDocLinkTargets::SdDocLinkTargets(SdXImpressDocument& rMyModel)
    : mpModel(&rMyModel)
{
    for (sal_uInt16 i=0; i < SdLinkTargetType::Count; i++)
        aNames[i] = SdResId(aTypeResIds[i]);
}

SdDocLinkTargets::~SdDocLinkTargets() noexcept
{
}

// XComponent
void SdDocLinkTargets::dispose(  )
{
    mpModel = nullptr;
}

void SdDocLinkTargets::addEventListener( const uno::Reference< lang::XEventListener >&  )
{
    OSL_FAIL( "not implemented!" );
}

void SdDocLinkTargets::removeEventListener( const uno::Reference< lang::XEventListener >&  )
{
    OSL_FAIL( "not implemented!" );
}

// XNameAccess
cpo::uno::Any SdDocLinkTargets::getByName( const OUString& aName )
{
    if (mpModel)
    {
        for (sal_uInt16 i=0; i < SdLinkTargetType::Count; i++)
            if ( aNames[i] == aName )
                return cpo::uno::Any(uno::Reference< beans::XPropertySet >(new SdDocLinkTargetType( mpModel, i )));
    }

    throw container::NoSuchElementException();
}

cpo::uno::Sequence< OUString > SdDocLinkTargets::getElementNames()
{
    cpo::uno::Sequence<OUString> aRet(SdLinkTargetType::Count);
    OUString* pArray = aRet.getArray();
    for (sal_uInt16 i=0; i < SdLinkTargetType::Count; i++)
        pArray[i] = aNames[i];
    return aRet;
}

bool SdDocLinkTargets::hasByName( const OUString& aName )
{
    for (const auto & i : aNames)
        if ( i == aName )
            return true;
    return false;
}

// container::XElementAccess
cpo::uno::Type SdDocLinkTargets::getElementType()
{
    return cppu::UnoType<beans::XPropertySet>::get();
}

bool SdDocLinkTargets::hasElements()
{
    return true;
}

SdPage* SdDocLinkTarget::FindPage( std::u16string_view rName ) const
{
    SdDrawDocument* pDoc = mpModel->GetDoc();
    if( pDoc == nullptr )
        return nullptr;

    const sal_uInt16 nMaxPages = pDoc->GetPageCount();
    const sal_uInt16 nMaxMasterPages = pDoc->GetMasterPageCount();

    sal_uInt16 nPage;
    SdPage* pPage;

    const bool bDraw = pDoc->GetDocumentType() == DocumentType::Draw;

    // standard pages
    for( nPage = 0; nPage < nMaxPages; nPage++ )
    {
        pPage = static_cast<SdPage*>(pDoc->GetPage( nPage ));
        if( (pPage->GetName() == rName) && (!bDraw || (pPage->GetPageKind() == PageKind::Standard)) )
            return pPage;
    }

    // master pages
    for( nPage = 0; nPage < nMaxMasterPages; nPage++ )
    {
        pPage = static_cast<SdPage*>(pDoc->GetMasterPage( nPage ));
        if( (pPage->GetName() == rName) && (!bDraw || (pPage->GetPageKind() == PageKind::Standard)) )
            return pPage;
    }

    return nullptr;
}

// XServiceInfo
OUString SdDocLinkTargets::getImplementationName()
{
    return u"SdDocLinkTargets"_ustr;
}

bool SdDocLinkTargets::supportsService( const OUString& ServiceName )
{
    return cppu::supportsService( this, ServiceName );
}

cpo::uno::Sequence< OUString > SdDocLinkTargets::getSupportedServiceNames()
{
    return { u"com.sun.star.document.LinkTargets"_ustr };
}

SdDocLinkTargetType::SdDocLinkTargetType(SdXImpressDocument* pModel, sal_uInt16 nT)
    : mpModel(pModel)
    , mnType(nT)
{
    maName = SdResId(aTypeResIds[nT]);
}

// beans::XPropertySet

uno::Reference< beans::XPropertySetInfo > SdDocLinkTargetType::getPropertySetInfo()
{
    static uno::Reference< beans::XPropertySetInfo > aRef;//(new SfxItemPropertySetInfo( lcl_GetLinkTargetMap() ));
    return aRef;
}

void SdDocLinkTargetType::setPropertyValue(const OUString& /* aPropertyName */,
            const cpo::uno::Any& /* aValue */)
{
    //  everything is read-only
}

cpo::uno::Any SdDocLinkTargetType::getPropertyValue(const OUString& PropertyName)
{
    cpo::uno::Any aRet;
    if ( PropertyName == "LinkDisplayName" )
        aRet <<= maName;

    return aRet;
}

void SdDocLinkTargetType::addPropertyChangeListener( const OUString&,
                            const uno::Reference<beans::XPropertyChangeListener>&)
{ OSL_FAIL("not implemented"); }

void SdDocLinkTargetType::removePropertyChangeListener( const OUString&,
                        const uno::Reference<beans::XPropertyChangeListener>&)
{ OSL_FAIL("not implemented"); }

void SdDocLinkTargetType::addVetoableChangeListener( const OUString&,
                        const uno::Reference<beans::XVetoableChangeListener>&)
{ OSL_FAIL("not implemented"); }

void SdDocLinkTargetType::removeVetoableChangeListener( const OUString&,
                        const uno::Reference<beans::XVetoableChangeListener>&)
{ OSL_FAIL("not implemented"); }

// document::XLinkTargetSupplier

uno::Reference< container::XNameAccess > SdDocLinkTargetType::getLinks()
{
    return new SdDocLinkTarget( mpModel, mnType );
}

// XServiceInfo
OUString SdDocLinkTargetType::getImplementationName()
{
    return u"SdDocLinkTargetType"_ustr;
}

bool SdDocLinkTargetType::supportsService( const OUString& ServiceName )
{
    return cppu::supportsService( this, ServiceName );
}

cpo::uno::Sequence< OUString > SdDocLinkTargetType::getSupportedServiceNames()
{
    return { u"com.sun.star.document.LinkTargetSupplier"_ustr };
}

SdDocLinkTarget::SdDocLinkTarget( SdXImpressDocument* pModel, sal_uInt16 nT )
    : mpModel(pModel)
    , mnType(nT)
{
}

// container::XNameAccess

cpo::uno::Any SdDocLinkTarget::getByName(const OUString& aName)
{
    ::SolarMutexGuard aGuard;

    if( nullptr == mpModel )
        throw lang::DisposedException();

    SdPage* pPage = FindPage( aName );

    if( pPage == nullptr )
        throw container::NoSuchElementException();

    cpo::uno::Any aAny;

    uno::Reference< beans::XPropertySet > xProps( cppu::getXWeak(pPage->getUnoPage().get()), uno::UNO_QUERY );
    if( xProps.is() )
        aAny <<= xProps;

    return aAny;
}

cpo::uno::Sequence<OUString> SdDocLinkTarget::getElementNames()
{
    ::SolarMutexGuard aGuard;

    if( nullptr == mpModel )
        throw lang::DisposedException();

    SdDrawDocument* pDoc = mpModel->GetDoc();
    if( pDoc == nullptr )
    {
        return { };
    }

    if( pDoc->GetDocumentType() == DocumentType::Draw )
    {
        const sal_uInt16 nMaxPages = pDoc->GetSdPageCount( PageKind::Standard );
        const sal_uInt16 nMaxMasterPages = pDoc->GetMasterSdPageCount( PageKind::Standard );

        cpo::uno::Sequence< OUString > aSeq( mnType == SdLinkTargetType::Page ? nMaxPages : nMaxMasterPages );
        OUString* pStr = aSeq.getArray();

        sal_uInt16 nPage;
        if (mnType == SdLinkTargetType::Page)
        {
            // standard pages
            for( nPage = 0; nPage < nMaxPages; nPage++ )
                *pStr++ = pDoc->GetSdPage( nPage, PageKind::Standard )->GetName();
        }
        else
        {
            // master pages
            for( nPage = 0; nPage < nMaxMasterPages; nPage++ )
                *pStr++ = pDoc->GetMasterSdPage( nPage, PageKind::Standard )->GetName();
        }
        return aSeq;
    }
    else
    {
        PageKind eKind;
        switch (mnType)
        {
            case SdLinkTargetType::Notes:
                eKind = PageKind::Notes;
                break;
            case SdLinkTargetType::Handout:
                eKind = PageKind::Handout;
                break;
            default:
                eKind = PageKind::Standard;
                break;
        }
        const sal_uInt16 nMaxPages = pDoc->GetSdPageCount( eKind );
        const sal_uInt16 nMaxMasterPages = pDoc->GetMasterPageCount();

        cpo::uno::Sequence< OUString > aSeq( mnType == SdLinkTargetType::MasterPage ? nMaxMasterPages : nMaxPages );
        OUString* pStr = aSeq.getArray();

        sal_uInt16 nPage;
        switch (mnType)
        {
            case SdLinkTargetType::Page:
            {
                for( nPage = 0; nPage < nMaxPages; nPage++ )
                    *pStr++ = pDoc->GetSdPage( nPage, PageKind::Standard )->GetName();
                break;
            }
            case SdLinkTargetType::Notes:
            {
                for( nPage = 0; nPage < nMaxPages; nPage++ )
                    *pStr++ = pDoc->GetSdPage( nPage, PageKind::Notes )->GetName();
                break;
            }
            case SdLinkTargetType::Handout:
            {
                for( nPage = 0; nPage < nMaxPages; nPage++ )
                    *pStr++ = pDoc->GetSdPage( nPage, PageKind::Handout )->GetName();
                break;
            }
            case SdLinkTargetType::MasterPage:
            {
                for( nPage = 0; nPage < nMaxMasterPages; nPage++ )
                    *pStr++ = static_cast<SdPage*>(pDoc->GetMasterPage( nPage ))->GetName();
                break;
            }
        }
        return aSeq;
    }
}

bool SdDocLinkTarget::hasByName(const OUString& aName)
{
    ::SolarMutexGuard aGuard;

    if( nullptr == mpModel )
        throw lang::DisposedException();

    return FindPage( aName ) != nullptr;
}

// container::XElementAccess

cpo::uno::Type SdDocLinkTarget::getElementType()
{
    return cppu::UnoType<beans::XPropertySet>::get();
}

bool SdDocLinkTarget::hasElements()
{
    ::SolarMutexGuard aGuard;

    if( nullptr == mpModel )
        throw lang::DisposedException();

    return mpModel->GetDoc() != nullptr;
}

// XServiceInfo
OUString SdDocLinkTarget::getImplementationName()
{
    return u"SdDocLinkTarget"_ustr;
}

bool SdDocLinkTarget::supportsService( const OUString& ServiceName )
{
    return cppu::supportsService( this, ServiceName );
}

cpo::uno::Sequence< OUString > SdDocLinkTarget::getSupportedServiceNames()
{
    return { u"com.sun.star.document.LinkTargets"_ustr };
}

rtl::Reference< SdXImpressDocument > SdXImpressDocument::GetModel( SdDrawDocument const & rDocument )
{
    rtl::Reference< SdXImpressDocument > xRet;
    ::sd::DrawDocShell* pDocShell(rDocument.GetDocSh());
    if( pDocShell )
    {
        uno::Reference<frame::XModel> xModel(pDocShell->GetModel());

        xRet.set( dynamic_cast< SdXImpressDocument* >( xModel.get() ) );
    }

    return xRet;
}

void NotifyDocumentEvent(SdDrawDocument const & rDocument, const OUString& rEventName, const uno::Reference<cpo::uno::XInterface>& xSource)
{
    rtl::Reference<SdXImpressDocument> xModel(SdXImpressDocument::GetModel(rDocument));

    if (xModel.is())
    {
        css::document::EventObject aEvent(xSource, rEventName);
        xModel->notifyEvent(aEvent);
    }
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
