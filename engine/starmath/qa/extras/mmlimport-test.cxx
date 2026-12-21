/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <sal/config.h>
#include <optional>
#include <string_view>
#include <vector>

#include <com/sun/star/beans/PropertyValue.hpp>
#include <com/sun/star/frame/XLoadable.hpp>
#include <com/sun/star/io/XInputStream.hpp>
#include <com/sun/star/lang/XMultiComponentFactory.hpp>
#include <cpo/task/ErrorCodeIOException.hpp>
#include <com/sun/star/util/XCloseable.hpp>

#include <comphelper/processfactory.hxx>
#include <comphelper/propertyvalue.hxx>
#include <comphelper/scopeguard.hxx>
#include <comphelper/seqstream.hxx>
#include <comphelper/sequence.hxx>
#include <rtl/strbuf.hxx>
#include <test/unoapi_test.hxx>

#include <sfx2/sfxbasemodel.hxx>

#include <document.hxx>
#include <smdll.hxx>

using namespace ::com::sun::star;
using namespace ::cpo;

namespace
{
// Load MathML through XLoadable::load(), matching how embedded objects import a stream.
std::optional<OUString> loadMathML(std::string_view sMathML, bool bRejectLossy,
                                   const OUString& rFilterOptions = u"RejectLossy"_ustr)
{
    const auto& xContext = comphelper::getProcessComponentContext();
    cpo::uno::Reference<cpo::uno::XInterface> xDoc
        = xContext->getServiceManager()->createInstanceWithContext(
            u"com.sun.star.formula.FormulaProperties"_ustr, xContext);
    CPPUNIT_ASSERT(xDoc.is());

    cpo::uno::Reference<util::XCloseable> xCloseable(xDoc, cpo::uno::UNO_QUERY_THROW);
    comphelper::ScopeGuard aCloseGuard([&xCloseable]() {
        try
        {
            xCloseable->close(true);
        }
        catch (const cpo::uno::Exception&)
        {
        }
    });

    cpo::uno::Sequence<sal_Int8> aBytes(reinterpret_cast<const sal_Int8*>(sMathML.data()),
                                        static_cast<sal_Int32>(sMathML.size()));
    cpo::uno::Reference<io::XInputStream> xStream(new comphelper::SequenceInputStream(aBytes));

    std::vector<beans::PropertyValue> aArgs{
        comphelper::makePropertyValue(u"URL"_ustr, u"private:stream"_ustr),
        comphelper::makePropertyValue(u"InputStream"_ustr, xStream),
        comphelper::makePropertyValue(u"FilterName"_ustr, MATHML_XML),
    };
    if (bRejectLossy)
        aArgs.push_back(comphelper::makePropertyValue(u"FilterOptions"_ustr, rFilterOptions));

    SfxBaseModel* pModel = dynamic_cast<SfxBaseModel*>(xDoc.get());
    CPPUNIT_ASSERT(pModel);
    SmDocShell* pDocShell = static_cast<SmDocShell*>(pModel->GetObjectShell());
    CPPUNIT_ASSERT(pDocShell);

    cpo::uno::Reference<frame::XLoadable> xLoadable(xDoc, cpo::uno::UNO_QUERY_THROW);
    try
    {
        xLoadable->load(comphelper::containerToSequence(aArgs));
    }
    catch (const task::ErrorCodeIOException&)
    {
        // A rejected load must not leave a formula in the document.
        CPPUNIT_ASSERT(pDocShell->GetText().isEmpty());
        return std::nullopt;
    }

    return pDocShell->GetText();
}

// Returns a MathML <mtable> with the given row count, first-row column count, and column count of the other rows.
OString makeMathMLTable(size_t nRows, size_t nFirstRowCols, size_t nOtherRowCols)
{
    OStringBuffer aBuf("<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><mtable>");
    for (size_t r = 0; r < nRows; ++r)
    {
        aBuf.append("<mtr>");
        const size_t nCols = (r == 0) ? nFirstRowCols : nOtherRowCols;
        for (size_t c = 0; c < nCols; ++c)
            aBuf.append("<mtd><mn>1</mn></mtd>");
        aBuf.append("</mtr>");
    }
    aBuf.append("</mtable></math>");
    return aBuf.makeStringAndClear();
}
}

class Test : public UnoApiTest
{
public:
    Test()
        : UnoApiTest(u"starmath/qa/extras/data/"_ustr)
    {
    }

    void testColor();
    void testSimple();
    void testNsPrefixMath();
    void testMaction();
    void testMspace();
    void testMspaceUnitless();
    void testTableShortFirstRow();
    void testTableShortMiddleRow();
    void testTableShortLastRow();
    void testTableEmptyRow();
    void testtdf99556();
    void testTdf103430();
    void testTdf103500();
    void testTdf137008();
    void testTdf151842();
    void testMathmlEntities();
    void testMaj();
    void testHadd();
    void testRejectLossy();
    void testRejectLossyTableCellLimit();
    void testTokenMathsizeKeepsGroupSize();

    // Loads a MathML fixture and returns its formula document.
    SmDocShell* loadDocShell(std::u16string_view rFile);

    CPPUNIT_TEST_SUITE(Test);
    CPPUNIT_TEST(testColor);
    CPPUNIT_TEST(testSimple);
    CPPUNIT_TEST(testNsPrefixMath);
    CPPUNIT_TEST(testMaction);
    CPPUNIT_TEST(testMspace);
    CPPUNIT_TEST(testMspaceUnitless);
    CPPUNIT_TEST(testTableShortFirstRow);
    CPPUNIT_TEST(testTableShortMiddleRow);
    CPPUNIT_TEST(testTableShortLastRow);
    CPPUNIT_TEST(testTableEmptyRow);
    CPPUNIT_TEST(testtdf99556);
    CPPUNIT_TEST(testTdf103430);
    CPPUNIT_TEST(testTdf103500);
    CPPUNIT_TEST(testTdf137008);
    CPPUNIT_TEST(testTdf151842);
    CPPUNIT_TEST(testMathmlEntities);
    CPPUNIT_TEST(testMaj);
    CPPUNIT_TEST(testHadd);
    CPPUNIT_TEST(testRejectLossy);
    CPPUNIT_TEST(testRejectLossyTableCellLimit);
    CPPUNIT_TEST(testTokenMathsizeKeepsGroupSize);
    CPPUNIT_TEST_SUITE_END();
};

SmDocShell* Test::loadDocShell(std::u16string_view rFile)
{
    loadFromFile(rFile);
    SfxBaseModel* pModel = dynamic_cast<SfxBaseModel*>(mxComponent.get());
    CPPUNIT_ASSERT(pModel);
    SmDocShell* pDocShell = static_cast<SmDocShell*>(pModel->GetObjectShell());
    CPPUNIT_ASSERT(pDocShell);
    return pDocShell;
}

void Test::testColor()
{
    SmDocShell* pDocShell = loadDocShell(u"color.mml");
    CPPUNIT_ASSERT_EQUAL(u"{ color black b"
                         " color white w"
                         " color red r"
                         " color green g"
                         " color blue b"
                         " color yellow y"
                         " color silver s"
                         " color gray g"
                         " color maroon m"
                         " color purple p"
                         " color lime l"
                         " color olive o"
                         " color navy n"
                         " color teal t"
                         " color aqua a"
                         " color fuchsia f"
                         " color crimson c"
                         " color dvip apricot"
                         " a color yellow y"
                         " color rgb 220 20 61 x }"_ustr,
                         pDocShell->GetText());
}

void Test::testSimple()
{
    SmDocShell* pDocShell = loadDocShell(u"simple.mml");
    CPPUNIT_ASSERT_EQUAL_MESSAGE("loaded text", u"left ( { a + b } right ) ^ 2"_ustr,
                                 pDocShell->GetText());
}

void Test::testNsPrefixMath()
{
    SmDocShell* pDocShell = loadDocShell(u"ns-prefix-math.mml");
    CPPUNIT_ASSERT_EQUAL_MESSAGE("loaded text", u"left ( { a + b } right ) ^ 2"_ustr,
                                 pDocShell->GetText());
}

void Test::testMaction()
{
    SmDocShell* pDocShell = loadDocShell(u"maction.mml");
    CPPUNIT_ASSERT_EQUAL_MESSAGE("loaded text", u"matrix{ 1 ## 2 ## 3 }"_ustr,
                                 pDocShell->GetText());
}

void Test::testMspace()
{
    SmDocShell* pDocShell = loadDocShell(u"mspace.mml");
    CPPUNIT_ASSERT_EQUAL(u"{ a b ~ c ~~``` d }"_ustr, pDocShell->GetText());
}

void Test::testtdf99556()
{
    SmDocShell* pDocShell = loadDocShell(u"tdf99556-1.mml");
    CPPUNIT_ASSERT_EQUAL_MESSAGE("loaded text", u"sqrt { }"_ustr, pDocShell->GetText());
}

void Test::testTdf103430()
{
    SmDocShell* pDocShell = loadDocShell(u"tdf103430.mml");
    CPPUNIT_ASSERT_EQUAL(u"{ frac { { nitalic d ^ 2 nitalic color blue y } } { { color dvip "
                         "apricot nitalic d font sans bold italic color red x } } }"_ustr,
                         pDocShell->GetText());
}

void Test::testTdf103500()
{
    SmDocShell* pDocShell = loadDocShell(u"tdf103500.mml");
    CPPUNIT_ASSERT_EQUAL(u"{ { int csup b csub a { { frac { 1 } { x } } ` nitalic d x } } = { "
                         "intd csup b csub a { { frac { 1 } { y } } ` nitalic d y } } }"_ustr,
                         pDocShell->GetText());
}

void Test::testTdf137008()
{
    // Without the fix in place, this test would have crashed
    SmDocShell* pDocShell = loadDocShell(u"tdf137008.mml");
    CPPUNIT_ASSERT_EQUAL(u"matrix{ { } ## { } }"_ustr, pDocShell->GetText());
}

void Test::testTdf151842()
{
    // Without the fix in place, this test would have crashed
    SmDocShell* pDocShell = loadDocShell(u"tdf151842.odf");
    CPPUNIT_ASSERT_EQUAL(u"test"_ustr, pDocShell->GetText());
    SmFormat aFormat = pDocShell->GetFormat();

    // Without the fix in place, this test would have failed with
    // - Expected: 2400
    // - Actual  : 423
    CPPUNIT_ASSERT_EQUAL(tools::Long(2400), aFormat.GetBaseSize().Height());
}

void Test::testMathmlEntities()
{
    SmDocShell* pDocShell = loadDocShell(u"mthmlentities.mml");
    CPPUNIT_ASSERT_EQUAL(u"{ \u03C3 \u221E \u221E \u03C3 }"_ustr, pDocShell->GetText());
}

void Test::testMaj()
{
    SmDocShell* pDocShell = loadDocShell(u"maj.mml");
    CPPUNIT_ASSERT_EQUAL(u"{ maj csup \u0661 csub { nitalic \U0001EE0A = \u0660 } { frac "
                         u"{ \u0661 } { nitalic \U0001EE0A } } }"_ustr,
                         pDocShell->GetText());
}

void Test::testHadd()
{
    SmDocShell* pDocShell = loadDocShell(u"hadd.mml");
    CPPUNIT_ASSERT_EQUAL(u"{ nitalic \U0001EEF1 csup nitalic \U0001EE4E csub nitalic "
                         u"\U0001EE4E nitalic \U0001EE4E }"_ustr,
                         pDocShell->GetText());
}

// Unitless and percentage mspace widths are ignored; an em width still becomes a blank.
void Test::testMspaceUnitless()
{
    SmDocShell* pDocShell = loadDocShell(u"mspace-unitless.mml");
    CPPUNIT_ASSERT_EQUAL(u"{ a b c ~ d }"_ustr, pDocShell->GetText());
}

// A short first row in a MathML table should pad its missing cells to keep later rows aligned.
void Test::testTableShortFirstRow()
{
    SmDocShell* pDocShell = loadDocShell(u"table-short-first-row.mml");
    CPPUNIT_ASSERT_EQUAL(u"matrix{ 1 # { } ## 2 # 3 }"_ustr, pDocShell->GetText());
}

// A short middle row in a MathML table should pad all missing cells to keep later rows aligned.
void Test::testTableShortMiddleRow()
{
    SmDocShell* pDocShell = loadDocShell(u"table-short-middle-row.mml");
    CPPUNIT_ASSERT_EQUAL(u"matrix{ 1 # 2 # 3 ## 4 # { } # { } ## 5 # 6 # 7 }"_ustr,
                         pDocShell->GetText());
}

// A short last row in a MathML table should pad its missing trailing cell with an empty group.
void Test::testTableShortLastRow()
{
    SmDocShell* pDocShell = loadDocShell(u"table-short-last-row.mml");
    CPPUNIT_ASSERT_EQUAL(u"matrix{ 1 # 2 ## 3 # { } }"_ustr, pDocShell->GetText());
}

// An empty row in a wider MathML table should expand to empty cells across every column.
void Test::testTableEmptyRow()
{
    SmDocShell* pDocShell = loadDocShell(u"table-empty-row.mml");
    CPPUNIT_ASSERT_EQUAL(u"matrix{ 1 # 2 ## { } # { } }"_ustr, pDocShell->GetText());
}

// Strict MathML import should reject formulas that lose content or fail to re-parse, while
// default import without FilterOptions should still load every rejected row.
void Test::testRejectLossy()
{
    struct StrictMathMLCase
    {
        const char* pName;
        std::string_view sMathML;
        bool bExpectAccept;
        OUString sExpectedText;
    };

    const StrictMathMLCase aCases[] = {
        // Accepted formulas
        { "normal fraction and power",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mfrac><msup><mi>a</mi><mn>2</mn></msup><mi>b</mi></mfrac></math>",
          true, u"{ frac { a ^ 2 } { b } }"_ustr },
        { "function name in mi",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><mi>sin</mi><mi>x</mi></mrow></math>",
          true, u"{ nitalic sin x }"_ustr },
        { "mfenced open bracket",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mfenced open=\"[\"><mi>x</mi></mfenced></math>",
          true, u"left [ x right )"_ustr },
        { "paired stretchy operators",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><mo stretchy=\"true\">(</mo><mi>x</mi><mo stretchy=\"true\">)</mo></mrow>"
          "</math>",
          true, u"left ( x right )"_ustr },
        { "redeclared MathML namespace",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mi xmlns=\"http://www.w3.org/1998/Math/MathML\">x</mi></math>",
          true, u"x"_ustr },
        { "mover with unknown attribute",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mover data-x=\"1\"><mi>x</mi><mi>y</mi></mover></math>",
          true, u"x csup y"_ustr },
        { "non-BMP operator",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><mo>&#x1EEF0;</mo><mi>x</mi></mrow></math>",
          true, u"{ maj x }"_ustr },
        { "prefixed MathML root",
          "<m:math xmlns:m=\"http://www.w3.org/1998/Math/MathML\">"
          "<m:mrow><m:mi>a</m:mi><m:mo>+</m:mo><m:mi>b</m:mi></m:mrow></m:math>",
          true, u"{ a + b }"_ustr },
        { "alphanumeric identifier x1",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><mi>x1</mi></math>", true,
          u"nitalic x1"_ustr },
        { "mfenced empty close",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mfenced open=\"{\" close=\"\"><mi>x</mi></mfenced></math>",
          true, u"left lbrace x right none"_ustr },
        { "StarMath-annotated accent",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><semantics>"
          "<mover accent=\"true\"><mi>a</mi><mo stretchy=\"false\">^</mo></mover>"
          "<annotation encoding=\"StarMath 5.0\">hat a</annotation></semantics></math>",
          true, u"hat a"_ustr },
        { "semantics with annotation-xml",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><semantics>"
          "<mrow><mi>a</mi><mo>+</mo><mi>b</mi></mrow>"
          "<annotation-xml encoding=\"MathML-Content\">"
          "<apply><plus/><ci>a</ci><ci>b</ci></apply></annotation-xml></semantics></math>",
          true, u"{ a + b }"_ustr },
        { "bevelled fraction",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mfrac bevelled=\"true\"><mi>a</mi><mi>b</mi></mfrac></math>",
          true, u"{ frac { a } { b } }"_ustr },
        { "ASCII minus operator",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><mi>a</mi><mo>-</mo><mi>b</mi></mrow></math>",
          true, u"{ a - b }"_ustr },
        { "fenced infix vertical bar",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><mrow>"
          "<mo stretchy=\"true\">(</mo><mo fence=\"true\" form=\"infix\">|</mo>"
          "<mo stretchy=\"true\">)</mo></mrow></math>",
          true, u"left ( mline right )"_ustr },
        { "mtd default unit spans",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><mtable><mtr>"
          "<mtd rowspan=\"1\" columnspan=\"1\"><mn>1</mn></mtd></mtr></mtable></math>",
          true, u"matrix{ 1 }"_ustr },
        { "mspace linebreak auto",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><mi>a</mi><mspace linebreak=\"auto\"/><mi>b</mi></mrow></math>",
          true, u"{ a b }"_ustr },

        { "mi bold-italic mathvariant",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mi mathvariant=\"bold-italic\">v</mi></math>",
          true, u"bold italic v"_ustr },
        { "mn normal mathvariant",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mn mathvariant=\"normal\">1</mn></math>",
          true, u"1"_ustr },
        { "mtext normal mathvariant",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mtext mathvariant=\"normal\">a</mtext></math>",
          true, u"\"a\""_ustr },
        { "StarMath annotation before a lossy tree",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><semantics>"
          "<annotation encoding=\"StarMath 5.0\">hat a</annotation>"
          "<mover accent=\"true\"><mi>a</mi><mo stretchy=\"false\">^</mo></mover>"
          "</semantics></math>",
          true, u"hat a"_ustr },
        { "function name above a subscript",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<msubsup><mi>T</mi><mi>i</mi><mi>max</mi></msubsup></math>",
          true, u"T ^ { nitalic max } _ i"_ustr },
        { "square root as a script base",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<msup><msqrt><mi>x</mi></msqrt><mn>2</mn></msup></math>",
          true, u"{ sqrt x } ^ 2"_ustr },
        { "indexed root as a script base",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<msub><mroot><mi>x</mi><mn>3</mn></mroot><mn>2</mn></msub></math>",
          true, u"{ nroot 3 x } _ 2"_ustr },
        { "square root as an underscript base",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<munder><msqrt><mi>x</mi></msqrt><mi>k</mi></munder></math>",
          true, u"{ sqrt x } csub k"_ustr },
        { "bare subscript in a superscript",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<msup><mi>e</mi><msub><mi>x</mi><mn>1</mn></msub></msup></math>",
          true, u"e ^ { x _ 1 }"_ustr },
        { "grouped subscript in a superscript",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<msup><mi>e</mi><mrow><msub><mi>x</mi><mn>1</mn></msub></mrow></msup></math>",
          true, u"e ^ { x _ 1 }"_ustr },
        { "square root above a subscript",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<msubsup><mi>x</mi><mi>k</mi><msqrt><mi>y</mi></msqrt></msubsup></math>",
          true, u"x ^ { sqrt y } _ k"_ustr },
        { "empty superscript before another term",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><msup><mi>x</mi><mi/></msup><mi>y</mi></mrow></math>",
          true, u"{ x ^ { nitalic { } } y }"_ustr },
        { "zero-width superscript before another term",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><msup><mi>x</mi><mspace width=\"0em\"/></msup><mi>y</mi></mrow></math>",
          true, u"{ x ^ { } y }"_ustr },
        { "empty root before another term",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><msqrt><mi/></msqrt><mi>y</mi></mrow></math>",
          true, u"{ sqrt { nitalic { } } y }"_ustr },
        { "number with two dots in a root",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<msqrt><mn>1.2.3</mn></msqrt></math>",
          true, u"sqrt { 1.2.3 }"_ustr },
        { "phantom as a script base",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<msup><mphantom><mi>x</mi></mphantom><mi>n</mi></msup></math>",
          true, u"{ phantom x } ^ n"_ustr },
        { "sum with limits",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><munder><mo>&#x2211;</mo><mi>i</mi></munder><mi>x</mi></mrow></math>",
          true, u"{ sum csub i x }"_ustr },
        { "sum with nested lower and upper limits",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><mover><munder><mo>&#x2211;</mo><mi>i</mi></munder><mi>n</mi></mover>"
          "<mi>x</mi></mrow></math>",
          true, u"{ sum csub i csup n x }"_ustr },
        { "sum with grouped nested limits",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><msup><mrow><msub><mrow><mo>&#x2211;</mo></mrow><mi>i</mi></msub></mrow>"
          "<mi>n</mi></msup><mi>x</mi></mrow></math>",
          true, u"{ sum _ i ^ n x }"_ustr },
        { "relation with nested scripts",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><mi>a</mi><mover><munder><mo>=</mo><mi>i</mi></munder><mi>n</mi></mover>"
          "<mi>b</mi></mrow></math>",
          true, u"{ a = csub i csup n b }"_ustr },
        { "closing bracket with nested scripts",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><mo>(</mo><mi>a</mi><msup><msub><mo>)</mo><mn>1</mn></msub><mn>2</mn></msup>"
          "</mrow></math>",
          true, u"{ ( a ) _ 1 ^ 2 }"_ustr },
        { "arrow with nested limits",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><mi>a</mi><mover><munder><mo>&#x2192;</mo><mi>i</mi></munder><mi>n</mi></mover>"
          "<mi>b</mi></mrow></math>",
          true, u"{ a { toward csub i } csup n b }"_ustr },
        { "factorial with nested superscripts",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><mi>n</mi><msup><msup><mo>!</mo><mn>2</mn></msup><mn>3</mn></msup></mrow></math>",
          true, u"{ n { ! ^ 2 } ^ 3 }"_ustr },
        { "root with nested limits",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mover><munder><msqrt><mi>x</mi></msqrt><mi>i</mi></munder><mi>n</mi></mover></math>",
          true, u"{ { sqrt x } csub i } csup n"_ustr },
        { "upright script base",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<msub><mi>max</mi><mi>x</mi></msub></math>",
          true, u"{ nitalic max } _ x"_ustr },
        { "bold script base",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<msup><mi mathvariant=\"bold-italic\">v</mi><mi>n</mi></msup></math>",
          true, u"{ bold italic v } ^ n"_ustr },
        { "colored script base",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<msup><mstyle mathcolor=\"red\"><mi>x</mi></mstyle><mi>n</mi></msup></math>",
          true, u"{ color red x } ^ n"_ustr },
        { "angle bracket alias",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><mo stretchy=\"true\">&#x2329;</mo><mi>x</mi><mo stretchy=\"true\">"
          "&#x232A;</mo></mrow></math>",
          true, u"left langle x right rangle"_ustr },
        { "mn mathsize",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mn mathsize=\"150%\">1</mn></math>",
          true, u"1"_ustr },
        { "mtext mathsize",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mtext mathsize=\"150%\">a</mtext></math>",
          true, u"\"a\""_ustr },

        // Error cases: unknown, misplaced, and foreign-namespace elements
        { "unknown element",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><mi>a</mi><boguselem/><mi>b</mi></mrow></math>",
          false, u""_ustr },
        { "undeclared prefix on child",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><mi>a</mi><foo:mi>b</foo:mi></mrow></math>",
          false, u""_ustr },
        { "nested foreign xmlns",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><mi>a</mi><mi xmlns=\"http://example.com\">b</mi></mrow></math>",
          false, u""_ustr },
        { "wrong root namespace",
          "<math xmlns=\"urn:oasis:names:tc:opendocument:xmlns:text:1.0\"/>", false, u""_ustr },
        { "misplaced element in mrow",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><mi>a</mi><mtd><mi>b</mi></mtd></mrow></math>",
          false, u""_ustr },
        { "element inside token",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><mi>a<mn>1</mn></mi></math>",
          false, u""_ustr },
        { "text outside token",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><mrow><mi>a</mi>extra</mrow></math>",
          false, u""_ustr },
        { "StarMath annotation beside other content",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><semantics><mi>a</mi>"
          "<annotation encoding=\"StarMath 5.0\">a</annotation></semantics><mi>b</mi></math>",
          false, u""_ustr },
        { "nested and root StarMath annotations",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><semantics>"
          "<mrow><mi>y</mi><mo>=</mo><semantics><mi>x</mi>"
          "<annotation encoding=\"StarMath 5.0\">x</annotation></semantics></mrow>"
          "<annotation encoding=\"StarMath 5.0\">y = x</annotation></semantics></math>",
          false, u""_ustr },
        { "two root StarMath annotations",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><semantics><mi>a</mi>"
          "<annotation encoding=\"StarMath 5.0\">a</annotation>"
          "<annotation encoding=\"StarMath 5.0\">a</annotation></semantics></math>",
          false, u""_ustr },
        { "root StarMath annotation before a nested one",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><semantics>"
          "<annotation encoding=\"StarMath 5.0\">hat a</annotation>"
          "<mrow><semantics><mi>x</mi><annotation encoding=\"StarMath 5.0\">x</annotation>"
          "</semantics></mrow></semantics></math>",
          false, u""_ustr },
        { "element inside root StarMath annotation",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><semantics><mi>a</mi>"
          "<annotation encoding=\"StarMath 5.0\">a <mi>b</mi> c</annotation></semantics></math>",
          false, u""_ustr },
        { "StarMath annotation inside mrow",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><mrow><mi>y</mi><mo>=</mo>"
          "<semantics><mi>x</mi><annotation encoding=\"StarMath 5.0\">x</annotation></semantics>"
          "</mrow></math>",
          false, u""_ustr },

        // Error cases: unsupported attributes and constructs
        { "mover accent",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mover accent=\"true\"><mi>x</mi><mo>&#xaf;</mo></mover></math>",
          false, u""_ustr },
        { "munder accent",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<munder accentunder=\"true\"><mi>x</mi><mo>_</mo></munder></math>",
          false, u""_ustr },
        { "mfenced unknown open",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mfenced open=\"?\"><mi>x</mi></mfenced></math>",
          false, u""_ustr },
        { "mfenced multichar open",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mfenced open=\"((\"><mi>x</mi></mfenced></math>",
          false, u""_ustr },
        { "mfenced multiple children",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mfenced><mi>x</mi><mi>y</mi></mfenced></math>",
          false, u""_ustr },
        { "mfrac linethickness zero",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mfrac linethickness=\"0\"><mi>n</mi><mi>k</mi></mfrac></math>",
          false, u""_ustr },
        { "stretchy one-sided",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><mo stretchy=\"true\">(</mo><mi>x</mi></mrow></math>",
          false, u""_ustr },
        { "stretchy alone",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><mo stretchy=\"true\">(</mo></mrow></math>",
          false, u""_ustr },
        { "menclose",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<menclose notation=\"box\"><mi>x</mi></menclose></math>",
          false, u""_ustr },
        { "merror",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><mi>a</mi><merror><mi>b</mi></merror></mrow></math>",
          false, u""_ustr },
        { "non-row child of mtable",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><mtable><mi>a</mi></mtable></math>",
          false, u""_ustr },
        { "mtd directly in mtable",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mtable><mtd><mi>a</mi><mi>b</mi></mtd></mtable></math>",
          false, u""_ustr },
        { "several children under math",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><mi>a</mi><mi>b</mi></math>", false,
          u""_ustr },
        { "double-struck mathvariant",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mi mathvariant=\"double-struck\">R</mi></math>",
          false, u""_ustr },
        { "bold-fraktur mathvariant",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mi mathvariant=\"bold-fraktur\">g</mi></math>",
          false, u""_ustr },
        { "maction selection out of range",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<maction selection=\"5\"><mi>a</mi><mi>b</mi></maction></math>",
          false, u""_ustr },
        { "maction selection non-positive",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<maction selection=\"0\"><mi>a</mi><mi>b</mi></maction></math>",
          false, u""_ustr },
        { "duplicate mprescripts",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><mmultiscripts>"
          "<mi>x</mi><mprescripts/><mn>1</mn><mn>2</mn><mprescripts/><mn>3</mn><mn>4</mn>"
          "</mmultiscripts></math>",
          false, u""_ustr },
        { "mspace linebreak newline",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><mi>a</mi><mspace linebreak=\"newline\"/><mi>b</mi></mrow></math>",
          false, u""_ustr },
        { "mtd rowspan",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><mtable><mtr>"
          "<mtd rowspan=\"2\"><mn>1</mn></mtd></mtr></mtable></math>",
          false, u""_ustr },

        // Error cases: wrong child counts and empty constructs
        { "msub wrong child count",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><msub><mi>x</mi></msub></math>",
          false, u""_ustr },
        { "msubsup wrong child count",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><msubsup><mi>x</mi><mn>1</mn></msubsup></mrow></math>",
          false, u""_ustr },
        { "mfrac wrong child count",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><mfrac><mi>x</mi></mfrac></math>",
          false, u""_ustr },
        { "mroot wrong child count",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><mroot><mi>x</mi></mroot></math>",
          false, u""_ustr },
        { "mmultiscripts no base",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><mi>a</mi><mmultiscripts/></mrow></math>",
          false, u""_ustr },
        { "mmultiscripts odd scripts",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mmultiscripts><mi>x</mi><mn>1</mn></mmultiscripts></math>",
          false, u""_ustr },
        { "empty maction",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><mi>a</mi><maction/></mrow></math>",
          false, u""_ustr },

        // Error cases: token text interpreted as syntax or truncated
        { "keyword in mi",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><mi>a</mi><mi>div</mi><mi>b</mi></mrow></math>",
          false, u""_ustr },
        { "operator char in mi",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><mi>a_b</mi></math>", false,
          u""_ustr },
        { "operator char in mn",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><mn>1_2</mn></math>", false,
          u""_ustr },
        { "multi-character mo",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><mi>a</mi><mo>==</mo><mi>b</mi></mrow></math>",
          false, u""_ustr },
        { "plus operator in mi",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><mi>a+b</mi></math>", false,
          u""_ustr },
        { "arrow digraph in mi",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><mi>a-&gt;b</mi></math>", false,
          u""_ustr },
        { "relation digraph in mi",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><mi>a&lt;=b</mi></math>", false,
          u""_ustr },
        { "case-folded function name in mi",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><mi>Sin</mi></math>", false,
          u""_ustr },
        { "operator keyword lim in mi",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><mi>lim</mi><mi>x</mi></mrow></math>",
          false, u""_ustr },
        { "letters in mn",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><mn>abc</mn></math>", false,
          u""_ustr },
        { "negative number in mn",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><mn>-5</mn></math>", false,
          u""_ustr },
        { "scientific notation in mn",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><mn>1e-3</mn></math>", false,
          u""_ustr },
        { "string literal ms",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><ms>hello</ms></math>", false,
          u""_ustr },
        { "mtext with double quote",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mtext>say &quot;hi&quot;</mtext></math>",
          false, u""_ustr },
        { "caret operator in mo",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><mi>a</mi><mo>^</mo><mi>b</mi></mrow></math>",
          false, u""_ustr },
        { "fenced infix slash",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><mrow>"
          "<mo stretchy=\"true\">(</mo><mo fence=\"true\" form=\"infix\">/</mo>"
          "<mo stretchy=\"true\">)</mo></mrow></math>",
          false, u""_ustr },

        // Error cases: operators that change their symbol or take the next term
        { "operator as a superscript before another term",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><msup><mi>x</mi><mo>+</mo></msup><mi>y</mi></mrow></math>",
          false, u""_ustr },
        { "phantom operator before another term",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><mi>x</mi><mphantom><mo>+</mo></mphantom><mi>y</mi></mrow></math>",
          false, u""_ustr },
        { "congruent operator",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><mi>a</mi><mo>&#x2245;</mo><mi>b</mi></mrow></math>",
          false, u""_ustr },
        { "bullet operator",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><mi>a</mi><mo>&#x2022;</mo><mi>b</mi></mrow></math>",
          false, u""_ustr },

        // Error cases: re-parse errors
        { "parse error vertical bars",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><mo>|</mo><mi>x</mi><mo>|</mo></mrow></math>",
          false, u""_ustr },
        { "parse error superscript star",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<msup><mi>x</mi><mo>*</mo></msup></math>",
          false, u""_ustr },
        { "parse error half-open interval",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><mo>[</mo><mn>0</mn><mo>,</mo><mn>1</mn><mo>)</mo></mrow></math>",
          false, u""_ustr },
        { "mstyle double-struck mathvariant",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mstyle mathvariant=\"double-struck\"><mi>R</mi></mstyle></math>",
          false, u""_ustr },
        { "mstyle normal mathvariant",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mstyle mathvariant=\"normal\"><mi>x</mi></mstyle></math>",
          false, u""_ustr },
        { "mstyle italic mathvariant",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mstyle mathvariant=\"italic\"><mi>sin</mi></mstyle></math>",
          false, u""_ustr },
        { "mn italic mathvariant",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mn mathvariant=\"italic\">1</mn></math>",
          false, u""_ustr },
        { "mtext italic mathvariant",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mtext mathvariant=\"italic\">a</mtext></math>",
          false, u""_ustr },
        { "mn bold mathvariant",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><mn mathvariant=\"bold\">1</mn></math>",
          false, u""_ustr },
        { "mi bold mathvariant",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><mi mathvariant=\"bold\">v</mi></math>",
          false, u""_ustr },
        { "mi fontstyle normal",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><mi fontstyle=\"normal\">x</mi></math>",
          false, u""_ustr },
        { "multi-character mi bold mathvariant",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mi mathvariant=\"bold\">ab</mi></math>",
          false, u""_ustr },
        { "multi-character mi fontstyle italic",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mi fontstyle=\"italic\">ab</mi></math>",
          false, u""_ustr },
        { "whitespace-only StarMath annotation",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><semantics>"
          "<mrow><mi>a</mi><mo>+</mo><mi>b</mi></mrow>"
          "<annotation encoding=\"StarMath 5.0\">  </annotation></semantics></math>",
          false, u""_ustr },
        { "mo linebreak newline",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
          "<mrow><mi>a</mi><mo linebreak=\"newline\">+</mo><mi>b</mi></mrow></math>",
          false, u""_ustr },
        { "parse error in StarMath annotation",
          "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><semantics><mi>a</mi>"
          "<annotation encoding=\"StarMath 5.0\">a +</annotation></semantics></math>",
          false, u""_ustr },
    };

    for (const StrictMathMLCase& rCase : aCases)
    {
        const std::optional<OUString> oStrict = loadMathML(rCase.sMathML, true);
        if (rCase.bExpectAccept)
        {
            CPPUNIT_ASSERT_MESSAGE(rCase.pName, oStrict.has_value());
            CPPUNIT_ASSERT_EQUAL_MESSAGE(rCase.pName, rCase.sExpectedText, *oStrict);
        }
        else
        {
            CPPUNIT_ASSERT_MESSAGE(rCase.pName, !oStrict.has_value());
            const std::optional<OUString> oDefault = loadMathML(rCase.sMathML, false);
            CPPUNIT_ASSERT_MESSAGE(rCase.pName, oDefault.has_value());
        }
    }

    // An unsupported StarMath version should fail the load and leave no formula behind.
    CPPUNIT_ASSERT_MESSAGE(
        "unsupported StarMath version",
        !loadMathML("<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><semantics><mi>a</mi>"
                    "<annotation encoding=\"StarMath 6\">a</annotation></semantics></math>",
                    true)
             .has_value());

    // RejectLossy should also work as one token in a comma-separated FilterOptions list.
    CPPUNIT_ASSERT_MESSAGE(
        "comma-separated FilterOptions",
        !loadMathML("<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><boguselem/></math>", true,
                    u"Other, RejectLossy"_ustr)
             .has_value());

    // FilterOptions without RejectLossy should load a lossy formula as before.
    CPPUNIT_ASSERT_MESSAGE(
        "FilterOptions without RejectLossy",
        loadMathML("<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><boguselem/></math>", true,
                   u"Other"_ustr)
            .has_value());

    // Default import should write no grouping braces around scripts.
    const std::optional<OUString> oDefaultScripts
        = loadMathML("<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
                     "<msubsup><mi>T</mi><mi>i</mi><mi>max</mi></msubsup></math>",
                     false);
    CPPUNIT_ASSERT(oDefaultScripts.has_value());
    CPPUNIT_ASSERT_EQUAL_MESSAGE("scripts in default mode", u"T ^ nitalic max _ i"_ustr,
                                 *oDefaultScripts);

    // Default import should not take presentation <annotation-xml> content into the formula.
    const std::optional<OUString> oAnnotationXml = loadMathML(
        "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><semantics><mi>a</mi>"
        "<annotation-xml encoding=\"application/mathml-presentation+xml\"><mi>b</mi>"
        "</annotation-xml></semantics></math>",
        false);
    CPPUNIT_ASSERT(oAnnotationXml.has_value());
    CPPUNIT_ASSERT_EQUAL_MESSAGE("presentation annotation-xml in default mode", u"a"_ustr,
                                 *oAnnotationXml);
}

// A mathsize attribute on a number or text inside a styled group should not change the group's
// size, in default or strict import.
void Test::testTokenMathsizeKeepsGroupSize()
{
    const std::optional<OUString> oPlain
        = loadMathML("<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
                     "<mstyle mathsize=\"150%\"><mn>1</mn><mtext>a</mtext></mstyle></math>",
                     false);
    CPPUNIT_ASSERT(oPlain.has_value());

    for (const bool bRejectLossy : { false, true })
    {
        const std::optional<OUString> oSizedNumber
            = loadMathML("<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
                         "<mstyle mathsize=\"150%\">"
                         "<mn mathsize=\"normal\">1</mn><mtext>a</mtext></mstyle></math>",
                         bRejectLossy);
        CPPUNIT_ASSERT(oSizedNumber.has_value());
        CPPUNIT_ASSERT_EQUAL(*oPlain, *oSizedNumber);

        const std::optional<OUString> oSizedText
            = loadMathML("<math xmlns=\"http://www.w3.org/1998/Math/MathML\">"
                         "<mstyle mathsize=\"150%\">"
                         "<mn>1</mn><mtext mathsize=\"normal\">a</mtext></mstyle></math>",
                         bRejectLossy);
        CPPUNIT_ASSERT(oSizedText.has_value());
        CPPUNIT_ASSERT_EQUAL(*oPlain, *oSizedText);
    }
}

// Strict MathML import should bound table grids at 10000 cells while default import still loads
// larger tables.
void Test::testRejectLossyTableCellLimit()
{
    const std::optional<OUString> oSingle = loadMathML(makeMathMLTable(1, 1, 1), true);
    CPPUNIT_ASSERT_MESSAGE("1 cell", oSingle.has_value());
    CPPUNIT_ASSERT_EQUAL_MESSAGE("1 cell", u"matrix{ 1 }"_ustr, *oSingle);

    const std::optional<OUString> oAtLimit = loadMathML(makeMathMLTable(1, 10000, 1), true);
    CPPUNIT_ASSERT_MESSAGE("10000 cells", oAtLimit.has_value());

    const OString aOverLimit = makeMathMLTable(1, 10001, 1);
    CPPUNIT_ASSERT_MESSAGE("10001 cells strict", !loadMathML(aOverLimit, true).has_value());
    CPPUNIT_ASSERT_MESSAGE("10001 cells default", loadMathML(aOverLimit, false).has_value());

    // A sparse table with 101 rows and one 100-cell row pads to 10100 cells.
    const OString aSparseOverLimit = makeMathMLTable(101, 100, 1);
    CPPUNIT_ASSERT_MESSAGE("101x100 sparse strict",
                           !loadMathML(aSparseOverLimit, true).has_value());
    CPPUNIT_ASSERT_MESSAGE("101x100 sparse default",
                           loadMathML(aSparseOverLimit, false).has_value());
}

CPPUNIT_TEST_SUITE_REGISTRATION(Test);

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
