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

#include <b2dpolypolygongraph.hxx>

#include <basegfx/curve/b2dcubicbezier.hxx>
#include <basegfx/polygon/b2dpolygon.hxx>
#include <basegfx/range/b2drange.hxx>
#include <basegfx/vector/b2dvector.hxx>
#include <o3tl/safeint.hxx>
#include <sal/log.hxx>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

// we find all crossings of the edges first and build a planar graph of the pieces between them,
// then every face of the graph gets its winding, and the borders between filled and not filled
// faces are the result
//
// - the points go onto a grid of 2^20 cells over the extent, a cell is a pixel. Every input point
//   and every crossing makes its pixel hot, and all points in one pixel are one point there
// - a box tree holds parts of the edges. A part of a curve turns by less than 90 degrees, so the
//   self-crossings of a curve are crossings of its parts. Lines cross lines exact, curves cross
//   lines at the roots of their distance, curves cross curves by subdividing and Newton
// - every edge runs through all hot pixels it touches, the pieces between two pixels are the
//   edges of the graph; at a pixel we sort them by their tangents
// - one ray per connected part of the graph gives the winding of one face, from there we walk
//   across the pieces to all other faces
// - the output joins the pieces along one input edge again and cuts that part out of the input
//   curve, so curves stay curves and the pixels on the way leave no point
// - lines to clip are no part of the graph: they are cut where they cross an area edge, and the
//   winding changes there by the direction of the crossing

namespace basegfx
{
namespace
{
constexpr int nGridBits = 20;

// a piece of a curve this close to its chord (in cells) counts as flat
constexpr double fFlat = 0.02;

// a cut of a line this close beyond the end of an edge (in its parameter) is at the end
constexpr double fNearEnd = 1e-9;

// more crossings than this take too long to solve
constexpr size_t nDefaultCrossingLimit = size_t(1) << 20;

struct Vector
{
    double mfX = 0;
    double mfY = 0;
};

Vector operator+(const Vector& rA, const Vector& rB)
{
    return { rA.mfX + rB.mfX, rA.mfY + rB.mfY };
}
Vector operator-(const Vector& rA, const Vector& rB)
{
    return { rA.mfX - rB.mfX, rA.mfY - rB.mfY };
}
Vector operator*(const Vector& rA, double fFactor)
{
    return { rA.mfX * fFactor, rA.mfY * fFactor };
}
// may be fused into a multiply-add, then cross(v, v) is not exactly 0 and swapping rA and rB
// does not exactly flip the sign; crossSign gives an exact sign
double cross(const Vector& rA, const Vector& rB) { return rA.mfX * rB.mfY - rA.mfY * rB.mfX; }
// the sign of cross(rA, rB) from comparing the two products: a comparison is never fused into a
// multiply-add, so each product is rounded on its own, the sign is 0 for equal vectors and flips
// when they swap places
int crossSign(const Vector& rA, const Vector& rB)
{
    const double fP(rA.mfX * rB.mfY), fQ(rA.mfY * rB.mfX);
    return fP > fQ ? 1 : (fP < fQ ? -1 : 0);
}
double dot(const Vector& rA, const Vector& rB) { return rA.mfX * rB.mfX + rA.mfY * rB.mfY; }
double getLength(const Vector& rA) { return std::hypot(rA.mfX, rA.mfY); }
Vector toVector(const B2DPoint& rPoint) { return { rPoint.getX(), rPoint.getY() }; }
bool operator==(const Vector& rA, const Vector& rB) { return rA.mfX == rB.mfX && rA.mfY == rB.mfY; }

// directions closer than this (as the sine of their angle) are one at a pixel: tangents and pixel
// steps are not better
constexpr double fSameAngle = 1e-4;

bool isNearDirection(const Vector& rA, const Vector& rB)
{
    return dot(rA, rB) > 0 && std::abs(cross(rA, rB)) <= fSameAngle * getLength(rA) * getLength(rB);
}
Vector interpolate(const Vector& rA, const Vector& rB, double fT) { return rA + (rB - rA) * fT; }

// the sine of the angle between rA and rB, given by their cross product fCross, is so small
// that the rounding of the grid makes it
bool isParallel(const Vector& rA, const Vector& rB, double fCross)
{
    return std::abs(fCross) <= 1e-12 * getLength(rA) * getLength(rB);
}

struct Box
{
    double mfMinX;
    double mfMinY;
    double mfMaxX;
    double mfMaxY;

    bool overlaps(const Box& rOther) const
    {
        return mfMinX <= rOther.mfMaxX && rOther.mfMinX <= mfMaxX && mfMinY <= rOther.mfMaxY
               && rOther.mfMinY <= mfMaxY;
    }
};

Box unite(const Box& rA, const Box& rB)
{
    return { std::min(rA.mfMinX, rB.mfMinX), std::min(rA.mfMinY, rB.mfMinY),
             std::max(rA.mfMaxX, rB.mfMaxX), std::max(rA.mfMaxY, rB.mfMaxY) };
}

// a static tree of boxes, packed by sorting in tiles: the boxes go into slices by x and in a
// slice by y, every node holds nFanout boxes or nodes of the level below
class BoxTree
{
    static constexpr int nFanout = 16;
    struct Node
    {
        Box maBox;
        int mnFirst; // the first child, a node of the level below or on the lowest level an item
        int mnCount;
    };
    std::vector<Box> maItemBoxes;
    std::vector<int> maItems; // the items in the order of the lowest level
    std::vector<std::vector<Node>> maLevels; // the lowest level first

    template <class GetBox> static std::vector<int> pack(int nCount, const GetBox& rGetBox)
    {
        std::vector<int> aOrder(nCount);
        for (int a = 0; a < nCount; a++)
            aOrder[a] = a;
        const int nGroups((nCount + nFanout - 1) / nFanout);
        const int nSlices(std::max(1, int(std::ceil(std::sqrt(double(nGroups))))));
        const int nSliceSize(nSlices * nFanout);
        std::sort(aOrder.begin(), aOrder.end(),
                  [&](int nA, int nB)
                  {
                      const Box &rA(rGetBox(nA)), &rB(rGetBox(nB));
                      return rA.mfMinX + rA.mfMaxX < rB.mfMinX + rB.mfMaxX;
                  });
        for (int a = 0; a < nCount; a += nSliceSize)
            std::sort(aOrder.begin() + a, aOrder.begin() + std::min(nCount, a + nSliceSize),
                      [&](int nA, int nB)
                      {
                          const Box &rA(rGetBox(nA)), &rB(rGetBox(nB));
                          return rA.mfMinY + rA.mfMaxY < rB.mfMinY + rB.mfMaxY;
                      });
        return aOrder;
    }

    template <class Visit>
    void queryNode(int nLevel, int nNode, const Box& rBox, const Visit& rVisit) const
    {
        const Node& rNode(maLevels[nLevel][nNode]);
        if (!rNode.maBox.overlaps(rBox))
            return;
        for (int a = 0; a < rNode.mnCount; a++)
        {
            if (nLevel == 0)
            {
                const int nItem(maItems[rNode.mnFirst + a]);
                if (maItemBoxes[nItem].overlaps(rBox))
                    rVisit(nItem);
            }
            else
                queryNode(nLevel - 1, rNode.mnFirst + a, rBox, rVisit);
        }
    }

public:
    explicit BoxTree(std::vector<Box> aBoxes)
        : maItemBoxes(std::move(aBoxes))
    {
        const int nItems(maItemBoxes.size());
        if (!nItems)
            return;
        maItems = pack(nItems, [&](int nItem) -> const Box& { return maItemBoxes[nItem]; });
        std::vector<Node> aLevel;
        for (int a = 0; a < nItems; a += nFanout)
        {
            Node aNode{ maItemBoxes[maItems[a]], a, std::min(nFanout, nItems - a) };
            for (int b = 1; b < aNode.mnCount; b++)
                aNode.maBox = unite(aNode.maBox, maItemBoxes[maItems[a + b]]);
            aLevel.push_back(aNode);
        }
        maLevels.push_back(std::move(aLevel));
        while (maLevels.back().size() > 1)
        {
            // the level below is sorted again, so every node above holds a range of it
            std::vector<Node>& rBelow(maLevels.back());
            const int nBelow(rBelow.size());
            const std::vector<int> aOrder(
                pack(nBelow, [&](int nNode) -> const Box& { return rBelow[nNode].maBox; }));
            std::vector<Node> aSorted(nBelow);
            for (int a = 0; a < nBelow; a++)
                aSorted[a] = rBelow[aOrder[a]];
            rBelow = std::move(aSorted);
            std::vector<Node> aUpper;
            for (int a = 0; a < nBelow; a += nFanout)
            {
                Node aNode{ rBelow[a].maBox, a, std::min(nFanout, nBelow - a) };
                for (int b = 1; b < aNode.mnCount; b++)
                    aNode.maBox = unite(aNode.maBox, rBelow[a + b].maBox);
                aUpper.push_back(aNode);
            }
            maLevels.push_back(std::move(aUpper));
        }
    }

    // calls rVisit with every item whose box overlaps rBox
    template <class Visit> void query(const Box& rBox, const Visit& rVisit) const
    {
        if (!maLevels.empty())
            queryNode(maLevels.size() - 1, 0, rBox, rVisit);
    }
};

struct Cubic
{
    std::array<Vector, 4> maPoints;

    Vector getPoint(double fT) const
    {
        const double fS(1 - fT);
        return maPoints[0] * (fS * fS * fS) + maPoints[1] * (3 * fS * fS * fT)
               + maPoints[2] * (3 * fS * fT * fT) + maPoints[3] * (fT * fT * fT);
    }

    Vector getDerivative(double fT) const
    {
        const double fS(1 - fT);
        return (maPoints[1] - maPoints[0]) * (3 * fS * fS)
               + (maPoints[2] - maPoints[1]) * (6 * fS * fT)
               + (maPoints[3] - maPoints[2]) * (3 * fT * fT);
    }

    Vector getSecondDerivative(double fT) const
    {
        return (maPoints[2] - maPoints[1] * 2 + maPoints[0]) * (6 * (1 - fT))
               + (maPoints[3] - maPoints[2] * 2 + maPoints[1]) * (6 * fT);
    }

    void split(double fT, Cubic& rLeft, Cubic& rRight) const
    {
        const Vector aA(interpolate(maPoints[0], maPoints[1], fT));
        const Vector aB(interpolate(maPoints[1], maPoints[2], fT));
        const Vector aC(interpolate(maPoints[2], maPoints[3], fT));
        const Vector aD(interpolate(aA, aB, fT)), aE(interpolate(aB, aC, fT));
        const Vector aMiddle(interpolate(aD, aE, fT));
        rLeft = { { maPoints[0], aA, aD, aMiddle } };
        rRight = { { aMiddle, aE, aC, maPoints[3] } };
    }

    // the part from fStart to fEnd, turned around when fEnd < fStart
    Cubic getPart(double fStart, double fEnd) const
    {
        if (fEnd < fStart)
        {
            const Cubic aPart(getPart(fEnd, fStart));
            return { { aPart.maPoints[3], aPart.maPoints[2], aPart.maPoints[1],
                       aPart.maPoints[0] } };
        }
        if (fEnd <= 0)
            return { { maPoints[0], maPoints[0], maPoints[0], maPoints[0] } };
        Cubic aLeft, aRight;
        split(fEnd, aLeft, aRight);
        aLeft.split(fStart / fEnd, aRight, aLeft);
        return aLeft;
    }

    Box getBox(double fGrow = 0) const
    {
        Box aBox{ maPoints[0].mfX, maPoints[0].mfY, maPoints[0].mfX, maPoints[0].mfY };
        for (int a = 1; a < 4; a++)
        {
            aBox.mfMinX = std::min(aBox.mfMinX, maPoints[a].mfX);
            aBox.mfMinY = std::min(aBox.mfMinY, maPoints[a].mfY);
            aBox.mfMaxX = std::max(aBox.mfMaxX, maPoints[a].mfX);
            aBox.mfMaxY = std::max(aBox.mfMaxY, maPoints[a].mfY);
        }
        return { aBox.mfMinX - fGrow, aBox.mfMinY - fGrow, aBox.mfMaxX + fGrow,
                 aBox.mfMaxY + fGrow };
    }

    // the length of the control polygon
    double getControlLength() const
    {
        return getLength(maPoints[1] - maPoints[0]) + getLength(maPoints[2] - maPoints[1])
               + getLength(maPoints[3] - maPoints[2]);
    }

    // the largest distance of the control points from the chord
    double getFlatness() const
    {
        const Vector aChord(maPoints[3] - maPoints[0]);
        const double fLength(getLength(aChord));
        if (fLength == 0)
            return std::max(getLength(maPoints[1] - maPoints[0]),
                            getLength(maPoints[2] - maPoints[0]));
        return std::max(std::abs(cross(aChord, maPoints[1] - maPoints[0])),
                        std::abs(cross(aChord, maPoints[2] - maPoints[0])))
               / fLength;
    }

    // the legs of the control polygon point into one quarter, so the tangent turns by less than
    // 90 degrees
    bool turnsLittle() const
    {
        const Vector aLegs[3]
            = { maPoints[1] - maPoints[0], maPoints[2] - maPoints[1], maPoints[3] - maPoints[2] };
        for (int a = 0; a < 3; a++)
            for (int b = a + 1; b < 3; b++)
                if (dot(aLegs[a], aLegs[a]) > 0 && dot(aLegs[b], aLegs[b]) > 0
                    && dot(aLegs[a], aLegs[b]) <= 0)
                    return false;
        return true;
    }
};

// all control points of rCubic lie on one line (within the rounding, in cells), rDirection gets
// its unit direction; when all points are the same it is (0, 0)
bool isOnOneLine(const Cubic& rCubic, Vector& rDirection)
{
    int nFar(0);
    double fFar(0);
    for (int a = 1; a < 4; a++)
    {
        const double fDistance(getLength(rCubic.maPoints[a] - rCubic.maPoints[0]));
        if (fDistance > fFar)
        {
            fFar = fDistance;
            nFar = a;
        }
    }
    if (fFar == 0)
    {
        rDirection = Vector();
        return true;
    }
    rDirection = (rCubic.maPoints[nFar] - rCubic.maPoints[0]) * (1 / fFar);
    for (int a = 1; a < 4; a++)
        if (std::abs(cross(rDirection, rCubic.maPoints[a] - rCubic.maPoints[0])) > 1e-9)
            return false;
    return true;
}

// the same curve within half a cell, in the same or the other direction
bool coincide(const Cubic& rA, const Cubic& rB)
{
    auto isClose = [](const Vector& rP, const Vector& rQ)
    { return std::abs(rP.mfX - rQ.mfX) + std::abs(rP.mfY - rQ.mfY) < 0.5; };
    bool bForward(true), bBackward(true);
    for (int a = 0; a < 4; a++)
    {
        bForward = bForward && isClose(rA.maPoints[a], rB.maPoints[a]);
        bBackward = bBackward && isClose(rA.maPoints[a], rB.maPoints[3 - a]);
    }
    return bForward || bBackward;
}

double getBernstein(const std::array<double, 4>& rValues, double fS)
{
    const double fR(1 - fS);
    return rValues[0] * fR * fR * fR + 3 * rValues[1] * fR * fR * fS + 3 * rValues[2] * fR * fS * fS
           + rValues[3] * fS * fS * fS;
}

// the parameters 0 and 1 and the ones between where the cubic with the coefficients rValues in
// Bernstein form turns, sorted; between two neighbours it is monotone
int getMonotoneSplits(const std::array<double, 4>& rValues, std::array<double, 4>& rSplits)
{
    rSplits = { 0, 1, 1, 1 };
    int nCount(1);
    // the derivative divided by 3 is fA s^2 + fB s + fC
    const double f0(rValues[1] - rValues[0]), f1(rValues[2] - rValues[1]),
        f2(rValues[3] - rValues[2]);
    const double fA(f0 - 2 * f1 + f2), fB(2 * (f1 - f0)), fC(f0);
    auto add = [&](double fS)
    {
        if (fS > 0 && fS < 1)
            rSplits[nCount++] = fS;
    };
    if (std::abs(fA) < 1e-12 * (std::abs(fB) + std::abs(fC) + 1e-300))
    {
        if (fB != 0)
            add(-fC / fB);
    }
    else
    {
        const double fDiscriminant(fB * fB - 4 * fA * fC);
        if (fDiscriminant >= 0)
        {
            const double fQ(-0.5 * (fB + std::copysign(std::sqrt(fDiscriminant), fB)));
            if (fQ != 0)
                add(fC / fQ);
            add(fQ / fA);
        }
    }
    std::sort(rSplits.begin() + 1, rSplits.begin() + nCount);
    rSplits[nCount++] = 1;
    return nCount;
}

// the root of the cubic between fStart and fEnd, where it grows (bUp) or falls
double findRoot(const std::array<double, 4>& rValues, double fStart, double fEnd, bool bUp)
{
    for (int a = 0; a < 60; a++)
    {
        const double fMiddle((fStart + fEnd) / 2);
        if ((getBernstein(rValues, fMiddle) < 0) == bUp)
            fStart = fMiddle;
        else
            fEnd = fMiddle;
    }
    return (fStart + fEnd) / 2;
}

// the polygon is filled, so an open one has a straight segment from its last point to its first
B2DCubicBezier getSegment(const B2DPolygon& rPolygon, sal_uInt32 nIndex)
{
    if (!rPolygon.isClosed() && nIndex + 1 == rPolygon.count())
    {
        const B2DPoint aStart(rPolygon.getB2DPoint(nIndex)), aEnd(rPolygon.getB2DPoint(0));
        return B2DCubicBezier(aStart, aStart, aEnd, aEnd);
    }
    B2DCubicBezier aSegment;
    rPolygon.getBezierSegment(nIndex, aSegment);
    return aSegment;
}

bool isFilled(FillRule eRule, int nWinding)
{
    return eRule == FillRule::Nonzero ? nWinding != 0 : (nWinding & 1) != 0;
}

// turns the same way everywhere and once around in total, so every winding is 0 or 1
bool isConvex(const B2DPolygon& rCandidate)
{
    const B2DPolygon aPolygon(rCandidate.areControlPointsUsed()
                                  ? rCandidate.getDefaultAdaptiveSubdivision()
                                  : rCandidate);
    const sal_uInt32 nCount(aPolygon.count());
    if (nCount < 4)
        return true;
    int nSign(0);
    double fTurn(0.0);
    for (sal_uInt32 a(0); a < nCount; a++)
    {
        const B2DPoint aPrevious(aPolygon.getB2DPoint((a + nCount - 1) % nCount));
        const B2DPoint aCurrent(aPolygon.getB2DPoint(a));
        const B2DPoint aNext(aPolygon.getB2DPoint((a + 1) % nCount));
        const B2DVector aIn(aCurrent - aPrevious), aOut(aNext - aCurrent);
        const double fCross(aIn.cross(aOut));
        if (fCross != 0.0)
        {
            const int nThis(fCross > 0.0 ? 1 : -1);
            if (nSign != 0 && nThis != nSign)
                return false;
            nSign = nThis;
        }
        fTurn += std::atan2(fCross, aIn.scalar(aOut));
    }
    return std::abs(std::abs(fTurn) - 2.0 * M_PI) < 0.5;
}

typedef std::array<int, 2> Winding;

Winding add(const Winding& rA, const Winding& rB) { return { rA[0] + rB[0], rA[1] + rB[1] }; }

class Graph
{
    // operand 0 and 1 are areas, 2 are lines to clip
    static constexpr int nLines = 2;

    struct Edge
    {
        Cubic maGrid; // in grid coordinates
        Cubic maReal; // in input coordinates
        bool mbCurve;
        int mnOperand;
        // areas: the numbers of the input points at the start and the end, counted over all
        // polygons of both areas, or -1 for a point that is no input point
        int mnFirstPoint;
        int mnSecondPoint;

        // a line between its ends, so a coordinate both ends share stays exact
        Vector getRealPoint(double fT) const
        {
            return mbCurve ? maReal.getPoint(fT)
                           : interpolate(maReal.maPoints[0], maReal.maPoints[3], fT);
        }
    };

    // a range of the parameter of an edge
    struct Part
    {
        int mnEdge;
        double mfStart;
        double mfEnd;
        Cubic maCubic; // in grid coordinates
    };

    struct Pixel
    {
        int64_t mnX;
        int64_t mnY;
        int mnPoint; // the point in maPoints that stands for the pixel
    };

    // a piece between two pixels, mnFrom < mnTo. mnCount sums per area the input edges from mnFrom
    // to mnTo minus the ones back; mnEdge with mfFrom and mfTo is the first input edge on it
    struct Piece
    {
        int mnFrom;
        int mnTo;
        Winding maCount;
        int mnEdge;
        double mfFrom;
        double mfTo;
        bool mbStraight;
    };

    // pieces between the same pixels are one when they are straight, curved ones only when the
    // pixel of their middle is the same too
    struct PieceKey
    {
        int mnFrom;
        int mnTo;
        int64_t mnX;
        int64_t mnY;
        bool mbStraight;
        bool operator==(const PieceKey& rOther) const
        {
            return mnFrom == rOther.mnFrom && mnTo == rOther.mnTo && mnX == rOther.mnX
                   && mnY == rOther.mnY && mbStraight == rOther.mbStraight;
        }
    };
    struct PieceKeyHash
    {
        size_t operator()(const PieceKey& rKey) const
        {
            uint64_t nHash(uint64_t(uint32_t(rKey.mnFrom)) << 32 | uint32_t(rKey.mnTo));
            nHash ^= (uint64_t(rKey.mnX) * 0x9e3779b97f4a7c15) ^ (uint64_t(rKey.mnY) << 21)
                     ^ uint64_t(rKey.mbStraight);
            return size_t(nHash ^ (nHash >> 29));
        }
    };

    // a cut of a line by an area edge: mnDelta is the change of the winding of the area where
    // the line passes it, 0 when that is not sure (at an end of either edge, or touching)
    struct Cut
    {
        double mfT;
        B2DPoint maPoint;
        int mnAreaEdge; // -1 for the ends of the line edge
        int mnDelta;
    };

    // a polygon of the lines with its edges from mnFirstEdge to before mnEndEdge
    struct Line
    {
        B2DPolygon maPolygon;
        int mnFirstEdge;
        int mnEndEdge;
        bool mbClosed;
    };

    // a row of half-edges in the output along one input edge with no gap in its parameter
    struct Run
    {
        int mnEdge;
        int mnFrom; // the pixel at its start
        double mfStart;
        double mfEnd;
    };

    double mfMinX = 0;
    double mfMinY = 0;
    double mfCell = 1;
    // all coordinates are finite and a cell of the grid is a normal number
    bool mbFitsGrid = true;
    size_t mnCrossingLimit;
    size_t mnCrossings = 0;
    std::vector<B2DPoint> maPoints; // the input points, then the crossings
    std::vector<Edge> maEdges;
    std::vector<Line> maLines;
    std::vector<Part> maParts;
    std::vector<Box> maPartBoxes;
    std::vector<Pixel> maPixels;
    std::unordered_map<uint64_t, int> maPixelOfCell;
    // per pixel the points in it that differ from the point of the pixel
    std::unordered_map<int, std::vector<B2DPoint>> maOtherPoints;
    // per edge the parameter and the pixel where it touches a hot pixel
    std::vector<std::vector<std::pair<double, int>>> maHits;
    // per edge the parameter and the pixel of the input points, crossings and loop middles on it
    std::vector<std::vector<std::pair<double, int>>> maExact;
    std::vector<Piece> maPieces;
    // half-edge h runs along piece h / 2, from mnFrom to mnTo when h is even
    std::vector<int> maNext;
    std::vector<int> maFace;
    std::vector<Winding> maWinding; // per face
    std::vector<std::vector<int>> maOutgoing; // per pixel, sorted counterclockwise
    std::vector<std::vector<Cut>> maCuts; // per line edge

public:
    Graph(const B2DPolyPolygon& rFirst, const B2DPolyPolygon& rSecond, const B2DPolyPolygon& rLines,
          size_t nCrossingLimit)
        : mnCrossingLimit(nCrossingLimit)
    {
        B2DRange aRange(rFirst.getB2DRange());
        aRange.expand(rSecond.getB2DRange());
        aRange.expand(rLines.getB2DRange());
        const double fExtent(std::max(aRange.getWidth(), aRange.getHeight()));
        mfCell = fExtent > 0 ? fExtent / double(int64_t(1) << nGridBits) : 1;
        if (!std::isfinite(fExtent) || !std::isfinite(aRange.getMinX())
            || !std::isfinite(aRange.getMinY()) || !std::isnormal(mfCell))
        {
            mbFitsGrid = false;
            return;
        }
        mfMinX = aRange.getMinX();
        mfMinY = aRange.getMinY();
        std::vector<int> aStartPoint;
        int nInputPoint(0);
        const B2DPolyPolygon* pOperands[3] = { &rFirst, &rSecond, &rLines };
        for (int nOperand = 0; nOperand < 3; nOperand++)
            for (const B2DPolygon& rPolygon : *pOperands[nOperand])
            {
                const sal_uInt32 nCount(rPolygon.count());
                // areas count as closed
                const bool bClosed(nOperand != nLines || rPolygon.isClosed());
                if (nOperand == nLines && nCount)
                    maLines.push_back({ rPolygon, int(maEdges.size()), 0, bClosed });
                // a closed polygon of one point has one segment, a loop when it is curved
                if (nCount)
                    for (sal_uInt32 a = 0; a < (bClosed ? nCount : nCount - 1); a++)
                    {
                        const B2DCubicBezier aSegment(getSegment(rPolygon, a));
                        Edge aEdge;
                        aEdge.mbCurve = aSegment.isBezier();
                        aEdge.mnOperand = nOperand;
                        aEdge.mnFirstPoint = nInputPoint + a;
                        aEdge.mnSecondPoint = nInputPoint + (a + 1) % nCount;
                        const B2DPoint aStart(aSegment.getStartPoint()),
                            aEnd(aSegment.getEndPoint());
                        const B2DPoint aReal[4]
                            = { aStart,
                                aEdge.mbCurve ? aSegment.getControlPointA()
                                              : B2DPoint(interpolate(aStart, aEnd, 1.0 / 3)),
                                aEdge.mbCurve ? aSegment.getControlPointB()
                                              : B2DPoint(interpolate(aStart, aEnd, 2.0 / 3)),
                                aEnd };
                        // the range of the polygons does not see a point that is not a number
                        if (std::any_of(std::begin(aReal), std::end(aReal),
                                        [](const B2DPoint& rPoint)
                                        {
                                            return !std::isfinite(rPoint.getX())
                                                   || !std::isfinite(rPoint.getY());
                                        }))
                        {
                            mbFitsGrid = false;
                            return;
                        }
                        if (!aEdge.mbCurve && aStart == aEnd)
                            continue;
                        for (int b = 0; b < 4; b++)
                        {
                            aEdge.maReal.maPoints[b] = { aReal[b].getX(), aReal[b].getY() };
                            aEdge.maGrid.maPoints[b] = toGrid(aReal[b]);
                        }
                        Vector aDirection;
                        if (aEdge.mbCurve && isOnOneLine(aEdge.maGrid, aDirection))
                        {
                            // a curve on one line is straight, maybe there and back: one
                            // straight edge per piece where it runs one way
                            std::array<double, 4> aAlong, aSplits;
                            for (int b = 0; b < 4; b++)
                                aAlong[b] = dot(aEdge.maGrid.maPoints[b] - aEdge.maGrid.maPoints[0],
                                                aDirection);
                            const int nSplits(getMonotoneSplits(aAlong, aSplits));
                            for (int b = 0; b + 1 < nSplits; b++)
                            {
                                const Vector aFrom(aEdge.maReal.getPoint(aSplits[b]));
                                const Vector aTo(aEdge.maReal.getPoint(aSplits[b + 1]));
                                const B2DPoint aPieceStart(b == 0 ? aStart
                                                                  : B2DPoint(aFrom.mfX, aFrom.mfY));
                                const B2DPoint aPieceEnd(
                                    b + 2 == nSplits ? aEnd : B2DPoint(aTo.mfX, aTo.mfY));
                                if (aPieceStart == aPieceEnd)
                                    continue;
                                Edge aPiece(aEdge);
                                aPiece.mbCurve = false;
                                aPiece.mnFirstPoint = b == 0 ? aEdge.mnFirstPoint : -1;
                                aPiece.mnSecondPoint = b + 2 == nSplits ? aEdge.mnSecondPoint : -1;
                                const B2DPoint aPieceReal[4]
                                    = { aPieceStart,
                                        B2DPoint(interpolate(aPieceStart, aPieceEnd, 1.0 / 3)),
                                        B2DPoint(interpolate(aPieceStart, aPieceEnd, 2.0 / 3)),
                                        aPieceEnd };
                                for (int c = 0; c < 4; c++)
                                {
                                    aPiece.maReal.maPoints[c] = toVector(aPieceReal[c]);
                                    aPiece.maGrid.maPoints[c] = toGrid(aPieceReal[c]);
                                }
                                aStartPoint.push_back(maPoints.size());
                                maPoints.push_back(aPieceStart);
                                maEdges.push_back(aPiece);
                            }
                            continue;
                        }
                        aStartPoint.push_back(maPoints.size());
                        maPoints.push_back(aStart);
                        maEdges.push_back(aEdge);
                    }
                if (nOperand == nLines && nCount)
                    maLines.back().mnEndEdge = maEdges.size();
                nInputPoint += nCount;
            }
        maHits.resize(maEdges.size());
        maExact.resize(maEdges.size());
        maCuts.resize(maEdges.size());
        for (size_t nEdge = 0; nEdge < maEdges.size(); nEdge++)
        {
            if (maEdges[nEdge].mnOperand == nLines)
                continue;
            // the end of an edge is the start of the next one, both are hot
            const Cubic& rGrid(maEdges[nEdge].maGrid);
            maHits[nEdge].emplace_back(0, hotPixel(rGrid.maPoints[0], aStartPoint[nEdge]));
            maExact[nEdge].push_back(maHits[nEdge].back());
            const Vector& rEnd(maEdges[nEdge].maReal.maPoints[3]);
            maPoints.emplace_back(rEnd.mfX, rEnd.mfY);
            maHits[nEdge].emplace_back(1, hotPixel(rGrid.maPoints[3], maPoints.size() - 1));
            maExact[nEdge].push_back(maHits[nEdge].back());
        }
    }

    bool fitsGrid() const { return mbFitsGrid; }

    // the operation on the two areas, each with its own fill rule; nullopt for too many
    // crossings. rUnchanged tells that the first area as it is is the result of Fill
    std::optional<B2DPolyPolygon> solve(utils::PolygonOperation eOperation, FillRule eFirstRule,
                                        FillRule eSecondRule, bool bSinglePolygon, bool& rUnchanged)
    {
        rUnchanged = false;
        const bool bFill(eOperation == utils::PolygonOperation::Fill);
        makeParts();
        const BoxTree aTree(maPartBoxes);
        if (!findCrossings(aTree, false))
            return std::nullopt;
        route(aTree);
        // a single polygon without any cut does not cross itself
        if (bFill && bSinglePolygon && isUncut())
        {
            rUnchanged = true;
            return B2DPolyPolygon();
        }
        traceFaces();
        classify(aTree);
        // for a nonzero fill the input is fine already when no winding is even and not zero
        if (bFill && eFirstRule == FillRule::Nonzero
            && std::none_of(maWinding.begin(), maWinding.end(), [](const Winding& rWinding)
                            { return rWinding[0] != 0 && rWinding[0] % 2 == 0; }))
        {
            rUnchanged = true;
            return B2DPolyPolygon();
        }
        averagePixels();
        return output(
            [&](const Winding& rWinding)
            {
                const bool bFirst(isFilled(eFirstRule, rWinding[0]));
                const bool bSecond(isFilled(eSecondRule, rWinding[1]));
                switch (eOperation)
                {
                    case utils::PolygonOperation::Fill:
                        return bFirst;
                    case utils::PolygonOperation::Or:
                        return bFirst || bSecond;
                    case utils::PolygonOperation::And:
                        return bFirst && bSecond;
                    case utils::PolygonOperation::Xor:
                        return bFirst != bSecond;
                    case utils::PolygonOperation::Diff:
                        return bFirst && !bSecond;
                }
                return false;
            });
    }

    // the lines inside the first area, or outside of it; nullopt for too many crossings
    std::optional<B2DPolyPolygon> clip(FillRule eRule, bool bInside)
    {
        makeParts();
        const BoxTree aTree(maPartBoxes);
        if (!findCrossings(aTree, true))
            return std::nullopt;
        B2DPolyPolygon aResult;
        for (const Line& rLine : maLines)
            clipLine(aTree, rLine, eRule, bInside, aResult);
        return aResult;
    }

private:
    Vector toGrid(const B2DPoint& rPoint) const
    {
        return { (rPoint.getX() - mfMinX) / mfCell, (rPoint.getY() - mfMinY) / mfCell };
    }

    static uint64_t getCellKey(int64_t nX, int64_t nY)
    {
        return (uint64_t(uint32_t(nX)) << 32) | uint32_t(nY);
    }

    int hotPixel(const Vector& rGrid, int nPoint)
    {
        const int64_t nX(std::floor(rGrid.mfX)), nY(std::floor(rGrid.mfY));
        int nPixel(-1);
        const auto it(maPixelOfCell.find(getCellKey(nX, nY)));
        if (it != maPixelOfCell.end())
            nPixel = it->second;
        else
        {
            // a point that the rounding put just over the border of a hot pixel is in it, so
            // a crossing on an input point is there also when it is on the border of two cells
            const double fNear(1e-6);
            for (int nDeltaX = -1; nDeltaX <= 1 && nPixel < 0; nDeltaX++)
                for (int nDeltaY = -1; nDeltaY <= 1 && nPixel < 0; nDeltaY++)
                {
                    if ((nDeltaX < 0 && rGrid.mfX - nX > fNear)
                        || (nDeltaX > 0 && nX + 1 - rGrid.mfX > fNear)
                        || (nDeltaY < 0 && rGrid.mfY - nY > fNear)
                        || (nDeltaY > 0 && nY + 1 - rGrid.mfY > fNear))
                        continue;
                    const auto itNear(maPixelOfCell.find(getCellKey(nX + nDeltaX, nY + nDeltaY)));
                    if (itNear != maPixelOfCell.end())
                        nPixel = itNear->second;
                }
        }
        if (nPixel < 0)
        {
            nPixel = maPixels.size();
            maPixelOfCell.emplace(getCellKey(nX, nY), nPixel);
            maPixels.push_back({ nX, nY, nPoint });
        }
        else if (maPoints[nPoint] != maPoints[maPixels[nPixel].mnPoint])
        {
            // another point in the pixel, each different point counts once
            std::vector<B2DPoint>& rOthers(maOtherPoints[nPixel]);
            if (std::find(rOthers.begin(), rOthers.end(), maPoints[nPoint]) == rOthers.end())
                rOthers.push_back(maPoints[nPoint]);
        }
        return nPixel;
    }

    // a pixel with different points stands for their average, equal points stay as they are
    void averagePixels()
    {
        for (const auto& [nPixel, rOthers] : maOtherPoints)
        {
            B2DPoint aSum(maPoints[maPixels[nPixel].mnPoint]);
            for (const B2DPoint& rOther : rOthers)
                aSum += rOther;
            maPixels[nPixel].mnPoint = maPoints.size();
            maPoints.push_back(aSum / double(rOthers.size() + 1));
        }
    }

    void makeParts()
    {
        // the box of a part is not larger than the whole area spread over the edges, so the box
        // tree finds few pairs
        const double fLargestArea(double(int64_t(1) << nGridBits) * double(int64_t(1) << nGridBits)
                                  / double(std::max<size_t>(maEdges.size(), 1)));
        for (size_t nEdge = 0; nEdge < maEdges.size(); nEdge++)
        {
            const Cubic& rGrid(maEdges[nEdge].maGrid);
            if (maEdges[nEdge].mbCurve)
            {
                splitCurve(nEdge, 0, 1, rGrid, fLargestArea, 0);
                continue;
            }
            const Vector aChord(rGrid.maPoints[3] - rGrid.maPoints[0]);
            const int nParts(std::clamp(
                int(std::ceil(std::sqrt(std::abs(aChord.mfX * aChord.mfY) / fLargestArea))), 1,
                1 << 16));
            for (int a = 0; a < nParts; a++)
            {
                const double fStart(double(a) / nParts), fEnd(double(a + 1) / nParts);
                const Vector aStart(
                    a == 0 ? rGrid.maPoints[0]
                           : interpolate(rGrid.maPoints[0], rGrid.maPoints[3], fStart));
                const Vector aEnd(a + 1 == nParts
                                      ? rGrid.maPoints[3]
                                      : interpolate(rGrid.maPoints[0], rGrid.maPoints[3], fEnd));
                addPart(nEdge, fStart, fEnd,
                        { { aStart, interpolate(aStart, aEnd, 1.0 / 3),
                            interpolate(aStart, aEnd, 2.0 / 3), aEnd } });
            }
        }
    }

    void splitCurve(int nEdge, double fStart, double fEnd, const Cubic& rCubic, double fLargestArea,
                    int nDepth)
    {
        const Box aBox(rCubic.getBox());
        const double fArea((aBox.mfMaxX - aBox.mfMinX) * (aBox.mfMaxY - aBox.mfMinY));
        if (nDepth < 24 && (fArea > fLargestArea || !rCubic.turnsLittle()))
        {
            Cubic aLeft, aRight;
            rCubic.split(0.5, aLeft, aRight);
            const double fMiddle((fStart + fEnd) / 2);
            splitCurve(nEdge, fStart, fMiddle, aLeft, fLargestArea, nDepth + 1);
            splitCurve(nEdge, fMiddle, fEnd, aRight, fLargestArea, nDepth + 1);
            return;
        }
        addPart(nEdge, fStart, fEnd, rCubic);
    }

    void addPart(int nEdge, double fStart, double fEnd, const Cubic& rCubic)
    {
        maParts.push_back({ nEdge, fStart, fEnd, rCubic });
        // a little larger, so a crossing on the border of two parts lies in both boxes
        maPartBoxes.push_back(rCubic.getBox(1e-3));
    }

    // the crossings of all pairs of parts; with bLinesOnly only the ones of a line with an area.
    // False when there are too many
    bool findCrossings(const BoxTree& rTree, bool bLinesOnly)
    {
        for (size_t nA = 0; nA < maParts.size(); nA++)
        {
            rTree.query(maPartBoxes[nA],
                        [&](int nB)
                        {
                            const Part &rA(maParts[nA]), &rB(maParts[nB]);
                            if (rB.mnEdge < rA.mnEdge
                                || (rB.mnEdge == rA.mnEdge && o3tl::make_unsigned(nB) <= nA))
                                return;
                            const int nLineCount(
                                (maEdges[rA.mnEdge].mnOperand == nLines ? 1 : 0)
                                + (maEdges[rB.mnEdge].mnOperand == nLines ? 1 : 0));
                            if (nLineCount == 2 || (bLinesOnly && nLineCount == 0))
                                return;
                            const bool bCurveA(maEdges[rA.mnEdge].mbCurve);
                            const bool bCurveB(maEdges[rB.mnEdge].mbCurve);
                            if (!bCurveA && !bCurveB)
                                crossLines(rA, rB);
                            else if (!bCurveA || !bCurveB)
                                crossLineCurve(bCurveA ? rB : rA, bCurveA ? rA : rB);
                            else
                                crossCurves(rA, rB, rA.maCubic, rA.mfStart, rA.mfEnd, rB.maCubic,
                                            rB.mfStart, rB.mfEnd, 0);
                        });
            if (mnCrossings > mnCrossingLimit)
                return false;
        }
        return true;
    }

    // every coordinate of a crossing comes from the edge that changes less in it there, so a
    // crossing with a horizontal or vertical line is exact in that coordinate
    B2DPoint getCrossingPoint(int nEdgeA, double fT, int nEdgeB, double fU) const
    {
        const Edge &rA(maEdges[nEdgeA]), &rB(maEdges[nEdgeB]);
        // at the end of an edge it is the input point there
        for (const auto& [pEdge, fParameter] : { std::pair(&rA, fT), std::pair(&rB, fU) })
            if (fParameter <= fNearEnd || fParameter >= 1 - fNearEnd)
            {
                const Vector& rEnd(pEdge->maReal.maPoints[fParameter <= fNearEnd ? 0 : 3]);
                return B2DPoint(rEnd.mfX, rEnd.mfY);
            }
        const Vector aA(rA.getRealPoint(fT)), aB(rB.getRealPoint(fU));
        const Vector aSlopeA(rA.maReal.getDerivative(fT)), aSlopeB(rB.maReal.getDerivative(fU));
        return B2DPoint(std::abs(aSlopeA.mfX) <= std::abs(aSlopeB.mfX) ? aA.mfX : aB.mfX,
                        std::abs(aSlopeA.mfY) <= std::abs(aSlopeB.mfY) ? aA.mfY : aB.mfY);
    }

    // a crossing at fT on edge nEdgeA and fU on edge nEdgeB
    void addCrossing(int nEdgeA, double fT, int nEdgeB, double fU)
    {
        mnCrossings++;
        if (maEdges[nEdgeA].mnOperand == nLines || maEdges[nEdgeB].mnOperand == nLines)
        {
            // a line is cut there, and the area edge stays as it is
            if (maEdges[nEdgeA].mnOperand != nLines)
            {
                std::swap(nEdgeA, nEdgeB);
                std::swap(fT, fU);
            }
            const B2DPoint aReal(getCrossingPoint(nEdgeA, fT, nEdgeB, fU));
            // the winding grows by one where the line crosses the area edge from its right side
            // to its left side
            const Vector aLine(maEdges[nEdgeA].maGrid.getDerivative(fT));
            const Vector aArea(maEdges[nEdgeB].maGrid.getDerivative(fU));
            const double fCross(cross(aArea, aLine));
            // at a cusp of either edge the direction is only noise
            const bool bSure(fT > 1e-9 && fT < 1 - 1e-9 && fU > 1e-9 && fU < 1 - 1e-9
                             && getLength(aLine) > 1e-6 * maEdges[nEdgeA].maGrid.getControlLength()
                             && getLength(aArea) > 1e-6 * maEdges[nEdgeB].maGrid.getControlLength()
                             && std::abs(fCross) > 1e-9 * getLength(aArea) * getLength(aLine));
            maCuts[nEdgeA].push_back({ fT, aReal, nEdgeB, bSure ? (fCross > 0 ? 1 : -1) : 0 });
            return;
        }
        const int nPoint(maPoints.size());
        // the pixel comes from the point like the pixel of an input point, so a crossing on an
        // input point is in its pixel
        maPoints.push_back(getCrossingPoint(nEdgeA, fT, nEdgeB, fU));
        const int nBefore(maPixels.size());
        const int nPixel(hotPixel(toGrid(maPoints.back()), nPoint));
        if (nPixel != nBefore)
            maPoints.pop_back();
        maHits[nEdgeA].emplace_back(fT, nPixel);
        maHits[nEdgeB].emplace_back(fU, nPixel);
        maExact[nEdgeA].emplace_back(fT, nPixel);
        maExact[nEdgeB].emplace_back(fU, nPixel);
    }

    void crossLines(const Part& rA, const Part& rB)
    {
        const Cubic &rLineA(maEdges[rA.mnEdge].maGrid), &rLineB(maEdges[rB.mnEdge].maGrid);
        const Vector aA(rLineA.maPoints[3] - rLineA.maPoints[0]);
        const Vector aB(rLineB.maPoints[3] - rLineB.maPoints[0]);
        const double fDenominator(cross(aA, aB));
        // parallel lines touch at input points, which are hot already; lines on top of each
        // other count as parallel also when the rounding leaves a tiny angle
        if (isParallel(aA, aB, fDenominator))
            return;
        const Vector aStarts(rLineB.maPoints[0] - rLineA.maPoints[0]);
        const double fT(cross(aStarts, aB) / fDenominator), fU(cross(aStarts, aA) / fDenominator);
        if (maEdges[rA.mnEdge].mnOperand == nLines || maEdges[rB.mnEdge].mnOperand == nLines)
        {
            // a line is cut also where it runs through the end of an area edge, even when the
            // rounding puts that a little beyond the end; a cut found twice is merged later
            if (fT >= -fNearEnd && fT <= 1 + fNearEnd && fU >= -fNearEnd && fU <= 1 + fNearEnd)
                addCrossing(rA.mnEdge, std::clamp(fT, 0.0, 1.0), rB.mnEdge,
                            std::clamp(fU, 0.0, 1.0));
            return;
        }
        if (fT <= 0 || fT >= 1 || fU <= 0 || fU >= 1)
            return;
        // the crossing belongs to other parts
        if (fT < rA.mfStart || fT >= rA.mfEnd || fU < rB.mfStart || fU >= rB.mfEnd)
            return;
        addCrossing(rA.mnEdge, fT, rB.mnEdge, fU);
    }

    // the distance of the curve part from the line is a cubic in the parameter of the part; it is
    // split where it turns, and each piece that changes its sign has one root
    void crossLineCurve(const Part& rLine, const Part& rCurve)
    {
        const Cubic &rStraight(maEdges[rLine.mnEdge].maGrid), &rCubic(rCurve.maCubic);
        const Vector aStart(rStraight.maPoints[0]);
        const Vector aDirection(rStraight.maPoints[3] - aStart);
        const double fLength(getLength(aDirection));
        if (fLength == 0)
            return;
        std::array<double, 4> aDistances;
        for (int a = 0; a < 4; a++)
            aDistances[a] = cross(aDirection, rCubic.maPoints[a] - aStart) / fLength;
        // the curve runs along the line, the pixels of their ends join them
        if (std::all_of(aDistances.begin(), aDistances.end(),
                        [](double fDistance) { return std::abs(fDistance) < 0.5; }))
            return;
        const bool bLineCut(maEdges[rLine.mnEdge].mnOperand == nLines
                            || maEdges[rCurve.mnEdge].mnOperand == nLines);
        std::array<double, 4> aSplits;
        const int nSplits(getMonotoneSplits(aDistances, aSplits));
        for (int a = 0; a + 1 < nSplits; a++)
        {
            const double fStart(aSplits[a]), fEnd(aSplits[a + 1]);
            const double fAtStart(getBernstein(aDistances, fStart));
            const double fAtEnd(getBernstein(aDistances, fEnd));
            // a root at an end of a piece counts too, from either side and also where the curve
            // only touches the line; at the start of a piece it belongs to the piece before it
            const bool bZeroAtStart(std::abs(fAtStart) < 1e-9), bZeroAtEnd(std::abs(fAtEnd) < 1e-9);
            if (fEnd <= fStart || (a > 0 && bZeroAtStart))
                continue;
            double fS;
            if (bZeroAtStart)
                fS = fStart;
            else if (bZeroAtEnd)
                fS = fEnd;
            else if ((fAtStart > 0) == (fAtEnd > 0))
                continue;
            else
                fS = findRoot(aDistances, fStart, fEnd, fAtEnd > fAtStart);
            const double fU(rCurve.mfStart + fS * (rCurve.mfEnd - rCurve.mfStart));
            const double fT(dot(rCubic.getPoint(fS) - aStart, aDirection) / (fLength * fLength));
            if (fT < (bLineCut ? -fNearEnd : 0) || fT > (bLineCut ? 1 + fNearEnd : 1))
                continue;
            if (!bLineCut)
            {
                // ends of edges are input points, hot already
                if ((fT <= 0 || fT >= 1) && (fU <= 0 || fU >= 1))
                    continue;
                // the crossing belongs to one part of the line
                if (fT < rLine.mfStart || (fT >= rLine.mfEnd && rLine.mfEnd < 1))
                    continue;
            }
            addCrossing(rLine.mnEdge, std::clamp(fT, 0.0, 1.0), rCurve.mnEdge, fU);
        }
    }

    // subdivide both down to flat pieces, cross their chords and polish by Newton on the edges
    void crossCurves(const Part& rPartA, const Part& rPartB, const Cubic& rA, double fStartA,
                     double fEndA, const Cubic& rB, double fStartB, double fEndB, int nDepth)
    {
        if (!rA.getBox(1e-3).overlaps(rB.getBox(1e-3)))
            return;
        // the same piece of curve, the pixels of their ends join them
        if (coincide(rA, rB))
            return;
        const bool bFlatA(rA.getFlatness() <= fFlat), bFlatB(rB.getFlatness() <= fFlat);
        if ((!bFlatA || !bFlatB) && nDepth < 48)
        {
            Cubic aA0, aA1, aB0, aB1;
            const double fMiddleA((fStartA + fEndA) / 2), fMiddleB((fStartB + fEndB) / 2);
            if (!bFlatA && !bFlatB)
            {
                rA.split(0.5, aA0, aA1);
                rB.split(0.5, aB0, aB1);
                crossCurves(rPartA, rPartB, aA0, fStartA, fMiddleA, aB0, fStartB, fMiddleB,
                            nDepth + 1);
                crossCurves(rPartA, rPartB, aA0, fStartA, fMiddleA, aB1, fMiddleB, fEndB,
                            nDepth + 1);
                crossCurves(rPartA, rPartB, aA1, fMiddleA, fEndA, aB0, fStartB, fMiddleB,
                            nDepth + 1);
                crossCurves(rPartA, rPartB, aA1, fMiddleA, fEndA, aB1, fMiddleB, fEndB, nDepth + 1);
            }
            else if (!bFlatA)
            {
                rA.split(0.5, aA0, aA1);
                crossCurves(rPartA, rPartB, aA0, fStartA, fMiddleA, rB, fStartB, fEndB, nDepth + 1);
                crossCurves(rPartA, rPartB, aA1, fMiddleA, fEndA, rB, fStartB, fEndB, nDepth + 1);
            }
            else
            {
                rB.split(0.5, aB0, aB1);
                crossCurves(rPartA, rPartB, rA, fStartA, fEndA, aB0, fStartB, fMiddleB, nDepth + 1);
                crossCurves(rPartA, rPartB, rA, fStartA, fEndA, aB1, fMiddleB, fEndB, nDepth + 1);
            }
            return;
        }
        const Vector aChordA(rA.maPoints[3] - rA.maPoints[0]);
        const Vector aChordB(rB.maPoints[3] - rB.maPoints[0]);
        const double fDenominator(cross(aChordA, aChordB));
        if (isParallel(aChordA, aChordB, fDenominator))
            return;
        const Vector aStarts(rB.maPoints[0] - rA.maPoints[0]);
        const double fS(cross(aStarts, aChordB) / fDenominator);
        const double fV(cross(aStarts, aChordA) / fDenominator);
        const bool bLineCut(maEdges[rPartA.mnEdge].mnOperand == nLines
                            || maEdges[rPartB.mnEdge].mnOperand == nLines);
        const double fNear(bLineCut ? fNearEnd : 0);
        if (fS < -fNear || fS > 1 + fNear || fV < -fNear || fV > 1 + fNear)
            return;
        double fT(fStartA + fS * (fEndA - fStartA)), fU(fStartB + fV * (fEndB - fStartB));
        const bool bSameEdge(rPartA.mnEdge == rPartB.mnEdge);
        // the point where two parts of an edge meet is no crossing
        if (bSameEdge && std::abs(fT - fU) < 1e-9)
            return;
        polish(maEdges[rPartA.mnEdge].maGrid, fT, fEndA - fStartA, maEdges[rPartB.mnEdge].maGrid,
               fU, fEndB - fStartB);
        if (bSameEdge && std::abs(fT - fU) < 1e-9)
            return;
        // ends of edges are input points, hot already; a line is cut there all the same
        if (!bLineCut && (fT <= 0 || fT >= 1) && (fU <= 0 || fU >= 1))
            return;
        addCrossing(rPartA.mnEdge, std::clamp(fT, 0.0, 1.0), rPartB.mnEdge,
                    std::clamp(fU, 0.0, 1.0));
    }

    // Newton on the true curves from the crossing of the chords; the result is taken only when
    // it stays within about the width of the flat pieces (fRangeT, fRangeU). A flat piece can
    // still run at uneven speed, so the place on its chord is not its parameter
    static void polish(const Cubic& rA, double& rT, double fRangeT, const Cubic& rB, double& rU,
                       double fRangeU)
    {
        double fT(rT), fU(rU);
        for (int a = 0; a < 32; a++)
        {
            const Vector aOffset(rA.getPoint(fT) - rB.getPoint(fU));
            if (std::abs(aOffset.mfX) + std::abs(aOffset.mfY) < 1e-9)
            {
                if (fT >= -1e-9 && fT <= 1 + 1e-9 && fU >= -1e-9 && fU <= 1 + 1e-9
                    && std::abs(fT - rT) < std::max(0.05, fRangeT)
                    && std::abs(fU - rU) < std::max(0.05, fRangeU))
                {
                    rT = fT;
                    rU = fU;
                }
                return;
            }
            const Vector aDerivativeA(rA.getDerivative(fT)), aDerivativeB(rB.getDerivative(fU));
            // solve aDerivativeA * dt - aDerivativeB * du = -aOffset
            const double fDeterminant(cross(aDerivativeB, aDerivativeA));
            if (fDeterminant == 0)
                return;
            // a step stays on the edges; where an edge runs slowly a full step can go far
            // beyond its end
            fT = std::clamp(fT
                                + (aOffset.mfX * aDerivativeB.mfY - aDerivativeB.mfX * aOffset.mfY)
                                      / fDeterminant,
                            0.0, 1.0);
            fU = std::clamp(fU
                                + (aOffset.mfX * aDerivativeA.mfY - aDerivativeA.mfX * aOffset.mfY)
                                      / fDeterminant,
                            0.0, 1.0);
        }
    }

    // whether the chord of rCubic touches the cell, and where (as the parameter of the edge)
    static bool chordInCell(const Cubic& rCubic, double fStart, double fEnd, int64_t nX, int64_t nY,
                            double& rT)
    {
        double fFrom(0), fTo(1);
        const Vector aStart(rCubic.maPoints[0]);
        const Vector aChord(rCubic.maPoints[3] - aStart);
        auto clip = [&](double fP, double fQ)
        {
            if (fP == 0)
                return fQ >= 0;
            const double fRatio(fQ / fP);
            if (fP < 0)
                fFrom = std::max(fFrom, fRatio);
            else
                fTo = std::min(fTo, fRatio);
            return fFrom <= fTo;
        };
        // the cell is half-open like the rounding to cells, so a chord that only touches the far
        // border of a cell stays out of it. The near borders are a little wider, so a chord through
        // a corner that belongs to the cell gets into it whatever the rounding
        const double fNear(1e-9), fFar(1 - 1e-9);
        if (!clip(-aChord.mfX, aStart.mfX - (nX - fNear))
            || !clip(aChord.mfX, nX + fFar - aStart.mfX)
            || !clip(-aChord.mfY, aStart.mfY - (nY - fNear))
            || !clip(aChord.mfY, nY + fFar - aStart.mfY))
            return false;
        rT = fStart + (fFrom + fTo) / 2 * (fEnd - fStart);
        return true;
    }

    void curveInCell(int nEdge, const Cubic& rCubic, double fStart, double fEnd,
                     const Pixel& rPixel, int nPixel, int nDepth)
    {
        const Box aCell{ double(rPixel.mnX), double(rPixel.mnY), double(rPixel.mnX + 1),
                         double(rPixel.mnY + 1) };
        if (!rCubic.getBox().overlaps(aCell))
            return;
        if (rCubic.getFlatness() <= fFlat || nDepth > 48)
        {
            double fT;
            if (chordInCell(rCubic, fStart, fEnd, rPixel.mnX, rPixel.mnY, fT))
                maHits[nEdge].emplace_back(fT, nPixel);
            return;
        }
        Cubic aLeft, aRight;
        rCubic.split(0.5, aLeft, aRight);
        const double fMiddle((fStart + fEnd) / 2);
        curveInCell(nEdge, aLeft, fStart, fMiddle, rPixel, nPixel, nDepth + 1);
        curveInCell(nEdge, aRight, fMiddle, fEnd, rPixel, nPixel, nDepth + 1);
    }

    // every area edge runs through every hot pixel it touches; then the pieces between them
    void route(const BoxTree& rTree)
    {
        std::vector<int> aLastPixel(maEdges.size(), -1);
        size_t nFirst(0);
        while (nFirst < maPixels.size())
        {
            const size_t nEnd(maPixels.size());
            for (size_t nPixel = nFirst; nPixel < nEnd; nPixel++)
            {
                const Pixel aPixel(maPixels[nPixel]);
                const Box aCell{ double(aPixel.mnX), double(aPixel.mnY), double(aPixel.mnX + 1),
                                 double(aPixel.mnY + 1) };
                rTree.query(
                    aCell,
                    [&](int nPart)
                    {
                        const Part& rPart(maParts[nPart]);
                        const int nEdge(rPart.mnEdge);
                        if (maEdges[nEdge].mnOperand == nLines)
                            return;
                        if (maEdges[nEdge].mbCurve)
                        {
                            curveInCell(nEdge, rPart.maCubic, rPart.mfStart, rPart.mfEnd, aPixel,
                                        nPixel, 0);
                            return;
                        }
                        if (aLastPixel[nEdge] == int(nPixel))
                            return;
                        aLastPixel[nEdge] = nPixel;
                        double fT;
                        if (chordInCell(maEdges[nEdge].maGrid, 0, 1, aPixel.mnX, aPixel.mnY, fT))
                            maHits[nEdge].emplace_back(fT, nPixel);
                    });
            }
            nFirst = nEnd;
            // a curve that leaves a pixel and comes back to it without another hot pixel on the
            // way makes a loop; the middle of the loop becomes hot, and all edges are routed
            // through the new pixels too
            for (size_t nEdge = 0; nEdge < maEdges.size(); nEdge++)
            {
                if (!maEdges[nEdge].mbCurve)
                    continue;
                auto& rHits(maHits[nEdge]);
                std::sort(rHits.begin(), rHits.end());
                for (size_t a = 1; a < rHits.size(); a++)
                {
                    if (rHits[a - 1].second != rHits[a].second)
                        continue;
                    const Pixel& rPixel(maPixels[rHits[a].second]);
                    const double fMiddle((rHits[a - 1].first + rHits[a].first) / 2);
                    // the pixel comes from the point like the pixel of a crossing, so a point
                    // on the border of two pixels is in the same one
                    const Vector aReal(maEdges[nEdge].getRealPoint(fMiddle));
                    const Vector aMiddle(toGrid(B2DPoint(aReal.mfX, aReal.mfY)));
                    // a curve that only grazes the border of the pixel did not leave it
                    const double fNear(1e-6);
                    if (aMiddle.mfX >= rPixel.mnX - fNear && aMiddle.mfX <= rPixel.mnX + 1 + fNear
                        && aMiddle.mfY >= rPixel.mnY - fNear
                        && aMiddle.mfY <= rPixel.mnY + 1 + fNear)
                        continue;
                    maPoints.emplace_back(aReal.mfX, aReal.mfY);
                    const int nBefore(maPixels.size());
                    if (hotPixel(aMiddle, maPoints.size() - 1) == nBefore)
                        maExact[nEdge].emplace_back(fMiddle, nBefore);
                    else
                        maPoints.pop_back();
                }
            }
        }
        std::unordered_map<PieceKey, int, PieceKeyHash> aPieceOfKey;
        for (size_t nEdge = 0; nEdge < maEdges.size(); nEdge++)
        {
            auto& rHits(maHits[nEdge]);
            std::sort(rHits.begin(), rHits.end());
            // the hits in one pixel in a row make a run; the piece ends at the parameter of the
            // point of the pixel when the edge has it, so the tangent there is the one at the
            // point
            struct PixelRun
            {
                int mnPixel;
                double mfFirst;
                double mfLast;
            };
            std::vector<PixelRun> aRuns;
            for (const auto& [fT, nPixel] : rHits)
                if (!aRuns.empty() && aRuns.back().mnPixel == nPixel)
                    aRuns.back().mfLast = fT;
                else
                    aRuns.push_back({ nPixel, fT, fT });
            auto getAnchor = [&](const PixelRun& rRun)
            {
                for (const auto& [fT, nPixel] : maExact[nEdge])
                    if (nPixel == rRun.mnPixel && fT >= rRun.mfFirst && fT <= rRun.mfLast)
                        return fT;
                return rRun.mfFirst;
            };
            for (size_t a = 1; a < aRuns.size(); a++)
                addPiece(nEdge, aRuns[a - 1].mnPixel, getAnchor(aRuns[a - 1]), aRuns[a].mnPixel,
                         getAnchor(aRuns[a]), aPieceOfKey);
        }
    }

    void addPiece(int nEdge, int nPixelA, double fA, int nPixelB, double fB,
                  std::unordered_map<PieceKey, int, PieceKeyHash>& rPieceOfKey)
    {
        // a piece within half a cell of its chord is straight: like a line it runs from pixel to
        // pixel and is one with all straight pieces between the same pixels. A curved piece is
        // one with another only when their middles share a pixel too, so the two curves of a
        // lens stay apart
        const Cubic& rGrid(maEdges[nEdge].maGrid);
        const bool bStraight(!maEdges[nEdge].mbCurve || rGrid.getPart(fA, fB).getFlatness() <= 0.5);
        const Vector aMiddle(rGrid.getPoint((fA + fB) / 2));
        const int nFrom(std::min(nPixelA, nPixelB)), nTo(std::max(nPixelA, nPixelB));
        const PieceKey aKey{ nFrom, nTo, bStraight ? 0 : int64_t(std::floor(aMiddle.mfX)),
                             bStraight ? 0 : int64_t(std::floor(aMiddle.mfY)), bStraight };
        const auto [it, bNew] = rPieceOfKey.try_emplace(aKey, int(maPieces.size()));
        if (bNew)
            maPieces.push_back({ nFrom,
                                 nTo,
                                 { 0, 0 },
                                 nEdge,
                                 nPixelA < nPixelB ? fA : fB,
                                 nPixelA < nPixelB ? fB : fA,
                                 bStraight });
        maPieces[it->second].maCount[maEdges[nEdge].mnOperand] += nPixelA < nPixelB ? 1 : -1;
    }

    // no edge of the areas is cut, touched or turns back into a pixel
    bool isUncut() const
    {
        for (size_t nEdge = 0; nEdge < maEdges.size(); nEdge++)
        {
            if (maExact[nEdge].size() != 2)
                return false;
            const int nStart(maExact[nEdge][0].second), nEnd(maExact[nEdge][1].second);
            for (const auto& rHit : maHits[nEdge])
                if (rHit.second != nStart && rHit.second != nEnd)
                    return false;
        }
        return true;
    }

    int getFrom(int nHalf) const
    {
        return nHalf % 2 ? maPieces[nHalf / 2].mnTo : maPieces[nHalf / 2].mnFrom;
    }

    int getTo(int nHalf) const
    {
        return nHalf % 2 ? maPieces[nHalf / 2].mnFrom : maPieces[nHalf / 2].mnTo;
    }

    Winding getCount(int nHalf) const
    {
        const Winding& rCount(maPieces[nHalf / 2].maCount);
        return nHalf % 2 ? Winding{ -rCount[0], -rCount[1] } : rCount;
    }

    // the parameters of a half-edge on its input edge, in the direction it runs
    void getRange(int nHalf, double& rStart, double& rEnd) const
    {
        const Piece& rPiece(maPieces[nHalf / 2]);
        rStart = nHalf % 2 ? rPiece.mfTo : rPiece.mfFrom;
        rEnd = nHalf % 2 ? rPiece.mfFrom : rPiece.mfTo;
    }

    // the first and the second direction of a half-edge where it leaves its pixel
    void getDirections(int nHalf, Vector& rFirst, Vector& rSecond) const
    {
        const Piece& rPiece(maPieces[nHalf / 2]);
        if (rPiece.mbStraight)
        {
            const Pixel &rFrom(maPixels[getFrom(nHalf)]), &rTo(maPixels[getTo(nHalf)]);
            rFirst = rSecond = Vector{ double(rTo.mnX - rFrom.mnX), double(rTo.mnY - rFrom.mnY) };
            return;
        }
        double fStart, fEnd;
        getRange(nHalf, fStart, fEnd);
        const Cubic& rGrid(maEdges[rPiece.mnEdge].maGrid);
        rFirst = rGrid.getDerivative(fStart) * (fEnd > fStart ? 1 : -1);
        // at a cusp the derivative is only noise and its sign flips there, but both sides leave
        // the way the curve bends
        const Vector aBend(rGrid.getSecondDerivative(fStart));
        if (getLength(rFirst) <= 1e-4 * getLength(aBend))
            rFirst = aBend;
        if (dot(rFirst, rFirst) < 1e-18)
            rFirst = rGrid.getPoint(fStart + 1e-3 * (fEnd - fStart)) - rGrid.getPoint(fStart);
        rSecond = rGrid.getPoint(fStart + 0.25 * (fEnd - fStart)) - rGrid.getPoint(fStart);
    }

    // where a half-edge is at the distance fRadius from its start, at most a quarter along it; a
    // straight one goes in rFirst
    Vector getAtDistance(int nHalf, const Vector& rFirst, double fRadius) const
    {
        const Piece& rPiece(maPieces[nHalf / 2]);
        if (rPiece.mbStraight)
            return rFirst * (fRadius / getLength(rFirst));
        double fStart, fEnd;
        getRange(nHalf, fStart, fEnd);
        const Cubic& rGrid(maEdges[rPiece.mnEdge].maGrid);
        const Vector aStart(rGrid.getPoint(fStart));
        double fNear(fStart), fFar(fStart + 0.25 * (fEnd - fStart));
        for (int a = 0; a < 50; a++)
        {
            const double fMiddle((fNear + fFar) / 2);
            if (getLength(rGrid.getPoint(fMiddle) - aStart) < fRadius)
                fNear = fMiddle;
            else
                fFar = fMiddle;
        }
        return rGrid.getPoint(fFar) - aStart;
    }

    // the direction of a half-edge where it leaves its pixel, on its input edge
    Vector getTrueDirection(int nHalf) const
    {
        double fStart, fEnd;
        getRange(nHalf, fStart, fEnd);
        const Cubic& rGrid(maEdges[maPieces[nHalf / 2].mnEdge].maGrid);
        const Vector aDirection(rGrid.getDerivative(fStart) * (fEnd > fStart ? 1 : -1));
        return dot(aDirection, aDirection) > 0
                   ? aDirection
                   : rGrid.getPoint(fStart + 1e-3 * (fEnd - fStart)) - rGrid.getPoint(fStart);
    }

    static int getHalfPlane(const Vector& rA)
    {
        return rA.mfY > 0 || (rA.mfY == 0 && rA.mfX > 0) ? 0 : 1;
    }

    // counterclockwise from (1, 0), rA in the half nPlaneA, rB in nPlaneB; opposite directions
    // in one half are on the axis (1, 0), and (1, 0) is first
    static bool isBefore(const Vector& rA, int nPlaneA, const Vector& rB, int nPlaneB, int nA,
                         int nB)
    {
        if (nPlaneA != nPlaneB)
            return nPlaneA < nPlaneB;
        const int nCross(crossSign(rA, rB));
        if (nCross != 0)
            return nCross > 0;
        if (dot(rA, rB) < 0)
            return rA.mfX > rB.mfX;
        return nA < nB;
    }

    // the faces are on the left of their half-edges
    void traceFaces()
    {
        const int nHalves(2 * maPieces.size());
        maOutgoing.assign(maPixels.size(), {});
        for (int nHalf = 0; nHalf < nHalves; nHalf++)
            maOutgoing[getFrom(nHalf)].push_back(nHalf);
        std::vector<Vector> aFirst(nHalves), aSecond(nHalves);
        for (int nHalf = 0; nHalf < nHalves; nHalf++)
            getDirections(nHalf, aFirst[nHalf], aSecond[nHalf]);
        std::vector<int> aSlot(nHalves), aTurn(nHalves), aPlane(nHalves);
        std::vector<Vector> aKey(nHalves);
        for (auto& rOutgoing : maOutgoing)
        {
            // a straight piece runs from pixel to pixel, its direction is the step between them.
            // A curve that leaves in the true direction of a straight piece, within what its
            // tangent is good for, takes over that step
            for (const int nHalf : rOutgoing)
            {
                aKey[nHalf] = aFirst[nHalf];
                if (maPieces[nHalf / 2].mbStraight)
                    continue;
                for (const int nStraight : rOutgoing)
                    if (maPieces[nStraight / 2].mbStraight
                        && isNearDirection(aFirst[nHalf], getTrueDirection(nStraight)))
                    {
                        aKey[nHalf] = aFirst[nStraight];
                        break;
                    }
            }
            // directions this close are one: we sort by angle, put neighbours this close into
            // one group, also over the direction (1, 0), and give all of a group the direction
            // of its first one. Half-edges that do not cross keep their order at any distance
            // from the pixel, so within a group that order decides
            std::sort(rOutgoing.begin(), rOutgoing.end(),
                      [&](int nA, int nB)
                      {
                          return isBefore(aKey[nA], getHalfPlane(aKey[nA]), aKey[nB],
                                          getHalfPlane(aKey[nB]), nA, nB);
                      });
            const size_t nCount(rOutgoing.size());
            std::vector<Vector> aSorted(nCount);
            for (size_t a = 0; a < nCount; a++)
                aSorted[a] = aKey[rOutgoing[a]];
            // aJoins[a]: the half-edge at a is in the group of the one before it
            std::vector<bool> aJoins(nCount, false);
            for (size_t a = 1; a < nCount; a++)
                aJoins[a] = isNearDirection(aSorted[a - 1], aSorted[a]);
            for (size_t a = 1; a < nCount; a++)
                if (aJoins[a])
                    aKey[rOutgoing[a]] = aKey[rOutgoing[a - 1]];
            // the last group goes on in the first one over (1, 0)
            if (nCount > 1 && isNearDirection(aSorted[nCount - 1], aSorted[0]))
                for (size_t a = nCount; a-- > 1;)
                {
                    aKey[rOutgoing[a]] = aKey[rOutgoing[0]];
                    if (!aJoins[a])
                        break;
                }
            // in a group one turning clockwise is before one turning counterclockwise, so one
            // leaving along (1, 0) and turning clockwise is the last of all, and one along
            // (-1, 0) turning clockwise is the last of the upper half
            for (const int nHalf : rOutgoing)
            {
                aTurn[nHalf] = crossSign(aKey[nHalf], aSecond[nHalf]);
                aPlane[nHalf] = getHalfPlane(aKey[nHalf]);
                if (aKey[nHalf].mfY == 0 && aTurn[nHalf] < 0)
                    aPlane[nHalf] = aKey[nHalf].mfX > 0 ? 2 : 0;
            }
            std::sort(rOutgoing.begin(), rOutgoing.end(),
                      [&](int nA, int nB)
                      {
                          if (aPlane[nA] != aPlane[nB] || aKey[nA] != aKey[nB])
                              return isBefore(aKey[nA], aPlane[nA], aKey[nB], aPlane[nB], nA, nB);
                          if (aTurn[nA] != aTurn[nB])
                              return aTurn[nA] < aTurn[nB];
                          const double fRadius(
                              std::min(getLength(aSecond[nA]), getLength(aSecond[nB])));
                          const int nSecond(crossSign(getAtDistance(nA, aFirst[nA], fRadius),
                                                      getAtDistance(nB, aFirst[nB], fRadius)));
                          if (nSecond != 0)
                              return nSecond > 0;
                          return nA < nB;
                      });
            for (size_t a = 0; a < rOutgoing.size(); a++)
                aSlot[rOutgoing[a]] = a;
        }
        maNext.assign(nHalves, -1);
        for (int nHalf = 0; nHalf < nHalves; nHalf++)
        {
            const int nBack(nHalf ^ 1);
            const auto& rOutgoing(maOutgoing[getFrom(nBack)]);
            maNext[nHalf] = rOutgoing[(aSlot[nBack] + rOutgoing.size() - 1) % rOutgoing.size()];
        }
        maFace.assign(nHalves, -1);
        maWinding.clear();
        for (int nHalf = 0; nHalf < nHalves; nHalf++)
        {
            if (maFace[nHalf] >= 0)
                continue;
            const int nFace(maWinding.size());
            maWinding.push_back({ 0, 0 });
            for (int nOther = nHalf; maFace[nOther] < 0; nOther = maNext[nOther])
                maFace[nOther] = nFace;
        }
    }

    // the crossings of the area edges with the ray from rPoint to growing x, per area, leaving
    // out the ones closer to rPoint than fSkip; an edge going up counts positive
    Winding getWinding(const BoxTree& rTree, const Vector& rPoint, double fSkip) const
    {
        Winding aWinding{ 0, 0 };
        rTree.query(
            { rPoint.mfX, rPoint.mfY, 1e300, rPoint.mfY },
            [&](int nPart)
            {
                const Part& rPart(maParts[nPart]);
                const int nOperand(maEdges[rPart.mnEdge].mnOperand);
                if (nOperand == nLines)
                    return;
                const Cubic& rCubic(rPart.maCubic);
                std::array<double, 4> aHeights;
                for (int a = 0; a < 4; a++)
                    aHeights[a] = rCubic.maPoints[a].mfY - rPoint.mfY;
                std::array<double, 4> aSplits;
                const int nSplits(getMonotoneSplits(aHeights, aSplits));
                for (int a = 0; a + 1 < nSplits; a++)
                {
                    const double fStart(aSplits[a]), fEnd(aSplits[a + 1]);
                    if (fEnd <= fStart)
                        continue;
                    const double fAtStart(getBernstein(aHeights, fStart));
                    const double fAtEnd(getBernstein(aHeights, fEnd));
                    if (fAtStart == fAtEnd)
                        continue;
                    // half-open, so a ray through the end of one edge and the start of the next
                    // counts once
                    const bool bUp(fAtEnd > fAtStart);
                    if (!(std::min(fAtStart, fAtEnd) <= 0 && 0 < std::max(fAtStart, fAtEnd)))
                        continue;
                    const double fX(rCubic.getPoint(findRoot(aHeights, fStart, fEnd, bUp)).mfX);
                    if (fX > rPoint.mfX + fSkip)
                        aWinding[nOperand] += bUp ? 1 : -1;
                }
            });
        return aWinding;
    }

    // one ray per connected part of the graph, then we walk across the pieces
    void classify(const BoxTree& rTree)
    {
        const int nFaces(maWinding.size());
        const int nHalves(maFace.size());
        std::vector<int> aFirstHalf(nFaces, -1);
        for (int nHalf = 0; nHalf < nHalves; nHalf++)
            if (aFirstHalf[maFace[nHalf]] < 0)
                aFirstHalf[maFace[nHalf]] = nHalf;
        std::vector<int> aRoot(maPixels.size());
        for (size_t a = 0; a < aRoot.size(); a++)
            aRoot[a] = a;
        auto findRoot = [&](int nPixel)
        {
            while (aRoot[nPixel] != nPixel)
                nPixel = aRoot[nPixel] = aRoot[aRoot[nPixel]];
            return nPixel;
        };
        for (const Piece& rPiece : maPieces)
            aRoot[findRoot(rPiece.mnFrom)] = findRoot(rPiece.mnTo);
        // per connected part the half-edge that runs most steeply in y at its middle
        std::vector<int> aBest(maPixels.size(), -1);
        std::vector<double> aSteepness(maPixels.size(), 0);
        for (int nHalf = 0; nHalf < nHalves; nHalf += 2)
        {
            const Piece& rPiece(maPieces[nHalf / 2]);
            const double fT((rPiece.mfFrom + rPiece.mfTo) / 2);
            const double fSteepness(std::abs(maEdges[rPiece.mnEdge].maGrid.getDerivative(fT).mfY
                                             * (rPiece.mfTo - rPiece.mfFrom)));
            const int nPart(findRoot(rPiece.mnFrom));
            if (fSteepness > aSteepness[nPart])
            {
                aSteepness[nPart] = fSteepness;
                aBest[nPart] = nHalf;
            }
        }
        std::vector<bool> aKnown(nFaces, false);
        std::vector<int> aQueue;
        for (const int nHalf : aBest)
        {
            if (nHalf < 0)
                continue;
            const int nStart(maFace[nHalf]);
            if (aKnown[nStart])
                continue;
            const Piece& rPiece(maPieces[nHalf / 2]);
            const double fT((rPiece.mfFrom + rPiece.mfTo) / 2);
            const Cubic& rGrid(maEdges[rPiece.mnEdge].maGrid);
            // the face is left of the half-edge; when it goes up the ray from its middle to
            // growing x does not see it, but the face is on its other side
            Winding aWinding(getWinding(rTree, rGrid.getPoint(fT), 1e-6));
            if (rGrid.getDerivative(fT).mfY * (rPiece.mfTo - rPiece.mfFrom) > 0)
                aWinding = add(aWinding, getCount(nHalf));
            maWinding[nStart] = aWinding;
            aKnown[nStart] = true;
            aQueue.assign(1, nStart);
            while (!aQueue.empty())
            {
                const int nFace(aQueue.back());
                aQueue.pop_back();
                const int nFirst(aFirstHalf[nFace]);
                int nOther(nFirst);
                do
                {
                    const int nBeyond(maFace[nOther ^ 1]);
                    if (!aKnown[nBeyond])
                    {
                        maWinding[nBeyond] = add(maWinding[nFace], getCount(nOther ^ 1));
                        aKnown[nBeyond] = true;
                        aQueue.push_back(nBeyond);
                    }
                    nOther = maNext[nOther];
                } while (nOther != nFirst);
            }
        }
    }

    const B2DPoint& getPixelPoint(int nPixel) const { return maPoints[maPixels[nPixel].mnPoint]; }

    // the input edge from fStart to fEnd as a segment to rEnd: the control points move like the
    // ends
    static void appendSegment(B2DPolygon& rPolygon, const Edge& rEdge, double fStart, double fEnd,
                              const B2DPoint& rEnd)
    {
        const sal_uInt32 nStart(rPolygon.count() - 1);
        const B2DPoint aStart(rPolygon.getB2DPoint(nStart));
        rPolygon.append(rEnd);
        if (!rEdge.mbCurve)
            return;
        const Cubic aPart(rEdge.maReal.getPart(fStart, fEnd));
        const Vector aStartShift(toVector(aStart) - aPart.maPoints[0]);
        const Vector aEndShift(toVector(rEnd) - aPart.maPoints[3]);
        const Vector aControlA(aPart.maPoints[1] + aStartShift);
        const Vector aControlB(aPart.maPoints[2] + aEndShift);
        rPolygon.setNextControlPoint(nStart, B2DPoint(aControlA.mfX, aControlA.mfY));
        rPolygon.setPrevControlPoint(nStart + 1, B2DPoint(aControlB.mfX, aControlB.mfY));
    }

    // where a loop starts and its place in the result: the input point with the lowest number, so
    // a loop nothing cut starts where its input did; a loop with no input point goes after
    // those, by the place of its first cut on the input
    typedef std::tuple<int, int, double> LoopKey;

    LoopKey getKey(const Run& rRun) const
    {
        const Edge& rEdge(maEdges[rRun.mnEdge]);
        if (rRun.mfStart == 0 && rEdge.mnFirstPoint >= 0)
            return LoopKey(0, rEdge.mnFirstPoint, 0.0);
        if (rRun.mfStart == 1 && rEdge.mnSecondPoint >= 0)
            return LoopKey(0, rEdge.mnSecondPoint, 0.0);
        return LoopKey(1, rRun.mnEdge, rRun.mfStart);
    }

    // one closed loop of runs becomes one polygon, starting at the run with the lowest key
    void appendLoop(const std::vector<Run>& rLoop,
                    std::vector<std::pair<LoopKey, B2DPolygon>>& rLoops) const
    {
        const size_t nCount(rLoop.size());
        if (!nCount)
            return;
        size_t nFirst(0);
        LoopKey aKey(getKey(rLoop[0]));
        for (size_t a = 1; a < nCount; a++)
        {
            const LoopKey aCandidate(getKey(rLoop[a]));
            if (aCandidate < aKey)
            {
                nFirst = a;
                aKey = aCandidate;
            }
        }
        B2DPolygon aPolygon;
        aPolygon.append(getPixelPoint(rLoop[nFirst].mnFrom));
        for (size_t a = 0; a < nCount; a++)
        {
            const Run& rRun(rLoop[(nFirst + a) % nCount]);
            appendSegment(aPolygon, maEdges[rRun.mnEdge], rRun.mfStart, rRun.mfEnd,
                          getPixelPoint(rLoop[(nFirst + a + 1) % nCount].mnFrom));
        }
        // the last point is the first one again
        if (maEdges[rLoop[(nFirst + nCount - 1) % nCount].mnEdge].mbCurve)
            aPolygon.setPrevControlPoint(0, aPolygon.getPrevControlPoint(nCount));
        aPolygon.remove(nCount);
        aPolygon.setClosed(true);
        rLoops.emplace_back(aKey, aPolygon);
    }

    // the borders between filled and not filled faces, the filled face on the left
    template <class IsFilled> B2DPolyPolygon output(const IsFilled& rIsFilled) const
    {
        const int nHalves(maFace.size());
        std::vector<bool> aFaceFilled(maWinding.size());
        for (size_t nFace = 0; nFace < maWinding.size(); nFace++)
            aFaceFilled[nFace] = rIsFilled(maWinding[nFace]);
        std::vector<bool> aBorder(nHalves, false);
        for (int nHalf = 0; nHalf < nHalves; nHalf++)
            aBorder[nHalf] = aFaceFilled[maFace[nHalf]] && !aFaceFilled[maFace[nHalf ^ 1]];
        std::vector<int> aSlot(nHalves);
        for (const auto& rOutgoing : maOutgoing)
            for (size_t a = 0; a < rOutgoing.size(); a++)
                aSlot[rOutgoing[a]] = a;
        std::vector<std::pair<LoopKey, B2DPolygon>> aLoops;
        std::vector<bool> aDone(nHalves, false);
        std::vector<Run> aRuns, aPending;
        std::unordered_map<int, size_t> aIndexOfPixel;
        for (int nHalf = 0; nHalf < nHalves; nHalf++)
        {
            if (!aBorder[nHalf] || aDone[nHalf])
                continue;
            // the inner pixels of a run only route its edge
            aRuns.clear();
            for (int nOther = nHalf; !aDone[nOther];)
            {
                aDone[nOther] = true;
                double fStart, fEnd;
                getRange(nOther, fStart, fEnd);
                const int nEdge(maPieces[nOther / 2].mnEdge);
                if (!aRuns.empty() && aRuns.back().mnEdge == nEdge && aRuns.back().mfEnd == fStart)
                    aRuns.back().mfEnd = fEnd;
                else
                    aRuns.push_back({ nEdge, getFrom(nOther), fStart, fEnd });
                // the next border clockwise around the pixel, seen from the way back
                const auto& rOutgoing(maOutgoing[getTo(nOther)]);
                size_t nSlot(aSlot[nOther ^ 1]);
                do
                    nSlot = (nSlot + rOutgoing.size() - 1) % rOutgoing.size();
                while (!aBorder[rOutgoing[nSlot]]);
                nOther = rOutgoing[nSlot];
            }
            if (aRuns.size() > 1 && aRuns.back().mnEdge == aRuns.front().mnEdge
                && aRuns.back().mfEnd == aRuns.front().mfStart)
            {
                aRuns.front().mfStart = aRuns.back().mfStart;
                aRuns.front().mnFrom = aRuns.back().mnFrom;
                aRuns.pop_back();
            }
            // a loop through one pixel twice is two loops that touch there, every one gets its
            // own polygon; the inside stays on the left, so a touching hole is a hole
            aPending.clear();
            aIndexOfPixel.clear();
            for (const Run& rRun : aRuns)
            {
                const auto it(aIndexOfPixel.find(rRun.mnFrom));
                if (it != aIndexOfPixel.end())
                {
                    const size_t nBegin(it->second);
                    for (size_t a = nBegin; a < aPending.size(); a++)
                        aIndexOfPixel.erase(aPending[a].mnFrom);
                    appendLoop(std::vector<Run>(aPending.begin() + nBegin, aPending.end()), aLoops);
                    aPending.resize(nBegin);
                }
                aIndexOfPixel[rRun.mnFrom] = aPending.size();
                aPending.push_back(rRun);
            }
            appendLoop(aPending, aLoops);
        }
        std::stable_sort(aLoops.begin(), aLoops.end(),
                         [](const auto& rA, const auto& rB) { return rA.first < rB.first; });
        B2DPolyPolygon aResult;
        for (const auto& rLoop : aLoops)
            aResult.append(rLoop.second);
        return aResult;
    }

    // whether the area is filled at rPoint on a line going in rDirection; a point on the border
    // of the area is inside. rWinding gets the winding there when both sides have the same one
    bool isInsideAt(const BoxTree& rTree, FillRule eRule, const Vector& rPoint,
                    const Vector& rDirection, std::optional<int>& rWinding) const
    {
        // a little to both sides of the line, so a line on the border sees the area
        const double fLength(getLength(rDirection));
        const Vector aNormal{ -rDirection.mfY, rDirection.mfX };
        const Vector aSide(aNormal * (fLength > 0 ? 1e-4 / fLength : 0));
        const int nLeft(getWinding(rTree, rPoint + aSide, 0)[0]);
        const int nRight(getWinding(rTree, rPoint - aSide, 0)[0]);
        if (nLeft == nRight)
            rWinding = nLeft;
        else
            rWinding.reset();
        return isFilled(eRule, nLeft) || isFilled(eRule, nRight);
    }

    // the pieces of one polygon of the lines between their cuts, kept by the winding at their
    // middles; we walk along the line and change the winding at every cut, a ray is needed
    // only at the start and after a cut that is not sure
    void clipLine(const BoxTree& rTree, const Line& rLine, FillRule eRule, bool bInside,
                  B2DPolyPolygon& rResult)
    {
        if (rLine.mnFirstEdge == rLine.mnEndEdge)
        {
            // a line of no length is kept or not by its point
            std::optional<int> oWinding;
            if (isInsideAt(rTree, eRule, toGrid(rLine.maPolygon.getB2DPoint(0)), Vector(), oWinding)
                == bInside)
                rResult.append(rLine.maPolygon);
            return;
        }
        const sal_uInt32 nFirstOfLine(rResult.count());
        B2DPolygon aCurrent;
        bool bFirstKept(false), bAllKept(true), bFirstPiece(true);
        // the last segment of aCurrent: its edge and its range there
        int nRunEdge(-1);
        double fRunStart(0), fRunEnd(0);
        std::optional<int> oWinding;
        auto finish = [&]()
        {
            if (aCurrent.count() > 1)
                rResult.append(aCurrent);
            aCurrent.clear();
        };
        for (int nEdge = rLine.mnFirstEdge; nEdge < rLine.mnEndEdge; nEdge++)
        {
            const Edge& rEdge(maEdges[nEdge]);
            std::vector<Cut>& rCuts(maCuts[nEdge]);
            rCuts.push_back(
                { 0, B2DPoint(rEdge.maReal.maPoints[0].mfX, rEdge.maReal.maPoints[0].mfY), -1, 0 });
            rCuts.push_back(
                { 1, B2DPoint(rEdge.maReal.maPoints[3].mfX, rEdge.maReal.maPoints[3].mfY), -1, 0 });
            std::sort(rCuts.begin(), rCuts.end(),
                      [](const Cut& rA, const Cut& rB) { return rA.mfT < rB.mfT; });
            // a crossing found in two parts of an edge is one cut, also when cuts by other area
            // edges at the same place come between; when the two do not agree on the direction,
            // it is not sure
            size_t nKept(0);
            for (size_t a = 0; a < rCuts.size(); a++)
            {
                bool bDuplicate(false);
                if (rCuts[a].mnAreaEdge >= 0)
                    for (size_t b = nKept; b > 0 && rCuts[a].mfT - rCuts[b - 1].mfT < 1e-9; b--)
                    {
                        Cut& rKept(rCuts[b - 1]);
                        if (rKept.mnAreaEdge == rCuts[a].mnAreaEdge)
                        {
                            if (rKept.mnDelta != rCuts[a].mnDelta)
                                rKept.mnDelta = 0;
                            bDuplicate = true;
                            break;
                        }
                    }
                if (!bDuplicate)
                    rCuts[nKept++] = rCuts[a];
            }
            rCuts.resize(nKept);
            for (size_t a = 1; a < rCuts.size(); a++)
            {
                const Cut& rCut(rCuts[a - 1]);
                if (rCut.mnAreaEdge >= 0)
                {
                    if (rCut.mnDelta == 0)
                        oWinding.reset();
                    else if (oWinding)
                        *oWinding += rCut.mnDelta;
                }
                const double fStart(rCut.mfT), fEnd(rCuts[a].mfT);
                // a piece between cuts at nearly the same place has no length worth keeping, and
                // its middle is too close to where the area edges meet to tell its side
                if (fEnd - fStart <= fNearEnd)
                {
                    if (nRunEdge == nEdge && fRunEnd == fStart)
                        fRunEnd = fEnd;
                    continue;
                }
                bool bKeep;
                if (oWinding)
                    bKeep = isFilled(eRule, *oWinding) == bInside;
                else
                {
                    const double fMiddle((fStart + fEnd) / 2);
                    bKeep = isInsideAt(rTree, eRule, rEdge.maGrid.getPoint(fMiddle),
                                       rEdge.maGrid.getDerivative(fMiddle), oWinding)
                            == bInside;
                }
                if (bFirstPiece)
                {
                    bFirstKept = bKeep;
                    bFirstPiece = false;
                }
                if (!bKeep)
                {
                    bAllKept = false;
                    finish();
                    continue;
                }
                if (aCurrent.count() != 0 && nRunEdge == nEdge && fRunEnd == fStart)
                {
                    // kept on both sides of a cut: one segment over it
                    aCurrent.remove(aCurrent.count() - 1);
                    appendSegment(aCurrent, rEdge, fRunStart, fEnd, rCuts[a].maPoint);
                }
                else
                {
                    if (aCurrent.count() == 0)
                        aCurrent.append(rCut.maPoint);
                    appendSegment(aCurrent, rEdge, fStart, fEnd, rCuts[a].maPoint);
                    nRunEdge = nEdge;
                    fRunStart = fStart;
                }
                fRunEnd = fEnd;
            }
            // the last cut of the edge lies at its end
            if (rCuts.back().mnAreaEdge >= 0)
                oWinding.reset();
        }
        finish();
        if (!rLine.mbClosed || rResult.count() == nFirstOfLine)
            return;
        if (bAllKept && nFirstOfLine + 1 == rResult.count())
        {
            // kept whole, so closed again
            B2DPolygon aWhole(rResult.getB2DPolygon(nFirstOfLine));
            aWhole.setPrevControlPoint(0, aWhole.getPrevControlPoint(aWhole.count() - 1));
            aWhole.remove(aWhole.count() - 1);
            aWhole.setClosed(true);
            rResult.setB2DPolygon(nFirstOfLine, aWhole);
            return;
        }
        B2DPolygon aLast(rResult.getB2DPolygon(rResult.count() - 1));
        const B2DPolygon aFirst(rResult.getB2DPolygon(nFirstOfLine));
        if (bFirstKept && nFirstOfLine + 1 < rResult.count()
            && aLast.getB2DPoint(aLast.count() - 1) == aFirst.getB2DPoint(0))
        {
            // the last run of a closed line goes on in its first run
            const sal_uInt32 nJoint(aLast.count() - 1);
            const B2DPoint aPrevious(aLast.getPrevControlPoint(nJoint));
            aLast.remove(nJoint);
            aLast.append(aFirst);
            aLast.setPrevControlPoint(nJoint, aPrevious);
            rResult.setB2DPolygon(nFirstOfLine, aLast);
            rResult.remove(rResult.count() - 1);
        }
    }
};
}
}

namespace basegfx::utils
{
B2DPolyPolygon solvePolygonsByGraph(const B2DPolyPolygon& rFirst, FillRule eFirstRule,
                                    const B2DPolyPolygon& rSecond, FillRule eSecondRule,
                                    PolygonOperation eOperation, size_t* pCrossingLimit)
{
    const bool bFill(eOperation == PolygonOperation::Fill);
    if (!rFirst.count() && !rSecond.count())
        return bFill ? rFirst : B2DPolyPolygon();
    B2DRange aRange(rFirst.getB2DRange());
    aRange.expand(rSecond.getB2DRange());
    // no area at all
    if (std::max(aRange.getWidth(), aRange.getHeight()) == 0)
        return bFill ? rFirst : B2DPolyPolygon();
    if (bFill && rFirst.count() == 1 && isConvex(rFirst.getB2DPolygon(0)))
        return rFirst;

    Graph aGraph(rFirst, rSecond, B2DPolyPolygon(),
                 pCrossingLimit ? *pCrossingLimit : nDefaultCrossingLimit);
    std::optional<B2DPolyPolygon> oResult;
    if (aGraph.fitsGrid())
    {
        bool bUnchanged(false);
        oResult = aGraph.solve(eOperation, eFirstRule, eSecondRule,
                               rFirst.count() == 1 && !rSecond.count(), bUnchanged);
        if (bUnchanged)
            return rFirst;
    }
    if (oResult)
        return *oResult;

    if (pCrossingLimit)
        *pCrossingLimit = 0;
    SAL_WARN("basegfx", "these polygons cross each other too often to be solved in time, or a "
                        "coordinate does not fit the grid, the result ignores the crossings");
    switch (eOperation)
    {
        case PolygonOperation::Fill:
            return rFirst;
        case PolygonOperation::Or:
        case PolygonOperation::Xor:
        {
            B2DPolyPolygon aBoth(rFirst);
            aBoth.append(rSecond);
            return aBoth;
        }
        case PolygonOperation::And:
            return B2DPolyPolygon();
        case PolygonOperation::Diff:
            return rFirst;
    }
    return rFirst;
}

B2DPolyPolygon clipStrokeByGraph(const B2DPolyPolygon& rStroke, const B2DPolyPolygon& rClip,
                                 FillRule eClipRule, bool bInside, size_t* pCrossingLimit)
{
    if (!rStroke.count())
        return B2DPolyPolygon();
    // without overlap all of the lines is outside
    if (!rClip.count() || !rStroke.getB2DRange().overlaps(rClip.getB2DRange()))
        return bInside ? B2DPolyPolygon() : rStroke;

    Graph aGraph(rClip, B2DPolyPolygon(), rStroke,
                 pCrossingLimit ? *pCrossingLimit : nDefaultCrossingLimit);
    std::optional<B2DPolyPolygon> oResult;
    if (aGraph.fitsGrid())
        oResult = aGraph.clip(eClipRule, bInside);
    if (oResult)
        return *oResult;

    if (pCrossingLimit)
        *pCrossingLimit = 0;
    SAL_WARN("basegfx", "the lines cross the clip too often to be solved in time, or a coordinate "
                        "does not fit the grid");
    return bInside ? B2DPolyPolygon() : rStroke;
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
