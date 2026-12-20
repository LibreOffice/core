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

#include <drawinglayer/drawinglayerdllapi.h>

#include <drawinglayer/primitive2d/BufferedDecompositionPrimitive2D.hxx>
#include <drawinglayer/attribute/fontattribute.hxx>
#include <basegfx/polygon/b2dpolypolygon.hxx>
#include <basegfx/matrix/b2dhommatrix.hxx>
#include <rtl/ustring.hxx>
#include <tools/color.hxx>
#include <basegfx/color/bcolor.hxx>
#include <com/sun/star/lang/Locale.hpp>
#include <boost/container/vector.hpp>
#include <memory>
#include <vector>

namespace drawinglayer::primitive2d
{
class TextLayouterDevice;
}

class SalLayout;

namespace drawinglayer::primitive2d
{
/// Paragraph alignment of a text portion. Unknown means the portion is not
/// laid-out paragraph text (for example path text), so no alignment applies.
enum class TextPortionAlign
{
    Unknown,
    Left,
    Right,
    Center,
    Block
};

/// The edge of its box that a block of text keeps when it gains or loses lines. Unknown means the
/// text is not a block of laid-out paragraphs in a box.
enum class TextPortionVerticalAnchor
{
    Unknown,
    Top,
    Middle,
    Bottom
};

/** Where a text portion lies in the text it was laid out in: its paragraph and the alignment of
    that, the line it sits on, the area the text wraps in, and the edge of the box that the text
    keeps. The lengths are in the units of the portion, and a length of zero is one that is not
    known.
 */
struct TextPortionLayout
{
    /// Zero-based paragraph, or -1 when the portion is not part of laid-out paragraph text.
    sal_Int32 mnParagraph = -1;
    TextPortionAlign meAlign = TextPortionAlign::Unknown;
    /// The full height of the line, from one baseline to the next.
    double mfLineHeight = 0.0;
    /// The distance from the top of the line to the baseline.
    double mfLineAscent = 0.0;
    /// The top of the caret on the line, from the top of the line, and its height. The top is
    /// negative when the text of the line is taller than the line.
    double mfLineCaretTop = 0.0;
    double mfLineCaretHeight = 0.0;
    /// For an empty line, the height, the ascent and the caret it takes once it holds text, when
    /// they differ from its own. A height of zero is a line that keeps its own.
    double mfLineHeightWithText = 0.0;
    double mfLineAscentWithText = 0.0;
    double mfLineCaretTopWithText = 0.0;
    double mfLineCaretHeightWithText = 0.0;
    /// The x in the text area where the line starts before alignment, which is the paragraph
    /// indent plus the first-line indent or the bullet on a first line, and the width the line
    /// wraps at after the indents on both sides.
    double mfLineIndent = 0.0;
    double mfLineWidth = 0.0;
    /// The size of the area that the lines wrap in.
    double mfTextAreaWidth = 0.0;
    double mfTextAreaHeight = 0.0;
    TextPortionVerticalAnchor meVerticalAnchor = TextPortionVerticalAnchor::Unknown;
    /// The space between the two halves of the paragraph of the portion once a paragraph break
    /// divides it: from the last line of the upper half to the first line of the lower one.
    double mfParagraphBreakSpace = 0.0;
    /// Whether the text is a string of blanks of its own in place of a range of the paragraph
    /// text. Such blanks are there for what is drawn along them, which is an underline, an
    /// overline, a strikeout or a background, and the position of the portion counts in that
    /// string.
    bool mbFillerBlanks = false;

    bool operator==(const TextPortionLayout&) const = default;
};

/** TextSimplePortionPrimitive2D class

    This is the basic primitive for representing a text portion. It contains
    all needed information. If it is not handled by a renderer, its decomposition
    will provide the text tools::PolyPolygon outlines as filled polygons, correctly
    transformed.

    To get better text quality, it is suggested to handle this primitive directly
    in a renderer. In that case, e.g. hintings on the system can be supported.

    @param maTextTransform
    The text transformation contains the text start position (always baselined)
    as translation, the FontSize as scale (where width relative to height defines
    font scaling and width == height means no font scaling) and the font rotation
    and shear.
    When shear is used and a renderer does not support it, it may be better to use
    the decomposition which will do everything correctly. Same is true for mirroring
    which would be expressed as negative scalings.

    @param rText
    The text to be used. Only a part may be used, but a bigger part of the string
    may be necessary for correct layouting (e.g. international)

    @param aTextPosition
    The index to the first character to use from rText

    @param aTextLength
    The number of characters to use from rText

    @param rDXArray
    The distances between the characters. This parameter may be empty, in that case
    the renderer is responsible to do something useful. If it is given, it has to be of
    the size aTextLength. Its values are in logical coordinates and describe the
    distance for each character to use. This is independent from the font width which
    is given with maTextTransform. The first value is the offset to use from the start
    point in FontCoordinateSystem X-Direction (given by maTextTransform) to the start
    point of the second character

    @param rKashidaArray
    The Kashida insertion positions.

    @param rFontAttribute
    The font definition

    @param rLocale
    The locale to use

    @param rFontColor
    The font color to use

    @param bFilled

    @param nWidthToFill

    @param rTextFillColor
    Text background color (has nothing to do with bFilled and nWidthToFill)

 */
class DRAWINGLAYER_DLLPUBLIC TextSimplePortionPrimitive2D : public BufferedDecompositionPrimitive2D
{
private:
    /// text transformation (FontCoordinateSystem)
    basegfx::B2DHomMatrix maTextTransform;

    /// The text, used from maTextPosition up to maTextPosition + maTextLength
    OUString maText;

    /// The index from where on maText is used
    sal_Int32 mnTextPosition;

    /// The length for maText usage, starting from maTextPosition
    sal_Int32 mnTextLength;

    /// The DX array in logic units
    std::vector<double> maDXArray;

    /// The Kashida array
    boost::container::vector<bool> maKashidaArray;

    /// The font definition
    attribute::FontAttribute maFontAttribute;

    /// The Locale for the text
    css::lang::Locale maLocale;

    /// font color
    basegfx::BColor maFontColor;

    /// The fill color of the text
    Color maTextFillColor;

    /// #i96669# internal: add simple range buffering for this primitive
    basegfx::B2DRange maB2DRange;

    /// Letter spacing
    short mnLetterSpacing;

    /// Proportional font size (for superscript/subscript), 100 = normal. Must be > 0.
    sal_Int32 mnProportionalFontSize{ 100 };

    /// Escapement percentage (for superscript/subscript), 0 = normal
    sal_Int32 mnEscapement{ 0 };

    /// Optical sizing
    bool mbOpticalSizing;

    /// Fill color background ascent as fraction of font height (0.0 = unconstrained)
    double mfFillColorMaxAscentFraction{ 0.0 };

    /// Where the portion lies in the text it was laid out in.
    TextPortionLayout maLayout;

protected:
    /// local decomposition.
    virtual Primitive2DReference
    create2DDecomposition(const geometry::ViewInformation2D& rViewInformation) const override;

public:
    /// helpers to create a TextLayouterDevice and SalLayout, e.g. needed for SDPRs
    // and decompose. NOTE: the TextLayouterDevice is filled, but should always only
    // be used temporary (do not try to buffer)
    void createTextLayouter(TextLayouterDevice& rTextLayouter) const;
    std::unique_ptr<SalLayout> createSalLayout(const TextLayouterDevice& rTextLayouter) const;

    /// constructor
    TextSimplePortionPrimitive2D(basegfx::B2DHomMatrix aNewTransform, OUString aText,
                                 sal_Int32 nTextPosition, sal_Int32 nTextLength,
                                 std::vector<double>&& rDXArray,
                                 boost::container::vector<bool>&& rKashidaArray,
                                 attribute::FontAttribute aFontAttribute, css::lang::Locale aLocale,
                                 const basegfx::BColor& rFontColor,
                                 const Color& rTextFillColor = COL_TRANSPARENT,
                                 short nLetterSpacing = 0, sal_uInt8 nProportionalFontSize = 100,
                                 short nEscapement = 0, bool bOpticalSizing = false,
                                 double fFillColorMaxAscentFraction = 0.0);

    /** get text outlines as polygons and their according ObjectTransformation. Handles all
        the necessary VCL outline extractions, scaling adaptations and other stuff.
     */
    void getTextOutlinesAndTransformation(basegfx::B2DPolyPolygonVector& rTarget,
                                          basegfx::B2DHomMatrix& rTransformation) const;

    /// data read access
    const basegfx::B2DHomMatrix& getTextTransform() const { return maTextTransform; }
    const OUString& getText() const { return maText; }
    sal_Int32 getTextPosition() const { return mnTextPosition; }
    sal_Int32 getTextLength() const { return mnTextLength; }
    const ::std::vector<double>& getDXArray() const { return maDXArray; }
    const boost::container::vector<bool>& getKashidaArray() const { return maKashidaArray; }
    const attribute::FontAttribute& getFontAttribute() const { return maFontAttribute; }
    const css::lang::Locale& getLocale() const { return maLocale; }
    const basegfx::BColor& getFontColor() const { return maFontColor; }
    const Color& getTextFillColor() const { return maTextFillColor; }
    short getLetterSpacing() const { return mnLetterSpacing; }
    sal_Int32 getProportionalFontSize() const { return mnProportionalFontSize; }
    sal_Int32 getEscapement() const { return mnEscapement; }
    const TextPortionLayout& getLayout() const { return maLayout; }
    void setLayout(const TextPortionLayout& rLayout) { maLayout = rLayout; }
    bool getOpticalSizing() const { return mbOpticalSizing; }
    double getFillColorMaxAscentFraction() const { return mfFillColorMaxAscentFraction; }

    /// helpers for determining various decoration states
    virtual bool hasTextRelief() const;
    virtual bool hasShadow() const;
    virtual bool hasTextDecoration() const;
    bool hasOutline() const;

    /// compare operator
    virtual bool operator==(const BasePrimitive2D& rPrimitive) const override;

    /// get range
    virtual basegfx::B2DRange
    getB2DRange(const geometry::ViewInformation2D& rViewInformation) const override;

    /// provide unique ID
    virtual sal_uInt32 getPrimitive2DID() const override;
};

/// small helper to have a compare operator for Locale
bool DRAWINGLAYER_DLLPUBLIC LocalesAreEqual(const css::lang::Locale& rA,
                                            const css::lang::Locale& rB);

} // end of namespace drawinglayer::primitive2d

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
