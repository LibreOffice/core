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

#include <CellPrimitiveBuilder.hxx>

#include <CellContent.hxx>
#include <CellGeometry.hxx>
#include <CellMarkPrimitive2D.hxx>
#include <CellTextAlignment.hxx>
#include <CellTextFit.hxx>
#include <CellTextPrimitive2D.hxx>
#include <GridCoverPrimitive2D.hxx>
#include <SparklinePrimitive2D.hxx>
#include <SparklineRenderer.hxx>

#include <attrib.hxx>
#include <cellform.hxx>
#include <colorscale.hxx>
#include <conditio.hxx>
#include <document.hxx>
#include <editutil.hxx>
#include <fillinfo.hxx>
#include <formulacell.hxx>
#include <global.hxx>
#include <output.hxx>
#include <patattr.hxx>
#include <scitems.hxx>
#include <scopetools.hxx>
#include <Sparkline.hxx>
#include <SparklineGroup.hxx>

#include <basegfx/matrix/b2dhommatrixtools.hxx>
#include <basegfx/polygon/b2dpolygontools.hxx>
#include <basegfx/polygon/b2dpolypolygon.hxx>
#include <basegfx/utils/bgradient.hxx>
#include <comphelper/string.hxx>
#include <drawinglayer/attribute/fillgradientattribute.hxx>
#include <drawinglayer/attribute/fontattribute.hxx>
#include <drawinglayer/attribute/lineattribute.hxx>
#include <drawinglayer/attribute/strokeattribute.hxx>
#include <drawinglayer/geometry/viewinformation2d.hxx>
#include <drawinglayer/primitive2d/PolyPolygonColorPrimitive2D.hxx>
#include <drawinglayer/primitive2d/PolygonStrokePrimitive2D.hxx>
#include <drawinglayer/primitive2d/bitmapprimitive2d.hxx>
#include <drawinglayer/primitive2d/fillgradientprimitive2d.hxx>
#include <drawinglayer/primitive2d/maskprimitive2d.hxx>
#include <drawinglayer/primitive2d/textdecoratedprimitive2d.hxx>
#include <drawinglayer/primitive2d/textenumsprimitive2d.hxx>
#include <drawinglayer/primitive2d/textlayoutdevice.hxx>
#include <drawinglayer/primitive2d/textprimitive2d.hxx>
#include <drawinglayer/primitive2d/transformprimitive2d.hxx>
#include <editeng/StripPortionsHelper.hxx>
#include <editeng/adjustitem.hxx>
#include <editeng/brushitem.hxx>
#include <editeng/colritem.hxx>
#include <editeng/eeitem.hxx>
#include <editeng/editobj.hxx>
#include <editeng/editstat.hxx>
#include <editeng/justifyitem.hxx>
#include <editeng/shaditem.hxx>
#include <editeng/udlnitem.hxx>
#include <editeng/unolingu.hxx>
#include <svx/algitem.hxx>
#include <i18nlangtag/languagetag.hxx>
#include <o3tl/unit_conversion.hxx>
#include <rtl/ustrbuf.hxx>
#include <svl/numformat.hxx>
#include <svl/zforlist.hxx>
#include <svl/zformat.hxx>
#include <tools/degree.hxx>
#include <unotools/localedatawrapper.hxx>
#include <vcl/font.hxx>

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

using namespace drawinglayer;

namespace
{
/// The width of the drop-down button of an autofilter cell in pixels.
constexpr double constDropDownPixels = 18.0;
/// Twips per 1/100 mm. The EditEngine of Calc lays out in 1/100 mm.
constexpr double constTwipsPerMm100 = o3tl::convert(1.0, o3tl::Length::mm100, o3tl::Length::twip);
constexpr double constMm100PerTwip = o3tl::convert(1.0, o3tl::Length::twip, o3tl::Length::mm100);
/// Twips per pixel at 100% zoom.
constexpr double constPixelTwips = o3tl::convert(1.0, o3tl::Length::px, o3tl::Length::twip);
/// Formula marks are light blue, error marks red, as the window draws them.
constexpr Color constFormulaMarkColor = COL_LIGHTBLUE;
constexpr Color constFormulaErrorMarkColor(0xE0, 0x4F, 0x3E);

basegfx::B2DPolygon rectangle(const basegfx::B2DRange& rRange)
{
    return basegfx::utils::createPolygonFromRect(rRange);
}

primitive2d::TextEmphasisMark mapEmphasisMark(FontEmphasisMark eMark)
{
    const FontEmphasisMark eStyle = eMark & FontEmphasisMark::Style;
    switch (eStyle)
    {
        case FontEmphasisMark::Dot:
            return primitive2d::TEXT_FONT_EMPHASIS_MARK_DOT;
        case FontEmphasisMark::Circle:
            return primitive2d::TEXT_FONT_EMPHASIS_MARK_CIRCLE;
        case FontEmphasisMark::Disc:
            return primitive2d::TEXT_FONT_EMPHASIS_MARK_DISC;
        case FontEmphasisMark::Accent:
            return primitive2d::TEXT_FONT_EMPHASIS_MARK_ACCENT;
        default:
            return primitive2d::TEXT_FONT_EMPHASIS_MARK_NONE;
    }
}

primitive2d::TextRelief mapRelief(FontRelief eRelief)
{
    switch (eRelief)
    {
        case FontRelief::Embossed:
            return primitive2d::TEXT_RELIEF_EMBOSSED;
        case FontRelief::Engraved:
            return primitive2d::TEXT_RELIEF_ENGRAVED;
        default:
            return primitive2d::TEXT_RELIEF_NONE;
    }
}

/// The sizes of the cells that the layout of a text is decided with, in twips. Only sizes, so the
/// layout does not depend on where the cells are.
struct TextSizes
{
    /// The width of the cell or the merged area.
    double mfColumnWidth = 0.0;
    /// The width that the text is aligned in, without the room of an autofilter button.
    double mfAlignWidth = 0.0;
    /// The width of the cells that the text may paint into, without the room of clip arrows.
    double mfClipWidth = 0.0;
    /// The height of the cell or the merged area.
    double mfAlignHeight = 0.0;
};

/// What the content of one cell is drawn from.
/// The fill of the cell, against which an automatic font color is chosen, when it has one.
std::optional<Color> cellSurface(const ScPatternAttr& rPattern, const SfxItemSet* pCondSet)
{
    const Color aFill = rPattern.GetItem(ATTR_BACKGROUND, pCondSet).GetColor();
    if (aFill.IsFullyTransparent())
        return std::nullopt;
    return aFill;
}

struct CellSource
{
    SCCOL mnColumn = 0;
    SCROW mnRow = 0;
    ScRefCellValue maCell;
    CellAttributeHolder maPattern;
    const SfxItemSet* mpCondSet = nullptr;
    const SfxItemSet* mpTableSet = nullptr;
    /// The number of merged columns and rows, 1 for a cell that is not merged.
    SCCOL mnMergeColumns = 1;
    SCROW mnMergeRows = 1;

    const ScPatternAttr& getPattern() const { return *maPattern.getScPatternAttr(); }
};
}

namespace sc
{
bool CellPrimitiveLayers::isEmpty() const
{
    return maBackground.empty() && maBorders.empty() && maText.empty() && maExtras.empty()
           && maMarks.empty() && maGridCover.empty();
}

class CellPrimitiveBuilder::Impl
{
public:
    Impl(ScDocument& rDocument, SCTAB nTab, const CellGeometry& rGeometry,
         CellPrimitiveSettings aSettings)
        : mrDocument(rDocument)
        , mnTab(nTab)
        , mrGeometry(rGeometry)
        , maSettings(std::move(aSettings))
    {
    }

    CellPrimitiveLayers build(SCCOL nStartColumn, SCROW nStartRow, SCCOL nEndColumn, SCROW nEndRow,
                              ScTableInfo* pInfo);
    CellPrimitiveRows buildRows(SCCOL nStartColumn, SCROW nStartRow, SCCOL nEndColumn,
                                SCROW nEndRow, std::vector<bool> aContentRows);

private:
    void collect(SCCOL nStartColumn, SCROW nStartRow, SCCOL nEndColumn, SCROW nEndRow,
                 std::vector<bool> aContentRows, ScTableInfo* pInfo = nullptr);
    /// Whether the row gets the layers other than the shadows and borders.
    bool isContentRow(SCROW nRow) const
    {
        if (nRow < mnStartRow || nRow > mnEndRow)
            return false;
        return maContentRows.empty() || maContentRows[nRow - mnStartRow];
    }
    CellPrimitiveLayers& rowLayers(SCROW nRow) { return maRowLayers[nRow]; }
    static void computeInkRange(CellPrimitiveLayers& rLayers);

    void collectBackground(const ScTableInfo& rInfo);
    void collectRotatedFill(const ScCellInfo& rCell, SCCOL nColumn, SCROW nRow);
    void placeBackground();
    void placeRotatedFills();
    void addDataBar(const ScDataBarInfo& rDataBar, const basegfx::B2DRange& rCell, SCROW nRow);
    void addIconSet(const ScIconSetInfo& rIconSet, const basegfx::B2DRange& rCell, SCROW nRow);
    void collectShadows(const ScTableInfo& rInfo);
    void placeShadows();
    void placeBorders(ScTableInfo& rInfo, SCCOL nStartColumn, SCCOL nEndColumn);
    void buildText(const ScTableInfo& rInfo);
    void collectSparklines(const ScTableInfo& rInfo);
    void placeSparklines();
    void collectMarks(const ScTableInfo& rInfo);
    void placeMarks();
    void collectMergedAreas(const ScTableInfo& rInfo);
    void placeGridCover();
    bool isColumnHidden(SCCOL nColumn) const { return maHiddenColumns[nColumn - mnStartColumn]; }
    void collectHiddenFirstCells(const ScTableInfo& rInfo);
    void collectHiddenRowFirstCells(SCROW nRow);
    bool isShownHiddenColumnFirstCell(SCCOL nColumn, SCROW nRow) const;
    CellMergedArea mergedArea(SCCOL nColumn, SCROW nRow) const;

    bool isCellTextHidden(SCCOL nColumn, SCROW nRow) const;
    bool isAvailable(SCCOL nColumn, SCROW nRow) const;
    bool readSource(SCCOL nColumn, SCROW nRow, CellSource& rSource) const;
    /// Whether the data bar or the icon set from the conditional formats of the cell hides its
    /// value. As in FillInfo, the first format that gives a data bar decides on the data bar, and
    /// the first that gives an icon set on the icon set.
    bool isValueHiddenByConditionalFormat(const CellSource& rSource) const;
    void addCellText(SCCOL nColumn, SCROW nRow, const ScCellInfo* pInfo);
    CellTextArea decideTextArea(const CellSource& rSource, double fNeeded,
                                SvxCellHorJustify eHorJust, bool bNoOverflow, bool bBreak,
                                TextSizes& rSizes) const;
    void placeTextArea(SCCOL nColumn, SCROW nRow, SCCOL nEndColumn, SCROW nEndRow,
                       const CellTextArea& rArea, basegfx::B2DRange& rAlign,
                       basegfx::B2DRange& rClip) const;
    bool addSimpleText(const CellSource& rSource);
    void placeText(const CellText& rText);
    void addEditText(const CellSource& rSource);
    void placeEditText(const CellEditText& rText);
    void addClipMarks(SCROW nRow, SCROW nEndRow, SCCOL nLeftColumn, SCCOL nRightColumn, bool bLeft,
                      bool bRight);
    void addOverflowCover(SCCOL nColumn, SCCOL nEndColumn, SCROW nRow, SCCOL nLeftColumn,
                          SCCOL nRightColumn);

    ScFieldEditEngine& getEditEngine();
    primitive2d::TextLayouterDevice& getTextLayouter();

    ScDocument& mrDocument;
    SCTAB mnTab;
    const CellGeometry& mrGeometry;
    CellPrimitiveSettings maSettings;

    SCCOL mnStartColumn = 0;
    SCROW mnStartRow = 0;
    SCCOL mnEndColumn = 0;
    SCROW mnEndRow = 0;
    /// Whether each row of the range, from the first on, gets the layers other than the shadows
    /// and borders. Empty means every row does.
    std::vector<bool> maContentRows;

    /// What the cells of the range show, by address, before the geometry places it.
    CellContent maContent;
    /// Whether each column of the range is hidden, looked up once for the range.
    std::vector<bool> maHiddenColumns;
    /// The first cells of merged areas that are hidden while a part of their area is visible, in
    /// the rows that are built. The info does not reach them.
    std::set<std::pair<SCCOL, SCROW>> maHiddenFirstCells;
    /// The shadows and borders, which are built for the whole range at once.
    CellPrimitiveLayers maRangeLayers;
    /// The other layers, for each row of the cells they belong to.
    std::map<SCROW, CellPrimitiveLayers> maRowLayers;
    /// The areas where grid lines are hidden, for each row of the cell that hides them.
    std::map<SCROW, std::vector<GridCoverPrimitive2D::Area>> maCoverAreas;
    /// Cells whose text was laid out already, so text reached from two sides is drawn once.
    std::set<std::pair<SCCOL, SCROW>> maTextDone;
    std::unique_ptr<ScFieldEditEngine> mpEditEngine;
    /// Lays out the text of the cells that need no EditEngine. It holds the font of the last cell.
    std::unique_ptr<primitive2d::TextLayouterDevice> mpTextLayouter;
};

CellPrimitiveLayers CellPrimitiveBuilder::Impl::build(SCCOL nStartColumn, SCROW nStartRow,
                                                      SCCOL nEndColumn, SCROW nEndRow,
                                                      ScTableInfo* pInfo)
{
    collect(nStartColumn, nStartRow, nEndColumn, nEndRow, {}, pInfo);

    // The rows are joined in order, with one grid cover for the areas of all of them.
    CellPrimitiveLayers aLayers;
    aLayers.maBorders = std::move(maRangeLayers.maBorders);
    std::vector<GridCoverPrimitive2D::Area> aCoverAreas;
    for (auto& [nRow, rLayers] : maRowLayers)
    {
        aLayers.maBackground.append(std::move(rLayers.maBackground));
        aLayers.maText.append(std::move(rLayers.maText));
        aLayers.maExtras.append(std::move(rLayers.maExtras));
        aLayers.maMarks.append(std::move(rLayers.maMarks));
    }
    for (auto& [nRow, rAreas] : maCoverAreas)
        aCoverAreas.insert(aCoverAreas.end(), rAreas.begin(), rAreas.end());
    if (!aCoverAreas.empty())
        aLayers.maGridCover.push_back(new GridCoverPrimitive2D(std::move(aCoverAreas)));
    computeInkRange(aLayers);
    return aLayers;
}

CellPrimitiveRows CellPrimitiveBuilder::Impl::buildRows(SCCOL nStartColumn, SCROW nStartRow,
                                                        SCCOL nEndColumn, SCROW nEndRow,
                                                        std::vector<bool> aContentRows)
{
    collect(nStartColumn, nStartRow, nEndColumn, nEndRow, std::move(aContentRows));

    CellPrimitiveRows aRows;
    aRows.maRange.maBorders = std::move(maRangeLayers.maBorders);
    computeInkRange(aRows.maRange);
    aRows.maRows.resize(nEndRow - nStartRow + 1);
    // Text that a cell outside the range reaches into it with is left to that cell's own range.
    for (auto& [nRow, rLayers] : maRowLayers)
    {
        if (nRow >= nStartRow && nRow <= nEndRow)
            aRows.maRows[nRow - nStartRow] = std::move(rLayers);
    }
    for (auto& [nRow, rAreas] : maCoverAreas)
    {
        if (nRow >= nStartRow && nRow <= nEndRow)
            aRows.maRows[nRow - nStartRow].maGridCover.push_back(
                new GridCoverPrimitive2D(std::move(rAreas)));
    }
    for (CellPrimitiveLayers& rLayers : aRows.maRows)
        computeInkRange(rLayers);
    return aRows;
}

void CellPrimitiveBuilder::Impl::computeInkRange(CellPrimitiveLayers& rLayers)
{
    const geometry::ViewInformation2D aViewInformation;
    for (const primitive2d::Primitive2DContainer* pLayer :
         { &rLayers.maBackground, &rLayers.maBorders, &rLayers.maText, &rLayers.maExtras,
           &rLayers.maMarks })
    {
        if (!pLayer->empty())
            rLayers.maInkRange.expand(pLayer->getB2DRange(aViewInformation));
    }
}

void CellPrimitiveBuilder::Impl::collect(SCCOL nStartColumn, SCROW nStartRow, SCCOL nEndColumn,
                                         SCROW nEndRow, std::vector<bool> aContentRows,
                                         ScTableInfo* pInfo)
{
    mnStartColumn = nStartColumn;
    mnStartRow = nStartRow;
    mnEndColumn = nEndColumn;
    mnEndRow = nEndRow;
    maContentRows = std::move(aContentRows);
    assert(maContentRows.empty() || maContentRows.size() == size_t(nEndRow - nStartRow + 1));
    maContent = CellContent();
    maRangeLayers = CellPrimitiveLayers();
    maRowLayers.clear();
    maCoverAreas.clear();
    maTextDone.clear();

    // Text needs the results. One calculation for the range is cheaper than one per cell.
    sc::IdleSwitch aIdleSwitch(mrDocument, false);
    mrDocument.InterpretCellsIfNeeded(
        ScRangeList(ScRange(nStartColumn, nStartRow, mnTab, nEndColumn, nEndRow, mnTab)));

    // The info of the caller serves, unless the sheet is right to left: its border array would
    // have to be mirrored, and the caller draws from it too.
    std::optional<ScTableInfo> oOwnInfo;
    if (!pInfo || mrDocument.IsLayoutRTL(mnTab))
    {
        // A scaled geometry fills the info in pixels, so border widths round like the cells.
        const double fScaleX = mrGeometry.isScaled() ? mrGeometry.getScaleX() : 1.0;
        const double fScaleY = mrGeometry.isScaled() ? mrGeometry.getScaleY() : 1.0;
        oOwnInfo.emplace(nStartRow, nEndRow, false);
        mrDocument.FillInfo(*oOwnInfo, nStartColumn, nStartRow, nEndColumn, nEndRow, mnTab,
                            fScaleX, fScaleY, false, maSettings.mbShowFormulas);

        // FillInfo mirrors the border array of a right-to-left sheet. Mirroring it again puts it
        // back in document order, so cells are built left to right on any sheet.
        if (mrDocument.IsLayoutRTL(mnTab))
            oOwnInfo->maArray.MirrorSelfX();
        // The borders of a cell with rotated text lean with the text, in document order too.
        ScOutputData::SetCellRotations(*oOwnInfo, mrDocument, mnTab, nStartColumn, nStartRow,
                                       nEndColumn, /*bLayoutRTL=*/false);
        pInfo = &*oOwnInfo;
    }
    ScTableInfo& aInfo = *pInfo;

    maHiddenColumns.assign(nEndColumn - nStartColumn + 1, false);
    for (SCCOL nColumn = nStartColumn; nColumn <= nEndColumn; ++nColumn)
        maHiddenColumns[nColumn - nStartColumn] = mrDocument.ColHidden(nColumn, mnTab);
    collectHiddenFirstCells(aInfo);

    collectBackground(aInfo);
    placeBackground();
    placeRotatedFills();
    collectShadows(aInfo);
    placeShadows();
    // The border array of the info holds the borders by address; only their placing is left.
    placeBorders(aInfo, nStartColumn, nEndColumn);
    buildText(aInfo);
    collectSparklines(aInfo);
    placeSparklines();
    collectMarks(aInfo);
    placeMarks();
    collectMergedAreas(aInfo);
    placeGridCover();
}

void CellPrimitiveBuilder::Impl::collectBackground(const ScTableInfo& rInfo)
{
    const RowInfo* pRowInfo = rInfo.mpRowInfo.get();
    for (SCSIZE nArrY = 1; nArrY + 1 < rInfo.mnArrCount; ++nArrY)
    {
        const RowInfo& rRow = pRowInfo[nArrY];
        const SCROW nRow = rRow.nRowNo;
        if (rRow.bEmptyBack || !isContentRow(nRow))
            continue;

        // Neighbors with the same fill make one run. A hidden column neither ends a run nor
        // starts one.
        std::optional<Color> oRunColor;
        SCCOL nRunStart = 0;
        SCCOL nRunEnd = 0;
        auto flushRun = [&]()
        {
            if (oRunColor)
                maContent.maFills.push_back(CellFill{ nRow, nRunStart, nRunEnd, *oRunColor });
            oRunColor.reset();
        };

        for (SCCOL nColumn = mnStartColumn; nColumn <= mnEndColumn; ++nColumn)
        {
            if (isColumnHidden(nColumn))
                continue;
            const ScCellInfo& rCell = rRow.cellInfo(nColumn);
            // Under rotated text a cell shows the fill of a neighbor, and its own fill leans with
            // the text.
            const bool bRotated = rCell.nRotateDir > ScRotateDir::Standard;

            std::optional<Color> oColor;
            if (rCell.mxColorScale)
                oColor = *rCell.mxColorScale;
            else if (const auto* pBrush
                     = static_cast<const SvxBrushItem*>(rCell.maBackground.getItem()))
            {
                if (bRotated && !pBrush->GetColor().IsFullyTransparent())
                    pBrush = ScOutputData::FindRotatedBackground(mrDocument, nColumn, nRow, mnTab);
                if (!pBrush->GetColor().IsTransparent())
                    oColor = pBrush->GetColor();
            }
            if (bRotated && !rCell.bHOverlapped && !rCell.bVOverlapped)
                collectRotatedFill(rCell, nColumn, nRow);
            if (oColor && oColor->IsTransparent())
                oColor.reset();

            if (oColor != oRunColor)
            {
                flushRun();
                oRunColor = oColor;
                nRunStart = nColumn;
            }
            nRunEnd = nColumn;

            if (rCell.pDataBar)
                maContent.maDataBars.push_back(CellDataBar{ nColumn, nRow, *rCell.pDataBar });
            if (rCell.pIconSet)
                maContent.maIconSets.push_back(CellIconSet{ nColumn, nRow, *rCell.pIconSet });
        }
        flushRun();
    }
}

void CellPrimitiveBuilder::Impl::collectRotatedFill(const ScCellInfo& rCell, SCCOL nColumn,
                                                    SCROW nRow)
{
    const ScPatternAttr* pPattern = rCell.getPatternAttr();
    const SfxItemSet* pCondSet = rCell.pConditionSet;
    if (!pPattern)
    {
        pPattern = mrDocument.GetPattern(nColumn, nRow, mnTab);
        pCondSet = mrDocument.GetCondResult(nColumn, nRow, mnTab);
    }
    const Degree100 nRotation = pPattern->GetRotateVal(pCondSet);
    if (!nRotation)
        return;

    std::optional<Color> oColor = rCell.mxColorScale;
    if (!oColor)
    {
        const auto* pBrush = static_cast<const SvxBrushItem*>(rCell.maBackground.getItem());
        if (!pBrush)
            pBrush = &pPattern->GetItem(ATTR_BACKGROUND, pCondSet);
        if (pBrush->GetColor().IsFullyTransparent())
            return;
        oColor = pBrush->GetColor();
    }
    maContent.maRotatedFills.push_back(
        CellRotatedFill{ nRow, nColumn, *oColor, nRotation,
                         pPattern->GetItem(ATTR_ROTATE_MODE, pCondSet).GetValue() });
}

void CellPrimitiveBuilder::Impl::placeRotatedFills()
{
    for (const CellRotatedFill& rFill : maContent.maRotatedFills)
    {
        const double fLeft = mrGeometry.getColumnStart(rFill.mnColumn);
        const double fRight = fLeft + mrGeometry.getColumnWidth(rFill.mnColumn);
        const double fTop = mrGeometry.getRowStart(rFill.mnRow);
        const double fBottom = fTop + mrGeometry.getRowHeight(rFill.mnRow);
        const double fAngle = toRadians(rFill.mnRotation);
        const double fSin = std::sin(fAngle);
        // Text along the row has no slant for the fill to follow.
        if (std::abs(fSin) < 1e-9 || fRight <= fLeft)
            continue;

        // The fill moves sideways by the slant of the text over the height of the row: its top
        // edge for text that stands on the bottom of the cell, its bottom edge for text that
        // hangs from the top, and both by half for centered text.
        const double fSkew = (fBottom - fTop) * std::cos(fAngle) / fSin;
        double fTopShift = 0.0;
        double fBottomShift = 0.0;
        switch (rFill.meMode)
        {
            case SVX_ROTATE_MODE_BOTTOM:
                fTopShift = fSkew;
                break;
            case SVX_ROTATE_MODE_CENTER:
                fTopShift = fSkew / 2;
                fBottomShift = -fSkew / 2;
                break;
            case SVX_ROTATE_MODE_TOP:
                fBottomShift = -fSkew;
                break;
            default:
                break;
        }

        basegfx::B2DPolygon aPolygon;
        aPolygon.append(basegfx::B2DPoint(fLeft + fTopShift, fTop));
        aPolygon.append(basegfx::B2DPoint(fRight + fTopShift, fTop));
        aPolygon.append(basegfx::B2DPoint(fRight + fBottomShift, fBottom));
        aPolygon.append(basegfx::B2DPoint(fLeft + fBottomShift, fBottom));
        aPolygon.setClosed(true);
        // The leaning fills cover the upright fills, data bars and icons of the row.
        rowLayers(rFill.mnRow)
            .maBackground.push_back(new primitive2d::PolyPolygonColorPrimitive2D(
                basegfx::B2DPolyPolygon(aPolygon), rFill.maColor.getBColor()));
    }
}

void CellPrimitiveBuilder::Impl::placeBackground()
{
    const std::vector<CellFill>& rFills = maContent.maFills;
    const std::vector<CellDataBar>& rBars = maContent.maDataBars;
    const std::vector<CellIconSet>& rIcons = maContent.maIconSets;
    size_t nFill = 0;
    size_t nBar = 0;
    size_t nIcon = 0;
    while (nFill < rFills.size() || nBar < rBars.size() || nIcon < rIcons.size())
    {
        SCROW nRow = mrDocument.MaxRow();
        if (nFill < rFills.size())
            nRow = std::min(nRow, rFills[nFill].mnRow);
        if (nBar < rBars.size())
            nRow = std::min(nRow, rBars[nBar].mnRow);
        if (nIcon < rIcons.size())
            nRow = std::min(nRow, rIcons[nIcon].mnRow);
        const double fTop = mrGeometry.getRowStart(nRow);
        const double fBottom = fTop + mrGeometry.getRowHeight(nRow);
        auto cellRange = [&](SCCOL nColumn)
        {
            const double fLeft = mrGeometry.getColumnStart(nColumn);
            return basegfx::B2DRange(fLeft, fTop, fLeft + mrGeometry.getColumnWidth(nColumn),
                                     fBottom);
        };

        // The data bars and icons of the row, cell by cell, the bar of a cell below its icon.
        for (;;)
        {
            const bool bBar = nBar < rBars.size() && rBars[nBar].mnRow == nRow;
            const bool bIcon = nIcon < rIcons.size() && rIcons[nIcon].mnRow == nRow;
            if (bBar && (!bIcon || rBars[nBar].mnColumn <= rIcons[nIcon].mnColumn))
            {
                addDataBar(rBars[nBar].maInfo, cellRange(rBars[nBar].mnColumn), nRow);
                ++nBar;
            }
            else if (bIcon)
            {
                addIconSet(rIcons[nIcon].maInfo, cellRange(rIcons[nIcon].mnColumn), nRow);
                ++nIcon;
            }
            else
                break;
        }

        // A row gets one fill primitive per color, made of all the rectangles of that color.
        std::map<Color, basegfx::B2DPolyPolygon> aFills;
        for (; nFill < rFills.size() && rFills[nFill].mnRow == nRow; ++nFill)
        {
            const CellFill& rFill = rFills[nFill];
            const double fLeft = mrGeometry.getColumnStart(rFill.mnStartColumn);
            const double fRight = mrGeometry.getColumnStart(rFill.mnEndColumn)
                                  + mrGeometry.getColumnWidth(rFill.mnEndColumn);
            if (fRight > fLeft)
                aFills[rFill.maColor].append(
                    rectangle(basegfx::B2DRange(fLeft, fTop, fRight, fBottom)));
        }

        // The fills go below the data bars and icons.
        if (aFills.empty())
            continue;
        CellPrimitiveLayers& rLayers = rowLayers(nRow);
        primitive2d::Primitive2DContainer aBackground;
        for (auto& [rColor, rPolyPolygon] : aFills)
            aBackground.push_back(new primitive2d::PolyPolygonColorPrimitive2D(
                std::move(rPolyPolygon), rColor.getBColor()));
        aBackground.append(std::move(rLayers.maBackground));
        rLayers.maBackground = std::move(aBackground);
    }
}

void CellPrimitiveBuilder::Impl::addDataBar(const ScDataBarInfo& rDataBar,
                                            const basegfx::B2DRange& rCell, SCROW nRow)
{
    const double fInset = 2 * maSettings.mfPixelSize;
    basegfx::B2DRange aPaint(rCell.getMinX() + fInset, rCell.getMinY() + fInset,
                             rCell.getMaxX() - fInset, rCell.getMaxY() - fInset);
    if (aPaint.isEmpty())
        return;

    // The bar starts at the zero point of the axis and grows to the right for a positive value and
    // to the left for a negative one, by its length in percent of the room on that side.
    double fZero = aPaint.getMinX();
    if (rDataBar.mnZero)
        fZero = aPaint.getMinX() + aPaint.getWidth() * rDataBar.mnZero / 100.0;

    double fBarStart;
    double fBarEnd;
    if (rDataBar.mnLength < 0)
    {
        fBarEnd = fZero;
        fBarStart = fZero + (fZero - aPaint.getMinX()) * rDataBar.mnLength / 100.0;
    }
    else if (rDataBar.mnLength > 0)
    {
        fBarStart = fZero;
        fBarEnd = fZero + (aPaint.getMaxX() - fZero) * rDataBar.mnLength / 100.0;
    }
    else
        return;

    const basegfx::B2DRange aBar(fBarStart, aPaint.getMinY(), fBarEnd, aPaint.getMaxY());
    if (rDataBar.mbGradient)
    {
        // The bar fades from its color at the axis to white at its end.
        const double fAngle = rDataBar.mnLength < 0 ? M_PI * 1.5 : M_PI * 0.5;
        const attribute::FillGradientAttribute aGradient(
            css::awt::GradientStyle_LINEAR, 0.0, 0.0, 0.0, fAngle,
            basegfx::BColorStops(rDataBar.maColor.getBColor(), COL_WHITE.getBColor()));
        rowLayers(nRow).maBackground.push_back(
            new primitive2d::FillGradientPrimitive2D(aBar, aGradient));
    }
    else
    {
        rowLayers(nRow).maBackground.push_back(new primitive2d::PolyPolygonColorPrimitive2D(
            basegfx::B2DPolyPolygon(rectangle(aBar)), rDataBar.maColor.getBColor()));
    }

    // An axis inside the cell is drawn as a dashed line at the zero point.
    if (!(rDataBar.mnZero && rDataBar.mnZero != 100))
        return;

    basegfx::B2DPolygon aAxis;
    aAxis.append(basegfx::B2DPoint(fZero, rCell.getMinY()));
    aAxis.append(basegfx::B2DPoint(fZero, rCell.getMaxY()));
    const double fDash = 3 * maSettings.mfPixelSize;
    rowLayers(nRow).maBackground.push_back(new primitive2d::PolygonStrokePrimitive2D(
        std::move(aAxis), attribute::LineAttribute(rDataBar.maAxisColor.getBColor()),
        attribute::StrokeAttribute(std::vector<double>{ fDash, fDash })));
}

void CellPrimitiveBuilder::Impl::addIconSet(const ScIconSetInfo& rIconSet,
                                            const basegfx::B2DRange& rCell, SCROW nRow)
{
    const Bitmap& rIcon = ScIconSetFormat::getBitmap(mrDocument.GetIconSetBitmapMap(),
                                                     rIconSet.eIconSetType, rIconSet.nIconIndex);
    const Size aPixelSize = rIcon.GetSizePixel();
    if (aPixelSize.IsEmpty())
        return;

    // The icon is as high as the font of the cell, 10pt when nothing says otherwise.
    double fHeight = rIconSet.mnHeight ? double(rIconSet.mnHeight)
                                       : o3tl::convert(10.0, o3tl::Length::pt, o3tl::Length::twip);
    const double fWidth = fHeight * aPixelSize.Width() / aPixelSize.Height();
    const double fInset = 2 * maSettings.mfPixelSize;
    const double fLeft = rCell.getMinX() + fInset;
    const double fTop = rCell.getMaxY() - fInset - fHeight;

    primitive2d::Primitive2DContainer aIcon{ new primitive2d::BitmapPrimitive2D(
        rIcon, basegfx::utils::createScaleTranslateB2DHomMatrix(fWidth, fHeight, fLeft, fTop)) };
    rowLayers(nRow).maBackground.push_back(new primitive2d::MaskPrimitive2D(
        basegfx::B2DPolyPolygon(rectangle(rCell)), std::move(aIcon)));
}

void CellPrimitiveBuilder::Impl::collectShadows(const ScTableInfo& rInfo)
{
    const RowInfo* pRowInfo = rInfo.mpRowInfo.get();
    for (SCSIZE nArrY = 1; nArrY + 1 < rInfo.mnArrCount; ++nArrY)
    {
        const RowInfo& rRow = pRowInfo[nArrY];
        const SCROW nRow = rRow.nRowNo;
        for (SCCOL nColumn = mnStartColumn; nColumn <= mnEndColumn; ++nColumn)
        {
            if (isColumnHidden(nColumn))
                continue;
            const ScCellInfo& rCell = rRow.cellInfo(nColumn);
            for (int nPass = 0; nPass < 2; ++nPass) // horizontal, then vertical
            {
                const SvxShadowItem* pShadow = nPass ? rCell.pVShadowOrigin : rCell.pHShadowOrigin;
                if (!pShadow)
                    continue;
                maContent.maShadows.push_back(
                    CellShadow{ nColumn, nRow, nPass ? rCell.eVShadowPart : rCell.eHShadowPart,
                                pShadow->GetLocation(), pShadow->GetWidth(),
                                pShadow->GetColor() });
            }
        }
    }
}

void CellPrimitiveBuilder::Impl::placeShadows()
{
    for (const CellShadow& rShadow : maContent.maShadows)
    {
        const double fTop = mrGeometry.getRowStart(rShadow.mnRow);
        const double fRowHeight = mrGeometry.getRowHeight(rShadow.mnRow);
        const double fLeft = mrGeometry.getColumnStart(rShadow.mnColumn);
        const double fWidth = mrGeometry.getColumnWidth(rShadow.mnColumn);
        double fShadowLeft = fLeft;
        double fShadowRight = fLeft + fWidth;
        double fShadowTop = fTop;
        double fShadowBottom = fTop + fRowHeight;

        const double fSize = rShadow.mnSize;
        const double fSizeX = std::min(fSize, fWidth);
        const double fSizeY = std::min(fSize, fRowHeight);
        const SvxShadowLocation eLocation = rShadow.meLocation;
        const bool bTop
            = eLocation == SvxShadowLocation::TopLeft || eLocation == SvxShadowLocation::TopRight;
        const bool bLeftSide = eLocation == SvxShadowLocation::TopLeft
                               || eLocation == SvxShadowLocation::BottomLeft;

        const ScShadowPart ePart = rShadow.mePart;
        if (ePart == SC_SHADOW_HORIZ || ePart == SC_SHADOW_HSTART || ePart == SC_SHADOW_CORNER)
        {
            if (bTop)
                fShadowTop = fShadowBottom - fSizeY;
            else
                fShadowBottom = fShadowTop + fSizeY;
        }
        if (ePart == SC_SHADOW_VERT || ePart == SC_SHADOW_VSTART || ePart == SC_SHADOW_CORNER)
        {
            if (bLeftSide)
                fShadowLeft = fShadowRight - fSizeX;
            else
                fShadowRight = fShadowLeft + fSizeX;
        }
        if (ePart == SC_SHADOW_HSTART)
        {
            if (bLeftSide)
                fShadowRight -= fSizeX;
            else
                fShadowLeft += fSizeX;
        }
        if (ePart == SC_SHADOW_VSTART)
        {
            if (bTop)
                fShadowBottom -= fSizeY;
            else
                fShadowTop += fSizeY;
        }

        const basegfx::B2DRange aShadow(fShadowLeft, fShadowTop, fShadowRight, fShadowBottom);
        if (!aShadow.isEmpty())
            maRangeLayers.maBorders.push_back(new primitive2d::PolyPolygonColorPrimitive2D(
                basegfx::B2DPolyPolygon(rectangle(aShadow)), rShadow.maColor.getBColor()));
    }
}

void CellPrimitiveBuilder::Impl::placeBorders(ScTableInfo& rInfo, SCCOL nStartColumn,
                                              SCCOL nEndColumn)
{
    svx::frame::Array& rArray = rInfo.maArray;
    const size_t nColumnCount = rArray.GetColCount();
    const size_t nRowCount = rArray.GetRowCount();
    if (nColumnCount < 3 || nRowCount < 3)
        return;

    // The border array works in whole units, which are pixels for a scaled geometry and twips
    // otherwise. The primitives are scaled back to twips afterwards. The sizes are set before
    // each use and not kept: the array can be the one of the caller, which ScOutputData draws
    // from too, and ScOutputData::DrawFrame sets its own sizes before it draws.
    const double fScaleX = mrGeometry.isScaled() ? mrGeometry.getScaleX() : 1.0;
    const double fScaleY = mrGeometry.isScaled() ? mrGeometry.getScaleY() : 1.0;
    const RowInfo* pRowInfo = rInfo.mpRowInfo.get();

    auto rowHeight = [&](SCSIZE nArrY)
    {
        const SCROW nRow = pRowInfo[nArrY].nRowNo;
        if (mrDocument.ValidRow(nRow))
            return mrGeometry.getRowHeight(nRow);
        // The row above row 0 is a dummy that is never seen.
        return double(pRowInfo[nArrY].nHeight) / fScaleY;
    };

    const double fTop = mrGeometry.getRowStart(pRowInfo[1].nRowNo) - rowHeight(0);
    double fPosition = std::round(fTop * fScaleY);
    rArray.SetYOffset(sal_Int32(fPosition));
    double fEdge = fTop;
    for (size_t nRow = 0; nRow < nRowCount; ++nRow)
    {
        fEdge += rowHeight(nRow);
        const double fNewPosition = std::round(fEdge * fScaleY);
        rArray.SetRowHeight(nRow, sal_Int32(fNewPosition - fPosition));
        fPosition = fNewPosition;
    }

    const double fLeft
        = mrGeometry.getColumnStart(nStartColumn) - mrGeometry.getColumnWidth(nStartColumn - 1);
    fPosition = std::round(fLeft * fScaleX);
    rArray.SetXOffset(sal_Int32(fPosition));
    fEdge = fLeft;
    for (SCCOL nColumn = nStartColumn - 1; nColumn <= nEndColumn + 1; ++nColumn)
    {
        fEdge += mrGeometry.getColumnWidth(nColumn);
        const double fNewPosition = std::round(fEdge * fScaleX);
        rArray.SetColWidth(nColumn - (nStartColumn - 1), sal_Int32(fNewPosition - fPosition));
        fPosition = fNewPosition;
    }

    primitive2d::Primitive2DContainer aBorders
        = rArray.CreateB2DPrimitiveRange(1, 1, nColumnCount - 2, nRowCount - 2, nullptr);
    if (aBorders.empty())
        return;

    if (mrGeometry.isScaled())
    {
        maRangeLayers.maBorders.push_back(new primitive2d::TransformPrimitive2D(
            basegfx::utils::createScaleB2DHomMatrix(1.0 / fScaleX, 1.0 / fScaleY),
            std::move(aBorders)));
    }
    else
        maRangeLayers.maBorders.append(std::move(aBorders));
}

bool CellPrimitiveBuilder::Impl::isCellTextHidden(SCCOL nColumn, SCROW nRow) const
{
    return isCellContentHidden(mrDocument, ScAddress(nColumn, nRow, mnTab),
                               mrDocument.IsTabProtected(mnTab), maSettings.mbShowFormulas, false);
}

bool CellPrimitiveBuilder::Impl::isAvailable(SCCOL nColumn, SCROW nRow) const
{
    return isAvailableForOverflow(mrDocument, ScAddress(nColumn, nRow, mnTab),
                                  mrDocument.IsTabProtected(mnTab), maSettings.mbShowFormulas,
                                  false);
}

bool CellPrimitiveBuilder::Impl::readSource(SCCOL nColumn, SCROW nRow, CellSource& rSource) const
{
    rSource.mnColumn = nColumn;
    rSource.mnRow = nRow;
    rSource.maCell.assign(mrDocument, ScAddress(nColumn, nRow, mnTab));
    if (rSource.maCell.isEmpty() || isCellTextHidden(nColumn, nRow))
        return false;

    rSource.maPattern.setScPatternAttr(mrDocument.GetPattern(nColumn, nRow, mnTab));
    rSource.mpCondSet = mrDocument.GetCondResult(nColumn, nRow, mnTab);
    rSource.mpTableSet = mrDocument.GetTableFormatSet(nColumn, nRow, mnTab);

    const ScMergeAttr& rMerge = rSource.getPattern().GetItem(ATTR_MERGE);
    rSource.mnMergeColumns = std::max<SCCOL>(1, rMerge.GetColMerge());
    rSource.mnMergeRows = std::max<SCROW>(1, rMerge.GetRowMerge());
    return true;
}

bool CellPrimitiveBuilder::Impl::isValueHiddenByConditionalFormat(const CellSource& rSource) const
{
    const ScCondFormatIndexes& rKeys
        = rSource.getPattern().GetItem(ATTR_CONDITIONAL).GetCondFormatData();
    const ScConditionalFormatList* pList = mrDocument.GetCondFormList(mnTab);
    if (rKeys.empty() || !pList)
        return false;

    const ScAddress aAddress(rSource.mnColumn, rSource.mnRow, mnTab);
    bool bDataBarFound = false;
    bool bIconSetFound = false;
    for (sal_uInt32 nKey : rKeys)
    {
        const ScConditionalFormat* pFormat = pList->GetFormat(nKey);
        if (!pFormat)
            continue;
        const ScCondFormatData aData = pFormat->GetData(rSource.maCell, aAddress);
        if (aData.pDataBar && !bDataBarFound)
        {
            if (!aData.pDataBar->mbShowValue)
                return true;
            bDataBarFound = true;
        }
        if (aData.pIconSet && !bIconSetFound)
        {
            if (!aData.pIconSet->mbShowValue)
                return true;
            bIconSetFound = true;
        }
        if (bDataBarFound && bIconSetFound)
            break;
    }
    return false;
}

CellTextArea CellPrimitiveBuilder::Impl::decideTextArea(const CellSource& rSource, double fNeeded,
                                                        SvxCellHorJustify eHorJust,
                                                        bool bNoOverflow, bool bBreak,
                                                        TextSizes& rSizes) const
{
    const SCCOL nColumn = rSource.mnColumn;
    const SCROW nRow = rSource.mnRow;
    const bool bMerged = rSource.mnMergeColumns > 1 || rSource.mnMergeRows > 1;

    CellTextArea aArea;
    aArea.mnLeftColumn = nColumn;
    aArea.mnRightColumn = nColumn + rSource.mnMergeColumns - 1;

    // Only the sizes of the cells decide, not where the cells are.
    const basegfx::B2DRange aCell = mrGeometry.getRange(nColumn, nRow, aArea.mnRightColumn,
                                                        nRow + rSource.mnMergeRows - 1);
    const double fWidth = aCell.getWidth();
    rSizes.mfColumnWidth = fWidth;
    rSizes.mfAlignWidth = fWidth;
    rSizes.mfClipWidth = fWidth;
    rSizes.mfAlignHeight = aCell.getHeight();
    if (fNeeded <= fWidth)
    {
        // Text that also fits beside the autofilter button is aligned and clipped beside it, which
        // always holds for wrapped text.
        if (rSource.getPattern().GetItem(ATTR_MERGE_FLAG).GetValue()
            & (ScMF::Auto | ScMF::Button | ScMF::ButtonPopup))
        {
            const double fButton = constDropDownPixels * maSettings.mfPixelSize;
            if (fNeeded + fButton <= fWidth)
            {
                aArea.mbBesideButton = true;
                rSizes.mfAlignWidth = fWidth - fButton;
                rSizes.mfClipWidth = rSizes.mfAlignWidth;
            }
        }
        return aArea;
    }

    double fMissing = fNeeded - fWidth;
    double fLeftMissing = 0.0;
    double fRightMissing = 0.0;
    switch (eHorJust)
    {
        case SvxCellHorJustify::Left:
            fRightMissing = fMissing;
            break;
        case SvxCellHorJustify::Right:
            fLeftMissing = fMissing;
            break;
        case SvxCellHorJustify::Center:
            fLeftMissing = fMissing / 2;
            fRightMissing = fMissing - fLeftMissing;
            break;
        default:
            break;
    }

    if (!bMerged && !bNoOverflow && !bBreak)
    {
        // The text overflows into empty neighbors as far as it needs.
        SCCOL nRightColumn = aArea.mnRightColumn;
        while (fRightMissing > 0 && nRightColumn < mrDocument.MaxCol()
               && isAvailable(nRightColumn + 1, nRow))
        {
            ++nRightColumn;
            const double fAdd = mrGeometry.getColumnWidth(nRightColumn);
            fRightMissing -= fAdd;
            rSizes.mfClipWidth += fAdd;
        }
        SCCOL nLeftColumn = aArea.mnLeftColumn;
        while (fLeftMissing > 0 && nLeftColumn > 0 && isAvailable(nLeftColumn - 1, nRow))
        {
            --nLeftColumn;
            const double fAdd = mrGeometry.getColumnWidth(nLeftColumn);
            fLeftMissing -= fAdd;
            rSizes.mfClipWidth += fAdd;
        }
        aArea.mnLeftColumn = nLeftColumn;
        aArea.mnRightColumn = nRightColumn;
    }

    // Text that is still cut off leaves room for the arrow that marks it.
    if (fRightMissing > 0 && maSettings.mbClipMarks && !bBreak && !bNoOverflow)
    {
        aArea.mbRightMarkRoom = true;
        rSizes.mfClipWidth -= SC_CLIPMARK_SIZE;
    }
    if (fLeftMissing > 0 && maSettings.mbClipMarks && !bBreak && !bNoOverflow)
    {
        aArea.mbLeftMarkRoom = true;
        rSizes.mfClipWidth -= SC_CLIPMARK_SIZE;
    }

    aArea.mbLeftClip = fLeftMissing > 0;
    aArea.mbRightClip = fRightMissing > 0;
    return aArea;
}

void CellPrimitiveBuilder::Impl::placeTextArea(SCCOL nColumn, SCROW nRow, SCCOL nEndColumn,
                                               SCROW nEndRow, const CellTextArea& rArea,
                                               basegfx::B2DRange& rAlign,
                                               basegfx::B2DRange& rClip) const
{
    rAlign = mrGeometry.getRange(nColumn, nRow, nEndColumn, nEndRow);
    if (rArea.mbBesideButton)
        rAlign = basegfx::B2DRange(rAlign.getMinX(), rAlign.getMinY(),
                                   rAlign.getMaxX() - constDropDownPixels * maSettings.mfPixelSize,
                                   rAlign.getMaxY());

    double fLeft = rAlign.getMinX();
    double fRight = rAlign.getMaxX();
    if (rArea.mnLeftColumn < nColumn)
        fLeft = mrGeometry.getColumnStart(rArea.mnLeftColumn);
    if (rArea.mnRightColumn > nEndColumn)
        fRight = mrGeometry.getColumnStart(rArea.mnRightColumn)
                 + mrGeometry.getColumnWidth(rArea.mnRightColumn);
    if (rArea.mbLeftMarkRoom)
        fLeft += SC_CLIPMARK_SIZE;
    if (rArea.mbRightMarkRoom)
        fRight -= SC_CLIPMARK_SIZE;
    rClip = basegfx::B2DRange(fLeft, rAlign.getMinY(), fRight, rAlign.getMaxY());
}

void CellPrimitiveBuilder::Impl::addClipMarks(SCROW nRow, SCROW nEndRow, SCCOL nLeftColumn,
                                              SCCOL nRightColumn, bool bLeft, bool bRight)
{
    if (!maSettings.mbClipMarks)
        return;

    if (bRight)
        rowLayers(nRow).maMarks.push_back(
            new CellMarkPrimitive2D(CellMarkKind::ClipRight, nRightColumn, nRow,
                                    mrGeometry.getRange(nRightColumn, nRow, nRightColumn, nEndRow),
                                    maSettings.maClipMarkColor, maSettings.mfPixelSize));
    if (bLeft)
        rowLayers(nRow).maMarks.push_back(
            new CellMarkPrimitive2D(CellMarkKind::ClipLeft, nLeftColumn, nRow,
                                    mrGeometry.getRange(nLeftColumn, nRow, nLeftColumn, nEndRow),
                                    maSettings.maClipMarkColor, maSettings.mfPixelSize));
}

void CellPrimitiveBuilder::Impl::addOverflowCover(SCCOL nColumn, SCCOL nEndColumn, SCROW nRow,
                                                  SCCOL nLeftColumn, SCCOL nRightColumn)
{
    if (nLeftColumn == nColumn && nRightColumn == nEndColumn)
        return;

    maCoverAreas[nRow].push_back({ nLeftColumn, nRow, nRightColumn, nRow,
                                   mrGeometry.getRange(nLeftColumn, nRow, nRightColumn, nRow) });
}

void CellPrimitiveBuilder::Impl::addCellText(SCCOL nColumn, SCROW nRow, const ScCellInfo* pInfo)
{
    if (!maTextDone.emplace(nColumn, nRow).second)
        return;

    if (maSettings.moSkipCell && maSettings.moSkipCell->Col() == nColumn
        && maSettings.moSkipCell->Row() == nRow)
        return;

    // A data bar or an icon set can hide the value it shows.
    if (pInfo
        && ((pInfo->pDataBar && !pInfo->pDataBar->mbShowValue)
            || (pInfo->pIconSet && !pInfo->pIconSet->mbShowValue)))
        return;

    CellSource aSource;
    if (!readSource(nColumn, nRow, aSource))
        return;

    // A cell outside the range has no info from FillInfo, so its conditional formats are read here.
    if (!pInfo && isValueHiddenByConditionalFormat(aSource))
        return;

    if (!addSimpleText(aSource))
        addEditText(aSource);
}

bool CellPrimitiveBuilder::Impl::addSimpleText(const CellSource& rSource)
{
    const ScRefCellValue& rCell = rSource.maCell;
    if (rCell.getType() == CELLTYPE_EDIT)
        return false;

    const ScPatternAttr& rPattern = rSource.getPattern();
    const SfxItemSet* pCondSet = rSource.mpCondSet;
    const SfxItemSet* pTableSet = rSource.mpTableSet;
    const SCCOL nColumn = rSource.mnColumn;
    const SCROW nRow = rSource.mnRow;

    SvNumberFormatter* pFormatter = mrDocument.GetFormatTable();
    const sal_uInt32 nFormat = rPattern.GetNumberFormat(pFormatter, pCondSet);

    SvtScriptType nScript
        = mrDocument.GetCellScriptType(ScAddress(nColumn, nRow, mnTab), nFormat, &rCell);
    if (nScript == SvtScriptType::NONE)
        nScript = ScGlobal::GetDefaultScriptType();

    const SvxCellOrientation eOrient = rPattern.GetCellOrientation(pCondSet);
    SvxCellHorJustify eHorJustAttr = rPattern.GetItem(ATTR_HOR_JUSTIFY, pCondSet).GetValue();
    SvxCellVerJustify eVerJust = rPattern.GetItem(ATTR_VER_JUSTIFY, pCondSet).GetValue();
    if (eVerJust == SvxCellVerJustify::Standard)
        eVerJust = SvxCellVerJustify::Bottom;
    const bool bLineBreak = sc::wrapsTextAutomatically(
        rPattern.GetItem(ATTR_LINEBREAK, pCondSet).GetValue(), rCell.hasNumeric());
    const bool bRepeatAttr = eHorJustAttr == SvxCellHorJustify::Repeat;
    const bool bRotated
        = !bRepeatAttr && rPattern.GetItem(ATTR_ROTATE_VALUE, pCondSet).GetValue() != 0_deg100;

    // The EditEngine lays out rotated, stacked, wrapped, distributed and mixed-script text.
    if ((!bRepeatAttr && eOrient != SvxCellOrientation::Standard) || bRotated
        || isAmbiguousScript(nScript) || bLineBreak || eHorJustAttr == SvxCellHorJustify::Block)
        return false;

    const Color* pFormatColor = nullptr;
    OUString aString
        = ScCellFormat::GetString(rCell, nFormat, &pFormatColor, nullptr, mrDocument,
                                  maSettings.mbShowNullValues, maSettings.mbShowFormulas, true);

    // A format can repeat a character to fill the cell, marked by an escape character before it.
    sal_Int32 nRepeatPosition = -1;
    sal_Unicode cRepeat = 0;
    if (nFormat)
    {
        nRepeatPosition = aString.indexOf(0x1B);
        if (nRepeatPosition != -1)
        {
            if (nRepeatPosition + 1 == aString.getLength())
                nRepeatPosition = -1;
            else
            {
                cRepeat = aString[nRepeatPosition + 1];
                aString = aString.replaceAt(nRepeatPosition, 2, u"");
            }
        }
    }
    if (aString.getLength() > constMaxDrawTextLength)
        aString = aString.copy(0, constMaxDrawTextLength);

    bool bCellIsValue = rCell.getType() == CELLTYPE_VALUE;
    bool bCellIsCallable = false;
    if (rCell.getType() == CELLTYPE_FORMULA)
    {
        ScFormulaCell* pFormulaCell = rCell.getFormula();
        if (pFormulaCell->IsMultilineResult())
            return false;
        bCellIsValue = pFormulaCell->IsRunning() || pFormulaCell->IsValue();
        bCellIsCallable = pFormulaCell->IsCallable();
    }
    if (hasEditCharacters(aString, nRepeatPosition >= 0))
        return false;

    vcl::Font aFont;
    rPattern.fillFont(aFont,
                      maSettings.mbAutomaticColors ? ScAutoFontColorMode::Raw
                                                   : ScAutoFontColorMode::Display,
                      nullptr, nullptr, pCondSet, pTableSet, nScript, &maSettings.maDocumentColor,
                      &maSettings.maFontColor);
    aFont.SetAlignment(ALIGN_BASELINE);
    aFont.SetKerning(FontKerning::NONE);
    if (pFormatColor)
        aFont.SetColor(*pFormatColor);
    const double fBaseFontHeight = aFont.GetFontSize().Height();

    primitive2d::TextLayouterDevice& rLayouter = getTextLayouter();
    rLayouter.setFont(aFont);
    // The width of a text is where its last advance ends. The advances of the last measured text
    // are kept for drawing it, which is valid because the font changes only before a measurement.
    OUString aMeasuredText;
    std::vector<double> aMeasuredAdvances;
    auto measure = [&rLayouter, &aMeasuredText, &aMeasuredAdvances](const OUString& rText)
    {
        aMeasuredText = rText;
        aMeasuredAdvances = rText.isEmpty() ? std::vector<double>()
                                            : rLayouter.getTextArray(rText, 0, rText.getLength());
        return aMeasuredAdvances.empty() ? 0.0 : aMeasuredAdvances.back();
    };

    const SvxMarginItem& rMargin = rPattern.GetItem(ATTR_MARGIN, pCondSet);
    sal_uInt16 nIndent = 0;
    if (eHorJustAttr == SvxCellHorJustify::Left || eHorJustAttr == SvxCellHorJustify::Right)
        nIndent = rPattern.GetItem(ATTR_INDENT, pCondSet).GetValue();
    const double fLeftTotal = rMargin.GetLeftMargin() + nIndent;
    const double fRightTotal = rMargin.GetRightMargin() + nIndent;
    const SvxCellHorJustify eHorJust = getAlignmentFromContext(
        eHorJustAttr, bCellIsValue, bCellIsCallable, aString, rPattern, pCondSet, mrDocument, mnTab,
        isNumberFormatText(mrDocument, nColumn, nRow, mnTab));

    const bool bRepeat = bRepeatAttr;
    const bool bShrink = !bRepeat && rPattern.GetItem(ATTR_SHRINKTOFIT, pCondSet).GetValue();
    const double fTotalMargin = rMargin.GetLeftMargin() + nIndent + rMargin.GetRightMargin();

    // A number, a repeated text and a text that shrinks to fit stay inside their cell.
    const bool bNoOverflow = bCellIsValue || bRepeat || bShrink;
    double fTextWidth = measure(aString);
    TextSizes aSizes;
    CellTextArea aArea
        = decideTextArea(rSource, fTextWidth + fTotalMargin, eHorJust, bNoOverflow, false, aSizes);

    CellTextFlags eFlags = CellTextFlags::NONE;

    // Fill the room of the cell with the repeat character of the number format.
    if (std::optional<OUString> oFilled
        = fillWithRepeatCharacter(aString, nRepeatPosition, cRepeat,
                                  aSizes.mfColumnWidth - fTotalMargin - fTextWidth, 1.0, measure))
    {
        aString = *oFilled;
        fTextWidth = measure(aString);
    }

    if (bShrink && (aArea.mbLeftClip || aArea.mbRightClip))
    {
        const double fAvailable = aSizes.mfAlignWidth - fTotalMargin;
        if (fAvailable > 0 && fTextWidth > 0)
        {
            double fScale = fAvailable / fTextWidth;
            auto applyScale = [&]()
            {
                aFont.SetFontHeight(tools::Long(fBaseFontHeight * fScale));
                rLayouter.setFont(aFont);
                fTextWidth = measure(aString);
                return fTextWidth;
            };
            if (shrinkToFit(fAvailable, applyScale,
                            [&]()
                            {
                                fScale *= 0.9;
                                return applyScale();
                            }))
            {
                aArea.mbLeftClip = aArea.mbRightClip = false;
                eFlags |= CellTextFlags::Shrink;
            }
        }
    }

    if (bRepeat && !aArea.mbLeftClip && !aArea.mbRightClip)
    {
        if (std::optional<OUString> oRepeated = repeatToWidth(
                aString, fTextWidth, aSizes.mfAlignWidth - fTotalMargin, 0.0, measure))
        {
            aString = *oRepeated;
            fTextWidth = measure(aString);
            eFlags |= CellTextFlags::Repeat;
        }
    }

    // Only text that may overflow gets the arrows that mark the cut.
    bool bClipLeftMark = aArea.mbLeftClip && !bNoOverflow;
    bool bClipRightMark = aArea.mbRightClip && !bNoOverflow;

    // A number that does not fit is shown with fewer decimals, or as "###".
    if (bCellIsValue && (aArea.mbLeftClip || aArea.mbRightClip))
    {
        const NumberWidths aWidths{
            [&]()
            {
                double fMaxDigit = 0.0;
                for (char cDigit = '0'; cDigit <= '9'; ++cDigit)
                    fMaxDigit = std::max(fMaxDigit, measure(OUString(sal_Unicode(cDigit))));
                return fMaxDigit;
            },
            [&]() { return measure(u"-"_ustr); },
            [&]() { return measure(ScGlobal::getLocaleData().getLocaleItem().decimalSeparator); },
            [&]() { return measure(u"E"_ustr); }
        };
        OUString aShort(aString);
        // With the formulas shown, every number that does not fit shows "###".
        const NumberFit eFit
            = maSettings.mbShowFormulas
                  ? NumberFit::Hash
                  : fitNumberToWidth(rCell, nFormat, false, mrDocument,
                                     aSizes.mfColumnWidth - fTotalMargin, aWidths, measure, aShort);
        if (eFit == NumberFit::Fits || eFit == NumberFit::Failed)
            aString = aShort;
        const bool bHash = eFit == NumberFit::Hash;
        if (bHash)
        {
            aString = u"###"_ustr;
            eFlags |= CellTextFlags::HashFill;
            if (eHorJust == SvxCellHorJustify::Left)
                bClipRightMark = true;
            else if (eHorJust == SvxCellHorJustify::Right)
                bClipLeftMark = true;
            else
                bClipLeftMark = bClipRightMark = true;
            // A number never overflows, so no room was taken for the arrows yet.
            assert(!aArea.mbLeftMarkRoom && !aArea.mbRightMarkRoom);
            aArea.mbLeftMarkRoom = bClipLeftMark;
            aArea.mbRightMarkRoom = bClipRightMark;
            aSizes.mfClipWidth -= (bClipLeftMark ? SC_CLIPMARK_SIZE : 0.0)
                                  + (bClipRightMark ? SC_CLIPMARK_SIZE : 0.0);
        }
        fTextWidth = measure(aString);
        if (fTextWidth + fTotalMargin <= aSizes.mfClipWidth)
            aArea.mbLeftClip = aArea.mbRightClip = false;
    }

    const double fAscent = rLayouter.getFontAscent();
    const double fDescent = rLayouter.getFontDescent();

    // Text taller than the cell is cut off at the bottom.
    double fNeededHeight = fAscent + fDescent;
    switch (eVerJust)
    {
        case SvxCellVerJustify::Top:
        case SvxCellVerJustify::Block:
            fNeededHeight += rMargin.GetTopMargin();
            break;
        case SvxCellVerJustify::Center:
            fNeededHeight += std::abs(rMargin.GetTopMargin() - rMargin.GetBottomMargin());
            break;
        default:
            fNeededHeight += rMargin.GetBottomMargin();
            break;
    }
    if (fNeededHeight > aSizes.mfAlignHeight)
        eFlags |= CellTextFlags::ClippedBottom;
    if (aArea.mbLeftClip)
        eFlags |= CellTextFlags::ClippedLeft;
    if (aArea.mbRightClip)
        eFlags |= CellTextFlags::ClippedRight;

    CellText aText{ nColumn,
                    nRow,
                    SCCOL(nColumn + rSource.mnMergeColumns - 1),
                    SCROW(nRow + rSource.mnMergeRows - 1),
                    aArea,
                    eHorJust,
                    eVerJust,
                    eFlags,
                    bClipLeftMark,
                    bClipRightMark,
                    fLeftTotal,
                    fRightTotal,
                    double(rMargin.GetRightMargin()),
                    double(rMargin.GetTopMargin()),
                    double(rMargin.GetBottomMargin()),
                    aString,
                    aFont,
                    {},
                    fTextWidth,
                    fAscent,
                    fDescent,
                    false,
                    {},
                    aFont.GetColor(),
                    aFont.GetColor(),
                    maSettings.mbAutomaticColors ? cellSurface(rPattern, pCondSet)
                                                 : std::optional<Color>() };
    if (!aString.isEmpty())
    {
        aText.maAdvances = aMeasuredText == aString
                               ? std::move(aMeasuredAdvances)
                               : rLayouter.getTextArray(aString, 0, aString.getLength());
        aText.mbDecorated
            = aFont.GetUnderline() != LINESTYLE_NONE || aFont.GetOverline() != LINESTYLE_NONE
              || aFont.GetStrikeout() != STRIKEOUT_NONE
              || (aFont.GetEmphasisMark() & FontEmphasisMark::Style) != FontEmphasisMark::NONE
              || aFont.GetRelief() != FontRelief::NONE || aFont.IsShadow();
        if (aText.mbDecorated)
        {
            const Color aUnderline = rPattern.GetItem(ATTR_FONT_UNDERLINE, pCondSet).GetColor();
            if (aUnderline != COL_AUTO)
                aText.maUnderlineColor = aUnderline;
            const Color aOverline = rPattern.GetItem(ATTR_FONT_OVERLINE, pCondSet).GetColor();
            if (aOverline != COL_AUTO)
                aText.maOverlineColor = aOverline;
        }
        else
        {
            // The glyphs are measured in the font the text is laid out in, from its baseline.
            aText.maInkBounds = rLayouter.getTextBoundRect(aString, 0, aString.getLength());
        }
    }
    maContent.maTexts.push_back(std::move(aText));
    placeText(maContent.maTexts.back());
    return true;
}

void CellPrimitiveBuilder::Impl::placeText(const CellText& rText)
{
    basegfx::B2DRange aAlign;
    basegfx::B2DRange aClipArea;
    placeTextArea(rText.mnColumn, rText.mnRow, rText.mnEndColumn, rText.mnEndRow, rText.maArea,
                  aAlign, aClipArea);

    double fX = aAlign.getMinX();
    switch (rText.meHorJust)
    {
        case SvxCellHorJustify::Left:
            fX += rText.mfLeftIndent;
            break;
        case SvxCellHorJustify::Right:
            fX += aAlign.getWidth() - rText.mfWidth - rText.mfRightIndent;
            break;
        case SvxCellHorJustify::Center:
            fX += (aAlign.getWidth() - rText.mfWidth + rText.mfLeftIndent - rText.mfRightMargin)
                  / 2;
            break;
        default:
            break;
    }
    const double fTextHeight = rText.mfAscent + rText.mfDescent;
    double fY = aAlign.getMinY();
    switch (rText.meVerJust)
    {
        case SvxCellVerJustify::Top:
        case SvxCellVerJustify::Block:
            fY += rText.mfTopMargin;
            break;
        case SvxCellVerJustify::Center:
            fY += (aAlign.getHeight() + rText.mfTopMargin - fTextHeight - rText.mfBottomMargin) / 2;
            break;
        default:
            fY += aAlign.getHeight() - fTextHeight - rText.mfBottomMargin;
            break;
    }

    const bool bHorizontalClip
        = bool(rText.meFlags & (CellTextFlags::ClippedLeft | CellTextFlags::ClippedRight));
    const bool bVerticalClip = bool(rText.meFlags & CellTextFlags::ClippedBottom);
    // Only the dimension that is cut off is clipped, so text that fits is drawn whole.
    const double fHuge = 1e9;
    const basegfx::B2DRange aClip(bHorizontalClip ? aClipArea.getMinX() : -fHuge,
                                  bVerticalClip ? aClipArea.getMinY() : -fHuge,
                                  bHorizontalClip ? aClipArea.getMaxX() : fHuge,
                                  bVerticalClip ? aClipArea.getMaxY() : fHuge);

    primitive2d::Primitive2DContainer aText;
    basegfx::B2DRange aTextRange;
    if (!rText.maText.isEmpty())
    {
        const vcl::Font& rFont = rText.maFont;
        basegfx::B2DVector aFontSize;
        const attribute::FontAttribute aFontAttribute
            = primitive2d::getFontAttributeFromVclFont(aFontSize, rFont, false, false);
        const basegfx::B2DHomMatrix aTransform(basegfx::utils::createScaleTranslateB2DHomMatrix(
            aFontSize.getX(), aFontSize.getY(), fX, fY + rText.mfAscent));
        const css::lang::Locale aLocale(LanguageTag::convertToLocale(rFont.GetLanguage()));
        const basegfx::BColor aFontColor(rFont.GetColor().getBColor());
        std::vector<double> aDXArray(rText.maAdvances);

        if (rText.mbDecorated)
        {
            const FontEmphasisMark eEmphasis = rFont.GetEmphasisMark();
            aText.push_back(new primitive2d::TextDecoratedPortionPrimitive2D(
                aTransform, rText.maText, 0, rText.maText.getLength(), std::move(aDXArray), {},
                aFontAttribute, aLocale, aFontColor, COL_TRANSPARENT, 0, 100, 0, false,
                rText.maOverlineColor.getBColor(), rText.maUnderlineColor.getBColor(),
                primitive2d::mapFontLineStyleToTextLine(rFont.GetOverline()),
                primitive2d::mapFontLineStyleToTextLine(rFont.GetUnderline()), false,
                primitive2d::mapFontStrikeoutToTextStrikeout(rFont.GetStrikeout()),
                rFont.IsWordLineMode(), mapEmphasisMark(eEmphasis),
                bool(eEmphasis & FontEmphasisMark::PosAbove),
                bool(eEmphasis & FontEmphasisMark::PosBelow), mapRelief(rFont.GetRelief()),
                rFont.IsShadow()));
        }
        else
        {
            aTextRange = rText.maInkBounds;
            aTextRange.transform(basegfx::utils::createTranslateB2DHomMatrix(fX, fY + rText.mfAscent));
            aText.push_back(new primitive2d::TextSimplePortionPrimitive2D(
                aTransform, rText.maText, 0, rText.maText.getLength(), std::move(aDXArray), {},
                aFontAttribute, aLocale, aFontColor));
        }
    }

    if (!aText.empty())
    {
        CellPrimitiveLayers& rLayers = rowLayers(rText.mnRow);
        rLayers.maText.push_back(new CellTextPrimitive2D(
            rText.mnColumn, rText.mnRow, aAlign, aClip, bHorizontalClip || bVerticalClip,
            rText.meHorJust, rText.meVerJust, rText.meFlags, std::move(aText), aTextRange,
            rText.moSurface));
        addOverflowCover(rText.mnColumn, rText.mnEndColumn, rText.mnRow,
                         rText.maArea.mnLeftColumn, rText.maArea.mnRightColumn);
    }
    addClipMarks(rText.mnRow, rText.mnEndRow, rText.maArea.mnLeftColumn,
                 rText.maArea.mnRightColumn, rText.mbLeftClipMark, rText.mbRightClipMark);
}

ScFieldEditEngine& CellPrimitiveBuilder::Impl::getEditEngine()
{
    if (!mpEditEngine)
    {
        mpEditEngine
            = std::make_unique<ScFieldEditEngine>(&mrDocument, mrDocument.GetEditEnginePool());
        mpEditEngine->SetUpdateLayout(false);
        mpEditEngine->EnableUndo(false);
        // The cell items are in 1/100 mm, so the engine lays out in 1/100 mm too.
        mpEditEngine->SetRefMapMode(MapMode(MapUnit::Map100thMM));
        EEControlBits nControl = mpEditEngine->GetControlWord();
        nControl &= ~EEControlBits::MARKURLFIELDS;
        nControl &= ~EEControlBits::ONLINESPELLING;
        mpEditEngine->SetControlWord(nControl);
        mpEditEngine->EnableAutoColor(true);
        // Wrapped text of a cell that asks for hyphenation breaks its words as in ScOutputData.
        // The hyphenator is a wrapper that creates the real one only when it is first used.
        mpEditEngine->SetHyphenator(LinguMgr::GetHyphenator());
        mrDocument.ApplyAsianEditSettings(*mpEditEngine);
        mpEditEngine->SetDefaultHorizontalTextDirection(mrDocument.GetEditTextDirection(mnTab));
    }
    return *mpEditEngine;
}

primitive2d::TextLayouterDevice& CellPrimitiveBuilder::Impl::getTextLayouter()
{
    if (!mpTextLayouter)
        mpTextLayouter = std::make_unique<primitive2d::TextLayouterDevice>();
    return *mpTextLayouter;
}

void CellPrimitiveBuilder::Impl::addEditText(const CellSource& rSource)
{
    const ScRefCellValue& rCell = rSource.maCell;
    const ScPatternAttr& rPattern = rSource.getPattern();
    const SfxItemSet* pCondSet = rSource.mpCondSet;
    const SCCOL nColumn = rSource.mnColumn;
    const SCROW nRow = rSource.mnRow;

    ScFieldEditEngine& rEngine = getEditEngine();
    rEngine.SetUpdateLayout(false);
    rEngine.SetText(OUString());

    SvxCellOrientation eOrient = rPattern.GetCellOrientation(pCondSet);
    const SvxCellHorJustify eHorJustAttr = rPattern.GetItem(ATTR_HOR_JUSTIFY, pCondSet).GetValue();
    SvxCellVerJustify eVerJust = rPattern.GetItem(ATTR_VER_JUSTIFY, pCondSet).GetValue();
    const SvxCellJustifyMethod eHorJustMethod
        = rPattern.GetItem(ATTR_HOR_JUSTIFY_METHOD, pCondSet).GetValue();
    // Text turned by 90 or 270 degrees has a vertical orientation and is not rotated, as in
    // ScOutputData.
    Degree100 nRotate = rPattern.GetRotateVal(pCondSet);
    bool bBreak = eHorJustAttr == SvxCellHorJustify::Block
                  || rPattern.GetItem(ATTR_LINEBREAK, pCondSet).GetValue();
    if (eHorJustAttr == SvxCellHorJustify::Repeat)
    {
        // "repeat" turns off orientation and rotation.
        eOrient = SvxCellOrientation::Standard;
        nRotate = 0_deg100;
    }
    SvxRotateMode eRotateMode = rPattern.GetItem(ATTR_ROTATE_MODE, pCondSet).GetValue();
    if (nRotate != 0_deg100)
        sc::normalizeTextRotation(nRotate, eRotateMode);
    // A vertical engine lays out an Asian vertical cell instead of one character per line, as
    // ScOutputData::DrawEditAsianVertical does, and the cell aligns at the top right by default.
    const bool bAsianVertical = eOrient == SvxCellOrientation::Stacked && nRotate == 0_deg100
                                && rPattern.GetItem(ATTR_VERTICAL_ASIAN, pCondSet).GetValue();
    if (bAsianVertical)
    {
        eOrient = SvxCellOrientation::Standard;
        if (eVerJust == SvxCellVerJustify::Standard)
            eVerJust = SvxCellVerJustify::Top;
    }
    const bool bStacked = eOrient == SvxCellOrientation::Stacked;
    const bool bVertical
        = eOrient == SvxCellOrientation::TopBottom || eOrient == SvxCellOrientation::BottomUp;
    const bool bStackedWraps = bStacked && bBreak;
    if (bStacked)
        bBreak = true;

    bool bCellIsValue = false;
    switch (rCell.getType())
    {
        case CELLTYPE_VALUE:
            bCellIsValue = true;
            break;
        case CELLTYPE_FORMULA:
        {
            // A formula that is still being calculated counts as a number.
            ScFormulaCell* pFormulaCell = rCell.getFormula();
            bCellIsValue = pFormulaCell->IsRunning() || pFormulaCell->IsValue();
            break;
        }
        default:
            break;
    }
    // Stacked text has a line per character. Justified text breaks into lines, except a number in a
    // plain number format, as in ScOutputData::LayoutStrings.
    SvNumberFormatter* pFormatter = mrDocument.GetFormatTable();
    const sal_uInt32 nFormat = rPattern.GetNumberFormat(pFormatter, pCondSet);
    if (!bStacked)
    {
        if (eHorJustAttr != SvxCellHorJustify::Block)
            bBreak = sc::wrapsTextAutomatically(bBreak, bCellIsValue);
        else if (bCellIsValue && pFormatter->GetType(nFormat) == SvNumFormatType::NUMBER)
            bBreak = false;
    }

    const OUString aCellString = mrDocument.GetString(nColumn, nRow, mnTab);
    const SvxCellHorJustify eHorJustContext
        = bAsianVertical && eHorJustAttr == SvxCellHorJustify::Standard
              ? SvxCellHorJustify::Right
              : getAlignmentFromContext(eHorJustAttr, bCellIsValue, false, aCellString, rPattern,
                                        pCondSet, mrDocument, mnTab,
                                        isNumberFormatText(mrDocument, nColumn, nRow, mnTab));
    const SvxCellHorJustify eHorJust
        = eHorJustAttr == SvxCellHorJustify::Block ? SvxCellHorJustify::Block : eHorJustContext;

    // The cell gives the engine its defaults and the background for the automatic font color.
    SfxItemSet aSet(rEngine.GetEmptyItemSet());
    rPattern.FillEditItemSet(&aSet, pCondSet, rSource.mpTableSet);
    rEngine.SetDefaults(std::move(aSet));
    EEControlBits nControl = rEngine.GetControlWord();
    if (bStacked)
        nControl |= EEControlBits::ONECHARPERLINE;
    else
        nControl &= ~EEControlBits::ONECHARPERLINE;
    rEngine.SetControlWord(nControl);
    Color aBackColor = rPattern.GetItem(ATTR_BACKGROUND, pCondSet).GetColor();
    if (aBackColor.IsTransparent())
        aBackColor = maSettings.maDocumentColor;
    rEngine.SetBackgroundColor(aBackColor);

    SvxAdjust eAdjust = SvxAdjust::Left;
    if (bStacked)
        eAdjust = SvxAdjust::Center;
    else if (bBreak)
    {
        switch (eHorJust)
        {
            case SvxCellHorJustify::Center:
                eAdjust = SvxAdjust::Center;
                break;
            case SvxCellHorJustify::Right:
                eAdjust = SvxAdjust::Right;
                break;
            case SvxCellHorJustify::Block:
                eAdjust = SvxAdjust::Block;
                break;
            default:
                break;
        }
    }
    // The lines of turned and Asian vertical text run along the height of the cell, so its
    // vertical alignment aligns them, as in ScOutputData::DrawEditParam::setAlignmentToEngine.
    if (bVertical || bAsianVertical)
    {
        sc::setVerticalTextAlignment(
            rEngine, eOrient == SvxCellOrientation::TopBottom || bAsianVertical, eVerJust,
            rPattern.GetItem(ATTR_VER_JUSTIFY_METHOD, pCondSet).GetValue(), eHorJust);
    }
    else
    {
        rEngine.SetDefaultItem(SvxAdjustItem(eAdjust, EE_PARA_JUST));
        rEngine.SetDefaultItem(SvxJustifyMethodItem(eHorJustMethod, EE_PARA_JUST_METHOD));
        if (eVerJust == SvxCellVerJustify::Block)
            rEngine.SetDefaultItem(SvxVerJustifyItem(SvxCellVerJustify::Block, EE_PARA_VER_JUST));
    }

    const SvxMarginItem& rMargin = rPattern.GetItem(ATTR_MARGIN, pCondSet);
    sal_uInt16 nIndent = 0;
    if (eHorJustAttr == SvxCellHorJustify::Left || eHorJustAttr == SvxCellHorJustify::Right)
        nIndent = rPattern.GetItem(ATTR_INDENT, pCondSet).GetValue();
    double fLeftMargin = rMargin.GetLeftMargin() + nIndent;
    double fRightMargin = rMargin.GetRightMargin();
    if (eHorJustAttr == SvxCellHorJustify::Right)
    {
        fLeftMargin = rMargin.GetLeftMargin();
        fRightMargin = rMargin.GetRightMargin() + nIndent;
    }
    const double fTopMargin = rMargin.GetTopMargin();
    const double fBottomMargin = rMargin.GetBottomMargin();

    // Wrapped text lays out at the cell width, other text on a page wide enough for any line.
    const basegfx::B2DRange aCellRange = mrGeometry.getRange(
        nColumn, nRow, nColumn + rSource.mnMergeColumns - 1, nRow + rSource.mnMergeRows - 1);
    const double fInnerWidth = aCellRange.getWidth() - fLeftMargin - fRightMargin;
    const double fInnerHeight = aCellRange.getHeight() - fTopMargin - fBottomMargin;
    Size aPaperSize(1000000, 1000000);
    // Vertical text breaks at the height of the cell, and rotated text at the length of a line
    // that crosses the height of the cell, as in ScOutputData::DrawRotated.
    double fLineLength = std::max(0.0, bVertical ? fInnerHeight : fInnerWidth);
    const double fAbsSin = std::fabs(std::sin(toRadians(nRotate)));
    const double fAbsCos = std::fabs(std::cos(toRadians(nRotate)));
    if (bBreak && nRotate != 0_deg100)
        fLineLength = std::max(0.0, fInnerHeight) / fAbsSin;
    if (bAsianVertical)
    {
        const double fColumnLength
            = fInnerHeight - sc::constAsianVerticalBottomGap * maSettings.mfPixelSize;
        aPaperSize = Size(tools::Long(std::max(0.0, fInnerWidth) * constMm100PerTwip),
                          tools::Long(std::max(0.0, fColumnLength) * constMm100PerTwip));
    }
    else if (bBreak)
        aPaperSize.setWidth(tools::Long(fLineLength * constMm100PerTwip));
    rEngine.SetPaperSize(aPaperSize);

    bool bWrapFields = false;
    if (rCell.getType() == CELLTYPE_EDIT)
    {
        const EditTextObject* pData = rCell.getEditText();
        if (!pData)
            return;
        rEngine.SetTextCurrentDefaults(*pData);
        // ScOutputData cuts a wrapped cell with a field, such as a link, at the cell edges.
        // Stacked text always wraps, so for it the wrap setting of the cell decides.
        if ((bStacked ? bStackedWraps : bBreak) && !bAsianVertical && pData->HasField())
            bWrapFields = true;
    }
    else
    {
        const Color* pColor = nullptr;
        const OUString aString
            = ScCellFormat::GetString(rCell, nFormat, &pColor, nullptr, mrDocument,
                                      maSettings.mbShowNullValues, maSettings.mbShowFormulas);
        rEngine.SetTextCurrentDefaults(aString);
        if (pColor)
        {
            // The text has no attributes, so the number format color goes into the defaults.
            rEngine.SetDefaultItem(SvxColorItem(*pColor, EE_CHAR_COLOR));
        }
    }

    // Setting a text object takes the direction of the object, which is across.
    rEngine.SetVertical(bAsianVertical);
    rEngine.SetUpdateLayout(true);

    // Wrapped lines take the width of the page, other text the width of its longest line. Asian
    // vertical text takes the width of its columns.
    auto engineWidth = [&]()
    {
        if (bBreak && !bStacked && !bAsianVertical && nRotate == 0_deg100)
            return fLineLength;
        return double(rEngine.CalcTextWidth()) * constTwipsPerMm100;
    };
    auto engineHeight = [&]() { return double(rEngine.GetTextHeight()) * constTwipsPerMm100; };

    double fEngineWidth = engineWidth();
    double fEngineHeight = engineHeight();
    if (bBreak && nRotate != 0_deg100)
    {
        // The lines of rotated text get shorter until the turned text fits the height of the cell,
        // in at most 5 steps, as in ScOutputData. A line shorter than 4 pixels takes half the
        // height.
        const double fPixel = maSettings.mfPixelSize;
        for (int nSteps = 5; nSteps > 0;)
        {
            const double fHeight = fInnerHeight - fEngineHeight * fAbsCos + 2 * fPixel;
            double fNewLength = fHeight / fAbsSin + 2 * fPixel;
            if (fNewLength >= fLineLength)
                break;
            if (fNewLength < 4 * fPixel)
            {
                fNewLength = fInnerHeight / 2 / fAbsSin + 2 * fPixel;
                nSteps = 0;
            }
            else
                --nSteps;
            fLineLength = fNewLength;
            rEngine.SetPaperSize(Size(tools::Long(fLineLength * constMm100PerTwip), aPaperSize.Height()));
            fEngineWidth = engineWidth();
            fEngineHeight = engineHeight();
        }
    }
    if (bStacked)
    {
        fEngineWidth = fEngineWidth * 11 / 10;
        // The characters stand centered on each other within the width of the text.
        rEngine.SetPaperSize(
            Size(tools::Long(fEngineWidth * constMm100PerTwip) + 1, aPaperSize.Height()));
    }

    // The extent of the text in the cell, which is turned for vertical text.
    double fExtentX = bVertical ? fEngineHeight : fEngineWidth;
    double fExtentY = bVertical ? fEngineWidth : fEngineHeight;

    CellTextFlags eFlags = CellTextFlags::EditEngine;
    if (bBreak)
        eFlags |= CellTextFlags::Wrap;

    TextSizes aSizes;
    const bool bRepeat = !bBreak && eHorJustAttr == SvxCellHorJustify::Repeat;
    const bool bShrink = !bBreak && rPattern.GetItem(ATTR_SHRINKTOFIT, pCondSet).GetValue()
                         && eHorJustAttr != SvxCellHorJustify::Repeat;
    // A number, a repeated or shrunk text and vertical or rotated text stay inside their cell.
    const bool bNoOverflow
        = bCellIsValue || bRepeat || bShrink || bVertical || nRotate != 0_deg100;
    // Wrapped lines take no width of their own, the way the engine size of the window counts them.
    const double fNeededWidth
        = (bBreak && !bStacked && !bAsianVertical ? 0.0 : fExtentX) + fLeftMargin + fRightMargin;
    CellTextArea aArea
        = decideTextArea(rSource, fNeededWidth, eHorJustContext, bNoOverflow, bBreak, aSizes);

    // Text that runs down the cell has to fit its height, and it may reach into the margins
    // before it shrinks, as in ScOutputData.
    const bool bAlongHeight = bVertical || bAsianVertical;
    if (bShrink
        && (bAlongHeight ? fExtentY > fInnerHeight + fTopMargin + fBottomMargin
                         : aArea.mbLeftClip || aArea.mbRightClip || fExtentY > fInnerHeight))
    {
        // The fonts shrink until the text fits, after the first step at most 7 times by 10%.
        const double fAvailable = bAlongHeight ? fInnerHeight : fInnerWidth;
        const double fNeeded = bAlongHeight ? fExtentY : fExtentX;
        if (fAvailable > 0 && fNeeded > fAvailable)
        {
            auto measure = [&]()
            {
                fEngineWidth = engineWidth();
                fEngineHeight = engineHeight();
                fExtentX = bVertical ? fEngineHeight : fEngineWidth;
                fExtentY = bVertical ? fEngineWidth : fEngineHeight;
                return bAlongHeight ? fExtentY : fExtentX;
            };
            if (shrinkToFit(
                    fAvailable,
                    [&]()
                    {
                        scaleEditFonts(rEngine, tools::Long(fAvailable * 100 / fNeeded));
                        return measure();
                    },
                    [&]()
                    {
                        scaleEditFonts(rEngine, 90);
                        return measure();
                    }))
            {
                aArea.mbLeftClip = aArea.mbRightClip = false;
                eFlags |= CellTextFlags::Shrink;
            }
        }
    }

    // A cell aligned to repeat repeats its text as plain text, as in ScOutputData, when the
    // space holds the formatted text at least twice.
    if (bRepeat && !aArea.mbLeftClip && !aArea.mbRightClip && rEngine.GetParagraphCount() == 1
        && aSizes.mfAlignWidth - fLeftMargin - fRightMargin >= 2 * fEngineWidth)
    {
        const double fAvailable = aSizes.mfAlignWidth - fLeftMargin - fRightMargin;
        const OUString aText = rEngine.GetText();
        rEngine.SetTextCurrentDefaults(aText);
        const double fRepeatWidth = engineWidth();
        const tools::Long nRepeatCount
            = fRepeatWidth > 0 ? static_cast<tools::Long>(fAvailable / fRepeatWidth) : 0;
        if (nRepeatCount > 1)
        {
            OUStringBuffer aRepeated(aText);
            for (tools::Long nRepeat = 1; nRepeat < nRepeatCount; ++nRepeat)
                aRepeated.append(aText);
            rEngine.SetTextCurrentDefaults(aRepeated.makeStringAndClear());
            eFlags |= CellTextFlags::Repeat;
        }
        fEngineWidth = engineWidth();
        fEngineHeight = engineHeight();
        fExtentX = fEngineWidth;
        fExtentY = fEngineHeight;
    }

    bool bClipLeftMark = false;
    bool bClipRightMark = false;
    if (bCellIsValue && (aArea.mbLeftClip || aArea.mbRightClip) && !bVertical
        && nRotate == 0_deg100)
    {
        rEngine.SetTextCurrentDefaults(u"###"_ustr);
        fEngineWidth = engineWidth();
        fEngineHeight = engineHeight();
        fExtentX = fEngineWidth;
        fExtentY = fEngineHeight;
        eFlags |= CellTextFlags::HashFill;
        bClipLeftMark = eHorJustContext != SvxCellHorJustify::Left;
        bClipRightMark = eHorJustContext != SvxCellHorJustify::Right;
        // A number never overflows, so no room was taken for the arrows yet.
        assert(!aArea.mbLeftMarkRoom && !aArea.mbRightMarkRoom);
        aArea.mbLeftMarkRoom = bClipLeftMark;
        aArea.mbRightMarkRoom = bClipRightMark;
        aSizes.mfClipWidth -= (bClipLeftMark ? SC_CLIPMARK_SIZE : 0.0)
                              + (bClipRightMark ? SC_CLIPMARK_SIZE : 0.0);
        if (fExtentX + fLeftMargin + fRightMargin <= aSizes.mfClipWidth)
            aArea.mbLeftClip = aArea.mbRightClip = false;
    }
    else if (!bNoOverflow)
    {
        // Only text that may overflow gets the arrows that mark the cut.
        bClipLeftMark = aArea.mbLeftClip;
        bClipRightMark = aArea.mbRightClip;
    }

    if (!bBreak && !bVertical && !bStacked && !bAsianVertical
        && (eHorJustContext == SvxCellHorJustify::Right
            || eHorJustContext == SvxCellHorJustify::Center))
    {
        // Several paragraphs align against each other within the width of the widest.
        rEngine.SetPaperSize(Size(tools::Long(fEngineWidth * constMm100PerTwip) + 1, 1000000));
        rEngine.SetDefaultItem(SvxAdjustItem(
            eHorJustContext == SvxCellHorJustify::Center ? SvxAdjust::Center : SvxAdjust::Right,
            EE_PARA_JUST));
        fEngineHeight = engineHeight();
        fExtentY = fEngineHeight;
    }

    // Normal and stacked wrapped text that is clearly too high for the cell gets the arrow on the
    // right, and the text is cut before it, as in ScOutputData. Normal text then starts at the top
    // instead of the bottom. Text taller than the cell is cut.
    const double fAlignInnerHeight = aSizes.mfAlignHeight - fTopMargin - fBottomMargin;
    const bool bClearlyTooHigh
        = !bVertical && !bAsianVertical && nRotate == 0_deg100
          && sc::editTextClearlyTooHigh(
              fExtentY * constMm100PerTwip, fAlignInnerHeight * constMm100PerTwip,
              bStacked ? bStackedWraps : bBreak, maSettings.mbClipMarks,
              rEngine.GetParagraphCount() > 1 || rEngine.GetLineCount(0) > 1);
    if (bClearlyTooHigh && !bClipRightMark)
    {
        bClipRightMark = true;
        if (!aArea.mbRightMarkRoom)
        {
            aArea.mbRightMarkRoom = true;
            aSizes.mfClipWidth -= SC_CLIPMARK_SIZE;
        }
    }
    const bool bStartAtTop = bClearlyTooHigh && eVerJust == SvxCellVerJustify::Standard
                             && eOrient == SvxCellOrientation::Standard;
    if (fExtentY > fAlignInnerHeight + 1)
        eFlags |= CellTextFlags::ClippedBottom;
    if (aArea.mbLeftClip)
        eFlags |= CellTextFlags::ClippedLeft;
    if (aArea.mbRightClip)
        eFlags |= CellTextFlags::ClippedRight;
    const bool bClipHorizontally
        = aArea.mbLeftClip || aArea.mbRightClip || bWrapFields
          || (bBreak && !bVertical && !bAsianVertical);
    // A field wider than a line wraps onto more lines than the text height counts, so it can
    // reach below the cell even when the text seems to fit.
    const bool bClipVertically = bool(eFlags & CellTextFlags::ClippedBottom) || bWrapFields;

    // The engine lays out from (0, 0) in 1/100 mm.
    TextHierarchyBreakup aHelper;
    rEngine.StripPortions(aHelper);
    primitive2d::Primitive2DContainer aContent(aHelper.getTextPortionPrimitives());
    if (aContent.empty())
        return;

    maContent.maEditTexts.push_back(CellEditText{ nColumn,
                                                  nRow,
                                                  SCCOL(nColumn + rSource.mnMergeColumns - 1),
                                                  SCROW(nRow + rSource.mnMergeRows - 1),
                                                  aArea,
                                                  eHorJust,
                                                  nRotate != 0_deg100 ? eHorJustAttr
                                                  : bStackedWraps     ? SvxCellHorJustify::Left
                                                                      : eHorJustContext,
                                                  eVerJust,
                                                  eOrient,
                                                  nRotate,
                                                  eRotateMode,
                                                  bAsianVertical,
                                                  bBreak,
                                                  bStartAtTop,
                                                  bClipHorizontally,
                                                  bClipVertically,
                                                  eFlags,
                                                  bClipLeftMark,
                                                  bClipRightMark,
                                                  fLeftMargin,
                                                  fRightMargin,
                                                  fTopMargin,
                                                  fBottomMargin,
                                                  fEngineWidth,
                                                  fEngineHeight,
                                                  fExtentX,
                                                  fExtentY,
                                                  std::move(aContent),
                                                  maSettings.mbAutomaticColors
                                                      ? cellSurface(rPattern, pCondSet)
                                                      : std::optional<Color>() });
    placeEditText(maContent.maEditTexts.back());
}

void CellPrimitiveBuilder::Impl::placeEditText(const CellEditText& rText)
{
    basegfx::B2DRange aAlign;
    basegfx::B2DRange aClipArea;
    placeTextArea(rText.mnColumn, rText.mnRow, rText.mnEndColumn, rText.mnEndRow, rText.maArea,
                  aAlign, aClipArea);
    const double fAlignInnerWidth = aAlign.getWidth() - rText.mfLeftMargin - rText.mfRightMargin;
    const double fAlignInnerHeight = aAlign.getHeight() - rText.mfTopMargin - rText.mfBottomMargin;
    const bool bVertical = rText.meOrient == SvxCellOrientation::TopBottom
                           || rText.meOrient == SvxCellOrientation::BottomUp;

    // The box the text takes in the cell.
    double fBoxLeft = aAlign.getMinX() + rText.mfLeftMargin;
    if (rText.meOrient == SvxCellOrientation::Stacked)
    {
        // Stacked text starts where the window places it.
        fBoxLeft = sc::stackedTextStartX(
            aAlign.getMinX(), aAlign.getWidth(),
            rText.mfExtentX + rText.mfLeftMargin + rText.mfRightMargin, rText.mfLeftMargin,
            rText.mfRightMargin, rText.meBoxHorJust, false, maSettings.mfPixelSize);
    }
    else if (!rText.mbBreak || bVertical || rText.mbAsianVertical)
    {
        if (rText.meBoxHorJust == SvxCellHorJustify::Right)
            fBoxLeft = aAlign.getMaxX() - rText.mfRightMargin - rText.mfExtentX;
        else if (rText.meBoxHorJust == SvxCellHorJustify::Center)
            fBoxLeft = aAlign.getMinX() + rText.mfLeftMargin
                       + (fAlignInnerWidth - rText.mfExtentX) / 2;
    }
    double fBoxTop = aAlign.getMinY() + rText.mfTopMargin;
    if (rText.meVerJust == SvxCellVerJustify::Bottom
        || rText.meVerJust == SvxCellVerJustify::Standard)
        fBoxTop += fAlignInnerHeight - rText.mfExtentY;
    else if (rText.meVerJust == SvxCellVerJustify::Center)
        fBoxTop += (fAlignInnerHeight - rText.mfExtentY) / 2;
    if (rText.mbStartAtTop)
        fBoxTop = aAlign.getMinY() + rText.mfTopMargin;

    // The transformation scales the engine page to twips and turns it.
    basegfx::B2DHomMatrix aTransform
        = basegfx::utils::createScaleB2DHomMatrix(constTwipsPerMm100, constTwipsPerMm100);
    if (rText.meOrient == SvxCellOrientation::BottomUp)
    {
        aTransform *= basegfx::utils::createRotateB2DHomMatrix(-M_PI / 2);
        aTransform
            *= basegfx::utils::createTranslateB2DHomMatrix(fBoxLeft, fBoxTop + rText.mfExtentY);
    }
    else if (rText.meOrient == SvxCellOrientation::TopBottom)
    {
        aTransform *= basegfx::utils::createRotateB2DHomMatrix(M_PI / 2);
        aTransform
            *= basegfx::utils::createTranslateB2DHomMatrix(fBoxLeft + rText.mfExtentX, fBoxTop);
    }
    else if (rText.mbAsianVertical)
    {
        // A vertical engine lays out from the top-right corner of its text, and the columns grow to
        // the left. The engine aligns the text vertically within its page, which starts at the top
        // of the cell.
        aTransform *= basegfx::utils::createTranslateB2DHomMatrix(
            fBoxLeft + rText.mfExtentX, aAlign.getMinY() + rText.mfTopMargin);
    }
    else if (rText.mnRotate != 0_deg100)
    {
        // The text turns around its start, which takes the alignment of the cell and the lean of
        // the rotate mode as in the window.
        const double fAngle = toRadians(rText.mnRotate);
        const double fSin = std::sin(fAngle);
        const double fCos = std::cos(fAngle);
        const auto [fExtentWidth, fExtentHeight] = sc::rotatedTextExtent(
            rText.mfEngineWidth, rText.mfEngineHeight, fSin, fCos, rText.meRotateMode);
        double fStartX = aAlign.getMinX() + rText.mfLeftMargin;
        if (!rText.mbBreak)
            fStartX += sc::rotatedTextAlignX(rText.meBoxHorJust, fAlignInnerWidth, fExtentWidth);
        const double fStartY
            = aAlign.getMinY() + rText.mfTopMargin
              + sc::rotatedTextAlignY(rText.meVerJust, fAlignInnerHeight, fExtentHeight);
        const auto [fAddX, fAddY] = sc::rotatedTextOffset(
            rText.mfEngineWidth, rText.mfEngineHeight, fSin, fCos, rText.meRotateMode,
            rText.meVerJust, fAlignInnerHeight, fExtentHeight, aAlign.getHeight());
        aTransform *= basegfx::utils::createRotateB2DHomMatrix(-fAngle);
        aTransform
            *= basegfx::utils::createTranslateB2DHomMatrix(fStartX + fAddX, fStartY + fAddY);
    }
    else
        aTransform *= basegfx::utils::createTranslateB2DHomMatrix(fBoxLeft, fBoxTop);

    primitive2d::Primitive2DContainer aText{ new primitive2d::TransformPrimitive2D(
        aTransform, primitive2d::Primitive2DContainer(rText.maContent)) };

    const bool bVerticalClip = rText.mbClipVertically;
    const bool bHorizontalClip = rText.mbClipHorizontally;
    const bool bRotatedOut = rText.mnRotate != 0_deg100;
    const double fHuge = 1e9;
    // Rotated text may reach out of its cell to the sides and down, but not above the top of its
    // cell, as in ScOutputData::DrawRotated.
    const bool bClip = bRotatedOut || bHorizontalClip || bVerticalClip;
    const basegfx::B2DRange aClip
        = bRotatedOut ? basegfx::B2DRange(-fHuge, aAlign.getMinY() + rText.mfTopMargin, fHuge,
                                          fHuge)
                      : basegfx::B2DRange(bHorizontalClip ? aClipArea.getMinX() : -fHuge,
                                          bVerticalClip ? aClipArea.getMinY() : -fHuge,
                                          bHorizontalClip ? aClipArea.getMaxX() : fHuge,
                                          bVerticalClip ? aClipArea.getMaxY() : fHuge);

    rowLayers(rText.mnRow)
        .maText.push_back(new CellTextPrimitive2D(rText.mnColumn, rText.mnRow, aAlign, aClip,
                                                  bClip, rText.meHorJust, rText.meVerJust,
                                                  rText.meFlags, std::move(aText),
                                                  basegfx::B2DRange(), rText.moSurface));
    addOverflowCover(rText.mnColumn, rText.mnEndColumn, rText.mnRow, rText.maArea.mnLeftColumn,
                     rText.maArea.mnRightColumn);
    addClipMarks(rText.mnRow, rText.mnEndRow, rText.maArea.mnLeftColumn,
                 rText.maArea.mnRightColumn, rText.mbLeftClipMark, rText.mbRightClipMark);
}

void CellPrimitiveBuilder::Impl::collectHiddenFirstCells(const ScTableInfo& rInfo)
{
    maHiddenFirstCells.clear();

    // The info has no hidden rows, so the first cells in them are looked up directly. The rows
    // that show their area can all be below the range.
    for (SCROW nRow = mnStartRow; nRow <= mnEndRow;)
    {
        SCROW nLastRow = nRow;
        const bool bHidden = mrDocument.RowHidden(nRow, mnTab, nullptr, &nLastRow);
        nLastRow = std::min(nLastRow, mnEndRow);
        if (bHidden
            && mrDocument.HasAttrib(mnStartColumn, nRow, mnTab, mnEndColumn, nLastRow, mnTab,
                                    HasAttrFlags::Merged))
        {
            for (SCROW nHiddenRow = nRow; nHiddenRow <= nLastRow; ++nHiddenRow)
            {
                if (isContentRow(nHiddenRow))
                    collectHiddenRowFirstCells(nHiddenRow);
            }
        }
        nRow = nLastRow + 1;
    }

    // The columns that show the area of a first cell in a hidden column can all be right of the
    // range.
    if (std::find(maHiddenColumns.begin(), maHiddenColumns.end(), true) == maHiddenColumns.end())
        return;
    const RowInfo* pRowInfo = rInfo.mpRowInfo.get();
    for (SCSIZE nArrY = 1; nArrY + 1 < rInfo.mnArrCount; ++nArrY)
    {
        const SCROW nRow = pRowInfo[nArrY].nRowNo;
        if (!isContentRow(nRow))
            continue;
        for (SCCOL nColumn = mnStartColumn; nColumn <= mnEndColumn; ++nColumn)
        {
            if (isColumnHidden(nColumn) && isShownHiddenColumnFirstCell(nColumn, nRow))
                maHiddenFirstCells.emplace(nColumn, nRow);
        }
    }
}

void CellPrimitiveBuilder::Impl::collectHiddenRowFirstCells(SCROW nRow)
{
    for (SCCOL nColumn = mnStartColumn; nColumn <= mnEndColumn; ++nColumn)
    {
        const ScMergeAttr& rMerge = mrDocument.GetAttr(nColumn, nRow, mnTab, ATTR_MERGE);
        if (rMerge.GetRowMerge() < 2)
            continue;
        // An area that is hidden in every row or every column shows nothing.
        const SCCOL nEndColumn = nColumn + std::max<SCCOL>(1, rMerge.GetColMerge()) - 1;
        SCCOL nLastHiddenColumn = nColumn;
        if (mrDocument.ColHidden(nColumn, mnTab, nullptr, &nLastHiddenColumn)
            && nLastHiddenColumn >= nEndColumn)
            continue;
        if (mrDocument.CountVisibleRows(nRow + 1, nRow + rMerge.GetRowMerge() - 1, mnTab) > 0)
            maHiddenFirstCells.emplace(nColumn, nRow);
    }
}

bool CellPrimitiveBuilder::Impl::isShownHiddenColumnFirstCell(SCCOL nColumn, SCROW nRow) const
{
    const ScMergeAttr& rMerge = mrDocument.GetAttr(nColumn, nRow, mnTab, ATTR_MERGE);
    if (rMerge.GetColMerge() < 2)
        return false;
    SCCOL nLastHiddenColumn = nColumn;
    mrDocument.ColHidden(nColumn, mnTab, nullptr, &nLastHiddenColumn);
    return nLastHiddenColumn < nColumn + rMerge.GetColMerge() - 1;
}

CellMergedArea CellPrimitiveBuilder::Impl::mergedArea(SCCOL nColumn, SCROW nRow) const
{
    const ScMergeAttr& rMerge = mrDocument.GetAttr(nColumn, nRow, mnTab, ATTR_MERGE);
    return { nColumn, nRow, SCCOL(nColumn + std::max<SCCOL>(1, rMerge.GetColMerge()) - 1),
             SCROW(nRow + std::max<SCROW>(1, rMerge.GetRowMerge()) - 1) };
}

void CellPrimitiveBuilder::Impl::buildText(const ScTableInfo& rInfo)
{
    const RowInfo* pRowInfo = rInfo.mpRowInfo.get();
    std::set<std::pair<SCCOL, SCROW>> aOrigins = maHiddenFirstCells;

    SCCOL nLastContentColumn = mrDocument.MaxCol();
    if (maSettings.mbTextFromOutside)
    {
        SCROW nLastContentRow;
        mrDocument.GetCellArea(mnTab, nLastContentColumn, nLastContentRow);
    }

    for (SCSIZE nArrY = 1; nArrY + 1 < rInfo.mnArrCount; ++nArrY)
    {
        const RowInfo& rRow = pRowInfo[nArrY];
        const SCROW nRow = rRow.nRowNo;
        if (!isContentRow(nRow))
            continue;

        for (SCCOL nColumn = mnStartColumn; nColumn <= mnEndColumn; ++nColumn)
        {
            const ScCellInfo& rCell = rRow.cellInfo(nColumn);
            if (rCell.bHOverlapped || rCell.bVOverlapped)
            {
                // A merged area shows the text of its first cell, as in ScOutputData. The text
                // goes to the row of that cell, which may not be built.
                if (maSettings.mbTextFromOutside)
                {
                    SCCOL nOriginColumn = nColumn;
                    SCROW nOriginRow = nRow;
                    mrDocument.ExtendOverlapped(nOriginColumn, nOriginRow, nColumn, nRow, mnTab);
                    if (nOriginColumn < mnStartColumn || nOriginRow < mnStartRow)
                        aOrigins.emplace(nOriginColumn, nOriginRow);
                }
                continue;
            }
            if (isColumnHidden(nColumn))
                continue;
            if (rRow.basicCellInfo(nColumn).bEmptyCellText)
                continue;
            addCellText(nColumn, nRow, &rCell);
        }

        if (!maSettings.mbTextFromOutside)
            continue;

        // Text from outside can overflow into the range through empty edge cells, so the walk goes
        // outward from the edge to the first cell that is not empty.
        SCCOL nLeft = mnStartColumn;
        while (nLeft > 0 && isAvailable(nLeft, nRow))
            --nLeft;
        if (nLeft < mnStartColumn && !isAvailable(nLeft, nRow)
            && !mrDocument.HasAttrib(nLeft, nRow, mnTab, mnStartColumn, nRow, mnTab,
                                     HasAttrFlags::Merged | HasAttrFlags::Overlapped))
            addCellText(nLeft, nRow, nullptr);

        SCCOL nRight = mnEndColumn;
        while (nRight < nLastContentColumn && isAvailable(nRight, nRow))
            ++nRight;
        if (nRight > mnEndColumn && !isAvailable(nRight, nRow)
            && !mrDocument.HasAttrib(mnEndColumn, nRow, mnTab, nRight, nRow, mnTab,
                                     HasAttrFlags::Merged | HasAttrFlags::Overlapped))
            addCellText(nRight, nRow, nullptr);
    }

    for (const auto& [nColumn, nRow] : aOrigins)
        addCellText(nColumn, nRow, nullptr);
}

void CellPrimitiveBuilder::Impl::collectSparklines(const ScTableInfo& rInfo)
{
    // ScOutputData draws the sparkline of a hidden first cell over the visible part of its area.
    for (const auto& [nColumn, nRow] : maHiddenFirstCells)
    {
        if (std::shared_ptr<sc::Sparkline> pSparkline
            = mrDocument.GetSparkline(ScAddress(nColumn, nRow, mnTab)))
        {
            const CellMergedArea aArea = mergedArea(nColumn, nRow);
            maContent.maSparklines.push_back(CellSparkline{
                nColumn, nRow, aArea.mnEndColumn, aArea.mnEndRow, std::move(pSparkline) });
        }
    }

    // The sparklines of a column are kept in blocks, so a column without any in the rows of the
    // range costs one look-up, and only the other columns are asked cell by cell.
    SCROW nFirstRow = mnStartRow;
    while (nFirstRow <= mnEndRow && !isContentRow(nFirstRow))
        ++nFirstRow;
    SCROW nLastRow = mnEndRow;
    while (nLastRow >= nFirstRow && !isContentRow(nLastRow))
        --nLastRow;
    if (nFirstRow > nLastRow)
        return;
    std::vector<SCCOL> aColumns;
    for (SCCOL nColumn = mnStartColumn; nColumn <= mnEndColumn; ++nColumn)
    {
        if (!isColumnHidden(nColumn)
            && mrDocument.HasSparklines(nColumn, nFirstRow, nLastRow, mnTab))
            aColumns.push_back(nColumn);
    }
    if (aColumns.empty())
        return;

    const RowInfo* pRowInfo = rInfo.mpRowInfo.get();
    for (SCSIZE nArrY = 1; nArrY + 1 < rInfo.mnArrCount; ++nArrY)
    {
        const RowInfo& rRow = pRowInfo[nArrY];
        const SCROW nRow = rRow.nRowNo;
        if (!isContentRow(nRow))
            continue;
        for (const SCCOL nColumn : aColumns)
        {
            const ScCellInfo& rCell = rRow.cellInfo(nColumn);
            if (rCell.bHOverlapped || rCell.bVOverlapped)
                continue;

            std::shared_ptr<sc::Sparkline> pSparkline
                = mrDocument.GetSparkline(ScAddress(nColumn, nRow, mnTab));
            if (!pSparkline)
                continue;

            SCCOL nEndColumn = nColumn;
            SCROW nEndRow = nRow;
            if (rCell.bMerged)
            {
                const ScMergeAttr& rMerge = mrDocument.GetAttr(nColumn, nRow, mnTab, ATTR_MERGE);
                nEndColumn += std::max<SCCOL>(1, rMerge.GetColMerge()) - 1;
                nEndRow += std::max<SCROW>(1, rMerge.GetRowMerge()) - 1;
            }
            maContent.maSparklines.push_back(
                CellSparkline{ nColumn, nRow, nEndColumn, nEndRow, std::move(pSparkline) });
        }
    }
}

void CellPrimitiveBuilder::Impl::placeSparklines()
{
    if (maContent.maSparklines.empty())
        return;

    SparklineRenderer aRenderer(mrDocument);
    const double fSparklineScale = constPixelTwips / maSettings.mfPixelSize;
    for (const CellSparkline& rSparkline : maContent.maSparklines)
    {
        const basegfx::B2DRange aRange = mrGeometry.getRange(
            rSparkline.mnColumn, rSparkline.mnRow, rSparkline.mnEndColumn, rSparkline.mnEndRow);

        // A line weight in points is as many pixels at 100% zoom, so lines and markers grow with
        // the zoom like in the window. The free border keeps its size in pixels.
        primitive2d::Primitive2DContainer aContent = aRenderer.createPrimitives(
            rSparkline.mpSparkline, aRange, maSettings.mfPixelSize, maSettings.mfPixelSize,
            fSparklineScale, fSparklineScale);
        if (aContent.empty())
            continue;

        OString aGroupId;
        if (auto pGroup = rSparkline.mpSparkline->getSparklineGroup())
            aGroupId = pGroup->getID().getString();
        rowLayers(rSparkline.mnRow)
            .maExtras.push_back(new SparklinePrimitive2D(rSparkline.mnColumn, rSparkline.mnRow,
                                                         aRange, std::move(aGroupId),
                                                         std::move(aContent)));
    }
}

void CellPrimitiveBuilder::Impl::collectMarks(const ScTableInfo& rInfo)
{
    if (!maSettings.mbFormulaMarks && !maSettings.mbFormulaErrorMarks && !maSettings.mbButtons)
        return;

    const RowInfo* pRowInfo = rInfo.mpRowInfo.get();
    for (SCSIZE nArrY = 1; nArrY + 1 < rInfo.mnArrCount; ++nArrY)
    {
        const RowInfo& rRow = pRowInfo[nArrY];
        const SCROW nRow = rRow.nRowNo;
        if (!isContentRow(nRow))
            continue;
        for (SCCOL nColumn = mnStartColumn; nColumn <= mnEndColumn; ++nColumn)
        {
            if (isColumnHidden(nColumn))
                continue;
            const ScCellInfo& rCell = rRow.cellInfo(nColumn);
            if (rCell.bHOverlapped)
                continue;
            // As in ScGridWindow::DrawButtons, a cell that a merged area covers from above can have
            // an autofilter button, when the header row of the filter is not the first row of the
            // area. It shows no other mark.
            if (rCell.bVOverlapped && !(maSettings.mbButtons && rCell.bAutoFilter))
                continue;

            // Most cells show no mark, so that is found out before anything else is looked up.
            const bool bFormula = !rCell.bVOverlapped && rCell.maCell.getType() == CELLTYPE_FORMULA;
            const bool bFormulaMark = bFormula && maSettings.mbFormulaMarks;
            const bool bErrorMark = bFormula && maSettings.mbFormulaErrorMarks
                                    && rCell.maCell.getFormula()->GetRawError()
                                           != FormulaError::NONE;
            std::optional<CellMarkKind> oButton;
            if (maSettings.mbButtons)
            {
                if (rCell.bAutoFilter)
                    oButton = CellMarkKind::AutoFilter;
                else if (rCell.bPivotButton || rCell.bPivotPopupButton
                         || rCell.bPivotPopupButtonMulti)
                    oButton = CellMarkKind::PivotButton;
            }
            if (!bFormulaMark && !bErrorMark && !oButton)
                continue;

            SCCOL nEndColumn = nColumn;
            SCROW nEndRow = nRow;
            if (rCell.bMerged || rCell.bVOverlapped)
            {
                SCCOL nFirstColumn = nColumn;
                SCROW nFirstRow = nRow;
                if (rCell.bVOverlapped)
                    mrDocument.ExtendOverlapped(nFirstColumn, nFirstRow, nColumn, nRow, mnTab);
                const CellMergedArea aArea = mergedArea(nFirstColumn, nFirstRow);
                nEndColumn = aArea.mnEndColumn;
                nEndRow = aArea.mnEndRow;
            }
            if (bFormulaMark)
                maContent.maMarks.push_back(CellMark{ nColumn, nRow, nEndColumn, nEndRow,
                                                      CellMarkKind::Formula, false });
            if (bErrorMark)
                maContent.maMarks.push_back(CellMark{ nColumn, nRow, nEndColumn, nEndRow,
                                                      CellMarkKind::FormulaError, false });
            // An autofilter button is as wide as the merged area but only as high as its own row,
            // where ScGridWindow draws it and where a click opens the menu.
            if (oButton == CellMarkKind::AutoFilter)
                nEndRow = nRow;
            if (oButton)
                maContent.maMarks.push_back(CellMark{ nColumn, nRow, nEndColumn, nEndRow,
                                                      *oButton, rCell.bFilterActive });
        }
    }
}

void CellPrimitiveBuilder::Impl::placeMarks()
{
    for (const CellMark& rMark : maContent.maMarks)
    {
        const basegfx::B2DRange aRange
            = mrGeometry.getRange(rMark.mnColumn, rMark.mnRow, rMark.mnEndColumn, rMark.mnEndRow);
        Color aColor = COL_LIGHTBLUE;
        if (rMark.meKind == CellMarkKind::Formula)
            aColor = constFormulaMarkColor;
        else if (rMark.meKind == CellMarkKind::FormulaError)
            aColor = constFormulaErrorMarkColor;
        rowLayers(rMark.mnRow)
            .maMarks.push_back(new CellMarkPrimitive2D(rMark.meKind, rMark.mnColumn, rMark.mnRow,
                                                       aRange, aColor, maSettings.mfPixelSize,
                                                       rMark.mbFilterActive));
    }
}

void CellPrimitiveBuilder::Impl::collectMergedAreas(const ScTableInfo& rInfo)
{
    // Merged areas whose first cell is in the range hide the grid lines inside them. The info has
    // no merged first cell in a hidden column or row.
    for (const auto& [nColumn, nRow] : maHiddenFirstCells)
        maContent.maMergedAreas.push_back(mergedArea(nColumn, nRow));

    const RowInfo* pRowInfo = rInfo.mpRowInfo.get();
    for (SCSIZE nArrY = 1; nArrY + 1 < rInfo.mnArrCount; ++nArrY)
    {
        const RowInfo& rRow = pRowInfo[nArrY];
        const SCROW nRow = rRow.nRowNo;
        if (!isContentRow(nRow))
            continue;
        for (SCCOL nColumn = mnStartColumn; nColumn <= mnEndColumn; ++nColumn)
        {
            const ScCellInfo& rCell = rRow.cellInfo(nColumn);
            if (!rCell.bMerged)
                continue;
            const CellMergedArea aArea = mergedArea(nColumn, nRow);
            if (aArea.mnEndColumn == nColumn && aArea.mnEndRow == nRow)
                continue;
            maContent.maMergedAreas.push_back(aArea);
        }
    }
}

void CellPrimitiveBuilder::Impl::placeGridCover()
{
    for (const CellMergedArea& rArea : maContent.maMergedAreas)
        maCoverAreas[rArea.mnRow].push_back(
            { rArea.mnColumn, rArea.mnRow, rArea.mnEndColumn, rArea.mnEndRow,
              mrGeometry.getRange(rArea.mnColumn, rArea.mnRow, rArea.mnEndColumn,
                                  rArea.mnEndRow) });
}

CellPrimitiveBuilder::CellPrimitiveBuilder(ScDocument& rDocument, SCTAB nTab,
                                           const CellGeometry& rGeometry,
                                           CellPrimitiveSettings aSettings)
    : mpImpl(std::make_unique<Impl>(rDocument, nTab, rGeometry, std::move(aSettings)))
{
}

CellPrimitiveBuilder::~CellPrimitiveBuilder() = default;

CellPrimitiveLayers CellPrimitiveBuilder::build(SCCOL nStartColumn, SCROW nStartRow,
                                                SCCOL nEndColumn, SCROW nEndRow)
{
    return mpImpl->build(nStartColumn, nStartRow, nEndColumn, nEndRow, nullptr);
}

CellPrimitiveLayers CellPrimitiveBuilder::build(SCCOL nStartColumn, SCROW nStartRow,
                                                SCCOL nEndColumn, SCROW nEndRow, ScTableInfo& rInfo)
{
    return mpImpl->build(nStartColumn, nStartRow, nEndColumn, nEndRow, &rInfo);
}

CellPrimitiveRows CellPrimitiveBuilder::buildRows(SCCOL nStartColumn, SCROW nStartRow,
                                                  SCCOL nEndColumn, SCROW nEndRow,
                                                  std::vector<bool> aContentRows)
{
    return mpImpl->buildRows(nStartColumn, nStartRow, nEndColumn, nEndRow,
                             std::move(aContentRows));
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
