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

#include <VectorContent.hxx>

#include <CellGeometry.hxx>
#include <CellMarkPrimitive2D.hxx>
#include <CellPositionJsonProcessor.hxx>
#include <CellPrimitiveBuilder.hxx>
#include <CellTextAlignment.hxx>
#include <CellTextPrimitive2D.hxx>
#include <GridCoverPrimitive2D.hxx>
#include <SparklinePrimitive2D.hxx>
#include <sc_primitivetypes2d.hxx>

#include <attrib.hxx>
#include <brdcst.hxx>
#include <bulkdatahint.hxx>
#include <cellvalue.hxx>
#include <columnspanset.hxx>
#include <docsh.hxx>
#include <document.hxx>
#include <drawview.hxx>
#include <drwlayer.hxx>
#include <global.hxx>
#include <hints.hxx>
#include <patattr.hxx>
#include <scmod.hxx>
#include <tabvwsh.hxx>
#include <uiitems.hxx>
#include <userdat.hxx>
#include <viewdata.hxx>
#include <viewopti.hxx>
#include <gridwin.hxx>

#include <basegfx/matrix/b2dhommatrixtools.hxx>
#include <com/sun/star/util/XModifyBroadcaster.hpp>
#include <com/sun/star/util/XModifyListener.hpp>
#include <comphelper/kit.hxx>
#include <comphelper/scopeguard.hxx>
#include <cppuhelper/implbase.hxx>
#include <drawinglayer/geometry/viewinformation2d.hxx>
#include <drawinglayer/primitive2d/Primitive2DContainer.hxx>
#include <drawinglayer/primitive2d/PolyPolygonColorPrimitive2D.hxx>
#include <drawinglayer/primitive2d/PolyPolygonHairlinePrimitive2D.hxx>
#include <drawinglayer/primitive2d/transformprimitive2d.hxx>
#include <basegfx/polygon/b2dpolygontools.hxx>
#include <basegfx/polygon/b2dpolypolygon.hxx>
#include <drawinglayer/processor2d/Primitive2dJsonProcessor.hxx>
#include <editeng/StripPortionsHelper.hxx>
#include <editeng/editeng.hxx>
#include <editeng/editview.hxx>
#include <editeng/fhgtitem.hxx>
#include <editeng/justifyitem.hxx>
#include <i18nlangtag/languagetag.hxx>
#include <o3tl/safeint.hxx>
#include <o3tl/string_view.hxx>
#include <o3tl/unit_conversion.hxx>
#include <rtl/strbuf.hxx>
#include <sal/log.hxx>
#include <sfx2/kit/helper.hxx>
#include <sfx2/viewsh.hxx>
#include <svl/listener.hxx>
#include <svtools/colorcfg.hxx>
#include <svx/sdr/contact/viewcontact.hxx>
#include <svx/svdmodel.hxx>
#include <svx/VectorObjectContent.hxx>
#include <svx/svdobj.hxx>
#include <svx/svdoole2.hxx>
#include <svx/svdpage.hxx>
#include <svx/unoapi.hxx>
#include <tools/json_writer.hxx>

#include <zstd.h>

#include <algorithm>
#include <functional>
#include <set>
#include <string_view>
#include <unordered_map>
#include <vector>

using namespace drawinglayer;

namespace
{
/// Twips per 1/100 mm, the unit of the drawing layer and of the EditEngine of Calc.
constexpr double constTwipsPerMm100 = o3tl::convert(1.0, o3tl::Length::mm100, o3tl::Length::twip);

/// The size of one pixel in twips at 100% zoom, for the marks that keep a size in pixels.
constexpr double constPixelTwips = o3tl::convert(1.0, o3tl::Length::px, o3tl::Length::twip);

/// The bits of the rows of a block from nFirst to nLast, both included and counted from the first
/// row of the block.
sal_uInt64 rowBits(SCROW nFirst, SCROW nLast)
{
    return (~sal_uInt64(0) >> (63 - (nLast - nFirst))) << nFirst;
}

bool isBuiltRow(sal_uInt64 nRows, size_t nIndex) { return (nRows >> nIndex) & 1; }

OString colorToHex(const Color& rColor) { return "#" + rColor.AsRGBHexString().toUtf8(); }

std::string_view horizontalName(SvxCellHorJustify eHorizontal)
{
    switch (eHorizontal)
    {
        case SvxCellHorJustify::Center:
            return "center";
        case SvxCellHorJustify::Right:
            return "right";
        case SvxCellHorJustify::Block:
            return "block";
        default:
            return "left";
    }
}

std::string_view verticalName(SvxCellVerJustify eVertical)
{
    switch (eVertical)
    {
        case SvxCellVerJustify::Top:
            return "top";
        case SvxCellVerJustify::Center:
            return "center";
        case SvxCellVerJustify::Block:
            return "block";
        default:
            return "bottom";
    }
}

std::string_view markKindName(sc::CellMarkKind eKind)
{
    switch (eKind)
    {
        case sc::CellMarkKind::Formula:
            return "formula";
        case sc::CellMarkKind::FormulaError:
            return "formulaError";
        case sc::CellMarkKind::ClipLeft:
            return "clipLeft";
        case sc::CellMarkKind::ClipRight:
            return "clipRight";
        case sc::CellMarkKind::AutoFilter:
            return "autoFilter";
        case sc::CellMarkKind::PivotButton:
            return "pivotButton";
    }
    return "unknown";
}

/// Write the type and fields of a Calc cell primitive, with its ranges as positions relative to
/// the cells. Its decomposition follows as children.
bool writeCalcPrimitive(const primitive2d::BasePrimitive2D& rPrimitive, tools::JsonWriter& rWriter,
                        sc::CellPositionJsonProcessor& rCells)
{
    auto writeCalcRange = [&rWriter, &rCells](std::string_view aName,
                                              const basegfx::B2DRange& rRange)
    { rCells.writeCellRange(rWriter, aName, rRange); };
    switch (rPrimitive.getPrimitive2DID())
    {
        case PRIMITIVE2D_ID_SC_CELLTEXTPRIMITIVE2D:
        {
            const auto& rText = static_cast<const sc::CellTextPrimitive2D&>(rPrimitive);
            rWriter.put("type", "calcCellText");
            // The text portions are written with the fill of the cell, which a client chooses an
            // automatic font color against.
            rCells.setChildTextSurface(rText.getSurface());
            rWriter.put("column", sal_Int32(rText.getColumn()));
            rWriter.put("row", sal_Int32(rText.getRow()));
            if (rText.isClip())
                writeCalcRange("clip", rText.getClipRange());
            // Left and bottom alignment are left out, and so are empty flags.
            const std::string_view aHorizontal = horizontalName(rText.getHorizontal());
            if (aHorizontal != "left")
                rWriter.put("horizontal", aHorizontal);
            const std::string_view aVertical = verticalName(rText.getVertical());
            if (aVertical != "bottom")
                rWriter.put("vertical", aVertical);
            // A client draws each column a whole number of pixels wide, as ScOutputData does, so
            // narrower than in the document, while the text keeps the size of its glyphs. Text
            // aligned to the right or the center that reaches over other columns is then placed
            // from that edge or the middle of its area, as ScOutputData places it.
            if (aHorizontal == "right" || aHorizontal == "center")
            {
                const basegfx::B2DRange aTextRange
                    = rText.getTextRange(drawinglayer::geometry::ViewInformation2D());
                if (!aTextRange.isEmpty()
                    && rCells.columnOf(aTextRange.getMinX())
                           != rCells.columnOf(aTextRange.getMaxX()))
                    writeCalcRange("aligned", rText.getCellRange());
            }

            const sc::CellTextFlags eFlags = rText.getFlags();
            if (eFlags == sc::CellTextFlags::NONE)
                return true;
            auto aFlags = rWriter.startArray("flags");
            const std::pair<sc::CellTextFlags, std::string_view> aNames[]
                = { { sc::CellTextFlags::EditEngine, "editEngine" },
                    { sc::CellTextFlags::HashFill, "hashFill" },
                    { sc::CellTextFlags::Shrink, "shrink" },
                    { sc::CellTextFlags::Repeat, "repeat" },
                    { sc::CellTextFlags::ClippedLeft, "clippedLeft" },
                    { sc::CellTextFlags::ClippedRight, "clippedRight" },
                    { sc::CellTextFlags::ClippedBottom, "clippedBottom" },
                    { sc::CellTextFlags::Wrap, "wrap" } };
            for (const auto& [eFlag, aName] : aNames)
            {
                if (eFlags & eFlag)
                    rWriter.putSimpleValue(OUString::fromUtf8(aName));
            }
            return true;
        }
        case PRIMITIVE2D_ID_SC_CELLMARKPRIMITIVE2D:
        {
            const auto& rMark = static_cast<const sc::CellMarkPrimitive2D&>(rPrimitive);
            rWriter.put("type", "calcCellMark");
            rWriter.put("kind", markKindName(rMark.getKind()));
            rWriter.put("column", sal_Int32(rMark.getColumn()));
            rWriter.put("row", sal_Int32(rMark.getRow()));
            writeCalcRange("cell", rMark.getCellRange());
            rWriter.put("color", colorToHex(rMark.getColor()));
            if (rMark.isActive())
                rWriter.put("active", true);
            return true;
        }
        case PRIMITIVE2D_ID_SC_GRIDCOVERPRIMITIVE2D:
        {
            const auto& rCover = static_cast<const sc::GridCoverPrimitive2D&>(rPrimitive);
            rWriter.put("type", "calcGridCover");
            auto aAreas = rWriter.startArray("areas");
            for (const sc::GridCoverPrimitive2D::Area& rArea : rCover.getAreas())
            {
                auto aArea = rWriter.startStruct();
                rWriter.put("startColumn", sal_Int32(rArea.mnStartColumn));
                rWriter.put("startRow", sal_Int32(rArea.mnStartRow));
                rWriter.put("endColumn", sal_Int32(rArea.mnEndColumn));
                rWriter.put("endRow", sal_Int32(rArea.mnEndRow));
                writeCalcRange("rect", rArea.maRange);
            }
            return true;
        }
        case PRIMITIVE2D_ID_SC_SPARKLINEPRIMITIVE2D:
        {
            const auto& rSparkline = static_cast<const sc::SparklinePrimitive2D&>(rPrimitive);
            rWriter.put("type", "calcSparkline");
            rWriter.put("column", sal_Int32(rSparkline.getColumn()));
            rWriter.put("row", sal_Int32(rSparkline.getRow()));
            writeCalcRange("cell", rSparkline.getCellRange());
            rWriter.put("group", rSparkline.getGroupId());
            return true;
        }
        default:
            return false;
    }
}

std::string_view layerName(SdrLayerID nLayer)
{
    if (nLayer == SC_LAYER_BACK)
        return "back";
    if (nLayer == SC_LAYER_INTERN)
        return "internal";
    return "front";
}

/// The object and the members inside it, in the order they paint. A 3D scene is drawn whole and
/// has no members of its own.
void collectObjects(SdrObject& rObject, std::vector<SdrObject*>& rObjects)
{
    rObjects.push_back(&rObject);
    if (DynCastE3dScene(&rObject))
        return;
    if (const SdrObjList* pChildren = rObject.GetSubList())
    {
        for (const rtl::Reference<SdrObject>& pChild : *pChildren)
            collectObjects(*pChild, rObjects);
    }
}

/// Whether the object or one of its members, at any depth, has an id in rIds.
bool anyMemberNamed(const SdrObject& rObject, const std::set<sal_uInt64>& rIds)
{
    if (rIds.contains(rObject.GetUniqueID()))
        return true;
    if (const SdrObjList* pChildren = rObject.GetSubList())
    {
        for (const rtl::Reference<SdrObject>& pChild : *pChildren)
        {
            if (anyMemberNamed(*pChild, rIds))
                return true;
        }
    }
    return false;
}

/// Whether the object, a group it sits in, or one of its members has an id in rIds. A group draws
/// its members, and the handles of a group follow its members.
bool touchesAny(const SdrObject& rObject, const std::set<sal_uInt64>& rIds)
{
    if (anyMemberNamed(rObject, rIds))
        return true;
    for (const SdrObject* pParent = rObject.getParentSdrObjectFromSdrObject(); pParent;
         pParent = pParent->getParentSdrObjectFromSdrObject())
    {
        if (rIds.contains(pParent->GetUniqueID()))
            return true;
    }
    return false;
}

/// The chart object with this model on the page, or nullptr.
const SdrObject* chartObjectOf(const SdrPage& rPage,
                               const cpo::uno::Reference<cpo::uno::XInterface>& rChart)
{
    for (const rtl::Reference<SdrObject>& pObject : rPage)
    {
        auto* pOle = dynamic_cast<SdrOle2Obj*>(pObject.get());
        if (pOle && pOle->IsChart() && pOle->getXModel() == rChart)
            return pOle;
    }
    return nullptr;
}

/// Move every position of the content by the given twips. The glue points and handle rails are
/// on the object's own square and stay. The primitives are in 1/100 mm and move inside one
/// transformation.
void moveContent(svx::vector::ObjectContent& rContent, const Point& rByTwips)
{
    rContent.maPaintedBox.Move(rByTwips.X(), rByTwips.Y());
    const basegfx::B2DHomMatrix aMove
        = basegfx::utils::createTranslateB2DHomMatrix(rByTwips.X(), rByTwips.Y());
    rContent.maTransformation = aMove * rContent.maTransformation;
    rContent.maPath.transform(aMove);
    for (svx::vector::ObjectContent::Handle& rHandle : rContent.maHandles)
        rHandle.maPosition += rByTwips;
    if (rContent.moRouting)
    {
        const basegfx::B2DPoint aBy(rByTwips.X(), rByTwips.Y());
        for (svx::vector::ObjectContent::ConnectorTie* pTie :
             { &rContent.moRouting->maTieAtStart, &rContent.moRouting->maTieAtEnd })
        {
            if (pTie->moAt)
                *pTie->moAt += aBy;
        }
    }

    const basegfx::B2DHomMatrix aMoveMm100 = basegfx::utils::createTranslateB2DHomMatrix(
        o3tl::convert(double(rByTwips.X()), o3tl::Length::twip, o3tl::Length::mm100),
        o3tl::convert(double(rByTwips.Y()), o3tl::Length::twip, o3tl::Length::mm100));
    for (drawinglayer::primitive2d::Primitive2DContainer* pPrimitives :
         { &rContent.maPrimitives, &rContent.maAids })
    {
        if (pPrimitives->empty())
            continue;
        drawinglayer::primitive2d::Primitive2DContainer aMoved;
        aMoved.push_back(new drawinglayer::primitive2d::TransformPrimitive2D(
            aMoveMm100, std::move(*pPrimitives)));
        *pPrimitives = std::move(aMoved);
    }
}

/// The sheet that holds the chart with this model, or nothing when no sheet holds it.
std::optional<SCTAB> sheetOfChart(const ScDrawLayer& rDrawLayer,
                                  const cpo::uno::Reference<cpo::uno::XInterface>& rChart)
{
    for (sal_uInt16 nPage = 0; nPage < rDrawLayer.GetPageCount(); ++nPage)
    {
        const SdrPage* pPage = rDrawLayer.GetPage(nPage);
        if (!pPage)
            continue;
        for (const rtl::Reference<SdrObject>& pObject : *pPage)
        {
            auto* pOle = dynamic_cast<SdrOle2Obj*>(pObject.get());
            if (pOle && pOle->IsChart() && pOle->getXModel() == rChart)
                return SCTAB(nPage);
        }
    }
    return std::nullopt;
}

}

namespace sc
{
/// Reports chart changes. A chart changes with its cells, without a hint of the drawing layer.
class ChartModifyListener final : public cppu::WeakImplHelper<css::util::XModifyListener>
{
public:
    explicit ChartModifyListener(VectorContent& rContent)
        : mpContent(&rContent)
    {
    }

    /// Listen to the chart on sheet nTab. A chart that is listened to already moves to nTab.
    void listenTo(const cpo::uno::Reference<css::util::XModifyBroadcaster>& rChart, SCTAB nTab)
    {
        for (auto& [rListened, rTab] : maCharts)
        {
            if (rListened == rChart)
            {
                rTab = nTab;
                return;
            }
        }
        rChart->addModifyListener(this);
        maCharts.emplace_back(rChart, nTab);
    }

    /// Keep listening to the charts in rCharts on sheet nTab, and stop for the other charts on it.
    void keepOnly(SCTAB nTab,
                  const std::vector<cpo::uno::Reference<css::util::XModifyBroadcaster>>& rCharts)
    {
        std::erase_if(maCharts,
                      [nTab, &rCharts, this](const auto& rEntry)
                      {
                          if (rEntry.second != nTab)
                              return false;
                          if (std::find(rCharts.begin(), rCharts.end(), rEntry.first)
                              != rCharts.end())
                              return false;
                          rEntry.first->removeModifyListener(this);
                          return true;
                      });
    }

    /// Record again which sheet holds each chart, and stop listening to charts no sheet holds.
    void relocate(const ScDrawLayer& rDrawLayer)
    {
        std::erase_if(maCharts,
                      [&rDrawLayer, this](auto& rEntry)
                      {
                          const std::optional<SCTAB> oTab = sheetOfChart(
                              rDrawLayer,
                              cpo::uno::Reference<cpo::uno::XInterface>(rEntry.first.get()));
                          if (oTab)
                          {
                              rEntry.second = *oTab;
                              return false;
                          }
                          rEntry.first->removeModifyListener(this);
                          return true;
                      });
    }

    /// Stop listening to every chart. The content is not told of anything after that.
    void stop()
    {
        mpContent = nullptr;
        for (auto& [rChart, nTab] : maCharts)
            rChart->removeModifyListener(this);
        maCharts.clear();
    }

    void modified(const css::lang::EventObject& rEvent) override
    {
        if (!mpContent)
            return;
        for (const auto& [rChart, nTab] : maCharts)
        {
            if (rChart == rEvent.Source)
            {
                mpContent->chartChanged(nTab, rEvent.Source);
                return;
            }
        }
    }

    void disposing(const css::lang::EventObject& rEvent) override
    {
        std::erase_if(maCharts, [&rEvent](const auto& rEntry)
                      { return rEntry.first == rEvent.Source; });
    }

private:
    VectorContent* mpContent;
    std::vector<std::pair<cpo::uno::Reference<css::util::XModifyBroadcaster>, SCTAB>> maCharts;
};

namespace
{
/// Marks the cells of each span of a bulk broadcast as changed.
class ChangedSpans final : public ColumnSpanSet::Action
{
public:
    explicit ChangedSpans(VectorContent& rContent)
        : mrContent(rContent)
    {
    }

    void execute(const ScAddress& rPosition, SCROW nLength, bool bValue) override
    {
        if (!bValue)
            return;
        mrContent.cellsChanged(ScRange(
            rPosition, ScAddress(rPosition.Col(), rPosition.Row() + nLength - 1, rPosition.Tab())));
    }

private:
    VectorContent& mrContent;
};
}

/** Hears which cells of one sheet got new results, or get them when next read, by their address.

    The area listened to is the whole sheet. The document moves the area along when rows, columns
    or sheets are inserted or removed, and names the new range, so the area is found again when
    listening ends. Group listening gets the changed ranges of a bulk broadcast in one hint, where
    plain listening would hear of the first changed cell only.
 */
class SheetListener final : public SvtListener
{
public:
    SheetListener(VectorContent& rContent, ScDocument& rDocument, SCTAB nTab)
        : mrContent(rContent)
        , mrDocument(rDocument)
        , maRange(0, 0, nTab, rDocument.MaxCol(), rDocument.MaxRow(), nTab)
    {
        mrDocument.StartListeningArea(maRange, /*bGroupListening*/ true, this);
    }

    virtual ~SheetListener() override
    {
        if (mbAreaAlive)
            mrDocument.EndListeningArea(maRange, /*bGroupListening*/ true, this);
    }

    void Notify(const SfxHint& rHint) override
    {
        switch (rHint.GetId())
        {
            case SfxHintId::ScDataChanged:
            case SfxHintId::ScTableOpDirty:
                mrContent.cellsChanged(static_cast<const ScHint&>(rHint).GetRange());
                break;
            case SfxHintId::ScBulkData:
            {
                const ColumnSpanSet* pSpans = static_cast<const BulkDataHint&>(rHint).getSpans();
                if (!pSpans)
                    break;
                ChangedSpans aAction(mrContent);
                pSpans->executeAction(mrDocument, aAction);
                break;
            }
            case SfxHintId::ScAreaChanged:
                maRange = static_cast<const ScAreaChangedHint&>(rHint).GetRange();
                break;
            case SfxHintId::Dying:
                // The document drops the area, with this listener, when it goes away.
                mbAreaAlive = false;
                break;
            default:
                break;
        }
    }

private:
    VectorContent& mrContent;
    ScDocument& mrDocument;
    /// The range of the area as the document holds it now.
    ScRange maRange;
    bool mbAreaAlive = true;
};

std::optional<SCTAB> VectorContent::sheetOfPartId(std::string_view rPartId) const
{
    const tools::Guid aGuid(rPartId);
    const OString aWritten = aGuid.getString();
    if (aGuid.isEmpty() || std::string_view(aWritten) != rPartId)
        return std::nullopt;
    return mrDocShell.GetDocument().GetTabByGuid(aGuid);
}

ScAddress VectorContent::anchorCellOf(const ScDocument& rDocument, SCTAB nTab, SdrObject& rObject)
{
    const ScDrawObjData* pData = ScDrawLayer::GetObjDataTab(&rObject, nTab);
    if (pData && pData->maStart.IsValid())
        return ScAddress(pData->maStart.Col(), pData->maStart.Row(), nTab);
    ScDrawObjData aData;
    ScDrawLayer::GetCellAnchorFromPosition(rObject.GetSnapRect(), aData, rDocument, nTab);
    if (!aData.maStart.IsValid())
        return ScAddress(0, 0, nTab);
    return ScAddress(aData.maStart.Col(), aData.maStart.Row(), nTab);
}

Point VectorContent::cellStartTwips(const ScDocument& rDocument, SCTAB nTab, const ScAddress& rCell)
{
    if (rDocument.IsNegativePage(nTab))
    {
        const tools::Rectangle aCell = ScDrawLayer::GetCellRect(rDocument, rCell, false);
        return o3tl::convert(aCell.TopLeft(), o3tl::Length::mm100, o3tl::Length::twip);
    }
    const tools::Long nX = rCell.Col() > 0 ? rDocument.GetColWidth(0, rCell.Col() - 1, nTab) : 0;
    const tools::Long nY = rCell.Row() > 0 ? rDocument.GetRowHeight(0, rCell.Row() - 1, nTab) : 0;
    return Point(nX, nY);
}

ScRange VectorContent::cellsOf(const ScDocument& rDocument, SCTAB nTab,
                               const tools::Rectangle& rBoxTwips, const ScAddress& rAnchor)
{
    if (rBoxTwips.IsEmpty())
        return ScRange(rAnchor);
    const tools::Rectangle aBox = o3tl::convert(rBoxTwips, o3tl::Length::twip, o3tl::Length::mm100);
    return rDocument.GetRange(nTab, aBox, /*bHiddenAsZero*/ true);
}

void VectorContent::writeLayers(const CellPrimitiveLayers& rLayers, SCTAB nTab,
                                SCCOL nOriginColumn, SCROW nOriginRow, OString& rContent,
                                std::vector<sal_Int32>& rUsedTextStyles,
                                const std::set<BlockKey>& rReachingBlocks)
{
    rContent = OString();
    rUsedTextStyles.clear();
    if (rLayers.isEmpty() && rReachingBlocks.empty())
        return;

    tools::JsonWriter aWriter;
    CellPositionJsonProcessor aProcessor(aWriter, mrDocShell.GetDocument(), nTab, nOriginColumn,
                                         nOriginRow);
    aProcessor.setScaleFactor(1.0);
    maResources.attachTo(aProcessor);
    aProcessor.setExternalPrimitiveWriter(
        [&aProcessor](const primitive2d::BasePrimitive2D& rPrimitive,
                      drawinglayer::Primitive2dJsonProcessor& /*rProcessor*/,
                      tools::JsonWriter& rWriter, double /*fScale*/)
        { return writeCalcPrimitive(rPrimitive, rWriter, aProcessor); });
    aProcessor.setTextStyles(&maTextStyles);

    if (!rLayers.maInkRange.isEmpty())
        aProcessor.writeCellRange(aWriter, "ink", rLayers.maInkRange);
    {
        auto aLayersNode = aWriter.startNode("layers");
        const std::pair<std::string_view, const primitive2d::Primitive2DContainer*> aNamedLayers[]
            = { { "background", &rLayers.maBackground },
                { "borders", &rLayers.maBorders },
                { "text", &rLayers.maText },
                { "extras", &rLayers.maExtras },
                { "marks", &rLayers.maMarks },
                { "gridCover", &rLayers.maGridCover } };
        for (const auto& [aName, pLayer] : aNamedLayers)
        {
            if (pLayer->empty())
                continue;
            auto aArray = aWriter.startArray(aName);
            aProcessor.decomposeAndWrite(*pLayer);
        }
    }
    if (!rReachingBlocks.empty())
    {
        auto aArray = aWriter.startArray("reachingBlocks");
        for (const auto& [nBlockRow, nBlockColumn] : rReachingBlocks)
        {
            auto aKey = aWriter.startAnonArray();
            aWriter.putSimpleValue(nBlockRow);
            aWriter.putSimpleValue(nBlockColumn);
        }
    }
    rContent = aWriter.finishAndGetAsOString();
    const std::set<sal_Int32>& rUsed = aProcessor.getUsedTextStyles();
    rUsedTextStyles.assign(rUsed.begin(), rUsed.end());
}

VectorContent::VectorContent(ScDocShell& rDocShell)
    : mrDocShell(rDocShell)
    , mxChartListener(new ChartModifyListener(*this))
{
    listenToDrawLayer();
}

void VectorContent::listenToSheet(const tools::Guid& rGuid, SCTAB nTab)
{
    if (maSheetListeners.contains(rGuid))
        return;
    maSheetListeners.emplace(
        rGuid, std::make_unique<SheetListener>(*this, mrDocShell.GetDocument(), nTab));
}

void VectorContent::listenToDrawLayer()
{
    // The drawing layer appears with the first inserted object, so it is looked for on every write.
    // Objects inserted before listening started are read again.
    ScDrawLayer* pDrawLayer = mrDocShell.GetDocument().GetDrawLayer();
    if (!pDrawLayer || IsListening(*pDrawLayer))
        return;
    StartListening(*pDrawLayer);
    for (auto& [rSheetKey, rState] : maSheets)
        rState.mbObjectsDirty = true;
}

VectorContent::~VectorContent() { mxChartListener->stop(); }

void VectorContent::getCommandValues(tools::JsonWriter& rWriter, std::string_view rCommand)
{
    svx::vector::answerPartCommand(
        rCommand, maResources,
        [this, &rWriter](const svx::vector::PartRequest& rRequest)
        { writeRequestedSheet(rWriter, rRequest); });
}

std::string VectorContent::getVectorResource(std::string_view rCommand) const
{
    return svx::vector::answerResourceCommand(rCommand, maResources);
}

void VectorContent::forgetSheet(std::string_view rPartId)
{
    // A part id names a sheet in the one form the document writes it in.
    const tools::Guid aGuid(rPartId);
    const OString aWritten = aGuid.getString();
    if (std::string_view(aWritten) != rPartId)
        return;
    // The table starts a sheet state made later above the versions of this one, so a version a
    // client held before names no content a sheet serves later.
    maSheets.forget(aGuid);
    maSheetListeners.erase(aGuid);
    maChangedSheets.erase(aGuid);
}

void VectorContent::writeRequestedSheet(tools::JsonWriter& rWriter,
                                        const svx::vector::PartRequest& rRequest)
{
    // The content has one form, so the mode is only named back to the client.
    const sal_Int32 nMode = rRequest.moMode.value_or(constCellPositionsMode);

    const ScDocument& rDocument = mrDocShell.GetDocument();
    const std::optional<SCTAB> oTab = sheetOfPartId(rRequest.maPartId);
    if (!oTab)
    {
        // A sheet that is not there gets the header alone. A deleted sheet is such a sheet, and
        // so is the id a sheet had before its delete was undone.
        svx::vector::writeAnswerHeader(rWriter, /*bDelta*/ false, nMode, rRequest.maPartId,
                                       maResources.getEpoch());
        rWriter.put("docType", "spreadsheet");
        if (rRequest.moRequestId)
            rWriter.put("requestId", *rRequest.moRequestId);
        return;
    }

    // Blocks are "row:column", or "row:column:version" when the client holds one, comma separated.
    std::vector<BlockRequest> aBlocks;
    auto aBlocksIterator = rRequest.maParameters.find(u"blocks"_ustr);
    if (aBlocksIterator != rRequest.maParameters.end())
    {
        const std::u16string_view aList(aBlocksIterator->second);
        sal_Int32 nIndex = 0;
        do
        {
            const std::u16string_view aBlock = o3tl::getToken(aList, 0, ',', nIndex);
            if (aBlock.empty())
                continue;
            sal_Int32 nPart = 0;
            const sal_Int32 nBlockRow = o3tl::toInt32(o3tl::getToken(aBlock, 0, ':', nPart));
            if (nPart < 0)
                continue;
            const sal_Int32 nBlockColumn = o3tl::toInt32(o3tl::getToken(aBlock, 0, ':', nPart));
            if (nBlockRow < 0 || nBlockColumn < 0 || nBlockRow > rDocument.MaxRow() / constBlockRows
                || nBlockColumn > rDocument.MaxCol() / constBlockColumns)
                continue;
            BlockRequest aRequest{ { nBlockRow, nBlockColumn }, std::nullopt };
            if (nPart >= 0)
                aRequest.moHeldVersion = OUString(o3tl::getToken(aBlock, 0, ':', nPart)).toUInt64();
            aBlocks.push_back(aRequest);
        } while (nIndex >= 0);
    }

    // A held block version of another epoch, of no named epoch, or of content from before the
    // sheet was last forgotten says nothing about the sheet.
    SheetState& rState = sheetState(*oTab);
    for (BlockRequest& rBlock : aBlocks)
    {
        if (rBlock.moHeldVersion
            && (!rRequest.mbSameEpoch
                || rState.maVersions.stepFrom(sal_Int64(*rBlock.moHeldVersion), /*bPush*/ false)
                       < 0))
            rBlock.moHeldVersion.reset();
    }

    // A client can name its request, and the answer names it back.
    writeVectorPrimitives(rWriter, rState, nMode, aBlocks, rRequest.mnSinceVersion,
                          /*bPush*/ false, rRequest.moRequestId);
}

void VectorContent::pushDelta(tools::JsonWriter& rWriter, std::string_view rPartId, sal_Int32 nMode)
{
    const std::optional<SCTAB> oTab = sheetOfPartId(rPartId);
    if (!oTab)
        return;

    // A sheet that nobody asked for has nothing to push.
    SheetState* pState = stateOf(*oTab);
    if (!pState || !pState->maVersions.isServed())
        return;

    pState->mnTab = *oTab;
    writeVectorPrimitives(rWriter, *pState, nMode, {}, /*nSinceVersion*/ -1, /*bPush*/ true);
}

VectorContent::SheetState& VectorContent::sheetState(SCTAB nTab)
{
    const tools::Guid aGuid = mrDocShell.GetDocument().GetTabGuid(nTab);
    SheetState& rState = maSheets.get(aGuid);
    if (rState.maPartId.isEmpty())
        rState.maPartId = aGuid.getString();
    rState.mnTab = nTab;
    listenToSheet(aGuid, nTab);
    return rState;
}

void VectorContent::writeVectorPrimitives(tools::JsonWriter& rWriter, SheetState& rState,
                                          sal_Int32 nMode,
                                          const std::vector<BlockRequest>& rBlocks,
                                          sal_Int64 nSinceVersion, bool bPush,
                                          std::optional<sal_Int64> oRequestId)
{
    // Drawing object text keeps automatic colors, and a running text edit ignores the measurement
    // made here for its selection.
    comphelper::COKit::setVectorRendering(true);
    comphelper::ScopeGuard aVectorRenderingGuard([]
                                                 { comphelper::COKit::setVectorRendering(false); });

    // Every view gets the same content, so it is written in the language the document was loaded
    // in, whichever view is current. A shown formula takes its function names and separators from
    // the current locale.
    const bool bKit = comphelper::COKit::isActive();
    const LanguageTag aViewLanguage(comphelper::COKit::getLanguageTag());
    const LanguageTag aViewLocale(comphelper::COKit::getLocale());
    if (bKit)
    {
        const LanguageTag& rLoadLanguage = KitHelper::getLoadLanguage();
        comphelper::COKit::setLanguageTag(rLoadLanguage);
        LanguageTag aLoadLocale(rLoadLanguage);
        comphelper::COKit::setLocale(aLoadLocale.makeFallback());
    }
    comphelper::ScopeGuard aLanguageGuard(
        [bKit, &aViewLanguage, &aViewLocale]
        {
            if (!bKit)
                return;
            comphelper::COKit::setLanguageTag(aViewLanguage);
            comphelper::COKit::setLocale(aViewLocale);
        });

    // The sheet states stay in place while an answer is written from one of them. A change of the
    // sheet list during the write is followed once the write is done.
    mbWriting = true;
    comphelper::ScopeGuard aWritingGuard(
        [this]
        {
            mbWriting = false;
            if (mbSheetListChangePending)
                sheetListChanged();
        });

    listenToDrawLayer();
    // A shape text edit then reports every keystroke, which the entry for the edit draws.
    if (ScDrawLayer* pDrawLayer = mrDocShell.GetDocument().GetDrawLayer())
        pDrawLayer->SetDrawnFromModel(true);
    const SCTAB nTab = rState.mnTab;
    OString aTextEdits;

    // The blocks asked for that were built only in the rows a view shows.
    std::set<BlockKey> aPartlyBuilt;

    svx::vector::PartCallbacks aCallbacks;
    aCallbacks.maResolve = [&](sal_Int64 nFrom)
    {
        const bool bDelta = nFrom >= 0;
        // Hints only mark what may differ. Comparing the rewritten content decides on a new
        // version.
        resolveDirtyBlocks(rState, bPush);
        std::optional<std::vector<BlockRange>> oShown;
        for (const BlockRequest& rRequest : rBlocks)
        {
            auto aIterator = rState.maBlocks.find(rRequest.maKey);
            if (aIterator == rState.maBlocks.end())
            {
                if (!oShown)
                {
                    // Another view may show only a few rows of a block that this client asks
                    // for ahead of its own view, so only the area of the asking view counts.
                    oShown.emplace();
                    if (auto* pViewShell = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
                        pViewShell && pViewShell->GetObjectShell() == &mrDocShell)
                        addShownBlocks(*oShown, *pViewShell, nTab);
                }
                const sal_uInt64 nRows = firstBuiltRows(rState, rRequest.maKey, *oShown);
                resolveBlock(rState, rRequest.maKey, nRows);
                if (nRows != constAllRows)
                    aPartlyBuilt.insert(rRequest.maKey);
                continue;
            }
            const bool bNamedStale = aIterator->second.mbDirty && aIterator->second.mbStaleSent;
            resolveBlock(rState, rRequest.maKey);
            if (bNamedStale)
            {
                BlockState& rBlock = aIterator->second;
                rBlock.mnAskedVersion = rBlock.mnVersion;
            }
        }
        // A whole answer compares every object again, which repairs changes that came without a
        // hint.
        if (!bDelta && !bPush)
            rState.mbObjectsDirty = true;
        resolveObjects(rState);
        resolveSheet(rState);
        aTextEdits = writeTextEdits(nTab);

        // A push carries the blocks changed since the last one from their content, which a block
        // built by a request in between may have dropped since.
        if (bPush)
        {
            const sal_uInt64 nSince = bDelta ? sal_uInt64(nFrom) : 0;
            for (auto& [rKey, rBlock] : rState.maBlocks)
            {
                if (isPushed(rBlock, nSince) && !rBlock.mbContentHeld)
                    resolveBlock(rState, rKey);
            }
        }
    };
    aCallbacks.maIsPushDue = [&]()
    {
        // A push also names the blocks that became stale since the last one, tells the rows and
        // columns that moved, and carries a text edit that changed.
        const bool bNewStale
            = std::ranges::any_of(rState.maBlocks, [](const auto& rEntry)
                                  { return rEntry.second.mbDirty && !rEntry.second.mbStaleSent; });
        return aTextEdits != rState.maLastTextEdits || rState.mbTextEditChanged || bNewStale
               || !rState.maShifts.empty();
    };
    aCallbacks.maWriteHeader = [&](bool bDelta)
    {
        svx::vector::writeAnswerHeader(rWriter, bDelta, nMode, rState.maPartId,
                                       maResources.getEpoch());
        rWriter.put("docType", "spreadsheet");
        if (oRequestId)
            rWriter.put("requestId", *oRequestId);
        if (!bPush)
        {
            // The blocks asked for, so the client knows which it has current even when it forgot
            // the request before the answer came.
            auto aAsked = rWriter.startArray("blocks");
            for (const BlockRequest& rRequest : rBlocks)
                rWriter.putSimpleValue(
                    rtl::Concat2View(OUString::number(rRequest.maKey.first) + ":"
                                     + OUString::number(rRequest.maKey.second)));
        }
    };
    // The order of the drawing objects follows the blocks, and a whole answer carries it too, so
    // it is written with the entries.
    aCallbacks.maWriteEntries = [&](sal_Int64 nFrom)
    {
        const bool bDelta = nFrom >= 0;
        const sal_uInt64 nSince = bDelta ? sal_uInt64(nFrom) : 0;
        auto isNew = [&](sal_uInt64 nVersion) { return !bDelta || nVersion > nSince; };

        rWriter.put("blockRows", sal_Int32(constBlockRows));
        rWriter.put("blockColumns", sal_Int32(constBlockColumns));

        if (isNew(rState.maSheet.mnVersion))
            rWriter.putRaw(Concat2View("\"sheet\": " + rState.maSheet.maContent));

        // The text styles that the cell text written here names.
        std::set<sal_Int32> aTextStyles;
        {
            auto aObjects = rWriter.startArray("objects");
            if (bPush)
            {
                // A push carries each block with a part changed after the last push. A client
                // holds a block from its first write or later, so parts of that write are left
                // out, and a block built since the last push is not written. Neither are the
                // parts a client asked for after a push had named the block stale.
                for (const auto& [rKey, rBlock] : rState.maBlocks)
                {
                    if (isPushed(rBlock, nSince))
                        writeBlockEntry(rWriter, rState, rKey, rBlock,
                                        pushedFrom(rBlock, nSince), aTextStyles);
                }
            }
            else
            {
                // A pull carries the requested blocks, apart from those the client has up to date.
                for (const BlockRequest& rRequest : rBlocks)
                {
                    auto aIterator = rState.maBlocks.find(rRequest.maKey);
                    if (aIterator == rState.maBlocks.end())
                        continue;
                    if (rRequest.moHeldVersion
                        && *rRequest.moHeldVersion >= aIterator->second.mnVersion)
                        continue;
                    writeBlockEntry(rWriter, rState, rRequest.maKey, aIterator->second,
                                    rRequest.moHeldVersion.value_or(0), aTextStyles);
                }
            }
        }

        if (!aTextStyles.empty())
        {
            auto aStyles = rWriter.startNode("textStyles");
            for (const sal_Int32 nStyle : aTextStyles)
                rWriter.putRaw(Concat2View("\"" + OString::number(nStyle)
                                           + "\": " + maTextStyles.fieldsOf(nStyle)));
        }

        // A pull names the blocks that it built only in the rows a view shows, and the client asks
        // for each of them again for the other rows.
        if (!aPartlyBuilt.empty())
        {
            auto aStale = rWriter.startArray("stale");
            for (const BlockKey& rKey : aPartlyBuilt)
            {
                // A block named twice in the request is built whole for the second time.
                BlockState& rBlock = rState.maBlocks[rKey];
                if (!rBlock.mbDirty)
                    continue;
                rWriter.putSimpleValue(rtl::Concat2View(OUString::number(rKey.first) + ":"
                                                        + OUString::number(rKey.second)));
                rBlock.mbStaleSent = true;
            }
        }

        // A push names the held blocks that were not built again since the last push, once. A
        // client asks for the ones it shows, and does not take the versions of the pushes for
        // them.
        if (bPush)
        {
            writeStaleBlocks(rWriter, rState, nSince);
            for (auto& [rKey, rBlock] : rState.maBlocks)
            {
                if (rBlock.mbDirty)
                    rBlock.mbStaleSent = true;
            }
        }

        // A push tells the rows and columns moved since the last one, once.
        if (bPush && !rState.maShifts.empty())
        {
            auto aShifts = rWriter.startArray("shifts");
            for (const Shift& rShift : rState.maShifts)
            {
                auto aShift = rWriter.startStruct();
                rWriter.put("axis", rShift.mbRows ? "rows" : "columns");
                rWriter.put("at", sal_Int32(rShift.mnAt));
                rWriter.put("by", sal_Int32(rShift.mnBy));
                auto aAcross = rWriter.startArray("across");
                rWriter.putSimpleValue(sal_Int32(rShift.mnAcrossFirst));
                rWriter.putSimpleValue(sal_Int32(rShift.mnAcrossLast));
            }
            rState.maShifts.clear();
        }

        if (isNew(rState.maObjectBlocks.mnVersion))
            rWriter.putRaw(Concat2View("\"objectBlocks\": " + rState.maObjectBlocks.maContent));

        if (isNew(rState.maVersions.getOrderVersion()))
        {
            auto aOrder = rWriter.startArray("drawOrder");
            for (const sal_uInt64 nId : rState.maObjectOrder)
                rWriter.putSimpleValue(sal_Int64(nId));
        }

        // The text edits are always sent whole, so they list only the edits that are open.
        rWriter.putRaw(Concat2View("\"textEdits\": " + aTextEdits));

        // The text edits the readers hold go with the mark. The first pull sets the version
        // pushes count from, and no client holds an older one.
        if (bPush || !rState.maVersions.isServed())
            rState.maLastTextEdits = aTextEdits;
        if (bPush)
            rState.mbTextEditChanged = false;
    };

    if (svx::vector::writePart(rWriter, rState.maVersions, nSinceVersion, bPush, aCallbacks))
        dropOldContent();
}

void VectorContent::writeBlockEntry(tools::JsonWriter& rWriter, const SheetState& rState,
                                    const BlockKey& rKey, const BlockState& rBlock,
                                    sal_uInt64 nFrom, std::set<sal_Int32>& rTextStyles)
{
    const sal_Int32 nStartRow = rKey.first * constBlockRows;
    auto aEntry = rWriter.startStruct();
    rWriter.put("kind", "cells");
    rWriter.put("blockRow", rKey.first);
    rWriter.put("blockColumn", rKey.second);
    rWriter.put("startRow", nStartRow);
    rWriter.put("startColumn", sal_Int32(rKey.second * constBlockColumns));
    rWriter.put("endRow", sal_Int32((rKey.first + 1) * constBlockRows - 1));
    rWriter.put("endColumn", sal_Int32((rKey.second + 1) * constBlockColumns - 1));
    rWriter.put("version", sal_Int64(rBlock.mnVersion));
    rWriter.put("from", sal_Int64(nFrom));
    rWriter.putRaw(Concat2View("\"bounds\": " + rBlock.maBounds));

    // Parts changed after nFrom are written. An emptied part is written empty, except at nFrom 0,
    // which names no earlier content of the block.
    auto isWritten = [nFrom](const EntryState& rPart)
    { return rPart.mnVersion > nFrom && (nFrom > 0 || rPart.mnHash != 0); };
    // The held JSON comes out of its compression once, for the first part written.
    std::optional<std::vector<OString>> oParts;
    auto writePart = [&rWriter, &rTextStyles, &rBlock, &oParts](const EntryState& rPart,
                                                                size_t nPart)
    {
        if (!oParts)
            oParts = unpackContent(rBlock);
        const OString aContent = nPart < oParts->size() ? (*oParts)[nPart] : OString();
        rTextStyles.insert(rPart.maTextStyles.begin(), rPart.maTextStyles.end());
        rWriter.put("version", sal_Int64(rPart.mnVersion));
        rWriter.putRaw(
            Concat2View("\"content\": " + (aContent.isEmpty() ? "{}"_ostr : aContent)));
    };

    if (isWritten(rBlock.maBorders))
    {
        auto aBorders = rWriter.startNode("borders");
        writePart(rBlock.maBorders, 0);
    }
    {
        auto aRows = rWriter.startArray("rows");
        for (size_t nIndex = 0; nIndex < rBlock.maRows.size(); ++nIndex)
        {
            const EntryState& rRow = rBlock.maRows[nIndex];
            if (!isWritten(rRow))
                continue;
            auto aRow = rWriter.startStruct();
            rWriter.put("row", sal_Int32(nStartRow + nIndex));
            writePart(rRow, nIndex + 1);
        }
    }

    // The objects anchored in the block that changed after nFrom, in the draw order, and the
    // objects that left the block after it. From 0 nothing was held, so nothing has left.
    {
        auto aObjects = rWriter.startArray("objects");
        for (const sal_uInt64 nId : rState.maObjectOrder)
        {
            auto aIterator = rState.maObjects.find(nId);
            if (aIterator == rState.maObjects.end() || aIterator->second.maBlock != rKey
                || aIterator->second.maEntry.mnVersion <= nFrom)
                continue;
            writeObjectEntry(rWriter, nId, aIterator->second.maEntry);
        }
    }
    if (nFrom > 0)
    {
        auto aRemoved = rWriter.startArray("removed");
        for (auto aIterator = rState.maRemovedObjects.lower_bound({ rKey, 0 });
             aIterator != rState.maRemovedObjects.end() && aIterator->first.first == rKey;
             ++aIterator)
        {
            if (aIterator->second > nFrom)
                rWriter.putSimpleValue(sal_Int64(aIterator->first.second));
        }
    }
}

void VectorContent::writeObjectOnNoSheet(tools::JsonWriter& rWriter, SCTAB nTab,
                                         SdrObject& rObject)
{
    auto aEntry = rWriter.startStruct();
    Primitive2dJsonProcessor aProcessor(rWriter);
    aProcessor.setScaleFactor(constTwipsPerMm100);
    maResources.attachTo(aProcessor);

    geometry::ViewInformation2D aViewInformation;
    ScDrawLayer* pDrawLayer = mrDocShell.GetDocument().GetDrawLayer();
    if (SdrPage* pPage = pDrawLayer ? pDrawLayer->GetPage(static_cast<sal_uInt16>(nTab)) : nullptr)
        aViewInformation.setVisualizedPage(GetXDrawPageForSdrPage(pPage));
    aProcessor.setViewInformation2D(aViewInformation);

    svx::vector::ObjectContent aContent;
    svx::vector::describeObject(rObject, aContent, aViewInformation);

    // The object has no id until it is inserted.
    rWriter.put("id", sal_Int64(0));
    rWriter.put("name", aContent.maName);
    rWriter.put("parent", sal_Int64(0));
    svx::vector::writeEntryGeometry(rWriter, aContent, aProcessor);
}

void VectorContent::writeObjectEntry(tools::JsonWriter& rWriter, sal_uInt64 nId,
                                     const EntryState& rEntry)
{
    auto aEntry = rWriter.startStruct();
    rWriter.put("kind", "drawing");
    rWriter.put("id", sal_Int64(nId));
    rWriter.put("version", sal_Int64(rEntry.mnVersion));
    rWriter.putRaw(Concat2View("\"content\": " + rEntry.maContent));
}

SCROW VectorContent::rowAt(const ScDocument& rDocument, SCTAB nTab, tools::Long nTwips)
{
    const SCROW nRow = rDocument.GetRowForHeight(nTab, nTwips);
    return nRow < 0 ? rDocument.MaxRow() : nRow;
}

SCCOL VectorContent::columnAt(const ScDocument& rDocument, SCTAB nTab, tools::Long nTwips)
{
    tools::Long nEnd = 0;
    for (SCCOL nColumn = 0; nColumn <= rDocument.MaxCol(); ++nColumn)
    {
        nEnd += rDocument.GetColWidth(nColumn, nTab, /*bHiddenAsZero*/ true);
        if (nEnd > nTwips)
            return nColumn;
    }
    return rDocument.MaxCol();
}

std::vector<VectorContent::BlockRange> VectorContent::shownBlocks(SCTAB nTab) const
{
    std::vector<BlockRange> aShown;
    for (SfxViewShell* pShell = SfxViewShell::GetFirst(false); pShell;
         pShell = SfxViewShell::GetNext(*pShell, false))
    {
        if (pShell->GetObjectShell() != &mrDocShell)
            continue;
        if (const auto* pTabViewShell = dynamic_cast<const ScTabViewShell*>(pShell))
            addShownBlocks(aShown, *pTabViewShell, nTab);
    }
    return aShown;
}

void VectorContent::addShownBlocks(std::vector<BlockRange>& rShown,
                                   const ScTabViewShell& rViewShell, SCTAB nTab) const
{
    const ScDocument& rDocument = mrDocShell.GetDocument();
    const ScViewData& rViewData = rViewShell.GetViewData();
    const tools::Rectangle& rArea = rViewData.getKitVisibleArea();
    if (rViewData.CurrentTabForData() != nTab || rArea.IsEmpty())
        return;
    // The client gives its area in tile twips, which round each row and column to whole
    // pixels, so they drift away from the print twips of the document further down.
    const Point aTopLeft = rViewData.GetPrintTwipsPosFromTileTwips(rArea.TopLeft());
    const Point aBottomRight = rViewData.GetPrintTwipsPosFromTileTwips(rArea.BottomRight());
    const SCROW nTopRow = rowAt(rDocument, nTab, aTopLeft.Y());
    const SCROW nBottomRow = rowAt(rDocument, nTab, aBottomRight.Y());
    const SCCOL nLeftColumn = columnAt(rDocument, nTab, aTopLeft.X());
    const SCCOL nRightColumn = columnAt(rDocument, nTab, aBottomRight.X());
    const sal_Int32 nTopBlockRow = nTopRow / constBlockRows;
    const sal_Int32 nBottomBlockRow = nBottomRow / constBlockRows;

    // Frozen rows and columns stay in view wherever the view scrolls to.
    const SCCOLROW nFrozenRows = rViewData.GetKitSheetFreezeIndex(false);
    const SCCOLROW nFrozenColumns = rViewData.GetKitSheetFreezeIndex(true);
    const sal_Int32 nFrozenBlockRow = (nFrozenRows - 1) / constBlockRows;
    const sal_Int32 nFrozenBlockColumn = (nFrozenColumns - 1) / constBlockColumns;

    // The text of a merged area is in the row of its first cell, which can be above the view.
    // The browser holds one more block above. It asks for a block further up only when a block
    // in view names it as drawing a merged area into it, so such a block does not count as shown.
    SCCOL nMergeColumn = nFrozenColumns > 0 ? 0 : nLeftColumn;
    SCROW nMergeRow = nTopRow;
    rDocument.ExtendOverlapped(nMergeColumn, nMergeRow, nRightColumn, nTopRow, nTab);
    const SCROW nFirstShownRow
        = std::max<SCROW>(nMergeRow, std::max<sal_Int32>(0, nTopBlockRow - 1) * constBlockRows);

    // The browser draws from one more block left and right, because text overflows sideways,
    // and from one more block right of the frozen columns too.
    std::vector<std::pair<sal_Int32, sal_Int32>> aColumns{
        { std::max<sal_Int32>(0, nLeftColumn / constBlockColumns - 1),
          nRightColumn / constBlockColumns + 1 }
    };
    if (nFrozenColumns > 0)
        aColumns.emplace_back(0, nFrozenBlockColumn + 1);
    for (const auto& [nFirstColumn, nLastColumn] : aColumns)
    {
        rShown.push_back({ nFirstShownRow / constBlockRows, nBottomBlockRow, nFirstColumn,
                           nLastColumn, nFirstShownRow, nBottomRow });
        if (nFrozenRows > 0)
            rShown.push_back({ 0, nFrozenBlockRow, nFirstColumn, nLastColumn, 0, nFrozenRows - 1 });
    }
}

sal_uInt64 VectorContent::BlockRange::shownRows(sal_Int32 nBlockRow) const
{
    const SCROW nStartRow = nBlockRow * constBlockRows;
    const SCROW nFirst = std::max(mnFirstShownRow, nStartRow);
    const SCROW nLast = std::min<SCROW>(mnLastShownRow, nStartRow + constBlockRows - 1);
    if (nFirst > nLast)
        return 0;
    return rowBits(nFirst - nStartRow, nLast - nStartRow);
}

void VectorContent::resolveDirtyBlocks(SheetState& rState, bool bPush)
{
    // The blocks already named stale wait for the clients to ask for them, so they do not count
    // against the ones changed since. A push builds their changed rows that a view shows, which
    // can be rows built before and changed again. An answer leaves them to the requests.
    std::vector<BlockKey> aDirty;
    size_t nNewDirty = 0;
    for (const auto& [rKey, rBlock] : rState.maBlocks)
    {
        if (!rBlock.mbDirty || (rBlock.mbStaleSent && !bPush))
            continue;
        aDirty.push_back(rKey);
        if (!rBlock.mbStaleSent)
            ++nNewDirty;
    }
    if (aDirty.empty())
        return;
    // Only the changed rows a view shows are built, so the push that brings them is not held up
    // by rows out of view. The others wait for the clients, which ask for the blocks as their
    // views come near them.
    const std::vector<BlockRange> aShown = shownBlocks(rState.mnTab);
    const bool bShownOnly = !aShown.empty() || nNewDirty > constEagerBlocks;
    for (const BlockKey& rKey : aDirty)
    {
        sal_uInt64 nRows = bShownOnly || rState.maBlocks[rKey].mbStaleSent ? 0 : constAllRows;
        for (const BlockRange& rRange : aShown)
        {
            if (rRange.holds(rKey))
                nRows |= rRange.shownRows(rKey.first);
        }
        if (nRows == 0)
            continue;
        // The browser moves only the blocks older than a shift, so a block that it reaches is
        // built whole, or its rows out of view would stay where they were.
        if (isShifted(rState, rKey))
            nRows = constAllRows;
        resolveBlock(rState, rKey, nRows);
    }
}

sal_uInt64 VectorContent::firstBuiltRows(const SheetState& rState, const BlockKey& rKey,
                                         const std::vector<BlockRange>& rShown)
{
    // A block that comes into view is built first in the rows the view shows, so the answer is not
    // held up by the rows out of view. That needs the visible area of the view before its
    // request. A client that sends it later gets the whole block, which is slower but right.
    sal_uInt64 nRows = 0;
    for (const BlockRange& rRange : rShown)
    {
        if (rRange.holds(rKey))
            nRows |= rRange.shownRows(rKey.first);
    }
    // The browser moves only the blocks older than a shift, as for the blocks built for a push.
    if (nRows == 0 || isShifted(rState, rKey))
        return constAllRows;
    return nRows;
}

bool VectorContent::isShifted(const SheetState& rState, const BlockKey& rKey)
{
    const SCROW nStartRow = rKey.first * constBlockRows;
    const SCCOL nStartColumn = rKey.second * constBlockColumns;
    for (const Shift& rShift : rState.maShifts)
    {
        // The cells from the first removed or inserted row or column on changed.
        const SCCOLROW nFirstMoved = rShift.mnAt + std::min<SCCOLROW>(rShift.mnBy, 0);
        const SCCOLROW nStart = rShift.mbRows ? nStartRow : nStartColumn;
        const SCCOLROW nEnd = nStart + (rShift.mbRows ? constBlockRows : constBlockColumns) - 1;
        const SCCOLROW nAcrossStart = rShift.mbRows ? nStartColumn : nStartRow;
        const SCCOLROW nAcrossEnd
            = nAcrossStart + (rShift.mbRows ? constBlockColumns : constBlockRows) - 1;
        if (nEnd >= nFirstMoved && nAcrossEnd >= rShift.mnAcrossFirst
            && nAcrossStart <= rShift.mnAcrossLast)
            return true;
    }
    return false;
}

bool VectorContent::isPushed(const BlockState& rBlock, sal_uInt64 nSince)
{
    return rBlock.mnVersion > pushedFrom(rBlock, nSince);
}

sal_uInt64 VectorContent::pushedFrom(const BlockState& rBlock, sal_uInt64 nSince)
{
    return std::max({ nSince, rBlock.mnCreatedVersion, rBlock.mnAskedVersion });
}

void VectorContent::writeStaleBlocks(tools::JsonWriter& rWriter, const SheetState& rState,
                                     sal_uInt64 nSince)
{
    auto aStale = rWriter.startArray("stale");
    for (const auto& [rKey, rBlock] : rState.maBlocks)
    {
        // An object in a block out of view may give it a new version before the block is built
        // again, and the push then writes its entry with only the object.
        if (rBlock.mbDirty && (!rBlock.mbStaleSent || isPushed(rBlock, nSince)))
            rWriter.putSimpleValue(
                rtl::Concat2View(OUString::number(rKey.first) + ":" + OUString::number(rKey.second)));
    }
}

sal_uInt64 VectorContent::contentHash(std::string_view rContent)
{
    if (rContent.empty())
        return 0;
    return std::hash<std::string_view>{}(rContent);
}

void VectorContent::packContent(BlockState& rBlock, const std::vector<OString>& rParts)
{
    OStringBuffer aJoined;
    std::vector<sal_Int32> aPartEnds;
    aPartEnds.reserve(rParts.size());
    for (const OString& rPart : rParts)
    {
        aJoined.append(rPart);
        aPartEnds.push_back(aJoined.getLength());
    }

    std::vector<char> aPacked(ZSTD_compressBound(aJoined.getLength()));
    const size_t nPacked = ZSTD_compress(aPacked.data(), aPacked.size(), aJoined.getStr(),
                                         aJoined.getLength(), constContentCompressionLevel);
    if (ZSTD_isError(nPacked))
    {
        // Without its content the block is built again whole when it is asked for.
        SAL_WARN("sc", "VectorContent: compressing a block failed: " << ZSTD_getErrorName(nPacked));
        rBlock.maPacked = std::vector<char>();
        rBlock.maPartEnds.clear();
        rBlock.mnContentBytes = 0;
        rBlock.mbContentHeld = false;
        return;
    }
    aPacked.resize(nPacked);
    aPacked.shrink_to_fit();
    rBlock.maPacked = std::move(aPacked);
    rBlock.maPartEnds = std::move(aPartEnds);
    rBlock.mnContentBytes = nPacked;
    rBlock.mbContentHeld = true;
}

std::vector<OString> VectorContent::unpackContent(const BlockState& rBlock)
{
    if (!rBlock.mbContentHeld || rBlock.maPartEnds.empty())
        return {};
    const sal_Int32 nSize = rBlock.maPartEnds.back();
    std::vector<char> aJoined(nSize);
    const size_t nUnpacked = ZSTD_decompress(aJoined.data(), aJoined.size(),
                                             rBlock.maPacked.data(), rBlock.maPacked.size());
    if (ZSTD_isError(nUnpacked) || nUnpacked != o3tl::make_unsigned(nSize))
    {
        SAL_WARN("sc", "VectorContent: the content of a block does not decompress");
        return std::vector<OString>(rBlock.maPartEnds.size());
    }
    std::vector<OString> aParts;
    aParts.reserve(rBlock.maPartEnds.size());
    sal_Int32 nStart = 0;
    for (const sal_Int32 nEnd : rBlock.maPartEnds)
    {
        aParts.emplace_back(aJoined.data() + nStart, nEnd - nStart);
        nStart = nEnd;
    }
    return aParts;
}

size_t VectorContent::heldContentBytes() const
{
    size_t nBytes = 0;
    for (const auto& rSheet : maSheets)
        for (const auto& rEntry : rSheet.second.maBlocks)
            nBytes += rEntry.second.mnContentBytes;
    return nBytes;
}

void VectorContent::dropOldContent()
{
    std::vector<std::pair<sal_uInt64, BlockState*>> aHeld;
    size_t nBytes = 0;
    for (auto& rSheet : maSheets)
    {
        for (auto& [rKey, rBlock] : rSheet.second.maBlocks)
        {
            if (!rBlock.mbContentHeld)
                continue;
            aHeld.emplace_back(rBlock.mnLastUse, &rBlock);
            nBytes += rBlock.mnContentBytes;
        }
    }
    if (nBytes <= mnHeldContentBudget)
        return;
    std::sort(aHeld.begin(), aHeld.end(),
              [](const auto& rFirst, const auto& rSecond) { return rFirst.first < rSecond.first; });
    for (const auto& rUse : aHeld)
    {
        if (nBytes <= mnHeldContentBudget)
            break;
        BlockState& rBlock = *rUse.second;
        rBlock.maPacked = std::vector<char>();
        rBlock.maPartEnds.clear();
        nBytes -= rBlock.mnContentBytes;
        rBlock.mnContentBytes = 0;
        rBlock.mbContentHeld = false;
    }
}

void VectorContent::resolveBlock(SheetState& rState, const BlockKey& rKey, sal_uInt64 nRows)
{
    auto aIterator = rState.maBlocks.find(rKey);
    if (aIterator != rState.maBlocks.end() && !aIterator->second.mbDirty
        && aIterator->second.mbContentHeld)
    {
        aIterator->second.mnLastUse = ++mnUseCount;
        return;
    }

    // Clear the marks of the rows built before the build, so a hint during the write marks them
    // again. A block written before is built again in the rows that may have changed and are
    // asked for, and a new one in the rows asked for, with the others marked. A block whose
    // content was dropped is built whole, to hold it again.
    BlockState& rBlock = rState.maBlocks[rKey];
    sal_uInt64 nBuiltRows = constAllRows;
    if (rBlock.mnVersion != 0 && rBlock.mbContentHeld)
    {
        nBuiltRows = rBlock.mnDirtyRows & nRows;
        if (nBuiltRows == 0)
            return;
    }
    else if (rBlock.mnVersion == 0)
    {
        nBuiltRows = nRows;
        rBlock.mnDirtyRows = constAllRows;
    }
    rBlock.mnDirtyRows &= ~nBuiltRows;
    rBlock.mbDirty = rBlock.mnDirtyRows != 0;

    // Finding overflowing text walks the row of the block across empty columns, so the far
    // blocks found are kept until a change in the columns walked. A change in the block itself is
    // the common one, and keeps them.
    ScDocument& rDocument = mrDocShell.GetDocument();
    if (!rBlock.moFromLeft)
        rBlock.moFromLeft = overflowSources(rDocument, rState.mnTab, rKey, false);
    if (!rBlock.moFromRight)
        rBlock.moFromRight = overflowSources(rDocument, rState.mnTab, rKey, true);
    std::set<BlockKey> aReachingBlocks = reachingBlocks(rDocument, rState.mnTab, rKey);
    aReachingBlocks.insert(rBlock.moFromLeft->maBlocks.begin(), rBlock.moFromLeft->maBlocks.end());
    aReachingBlocks.insert(rBlock.moFromRight->maBlocks.begin(),
                           rBlock.moFromRight->maBlocks.end());
    BlockContent aContent = writeBlockContent(rState, rKey, nBuiltRows, aReachingBlocks);

    // The held content tells whether a part changed, or its hash where the content was dropped.
    // Part 0 is the borders, and part n + 1 row n.
    std::vector<OString> aParts = unpackContent(rBlock);
    const size_t nHeldParts = aParts.size();
    auto isChanged = [&aParts, nHeldParts](size_t nPart, const EntryState& rOld,
                                           const EntryState& rNew)
    {
        if (nPart < nHeldParts)
            return aParts[nPart] != rNew.maContent;
        return rOld.mnHash != rNew.mnHash;
    };
    rBlock.maRows.resize(aContent.maRows.size());
    std::vector<size_t> aChangedRows;
    for (size_t nIndex = 0; nIndex < aContent.maRows.size(); ++nIndex)
    {
        if (isBuiltRow(nBuiltRows, nIndex)
            && isChanged(nIndex + 1, rBlock.maRows[nIndex], aContent.maRows[nIndex]))
            aChangedRows.push_back(nIndex);
    }
    const bool bBordersChanged = isChanged(0, rBlock.maBorders, aContent.maBorders);

    // The built parts take their content, with the versions they had, and the block holds the
    // content of every part compressed again.
    aParts.resize(aContent.maRows.size() + 1);
    auto takeContent = [&aParts](size_t nPart, EntryState& rPart, EntryState& rNew)
    {
        aParts[nPart] = std::move(rNew.maContent);
        rPart.mnHash = rNew.mnHash;
        rPart.maTextStyles = std::move(rNew.maTextStyles);
    };
    for (size_t nIndex = 0; nIndex < aContent.maRows.size(); ++nIndex)
    {
        if (isBuiltRow(nBuiltRows, nIndex))
            takeContent(nIndex + 1, rBlock.maRows[nIndex], aContent.maRows[nIndex]);
    }
    takeContent(0, rBlock.maBorders, aContent.maBorders);
    packContent(rBlock, aParts);
    rBlock.mnLastUse = ++mnUseCount;

    // Changed parts take the next version. A new empty block takes it too, so a client can hold it.
    if (rBlock.mnVersion != 0 && aChangedRows.empty() && !bBordersChanged
        && rBlock.maBounds == aContent.maBounds)
        return;

    const sal_uInt64 nVersion = rState.maVersions.countUp();
    if (rBlock.mnVersion == 0)
        rBlock.mnCreatedVersion = nVersion;
    for (size_t nIndex : aChangedRows)
        rBlock.maRows[nIndex].mnVersion = nVersion;
    if (bBordersChanged)
        rBlock.maBorders.mnVersion = nVersion;
    rBlock.maBounds = std::move(aContent.maBounds);
    rBlock.mnVersion = nVersion;
}

VectorContent::BlockContent
VectorContent::writeBlockContent(const SheetState& rState, const BlockKey& rKey,
                                 sal_uInt64 nRows, const std::set<BlockKey>& rReachingBlocks)
{
    ScDocument& rDocument = mrDocShell.GetDocument();
    const SCTAB nTab = rState.mnTab;
    const SCROW nStartRow = rKey.first * constBlockRows;
    const SCCOL nStartColumn = rKey.second * constBlockColumns;
    const SCROW nEndRow = std::min<SCROW>(nStartRow + constBlockRows - 1, rDocument.MaxRow());
    const SCCOL nEndColumn
        = std::min<SCCOL>(nStartColumn + constBlockColumns - 1, rDocument.MaxCol());
    std::vector<bool> aContentRows(nEndRow - nStartRow + 1);
    for (size_t nIndex = 0; nIndex < aContentRows.size(); ++nIndex)
        aContentRows[nIndex] = isBuiltRow(nRows, nIndex);

    const ScViewOptions& rOptions = rDocument.GetViewOptions();
    const svtools::ColorConfig& rColors = ScModule::get()->GetColorConfig();
    CellPrimitiveSettings aSettings;
    aSettings.mbShowFormulas = rOptions.GetOption(sc::ViewOption::FORMULAS);
    aSettings.mbShowNullValues = rOptions.GetOption(sc::ViewOption::NULLVALS);
    aSettings.mbFormulaMarks = rOptions.GetOption(sc::ViewOption::FORMULAS_MARKS);
    aSettings.mbFormulaErrorMarks = true;
    aSettings.mbClipMarks = rColors.GetColorValue(svtools::CALCTEXTOVERFLOW).bIsVisible;
    aSettings.mbButtons = true;
    // A block holds the text of its own cells, which can overflow into the blocks next to it.
    aSettings.mbTextFromOutside = false;
    // Every view draws the same content, so each chooses the automatic font colors for itself.
    aSettings.mbAutomaticColors = true;
    // The browser draws the content at any zoom, so a mark that keeps a size in pixels gets its
    // size at 100%.
    aSettings.mfPixelSize = constPixelTwips;
    aSettings.maDocumentColor = rColors.GetColorValue(svtools::DOCCOLOR).nColor;
    aSettings.maFontColor = rColors.GetColorValue(svtools::FONTCOLOR).nColor;
    aSettings.maClipMarkColor = rColors.GetColorValue(svtools::CALCTEXTOVERFLOW).nColor;

    const CellGeometry aGeometry(rDocument, nTab, nStartColumn, nStartRow);
    CellPrimitiveBuilder aBuilder(rDocument, nTab, aGeometry, std::move(aSettings));
    const CellPrimitiveRows aRows = aBuilder.buildRows(nStartColumn, nStartRow, nEndColumn, nEndRow,
                                                       std::move(aContentRows));

    BlockContent aContent;
    // The block covers its cells, and its content may reach out of them.
    {
        tools::JsonWriter aWriter;
        const basegfx::B2DRange aBounds
            = aGeometry.getRange(nStartColumn, nStartRow, nEndColumn, nEndRow);
        sc::CellPositionJsonProcessor aCells(aWriter, rDocument, nTab, nStartColumn, nStartRow);
        aCells.writeCellRangeFields(aWriter, aBounds);
        aContent.maBounds = aWriter.finishAndGetAsOString();
    }
    // Positions relative to the cells start from the first cell of the block.
    // The whole block part names the far blocks that draw into the block, because it is built
    // for every row of the block at each write.
    writeLayers(aRows.maRange, nTab, nStartColumn, nStartRow, aContent.maBorders.maContent,
                aContent.maBorders.maTextStyles, rReachingBlocks);
    aContent.maBorders.mnHash = contentHash(aContent.maBorders.maContent);
    aContent.maRows.resize(aRows.maRows.size());
    for (size_t nIndex = 0; nIndex < aContent.maRows.size(); ++nIndex)
    {
        if (!isBuiltRow(nRows, nIndex))
            continue;
        EntryState& rRow = aContent.maRows[nIndex];
        writeLayers(aRows.maRows[nIndex], nTab, nStartColumn, nStartRow, rRow.maContent,
                    rRow.maTextStyles);
        rRow.mnHash = contentHash(rRow.maContent);
    }
    return aContent;
}

std::set<VectorContent::BlockKey> VectorContent::reachingBlocks(const ScDocument& rDocument,
                                                               SCTAB nTab, const BlockKey& rKey)
{
    std::set<BlockKey> aBlocks;
    if (rKey.first < 2 && rKey.second < 2)
        return aBlocks;
    const SCROW nStartRow = rKey.first * constBlockRows;
    const SCCOL nStartColumn = rKey.second * constBlockColumns;
    const SCROW nEndRow = std::min<SCROW>(nStartRow + constBlockRows - 1, rDocument.MaxRow());
    const SCCOL nEndColumn
        = std::min<SCCOL>(nStartColumn + constBlockColumns - 1, rDocument.MaxCol());

    auto addFirstCellBlock = [&](SCCOL nColumn, SCROW nRow)
    {
        if (!rDocument.GetAttr(nColumn, nRow, nTab, ATTR_MERGE_FLAG).IsOverlapped())
            return;
        SCCOL nFirstColumn = nColumn;
        SCROW nFirstRow = nRow;
        rDocument.ExtendOverlapped(nFirstColumn, nFirstRow, nColumn, nRow, nTab);
        const BlockKey aBlock = blockOf(nFirstColumn, nFirstRow);
        if (aBlock.first <= rKey.first - 2 || aBlock.second <= rKey.second - 2)
            aBlocks.insert(aBlock);
    };

    // A merged area from the left covers the first visible column of the block in the rows it
    // shows, and one from above covers the first visible row, so only these cells are looked at.
    SCCOL nColumn = nStartColumn;
    while (nColumn <= nEndColumn)
    {
        SCCOL nLastHidden = nColumn;
        if (!rDocument.ColHidden(nColumn, nTab, nullptr, &nLastHidden))
            break;
        nColumn = nLastHidden + 1;
    }
    if (nColumn > nEndColumn)
        return aBlocks;
    SCROW nFirstVisibleRow = -1;
    for (SCROW nRow = nStartRow; nRow <= nEndRow;)
    {
        SCROW nLastRow = nRow;
        const bool bHidden = rDocument.RowHidden(nRow, nTab, nullptr, &nLastRow);
        nLastRow = std::min(nLastRow, nEndRow);
        if (!bHidden)
        {
            if (nFirstVisibleRow < 0)
                nFirstVisibleRow = nRow;
            if (rKey.second >= 2
                && rDocument.HasAttrib(nColumn, nRow, nTab, nColumn, nLastRow, nTab,
                                       HasAttrFlags::Overlapped))
            {
                for (SCROW nVisibleRow = nRow; nVisibleRow <= nLastRow; ++nVisibleRow)
                    addFirstCellBlock(nColumn, nVisibleRow);
            }
        }
        nRow = nLastRow + 1;
    }
    if (nFirstVisibleRow >= 0 && rKey.first >= 2
        && rDocument.HasAttrib(nColumn, nFirstVisibleRow, nTab, nEndColumn, nFirstVisibleRow, nTab,
                               HasAttrFlags::Overlapped))
    {
        for (SCCOL nVisibleColumn = nColumn; nVisibleColumn <= nEndColumn; ++nVisibleColumn)
        {
            if (!rDocument.ColHidden(nVisibleColumn, nTab))
                addFirstCellBlock(nVisibleColumn, nFirstVisibleRow);
        }
    }
    return aBlocks;
}

VectorContent::OverflowSources VectorContent::overflowSources(ScDocument& rDocument, SCTAB nTab,
                                                              const BlockKey& rKey,
                                                              bool bFromRight)
{
    const SCROW nStartRow = rKey.first * constBlockRows;
    const SCCOL nStartColumn = rKey.second * constBlockColumns;
    const SCROW nEndRow = std::min<SCROW>(nStartRow + constBlockRows - 1, rDocument.MaxRow());
    const SCCOL nEndColumn
        = std::min<SCCOL>(nStartColumn + constBlockColumns - 1, rDocument.MaxCol());
    // Columns past the allocated ones hold neither text nor merged cells. A text typed there
    // later is still in the columns read, which run to the end of the sheet.
    const SCCOL nLastAllocated = rDocument.GetAllocatedColumnsCount(nTab) - 1;
    OverflowSources aSources;
    if (!bFromRight && rKey.second < 2)
    {
        // No block is far to the left, whatever the cells hold.
        aSources.mnFirstColumn = 0;
        aSources.mnLastColumn = -1;
        return aSources;
    }
    if (bFromRight && blockOf(nLastAllocated, 0).second < rKey.second + 2)
    {
        aSources.mnFirstColumn = nEndColumn + 1;
        aSources.mnLastColumn = rDocument.MaxCol();
        return aSources;
    }

    // Whether the cell lets text overflow through it.
    auto isPassable = [&rDocument, nTab](SCCOL nColumn, SCROW nRow)
    {
        if (rDocument.GetCellType(ScAddress(nColumn, nRow, nTab)) != CELLTYPE_NONE)
            return false;
        const ScPatternAttr* pPattern = rDocument.GetPattern(nColumn, nRow, nTab);
        return !pPattern->GetItem(ATTR_MERGE).IsMerged()
               && !pPattern->GetItem(ATTR_MERGE_FLAG).IsOverlapped();
    };
    // Whether the text of the cell may overflow towards the block over nDistance twips of empty
    // cells. Laying out the text costs too much here, so every character counts as wide as the
    // font is high. A conditional format can change the font and the alignment, and the portions
    // of a formatted text their font, so such a cell counts as overflowing whatever its length.
    auto mayOverflow = [&rDocument, nTab, bFromRight](SCCOL nColumn, SCROW nRow,
                                                      tools::Long nDistance)
    {
        const ScRefCellValue aCell(rDocument, ScAddress(nColumn, nRow, nTab));
        if (!aCell.hasString())
            return false;
        const ScPatternAttr* pPattern = rDocument.GetPattern(nColumn, nRow, nTab);
        if (!pPattern->GetItem(ATTR_CONDITIONAL).GetCondFormatData().empty())
            return true;
        const SvxCellHorJustify eJustify = pPattern->GetItem(ATTR_HOR_JUSTIFY).GetValue();
        if (pPattern->GetItem(ATTR_LINEBREAK).GetValue()
            || pPattern->GetItem(ATTR_SHRINKTOFIT).GetValue()
            || pPattern->GetItem(ATTR_STACKED).GetValue() || eJustify == SvxCellHorJustify::Block
            || eJustify == SvxCellHorJustify::Repeat)
            return false;
        const OUString aText = aCell.getString(rDocument);
        const SvxCellHorJustify eSide
            = sc::getAlignmentFromContext(eJustify, false, false, aText, *pPattern, nullptr,
                                          rDocument, nTab, false);
        if (eSide == (bFromRight ? SvxCellHorJustify::Left : SvxCellHorJustify::Right))
            return false;
        if (aCell.getType() == CELLTYPE_EDIT)
            return true;
        const tools::Long nFontHeight
            = std::max({ pPattern->GetItem(ATTR_FONT_HEIGHT).GetHeight(),
                         pPattern->GetItem(ATTR_CJK_FONT_HEIGHT).GetHeight(),
                         pPattern->GetItem(ATTR_CTL_FONT_HEIGHT).GetHeight() });
        // ScOutputData adds the indent on the right side as well as on the left.
        const tools::Long nIndent = pPattern->GetItem(ATTR_INDENT).GetValue();
        return nIndent + aText.getLength() * nFontHeight > nDistance;
    };

    // Text reaches the block over its first visible column from the left, and over its last one
    // from the right.
    SCCOL nEdge = bFromRight ? nEndColumn : nStartColumn;
    while (nEdge >= nStartColumn && nEdge <= nEndColumn)
    {
        SCCOL nFirstHidden = nEdge;
        SCCOL nLastHidden = nEdge;
        if (!rDocument.ColHidden(nEdge, nTab, &nFirstHidden, &nLastHidden))
            break;
        nEdge = bFromRight ? nFirstHidden - 1 : nLastHidden + 1;
    }
    aSources.mnFirstColumn = bFromRight ? nStartColumn : 0;
    aSources.mnLastColumn = bFromRight ? rDocument.MaxCol() : nEndColumn;
    if (nEdge < nStartColumn || nEdge > nEndColumn)
        return aSources;
    // The cells between the edge columns do not change what reaches the block.
    if (bFromRight)
        aSources.mnFirstColumn = nEdge;
    else
        aSources.mnLastColumn = nEdge;

    // The visible rows whose edge cell lets text from that side through.
    std::vector<SCROW> aOpenRows;
    for (SCROW nRow = nStartRow; nRow <= nEndRow;)
    {
        SCROW nLastRow = nRow;
        const bool bHidden = rDocument.RowHidden(nRow, nTab, nullptr, &nLastRow);
        nLastRow = std::min(nLastRow, nEndRow);
        if (!bHidden)
        {
            const bool bAllOpen
                = rDocument.IsEmptyData(nEdge, nRow, nEdge, nLastRow, nTab)
                  && !rDocument.HasAttrib(nEdge, nRow, nTab, nEdge, nLastRow, nTab,
                                          HasAttrFlags::Merged | HasAttrFlags::Overlapped);
            for (SCROW nVisibleRow = nRow; nVisibleRow <= nLastRow; ++nVisibleRow)
            {
                if (bAllOpen || isPassable(nEdge, nVisibleRow))
                    aOpenRows.push_back(nVisibleRow);
            }
        }
        nRow = nLastRow + 1;
    }

    // The text comes from the first cell with content on that side, so the walk stops in a row
    // at that cell. A whole column is looked at for the open rows at once, so an empty column
    // costs one look-up.
    const SCCOL nStep = bFromRight ? 1 : -1;
    SCCOL nColumn = bFromRight ? nEdge + 1 : std::min<SCCOL>(nEdge - 1, nLastAllocated);
    for (; nColumn >= 0 && nColumn <= nLastAllocated && !aOpenRows.empty(); nColumn += nStep)
    {
        const SCROW nFirst = aOpenRows.front();
        const SCROW nLast = aOpenRows.back();
        if (rDocument.IsEmptyData(nColumn, nFirst, nColumn, nLast, nTab)
            && !rDocument.HasAttrib(nColumn, nFirst, nTab, nColumn, nLast, nTab,
                                    HasAttrFlags::Merged | HasAttrFlags::Overlapped))
            continue;
        const sal_Int32 nBlockColumn = blockOf(nColumn, 0).second;
        const bool bFar = bFromRight ? nBlockColumn >= rKey.second + 2
                                     : nBlockColumn <= rKey.second - 2;
        const tools::Long nDistance
            = bFar ? (bFromRight ? rDocument.GetColWidth(nEdge + 1, nColumn, nTab)
                                 : rDocument.GetColWidth(nColumn, nEdge - 1, nTab))
                   : 0;
        // The text of a hidden column is not drawn, but its cells still stop the text behind.
        const bool bShown = bFar && !rDocument.ColHidden(nColumn, nTab);
        std::vector<SCROW> aStillOpen;
        for (const SCROW nRow : aOpenRows)
        {
            if (isPassable(nColumn, nRow))
                aStillOpen.push_back(nRow);
            else if (bShown && mayOverflow(nColumn, nRow, nDistance))
                aSources.maBlocks.insert(blockOf(nColumn, nRow));
        }
        aOpenRows.swap(aStillOpen);
    }
    // The walk read up to the column where the last open row closed.
    if (aOpenRows.empty())
    {
        if (bFromRight)
            aSources.mnLastColumn = nColumn - nStep;
        else
            aSources.mnFirstColumn = nColumn - nStep;
    }
    return aSources;
}

void VectorContent::resolveObjects(SheetState& rState)
{
    const SCTAB nTab = rState.mnTab;
    if (!rState.mbObjectsDirty && rState.maDirtyObjects.empty() && !rState.mbSizesChanged)
        return;
    // Clear the marks before the write, so a hint during it marks the objects again.
    const bool bAll = rState.mbObjectsDirty;
    const bool bSizesChanged = rState.mbSizesChanged;
    const std::set<sal_uInt64> aDirty = std::move(rState.maDirtyObjects);
    rState.mbObjectsDirty = false;
    rState.mbSizesChanged = false;
    rState.maDirtyObjects.clear();

    struct Written
    {
        OString maContent;
        ScAddress maAnchor;
        BlockKey maBlock;
        ScRange maCells;
        tools::Rectangle maPlace;
        tools::Rectangle maPaintedPlace;
    };
    std::vector<sal_uInt64> aOrder;
    std::unordered_map<sal_uInt64, Written> aContents;
    std::vector<cpo::uno::Reference<css::util::XModifyBroadcaster>> aCharts;

    const ScDocument& rDocument = mrDocShell.GetDocument();
    ScDrawLayer* pDrawLayer = mrDocShell.GetDocument().GetDrawLayer();
    SdrPage* pPage = pDrawLayer ? pDrawLayer->GetPage(static_cast<sal_uInt16>(nTab)) : nullptr;
    if (pPage)
    {
        for (const rtl::Reference<SdrObject>& pTop : *pPage)
        {
            const SdrLayerID nLayer = pTop->GetLayer();
            // Form controls are drawn by the client of their own, and hidden objects not at all.
            if (nLayer == SC_LAYER_HIDDEN || nLayer == SC_LAYER_CONTROLS || !pTop->IsVisible())
                continue;

            // Group members get their own entries after the group, naming it as their parent. A
            // group with members draws nothing itself. The members share the anchor of the group,
            // so they move together when a cell is rounded.
            const ScAddress aAnchor = anchorCellOf(rDocument, nTab, *pTop);
            const BlockKey aBlock = blockOf(aAnchor.Col(), aAnchor.Row());
            // In 1/100 mm, as the engine places an object anchored to a cell, so the place of
            // such an object stays exactly the same when its cell moves.
            const Point aAnchorStart
                = ScDrawLayer::GetCellRect(rDocument, aAnchor, /*bMergedCell*/ false).TopLeft();
            const Point aTwipsStart = cellStartTwips(rDocument, nTab, aAnchor);
            std::vector<SdrObject*> aObjects;
            collectObjects(*pTop, aObjects);

            for (SdrObject* pObject : aObjects)
            {
                const sal_uInt64 nId = pObject->GetUniqueID();
                aOrder.push_back(nId);
                tools::Rectangle aPlace = pObject->GetSnapRect();
                aPlace.Move(-aAnchorStart.X(), -aAnchorStart.Y());
                // An object that is held, anchored as before, in the same place from its anchor
                // cell and not marked keeps the content it was written with.
                auto aHeld = rState.maObjects.find(nId);
                if (!bAll && aHeld != rState.maObjects.end() && aHeld->second.maAnchor == aAnchor
                    && aHeld->second.maPlace == aPlace && !touchesAny(*pObject, aDirty))
                {
                    // Rows or columns inside the object can have changed size, so that it paints
                    // over other cells.
                    ScRange aCells = aHeld->second.maCells;
                    if (bSizesChanged)
                    {
                        tools::Rectangle aPainted = aHeld->second.maPaintedPlace;
                        aPainted.Move(aTwipsStart.X(), aTwipsStart.Y());
                        aCells = cellsOf(rDocument, nTab, aPainted, aAnchor);
                    }
                    aContents.emplace(nId, Written{ aHeld->second.maEntry.maContent, aAnchor,
                                                    aBlock, aCells, aPlace,
                                                    aHeld->second.maPaintedPlace });
                }
                else
                {
                    ScRange aCells;
                    tools::Rectangle aPaintedPlace;
                    OString aContent = writeObjectContent(*pObject, aAnchor, aCells, aPaintedPlace);
                    aContents.emplace(nId, Written{ std::move(aContent), aAnchor, aBlock, aCells,
                                                    aPlace, aPaintedPlace });
                }

                if (auto* pOle = dynamic_cast<SdrOle2Obj*>(pObject); pOle && pOle->IsChart())
                {
                    cpo::uno::Reference<css::util::XModifyBroadcaster> xChart(pOle->getXModel(),
                                                                              cpo::uno::UNO_QUERY);
                    if (xChart.is())
                    {
                        mxChartListener->listenTo(xChart, nTab);
                        aCharts.push_back(xChart);
                    }
                }
            }
        }
    }
    // A chart that left the sheet is no longer listened to.
    mxChartListener->keepOnly(nTab, aCharts);

    for (auto& [nId, rWritten] : aContents)
    {
        rState.maRemovedObjects.erase({ rWritten.maBlock, nId });
        auto aIterator = rState.maObjects.find(nId);
        if (aIterator != rState.maObjects.end()
            && aIterator->second.maEntry.maContent == rWritten.maContent
            && aIterator->second.maBlock == rWritten.maBlock)
        {
            // The cells painted over follow the row and column sizes, without a new version.
            aIterator->second.maCells = rWritten.maCells;
            aIterator->second.maPlace = rWritten.maPlace;
            aIterator->second.maPaintedPlace = rWritten.maPaintedPlace;
            continue;
        }
        const sal_uInt64 nVersion = rState.maVersions.countUp();
        if (aIterator != rState.maObjects.end() && aIterator->second.maBlock != rWritten.maBlock)
        {
            // The object moved to another block, and left the one it was in.
            rState.maRemovedObjects[{ aIterator->second.maBlock, nId }] = nVersion;
            bumpBlock(rState, aIterator->second.maBlock, nVersion);
        }
        ObjectState& rObject = rState.maObjects[nId];
        rObject.maEntry.maContent = std::move(rWritten.maContent);
        rObject.maEntry.mnVersion = nVersion;
        rObject.maAnchor = rWritten.maAnchor;
        rObject.maBlock = rWritten.maBlock;
        rObject.maCells = rWritten.maCells;
        rObject.maPlace = rWritten.maPlace;
        rObject.maPaintedPlace = rWritten.maPaintedPlace;
        bumpBlock(rState, rWritten.maBlock, nVersion);
    }

    for (auto aIterator = rState.maObjects.begin(); aIterator != rState.maObjects.end();)
    {
        if (aContents.find(aIterator->first) == aContents.end())
        {
            const sal_uInt64 nVersion = rState.maVersions.countUp();
            rState.maRemovedObjects[{ aIterator->second.maBlock, aIterator->first }] = nVersion;
            bumpBlock(rState, aIterator->second.maBlock, nVersion);
            aIterator = rState.maObjects.erase(aIterator);
        }
        else
            ++aIterator;
    }

    if (aOrder != rState.maObjectOrder || rState.maVersions.getOrderVersion() == 0)
    {
        rState.maObjectOrder = std::move(aOrder);
        rState.maVersions.countUpOrder();
    }

    // The blocks with objects, each with the cells all its objects paint over, so a client can
    // ask for the blocks whose objects reach into its view.
    std::map<BlockKey, ScRange> aBlockCells;
    for (const auto& [nId, rObject] : rState.maObjects)
    {
        auto [aIterator, bInserted] = aBlockCells.try_emplace(rObject.maBlock, rObject.maCells);
        if (!bInserted)
            aIterator->second.ExtendTo(rObject.maCells);
    }
    OString aBlocks;
    {
        tools::JsonWriter aWriter;
        {
            auto aArray = aWriter.startArray("blocks");
            for (const auto& [rKey, rCells] : aBlockCells)
            {
                auto aEntry = aWriter.startStruct();
                aWriter.put("blockRow", rKey.first);
                aWriter.put("blockColumn", rKey.second);
                aWriter.put("startColumn", sal_Int32(rCells.aStart.Col()));
                aWriter.put("startRow", sal_Int32(rCells.aStart.Row()));
                aWriter.put("endColumn", sal_Int32(rCells.aEnd.Col()));
                aWriter.put("endRow", sal_Int32(rCells.aEnd.Row()));
            }
        }
        // The array alone travels, as the value of "objectBlocks".
        const OString aDocument = aWriter.finishAndGetAsOString();
        const sal_Int32 nStart = aDocument.indexOf('[');
        const sal_Int32 nEnd = aDocument.lastIndexOf(']');
        aBlocks
            = nStart >= 0 && nEnd >= nStart ? aDocument.copy(nStart, nEnd - nStart + 1) : "[]"_ostr;
    }
    if (rState.maObjectBlocks.mnVersion == 0 || rState.maObjectBlocks.maContent != aBlocks)
    {
        rState.maObjectBlocks.maContent = std::move(aBlocks);
        rState.maObjectBlocks.mnVersion = rState.maVersions.countUp();
    }
}

void VectorContent::bumpBlock(SheetState& rState, const BlockKey& rKey, sal_uInt64 nVersion)
{
    auto aIterator = rState.maBlocks.find(rKey);
    if (aIterator != rState.maBlocks.end())
        aIterator->second.mnVersion = std::max(aIterator->second.mnVersion, nVersion);
}

OString VectorContent::writeObjectContent(SdrObject& rObject, const ScAddress& rAnchor,
                                          ScRange& rCells, tools::Rectangle& rPaintedPlace)
{
    tools::JsonWriter aWriter;
    Primitive2dJsonProcessor aProcessor(aWriter);
    // The drawing layer works in 1/100 mm.
    aProcessor.setScaleFactor(constTwipsPerMm100);
    maResources.attachTo(aProcessor);

    geometry::ViewInformation2D aViewInformation;
    if (SdrPage* pPage = rObject.getSdrPageFromSdrObject())
    {
        aViewInformation.setVisualizedPage(GetXDrawPageForSdrPage(pPage));
        // The shape under a text edit leaves out its text, which the entry for the edit draws.
        aViewInformation.setTextEditActive(
            anyShapeTextEditOn(static_cast<SCTAB>(pPage->GetPageNum())));
    }
    aProcessor.setViewInformation2D(aViewInformation);

    svx::vector::ObjectContent aContent;
    svx::vector::describeObject(rObject, aContent, aViewInformation);

    // The content is written from the top-left corner of the anchor cell, so a row or column
    // that changes size above or left of the object leaves the content as it is.
    const ScDocument& rDocument = mrDocShell.GetDocument();
    const SCTAB nTab = rAnchor.Tab();
    rCells = cellsOf(rDocument, nTab, aContent.maPaintedBox, rAnchor);
    const Point aAnchorTwips = cellStartTwips(rDocument, nTab, rAnchor);
    moveContent(aContent, Point(-aAnchorTwips.X(), -aAnchorTwips.Y()));
    rPaintedPlace = aContent.maPaintedBox;

    aWriter.put("layer", layerName(rObject.GetLayer()));
    aWriter.put("anchorColumn", sal_Int32(rAnchor.Col()));
    aWriter.put("anchorRow", sal_Int32(rAnchor.Row()));
    aWriter.put("name", aContent.maName);
    // The group the object sits in, 0 for an object directly on the sheet.
    aWriter.put("parent", sal_Int64(aContent.mnParentId));
    // The object shows none of its own text, and the entry of the edit draws what was typed.
    if (aContent.mbTextEdit)
        aWriter.put("textEdit", true);
    svx::vector::writeEntryGeometry(aWriter, aContent, aProcessor);
    return aWriter.finishAndGetAsOString();
}

void VectorContent::resolveSheet(SheetState& rState)
{
    const SCTAB nTab = rState.mnTab;
    const ScDocument& rDocument = mrDocShell.GetDocument();
    const svtools::ColorConfig& rColors = ScModule::get()->GetColorConfig();

    tools::JsonWriter aWriter;
    aWriter.put("kind", "sheet");
    OUString aName;
    rDocument.GetName(nTab, aName);
    aWriter.put("name", aName);
    // A sheet laid out right to left is built left to right, and the client mirrors it.
    aWriter.put("rtl", rDocument.IsLayoutRTL(nTab));
    aWriter.put("backdrop", colorToHex(rColors.GetColorValue(svtools::DOCCOLOR).nColor));
    const Color aTabColor = rDocument.GetTabBgColor(nTab);
    if (aTabColor != COL_AUTO)
        aWriter.put("tabColor", colorToHex(aTabColor));
    OString aContent = aWriter.finishAndGetAsOString();

    if (rState.maSheet.mnVersion != 0 && rState.maSheet.maContent == aContent)
        return;
    rState.maSheet.maContent = std::move(aContent);
    rState.maSheet.mnVersion = rState.maVersions.countUp();
}

const SdrObject* VectorContent::shapeTextEditOn(ScTabViewShell& rViewShell, SCTAB nTab)
{
    const ScDrawView* pDrawView = rViewShell.GetScDrawView();
    if (!pDrawView || !pDrawView->IsTextEdit())
        return nullptr;
    const SdrObject* pEdited = pDrawView->GetTextEditObject();
    const SdrPage* pPage = pEdited ? pEdited->getSdrPageFromSdrObject() : nullptr;
    if (!pPage || pPage->GetPageNum() != nTab)
        return nullptr;
    return pEdited;
}

bool VectorContent::anyShapeTextEditOn(SCTAB nTab) const
{
    for (SfxViewShell* pShell = SfxViewShell::GetFirst(false); pShell;
         pShell = SfxViewShell::GetNext(*pShell, false))
    {
        if (pShell->GetObjectShell() != &mrDocShell)
            continue;
        if (auto* pTabViewShell = dynamic_cast<ScTabViewShell*>(pShell))
        {
            if (shapeTextEditOn(*pTabViewShell, nTab))
                return true;
        }
    }
    return false;
}

std::optional<CellEditContent> cellEditContentOf(ScTabViewShell& rViewShell, SCTAB nTab)
{
    ScViewData& rViewData = rViewShell.GetViewData();
    ScDocument& rDocument = rViewData.GetDocument();
    const ScSplitPos eWhich = rViewData.GetEditActivePart();
    if (!rViewData.HasEditView(eWhich) || rViewData.GetRefTabNo() != nTab)
        return {};
    EditView* pEditView = rViewData.GetEditView(eWhich);
    ScGridWindow* pWindow = rViewData.GetActiveWin();
    if (!pEditView || !pWindow)
        return {};

    const SCCOL nStartColumn = rViewData.GetEditStartCol();
    const SCROW nStartRow = rViewData.GetEditStartRow();
    const SCCOL nEndColumn = rViewData.GetEditEndCol();
    const SCROW nEndRow = rViewData.GetEditEndRow();

    TextHierarchyBreakup aHelper;
    pEditView->getEditEngine().StripPortions(aHelper);
    primitive2d::Primitive2DContainer aContent(aHelper.getTextPortionPrimitives());

    // The edit view lays out in 1/100 mm, the logic units of its window, and its output
    // area is in the logic mode with the origin at zero. Placing the text at the output
    // area relative to the cell corner keeps it in the cell however cells are rounded.
    const MapMode& rLogicMode = rViewData.GetLogicMode();
    const Point aCellPixel = rViewData.GetScrPos(nStartColumn, nStartRow, eWhich, true);
    const Point aCellLogic = pWindow->PixelToLogic(aCellPixel, rLogicMode);
    // The text starts at the start of the document, which the edit view shows at a corner of its
    // output area. The corner depends on the direction of the text.
    const Point aDocumentStart = pEditView->GetWindowPosition(Point(0, 0));
    const double fOffsetX = aDocumentStart.X() - aCellLogic.X();
    const double fOffsetY = aDocumentStart.Y() - aCellLogic.Y();

    primitive2d::Primitive2DContainer aPlaced;
    if (!aContent.empty())
    {
        basegfx::B2DHomMatrix aTransform
            = basegfx::utils::createTranslateB2DHomMatrix(fOffsetX, fOffsetY);
        aTransform *= basegfx::utils::createScaleB2DHomMatrix(constTwipsPerMm100,
                                                              constTwipsPerMm100);
        aPlaced.push_back(
            new primitive2d::TransformPrimitive2D(aTransform, std::move(aContent)));
    }

    Color aBackground = rDocument.GetCellBackgroundColor(nStartColumn, nStartRow, nTab);
    if (aBackground.IsTransparent())
        aBackground = rViewShell.GetViewRenderingData().GetDocColor();

    return CellEditContent{ nStartColumn, nStartRow, nEndColumn, nEndRow, std::move(aPlaced),
                        aBackground };
}

primitive2d::Primitive2DContainer inPlaceContentOf(ScDocShell& rDocShell, Size& rSize)
{
    rSize = Size();
    ScDocument& rDocument = rDocShell.GetDocument();
    const tools::Rectangle aVisArea = rDocShell.GetVisArea(ASPECT_CONTENT);
    if (aVisArea.IsEmpty())
        return primitive2d::Primitive2DContainer();

    const SCTAB nTab = rDocument.GetVisibleTab();
    const ScRange aRange = rDocument.GetRange(nTab, aVisArea);
    const SCCOL nStartColumn = aRange.aStart.Col();
    const SCROW nStartRow = aRange.aStart.Row();
    const SCCOL nEndColumn = aRange.aEnd.Col();
    const SCROW nEndRow = aRange.aEnd.Row();

    // The document snaps its visible area to the corners of cells. Where it does not, the cells
    // move by the rest.
    const tools::Rectangle aStartCell
        = rDocument.GetMMRect(nStartColumn, nStartRow, nStartColumn, nStartRow, nTab);
    const double fShiftX = (aVisArea.Left() - aStartCell.Left()) * constTwipsPerMm100;
    const double fShiftY = (aVisArea.Top() - aStartCell.Top()) * constTwipsPerMm100;
    rSize = Size(std::round(aVisArea.GetWidth() * constTwipsPerMm100),
                 std::round(aVisArea.GetHeight() * constTwipsPerMm100));

    // The text a view types into a cell shows in place of the cell.
    std::optional<CellEditContent> oEdit;
    for (SfxViewShell* pShell = SfxViewShell::GetFirst(false); pShell && !oEdit;
         pShell = SfxViewShell::GetNext(*pShell, false))
    {
        if (pShell->GetObjectShell() != &rDocShell)
            continue;
        if (ScTabViewShell* pTabViewShell = dynamic_cast<ScTabViewShell*>(pShell))
            oEdit = cellEditContentOf(*pTabViewShell, nTab);
    }

    const ScViewOptions& rOptions = rDocument.GetViewOptions();
    const svtools::ColorConfig& rColors = ScModule::get()->GetColorConfig();
    CellPrimitiveSettings aSettings;
    aSettings.mbShowFormulas = rOptions.GetOption(sc::ViewOption::FORMULAS);
    aSettings.mbShowNullValues = rOptions.GetOption(sc::ViewOption::NULLVALS);
    aSettings.mbFormulaMarks = rOptions.GetOption(sc::ViewOption::FORMULAS_MARKS);
    aSettings.mbFormulaErrorMarks = true;
    aSettings.mbClipMarks = rColors.GetColorValue(svtools::CALCTEXTOVERFLOW).bIsVisible;
    aSettings.mbButtons = true;
    // Text that overflows from a cell left of the area is seen in it.
    aSettings.mbTextFromOutside = true;
    // The container draws the content as it is, so the colors are chosen here.
    aSettings.mbAutomaticColors = false;
    aSettings.mfPixelSize = constPixelTwips;
    aSettings.maDocumentColor = rColors.GetColorValue(svtools::DOCCOLOR).nColor;
    aSettings.maFontColor = rColors.GetColorValue(svtools::FONTCOLOR).nColor;
    aSettings.maClipMarkColor = rColors.GetColorValue(svtools::CALCTEXTOVERFLOW).nColor;
    if (oEdit)
        aSettings.moSkipCell = ScAddress(oEdit->mnStartColumn, oEdit->mnStartRow, nTab);
    const Color aDocumentColor = aSettings.maDocumentColor;

    const CellGeometry aGeometry(rDocument, nTab, nStartColumn, nStartRow);
    CellPrimitiveBuilder aBuilder(rDocument, nTab, aGeometry, std::move(aSettings));
    CellPrimitiveLayers aLayers = aBuilder.build(nStartColumn, nStartRow, nEndColumn, nEndRow);
    const basegfx::B2DRange aCells
        = aGeometry.getRange(nStartColumn, nStartRow, nEndColumn, nEndRow);

    // The drawing objects of the sheet are in 1/100 mm from its corner, the cells in twips from the
    // start cell.
    const basegfx::B2DHomMatrix aObjectMapping
        = basegfx::utils::createScaleB2DHomMatrix(constTwipsPerMm100, constTwipsPerMm100)
          * basegfx::utils::createTranslateB2DHomMatrix(-aStartCell.Left(), -aStartCell.Top());
    primitive2d::Primitive2DContainer aBackObjects;
    primitive2d::Primitive2DContainer aFrontObjects;
    if (ScDrawLayer* pDrawLayer = rDocument.GetDrawLayer())
    {
        if (SdrPage* pPage = pDrawLayer->GetPage(static_cast<sal_uInt16>(nTab)))
        {
            for (const rtl::Reference<SdrObject>& pObject : *pPage)
            {
                const SdrLayerID nLayer = pObject->GetLayer();
                if (nLayer == SC_LAYER_HIDDEN || nLayer == SC_LAYER_INTERN
                    || !pObject->IsVisible())
                    continue;
                primitive2d::Primitive2DContainer aObject;
                pObject->GetViewContact().getViewIndependentPrimitive2DContainer(aObject);
                (nLayer == SC_LAYER_BACK ? aBackObjects : aFrontObjects).append(std::move(aObject));
            }
        }
    }

    primitive2d::Primitive2DContainer aContent;
    // The page behind the cells, as the sheet shows it while it is edited.
    aContent.push_back(new primitive2d::PolyPolygonColorPrimitive2D(
        basegfx::B2DPolyPolygon(basegfx::utils::createPolygonFromRect(
            basegfx::B2DRange(fShiftX, fShiftY, fShiftX + rSize.Width(),
                              fShiftY + rSize.Height()))),
        aDocumentColor.getBColor()));
    if (!aBackObjects.empty())
        aContent.push_back(
            new primitive2d::TransformPrimitive2D(aObjectMapping, std::move(aBackObjects)));
    // The grid goes under the fills of the cells, which hide it.
    if (rOptions.GetOption(sc::ViewOption::GRID))
    {
        const basegfx::BColor aGridColor = rOptions.GetGridColor().getBColor();
        basegfx::B2DPolyPolygon aGrid;
        for (SCCOL nColumn = nStartColumn; nColumn <= nEndColumn + 1; ++nColumn)
        {
            const double fX = aGeometry.getColumnStart(nColumn);
            basegfx::B2DPolygon aLine;
            aLine.append(basegfx::B2DPoint(fX, aCells.getMinY()));
            aLine.append(basegfx::B2DPoint(fX, aCells.getMaxY()));
            aGrid.append(aLine);
        }
        for (SCROW nRow = nStartRow; nRow <= nEndRow + 1; ++nRow)
        {
            const double fY = aGeometry.getRowStart(nRow);
            basegfx::B2DPolygon aLine;
            aLine.append(basegfx::B2DPoint(aCells.getMinX(), fY));
            aLine.append(basegfx::B2DPoint(aCells.getMaxX(), fY));
            aGrid.append(aLine);
        }
        aContent.push_back(
            new primitive2d::PolyPolygonHairlinePrimitive2D(std::move(aGrid), aGridColor));
    }
    aContent.append(std::move(aLayers.maBackground));
    aContent.append(std::move(aLayers.maBorders));
    aContent.append(std::move(aLayers.maText));
    aContent.append(std::move(aLayers.maExtras));
    aContent.append(std::move(aLayers.maMarks));
    if (!aFrontObjects.empty())
        aContent.push_back(
            new primitive2d::TransformPrimitive2D(aObjectMapping, std::move(aFrontObjects)));
    if (oEdit)
    {
        const basegfx::B2DRange aEditCells = aGeometry.getRange(
            oEdit->mnStartColumn, oEdit->mnStartRow, oEdit->mnEndColumn, oEdit->mnEndRow);
        aContent.push_back(new primitive2d::PolyPolygonColorPrimitive2D(
            basegfx::B2DPolyPolygon(basegfx::utils::createPolygonFromRect(aEditCells)),
            oEdit->maBackground.getBColor()));
        aContent.push_back(new primitive2d::TransformPrimitive2D(
            basegfx::utils::createTranslateB2DHomMatrix(aEditCells.getMinX(),
                                                        aEditCells.getMinY()),
            std::move(oEdit->maContent)));
    }

    // The upper left corner of the visible area is the origin.
    return primitive2d::Primitive2DContainer{ new primitive2d::TransformPrimitive2D(
        basegfx::utils::createTranslateB2DHomMatrix(-fShiftX, -fShiftY), std::move(aContent)) };
}

OString VectorContent::writeTextEdits(SCTAB nTab)
{
    tools::JsonWriter aWriter;
    {
        auto aArray = aWriter.startArray("edits");
        for (SfxViewShell* pShell = SfxViewShell::GetFirst(false); pShell;
             pShell = SfxViewShell::GetNext(*pShell, false))
        {
            if (pShell->GetObjectShell() != &mrDocShell)
                continue;
            auto* pTabViewShell = dynamic_cast<ScTabViewShell*>(pShell);
            if (!pTabViewShell)
                continue;

            // The shape hides its text while the view edits it, so this entry shows the typing.
            if (shapeTextEditOn(*pTabViewShell, nTab))
            {
                auto aEntry = aWriter.startStruct();
                Primitive2dJsonProcessor aProcessor(aWriter);
                // The drawing layer works in 1/100 mm.
                aProcessor.setScaleFactor(constTwipsPerMm100);
                maResources.attachTo(aProcessor);
                svx::vector::writeTextEditEntry(
                    aWriter, sal_Int32(pShell->GetViewShellId().get()),
                    svx::vector::textEditContentOf(*pTabViewShell->GetScDrawView(),
                                                   drawinglayer::geometry::ViewInformation2D()),
                    aProcessor);
                continue;
            }

            std::optional<CellEditContent> oEdit = cellEditContentOf(*pTabViewShell, nTab);
            if (!oEdit)
                continue;
            const primitive2d::Primitive2DContainer& aPlaced = oEdit->maContent;

            auto aEntry = aWriter.startStruct();
            aWriter.put("kind", "texteditoverlay");
            aWriter.put("viewId", sal_Int32(pShell->GetViewShellId().get()));
            aWriter.put("column", sal_Int32(oEdit->mnStartColumn));
            aWriter.put("row", sal_Int32(oEdit->mnStartRow));
            aWriter.put("endColumn", sal_Int32(oEdit->mnEndColumn));
            aWriter.put("endRow", sal_Int32(oEdit->mnEndRow));
            aWriter.put("background", colorToHex(oEdit->maBackground));

            Primitive2dJsonProcessor aProcessor(aWriter);
            aProcessor.setScaleFactor(1.0);
            maResources.attachTo(aProcessor);
            auto aPrimitives = aWriter.startArray("primitives");
            aProcessor.decomposeAndWrite(aPlaced);
        }
    }
    const OString aDocument = aWriter.finishAndGetAsOString();
    // The array alone travels, as the value of "textEdits".
    const sal_Int32 nStart = aDocument.indexOf('[');
    const sal_Int32 nEnd = aDocument.lastIndexOf(']');
    if (nStart < 0 || nEnd < nStart)
        return "[]"_ostr;
    return aDocument.copy(nStart, nEnd - nStart + 1);
}

VectorContent::SheetState* VectorContent::stateOf(SCTAB nTab)
{
    if (maSheets.empty())
        return nullptr;
    const tools::Guid aGuid = mrDocShell.GetDocument().GetTabGuid(nTab);
    if (aGuid.isEmpty())
        return nullptr;
    return maSheets.find(aGuid);
}

void VectorContent::markRangeDirty(const ScRange& rRange)
{
    // Overflowing text can reach many columns away, so every held block in the block rows of the
    // range is looked at again, in the rows of the range. Comparing the content keeps unchanged
    // parts at their version.
    ScRange aRange(rRange);
    aRange.PutInOrder();
    const sal_Int32 nFirstBlockRow = VectorContent::blockOf(0, aRange.aStart.Row()).first;
    const sal_Int32 nLastBlockRow = VectorContent::blockOf(0, aRange.aEnd.Row()).first;
    auto forgetOverflow = [&aRange](std::optional<OverflowSources>& rSources)
    {
        if (rSources && aRange.aStart.Col() <= rSources->mnLastColumn
            && aRange.aEnd.Col() >= rSources->mnFirstColumn)
            rSources.reset();
    };

    for (SCTAB nTab = aRange.aStart.Tab(); nTab <= aRange.aEnd.Tab(); ++nTab)
    {
        if (SheetState* pState = stateOf(nTab))
        {
            for (auto aIterator = pState->maBlocks.lower_bound({ nFirstBlockRow, 0 });
                 aIterator != pState->maBlocks.end() && aIterator->first.first <= nLastBlockRow;
                 ++aIterator)
            {
                const SCROW nBlockStartRow = aIterator->first.first * constBlockRows;
                const SCROW nBlockEndRow = nBlockStartRow + constBlockRows - 1;
                const SCROW nStartRow = std::max(aRange.aStart.Row(), nBlockStartRow);
                const SCROW nEndRow = std::min(aRange.aEnd.Row(), nBlockEndRow);
                markRowsDirty(aIterator->second,
                              rowBits(nStartRow - nBlockStartRow, nEndRow - nBlockStartRow));
                forgetOverflow(aIterator->second.moFromLeft);
                forgetOverflow(aIterator->second.moFromRight);
            }
        }
    }
}

void VectorContent::markRowsDirty(BlockState& rBlock, sal_uInt64 nRows)
{
    // A block marked again after it was built is not known to the clients as stale yet.
    if (!rBlock.mbDirty)
    {
        rBlock.mbStaleSent = false;
        rBlock.mnDirtyRows = 0;
    }
    rBlock.mnDirtyRows |= nRows;
    rBlock.mbDirty = true;
}

void VectorContent::cellsChanged(const ScRange& rRange)
{
    // The results are read when the block is written, so a cell still to be calculated is right
    // by then. The views hear of the sheet once the change that brought the cells is done.
    markRangeDirty(rRange);
    if (maSheets.empty())
        return;
    const ScDocument& rDocument = mrDocShell.GetDocument();
    for (SCTAB nTab = rRange.aStart.Tab(); nTab <= rRange.aEnd.Tab(); ++nTab)
    {
        const tools::Guid aGuid = rDocument.GetTabGuid(nTab);
        if (maSheets.find(aGuid))
            maChangedSheets.insert(aGuid);
    }
}

void VectorContent::markObjectDirty(SCTAB nTab, sal_uInt64 nId)
{
    if (SheetState* pState = stateOf(nTab))
        pState->maDirtyObjects.insert(nId);
}

void VectorContent::notifyChangedSheets()
{
    const std::unordered_set<tools::Guid> aSheets = std::move(maChangedSheets);
    maChangedSheets.clear();
    for (const tools::Guid& rGuid : aSheets)
        notifyViewsOf(rGuid);
}

void VectorContent::notifyViews(SCTAB nTab)
{
    if (const SheetState* pState = stateOf(nTab))
        KitHelper::notifyVectorPartChanged(&mrDocShell, pState->maPartId, constCellPositionsMode);
}

void VectorContent::notifyViewsOf(const tools::Guid& rGuid)
{
    if (const SheetState* pState = maSheets.find(rGuid))
        KitHelper::notifyVectorPartChanged(&mrDocShell, pState->maPartId, constCellPositionsMode);
}

void VectorContent::documentHint(const SfxHint& rHint)
{
    switch (rHint.GetId())
    {
        case SfxHintId::ScPaint:
        {
            const ScPaintHint& rPaint = static_cast<const ScPaintHint&>(rHint);
            const PaintPartFlags eParts = rPaint.GetParts();
            const ScDocument& rDocument = mrDocShell.GetDocument();
            ScRange aRange(rPaint.GetStartCol(), rPaint.GetStartRow(), rPaint.GetStartTab(),
                           rPaint.GetEndCol(), rPaint.GetEndRow(), rPaint.GetEndTab());

            // A change of size can change the rows of the range and, where rows were inserted or
            // removed, every row below them. The row above takes part in the borders of the first
            // row, and a merged area that reaches into it from above changes with it. Text
            // overflows into any column, so every column is looked at.
            if (eParts & (PaintPartFlags::Top | PaintPartFlags::Left | PaintPartFlags::Size))
            {
                const SCROW nAboveRow = std::max<SCROW>(aRange.aStart.Row() - 1, 0);
                SCROW nStartRow = nAboveRow;
                const SCTAB nLastTab
                    = std::min<SCTAB>(aRange.aEnd.Tab(), rDocument.GetTableCount() - 1);
                for (SCTAB nTab = aRange.aStart.Tab(); nStartRow > 0 && nTab <= nLastTab; ++nTab)
                {
                    SCCOL nOriginColumn = 0;
                    SCROW nOriginRow = nAboveRow;
                    rDocument.ExtendOverlapped(nOriginColumn, nOriginRow, rDocument.MaxCol(),
                                               nAboveRow, nTab);
                    nStartRow = std::min(nStartRow, nOriginRow);
                }
                aRange.aStart.SetCol(0);
                aRange.aStart.SetRow(nStartRow);
                aRange.aEnd.SetCol(rDocument.MaxCol());
                aRange.aEnd.SetRow(rDocument.MaxRow());
            }
            // An extras-only hint over all sheets comes from a change of sheet settings, such as a
            // name or tab color, that no block draws. The next write compares the sheet settings.
            // The hint ends at the last sheet of the document, whatever the paint was posted for.
            const bool bExtrasOfAllSheets
                = !(eParts
                    & (PaintPartFlags::Grid | PaintPartFlags::Top | PaintPartFlags::Left
                       | PaintPartFlags::Size))
                  && rPaint.GetStartTab() == 0
                  && rPaint.GetEndTab() >= rDocument.GetTableCount() - 1;
            if (!bExtrasOfAllSheets
                && (eParts
                    & (PaintPartFlags::Grid | PaintPartFlags::Extras | PaintPartFlags::Top
                       | PaintPartFlags::Left | PaintPartFlags::Size)))
                markRangeDirty(aRange);
            for (SCTAB nTab = aRange.aStart.Tab(); nTab <= aRange.aEnd.Tab(); ++nTab)
            {
                if (SheetState* pState = stateOf(nTab))
                {
                    if (eParts & PaintPartFlags::Objects)
                        pState->mbObjectsDirty = true;
                    // After a change of row or column sizes the engine moves and resizes the
                    // objects anchored to cells without an object change hint, and an object
                    // anchored to the page now lies over other cells.
                    if (eParts
                        & (PaintPartFlags::Top | PaintPartFlags::Left | PaintPartFlags::Size))
                        pState->mbSizesChanged = true;
                }
                notifyViews(nTab);
            }
            break;
        }
        case SfxHintId::ScDataChanged:
            // A change is done, and the sheet listeners marked the cells it gave new results.
            notifyChangedSheets();
            break;
        case SfxHintId::ScUpdateRef:
        {
            // Rows or columns inserted or removed move the cells after them. The paint of the
            // change marks the blocks; the next push tells the clients how the cells moved.
            const ScUpdateRefHint& rUpdate = static_cast<const ScUpdateRefHint&>(rHint);
            if (rUpdate.GetMode() != URM_INSDEL || rUpdate.GetDz() != 0
                || (rUpdate.GetDx() == 0 && rUpdate.GetDy() == 0))
                break;
            const ScRange& rRange = rUpdate.GetRange();
            const bool bRows = rUpdate.GetDy() != 0;
            const Shift aShift{ bRows,
                                bRows ? SCCOLROW(rRange.aStart.Row()) : SCCOLROW(rRange.aStart.Col()),
                                bRows ? SCCOLROW(rUpdate.GetDy()) : SCCOLROW(rUpdate.GetDx()),
                                bRows ? SCCOLROW(rRange.aStart.Col()) : SCCOLROW(rRange.aStart.Row()),
                                bRows ? SCCOLROW(rRange.aEnd.Col()) : SCCOLROW(rRange.aEnd.Row()) };
            for (SCTAB nTab = rRange.aStart.Tab(); nTab <= rRange.aEnd.Tab(); ++nTab)
            {
                if (SheetState* pState = stateOf(nTab))
                {
                    pState->maShifts.push_back(aShift);
                    // The far blocks found for a block are kept by its position, and the cells
                    // moved.
                    for (auto& [rKey, rBlock] : pState->maBlocks)
                    {
                        rBlock.moFromLeft.reset();
                        rBlock.moFromRight.reset();
                    }
                }
            }
            break;
        }
        case SfxHintId::ScTables:
            // A hidden sheet stays in the sheet list where it was. An inserted, deleted, moved or
            // copied sheet changes the list, and the sheets that stay keep their part ids, their
            // states and their versions.
            if (static_cast<const ScTablesHint&>(rHint).GetTablesHintId() == SC_TAB_HIDDEN)
                break;
            if (mbWriting)
                mbSheetListChangePending = true;
            else
                sheetListChanged();
            break;
        default:
            break;
    }
}

void VectorContent::sheetListChanged()
{
    mbSheetListChangePending = false;
    ScDocument& rDocument = mrDocShell.GetDocument();

    // A sheet that left the document is a part that is gone, so its state is dropped. The table
    // starts a sheet state made later above its versions. The undo of a sheet delete makes a new
    // table with a new GUID, so the sheet it brings back is a new part, and a client asks for it
    // whole.
    std::unordered_map<tools::Guid, SCTAB> aTabsByGuid;
    for (SCTAB nTab = 0, nCount = rDocument.GetTableCount(); nTab < nCount; ++nTab)
        aTabsByGuid.emplace(rDocument.GetTabGuid(nTab), nTab);

    std::unordered_set<tools::Guid> aGoneSheets;
    for (const auto& rSheet : maSheets)
    {
        if (!aTabsByGuid.contains(rSheet.first))
            aGoneSheets.insert(rSheet.first);
    }
    for (const tools::Guid& rGuid : aGoneSheets)
    {
        maChangedSheets.erase(rGuid);
        maSheets.forget(rGuid);
    }

    // The area of a listener stays at the index it was made for when its sheet moves, so every
    // held sheet is listened to again at the index it has now.
    maSheetListeners.clear();
    // The charts moved with their sheets.
    if (const ScDrawLayer* pDrawLayer = rDocument.GetDrawLayer())
        mxChartListener->relocate(*pDrawLayer);

    for (auto& [rGuid, rState] : maSheets)
    {
        const auto aTab = aTabsByGuid.find(rGuid);
        if (aTab == aTabsByGuid.end())
            continue;
        listenToSheet(rGuid, aTab->second);
        // A formula or an object on any sheet can name the sheet that came, went or moved, and
        // such a change comes without a paint of the other sheets. So every held block and the
        // objects of each held sheet are compared with the document again. A part whose content
        // did not change keeps its version, and the epoch stays, so a client keeps what it holds.
        for (auto& [rKey, rBlock] : rState.maBlocks)
        {
            markRowsDirty(rBlock, constAllRows);
            rBlock.moFromLeft.reset();
            rBlock.moFromRight.reset();
        }
        rState.mbObjectsDirty = true;
        KitHelper::notifyVectorPartChanged(&mrDocShell, rState.maPartId, constCellPositionsMode);
    }
}

void VectorContent::textEditChanged(SCTAB nTab)
{
    // The edit can read as before while what the client typed does not: completing a text the
    // client typed into keeps the text and moves only the selection.
    if (SheetState* pState = stateOf(nTab))
        pState->mbTextEditChanged = true;
    notifyViews(nTab);
}

void VectorContent::chartChanged(SCTAB nTab,
                                 const cpo::uno::Reference<cpo::uno::XInterface>& rChart)
{
    const ScDrawLayer* pDrawLayer = mrDocShell.GetDocument().GetDrawLayer();
    const SdrPage* pPage
        = pDrawLayer ? pDrawLayer->GetPage(static_cast<sal_uInt16>(nTab)) : nullptr;
    const SdrObject* pObject = pPage ? chartObjectOf(*pPage, rChart) : nullptr;
    if (pObject)
        markObjectDirty(nTab, pObject->GetUniqueID());
    else
    {
        if (SheetState* pState = stateOf(nTab))
            pState->mbObjectsDirty = true;
    }
    notifyViews(nTab);
}

void VectorContent::Notify(SfxBroadcaster& /*rBroadcaster*/, const SfxHint& rHint)
{
    if (rHint.GetId() == SfxHintId::Dying)
    {
        EndListeningAll();
        return;
    }
    if (rHint.GetId() != SfxHintId::ThisIsAnSdrHint)
        return;

    const SdrHint& rSdrHint = static_cast<const SdrHint&>(rHint);
    switch (rSdrHint.GetKind())
    {
        case SdrHintKind::ObjectChange:
        case SdrHintKind::ObjectInserted:
        case SdrHintKind::ObjectRemoved:
        // A shape text edit adds its entry and hides the text of the shape until it ends.
        case SdrHintKind::BeginEdit:
        case SdrHintKind::EndEdit:
        {
            const SdrPage* pPage = rSdrHint.GetPage();
            const SdrObject* pObject = rSdrHint.GetObject();
            if (!pPage && pObject)
                pPage = pObject->getSdrPageFromSdrObject();
            if (!pPage)
                return;
            const SCTAB nTab = static_cast<SCTAB>(pPage->GetPageNum());
            // A changed object is written again on its own. An inserted or removed object changes
            // the order and the group it belongs to, and a text edit changes what every shape
            // shows, so those mark every object.
            if (rSdrHint.GetKind() == SdrHintKind::ObjectChange && pObject)
                markObjectDirty(nTab, pObject->GetUniqueID());
            else
            {
                if (SheetState* pState = stateOf(nTab))
                    pState->mbObjectsDirty = true;
            }
            notifyViews(nTab);
            break;
        }
        default:
            break;
    }
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
