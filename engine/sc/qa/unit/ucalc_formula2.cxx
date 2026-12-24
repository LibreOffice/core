/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "helper/qahelper.hxx"
#include <clipparam.hxx>
#include <compiler.hxx>
#include <tokenarray.hxx>
#include <scopetools.hxx>
#include <formulacell.hxx>
#include <global.hxx>
#include <docfunc.hxx>
#include <tokenstringcontext.hxx>
#include <tokenuno.hxx>
#include <dbdata.hxx>
#include <dbdocfun.hxx>
#include <scmatrix.hxx>
#include <docoptio.hxx>
#include <externalrefmgr.hxx>
#include <undomanager.hxx>
#include <broadcast.hxx>
#include <kahan.hxx>
#include <matrixdecomposition.hxx>
#include <stringutil.hxx>
#include <patattr.hxx>
#include <scitems.hxx>

#include <svl/broadcast.hxx>
#include <svl/intitem.hxx>
#include <svl/numformat.hxx>
#include <svl/zforlist.hxx>
#include <i18nlangtag/lang.h>
#include <sfx2/docfile.hxx>
#include <unotools/saveopt.hxx>
#include <unotools/syslocaleoptions.hxx>
#include <comphelper/scopeguard.hxx>
#include <com/sun/star/lang/XMultiServiceFactory.hpp>
#include <com/sun/star/sheet/FormulaLanguage.hpp>
#include <com/sun/star/sheet/FormulaMapGroup.hpp>
#include <com/sun/star/sheet/XFormulaOpCodeMapper.hpp>
#include <com/sun/star/table/CellAddress.hpp>

#include <cmath>
#include <memory>
#include <optional>
#include <functional>
#include <set>
#include <algorithm>
#include <tuple>
#include <vector>

using namespace formula;

namespace
{
ScRange getCachedRange(const ScExternalRefCache::TableTypeRef& pCacheTab)
{
    ScRange aRange;

    std::vector<SCROW> aRows;
    pCacheTab->getAllRows(aRows);
    bool bFirst = true;
    for (const SCROW nRow : aRows)
    {
        std::vector<SCCOL> aCols;
        pCacheTab->getAllCols(nRow, aCols);
        for (const SCCOL nCol : aCols)
        {
            if (bFirst)
            {
                aRange.aStart = ScAddress(nCol, nRow, 0);
                aRange.aEnd = aRange.aStart;
                bFirst = false;
            }
            else
            {
                if (nCol < aRange.aStart.Col())
                    aRange.aStart.SetCol(nCol);
                else if (aRange.aEnd.Col() < nCol)
                    aRange.aEnd.SetCol(nCol);

                if (nRow < aRange.aStart.Row())
                    aRange.aStart.SetRow(nRow);
                else if (aRange.aEnd.Row() < nRow)
                    aRange.aEnd.SetRow(nRow);
            }
        }
    }
    return aRange;
}

struct StrStrCheck
{
    const char* pVal;
    const char* pRes;
};

class ColumnTest
{
    ScDocument* m_pDoc;

    const SCROW m_nTotalRows;
    const SCROW m_nStart1;
    const SCROW m_nEnd1;
    const SCROW m_nStart2;
    const SCROW m_nEnd2;

public:
    ColumnTest(ScDocument* pDoc, SCROW nTotalRows, SCROW nStart1, SCROW nEnd1, SCROW nStart2,
               SCROW nEnd2)
        : m_pDoc(pDoc)
        , m_nTotalRows(nTotalRows)
        , m_nStart1(nStart1)
        , m_nEnd1(nEnd1)
        , m_nStart2(nStart2)
        , m_nEnd2(nEnd2)
    {
    }

    void operator()(SCCOL nColumn, const OUString& rFormula,
                    std::function<double(SCROW)> const& lExpected) const
    {
        ScDocument aClipDoc(SCDOCMODE_CLIP);
        ScMarkData aMark(m_pDoc->GetSheetLimits());

        ScAddress aPos(nColumn, m_nStart1, 0);
        m_pDoc->SetString(aPos, rFormula);
        ASSERT_DOUBLES_EQUAL(lExpected(m_nStart1), m_pDoc->GetValue(aPos));

        // Copy formula cell to clipboard.
        ScClipParam aClipParam(ScRange(aPos), false);
        aMark.SetMarkArea(ScRange(aPos));
        m_pDoc->CopyToClip(aClipParam, &aClipDoc, &aMark, false, false);

        // Paste it to first range.
        InsertDeleteFlags nFlags = InsertDeleteFlags::CONTENTS;
        ScRange aDestRange(nColumn, m_nStart1, 0, nColumn, m_nEnd1, 0);
        aMark.SetMarkArea(aDestRange);
        m_pDoc->CopyFromClip(aDestRange, aMark, nFlags, nullptr, &aClipDoc);

        // Paste it second range.
        aDestRange = ScRange(nColumn, m_nStart2, 0, nColumn, m_nEnd2, 0);
        aMark.SetMarkArea(aDestRange);
        m_pDoc->CopyFromClip(aDestRange, aMark, nFlags, nullptr, &aClipDoc);

        // Check the formula results for passed column.
        for (SCROW i = 0; i < m_nTotalRows; ++i)
        {
            if (!((m_nStart1 <= i && i <= m_nEnd1) || (m_nStart2 <= i && i <= m_nEnd2)))
                continue;
            double fExpected = lExpected(i);
            ASSERT_DOUBLES_EQUAL(fExpected, m_pDoc->GetValue(ScAddress(nColumn, i, 0)));
        }
    }
};

} //namespace

class TestFormula2 : public ScUcalcTestBase
{
protected:
    template <size_t DataSize, size_t FormulaSize, int Type>
    void runTestMATCH(ScDocument* pDoc, const char* aData[DataSize],
                      const StrStrCheck aChecks[FormulaSize]);
    template <size_t DataSize, size_t FormulaSize, int Type>
    void runTestHorizontalMATCH(ScDocument* pDoc, const char* aData[DataSize],
                                const StrStrCheck aChecks[FormulaSize]);
    void insertSortedLookupData(ScDocument* pDoc);

    void checkMalformedFormula(const ScAddress& rPosition, const OUString& rFormula,
                               FormulaGrammar::Grammar eGrammar,
                               std::optional<FormulaError> oExpectedError = std::nullopt)
    {
        const OString aMessage
            = OUStringToOString(rFormula, RTL_TEXTENCODING_UTF8)
              + " grammar=" + OString::number(static_cast<int>(eGrammar)) + " locale="
              + OUStringToOString(SvtSysLocaleOptions().GetLanguageTag().getBcp47(),
                                  RTL_TEXTENCODING_UTF8);
        OUString aFormula = rFormula;
        for (int nPass = 0; nPass < 2; ++nPass)
        {
            m_pDoc->SetFormula(rPosition, aFormula, eGrammar);
            if (oExpectedError)
                CPPUNIT_ASSERT_EQUAL_MESSAGE(aMessage.getStr(), *oExpectedError,
                                             m_pDoc->GetErrCode(rPosition));
            else
                CPPUNIT_ASSERT_MESSAGE(aMessage.getStr(),
                                       m_pDoc->GetErrCode(rPosition) != FormulaError::NONE);
            aFormula = m_pDoc->GetFormulaCell(rPosition)->GetFormula(eGrammar);
            CPPUNIT_ASSERT_EQUAL_MESSAGE(aMessage.getStr(), rFormula, aFormula);
        }
    }

    void testExtRefFuncT(ScDocument* pDoc, ScDocument& rExtDoc);
    void testExtRefFuncOFFSET(ScDocument* pDoc, ScDocument& rExtDoc);
    void testExtRefFuncVLOOKUP(ScDocument* pDoc, ScDocument& rExtDoc);
    void testExtRefImplicitIntersection(ScDocument* pDoc, ScDocument& rExtDoc);
    void testExtRefEmptySearch(ScDocument* pDoc, ScDocument& rExtDoc);
    void testExtRefConcat(ScDocument* pDoc, ScDocument& rExtDoc);
};

CPPUNIT_TEST_FIXTURE(TestFormula2, testNumericPairTraversal)
{
    ScMatrixRef x = new ScMatrix(3, 4, 0.0);
    ScMatrixRef y = new ScMatrix(3, 4, 0.0);
    for (SCSIZE i = 0; i < 12; ++i)
    {
        x->PutDouble(i + 1, i);
        y->PutDouble(100 + i, i);
    }
    auto& pool = m_pDoc->GetSharedStringPool();
    x->PutString(pool.intern(u"skip"_ustr), 1);
    y->PutEmpty(2);
    x->PutEmptyPath(0, 3);
    y->PutEmptyResultVector(1, 1, 0);
    x->PutBoolean(true, 1, 1);
    y->PutBoolean(false, 1, 1);
    x->PutString(pool.intern(u""_ustr), 6);
    x->PutError(FormulaError::DivisionByZero, 1, 3);
    y->PutError(FormulaError::NoValue, 2, 0);
    x->PutDouble(0.0, 9);
    x->PutDouble(-3.0, 10);

    std::vector<std::pair<double, double>> pairs;
    x->IterateNumericPairs(*y, [&](double a, double b) { pairs.emplace_back(a, b); });
    CPPUNIT_ASSERT_EQUAL(size_t(7), pairs.size());
    CPPUNIT_ASSERT_EQUAL(1.0, pairs[0].first);
    CPPUNIT_ASSERT_EQUAL(100.0, pairs[0].second);
    CPPUNIT_ASSERT_EQUAL(1.0, pairs[1].first);
    CPPUNIT_ASSERT_EQUAL(0.0, pairs[1].second);
    CPPUNIT_ASSERT_EQUAL(FormulaError::DivisionByZero, GetDoubleErrorValue(pairs[2].first));
    CPPUNIT_ASSERT_EQUAL(107.0, pairs[2].second);
    CPPUNIT_ASSERT_EQUAL(9.0, pairs[3].first);
    CPPUNIT_ASSERT_EQUAL(FormulaError::NoValue, GetDoubleErrorValue(pairs[3].second));
    CPPUNIT_ASSERT_EQUAL(0.0, pairs[4].first);
    CPPUNIT_ASSERT_EQUAL(109.0, pairs[4].second);
    CPPUNIT_ASSERT_EQUAL(-3.0, pairs[5].first);
    CPPUNIT_ASSERT_EQUAL(110.0, pairs[5].second);
    CPPUNIT_ASSERT_EQUAL(12.0, pairs[6].first);
    CPPUNIT_ASSERT_EQUAL(111.0, pairs[6].second);

    // Empty matrices must not attempt to initialize a storage position.
    x = new ScMatrix(0, 0);
    y = new ScMatrix(0, 0);
    x->IterateNumericPairs(*y, [](double, double) { CPPUNIT_FAIL("unexpected pair"); });
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncIF)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn auto calc on.

    m_pDoc->InsertTab(0, u"Formula"_ustr);

    m_pDoc->SetString(ScAddress(0, 0, 0), u"=IF(B1=2;\"two\";\"not two\")"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"not two"_ustr, m_pDoc->GetString(ScAddress(0, 0, 0)));
    m_pDoc->SetValue(ScAddress(1, 0, 0), 2.0);
    CPPUNIT_ASSERT_EQUAL(u"two"_ustr, m_pDoc->GetString(ScAddress(0, 0, 0)));
    m_pDoc->SetValue(ScAddress(1, 0, 0), 3.0);
    CPPUNIT_ASSERT_EQUAL(u"not two"_ustr, m_pDoc->GetString(ScAddress(0, 0, 0)));

    // Test nested IF in array/matrix if the nested IF condition is a scalar.
    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);
    m_pDoc->InsertMatrixFormula(0, 2, 1, 2, aMark, u"=IF({1;0};IF(1;23);42)"_ustr);
    // Results must be 23 and 42.
    CPPUNIT_ASSERT_EQUAL(23.0, m_pDoc->GetValue(ScAddress(0, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(42.0, m_pDoc->GetValue(ScAddress(1, 2, 0)));

    // Test nested IF in array/matrix if nested IF conditions are range
    // references, data in A5:C8, matrix formula in D4 so there is no
    // implicit intersection between formula and ranges.
    {
        std::vector<std::vector<const char*>> aData
            = { { "1", "1", "16" }, { "0", "1", "32" }, { "1", "0", "64" }, { "0", "0", "128" } };
        ScAddress aPos(0, 4, 0);
        ScRange aRange = insertRangeData(m_pDoc, aPos, aData);
        CPPUNIT_ASSERT_EQUAL(aPos, aRange.aStart);
    }
    m_pDoc->InsertMatrixFormula(3, 3, 3, 3, aMark, u"=SUM(IF(A5:A8;IF(B5:B8;C5:C8;0);0))"_ustr);
    // Result must be 16, only the first row matches all criteria.
    CPPUNIT_ASSERT_EQUAL(16.0, m_pDoc->GetValue(ScAddress(3, 3, 0)));

    // A11:B11
    // Test nested IF in array/matrix if the nested IF has no Else path.
    m_pDoc->InsertMatrixFormula(0, 10, 1, 10, aMark, u"=IF(IF({1;0};12);34;56)"_ustr);
    // Results must be 34 and 56.
    CPPUNIT_ASSERT_EQUAL(34.0, m_pDoc->GetValue(ScAddress(0, 10, 0)));
    CPPUNIT_ASSERT_EQUAL(56.0, m_pDoc->GetValue(ScAddress(1, 10, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncLAMBDA)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);

    m_pDoc->InsertTab(0, u"Formula"_ustr);

    // No parameters, constant body.
    m_pDoc->SetString(ScAddress(0, 0, 0), u"=LAMBDA(1)()"_ustr);
    CPPUNIT_ASSERT_EQUAL(1.0, m_pDoc->GetValue(ScAddress(0, 0, 0)));

    // One unused parameter, constant body.
    m_pDoc->SetString(ScAddress(0, 1, 0), u"=LAMBDA(a; 2)(1)"_ustr);
    CPPUNIT_ASSERT_EQUAL(2.0, m_pDoc->GetValue(ScAddress(0, 1, 0)));

    // Identity.
    m_pDoc->SetString(ScAddress(0, 2, 0), u"=LAMBDA(a; a)(3)"_ustr);
    CPPUNIT_ASSERT_EQUAL(3.0, m_pDoc->GetValue(ScAddress(0, 2, 0)));

    // One parameter, simple expression on it.
    m_pDoc->SetString(ScAddress(0, 3, 0), u"=LAMBDA(a; a * 2)(2)"_ustr);
    CPPUNIT_ASSERT_EQUAL(4.0, m_pDoc->GetValue(ScAddress(0, 3, 0)));

    // Two parameters, arithmetic.
    m_pDoc->SetString(ScAddress(0, 4, 0), u"=LAMBDA(x; y; x + y)(3; 4)"_ustr);
    CPPUNIT_ASSERT_EQUAL(7.0, m_pDoc->GetValue(ScAddress(0, 4, 0)));

    // Parameter used more than once.
    m_pDoc->SetString(ScAddress(0, 5, 0), u"=LAMBDA(a;a+a)(5)"_ustr);
    CPPUNIT_ASSERT_EQUAL(10.0, m_pDoc->GetValue(ScAddress(0, 5, 0)));

    // Operator precedence inside the body.
    m_pDoc->SetString(ScAddress(0, 6, 0), u"=LAMBDA(x; y; x * y + x)(3; 4)"_ustr);
    CPPUNIT_ASSERT_EQUAL(15.0, m_pDoc->GetValue(ScAddress(0, 6, 0)));

    // Identifiers are case insensitive.
    // TODO : should be automatically changed from a to A in
    // LAMBDA expression when submitting.
    m_pDoc->SetString(ScAddress(0, 7, 0), u"=LAMBDA(A; a * 2)(3)"_ustr);
    CPPUNIT_ASSERT_EQUAL(6.0, m_pDoc->GetValue(ScAddress(0, 7, 0)));

    // Function inside the body.
    m_pDoc->SetString(ScAddress(0, 8, 0), u"=LAMBDA(a; IF(a > 0; a; -a))(-5)"_ustr);
    CPPUNIT_ASSERT_EQUAL(5.0, m_pDoc->GetValue(ScAddress(0, 8, 0)));

    // Nested LAMBDA
    m_pDoc->SetString(ScAddress(0, 9, 0), u"=LAMBDA(x;LAMBDA(y; x + y)(10))(5)"_ustr);
    CPPUNIT_ASSERT_EQUAL(15.0, m_pDoc->GetValue(ScAddress(0, 9, 0)));

    // String argument flowing through identity body.
    m_pDoc->SetString(ScAddress(0, 10, 0), u"=LAMBDA(a;a & \"!\")(\"hi\")"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"hi!"_ustr, m_pDoc->GetString(ScAddress(0, 10, 0)));

    // Name precedence matches MSO.
    m_pDoc->SetString(ScAddress(0, 11, 0), u"=LAMBDA(SQRT; SQRT(SQRT))(4)"_ustr);
    CPPUNIT_ASSERT_EQUAL(2.0, m_pDoc->GetValue(ScAddress(0, 11, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testLambdaBoundedRecursion)
{
    // A lambda stored in a cell can call itself through a reference to that
    // cell. A recursion that terminates returns its computed value.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    // A1 adds n down to zero by recursing on itself: 5 + 4 + 3 + 2 + 1 + 0.
    m_pDoc->SetString(ScAddress(0, 0, 0), u"=LAMBDA(n; IF(n <= 0; 0; n + A1(n - 1)))"_ustr);
    m_pDoc->SetString(ScAddress(1, 0, 0), u"=A1(5)"_ustr);
    CPPUNIT_ASSERT_EQUAL(15.0, m_pDoc->GetValue(ScAddress(1, 0, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testLambdaRunawayRecursionIsCapped)
{
    // A lambda that always calls itself would recurse without bound. The
    // interpreter caps the nesting depth and returns error 514 once the limit
    // is reached.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->SetString(ScAddress(0, 0, 0), u"=LAMBDA(n; 1 + A1(n))"_ustr);
    m_pDoc->SetString(ScAddress(1, 0, 0), u"=A1(5)"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"Err:514"_ustr, m_pDoc->GetString(ScAddress(1, 0, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testConcatWithOmittedOptionalParameter)
{
    // Concatenating an omitted optional lambda parameter yields just the
    // provided operand. The missing value stands in for an empty string
    // rather than being read as a double.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->SetString(ScAddress(0, 0, 0), u"=LAMBDA(x; [y]; x & y)(\"a\")"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"a"_ustr, m_pDoc->GetString(ScAddress(0, 0, 0)));

    // A genuine boolean operand is still rendered as TRUE or FALSE.
    m_pDoc->SetString(ScAddress(0, 1, 0), u"=TRUE() & \"x\""_ustr);
    CPPUNIT_ASSERT_EQUAL(u"TRUEx"_ustr, m_pDoc->GetString(ScAddress(0, 1, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testLambdaReducingArgumentDoesNotSpill)
{
    // A lambda whose body aggregates a range argument reduces to a single value
    // even when entered as a spill-capable dynamic-array formula, the way an
    // imported one is.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->SetValue(ScAddress(0, 0, 0), 1.0);
    m_pDoc->SetValue(ScAddress(0, 1, 0), 2.0);
    m_pDoc->SetValue(ScAddress(0, 2, 0), 3.0);

    // A value just below the formula blocks a three-row spill, so a result that
    // is wrongly sized to the three-row argument surfaces as a spill error.
    m_pDoc->SetValue(ScAddress(2, 1, 0), 99.0);

    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);

    // The trailing flag makes this a spill-capable dynamic-array master, the
    // same kind an imported dynamic-array formula becomes.
    m_pDoc->InsertMatrixFormula(2, 0, 2, 0, aMark, u"=LAMBDA(r; SUM(r))(A1:A3)"_ustr, nullptr,
                                formula::FormulaGrammar::GRAM_DEFAULT, true);

    ScFormulaCell* pRangeCell = m_pDoc->GetFormulaCell(ScAddress(2, 0, 0));
    CPPUNIT_ASSERT(pRangeCell);

    // The whole range reaches the body, which sums it to one value.
    CPPUNIT_ASSERT_EQUAL_MESSAGE("the reduced lambda must not report a spill error",
                                 sal_Int32(FormulaError::NONE),
                                 sal_Int32(pRangeCell->GetErrCode()));
    CPPUNIT_ASSERT_EQUAL(6.0, m_pDoc->GetValue(ScAddress(2, 0, 0)));

    // The value below the formula is untouched, confirming nothing spilled over it.
    CPPUNIT_ASSERT_EQUAL(99.0, m_pDoc->GetValue(ScAddress(2, 1, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testLambdaOptionalParameterFromOOXML)
{
    // The OOXML format declares an optional lambda parameter with the _xlop.
    // prefix while the body still refers to it through _xlpm.. Both spellings
    // name the same parameter, so the body sees it and ISOMITTED reports
    // whether the caller left it out.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    // Called with no argument, so the optional parameter is left out.
    m_pDoc->SetFormula(ScAddress(0, 0, 0),
                       u"=_xlfn.LAMBDA(_xlop.x, IF(_xlfn.ISOMITTED(_xlpm.x), 12, 5))()"_ustr,
                       formula::FormulaGrammar::GRAM_OOXML);
    CPPUNIT_ASSERT_EQUAL(12.0, m_pDoc->GetValue(ScAddress(0, 0, 0)));

    // Called with an argument, so the parameter is present.
    m_pDoc->SetFormula(ScAddress(0, 1, 0),
                       u"=_xlfn.LAMBDA(_xlop.x, IF(_xlfn.ISOMITTED(_xlpm.x), 12, 5))(99)"_ustr,
                       formula::FormulaGrammar::GRAM_OOXML);
    CPPUNIT_ASSERT_EQUAL(5.0, m_pDoc->GetValue(ScAddress(0, 1, 0)));

    // Concatenating an omitted optional parameter yields just the other
    // operand. The missing operand stands in for an empty string.
    m_pDoc->SetFormula(ScAddress(0, 2, 0),
                       u"=_xlfn.LAMBDA(_xlpm.x, _xlop.y, _xlpm.x & _xlpm.y)(\"a\")"_ustr,
                       formula::FormulaGrammar::GRAM_OOXML);
    CPPUNIT_ASSERT_EQUAL(u"a"_ustr, m_pDoc->GetString(ScAddress(0, 2, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testLambdaBuiltInValueFromOOXML)
{
    // OOXML passes a built-in function as a value with the _xleta. prefix. The
    // lambda receives COUNT as a parameter and calls it on the array, so the
    // result is the count of the elements.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->SetFormula(
        ScAddress(0, 0, 0),
        u"=_xlfn.LAMBDA(_xlpm.f, _xlpm.n, _xlpm.f(_xlpm.n))(_xleta.COUNT, {1,2,3,4})"_ustr,
        formula::FormulaGrammar::GRAM_OOXML);
    CPPUNIT_ASSERT_EQUAL(4.0, m_pDoc->GetValue(ScAddress(0, 0, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testOOXMLFunctionWithoutPrefix)
{
    // Some producers write newer functions such as IFS without the _xlfn. prefix. Called as a
    // function, the bare name works like the prefixed one.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->SetFormula(ScAddress(0, 0, 0), u"=IFS(1>2,\"a\",2>1,\"b\")"_ustr,
                       formula::FormulaGrammar::GRAM_OOXML);
    CPPUNIT_ASSERT_EQUAL(u"b"_ustr, m_pDoc->GetString(ScAddress(0, 0, 0)));

    m_pDoc->SetFormula(ScAddress(0, 1, 0), u"=ifs(1>2,\"a\",2>1,\"b\")"_ustr,
                       formula::FormulaGrammar::GRAM_OOXML);
    CPPUNIT_ASSERT_EQUAL(u"b"_ustr, m_pDoc->GetString(ScAddress(0, 1, 0)));

    // A prefixed function with a special mapping keeps it when written bare.
    m_pDoc->SetFormula(ScAddress(0, 2, 0), u"=CEILING.MATH(-4.5)"_ustr,
                       formula::FormulaGrammar::GRAM_OOXML);
    CPPUNIT_ASSERT_EQUAL(-4.0, m_pDoc->GetValue(ScAddress(0, 2, 0)));

    // FILTER and SORT carry _xlfn._xlws. and resolve when written bare too.
    m_pDoc->SetFormula(ScAddress(2, 0, 0), u"=SORT({3;1;2})"_ustr,
                       formula::FormulaGrammar::GRAM_OOXML);
    CPPUNIT_ASSERT_EQUAL(1.0, m_pDoc->GetValue(ScAddress(2, 0, 0)));
    m_pDoc->SetFormula(ScAddress(3, 0, 0), u"=FILTER({1;2;3},{1;2;3}>2)"_ustr,
                       formula::FormulaGrammar::GRAM_OOXML);
    CPPUNIT_ASSERT_EQUAL(3.0, m_pDoc->GetValue(ScAddress(3, 0, 0)));

    // A defined name that matches a function name, used without a call, still resolves to the
    // name.
    m_pDoc->SetString(ScAddress(1, 0, 0), u"7"_ustr);
    ScRangeData* pName = new ScRangeData(*m_pDoc, u"IFS"_ustr, u"$B$1"_ustr);
    m_pDoc->GetRangeName().insert(std::unique_ptr<ScRangeData>(pName));
    m_pDoc->SetFormula(ScAddress(0, 3, 0), u"=IFS+1"_ustr, formula::FormulaGrammar::GRAM_OOXML);
    CPPUNIT_ASSERT_EQUAL(8.0, m_pDoc->GetValue(ScAddress(0, 3, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testMapPerElementErrorIsolation)
{
    // MAP gives one result per element, so an element whose lambda errors holds
    // an error in that cell alone. The error must not carry over into the
    // elements computed after it.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);

    // The middle element divides by zero. Entered as an array formula across
    // three cells, the elements before and after it still hold their own value.
    m_pDoc->InsertMatrixFormula(0, 0, 2, 0, aMark, u"=MAP({1;0;2}; LAMBDA(x; 1 / x))"_ustr);
    CPPUNIT_ASSERT_EQUAL(1.0, m_pDoc->GetValue(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"#DIV/0!"_ustr, m_pDoc->GetString(ScAddress(1, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(0.5, m_pDoc->GetValue(ScAddress(2, 0, 0)));

    // IFERROR replaces only the erroring element, so the sum drops just that one.
    m_pDoc->InsertMatrixFormula(0, 2, 0, 2, aMark,
                                u"=SUM(IFERROR(MAP({1;0;2}; LAMBDA(x; 1 / x)); 0))"_ustr);
    CPPUNIT_ASSERT_EQUAL(1.5, m_pDoc->GetValue(ScAddress(0, 2, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testMapMismatchedArrayLengths)
{
    // MAP over two arrays of different lengths produces a result as long as the
    // longer one, with the position the shorter array cannot reach left not
    // available, rather than clipping the result to the shorter array.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);

    // Read MAP's result matrix directly. Entered over a single cell it is
    // neither spilled nor padded, so the matrix is exactly what MAP produced.
    // Linear element access keeps the check independent of the result shape.
    m_pDoc->InsertMatrixFormula(0, 0, 0, 0, aMark,
                                u"=MAP({1;2;3}; {1;2}; LAMBDA(a; b; a + b))"_ustr);
    ScFormulaCell* pCell = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pCell);
    const ScMatrix* pMat = pCell->GetMatrix();
    CPPUNIT_ASSERT(pMat);

    // Three elements, the length of the longer array, not two.
    SCSIZE nCols = 0;
    SCSIZE nRows = 0;
    pMat->GetDimensions(nCols, nRows);
    CPPUNIT_ASSERT_EQUAL(SCSIZE(3), nCols * nRows);

    // The two matched elements add. The third has no second operand.
    CPPUNIT_ASSERT_EQUAL(2.0, pMat->GetDouble(0));
    CPPUNIT_ASSERT_EQUAL(4.0, pMat->GetDouble(1));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::NotAvailable),
                         sal_Int32(GetDoubleErrorValue(pMat->GetDouble(2))));

    // The same result reduced to a scalar, as a second check: IFERROR turns the
    // not-available element into a sentinel, so a three-element result sums
    // higher than one clipped to two elements.
    m_pDoc->InsertMatrixFormula(
        2, 0, 2, 0, aMark, u"=SUM(IFERROR(MAP({1;2;3}; {1;2}; LAMBDA(a; b; a + b)); 100))"_ustr);
    CPPUNIT_ASSERT_EQUAL(106.0, m_pDoc->GetValue(ScAddress(2, 0, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncCHOOSE)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn auto calc on.

    m_pDoc->InsertTab(0, u"Formula"_ustr);

    m_pDoc->SetString(ScAddress(0, 0, 0), u"=CHOOSE(B1;\"one\";\"two\";\"three\")"_ustr);
    FormulaError nError = m_pDoc->GetErrCode(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT_MESSAGE("Formula result should be an error since B1 is still empty.",
                           nError != FormulaError::NONE);
    m_pDoc->SetValue(ScAddress(1, 0, 0), 1.0);
    CPPUNIT_ASSERT_EQUAL(u"one"_ustr, m_pDoc->GetString(ScAddress(0, 0, 0)));
    m_pDoc->SetValue(ScAddress(1, 0, 0), 2.0);
    CPPUNIT_ASSERT_EQUAL(u"two"_ustr, m_pDoc->GetString(ScAddress(0, 0, 0)));
    m_pDoc->SetValue(ScAddress(1, 0, 0), 3.0);
    CPPUNIT_ASSERT_EQUAL(u"three"_ustr, m_pDoc->GetString(ScAddress(0, 0, 0)));
    m_pDoc->SetValue(ScAddress(1, 0, 0), 4.0);
    nError = m_pDoc->GetErrCode(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT_MESSAGE("Formula result should be an error due to out-of-bound input..",
                           nError != FormulaError::NONE);

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncIFERROR)
{
    // IFERROR/IFNA (fdo#56124)

    CPPUNIT_ASSERT_MESSAGE("failed to insert sheet", m_pDoc->InsertTab(0, u"foo"_ustr));

    // Empty A1:A39 first.
    clearRange(m_pDoc, ScRange(0, 0, 0, 0, 40, 0));

    // Raw data (rows 1 through 12)
    const char* aData[] = { "1",     "e",   "=SQRT(4)", "=SQRT(-2)", "=A4",  "=1/0",
                            "=NA()", "bar", "4",        "gee",       "=1/0", "23" };

    SCROW nRows = SAL_N_ELEMENTS(aData);
    for (SCROW i = 0; i < nRows; ++i)
        m_pDoc->SetString(0, i, 0, OUString::createFromAscii(aData[i]));

    printRange(m_pDoc, ScRange(0, 0, 0, 0, nRows - 1, 0), "data range for IFERROR/IFNA");

    // formulas and results
    static const struct
    {
        const char* pFormula;
        const char* pResult;
    } aChecks[] = {
        { "=IFERROR(A1;9)", "1" },
        { "=IFERROR(A2;9)", "e" },
        { "=IFERROR(A3;9)", "2" },
        { "=IFERROR(A4;-7)", "-7" },
        { "=IFERROR(A5;-7)", "-7" },
        { "=IFERROR(A6;-7)", "-7" },
        { "=IFERROR(A7;-7)", "-7" },
        { "=IFNA(A6;9)", "#DIV/0!" },
        { "=IFNA(A7;-7)", "-7" },
        { "=IFNA(VLOOKUP(\"4\";A8:A10;1;0);-2)", "4" },
        { "=IFNA(VLOOKUP(\"fop\";A8:A10;1;0);-2)", "-2" },
        { "{=IFERROR(3*A11:A12;1998)}[0]",
          "1998" }, // um... this is not the correct way to insert a
        { "{=IFERROR(3*A11:A12;1998)}[1]", "69" } // matrix formula, just a place holder, see below
    };

    nRows = SAL_N_ELEMENTS(aChecks);
    for (SCROW i = 0; i < nRows - 2; ++i)
    {
        SCROW nRow = 20 + i;
        m_pDoc->SetString(0, nRow, 0, OUString::createFromAscii(aChecks[i].pFormula));
    }

    // Create a matrix range in last two rows of the range above, actual data
    // of the placeholders.
    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);
    m_pDoc->InsertMatrixFormula(0, 20 + nRows - 2, 0, 20 + nRows - 1, aMark,
                                u"=IFERROR(3*A11:A12;1998)"_ustr);

    m_pDoc->CalcAll();

    for (SCROW i = 0; i < nRows; ++i)
    {
        SCROW nRow = 20 + i;
        OUString aResult = m_pDoc->GetString(0, nRow, 0);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(aChecks[i].pFormula,
                                     OUString::createFromAscii(aChecks[i].pResult), aResult);
    }

    const SCCOL nCols = 3;
    std::vector<std::vector<const char*>> aData2
        = { { "1", "2", "3" }, { "4", "=1/0", "6" }, { "7", "8", "9" } };
    const char* aCheck2[][nCols] = { { "1", "2", "3" }, { "4", "Error", "6" }, { "7", "8", "9" } };

    // Data in C1:E3
    ScAddress aPos(2, 0, 0);
    ScRange aRange = insertRangeData(m_pDoc, aPos, aData2);
    CPPUNIT_ASSERT_EQUAL(aPos, aRange.aStart);

    // Array formula in F4:H6
    const SCROW nElems2 = SAL_N_ELEMENTS(aCheck2);
    const SCCOL nStartCol = aPos.Col() + nCols;
    const SCROW nStartRow = aPos.Row() + nElems2;
    m_pDoc->InsertMatrixFormula(nStartCol, nStartRow, nStartCol + nCols - 1,
                                nStartRow + nElems2 - 1, aMark, u"=IFERROR(C1:E3;\"Error\")"_ustr);

    m_pDoc->CalcAll();

    for (SCCOL nCol = nStartCol; nCol < nStartCol + nCols; ++nCol)
    {
        for (SCROW nRow = nStartRow; nRow < nStartRow + nElems2; ++nRow)
        {
            OUString aResult = m_pDoc->GetString(nCol, nRow, 0);
            CPPUNIT_ASSERT_EQUAL_MESSAGE(
                "IFERROR array result",
                OUString::createFromAscii(aCheck2[nRow - nStartRow][nCol - nStartCol]), aResult);
        }
    }

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncSHEET)
{
    CPPUNIT_ASSERT_MESSAGE("failed to insert sheet",
                           m_pDoc->InsertTab(SC_TAB_APPEND, u"test1"_ustr));

    m_pDoc->SetString(0, 0, 0, u"=SHEETS()"_ustr);
    m_pDoc->CalcFormulaTree(false, false);
    double original = m_pDoc->GetValue(0, 0, 0);

    CPPUNIT_ASSERT_EQUAL_MESSAGE(
        "result of SHEETS() should equal the number of sheets, but doesn't.",
        static_cast<SCTAB>(original), m_pDoc->GetTableCount());

    CPPUNIT_ASSERT_MESSAGE("failed to insert sheet",
                           m_pDoc->InsertTab(SC_TAB_APPEND, u"test2"_ustr));

    double modified = m_pDoc->GetValue(0, 0, 0);
    ASSERT_DOUBLES_EQUAL_MESSAGE("result of SHEETS() did not get updated after sheet insertion.",
                                 1.0, modified - original);

    SCTAB nTabCount = m_pDoc->GetTableCount();
    m_pDoc->DeleteTab(--nTabCount);

    modified = m_pDoc->GetValue(0, 0, 0);
    ASSERT_DOUBLES_EQUAL_MESSAGE("result of SHEETS() did not get updated after sheet removal.", 0.0,
                                 modified - original);

    m_pDoc->DeleteTab(--nTabCount);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncNOW)
{
    CPPUNIT_ASSERT_MESSAGE("failed to insert sheet", m_pDoc->InsertTab(0, u"foo"_ustr));

    double val = 1;
    m_pDoc->SetValue(0, 0, 0, val);
    m_pDoc->SetString(0, 1, 0, u"=IF(A1>0;NOW();0"_ustr);
    double now1 = m_pDoc->GetValue(0, 1, 0);
    CPPUNIT_ASSERT_MESSAGE("Value of NOW() should be positive.", now1 > 0.0);

    val = 0;
    m_pDoc->SetValue(0, 0, 0, val);
    m_pDoc->CalcFormulaTree(false, false);
    double zero = m_pDoc->GetValue(0, 1, 0);
    ASSERT_DOUBLES_EQUAL_MESSAGE("Result should equal the 3rd parameter of IF, which is zero.", 0.0,
                                 zero);

    val = 1;
    m_pDoc->SetValue(0, 0, 0, val);
    m_pDoc->CalcFormulaTree(false, false);
    double now2 = m_pDoc->GetValue(0, 1, 0);
    CPPUNIT_ASSERT_MESSAGE("Result should be the value of NOW() again.", (now2 - now1) >= 0.0);

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncNUMBERVALUE)
{
    // NUMBERVALUE fdo#57180

    CPPUNIT_ASSERT_MESSAGE("failed to insert sheet", m_pDoc->InsertTab(0, u"foo"_ustr));

    // Empty A1:A39 first.
    clearRange(m_pDoc, ScRange(0, 0, 0, 0, 40, 0));

    // Raw data (rows 1 through 6)
    const char* aData[]
        = { "1ag9a9b9", "1ag34 5g g6  78b9%%", "1 234d56E-2", "d4", "54.4", "1a2b3e1%" };

    SCROW nRows = SAL_N_ELEMENTS(aData);
    for (SCROW i = 0; i < nRows; ++i)
        m_pDoc->SetString(0, i, 0, OUString::createFromAscii(aData[i]));

    printRange(m_pDoc, ScRange(0, 0, 0, 0, nRows - 1, 0), "data range for NUMBERVALUE");

    // formulas and results
    static const struct
    {
        const char* pFormula;
        const char* pResult;
    } aChecks[] = { { "=NUMBERVALUE(A1;\"b\";\"ag\")", "199.9" },
                    { "=NUMBERVALUE(A2;\"b\";\"ag\")", "134.56789" },
                    { "=NUMBERVALUE(A2;\"b\";\"g\")", "#VALUE!" },
                    { "=NUMBERVALUE(A3;\"d\")", "12.3456" },
                    { "=NUMBERVALUE(A4;\"d\";\"foo\")", "0.4" },
                    { "=NUMBERVALUE(A4;)", "Err:502" },
                    { "=NUMBERVALUE(A5;)", "Err:502" },
                    { "=NUMBERVALUE(A6;\"b\";\"a\")", "1.23" } };

    nRows = SAL_N_ELEMENTS(aChecks);
    for (SCROW i = 0; i < nRows; ++i)
    {
        SCROW nRow = 20 + i;
        m_pDoc->SetString(0, nRow, 0, OUString::createFromAscii(aChecks[i].pFormula));
    }
    m_pDoc->CalcAll();

    for (SCROW i = 0; i < nRows; ++i)
    {
        SCROW nRow = 20 + i;
        OUString aResult = m_pDoc->GetString(0, nRow, 0);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(aChecks[i].pFormula,
                                     OUString::createFromAscii(aChecks[i].pResult), aResult);
    }

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncLEN)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn auto calc on.

    m_pDoc->InsertTab(0, u"Formula"_ustr);

    // Leave A1:A3 empty, and insert an array of LEN in B1:B3 that references
    // these empty cells.

    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);
    m_pDoc->InsertMatrixFormula(1, 0, 1, 2, aMark, u"=LEN(A1:A3)"_ustr);

    ScFormulaCell* pFC = m_pDoc->GetFormulaCell(ScAddress(1, 0, 0));
    CPPUNIT_ASSERT(pFC);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("This formula should be a matrix origin.", ScMatrixMode::Formula,
                                 pFC->GetMatrixFlag());

    // This should be a 1x3 matrix.
    SCCOL nCols = -1;
    SCROW nRows = -1;
    pFC->GetMatColsRows(nCols, nRows);
    CPPUNIT_ASSERT_EQUAL(static_cast<SCCOL>(1), nCols);
    CPPUNIT_ASSERT_EQUAL(static_cast<SCROW>(3), nRows);

    // LEN value should be 0 for an empty cell.
    CPPUNIT_ASSERT_EQUAL(0.0, m_pDoc->GetValue(ScAddress(1, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(0.0, m_pDoc->GetValue(ScAddress(1, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(0.0, m_pDoc->GetValue(ScAddress(1, 2, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFullColumnRefsInArrayContext)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Data"_ustr);
    m_pDoc->InsertTab(1, u"Count"_ustr);

    // The companies of each category, a company listed more than once.
    const char* aData[][2] = { { "x", "c1" }, { "x", "c2" }, { "x", "c1" }, { "y", "c3" },
                               { "y", "c1" }, { "x", "c3" }, { "z", "c4" } };
    for (SCROW nRow = 0; nRow < SCROW(SAL_N_ELEMENTS(aData)); ++nRow)
    {
        m_pDoc->SetString(0, nRow, 0, OUString::createFromAscii(aData[nRow][0]));
        m_pDoc->SetString(1, nRow, 0, OUString::createFromAscii(aData[nRow][1]));
    }

    // The number of different companies of category x, over whole columns. MATCH() runs for the
    // seven rows of data, not for each of the million rows of a whole column.
    m_pDoc->SetString(0, 0, 1, u"x"_ustr);
    m_pDoc->SetString(1, 0, 1,
                      u"=SUM(SIGN(FREQUENCY(IFERROR(IF($Data.$A:$A=A1;"
                      "MATCH($Data.$B:$B;$Data.$B:$B;0));\"\");"
                      "ROW($Data.$A$1:$A$2000)-ROW($Data.$A$1)+1)))"_ustr);
    CPPUNIT_ASSERT_EQUAL(3.0, m_pDoc->GetValue(1, 0, 1));

    m_pDoc->DeleteTab(1);
    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testTdf161592)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Test"_ustr);
    ScSetStringParam aParam;
    aParam.meStartListening = sc::NoListening;

    // The search visits the middle of a long chain of dependent formulas before
    // its predecessors have been recalculated.
    for (SCROW nLastRow : { 812, 813, 1013, 1613 })
    {
        {
            sc::AutoCalcSwitch aDisableCalc(*m_pDoc, false);
            m_pDoc->SetValue(1, 0, 0, 50000);
            m_pDoc->SetValue(1, 1, 0, 2000);
            m_pDoc->SetString(1, 10, 0, u"=$B$1"_ustr, &aParam);
            for (SCROW nRow = 11; nRow < nLastRow; ++nRow)
                m_pDoc->SetString(1, nRow, 0, u"=B"_ustr + OUString::number(nRow) + u"*1.03-$B$2",
                                  &aParam);
            OUString aFormula = u"=MATCH(0;B11:B"_ustr + OUString::number(nLastRow) + u";-1)";
            m_pDoc->SetString(1, 2, 0, aFormula, &aParam);
            m_pDoc->SetString(1, 3, 0, aFormula, &aParam);
            m_pDoc->StartAllListeners(ScRange(1, 2, 0, 1, nLastRow - 1, 0));
        }
        m_pDoc->CalcAll();

        struct Check
        {
            double nPayment;
            double nMatch;
        };
        for (const auto& rCheck :
             { Check{ 15000, 4 }, Check{ 7000, 9 }, Check{ 19000, 3 }, Check{ 17000, 4 } })
        {
            m_pDoc->SetValue(1, 1, 0, rCheck.nPayment);
            CPPUNIT_ASSERT_EQUAL(rCheck.nMatch, m_pDoc->GetValue(1, 2, 0));
            CPPUNIT_ASSERT_EQUAL(rCheck.nMatch, m_pDoc->GetValue(1, 3, 0));
        }
    }
    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testTdf161592XLookupOnCalculatedRange)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Test"_ustr);
    ScSetStringParam aParam;
    aParam.meStartListening = sc::NoListening;
    {
        sc::AutoCalcSwitch aDisableCalc(*m_pDoc, false);
        m_pDoc->SetValue(1, 0, 0, 50000);
        m_pDoc->SetValue(1, 1, 0, 15000);
        m_pDoc->SetString(1, 10, 0, u"=$B$1"_ustr, &aParam);
        for (SCROW nRow = 11; nRow < 30; ++nRow)
        {
            m_pDoc->SetValue(0, nRow - 1, 0, nRow - 10);
            m_pDoc->SetString(1, nRow, 0, u"=B"_ustr + OUString::number(nRow) + u"*1.03-$B$2",
                              &aParam);
        }
        m_pDoc->SetValue(0, 29, 0, 20);
        // Put the lookups above their formula range in the same column, as in the attachment.
        // CalcAll() will encounter these before it reaches the grouped range.
        m_pDoc->SetString(1, 2, 0, u"=XLOOKUP(0;B11:B30;A11:A30;;1;-2)"_ustr, &aParam);
        m_pDoc->SetString(1, 3, 0, u"=XMATCH(0;B11:B30;1;-2)"_ustr, &aParam);
        m_pDoc->SetString(1, 4, 0, u"=XLOOKUP(0;B11:B30;A11:A30;;1;1)"_ustr, &aParam);
        m_pDoc->StartAllListeners(ScRange(1, 2, 0, 1, 29, 0));
    }
    CPPUNIT_ASSERT(m_pDoc->GetFormulaCell(ScAddress(1, 11, 0))->GetCellGroup());
    m_pDoc->CalcAll();
    CPPUNIT_ASSERT_EQUAL(4.0, m_pDoc->GetValue(1, 4, 0)); // linear-search control
    CPPUNIT_ASSERT_EQUAL(4.0, m_pDoc->GetValue(1, 2, 0));
    CPPUNIT_ASSERT_EQUAL(4.0, m_pDoc->GetValue(1, 3, 0));

    m_pDoc->SetValue(1, 1, 0, 19000);
    CPPUNIT_ASSERT_EQUAL(3.0, m_pDoc->GetValue(1, 4, 0));
    CPPUNIT_ASSERT_EQUAL(3.0, m_pDoc->GetValue(1, 2, 0));
    CPPUNIT_ASSERT_EQUAL(3.0, m_pDoc->GetValue(1, 3, 0));
    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testInterpretCellsIfNeededGrouped)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Test"_ustr);
    ScSetStringParam aParam;
    aParam.meStartListening = sc::NoListening;
    {
        sc::AutoCalcSwitch aDisableCalc(*m_pDoc, false);
        for (SCROW nRow = 10; nRow < 13; ++nRow)
        {
            m_pDoc->SetValue(0, nRow, 0, nRow);
            m_pDoc->SetString(1, nRow, 0, u"=A"_ustr + OUString::number(nRow + 1) + u"+1", &aParam);
        }
        m_pDoc->StartAllListeners(ScRange(1, 10, 0, 1, 12, 0));
    }
    CPPUNIT_ASSERT(m_pDoc->GetFormulaCell(ScAddress(1, 10, 0))->GetCellGroup());
    CPPUNIT_ASSERT(m_pDoc->InterpretCellsIfNeeded(ScRange(1, 10, 0, 1, 12, 0)));
    for (SCROW nRow = 10; nRow < 13; ++nRow)
        CPPUNIT_ASSERT(!m_pDoc->GetFormulaCell(ScAddress(1, nRow, 0))->NeedsInterpret());
    CPPUNIT_ASSERT_EQUAL(13.0, m_pDoc->GetValue(1, 12, 0));
    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testInterpretCellsIfNeededCircularGroup)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Test"_ustr);
    ScSetStringParam aParam;
    aParam.meStartListening = sc::NoListening;
    {
        sc::AutoCalcSwitch aDisableCalc(*m_pDoc, false);
        for (SCROW nRow = 10; nRow < 13; ++nRow)
            m_pDoc->SetString(1, nRow, 0, u"=B"_ustr + OUString::number(nRow + 1) + u"+1", &aParam);
        m_pDoc->StartAllListeners(ScRange(1, 10, 0, 1, 12, 0));
    }
    CPPUNIT_ASSERT(m_pDoc->GetFormulaCell(ScAddress(1, 10, 0))->GetCellGroup());
    CPPUNIT_ASSERT(m_pDoc->InterpretCellsIfNeeded(ScRange(1, 10, 0, 1, 12, 0)));
    for (SCROW nRow = 10; nRow < 13; ++nRow)
    {
        ScAddress aCell(1, nRow, 0);
        CPPUNIT_ASSERT(!m_pDoc->GetFormulaCell(aCell)->NeedsInterpret());
        CPPUNIT_ASSERT_EQUAL(FormulaError::CircularReference, m_pDoc->GetErrCode(aCell));
    }
    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testLookupRecursionCache)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    ScSetStringParam aParam;
    aParam.meStartListening = sc::NoListening;
    const OUString aFormulas[] = {
        u"=MATCH(50000;A11:A1613;1)"_ustr,
        u"=LOOKUP(50000;A11:A1613;B11:B1613)"_ustr,
        u"=VLOOKUP(50000;A11:B1613;2;1)"_ustr,
    };
    for (const auto& rFormula : aFormulas)
    {
        m_pDoc->InsertTab(0, u"Test"_ustr);
        {
            sc::AutoCalcSwitch aDisableCalc(*m_pDoc, false);
            m_pDoc->SetValue(0, 0, 0, 60000);
            m_pDoc->SetValue(0, 1, 0, 100);
            m_pDoc->SetString(0, 10, 0, u"=$A$1"_ustr, &aParam);
            m_pDoc->SetValue(1, 10, 0, 1);
            for (SCROW nRow = 11; nRow < 1613; ++nRow)
            {
                m_pDoc->SetString(0, nRow, 0, u"=A"_ustr + OUString::number(nRow) + u"+$A$2",
                                  &aParam);
                m_pDoc->SetValue(1, nRow, 0, nRow - 9);
            }
            // Register the complete chain once, as insertRangeData() does.
            // Growing the shared group one cell at a time otherwise repeatedly
            // unregisters and registers all its listeners (costly with debug STL).
            m_pDoc->StartAllListeners(ScRange(0, 10, 0, 0, 1612, 0));
        }
        m_pDoc->CalcAll();
        m_pDoc->SetString(2, 2, 0, rFormula);
        m_pDoc->SetString(2, 3, 0, rFormula);
        CPPUNIT_ASSERT_EQUAL(FormulaError::NotAvailable, m_pDoc->GetErrCode(ScAddress(2, 2, 0)));

        // A provisional "not found" must not remain cached after the chain is
        // recalculated. Also exercise repeated found/not-found transitions.
        for (double nPrincipal : { 10000, 60000, 20000, 60000, 10000 })
        {
            m_pDoc->SetValue(0, 0, 0, nPrincipal);
            for (SCROW nRow : { 2, 3 })
            {
                if (nPrincipal > 50000)
                    CPPUNIT_ASSERT_EQUAL(FormulaError::NotAvailable,
                                         m_pDoc->GetErrCode(ScAddress(2, nRow, 0)));
                else
                {
                    CPPUNIT_ASSERT_EQUAL(FormulaError::NONE,
                                         m_pDoc->GetErrCode(ScAddress(2, nRow, 0)));
                    CPPUNIT_ASSERT_EQUAL((50000 - nPrincipal) / 100 + 1,
                                         m_pDoc->GetValue(2, nRow, 0));
                }
            }
        }
        m_pDoc->DeleteTab(0);
    }
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncLOOKUP)
{
    FormulaGrammarSwitch aFGSwitch(m_pDoc, formula::FormulaGrammar::GRAM_ENGLISH_XL_R1C1);

    m_pDoc->InsertTab(0, u"Test"_ustr);

    // Raw data
    const char* aData[][2] = {
        { "=CONCATENATE(\"A\")", "1" },
        { "=CONCATENATE(\"B\")", "2" },
        { "=CONCATENATE(\"C\")", "3" },
        { nullptr, nullptr } // terminator
    };

    // Insert raw data into A1:B3.
    for (SCROW i = 0; aData[i][0]; ++i)
    {
        m_pDoc->SetString(0, i, 0, OUString::createFromAscii(aData[i][0]));
        m_pDoc->SetString(1, i, 0, OUString::createFromAscii(aData[i][1]));
    }

    const char* aData2[][2] = {
        { "A", "=LOOKUP(RC[-1];R1C1:R3C1;R1C2:R3C2)" },
        { "B", "=LOOKUP(RC[-1];R1C1:R3C1;R1C2:R3C2)" },
        { "C", "=LOOKUP(RC[-1];R1C1:R3C1;R1C2:R3C2)" },
        { nullptr, nullptr } // terminator
    };

    // Insert check formulas into A5:B7.
    for (SCROW i = 0; aData2[i][0]; ++i)
    {
        m_pDoc->SetString(0, i + 4, 0, OUString::createFromAscii(aData2[i][0]));
        m_pDoc->SetString(1, i + 4, 0, OUString::createFromAscii(aData2[i][1]));
    }

    printRange(m_pDoc, ScRange(0, 4, 0, 1, 6, 0), "Data range for LOOKUP.");

    // Values for B5:B7 should be 1, 2, and 3.
    CPPUNIT_ASSERT_EQUAL_MESSAGE("This formula should not have an error code.", 0,
                                 static_cast<int>(m_pDoc->GetErrCode(ScAddress(1, 4, 0))));
    CPPUNIT_ASSERT_EQUAL_MESSAGE("This formula should not have an error code.", 0,
                                 static_cast<int>(m_pDoc->GetErrCode(ScAddress(1, 5, 0))));
    CPPUNIT_ASSERT_EQUAL_MESSAGE("This formula should not have an error code.", 0,
                                 static_cast<int>(m_pDoc->GetErrCode(ScAddress(1, 6, 0))));

    ASSERT_DOUBLES_EQUAL(1.0, m_pDoc->GetValue(ScAddress(1, 4, 0)));
    ASSERT_DOUBLES_EQUAL(2.0, m_pDoc->GetValue(ScAddress(1, 5, 0)));
    ASSERT_DOUBLES_EQUAL(3.0, m_pDoc->GetValue(ScAddress(1, 6, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncLOOKUParrayWithError)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Test"_ustr);

    std::vector<std::vector<const char*>> aData = { { "x", "y", "z" }, { "a", "b", "c" } };
    insertRangeData(m_pDoc, ScAddress(2, 1, 0), aData); // C2:E3
    m_pDoc->SetString(0, 0, 0, u"=LOOKUP(2;1/(C2:E2<>\"\");C3:E3)"_ustr); // A1

    CPPUNIT_ASSERT_EQUAL_MESSAGE("Should find match for last column.", u"c"_ustr,
                                 m_pDoc->GetString(0, 0, 0));
    m_pDoc->SetString(4, 1, 0, u""_ustr); // E2
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Should find match for second last column.", u"b"_ustr,
                                 m_pDoc->GetString(0, 0, 0));

    m_pDoc->SetString(6, 1, 0, u"one"_ustr); // G2
    m_pDoc->SetString(6, 5, 0, u"two"_ustr); // G6
    // Creates an interim array {1,#DIV/0!,#DIV/0!,#DIV/0!,1,#DIV/0!,#DIV/0!,#DIV/0!}
    m_pDoc->SetString(7, 8, 0, u"=LOOKUP(2;1/(NOT(ISBLANK(G2:G9)));G2:G9)"_ustr); // H9
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Should find match for last row.", u"two"_ustr,
                                 m_pDoc->GetString(7, 8, 0));

    // Lookup on empty range.
    m_pDoc->SetString(9, 8, 0, u"=LOOKUP(2;1/(NOT(ISBLANK(I2:I9)));I2:I9)"_ustr); // J9
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Should find no match.", u"#N/A"_ustr, m_pDoc->GetString(9, 8, 0));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testTdf141146)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Test1"_ustr);
    m_pDoc->InsertTab(1, u"Test2"_ustr);

    std::vector<std::vector<const char*>> aData
        = { { "k1", "value1" }, { "k2", "value2" }, { "k3", "value3" } };

    insertRangeData(m_pDoc, ScAddress(0, 1, 1), aData); // A2:B4
    m_pDoc->SetString(4, 0, 1, u"k2"_ustr); // E1

    m_pDoc->SetString(4, 1, 1, u"=LOOKUP(1;1/(A$2:A$4=E$1);1)"_ustr);
    m_pDoc->SetString(4, 2, 1, u"=LOOKUP(E1;A$2:A$4;B2:B4)"_ustr);
    m_pDoc->SetString(4, 3, 1, u"=LOOKUP(1;1/(A$2:A$4=E$1);B2:B4)"_ustr);

    // Without the fix in place, this test would have failed with
    // - Expected: #N/A
    // - Actual  :
    CPPUNIT_ASSERT_EQUAL(u"#N/A"_ustr, m_pDoc->GetString(4, 1, 1));
    CPPUNIT_ASSERT_EQUAL(u"value2"_ustr, m_pDoc->GetString(4, 2, 1));
    CPPUNIT_ASSERT_EQUAL(u"value2"_ustr, m_pDoc->GetString(4, 3, 1));

    m_pDoc->DeleteTab(1);
    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncVLOOKUP)
{
    // VLOOKUP

    CPPUNIT_ASSERT_MESSAGE("failed to insert sheet", m_pDoc->InsertTab(0, u"foo"_ustr));

    // Clear A1:F40.
    clearRange(m_pDoc, ScRange(0, 0, 0, 5, 39, 0));

    // Raw data
    const char* aData[][2] = {
        { "Key", "Val" }, { "10", "3" }, { "20", "4" },       { "30", "5" },
        { "40", "6" },    { "50", "7" }, { "60", "8" },       { "70", "9" },
        { "B", "10" },    { "B", "11" }, { "C", "12" },       { "D", "13" },
        { "E", "14" },    { "F", "15" }, { nullptr, nullptr } // terminator
    };

    // Insert raw data into A1:B14.
    for (SCROW i = 0; aData[i][0]; ++i)
    {
        m_pDoc->SetString(0, i, 0, OUString::createFromAscii(aData[i][0]));
        m_pDoc->SetString(1, i, 0, OUString::createFromAscii(aData[i][1]));
    }

    printRange(m_pDoc, ScRange(0, 0, 0, 1, 13, 0), "raw data for VLOOKUP");

    // Formula data
    static const struct
    {
        const char* pLookup;
        const char* pFormula;
        const char* pRes;
    } aChecks[] = { { "Lookup", "Formula", nullptr },
                    { "12", "=VLOOKUP(D2;A2:B14;2;1)", "3" },
                    { "29", "=VLOOKUP(D3;A2:B14;2;1)", "4" },
                    { "31", "=VLOOKUP(D4;A2:B14;2;1)", "5" },
                    { "45", "=VLOOKUP(D5;A2:B14;2;1)", "6" },
                    { "56", "=VLOOKUP(D6;A2:B14;2;1)", "7" },
                    { "65", "=VLOOKUP(D7;A2:B14;2;1)", "8" },
                    { "78", "=VLOOKUP(D8;A2:B14;2;1)", "9" },
                    { "Andy", "=VLOOKUP(D9;A2:B14;2;1)", "#N/A" },
                    { "Bruce", "=VLOOKUP(D10;A2:B14;2;1)", "11" },
                    { "Charlie", "=VLOOKUP(D11;A2:B14;2;1)", "12" },
                    { "David", "=VLOOKUP(D12;A2:B14;2;1)", "13" },
                    { "Edward", "=VLOOKUP(D13;A2:B14;2;1)", "14" },
                    { "Frank", "=VLOOKUP(D14;A2:B14;2;1)", "15" },
                    { "Henry", "=VLOOKUP(D15;A2:B14;2;1)", "15" },
                    { "100", "=VLOOKUP(D16;A2:B14;2;1)", "9" },
                    { "1000", "=VLOOKUP(D17;A2:B14;2;1)", "9" },
                    { "Zena", "=VLOOKUP(D18;A2:B14;2;1)", "15" } };

    // Insert formula data into D1:E18.
    for (size_t i = 0; i < SAL_N_ELEMENTS(aChecks); ++i)
    {
        m_pDoc->SetString(3, i, 0, OUString::createFromAscii(aChecks[i].pLookup));
        m_pDoc->SetString(4, i, 0, OUString::createFromAscii(aChecks[i].pFormula));
    }
    m_pDoc->CalcAll();
    printRange(m_pDoc, ScRange(3, 0, 0, 4, 17, 0), "formula data for VLOOKUP");

    // Verify results.
    for (size_t i = 0; i < SAL_N_ELEMENTS(aChecks); ++i)
    {
        if (i == 0)
            // Skip the header row.
            continue;

        OUString aRes = m_pDoc->GetString(4, i, 0);
        bool bGood = aRes.equalsAscii(aChecks[i].pRes);
        if (!bGood)
        {
            std::cerr << "row " << (i + 1) << ": lookup value='" << aChecks[i].pLookup
                      << "'  expected='" << aChecks[i].pRes << "' actual='" << aRes << "'"
                      << std::endl;
            CPPUNIT_ASSERT_MESSAGE("Unexpected result for VLOOKUP", false);
        }
    }

    // Clear the sheet and start over.
    clearSheet(m_pDoc, 0);

    // Lookup on sorted data interspersed with empty cells.

    // A1:B8 is the search range.
    m_pDoc->SetValue(ScAddress(0, 2, 0), 1.0);
    m_pDoc->SetValue(ScAddress(0, 4, 0), 2.0);
    m_pDoc->SetValue(ScAddress(0, 7, 0), 4.0);
    m_pDoc->SetString(ScAddress(1, 2, 0), u"One"_ustr);
    m_pDoc->SetString(ScAddress(1, 4, 0), u"Two"_ustr);
    m_pDoc->SetString(ScAddress(1, 7, 0), u"Four"_ustr);

    // D1:D5 contain match values.
    m_pDoc->SetValue(ScAddress(3, 0, 0), 1.0);
    m_pDoc->SetValue(ScAddress(3, 1, 0), 2.0);
    m_pDoc->SetValue(ScAddress(3, 2, 0), 3.0);
    m_pDoc->SetValue(ScAddress(3, 3, 0), 4.0);
    m_pDoc->SetValue(ScAddress(3, 4, 0), 5.0);

    // E1:E5 contain formulas.
    m_pDoc->SetString(ScAddress(4, 0, 0), u"=VLOOKUP(D1;$A$1:$B$8;2)"_ustr);
    m_pDoc->SetString(ScAddress(4, 1, 0), u"=VLOOKUP(D2;$A$1:$B$8;2)"_ustr);
    m_pDoc->SetString(ScAddress(4, 2, 0), u"=VLOOKUP(D3;$A$1:$B$8;2)"_ustr);
    m_pDoc->SetString(ScAddress(4, 3, 0), u"=VLOOKUP(D4;$A$1:$B$8;2)"_ustr);
    m_pDoc->SetString(ScAddress(4, 4, 0), u"=VLOOKUP(D5;$A$1:$B$8;2)"_ustr);
    m_pDoc->CalcAll();

    // Check the formula results in E1:E5.
    CPPUNIT_ASSERT_EQUAL(u"One"_ustr, m_pDoc->GetString(ScAddress(4, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"Two"_ustr, m_pDoc->GetString(ScAddress(4, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u"Two"_ustr, m_pDoc->GetString(ScAddress(4, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(u"Four"_ustr, m_pDoc->GetString(ScAddress(4, 3, 0)));
    CPPUNIT_ASSERT_EQUAL(u"Four"_ustr, m_pDoc->GetString(ScAddress(4, 4, 0)));

    // Start over again.
    clearSheet(m_pDoc, 0);

    // Set A,B,...,G to A1:A7.
    m_pDoc->SetString(ScAddress(0, 0, 0), u"A"_ustr);
    m_pDoc->SetString(ScAddress(0, 1, 0), u"B"_ustr);
    m_pDoc->SetString(ScAddress(0, 2, 0), u"C"_ustr);
    m_pDoc->SetString(ScAddress(0, 3, 0), u"D"_ustr);
    m_pDoc->SetString(ScAddress(0, 4, 0), u"E"_ustr);
    m_pDoc->SetString(ScAddress(0, 5, 0), u"F"_ustr);
    m_pDoc->SetString(ScAddress(0, 6, 0), u"G"_ustr);

    // Set the formula in C1.
    m_pDoc->SetString(ScAddress(2, 0, 0), u"=VLOOKUP(\"C\";A1:A16;1)"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"C"_ustr, m_pDoc->GetString(ScAddress(2, 0, 0)));

    // A21:E24, test position dependent implicit intersection as argument to a
    // scalar value parameter in a function that has a ReferenceOrForceArray
    // type parameter somewhere else and formula is not in array mode,
    // VLOOKUP(Value;ReferenceOrForceArray;...)
    std::vector<std::vector<const char*>> aData2
        = { { "1", "one", "3", "=VLOOKUP(C21:C24;A21:B24;2;0)", "three" },
            { "2", "two", "1", "=VLOOKUP(C21:C24;A21:B24;2;0)", "one" },
            { "3", "three", "4", "=VLOOKUP(C21:C24;A21:B24;2;0)", "four" },
            { "4", "four", "2", "=VLOOKUP(C21:C24;A21:B24;2;0)", "two" } };

    ScAddress aPos2(0, 20, 0);
    ScRange aRange2 = insertRangeData(m_pDoc, aPos2, aData2);
    CPPUNIT_ASSERT_EQUAL(aPos2, aRange2.aStart);

    aPos2.SetCol(3); // column D formula results
    for (size_t i = 0; i < aData2.size(); ++i)
    {
        CPPUNIT_ASSERT_EQUAL(OUString::createFromAscii(aData2[i][4]), m_pDoc->GetString(aPos2));
        aPos2.IncRow();
    }

    m_pDoc->DeleteTab(0);
}

template <size_t DataSize, size_t FormulaSize, int Type>
void TestFormula2::runTestMATCH(ScDocument* pDoc, const char* aData[DataSize],
                                const StrStrCheck aChecks[FormulaSize])
{
    size_t nDataSize = DataSize;
    for (size_t i = 0; i < nDataSize; ++i)
        pDoc->SetString(0, i, 0, OUString::createFromAscii(aData[i]));

    for (size_t i = 0; i < FormulaSize; ++i)
    {
        pDoc->SetString(1, i, 0, OUString::createFromAscii(aChecks[i].pVal));

        OUString aFormula = "=MATCH(B" + OUString::number(i + 1) + ";A1:A"
                            + OUString::number(nDataSize) + ";" + OUString::number(Type) + ")";
        pDoc->SetString(2, i, 0, aFormula);
    }

    pDoc->CalcAll();
    printRange(pDoc, ScRange(0, 0, 0, 2, FormulaSize - 1, 0), "MATCH");

    // verify the results.
    for (size_t i = 0; i < FormulaSize; ++i)
    {
        OUString aStr = pDoc->GetString(2, i, 0);
        if (!aStr.equalsAscii(aChecks[i].pRes))
        {
            std::cerr << "row " << (i + 1) << ": expected='" << aChecks[i].pRes << "' actual='"
                      << aStr
                      << "'"
                         " criterion='"
                      << aChecks[i].pVal << "'" << std::endl;
            CPPUNIT_ASSERT_MESSAGE("Unexpected result for MATCH", false);
        }
    }
}

template <size_t DataSize, size_t FormulaSize, int Type>
void TestFormula2::runTestHorizontalMATCH(ScDocument* pDoc, const char* aData[DataSize],
                                          const StrStrCheck aChecks[FormulaSize])
{
    size_t nDataSize = DataSize;
    for (size_t i = 0; i < nDataSize; ++i)
        pDoc->SetString(i, 0, 0, OUString::createFromAscii(aData[i]));

    for (size_t i = 0; i < FormulaSize; ++i)
    {
        pDoc->SetString(i, 1, 0, OUString::createFromAscii(aChecks[i].pVal));

        // Assume we don't have more than 26 data columns...
        OUString aFormula = "=MATCH(" + OUStringChar(static_cast<sal_Unicode>('A' + i))
                            + "2;A1:" + OUStringChar(static_cast<sal_Unicode>('A' + nDataSize))
                            + "1;" + OUString::number(Type) + ")";
        pDoc->SetString(i, 2, 0, aFormula);
    }

    pDoc->CalcAll();
    printRange(pDoc, ScRange(0, 0, 0, FormulaSize - 1, 2, 0), "MATCH");

    // verify the results.
    for (size_t i = 0; i < FormulaSize; ++i)
    {
        OUString aStr = pDoc->GetString(i, 2, 0);
        if (!aStr.equalsAscii(aChecks[i].pRes))
        {
            std::cerr << "column " << char('A' + i) << ": expected='" << aChecks[i].pRes
                      << "' actual='" << aStr
                      << "'"
                         " criterion='"
                      << aChecks[i].pVal << "'" << std::endl;
            CPPUNIT_ASSERT_MESSAGE("Unexpected result for horizontal MATCH", false);
        }
    }
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncMATCH)
{
    CPPUNIT_ASSERT_MESSAGE("failed to insert sheet", m_pDoc->InsertTab(0, u"foo"_ustr));

    clearRange(m_pDoc, ScRange(0, 0, 0, 40, 40, 0));
    {
        // Ascending in-exact match

        // data range (A1:A9)
        const char* aData[] = {
            "1", "2", "3", "4", "5", "6", "7", "8", "9", "B", "B", "C",
        };

        // formula (B1:C12)
        static const StrStrCheck aChecks[]
            = { { "0.8", "#N/A" },  { "1.2", "1" },    { "2.3", "2" },     { "3.9", "3" },
                { "4.1", "4" },     { "5.99", "5" },   { "6.1", "6" },     { "7.2", "7" },
                { "8.569", "8" },   { "9.59", "9" },   { "10", "9" },      { "100", "9" },
                { "Andy", "#N/A" }, { "Bruce", "11" }, { "Charlie", "12" } };

        runTestMATCH<SAL_N_ELEMENTS(aData), SAL_N_ELEMENTS(aChecks), 1>(m_pDoc, aData, aChecks);
        clearRange(m_pDoc, ScRange(0, 0, 0, 4, 40, 0));
        runTestHorizontalMATCH<SAL_N_ELEMENTS(aData), SAL_N_ELEMENTS(aChecks), 1>(m_pDoc, aData,
                                                                                  aChecks);
        clearRange(m_pDoc, ScRange(0, 0, 0, 40, 4, 0));
    }

    {
        // Descending in-exact match

        // data range (A1:A9)
        const char* aData[] = { "D", "C", "B", "9", "8", "7", "6", "5", "4", "3", "2", "1" };

        // formula (B1:C12)
        static const StrStrCheck aChecks[]
            = { { "10", "#N/A" }, { "8.9", "4" },   { "7.8", "5" },     { "6.7", "6" },
                { "5.5", "7" },   { "4.6", "8" },   { "3.3", "9" },     { "2.2", "10" },
                { "1.1", "11" },  { "0.8", "12" },  { "0", "12" },      { "-2", "12" },
                { "Andy", "3" },  { "Bruce", "2" }, { "Charlie", "1" }, { "David", "#N/A" } };

        runTestMATCH<SAL_N_ELEMENTS(aData), SAL_N_ELEMENTS(aChecks), -1>(m_pDoc, aData, aChecks);
        clearRange(m_pDoc, ScRange(0, 0, 0, 4, 40, 0));
        runTestHorizontalMATCH<SAL_N_ELEMENTS(aData), SAL_N_ELEMENTS(aChecks), -1>(m_pDoc, aData,
                                                                                   aChecks);
        clearRange(m_pDoc, ScRange(0, 0, 0, 40, 4, 0));
    }

    {
        // search range contains leading and trailing empty cell ranges.

        clearRange(m_pDoc, ScRange(0, 0, 0, 2, 100, 0));

        // A5:A8 contains sorted values.
        m_pDoc->SetValue(ScAddress(0, 4, 0), 1.0);
        m_pDoc->SetValue(ScAddress(0, 5, 0), 2.0);
        m_pDoc->SetValue(ScAddress(0, 6, 0), 3.0);
        m_pDoc->SetValue(ScAddress(0, 7, 0), 4.0);

        // Find value 2 which is in A6.
        m_pDoc->SetString(ScAddress(1, 0, 0), u"=MATCH(2;A1:A20)"_ustr);
        m_pDoc->CalcAll();

        CPPUNIT_ASSERT_EQUAL(u"6"_ustr, m_pDoc->GetString(ScAddress(1, 0, 0)));
    }

    {
        // Test the ReferenceOrForceArray parameter.

        clearRange(m_pDoc, ScRange(0, 0, 0, 1, 7, 0));

        // B1:B5 contain numeric values.
        m_pDoc->SetValue(ScAddress(1, 0, 0), 1.0);
        m_pDoc->SetValue(ScAddress(1, 1, 0), 2.0);
        m_pDoc->SetValue(ScAddress(1, 2, 0), 3.0);
        m_pDoc->SetValue(ScAddress(1, 3, 0), 4.0);
        m_pDoc->SetValue(ScAddress(1, 4, 0), 5.0);

        // Find string value "33" in concatenated array, no implicit
        // intersection is involved, array is forced.
        m_pDoc->SetString(ScAddress(0, 5, 0), u"=MATCH(\"33\";B1:B5&B1:B5)"_ustr);
        m_pDoc->CalcAll();
        CPPUNIT_ASSERT_EQUAL(3.0, m_pDoc->GetValue(ScAddress(0, 5, 0)));
    }

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncCELL)
{
    CPPUNIT_ASSERT_MESSAGE("failed to insert sheet", m_pDoc->InsertTab(0, u"foo"_ustr));

    clearRange(m_pDoc, ScRange(0, 0, 0, 2, 20, 0)); // Clear A1:C21.

    {
        const char* pContent = "Some random text";
        m_pDoc->SetString(2, 9, 0, OUString::createFromAscii(pContent)); // Set this value to C10.
        m_pDoc->SetValue(2, 0, 0, 1.2); // Set numeric value to C1;

        // We don't test: FILENAME, FORMAT, WIDTH, PROTECT, PREFIX
        StrStrCheck aChecks[]
            = { { "=CELL(\"COL\";C10)", "3" },           { "=CELL(\"COL\";C5:C10)", "3" },
                { "=CELL(\"ROW\";C10)", "10" },          { "=CELL(\"ROW\";C10:E10)", "10" },
                { "=CELL(\"SHEET\";C10)", "1" },         { "=CELL(\"ADDRESS\";C10)", "$C$10" },
                { "=CELL(\"CONTENTS\";C10)", pContent }, { "=CELL(\"COLOR\";C10)", "0" },
                { "=CELL(\"TYPE\";C9)", "b" },           { "=CELL(\"TYPE\";C10)", "l" },
                { "=CELL(\"TYPE\";C1)", "v" },           { "=CELL(\"PARENTHESES\";C10)", "0" } };

        for (size_t i = 0; i < SAL_N_ELEMENTS(aChecks); ++i)
            m_pDoc->SetString(0, i, 0, OUString::createFromAscii(aChecks[i].pVal));
        m_pDoc->CalcAll();

        for (size_t i = 0; i < SAL_N_ELEMENTS(aChecks); ++i)
        {
            OUString aVal = m_pDoc->GetString(0, i, 0);
            CPPUNIT_ASSERT_MESSAGE("Unexpected result for CELL", aVal.equalsAscii(aChecks[i].pRes));
        }
    }

    m_pDoc->DeleteTab(0);
}

/** See also test case document fdo#44456 sheet cpearson */
CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncDATEDIF)
{
    CPPUNIT_ASSERT_MESSAGE("failed to insert sheet", m_pDoc->InsertTab(0, u"foo"_ustr));

    std::vector<std::vector<const char*>> aData = {
        { "2007-01-01", "2007-01-10", "d", "9", "=DATEDIF(A1;B1;C1)" },
        { "2007-01-01", "2007-01-31", "m", "0", "=DATEDIF(A2;B2;C2)" },
        { "2007-01-01", "2007-02-01", "m", "1", "=DATEDIF(A3;B3;C3)" },
        { "2007-01-01", "2007-02-28", "m", "1", "=DATEDIF(A4;B4;C4)" },
        { "2007-01-01", "2007-12-31", "d", "364", "=DATEDIF(A5;B5;C5)" },
        { "2007-01-01", "2007-01-31", "y", "0", "=DATEDIF(A6;B6;C6)" },
        { "2007-01-01", "2008-07-01", "d", "547", "=DATEDIF(A7;B7;C7)" },
        { "2007-01-01", "2008-07-01", "m", "18", "=DATEDIF(A8;B8;C8)" },
        { "2007-01-01", "2008-07-01", "ym", "6", "=DATEDIF(A9;B9;C9)" },
        { "2007-01-01", "2008-07-01", "yd", "182", "=DATEDIF(A10;B10;C10)" },
        { "2008-01-01", "2009-07-01", "yd", "181", "=DATEDIF(A11;B11;C11)" },
        { "2007-01-01", "2007-01-31", "md", "30", "=DATEDIF(A12;B12;C12)" },
        { "2007-02-01", "2009-03-01", "md", "0", "=DATEDIF(A13;B13;C13)" },
        { "2008-02-01", "2009-03-01", "md", "0", "=DATEDIF(A14;B14;C14)" },
        { "2007-01-02", "2007-01-01", "md", "Err:502",
          "=DATEDIF(A15;B15;C15)" } // fail date1 > date2
    };

    clearRange(m_pDoc, ScRange(0, 0, 0, 4, aData.size(), 0));
    ScAddress aPos(0, 0, 0);
    ScRange aDataRange = insertRangeData(m_pDoc, aPos, aData);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("failed to insert range data at correct position", aPos,
                                 aDataRange.aStart);

    m_pDoc->CalcAll();

    for (size_t i = 0; i < aData.size(); ++i)
    {
        OUString aVal = m_pDoc->GetString(4, i, 0);
        //std::cout << "row "<< i << ": " << OUStringToOString( aVal, RTL_TEXTENCODING_UTF8).getStr() << ", expected " << aData[i][3] << std::endl;
        CPPUNIT_ASSERT_MESSAGE("Unexpected result for DATEDIF", aVal.equalsAscii(aData[i][3]));
    }

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncINDIRECT)
{
    OUString aTabName(u"foo"_ustr);
    CPPUNIT_ASSERT_MESSAGE("failed to insert sheet", m_pDoc->InsertTab(0, aTabName));
    clearRange(m_pDoc, ScRange(0, 0, 0, 0, 10, 0)); // Clear A1:A11

    bool bGood = m_pDoc->GetName(0, aTabName);
    CPPUNIT_ASSERT_MESSAGE("failed to get sheet name.", bGood);

    OUString aTest = u"Test"_ustr, aRefErr = u"#REF!"_ustr;
    m_pDoc->SetString(0, 10, 0, aTest);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Unexpected cell value.", aTest, m_pDoc->GetString(0, 10, 0));

    OUString aPrefix = u"=INDIRECT(\""_ustr;

    OUString aFormula = aPrefix + aTabName + ".A11\")"; // Calc A1
    m_pDoc->SetString(0, 0, 0, aFormula);
    aFormula = aPrefix + aTabName + "!A11\")"; // Excel A1
    m_pDoc->SetString(0, 1, 0, aFormula);
    aFormula = aPrefix + aTabName + "!R11C1\")"; // Excel R1C1
    m_pDoc->SetString(0, 2, 0, aFormula);
    aFormula = aPrefix + aTabName + "!R11C1\";0)"; // Excel R1C1 (forced)
    m_pDoc->SetString(0, 3, 0, aFormula);

    m_pDoc->CalcAll();
    {
        // Default (for new documents) is to use current formula syntax
        // which is Calc A1
        const OUString* aChecks[] = { &aTest, &aRefErr, &aRefErr, &aTest };

        for (size_t i = 0; i < SAL_N_ELEMENTS(aChecks); ++i)
        {
            OUString aVal = m_pDoc->GetString(0, i, 0);
            CPPUNIT_ASSERT_EQUAL_MESSAGE("Wrong value!", *aChecks[i], aVal);
        }
    }

    ScCalcConfig aConfig;
    aConfig.SetStringRefSyntax(formula::FormulaGrammar::CONV_OOO);
    m_pDoc->SetCalcConfig(aConfig);
    m_pDoc->CalcAll();
    {
        // Explicit Calc A1 syntax
        const OUString* aChecks[] = { &aTest, &aRefErr, &aRefErr, &aTest };

        for (size_t i = 0; i < SAL_N_ELEMENTS(aChecks); ++i)
        {
            OUString aVal = m_pDoc->GetString(0, i, 0);
            CPPUNIT_ASSERT_EQUAL_MESSAGE("Wrong value!", *aChecks[i], aVal);
        }
    }

    aConfig.SetStringRefSyntax(formula::FormulaGrammar::CONV_XL_A1);
    m_pDoc->SetCalcConfig(aConfig);
    m_pDoc->CalcAll();
    {
        // Excel A1 syntax
        const OUString* aChecks[] = { &aRefErr, &aTest, &aRefErr, &aTest };

        for (size_t i = 0; i < SAL_N_ELEMENTS(aChecks); ++i)
        {
            OUString aVal = m_pDoc->GetString(0, i, 0);
            CPPUNIT_ASSERT_EQUAL_MESSAGE("Wrong value!", *aChecks[i], aVal);
        }
    }

    aConfig.SetStringRefSyntax(formula::FormulaGrammar::CONV_XL_R1C1);
    m_pDoc->SetCalcConfig(aConfig);
    m_pDoc->CalcAll();
    {
        // Excel R1C1 syntax
        const OUString* aChecks[] = { &aRefErr, &aRefErr, &aTest, &aTest };

        for (size_t i = 0; i < SAL_N_ELEMENTS(aChecks); ++i)
        {
            OUString aVal = m_pDoc->GetString(0, i, 0);
            CPPUNIT_ASSERT_EQUAL_MESSAGE("Wrong value!", *aChecks[i], aVal);
        }
    }

    m_pDoc->DeleteTab(0);
}

// Test case for tdf#83365 - Access across spreadsheet returns Err:504
//
CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncINDIRECT2)
{
    CPPUNIT_ASSERT_MESSAGE("failed to insert sheet", m_pDoc->InsertTab(0, u"foo"_ustr));
    CPPUNIT_ASSERT_MESSAGE("failed to insert sheet", m_pDoc->InsertTab(1, u"bar"_ustr));
    CPPUNIT_ASSERT_MESSAGE("failed to insert sheet", m_pDoc->InsertTab(2, u"baz"_ustr));

    m_pDoc->SetValue(0, 0, 0, 10.0);
    m_pDoc->SetValue(0, 1, 0, 10.0);
    m_pDoc->SetValue(0, 2, 0, 10.0);

    // Fill range bar.$A1:bar.$A10 with 1s
    for (SCROW i = 0; i < 10; ++i)
        m_pDoc->SetValue(0, i, 1, 1.0);

    // Test range triplet (absolute, relative, relative) : (absolute, relative, relative)
    m_pDoc->SetString(0, 0, 2, u"=COUNTIF(bar.$A1:INDIRECT(\"$A\"&foo.$A$1),1)"_ustr);

    // Test range triplet (absolute, relative, relative) : (absolute, absolute, relative)
    m_pDoc->SetString(0, 1, 2, u"=COUNTIF(bar.$A1:INDIRECT(\"$A\"&foo.$A$2),1)"_ustr);

    // Test range triplet (absolute, relative, relative) : (absolute, absolute, absolute)
    m_pDoc->SetString(0, 2, 2, u"=COUNTIF(bar.$A1:INDIRECT(\"$A\"&foo.$A$3),1)"_ustr);

    // Test range triplet (absolute, absolute, relative) : (absolute, relative, relative)
    m_pDoc->SetString(0, 3, 2, u"=COUNTIF(bar.$A$1:INDIRECT(\"$A\"&foo.$A$1),1)"_ustr);

    // Test range triplet (absolute, absolute, relative) : (absolute, absolute, relative)
    m_pDoc->SetString(0, 4, 2, u"=COUNTIF(bar.$A$1:INDIRECT(\"$A\"&foo.$A$2),1)"_ustr);

    // Test range triplet (absolute, absolute, relative) : (absolute, absolute, relative)
    m_pDoc->SetString(0, 5, 2, u"=COUNTIF(bar.$A$1:INDIRECT(\"$A\"&foo.$A$3),1)"_ustr);

    // Test range triplet (absolute, absolute, absolute) : (absolute, relative, relative)
    m_pDoc->SetString(0, 6, 2, u"=COUNTIF($bar.$A$1:INDIRECT(\"$A\"&foo.$A$1),1)"_ustr);

    // Test range triplet (absolute, absolute, absolute) : (absolute, absolute, relative)
    m_pDoc->SetString(0, 7, 2, u"=COUNTIF($bar.$A$1:INDIRECT(\"$A\"&foo.$A$2),1)"_ustr);

    // Check indirect reference "bar.$A\"&foo.$A$1
    m_pDoc->SetString(0, 8, 2, u"=COUNTIF(bar.$A$1:INDIRECT(\"bar.$A\"&foo.$A$1),1)"_ustr);

    // This case should return illegal argument error because
    // they reference 2 different absolute sheets
    // Test range triplet (absolute, absolute, absolute) : (absolute, absolute, absolute)
    m_pDoc->SetString(0, 9, 2, u"=COUNTIF($bar.$A$1:INDIRECT(\"$A\"&foo.$A$3),1)"_ustr);

    m_pDoc->CalcAll();

    // Loop all formulas and check result = 10.0
    for (SCROW i = 0; i < 9; ++i)
        CPPUNIT_ASSERT_MESSAGE(
            OString("Failed to INDIRECT reference formula value: " + OString::number(i)).getStr(),
            m_pDoc->GetValue(0, i, 2) != 10.0);

    // Check formula cell error
    ScFormulaCell* pFC = m_pDoc->GetFormulaCell(ScAddress(0, 9, 2));
    CPPUNIT_ASSERT_MESSAGE("This should be a formula cell.", pFC);
    CPPUNIT_ASSERT_MESSAGE("This formula cell should be an error.",
                           pFC->GetErrCode() != FormulaError::NONE);

    m_pDoc->DeleteTab(2);
    m_pDoc->DeleteTab(1);
    m_pDoc->DeleteTab(0);
}

// Test for tdf#107724 do not propagate an array context from MATCH to INDIRECT
// as INDIRECT returns ParamClass::Reference
CPPUNIT_TEST_FIXTURE(TestFormula2, testFunc_MATCH_INDIRECT)
{
    CPPUNIT_ASSERT_MESSAGE("failed to insert sheet", m_pDoc->InsertTab(0, u"foo"_ustr));

    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn on auto calculation.

    ScRangeName& rGlobalNames = m_pDoc->GetRangeName();
    ScRangeData* pRangeData = new ScRangeData(*m_pDoc, u"RoleAssignment"_ustr, u"$D$4:$D$13"_ustr);
    rGlobalNames.insert(std::unique_ptr<ScRangeData>(pRangeData));

    // D6: data to match, in 3rd row of named range.
    m_pDoc->SetString(3, 5, 0, u"Test1"_ustr);
    // F15: Formula generating indirect reference of corner addresses taking
    // row+offset and column from named range, which are not in array context
    // thus don't create arrays of offsets.
    m_pDoc->SetString(5, 14, 0,
                      u"=MATCH(\"Test1\";INDIRECT(ADDRESS(ROW(RoleAssignment)+1;COLUMN("
                      "RoleAssignment))&\":\"&ADDRESS(ROW(RoleAssignment)+ROWS(RoleAssignment)-1;"
                      "COLUMN(RoleAssignment)));0)"_ustr);

    // Match in 2nd row of range offset by 1 expected.
    ASSERT_DOUBLES_EQUAL_MESSAGE("Failed to not propagate array context from MATCH to INDIRECT",
                                 2.0, m_pDoc->GetValue(5, 14, 0));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFormulaDepTracking)
{
    CPPUNIT_ASSERT_MESSAGE("failed to insert sheet", m_pDoc->InsertTab(0, u"foo"_ustr));

    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn on auto calculation.

    const ScAddress aA5(0, 4, 0);
    const ScAddress aB2(1, 1, 0);
    const ScAddress aB5(1, 4, 0);
    const ScAddress aC5(2, 4, 0);
    const ScAddress aD2(3, 1, 0);
    const ScAddress aD5(3, 4, 0);
    const ScAddress aD6(3, 5, 0);
    const ScAddress aE2(4, 1, 0);
    const ScAddress aE3(4, 2, 0);
    const ScAddress aE6(4, 5, 0);

    // B2 listens on D2.
    m_pDoc->SetString(aB2, u"=D2"_ustr);
    double val = m_pDoc->GetValue(aB2);
    ASSERT_DOUBLES_EQUAL_MESSAGE("Referencing an empty cell should yield zero.", 0.0, val);

    {
        // Check the internal broadcaster state.
        auto aState = m_pDoc->GetBroadcasterState();
        aState.dump(std::cout, m_pDoc);
        CPPUNIT_ASSERT(aState.hasFormulaCellListener(aD2, aB2));
    }

    // Changing the value of D2 should trigger recalculation of B2.
    m_pDoc->SetValue(aD2, 1.1);
    val = m_pDoc->GetValue(aB2);
    ASSERT_DOUBLES_EQUAL_MESSAGE("Failed to recalculate on value change.", 1.1, val);

    // And again.
    m_pDoc->SetValue(aD2, 2.2);
    val = m_pDoc->GetValue(aB2);
    ASSERT_DOUBLES_EQUAL_MESSAGE("Failed to recalculate on value change.", 2.2, val);

    clearRange(m_pDoc, ScRange(0, 0, 0, 10, 10, 0));

    {
        // Make sure nobody is listening on anything.
        auto aState = m_pDoc->GetBroadcasterState();
        aState.dump(std::cout, m_pDoc);
        CPPUNIT_ASSERT(aState.aCellListenerStore.empty());
    }

    // Now, let's test the range dependency tracking.

    // B2 listens on D2:E6.
    m_pDoc->SetString(aB2, u"=SUM(D2:E6)"_ustr);
    val = m_pDoc->GetValue(aB2);
    ASSERT_DOUBLES_EQUAL_MESSAGE("Summing an empty range should yield zero.", 0.0, val);

    {
        // Check the internal state to make sure it matches.
        auto aState = m_pDoc->GetBroadcasterState();
        aState.dump(std::cout, m_pDoc);
        CPPUNIT_ASSERT(aState.hasFormulaCellListener({ aD2, aE6 }, aB2));
    }

    // Set value to E3. This should trigger recalc on B2.
    m_pDoc->SetValue(aE3, 2.4);
    val = m_pDoc->GetValue(aB2);
    ASSERT_DOUBLES_EQUAL_MESSAGE("Failed to recalculate on single value change.", 2.4, val);

    // Set value to D5 to trigger recalc again.  Note that this causes an
    // addition of 1.2 + 2.4 which is subject to binary floating point
    // rounding error.  We need to use approxEqual to assess its value.

    m_pDoc->SetValue(aD5, 1.2);
    val = m_pDoc->GetValue(aB2);
    CPPUNIT_ASSERT_MESSAGE("Failed to recalculate on single value change.",
                           rtl::math::approxEqual(val, 3.6));

    // Change the value of D2 (boundary case).
    m_pDoc->SetValue(aD2, 1.0);
    val = m_pDoc->GetValue(aB2);
    CPPUNIT_ASSERT_MESSAGE("Failed to recalculate on single value change.",
                           rtl::math::approxEqual(val, 4.6));

    // Change the value of E6 (another boundary case).
    m_pDoc->SetValue(aE6, 2.0);
    val = m_pDoc->GetValue(aB2);
    CPPUNIT_ASSERT_MESSAGE("Failed to recalculate on single value change.",
                           rtl::math::approxEqual(val, 6.6));

    // Change the value of D6 (another boundary case).
    m_pDoc->SetValue(aD6, 3.0);
    val = m_pDoc->GetValue(aB2);
    CPPUNIT_ASSERT_MESSAGE("Failed to recalculate on single value change.",
                           rtl::math::approxEqual(val, 9.6));

    // Change the value of E2 (another boundary case).
    m_pDoc->SetValue(aE2, 0.4);
    val = m_pDoc->GetValue(aB2);
    CPPUNIT_ASSERT_MESSAGE("Failed to recalculate on single value change.",
                           rtl::math::approxEqual(val, 10.0));

    // Change the existing non-empty value cell (E2).
    m_pDoc->SetValue(aE2, 2.4);
    val = m_pDoc->GetValue(aB2);
    CPPUNIT_ASSERT_MESSAGE("Failed to recalculate on single value change.",
                           rtl::math::approxEqual(val, 12.0));

    clearRange(m_pDoc, ScRange(0, 0, 0, 10, 10, 0));

    // Now, column-based dependency tracking.  We now switch to the R1C1
    // syntax which is easier to use for repeated relative references.

    FormulaGrammarSwitch aFGSwitch(m_pDoc, formula::FormulaGrammar::GRAM_ENGLISH_XL_R1C1);

    val = 0.0;
    for (SCROW nRow = 1; nRow <= 9; ++nRow)
    {
        // Static value in column 1.
        m_pDoc->SetValue(0, nRow, 0, ++val);

        // Formula in column 2 that references cell to the left.
        m_pDoc->SetString(1, nRow, 0, u"=RC[-1]"_ustr);

        // Formula in column 3 that references cell to the left.
        m_pDoc->SetString(2, nRow, 0, u"=RC[-1]*2"_ustr);
    }

    // Check formula values.
    val = 0.0;
    for (SCROW nRow = 1; nRow <= 9; ++nRow)
    {
        ++val;
        ASSERT_DOUBLES_EQUAL_MESSAGE("Unexpected formula value.", val,
                                     m_pDoc->GetValue(1, nRow, 0));
        ASSERT_DOUBLES_EQUAL_MESSAGE("Unexpected formula value.", val * 2.0,
                                     m_pDoc->GetValue(2, nRow, 0));
    }

    // Intentionally insert a formula in column 1. This will break column 1's
    // uniformity of consisting only of static value cells.
    m_pDoc->SetString(aA5, u"=R2C3"_ustr);
    ASSERT_DOUBLES_EQUAL_MESSAGE("Unexpected formula value.", 2.0, m_pDoc->GetValue(aA5));
    ASSERT_DOUBLES_EQUAL_MESSAGE("Unexpected formula value.", 2.0, m_pDoc->GetValue(aB5));
    ASSERT_DOUBLES_EQUAL_MESSAGE("Unexpected formula value.", 4.0, m_pDoc->GetValue(aC5));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFormulaDepTracking2)
{
    CPPUNIT_ASSERT_MESSAGE("failed to insert sheet", m_pDoc->InsertTab(0, u"foo"_ustr));

    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn on auto calculation.

    double val = 2.0;
    m_pDoc->SetValue(0, 0, 0, val);
    val = 4.0;
    m_pDoc->SetValue(1, 0, 0, val);
    val = 5.0;
    m_pDoc->SetValue(0, 1, 0, val);
    m_pDoc->SetString(2, 0, 0, u"=A1/B1"_ustr);
    m_pDoc->SetString(1, 1, 0, u"=B1*C1"_ustr);

    CPPUNIT_ASSERT_EQUAL(2.0, m_pDoc->GetValue(1, 1, 0)); // B2 should equal 2.

    clearRange(m_pDoc, ScRange(ScAddress(2, 0, 0))); // Delete C1.

    CPPUNIT_ASSERT_EQUAL(0.0, m_pDoc->GetValue(1, 1, 0)); // B2 should now equal 0.

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFormulaDepTracking3)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn on auto calculation.

    m_pDoc->InsertTab(0, u"Formula"_ustr);

    std::vector<std::vector<const char*>> aData = {
        { "1", "2", "=SUM(A1:B1)", "=SUM(C1:C3)" },
        { "3", "4", "=SUM(A2:B2)", nullptr },
        { "5", "6", "=SUM(A3:B3)", nullptr },
    };

    insertRangeData(m_pDoc, ScAddress(0, 0, 0), aData);

    // Check the initial formula results.
    CPPUNIT_ASSERT_EQUAL(3.0, m_pDoc->GetValue(ScAddress(2, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(7.0, m_pDoc->GetValue(ScAddress(2, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(11.0, m_pDoc->GetValue(ScAddress(2, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(21.0, m_pDoc->GetValue(ScAddress(3, 0, 0)));

    // Change B3 and make sure the change gets propagated to D1.
    ScDocFunc& rFunc = m_xDocShell->GetDocFunc();
    rFunc.SetValueCell(ScAddress(1, 2, 0), 60.0, false);
    CPPUNIT_ASSERT_EQUAL(65.0, m_pDoc->GetValue(ScAddress(2, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(75.0, m_pDoc->GetValue(ScAddress(3, 0, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFormulaDepTrackingDeleteRow)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn on auto calculation.

    m_pDoc->InsertTab(0, u"Test"_ustr);

    // Values in A1:A3.
    m_pDoc->SetValue(ScAddress(0, 0, 0), 1.0);
    m_pDoc->SetValue(ScAddress(0, 1, 0), 3.0);
    m_pDoc->SetValue(ScAddress(0, 2, 0), 5.0);

    // SUM(A1:A3) in A5.
    m_pDoc->SetString(ScAddress(0, 4, 0), u"=SUM(A1:A3)"_ustr);

    // A6 to reference A5.
    m_pDoc->SetString(ScAddress(0, 5, 0), u"=A5*10"_ustr);
    const ScFormulaCell* pFC = m_pDoc->GetFormulaCell(ScAddress(0, 5, 0));
    CPPUNIT_ASSERT(pFC);

    // A4 should have a broadcaster with A5 listening to it.
    SvtBroadcaster* pBC = m_pDoc->GetBroadcaster(ScAddress(0, 4, 0));
    CPPUNIT_ASSERT(pBC);
    SvtBroadcaster::ListenersType* pListeners = &pBC->GetAllListeners();
    CPPUNIT_ASSERT_EQUAL_MESSAGE("A5 should have one listener.", size_t(1), pListeners->size());
    const SvtListener* pListener = pListeners->at(0);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("A6 should be listening to A5.",
                                 static_cast<const ScFormulaCell*>(pListener), pFC);

    // Check initial values.
    CPPUNIT_ASSERT_EQUAL(9.0, m_pDoc->GetValue(ScAddress(0, 4, 0)));
    CPPUNIT_ASSERT_EQUAL(90.0, m_pDoc->GetValue(ScAddress(0, 5, 0)));

    // Delete row 2.
    ScDocFunc& rFunc = m_xDocShell->GetDocFunc();
    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);
    rFunc.DeleteCells(ScRange(0, 1, 0, m_pDoc->MaxCol(), 1, 0), &aMark, DelCellCmd::CellsUp, true);

    pBC = m_pDoc->GetBroadcaster(ScAddress(0, 3, 0));
    CPPUNIT_ASSERT_MESSAGE("Broadcaster at A5 should have shifted to A4.", pBC);
    pListeners = &pBC->GetAllListeners();
    CPPUNIT_ASSERT_EQUAL_MESSAGE("A3 should have one listener.", size_t(1), pListeners->size());
    pFC = m_pDoc->GetFormulaCell(ScAddress(0, 4, 0));
    CPPUNIT_ASSERT(pFC);
    pListener = pListeners->at(0);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("A5 should be listening to A4.",
                                 static_cast<const ScFormulaCell*>(pListener), pFC);

    // Check values after row deletion.
    CPPUNIT_ASSERT_EQUAL(6.0, m_pDoc->GetValue(ScAddress(0, 3, 0)));
    CPPUNIT_ASSERT_EQUAL(60.0, m_pDoc->GetValue(ScAddress(0, 4, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFormulaDepTrackingDeleteCol)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn on auto calculation.

    m_pDoc->InsertTab(0, u"Formula"_ustr);

    std::vector<std::vector<const char*>> aData = {
        { "2", "=A1", "=B1" }, // not grouped
        { nullptr, nullptr, nullptr }, // empty row to separate the formula groups.
        { "3", "=A3", "=B3" }, // grouped
        { "4", "=A4", "=B4" }, // grouped
    };

    ScAddress aPos(0, 0, 0);
    ScRange aRange = insertRangeData(m_pDoc, aPos, aData);
    CPPUNIT_ASSERT_EQUAL(aPos, aRange.aStart);

    // Check the initial values.
    for (SCCOL i = 0; i <= 2; ++i)
    {
        CPPUNIT_ASSERT_EQUAL(2.0, m_pDoc->GetValue(ScAddress(i, 0, 0)));
        CPPUNIT_ASSERT_EQUAL(3.0, m_pDoc->GetValue(ScAddress(i, 2, 0)));
        CPPUNIT_ASSERT_EQUAL(4.0, m_pDoc->GetValue(ScAddress(i, 3, 0)));
    }

    // Make sure B3:B4 and C3:C4 are grouped.
    const ScFormulaCell* pFC = m_pDoc->GetFormulaCell(ScAddress(1, 2, 0));
    CPPUNIT_ASSERT(pFC);
    CPPUNIT_ASSERT_EQUAL(static_cast<SCROW>(2), pFC->GetSharedTopRow());
    CPPUNIT_ASSERT_EQUAL(static_cast<SCROW>(2), pFC->GetSharedLength());

    pFC = m_pDoc->GetFormulaCell(ScAddress(2, 2, 0));
    CPPUNIT_ASSERT(pFC);
    CPPUNIT_ASSERT_EQUAL(static_cast<SCROW>(2), pFC->GetSharedTopRow());
    CPPUNIT_ASSERT_EQUAL(static_cast<SCROW>(2), pFC->GetSharedLength());

    // Delete column A.  A1, B1, A3:A4 and B3:B4 should all show #REF!.
    ScDocFunc& rFunc = m_xDocShell->GetDocFunc();
    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);
    rFunc.DeleteCells(ScRange(0, 0, 0, 0, m_pDoc->MaxRow(), 0), &aMark, DelCellCmd::CellsLeft,
                      true);

    {
        // Expected output table content.  0 = empty cell
        std::vector<std::vector<const char*>> aOutputCheck = {
            { "#REF!", "#REF!" },
            { nullptr, nullptr },
            { "#REF!", "#REF!" },
            { "#REF!", "#REF!" },
        };

        ScRange aCheckRange(0, 0, 0, 1, 3, 0);
        bool bSuccess
            = checkOutput(m_pDoc, aCheckRange, aOutputCheck, "Check after deleting column A");
        CPPUNIT_ASSERT_MESSAGE("Table output check failed", bSuccess);
    }

    // Undo and check the result.
    SfxUndoManager* pUndoMgr = m_pDoc->GetUndoManager();
    CPPUNIT_ASSERT(pUndoMgr);
    pUndoMgr->Undo();

    {
        // Expected output table content.  0 = empty cell
        std::vector<std::vector<const char*>> aOutputCheck = {
            { "2", "2", "2" },
            { nullptr, nullptr, nullptr },
            { "3", "3", "3" },
            { "4", "4", "4" },
        };

        ScRange aCheckRange(0, 0, 0, 2, 3, 0);
        bool bSuccess = checkOutput(m_pDoc, aCheckRange, aOutputCheck, "Check after undo");
        CPPUNIT_ASSERT_MESSAGE("Table output check failed", bSuccess);
    }

    // Redo and check.
    pUndoMgr->Redo();
    {
        // Expected output table content.  0 = empty cell
        std::vector<std::vector<const char*>> aOutputCheck = {
            { "#REF!", "#REF!" },
            { nullptr, nullptr },
            { "#REF!", "#REF!" },
            { "#REF!", "#REF!" },
        };

        ScRange aCheckRange(0, 0, 0, 1, 3, 0);
        bool bSuccess = checkOutput(m_pDoc, aCheckRange, aOutputCheck, "Check after redo");
        CPPUNIT_ASSERT_MESSAGE("Table output check failed", bSuccess);
    }

    // Undo and change the values in column A.
    pUndoMgr->Undo();
    m_pDoc->SetValue(ScAddress(0, 0, 0), 22.0);
    m_pDoc->SetValue(ScAddress(0, 2, 0), 23.0);
    m_pDoc->SetValue(ScAddress(0, 3, 0), 24.0);

    {
        // Expected output table content.  0 = empty cell
        std::vector<std::vector<const char*>> aOutputCheck = {
            { "22", "22", "22" },
            { nullptr, nullptr, nullptr },
            { "23", "23", "23" },
            { "24", "24", "24" },
        };

        ScRange aCheckRange(0, 0, 0, 2, 3, 0);
        bool bSuccess = checkOutput(m_pDoc, aCheckRange, aOutputCheck,
                                    "Check after undo & value change in column A");
        CPPUNIT_ASSERT_MESSAGE("Table output check failed", bSuccess);
    }

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFormulaMatrixResultUpdate)
{
    m_pDoc->InsertTab(0, u"Test"_ustr);

    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn on auto calculation.

    // Set a numeric value to A1.
    m_pDoc->SetValue(ScAddress(0, 0, 0), 11.0);

    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);
    m_pDoc->InsertMatrixFormula(1, 0, 1, 0, aMark, u"=A1"_ustr);
    CPPUNIT_ASSERT_EQUAL(11.0, m_pDoc->GetValue(ScAddress(1, 0, 0)));
    ScFormulaCell* pFC = m_pDoc->GetFormulaCell(ScAddress(1, 0, 0));
    CPPUNIT_ASSERT_MESSAGE("Failed to get formula cell.", pFC);
    pFC->SetChanged(
        false); // Clear this flag to simulate displaying of formula cell value on screen.

    m_pDoc->SetString(ScAddress(0, 0, 0), u"ABC"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"ABC"_ustr, m_pDoc->GetString(ScAddress(1, 0, 0)));
    pFC->SetChanged(false);

    // Put a new value into A1. The formula should update.
    m_pDoc->SetValue(ScAddress(0, 0, 0), 13.0);
    CPPUNIT_ASSERT_EQUAL(13.0, m_pDoc->GetValue(ScAddress(1, 0, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testExternalRef)
{
    ScDocShellRef xExtDocSh = new ScDocShell;
    OUString aExtDocName(u"file:///extdata.fake"_ustr);
    OUString aExtSh1Name(u"Data1"_ustr);
    OUString aExtSh2Name(u"Data2"_ustr);
    OUString aExtSh3Name(u"Data3"_ustr);
    SfxMedium* pMed = new SfxMedium(aExtDocName, StreamMode::STD_READWRITE);
    xExtDocSh->DoLoad(pMed);
    CPPUNIT_ASSERT_MESSAGE("external document instance not loaded.",
                           findLoadedDocShellByName(aExtDocName) != nullptr);

    // Populate the external source document.
    ScDocument& rExtDoc = xExtDocSh->GetDocument();
    rExtDoc.InsertTab(0, aExtSh1Name);
    rExtDoc.InsertTab(1, aExtSh2Name);
    rExtDoc.InsertTab(2, aExtSh3Name);

    static OUString constexpr name(u"Name"_ustr);
    static OUString constexpr value(u"Value"_ustr);

    // Sheet 1
    rExtDoc.SetString(0, 0, 0, name);
    rExtDoc.SetString(0, 1, 0, u"Andy"_ustr);
    rExtDoc.SetString(0, 2, 0, u"Bruce"_ustr);
    rExtDoc.SetString(0, 3, 0, u"Charlie"_ustr);
    rExtDoc.SetString(0, 4, 0, u"David"_ustr);
    rExtDoc.SetString(1, 0, 0, value);
    double val = 10;
    rExtDoc.SetValue(1, 1, 0, val);
    val = 11;
    rExtDoc.SetValue(1, 2, 0, val);
    val = 12;
    rExtDoc.SetValue(1, 3, 0, val);
    val = 13;
    rExtDoc.SetValue(1, 4, 0, val);

    // Sheet 2 remains empty.

    // Sheet 3
    rExtDoc.SetString(0, 0, 2, name);
    rExtDoc.SetString(0, 1, 2, u"Edward"_ustr);
    rExtDoc.SetString(0, 2, 2, u"Frank"_ustr);
    rExtDoc.SetString(0, 3, 2, u"George"_ustr);
    rExtDoc.SetString(0, 4, 2, u"Henry"_ustr);
    rExtDoc.SetString(1, 0, 2, value);
    val = 99;
    rExtDoc.SetValue(1, 1, 2, val);
    val = 98;
    rExtDoc.SetValue(1, 2, 2, val);
    val = 97;
    rExtDoc.SetValue(1, 3, 2, val);
    val = 96;
    rExtDoc.SetValue(1, 4, 2, val);

    // Test external references on the main document while the external
    // document is still in memory.
    m_pDoc->InsertTab(0, u"Test Sheet"_ustr);
    m_pDoc->SetString(0, 0, 0, u"='file:///extdata.fake'#Data1.A1"_ustr);
    OUString test = m_pDoc->GetString(0, 0, 0);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Value is different from the original", name, test);

    // After the initial access to the external document, the external ref
    // manager should create sheet cache entries for *all* sheets from that
    // document.  Note that the doc may have more than 3 sheets but ensure
    // that the first 3 are what we expect.
    ScExternalRefManager* pRefMgr = m_pDoc->GetExternalRefManager();
    sal_uInt16 nFileId = pRefMgr->getExternalFileId(aExtDocName);
    std::vector<OUString> aTabNames;
    pRefMgr->getAllCachedTableNames(nFileId, aTabNames);
    CPPUNIT_ASSERT_MESSAGE("There should be at least 3 sheets.", aTabNames.size() >= 3);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Unexpected sheet name.", aTabNames[0], aExtSh1Name);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Unexpected sheet name.", aTabNames[1], aExtSh2Name);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Unexpected sheet name.", aTabNames[2], aExtSh3Name);

    m_pDoc->SetString(1, 0, 0, u"='file:///extdata.fake'#Data1.B1"_ustr);
    test = m_pDoc->GetString(1, 0, 0);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Value is different from the original", value, test);

    m_pDoc->SetString(0, 1, 0, u"='file:///extdata.fake'#Data1.A2"_ustr);
    m_pDoc->SetString(0, 2, 0, u"='file:///extdata.fake'#Data1.A3"_ustr);
    m_pDoc->SetString(0, 3, 0, u"='file:///extdata.fake'#Data1.A4"_ustr);
    m_pDoc->SetString(0, 4, 0, u"='file:///extdata.fake'#Data1.A5"_ustr);
    m_pDoc->SetString(0, 5, 0, u"='file:///extdata.fake'#Data1.A6"_ustr);

    {
        // Referencing an empty cell should display '0'.
        const char* pChecks[] = { "Andy", "Bruce", "Charlie", "David", "0" };
        for (size_t i = 0; i < SAL_N_ELEMENTS(pChecks); ++i)
        {
            test = m_pDoc->GetString(0, static_cast<SCROW>(i + 1), 0);
            CPPUNIT_ASSERT_MESSAGE("Unexpected cell value.", test.equalsAscii(pChecks[i]));
        }
    }
    m_pDoc->SetString(1, 1, 0, u"='file:///extdata.fake'#Data1.B2"_ustr);
    m_pDoc->SetString(1, 2, 0, u"='file:///extdata.fake'#Data1.B3"_ustr);
    m_pDoc->SetString(1, 3, 0, u"='file:///extdata.fake'#Data1.B4"_ustr);
    m_pDoc->SetString(1, 4, 0, u"='file:///extdata.fake'#Data1.B5"_ustr);
    m_pDoc->SetString(1, 5, 0, u"='file:///extdata.fake'#Data1.B6"_ustr);
    {
        double pChecks[] = { 10, 11, 12, 13, 0 };
        for (size_t i = 0; i < SAL_N_ELEMENTS(pChecks); ++i)
        {
            val = m_pDoc->GetValue(1, static_cast<SCROW>(i + 1), 0);
            ASSERT_DOUBLES_EQUAL_MESSAGE("Unexpected cell value.", pChecks[i], val);
        }
    }

    m_pDoc->SetString(2, 0, 0, u"='file:///extdata.fake'#Data3.A1"_ustr);
    m_pDoc->SetString(2, 1, 0, u"='file:///extdata.fake'#Data3.A2"_ustr);
    m_pDoc->SetString(2, 2, 0, u"='file:///extdata.fake'#Data3.A3"_ustr);
    m_pDoc->SetString(2, 3, 0, u"='file:///extdata.fake'#Data3.A4"_ustr);
    {
        const char* pChecks[] = { "Name", "Edward", "Frank", "George" };
        for (size_t i = 0; i < SAL_N_ELEMENTS(pChecks); ++i)
        {
            test = m_pDoc->GetString(2, static_cast<SCROW>(i), 0);
            CPPUNIT_ASSERT_MESSAGE("Unexpected cell value.", test.equalsAscii(pChecks[i]));
        }
    }

    m_pDoc->SetString(3, 0, 0, u"='file:///extdata.fake'#Data3.B1"_ustr);
    m_pDoc->SetString(3, 1, 0, u"='file:///extdata.fake'#Data3.B2"_ustr);
    m_pDoc->SetString(3, 2, 0, u"='file:///extdata.fake'#Data3.B3"_ustr);
    m_pDoc->SetString(3, 3, 0, u"='file:///extdata.fake'#Data3.B4"_ustr);
    {
        const char* pChecks[] = { "Value", "99", "98", "97" };
        for (size_t i = 0; i < SAL_N_ELEMENTS(pChecks); ++i)
        {
            test = m_pDoc->GetString(3, static_cast<SCROW>(i), 0);
            CPPUNIT_ASSERT_MESSAGE("Unexpected cell value.", test.equalsAscii(pChecks[i]));
        }
    }

    // At this point, all accessed cell data from the external document should
    // have been cached.
    ScExternalRefCache::TableTypeRef pCacheTab
        = pRefMgr->getCacheTable(nFileId, aExtSh1Name, false);
    CPPUNIT_ASSERT_MESSAGE("Cache table for sheet 1 should exist.", pCacheTab);
    ScRange aCachedRange = getCachedRange(pCacheTab);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Unexpected cached data range.", SCCOL(0),
                                 aCachedRange.aStart.Col());
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Unexpected cached data range.", SCCOL(1),
                                 aCachedRange.aEnd.Col());
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Unexpected cached data range.", SCROW(0),
                                 aCachedRange.aStart.Row());
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Unexpected cached data range.", SCROW(4),
                                 aCachedRange.aEnd.Row());

    // Sheet2 is not referenced at all; the cache table shouldn't even exist.
    pCacheTab = pRefMgr->getCacheTable(nFileId, aExtSh2Name, false);
    CPPUNIT_ASSERT_MESSAGE("Cache table for sheet 2 should *not* exist.", !pCacheTab);

    // Sheet3's row 5 is not referenced; it should not be cached.
    pCacheTab = pRefMgr->getCacheTable(nFileId, aExtSh3Name, false);
    CPPUNIT_ASSERT_MESSAGE("Cache table for sheet 3 should exist.", pCacheTab);
    aCachedRange = getCachedRange(pCacheTab);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Unexpected cached data range.", SCCOL(0),
                                 aCachedRange.aStart.Col());
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Unexpected cached data range.", SCCOL(1),
                                 aCachedRange.aEnd.Col());
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Unexpected cached data range.", SCROW(0),
                                 aCachedRange.aStart.Row());
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Unexpected cached data range.", SCROW(3),
                                 aCachedRange.aEnd.Row());

    // Unload the external document shell.
    xExtDocSh->DoClose();
    CPPUNIT_ASSERT_MESSAGE("external document instance should have been unloaded.",
                           !findLoadedDocShellByName(aExtDocName));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testExternalRangeName)
{
    ScDocShellRef xExtDocSh = new ScDocShell;
    static OUString constexpr aExtDocName(u"file:///extdata.fake"_ustr);
    SfxMedium* pMed = new SfxMedium(aExtDocName, StreamMode::STD_READWRITE);
    xExtDocSh->DoLoad(pMed);
    CPPUNIT_ASSERT_MESSAGE("external document instance not loaded.",
                           findLoadedDocShellByName(aExtDocName) != nullptr);

    ScDocument& rExtDoc = xExtDocSh->GetDocument();
    rExtDoc.InsertTab(0, u"Data1"_ustr);
    rExtDoc.SetValue(0, 0, 0, 123.456);

    ScRangeName& rRangeName = rExtDoc.GetRangeName();
    ScRangeData* pRangeData = new ScRangeData(rExtDoc, u"ExternalName"_ustr, u"$Data1.$A$1"_ustr);
    rRangeName.insert(std::unique_ptr<ScRangeData>(pRangeData));

    m_pDoc->InsertTab(0, u"Test Sheet"_ustr);
    m_pDoc->SetString(0, 1, 0, u"='file:///extdata.fake'#ExternalName"_ustr);

    double nVal = m_pDoc->GetValue(0, 1, 0);
    ASSERT_DOUBLES_EQUAL(123.456, nVal);

    xExtDocSh->DoClose();
    CPPUNIT_ASSERT_MESSAGE("external document instance should have been unloaded.",
                           !findLoadedDocShellByName(aExtDocName));
    m_pDoc->DeleteTab(0);
}

void TestFormula2::testExtRefFuncT(ScDocument* pDoc, ScDocument& rExtDoc)
{
    clearRange(pDoc, ScRange(0, 0, 0, 1, 9, 0));
    clearRange(&rExtDoc, ScRange(0, 0, 0, 1, 9, 0));

    rExtDoc.SetString(0, 0, 0, u"'1.2"_ustr);
    rExtDoc.SetString(0, 1, 0, u"Foo"_ustr);
    rExtDoc.SetValue(0, 2, 0, 12.3);
    pDoc->SetString(0, 0, 0, u"=T('file:///extdata.fake'#Data.A1)"_ustr);
    pDoc->SetString(0, 1, 0, u"=T('file:///extdata.fake'#Data.A2)"_ustr);
    pDoc->SetString(0, 2, 0, u"=T('file:///extdata.fake'#Data.A3)"_ustr);
    pDoc->CalcAll();

    OUString aRes = pDoc->GetString(0, 0, 0);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Unexpected result with T.", u"1.2"_ustr, aRes);
    aRes = pDoc->GetString(0, 1, 0);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Unexpected result with T.", u"Foo"_ustr, aRes);
    aRes = pDoc->GetString(0, 2, 0);
    CPPUNIT_ASSERT_MESSAGE("Unexpected result with T.", aRes.isEmpty());
}

void TestFormula2::testExtRefFuncOFFSET(ScDocument* pDoc, ScDocument& rExtDoc)
{
    clearRange(pDoc, ScRange(0, 0, 0, 1, 9, 0));
    clearRange(&rExtDoc, ScRange(0, 0, 0, 1, 9, 0));

    sc::AutoCalcSwitch aACSwitch(*pDoc, true);

    // External document has sheet named 'Data', and the internal doc has sheet named 'Test'.
    rExtDoc.SetValue(ScAddress(0, 1, 0), 1.2); // Set 1.2 to A2.
    pDoc->SetString(ScAddress(0, 0, 0), u"=OFFSET('file:///extdata.fake'#Data.$A$1;1;0;1;1)"_ustr);
    CPPUNIT_ASSERT_EQUAL(1.2, pDoc->GetValue(ScAddress(0, 0, 0)));
}

void TestFormula2::testExtRefFuncVLOOKUP(ScDocument* pDoc, ScDocument& rExtDoc)
{
    clearRange(pDoc, ScRange(0, 0, 0, 1, 9, 0));
    clearRange(&rExtDoc, ScRange(0, 0, 0, 1, 9, 0));

    // Populate the external document.
    rExtDoc.SetString(ScAddress(0, 0, 0), u"A1"_ustr);
    rExtDoc.SetString(ScAddress(0, 1, 0), u"A2"_ustr);
    rExtDoc.SetString(ScAddress(0, 2, 0), u"A3"_ustr);
    rExtDoc.SetString(ScAddress(0, 3, 0), u"A4"_ustr);
    rExtDoc.SetString(ScAddress(0, 4, 0), u"A5"_ustr);

    rExtDoc.SetString(ScAddress(1, 0, 0), u"B1"_ustr);
    rExtDoc.SetString(ScAddress(1, 1, 0), u"B2"_ustr);
    rExtDoc.SetString(ScAddress(1, 2, 0), u"B3"_ustr);
    rExtDoc.SetString(ScAddress(1, 3, 0), u"B4"_ustr);
    rExtDoc.SetString(ScAddress(1, 4, 0), u"B5"_ustr);

    // Put formula in the source document.

    pDoc->SetString(ScAddress(0, 0, 0), u"A2"_ustr);

    // Sort order TRUE
    pDoc->SetString(ScAddress(1, 0, 0), u"=VLOOKUP(A1;'file:///extdata.fake'#Data.A1:B5;2;1)"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"B2"_ustr, pDoc->GetString(ScAddress(1, 0, 0)));

    // Sort order FALSE. It should return the same result.
    pDoc->SetString(ScAddress(1, 0, 0), u"=VLOOKUP(A1;'file:///extdata.fake'#Data.A1:B5;2;0)"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"B2"_ustr, pDoc->GetString(ScAddress(1, 0, 0)));
}

void TestFormula2::testExtRefImplicitIntersection(ScDocument* pDoc, ScDocument& rExtDoc)
{
    clearRange(pDoc, ScRange(0, 0, 0, 1, 9, 0));
    clearRange(&rExtDoc, ScRange(0, 0, 0, 1, 9, 0));

    // A1:A5 = 1..5, B1:B5 = 10..50.
    for (SCROW nRow = 0; nRow < 5; ++nRow)
    {
        rExtDoc.SetValue(ScAddress(0, nRow, 0), nRow + 1.0);
        rExtDoc.SetValue(ScAddress(1, nRow, 0), (nRow + 1.0) * 10);
    }

    // @ takes the same intersection, here where its result feeds an operator.
    pDoc->SetString(ScAddress(0, 1, 0), u"=@'file:///extdata.fake'#Data.A1:A5*1"_ustr);
    CPPUNIT_ASSERT_EQUAL(2.0, pDoc->GetValue(ScAddress(0, 1, 0)));

    // A scalar Value parameter takes an implicit intersection, row 3 looks up A3.
    pDoc->SetString(ScAddress(0, 2, 0),
                    u"=XLOOKUP('file:///extdata.fake'#Data.A1:A5;"
                    u"'file:///extdata.fake'#Data.A1:A5;"
                    u"'file:///extdata.fake'#Data.B1:B5)"_ustr);
    CPPUNIT_ASSERT_EQUAL(30.0, pDoc->GetValue(ScAddress(0, 2, 0)));

    // Without an intersection the result is an error, not the first element.
    pDoc->SetString(ScAddress(0, 7, 0),
                    u"=XLOOKUP('file:///extdata.fake'#Data.A1:A5;"
                    u"'file:///extdata.fake'#Data.A1:A5;"
                    u"'file:///extdata.fake'#Data.B1:B5)"_ustr);
    CPPUNIT_ASSERT_EQUAL(int(FormulaError::NoValue),
                         static_cast<int>(pDoc->GetFormulaCell(ScAddress(0, 7, 0))->GetErrCode()));

    // An entire column must not create a JumpMatrix over all of its rows.
    pDoc->SetString(ScAddress(0, 3, 0),
                    u"=XLOOKUP('file:///extdata.fake'#Data.A1:A1048576;"
                    u"'file:///extdata.fake'#Data.A1:A1048576;"
                    u"'file:///extdata.fake'#Data.B1:B1048576)"_ustr);
    CPPUNIT_ASSERT_EQUAL(40.0, pDoc->GetValue(ScAddress(0, 3, 0)));

    // A range that the formula position does not intersect is an error, as
    // for a sheet local range, and not the top left cell.
    pDoc->SetString(ScAddress(0, 8, 0), u"='file:///extdata.fake'#Data.A1:A5"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"#VALUE!"_ustr, pDoc->GetString(ScAddress(0, 8, 0)));

    // In array context the entire column is trimmed to the data area instead.
    ScMarkData aMark(pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);
    pDoc->InsertMatrixFormula(0, 5, 0, 5, aMark,
                              u"=XLOOKUP('file:///extdata.fake'#Data.A1:A1048576;"
                              u"'file:///extdata.fake'#Data.A1:A5;"
                              u"'file:///extdata.fake'#Data.B1:B5)"_ustr);
    const ScMatrix* pMat = pDoc->GetFormulaCell(ScAddress(0, 5, 0))->GetMatrix();
    CPPUNIT_ASSERT_MESSAGE("matrix expected", pMat != nullptr);
    SCSIZE nMatCols, nMatRows;
    pMat->GetDimensions(nMatCols, nMatRows);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("entire column not trimmed to the data area", SCSIZE(1),
                                 nMatCols);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("entire column not trimmed to the data area", SCSIZE(5),
                                 nMatRows);
    CPPUNIT_ASSERT_EQUAL(10.0, pDoc->GetValue(ScAddress(0, 5, 0)));
}

void TestFormula2::testExtRefEmptySearch(ScDocument* pDoc, ScDocument& rExtDoc)
{
    clearRange(pDoc, ScRange(0, 0, 0, 1, 9, 0));
    clearRange(&rExtDoc, ScRange(0, 0, 0, 1, 9, 0));

    // A1:A2 hold data, A3 stays empty, B3 marks the row.
    rExtDoc.SetValue(ScAddress(0, 0, 0), 1.0);
    rExtDoc.SetValue(ScAddress(0, 1, 0), 2.0);
    rExtDoc.SetValue(ScAddress(1, 2, 0), 99.0);

    // An empty search value finds an empty cell, here through a matrix.
    pDoc->SetString(ScAddress(0, 0, 0),
                    u"=XLOOKUP($B$9;'file:///extdata.fake'#Data.A1:A3;"
                    u"'file:///extdata.fake'#Data.B1:B3)"_ustr);
    CPPUNIT_ASSERT_EQUAL(99.0, pDoc->GetValue(ScAddress(0, 0, 0)));
}

void TestFormula2::testExtRefConcat(ScDocument* pDoc, ScDocument& rExtDoc)
{
    clearRange(pDoc, ScRange(0, 0, 0, 1, 9, 0));
    clearRange(&rExtDoc, ScRange(0, 0, 0, 1, 9, 0));

    sc::AutoCalcSwitch aACSwitch(*pDoc, true);

    // String and number
    rExtDoc.SetString(ScAddress(0, 0, 0), u"Answer: "_ustr);
    rExtDoc.SetValue(ScAddress(0, 1, 0), 42);

    // Concat operation should combine string and number converted to string
    pDoc->SetString(ScAddress(0, 0, 0),
                    u"='file:///extdata.fake'#Data.A1 & 'file:///extdata.fake'#Data.A2"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"Answer: 42"_ustr, pDoc->GetString(ScAddress(0, 0, 0)));
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testExternalRefFunctions)
{
#ifndef DISABLE_NAN_TESTS
    ScDocShellRef xExtDocSh = new ScDocShell;
    OUString aExtDocName(u"file:///extdata.fake"_ustr);
    SfxMedium* pMed = new SfxMedium(aExtDocName, StreamMode::STD_READWRITE);
    xExtDocSh->DoLoad(pMed);
    CPPUNIT_ASSERT_MESSAGE("external document instance not loaded.",
                           findLoadedDocShellByName(aExtDocName) != nullptr);

    ScExternalRefManager* pRefMgr = m_pDoc->GetExternalRefManager();
    CPPUNIT_ASSERT_MESSAGE("external reference manager doesn't exist.", pRefMgr);
    sal_uInt16 nFileId = pRefMgr->getExternalFileId(aExtDocName);
    const OUString* pFileName = pRefMgr->getExternalFileName(nFileId);
    CPPUNIT_ASSERT_MESSAGE("file name registration has somehow failed.", pFileName);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("file name registration has somehow failed.", aExtDocName,
                                 *pFileName);

    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn on auto calc.

    // Populate the external source document.
    ScDocument& rExtDoc = xExtDocSh->GetDocument();
    rExtDoc.InsertTab(0, u"Data"_ustr);
    double val = 1;
    rExtDoc.SetValue(0, 0, 0, val);
    // leave cell B1 empty.
    val = 2;
    rExtDoc.SetValue(0, 1, 0, val);
    rExtDoc.SetValue(1, 1, 0, val);
    val = 3;
    rExtDoc.SetValue(0, 2, 0, val);
    rExtDoc.SetValue(1, 2, 0, val);
    val = 4;
    rExtDoc.SetValue(0, 3, 0, val);
    rExtDoc.SetValue(1, 3, 0, val);

    m_pDoc->InsertTab(0, u"Test"_ustr);

    static const struct
    {
        const char* pFormula;
        double fResult;
    } aChecks[] = {
        { "=SUM('file:///extdata.fake'#Data.A1:A4)", 10 },
        { "=SUM('file:///extdata.fake'#Data.B1:B4)", 9 },
        { "=AVERAGE('file:///extdata.fake'#Data.A1:A4)", 2.5 },
        { "=AVERAGE('file:///extdata.fake'#Data.B1:B4)", 3 },
        { "=COUNT('file:///extdata.fake'#Data.A1:A4)", 4 },
        { "=COUNT('file:///extdata.fake'#Data.B1:B4)", 3 },
        // Should not crash, MUST be 0,m_pDoc->MaxRow() and/or 0,m_pDoc->MaxCol() range (here both)
        // to yield a result instead of 1x1 error matrix.
        { "=SUM('file:///extdata.fake'#Data.1:1048576)", 19 }
    };

    for (size_t i = 0; i < SAL_N_ELEMENTS(aChecks); ++i)
    {
        m_pDoc->SetString(0, 0, 0, OUString::createFromAscii(aChecks[i].pFormula));
        val = m_pDoc->GetValue(0, 0, 0);
        CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("unexpected result involving external ranges.",
                                             aChecks[i].fResult, val, 1e-15);
    }

    // A huge external range should not crash, the matrix generated from the
    // external range reference should be 1x1 and have one error value.
    // XXX NOTE: in case we supported sparse matrix that can hold this large
    // areas these tests may be adapted.
    m_pDoc->SetString(0, 0, 0, u"=SUM('file:///extdata.fake'#Data.B1:AMJ1048575)"_ustr);
    ScFormulaCell* pFC = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    FormulaError nErr = pFC->GetErrCode();
    CPPUNIT_ASSERT_EQUAL_MESSAGE(
        "huge external range reference expected to yield FormulaError::MatrixSize",
        int(FormulaError::MatrixSize), static_cast<int>(nErr));

    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);
    m_pDoc->InsertMatrixFormula(0, 0, 0, 0, aMark,
                                u"'file:///extdata.fake'#Data.B1:AMJ1048575"_ustr);
    pFC = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    nErr = pFC->GetErrCode();
    CPPUNIT_ASSERT_EQUAL_MESSAGE(
        "huge external range reference expected to yield FormulaError::MatrixSize",
        int(FormulaError::MatrixSize), static_cast<int>(nErr));
    SCSIZE nMatCols, nMatRows;
    const ScMatrix* pMat = pFC->GetMatrix();
    CPPUNIT_ASSERT_MESSAGE("matrix expected", pMat != nullptr);
    pMat->GetDimensions(nMatCols, nMatRows);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("1x1 matrix expected", SCSIZE(1), nMatCols);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("1x1 matrix expected", SCSIZE(1), nMatRows);

    pRefMgr->clearCache(nFileId);
    testExtRefFuncT(m_pDoc, rExtDoc);
    testExtRefFuncOFFSET(m_pDoc, rExtDoc);
    testExtRefFuncVLOOKUP(m_pDoc, rExtDoc);
    testExtRefImplicitIntersection(m_pDoc, rExtDoc);
    testExtRefEmptySearch(m_pDoc, rExtDoc);
    testExtRefConcat(m_pDoc, rExtDoc);

    // Unload the external document shell.
    xExtDocSh->DoClose();
    CPPUNIT_ASSERT_MESSAGE("external document instance should have been unloaded.",
                           !findLoadedDocShellByName(aExtDocName));

    m_pDoc->DeleteTab(0);
#endif
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testExternalRefUnresolved)
{
#if !defined(_WIN32) //FIXME
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn on auto calc.
    m_pDoc->InsertTab(0, u"Test"_ustr);

    // Test error propagation of unresolved (not existing document) external
    // references. Well, let's hope no build machine has such file with sheet...

    std::vector<std::vector<const char*>> aData = {
        { "='file:///NonExistingFilePath/AnyName.ods'#$NoSuchSheet.A1" },
        { "='file:///NonExistingFilePath/AnyName.ods'#$NoSuchSheet.A1+23" },
        { "='file:///NonExistingFilePath/AnyName.ods'#$NoSuchSheet.A1&\"W\"" },
        { "=ISREF('file:///NonExistingFilePath/AnyName.ods'#$NoSuchSheet.A1)" },
        { "=ISERROR('file:///NonExistingFilePath/AnyName.ods'#$NoSuchSheet.A1)" },
        { "=ISERR('file:///NonExistingFilePath/AnyName.ods'#$NoSuchSheet.A1)" },
        { "=ISBLANK('file:///NonExistingFilePath/AnyName.ods'#$NoSuchSheet.A1)" },
        { "=ISNUMBER('file:///NonExistingFilePath/AnyName.ods'#$NoSuchSheet.A1)" },
        { "=ISTEXT('file:///NonExistingFilePath/AnyName.ods'#$NoSuchSheet.A1)" },
        { "=ISNUMBER('file:///NonExistingFilePath/AnyName.ods'#$NoSuchSheet.A1+23)" },
        { "=ISTEXT('file:///NonExistingFilePath/AnyName.ods'#$NoSuchSheet.A1&\"W\")" },
        { "='file:///NonExistingFilePath/AnyName.ods'#$NoSuchSheet.A1=0" },
        { "='file:///NonExistingFilePath/AnyName.ods'#$NoSuchSheet.A1=\"\"" },
        { "=INDIRECT(\"'file:///NonExistingFilePath/AnyName.ods'#$NoSuchSheet.A1\")" },
        { "='file:///NonExistingFilePath/AnyName.ods'#$NoSuchSheet.A1:A2" },
        { "='file:///NonExistingFilePath/AnyName.ods'#$NoSuchSheet.A1:A2+23" },
        { "='file:///NonExistingFilePath/AnyName.ods'#$NoSuchSheet.A1:A2&\"W\"" },
        { "=ISREF('file:///NonExistingFilePath/AnyName.ods'#$NoSuchSheet.A1:A2)" },
        { "=ISERROR('file:///NonExistingFilePath/AnyName.ods'#$NoSuchSheet.A1:A2)" },
        { "=ISERR('file:///NonExistingFilePath/AnyName.ods'#$NoSuchSheet.A1:A2)" },
        { "=ISBLANK('file:///NonExistingFilePath/AnyName.ods'#$NoSuchSheet.A1:A2)" },
        { "=ISNUMBER('file:///NonExistingFilePath/AnyName.ods'#$NoSuchSheet.A1:A2)" },
        { "=ISTEXT('file:///NonExistingFilePath/AnyName.ods'#$NoSuchSheet.A1:A2)" },
        { "=ISNUMBER('file:///NonExistingFilePath/AnyName.ods'#$NoSuchSheet.A1:A2+23)" },
        { "=ISTEXT('file:///NonExistingFilePath/AnyName.ods'#$NoSuchSheet.A1:A2&\"W\")" },
        // TODO: gives Err:504 FIXME { "='file:///NonExistingFilePath/AnyName.ods'#$NoSuchSheet.A1:A2=0" },
        // TODO: gives Err:504 FIXME { "='file:///NonExistingFilePath/AnyName.ods'#$NoSuchSheet.A1:A2=\"\"" },
        { "=INDIRECT(\"'file:///NonExistingFilePath/AnyName.ods'#$NoSuchSheet.A1:A2\")" },
    };

    ScAddress aPos(0, 0, 0);
    ScRange aRange = insertRangeData(m_pDoc, aPos, aData);
    CPPUNIT_ASSERT_EQUAL(aPos, aRange.aStart);

    std::vector<std::vector<const char*>> aOutputCheck = {
        { "#REF!" }, // plain single ref
        { "#REF!" }, // +23
        { "#REF!" }, // &"W"
        { "FALSE" }, // ISREF
        { "TRUE" }, // ISERROR
        { "TRUE" }, // ISERR
        { "FALSE" }, // ISBLANK
        { "FALSE" }, // ISNUMBER
        { "FALSE" }, // ISTEXT
        { "FALSE" }, // ISNUMBER
        { "FALSE" }, // ISTEXT
        { "#REF!" }, // =0
        { "#REF!" }, // =""
        { "#REF!" }, // INDIRECT
        { "#REF!" }, // A1:A2 range
        { "#REF!" }, // +23
        { "#REF!" }, // &"W"
        { "FALSE" }, // ISREF
        { "TRUE" }, // ISERROR
        { "TRUE" }, // ISERR
        { "FALSE" }, // ISBLANK
        { "FALSE" }, // ISNUMBER
        { "FALSE" }, // ISTEXT
        { "FALSE" }, // ISNUMBER
        { "FALSE" }, // ISTEXT
        // TODO: gives Err:504 FIXME { "#REF!" },    // =0
        // TODO: gives Err:504 FIXME { "#REF!" },    // =""
        { "#REF!" }, // INDIRECT
    };

    bool bSuccess
        = checkOutput(m_pDoc, aRange, aOutputCheck, "Check unresolved external reference.");
    CPPUNIT_ASSERT_MESSAGE("Unresolved reference check failed", bSuccess);

    m_pDoc->DeleteTab(0);
#endif
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testMatrixArithmeticMismatchedExtent)
{
    // Range arithmetic between operands of unequal non-broadcast
    // lengths extends the result to the longer length and fills the
    // slots past the shorter operand with #N/A.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Test"_ustr);

    m_pDoc->SetValue(ScAddress(0, 0, 0), 2.0);
    m_pDoc->SetValue(ScAddress(0, 1, 0), 4.0);
    m_pDoc->SetValue(ScAddress(0, 2, 0), 7.0);
    m_pDoc->SetValue(ScAddress(0, 3, 0), 7.0);

    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);
    m_pDoc->InsertMatrixFormula(1, 0, 1, 3, aMark, u"=A1:A4 * {1|2|3}"_ustr);

    CPPUNIT_ASSERT_EQUAL(2.0, m_pDoc->GetValue(ScAddress(1, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(8.0, m_pDoc->GetValue(ScAddress(1, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(21.0, m_pDoc->GetValue(ScAddress(1, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(FormulaError::NotAvailable, m_pDoc->GetErrCode(ScAddress(1, 3, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testMatrixConcatMismatchedExtent)
{
    // String concatenation of two two-dimensional ranges of unequal
    // length extends the result to the longer range. Where the two
    // ranges overlap the cells join together. The rows past the shorter
    // operand have no partner to join and stay empty.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Test"_ustr);

    // First operand A1:B3, three rows by two columns.
    m_pDoc->SetString(ScAddress(0, 0, 0), u"a"_ustr);
    m_pDoc->SetString(ScAddress(1, 0, 0), u"b"_ustr);
    m_pDoc->SetString(ScAddress(0, 1, 0), u"c"_ustr);
    m_pDoc->SetString(ScAddress(1, 1, 0), u"d"_ustr);
    m_pDoc->SetString(ScAddress(0, 2, 0), u"e"_ustr);
    m_pDoc->SetString(ScAddress(1, 2, 0), u"f"_ustr);

    // Second operand D1:E2, two rows by two columns, one row shorter.
    m_pDoc->SetString(ScAddress(3, 0, 0), u"1"_ustr);
    m_pDoc->SetString(ScAddress(4, 0, 0), u"2"_ustr);
    m_pDoc->SetString(ScAddress(3, 1, 0), u"3"_ustr);
    m_pDoc->SetString(ScAddress(4, 1, 0), u"4"_ustr);

    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);
    m_pDoc->InsertMatrixFormula(6, 0, 7, 2, aMark, u"=A1:B3&D1:E2"_ustr);

    CPPUNIT_ASSERT_EQUAL(u"a1"_ustr, m_pDoc->GetString(ScAddress(6, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"b2"_ustr, m_pDoc->GetString(ScAddress(7, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"c3"_ustr, m_pDoc->GetString(ScAddress(6, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u"d4"_ustr, m_pDoc->GetString(ScAddress(7, 1, 0)));
    // The third row is past the second operand, so those cells stay empty.
    CPPUNIT_ASSERT_EQUAL(OUString(), m_pDoc->GetString(ScAddress(6, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(OUString(), m_pDoc->GetString(ScAddress(7, 2, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testMatrixOp)
{
    m_pDoc->InsertTab(0, u"Test"_ustr);

    for (SCROW nRow = 0; nRow < 4; ++nRow)
    {
        m_pDoc->SetValue(0, nRow, 0, nRow);
    }
    m_pDoc->SetValue(1, 0, 0, 2.0);
    m_pDoc->SetValue(3, 0, 0, 1.0);
    m_pDoc->SetValue(3, 1, 0, 2.0);
    m_pDoc->SetString(2, 0, 0, u"=SUMPRODUCT((A1:A4)*B1+D1)"_ustr);
    m_pDoc->SetString(2, 1, 0, u"=SUMPRODUCT((A1:A4)*B1-D2)"_ustr);

    double nVal = m_pDoc->GetValue(2, 0, 0);
    CPPUNIT_ASSERT_EQUAL(16.0, nVal);

    nVal = m_pDoc->GetValue(2, 1, 0);
    CPPUNIT_ASSERT_EQUAL(4.0, nVal);

    m_pDoc->SetString(4, 0, 0, u"=SUMPRODUCT({1;2;4}+8)"_ustr);
    m_pDoc->SetString(4, 1, 0, u"=SUMPRODUCT(8+{1;2;4})"_ustr);
    m_pDoc->SetString(4, 2, 0, u"=SUMPRODUCT({1;2;4}-8)"_ustr);
    m_pDoc->SetString(4, 3, 0, u"=SUMPRODUCT(8-{1;2;4})"_ustr);
    m_pDoc->SetString(4, 4, 0, u"=SUMPRODUCT({1;2;4}+{8;16;32})"_ustr);
    m_pDoc->SetString(4, 5, 0, u"=SUMPRODUCT({8;16;32}+{1;2;4})"_ustr);
    m_pDoc->SetString(4, 6, 0, u"=SUMPRODUCT({1;2;4}-{8;16;32})"_ustr);
    m_pDoc->SetString(4, 7, 0, u"=SUMPRODUCT({8;16;32}-{1;2;4})"_ustr);
    double fResult[8] = { 31.0, 31.0, -17.0, 17.0, 63.0, 63.0, -49.0, 49.0 };
    for (size_t i = 0; i < SAL_N_ELEMENTS(fResult); ++i)
    {
        CPPUNIT_ASSERT_EQUAL(fResult[i], m_pDoc->GetValue(4, i, 0));
    }

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncRangeOp)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn on auto calc.

    m_pDoc->InsertTab(0, u"Sheet1"_ustr);
    m_pDoc->InsertTab(1, u"Sheet2"_ustr);
    m_pDoc->InsertTab(2, u"Sheet3"_ustr);

    // Sheet1.B1:B3
    m_pDoc->SetValue(1, 0, 0, 1.0);
    m_pDoc->SetValue(1, 1, 0, 2.0);
    m_pDoc->SetValue(1, 2, 0, 4.0);
    // Sheet2.B1:B3
    m_pDoc->SetValue(1, 0, 1, 8.0);
    m_pDoc->SetValue(1, 1, 1, 16.0);
    m_pDoc->SetValue(1, 2, 1, 32.0);
    // Sheet3.B1:B3
    m_pDoc->SetValue(1, 0, 2, 64.0);
    m_pDoc->SetValue(1, 1, 2, 128.0);
    m_pDoc->SetValue(1, 2, 2, 256.0);

    // Range operator should extend concatenated literal references during
    // parse time already, so with this we can test ScComplexRefData::Extend()

    // Current sheet is Sheet1, so B1:B2 implies relative Sheet1.B1:B2

    ScAddress aPos(0, 0, 0);
    m_pDoc->SetString(aPos, u"=SUM(B1:B2:B3)"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Wrong formula.", u"=SUM(B1:B3)"_ustr,
                                 m_pDoc->GetFormula(aPos.Col(), aPos.Row(), aPos.Tab()));
    CPPUNIT_ASSERT_EQUAL(7.0, m_pDoc->GetValue(aPos));

    aPos.IncRow();
    m_pDoc->SetString(aPos, u"=SUM(B1:B3:B2)"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Wrong formula.", u"=SUM(B1:B3)"_ustr,
                                 m_pDoc->GetFormula(aPos.Col(), aPos.Row(), aPos.Tab()));
    CPPUNIT_ASSERT_EQUAL(7.0, m_pDoc->GetValue(aPos));

    aPos.IncRow();
    m_pDoc->SetString(aPos, u"=SUM(B2:B3:B1)"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Wrong formula.", u"=SUM(B1:B3)"_ustr,
                                 m_pDoc->GetFormula(aPos.Col(), aPos.Row(), aPos.Tab()));
    CPPUNIT_ASSERT_EQUAL(7.0, m_pDoc->GetValue(aPos));

    aPos.IncRow();
    m_pDoc->SetString(aPos, u"=SUM(Sheet2.B1:B2:B3)"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Wrong formula.", u"=SUM(Sheet2.B1:B3)"_ustr,
                                 m_pDoc->GetFormula(aPos.Col(), aPos.Row(), aPos.Tab()));
    CPPUNIT_ASSERT_EQUAL(56.0, m_pDoc->GetValue(aPos));

    aPos.IncRow();
    m_pDoc->SetString(aPos, u"=SUM(B2:B2:Sheet1.B2)"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Wrong formula.", u"=SUM(Sheet1.B2:B2)"_ustr,
                                 m_pDoc->GetFormula(aPos.Col(), aPos.Row(), aPos.Tab()));
    CPPUNIT_ASSERT_EQUAL(2.0, m_pDoc->GetValue(aPos));

    aPos.IncRow();
    m_pDoc->SetString(aPos, u"=SUM(B2:B3:Sheet2.B1)"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Wrong formula.", u"=SUM(Sheet1.B1:Sheet2.B3)"_ustr,
                                 m_pDoc->GetFormula(aPos.Col(), aPos.Row(), aPos.Tab()));
    CPPUNIT_ASSERT_EQUAL(63.0, m_pDoc->GetValue(aPos));

    aPos.IncRow();
    m_pDoc->SetString(aPos, u"=SUM(Sheet1.B1:Sheet2.B2:Sheet3.B3)"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Wrong formula.", u"=SUM(Sheet1.B1:Sheet3.B3)"_ustr,
                                 m_pDoc->GetFormula(aPos.Col(), aPos.Row(), aPos.Tab()));
    CPPUNIT_ASSERT_EQUAL(511.0, m_pDoc->GetValue(aPos));

    // B1:Sheet2.B2 would be ambiguous, Sheet1.B1:Sheet2.B2 or Sheet2.B1:B2
    // The actual representation of the error case may change, so this test may
    // have to be adapted.
    aPos.IncRow();
    m_pDoc->SetString(aPos, u"=SUM(B1:Sheet2.B2:Sheet3.B3)"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Wrong formula.", u"=SUM(b1:sheet2.b2:Sheet3.B3)"_ustr,
                                 m_pDoc->GetFormula(aPos.Col(), aPos.Row(), aPos.Tab()));
    CPPUNIT_ASSERT_EQUAL(u"#NAME?"_ustr, m_pDoc->GetString(aPos));

    aPos.IncRow();
    m_pDoc->SetString(aPos, u"=SUM(Sheet1.B1:Sheet3.B2:Sheet2.B3)"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Wrong formula.", u"=SUM(Sheet1.B1:Sheet3.B3)"_ustr,
                                 m_pDoc->GetFormula(aPos.Col(), aPos.Row(), aPos.Tab()));
    CPPUNIT_ASSERT_EQUAL(511.0, m_pDoc->GetValue(aPos));

    aPos.IncRow();
    m_pDoc->SetString(aPos, u"=SUM(B$2:B$2:B2)"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Wrong formula.", u"=SUM(B$2:B2)"_ustr,
                                 m_pDoc->GetFormula(aPos.Col(), aPos.Row(), aPos.Tab()));
    CPPUNIT_ASSERT_EQUAL(2.0, m_pDoc->GetValue(aPos));

    m_pDoc->DeleteTab(2);
    m_pDoc->DeleteTab(1);
    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncFORMULA)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn on auto calc.

    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    // Data in B1:D3
    std::vector<std::vector<const char*>> aData = {
        { "=A1", "=FORMULA(B1)", "=FORMULA(B1:B3)" },
        { nullptr, "=FORMULA(B2)", "=FORMULA(B1:B3)" },
        { "=A3", "=FORMULA(B3)", "=FORMULA(B1:B3)" },
    };

    ScAddress aPos(1, 0, 0);
    ScRange aRange = insertRangeData(m_pDoc, aPos, aData);
    CPPUNIT_ASSERT_EQUAL(aPos, aRange.aStart);

    // Checks of C1:D3, where Cy==Dy, and D4:D6
    const char* aChecks[] = {
        "=A1",
        "#N/A",
        "=A3",
    };
    for (size_t i = 0; i < SAL_N_ELEMENTS(aChecks); ++i)
    {
        CPPUNIT_ASSERT_EQUAL(OUString::createFromAscii(aChecks[i]), m_pDoc->GetString(2, i, 0));
        CPPUNIT_ASSERT_EQUAL(OUString::createFromAscii(aChecks[i]), m_pDoc->GetString(3, i, 0));
    }

    // Matrix in D4:D6, no intersection with B1:B3
    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);
    m_pDoc->InsertMatrixFormula(3, 3, 3, 5, aMark, u"=FORMULA(B1:B3)"_ustr);
    for (size_t i = 0; i < SAL_N_ELEMENTS(aChecks); ++i)
    {
        CPPUNIT_ASSERT_EQUAL(OUString::createFromAscii(aChecks[i]), m_pDoc->GetString(3, i + 3, 0));
    }

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncTableRefEscapedAt)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn on auto calc.

    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    ScDBCollection* pDBs = m_pDoc->GetDBCollection();
    CPPUNIT_ASSERT_MESSAGE("Failed to fetch DB collection object.", pDBs);
    std::unique_ptr<ScDBData> pData(new ScDBData(u"table"_ustr, 0, 0, 0, 1, 2));
    CPPUNIT_ASSERT_MESSAGE("Failed to insert \"table\" database range.",
                           pDBs->getNamedDBs().insert(std::move(pData)));

    const std::vector<std::vector<const char*>> aData
        = { { "@foo", "Header2" }, { "1", "2" }, { "4", "8" } };
    const ScAddress aTablePos(0, 0, 0);
    CPPUNIT_ASSERT_EQUAL(aTablePos, insertRangeData(m_pDoc, aTablePos, aData).aStart);

    // MSO reads an unescaped '@' as its shorthand for [#This Row], so a column whose name
    // holds one is addressed with the '@' escaped.
    const ScAddress aPos(3, 1, 0);
    m_pDoc->SetString(aPos, u"=SUM(table[['@foo]])"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"5"_ustr, m_pDoc->GetString(aPos));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(table[['@foo]])"_ustr, m_pDoc->GetFormula(3, 1, 0));

    // '@' is normalised away on input, so both spellings store the same tokens. The UI
    // shows MSO's shorthand, the OOXML export keeps the long form.
    for (const char* pInput : { "=SUM(table[@Header2])", "=SUM(table[@[Header2]])",
                                "=SUM(table[[#This Row];[Header2]])" })
    {
        const ScAddress aAtPos(4, 1, 0);
        m_pDoc->SetString(aAtPos, OUString::createFromAscii(pInput));
        CPPUNIT_ASSERT_EQUAL_MESSAGE(pInput, u"2"_ustr, m_pDoc->GetString(aAtPos));
        CPPUNIT_ASSERT_EQUAL_MESSAGE(pInput, u"=SUM(table[@Header2])"_ustr,
                                     m_pDoc->GetFormula(4, 1, 0));
        const ScFormulaCell* pFC = m_pDoc->GetFormulaCell(aAtPos);
        CPPUNIT_ASSERT(pFC);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(pInput, u"=SUM(table[[#This Row],[Header2]])"_ustr,
                                     pFC->GetFormula(formula::FormulaGrammar::GRAM_OOXML));
    }

    // MSO brackets both columns of a range: =SUM(Table2[@[a b]:[a'#b]]).
    const ScAddress aRangePos(6, 1, 0);
    m_pDoc->SetString(aRangePos, u"=SUM(table[[#This Row];['@foo]:[Header2]])"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"3"_ustr, m_pDoc->GetString(aRangePos));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(table[@['@foo]:[Header2]])"_ustr, m_pDoc->GetFormula(6, 1, 0));

    // A column name carrying an escape has to keep its brackets, MSO rejects [@a'#b].
    const ScAddress aEscPos(5, 1, 0);
    m_pDoc->SetString(aEscPos, u"=SUM(table[[#This Row];['@foo]])"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"1"_ustr, m_pDoc->GetString(aEscPos));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(table[@['@foo]])"_ustr, m_pDoc->GetFormula(5, 1, 0));

    // A name that is no column of the table has to report that, the bracket the shorthand
    // injected is closed either way.
    const ScAddress aBadPos(7, 1, 0);
    m_pDoc->SetString(aBadPos, u"=SUM(table[@Nosuch])"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"#NAME?"_ustr, m_pDoc->GetString(aBadPos));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncTableRef)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn on auto calc.

    m_pDoc->InsertTab(0, u"Sheet1"_ustr);
    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);
    ScDocFunc& rDocFunc = m_xDocShell->GetDocFunc();

    {
        ScDBCollection* pDBs = m_pDoc->GetDBCollection();
        CPPUNIT_ASSERT_MESSAGE("Failed to fetch DB collection object.", pDBs);

        // Insert "table" database range definition for A1:B4, with default
        // HasHeader=true and HasTotals=false.
        std::unique_ptr<ScDBData> pData(new ScDBData(u"table"_ustr, 0, 0, 0, 1, 3));
        bool bInserted = pDBs->getNamedDBs().insert(std::move(pData));
        CPPUNIT_ASSERT_MESSAGE("Failed to insert \"table\" database range.", bInserted);
    }

    {
        // Populate "table" database range with headers and data in A1:B4
        std::vector<std::vector<const char*>> aData
            = { { "Header1", "Header2" }, { "1", "2" }, { "4", "8" }, { "16", "32" } };
        ScAddress aPos(0, 0, 0);
        ScRange aRange = insertRangeData(m_pDoc, aPos, aData);
        CPPUNIT_ASSERT_EQUAL(aPos, aRange.aStart);
    }

    // Named expressions that use Table structured references.
    /* TODO: should the item/header separator really be equal to the parameter
     * separator, thus be locale dependent and ';' semicolon here, or should it
     * be a fixed ',' comma instead? */
    static const struct
    {
        const char* pName;
        const char* pExpr;
        const char*
            pCounta; // expected result when used in row 2 (first data row) as argument to COUNTA()
        const char*
            pSum3; // expected result when used in row 3 (second data row) as argument to SUM().
        const char*
            pSum4; // expected result when used in row 4 (third data row) as argument to SUM().
        const char*
            pSumX; // expected result when used in row 5 (non-intersecting) as argument to SUM().
    } aNames[]
        = { { "all", "table[[#All]]", "8", "63", "63", "63" },
            { "data_implicit", "table[]", "6", "63", "63", "63" },
            { "data", "table[[#Data]]", "6", "63", "63", "63" },
            { "headers", "table[[#Headers]]", "2", "0", "0", "0" },
            { "header1", "table[[Header1]]", "3", "21", "21", "21" },
            { "header2", "table[[Header2]]", "3", "42", "42", "42" },
            { "data_header1", "table[[#Data];[Header1]]", "3", "21", "21", "21" },
            { "data_header2", "table[[#Data];[Header2]]", "3", "42", "42", "42" },
            { "this_row", "table[[#This Row]]", "2", "12", "48", "#VALUE!" },
            { "this_row_header1", "table[[#This Row];[Header1]]", "1", "4", "16", "#VALUE!" },
            { "this_row_header2", "table[[#This Row];[Header2]]", "1", "8", "32", "#VALUE!" },
            { "this_row_range_header_1_to_2", "table[[#This Row];[Header1]:[Header2]]", "2", "12",
              "48", "#VALUE!" },
            // '@' is MSO's shorthand for [#This Row] and must give the same results.
            { "at_header1", "table[@Header1]", "1", "4", "16", "#VALUE!" },
            { "at_header2", "table[@Header2]", "1", "8", "32", "#VALUE!" },
            { "at_bracketed_header1", "table[@[Header1]]", "1", "4", "16", "#VALUE!" },
            { "at_range_header_1_to_2", "table[@[Header1]:[Header2]]", "2", "12", "48",
              "#VALUE!" } };

    {
        // Insert named expressions.
        ScRangeName& rGlobalNames = m_pDoc->GetRangeName();

        for (size_t i = 0; i < SAL_N_ELEMENTS(aNames); ++i)
        {
            // Choose base position that does not intersect with the database
            // range definition to test later use of [#This Row] results in
            // proper rows.
            ScRangeData* pName
                = new ScRangeData(*m_pDoc, OUString::createFromAscii(aNames[i].pName),
                                  OUString::createFromAscii(aNames[i].pExpr), ScAddress(2, 4, 0),
                                  ScRangeData::Type::Name, formula::FormulaGrammar::GRAM_NATIVE);
            bool bInserted = rGlobalNames.insert(std::unique_ptr<ScRangeData>(pName));
            CPPUNIT_ASSERT_MESSAGE(OString(OString::Concat("Failed to insert named expression ")
                                           + aNames[i].pName + ".")
                                       .getStr(),
                                   bInserted);
        }
    }

    // Use the named expressions in COUNTA() formulas, on row 2 that intersects.
    for (size_t i = 0; i < SAL_N_ELEMENTS(aNames); ++i)
    {
        OUString aFormula("=COUNTA(" + OUString::createFromAscii(aNames[i].pName) + ")");
        ScAddress aPos(3 + i, 1, 0);
        m_pDoc->SetString(aPos, aFormula);
        // For easier "debugability" have position and formula in assertion.
        OUString aPrefix(aPos.Format(ScRefFlags::VALID) + " " + aFormula + " : ");
        CPPUNIT_ASSERT_EQUAL(OUString(aPrefix + OUString::createFromAscii(aNames[i].pCounta)),
                             OUString(aPrefix + m_pDoc->GetString(aPos)));
    }

    // Use the named expressions in SUM() formulas, on row 3 that intersects.
    for (size_t i = 0; i < SAL_N_ELEMENTS(aNames); ++i)
    {
        OUString aFormula("=SUM(" + OUString::createFromAscii(aNames[i].pName) + ")");
        ScAddress aPos(3 + i, 2, 0);
        m_pDoc->SetString(aPos, aFormula);
        // For easier "debugability" have position and formula in assertion.
        OUString aPrefix(aPos.Format(ScRefFlags::VALID) + " " + aFormula + " : ");
        CPPUNIT_ASSERT_EQUAL(OUString(aPrefix + OUString::createFromAscii(aNames[i].pSum3)),
                             OUString(aPrefix + m_pDoc->GetString(aPos)));
    }

    // Use the named expressions in SUM() formulas, on row 4 that intersects.
    for (size_t i = 0; i < SAL_N_ELEMENTS(aNames); ++i)
    {
        OUString aFormula("=SUM(" + OUString::createFromAscii(aNames[i].pName) + ")");
        ScAddress aPos(3 + i, 3, 0);
        m_pDoc->SetString(aPos, aFormula);
        // For easier "debugability" have position and formula in assertion.
        OUString aPrefix(aPos.Format(ScRefFlags::VALID) + " " + aFormula + " : ");
        CPPUNIT_ASSERT_EQUAL(OUString(aPrefix + OUString::createFromAscii(aNames[i].pSum4)),
                             OUString(aPrefix + m_pDoc->GetString(aPos)));
    }

    // Use the named expressions in SUM() formulas, on row 5 that does not intersect.
    for (size_t i = 0; i < SAL_N_ELEMENTS(aNames); ++i)
    {
        OUString aFormula("=SUM(" + OUString::createFromAscii(aNames[i].pName) + ")");
        ScAddress aPos(3 + i, 4, 0);
        m_pDoc->SetString(aPos, aFormula);
        // For easier "debugability" have position and formula in assertion.
        OUString aPrefix(aPos.Format(ScRefFlags::VALID) + " " + aFormula + " : ");
        CPPUNIT_ASSERT_EQUAL(OUString(aPrefix + OUString::createFromAscii(aNames[i].pSumX)),
                             OUString(aPrefix + m_pDoc->GetString(aPos)));
    }

    // Insert a column at column B to extend database range from column A,B to
    // A,B,C. Use ScDocFunc so RefreshDirtyTableColumnNames() is called.
    rDocFunc.InsertCells(ScRange(1, 0, 0, 1, m_pDoc->MaxRow(), 0), &aMark, INS_INSCOLS_BEFORE,
                         false, true);

    // Re-verify the named expression in SUM() formula, on row 4 that
    // intersects, now starting at column E, still works.
    m_pDoc->CalcAll();
    for (size_t i = 0; i < SAL_N_ELEMENTS(aNames); ++i)
    {
        OUString aFormula("=SUM(" + OUString::createFromAscii(aNames[i].pName) + ")");
        ScAddress aPos(4 + i, 3, 0);
        // For easier "debugability" have position and formula in assertion.
        OUString aPrefix(aPos.Format(ScRefFlags::VALID) + " " + aFormula + " : ");
        CPPUNIT_ASSERT_EQUAL(OUString(aPrefix + OUString::createFromAscii(aNames[i].pSum4)),
                             OUString(aPrefix + m_pDoc->GetString(aPos)));
    }

    const char* pColumn2Formula = "=SUM(table[[#Data];[Column2]])";
    {
        // Populate "table" database range with empty header and data in newly
        // inserted column, B1:B4 plus a table formula in B6. The empty header
        // should result in the internal table column name "Column2" that is
        // used in the formula.
        std::vector<std::vector<const char*>> aData
            = { { "" }, { "64" }, { "128" }, { "256" }, { "" }, { pColumn2Formula } };
        ScAddress aPos(1, 0, 0);
        ScRange aRange = insertRangeData(m_pDoc, aPos, aData);
        CPPUNIT_ASSERT_EQUAL(aPos, aRange.aStart);
    }

    // Verify the formula result in B6 (64+128+256=448).
    {
        OUString aFormula(OUString::createFromAscii(pColumn2Formula));
        ScAddress aPos(1, 5, 0);
        OUString aPrefix(aPos.Format(ScRefFlags::VALID) + " " + aFormula + " : ");
        CPPUNIT_ASSERT_EQUAL(OUString(aPrefix + "448"),
                             OUString(aPrefix + m_pDoc->GetString(aPos)));
    }

    // Set header in column B. Use ScDocFunc to have table column names refreshed.
    rDocFunc.SetStringCell(ScAddress(1, 0, 0), u"NewHeader"_ustr, true);
    // Verify that formula adapted using the updated table column names.
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Wrong formula", u"=SUM(table[[#Data];[NewHeader]])"_ustr,
                                 m_pDoc->GetFormula(1, 5, 0));

    // Set header in column A to identical string. Internal table column name
    // for B should get a "2" appended.
    rDocFunc.SetStringCell(ScAddress(0, 0, 0), u"NewHeader"_ustr, true);
    // Verify that formula adapted using the updated table column names.
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Wrong formula", u"=SUM(table[[#Data];[NewHeader2]])"_ustr,
                                 m_pDoc->GetFormula(1, 5, 0));

    // Set header in column B to empty string, effectively clearing the cell.
    rDocFunc.SetStringCell(ScAddress(1, 0, 0), u""_ustr, true);
    // Verify that formula is still using the previous table column name.
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Wrong formula", u"=SUM(table[[#Data];[NewHeader2]])"_ustr,
                                 m_pDoc->GetFormula(1, 5, 0));

    // === header-less ===

    {
        ScDBCollection* pDBs = m_pDoc->GetDBCollection();
        CPPUNIT_ASSERT_MESSAGE("Failed to fetch DB collection object.", pDBs);

        // Insert "headerless" database range definition for E10:F12, without headers.
        std::unique_ptr<ScDBData> pData(new ScDBData(u"hltable"_ustr, 0, 4, 9, 5, 11, true, false));
        bool bInserted = pDBs->getNamedDBs().insert(std::move(pData));
        CPPUNIT_ASSERT_MESSAGE("Failed to insert \"hltable\" database range.", bInserted);
    }

    {
        // Populate "hltable" database range with data in E10:F12
        std::vector<std::vector<const char*>> aData
            = { { "1", "2" }, { "4", "8" }, { "16", "32" } };
        ScAddress aPos(4, 9, 0);
        ScRange aRange = insertRangeData(m_pDoc, aPos, aData);
        CPPUNIT_ASSERT_EQUAL(aPos, aRange.aStart);
    }

    // Named expressions that use header-less Table structured references.
    static const struct
    {
        const char* pName;
        const char* pExpr;
        const char*
            pCounta; // expected result when used in row 10 (first data row) as argument to COUNTA()
        const char*
            pSum3; // expected result when used in row 11 (second data row) as argument to SUM().
        const char*
            pSum4; // expected result when used in row 12 (third data row) as argument to SUM().
        const char*
            pSumX; // expected result when used in row 13 (non-intersecting) as argument to SUM().
    } aHlNames[]
        = { { "hl_all", "hltable[[#All]]", "6", "63", "63", "63" },
            { "hl_data_implicit", "hltable[]", "6", "63", "63", "63" },
            { "hl_data", "hltable[[#Data]]", "6", "63", "63", "63" },
            { "hl_headers", "hltable[[#Headers]]", "1", "#REF!", "#REF!", "#REF!" },
            { "hl_column1", "hltable[[Column1]]", "3", "21", "21", "21" },
            { "hl_column2", "hltable[[Column2]]", "3", "42", "42", "42" },
            { "hl_data_column1", "hltable[[#Data];[Column1]]", "3", "21", "21", "21" },
            { "hl_data_column2", "hltable[[#Data];[Column2]]", "3", "42", "42", "42" },
            { "hl_this_row", "hltable[[#This Row]]", "2", "12", "48", "#VALUE!" },
            { "hl_this_row_column1", "hltable[[#This Row];[Column1]]", "1", "4", "16", "#VALUE!" },
            { "hl_this_row_column2", "hltable[[#This Row];[Column2]]", "1", "8", "32", "#VALUE!" },
            { "hl_this_row_range_column_1_to_2", "hltable[[#This Row];[Column1]:[Column2]]", "2",
              "12", "48", "#VALUE!" } };

    {
        // Insert named expressions.
        ScRangeName& rGlobalNames = m_pDoc->GetRangeName();

        for (size_t i = 0; i < SAL_N_ELEMENTS(aHlNames); ++i)
        {
            // Choose base position that does not intersect with the database
            // range definition to test later use of [#This Row] results in
            // proper rows.
            ScRangeData* pName
                = new ScRangeData(*m_pDoc, OUString::createFromAscii(aHlNames[i].pName),
                                  OUString::createFromAscii(aHlNames[i].pExpr), ScAddress(6, 12, 0),
                                  ScRangeData::Type::Name, formula::FormulaGrammar::GRAM_NATIVE);
            bool bInserted = rGlobalNames.insert(std::unique_ptr<ScRangeData>(pName));
            CPPUNIT_ASSERT_MESSAGE(OString(OString::Concat("Failed to insert named expression ")
                                           + aHlNames[i].pName + ".")
                                       .getStr(),
                                   bInserted);
        }
    }

    // Use the named expressions in COUNTA() formulas, on row 10 that intersects.
    for (size_t i = 0; i < SAL_N_ELEMENTS(aHlNames); ++i)
    {
        OUString aFormula("=COUNTA(" + OUString::createFromAscii(aHlNames[i].pName) + ")");
        ScAddress aPos(7 + i, 9, 0);
        m_pDoc->SetString(aPos, aFormula);
        // For easier "debugability" have position and formula in assertion.
        OUString aPrefix(aPos.Format(ScRefFlags::VALID) + " " + aFormula + " : ");
        CPPUNIT_ASSERT_EQUAL(OUString(aPrefix + OUString::createFromAscii(aHlNames[i].pCounta)),
                             OUString(aPrefix + m_pDoc->GetString(aPos)));
    }

    // Use the named expressions in SUM() formulas, on row 11 that intersects.
    for (size_t i = 0; i < SAL_N_ELEMENTS(aHlNames); ++i)
    {
        OUString aFormula("=SUM(" + OUString::createFromAscii(aHlNames[i].pName) + ")");
        ScAddress aPos(7 + i, 10, 0);
        m_pDoc->SetString(aPos, aFormula);
        // For easier "debugability" have position and formula in assertion.
        OUString aPrefix(aPos.Format(ScRefFlags::VALID) + " " + aFormula + " : ");
        CPPUNIT_ASSERT_EQUAL(OUString(aPrefix + OUString::createFromAscii(aHlNames[i].pSum3)),
                             OUString(aPrefix + m_pDoc->GetString(aPos)));
    }

    // Use the named expressions in SUM() formulas, on row 12 that intersects.
    for (size_t i = 0; i < SAL_N_ELEMENTS(aHlNames); ++i)
    {
        OUString aFormula("=SUM(" + OUString::createFromAscii(aHlNames[i].pName) + ")");
        ScAddress aPos(7 + i, 11, 0);
        m_pDoc->SetString(aPos, aFormula);
        // For easier "debugability" have position and formula in assertion.
        OUString aPrefix(aPos.Format(ScRefFlags::VALID) + " " + aFormula + " : ");
        CPPUNIT_ASSERT_EQUAL(OUString(aPrefix + OUString::createFromAscii(aHlNames[i].pSum4)),
                             OUString(aPrefix + m_pDoc->GetString(aPos)));
    }

    // Use the named expressions in SUM() formulas, on row 13 that does not intersect.
    for (size_t i = 0; i < SAL_N_ELEMENTS(aHlNames); ++i)
    {
        OUString aFormula("=SUM(" + OUString::createFromAscii(aHlNames[i].pName) + ")");
        ScAddress aPos(7 + i, 12, 0);
        m_pDoc->SetString(aPos, aFormula);
        // For easier "debugability" have position and formula in assertion.
        OUString aPrefix(aPos.Format(ScRefFlags::VALID) + " " + aFormula + " : ");
        CPPUNIT_ASSERT_EQUAL(OUString(aPrefix + OUString::createFromAscii(aHlNames[i].pSumX)),
                             OUString(aPrefix + m_pDoc->GetString(aPos)));
    }

    // Insert a column at column F to extend database range from column E,F to
    // E,F,G. Use ScDocFunc so RefreshDirtyTableColumnNames() is called.
    rDocFunc.InsertCells(ScRange(5, 0, 0, 5, m_pDoc->MaxRow(), 0), &aMark, INS_INSCOLS_BEFORE,
                         false, true);

    // Re-verify the named expression in SUM() formula, on row 12 that
    // intersects, now starting at column I, still works.
    m_pDoc->CalcAll();
    for (size_t i = 0; i < SAL_N_ELEMENTS(aHlNames); ++i)
    {
        OUString aFormula("=SUM(" + OUString::createFromAscii(aHlNames[i].pName) + ")");
        ScAddress aPos(8 + i, 11, 0);
        // For easier "debugability" have position and formula in assertion.
        OUString aPrefix(aPos.Format(ScRefFlags::VALID) + " " + aFormula + " : ");
        CPPUNIT_ASSERT_EQUAL(OUString(aPrefix + OUString::createFromAscii(aHlNames[i].pSum4)),
                             OUString(aPrefix + m_pDoc->GetString(aPos)));
    }

    const char* pColumn3Formula = "=SUM(hltable[[#Data];[Column3]])";
    {
        // Populate "hltable" database range with data in newly inserted
        // column, F10:F12 plus a table formula in F14. The new header should
        // result in the internal table column name "Column3" that is used in
        // the formula.
        std::vector<std::vector<const char*>> aData
            = { { "64" }, { "128" }, { "256" }, { "" }, { pColumn3Formula } };
        ScAddress aPos(5, 9, 0);
        ScRange aRange = insertRangeData(m_pDoc, aPos, aData);
        CPPUNIT_ASSERT_EQUAL(aPos, aRange.aStart);
    }

    // Verify the formula result in F14 (64+128+256=448).
    {
        OUString aFormula(OUString::createFromAscii(pColumn3Formula));
        ScAddress aPos(5, 13, 0);
        OUString aPrefix(aPos.Format(ScRefFlags::VALID) + " " + aFormula + " : ");
        CPPUNIT_ASSERT_EQUAL(OUString(aPrefix + "448"),
                             OUString(aPrefix + m_pDoc->GetString(aPos)));
    }

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncTableRefResizeScope)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);

    m_pDoc->InsertTab(0, u"Data"_ustr);
    m_pDoc->InsertTab(1, u"Calc"_ustr);

    ScDBCollection* pDBs = m_pDoc->GetDBCollection();
    CPPUNIT_ASSERT_MESSAGE("Failed to fetch DB collection object.", pDBs);
    {
        // "tableA" covers A1:A3, one row short of the data below it, "tableB" covers C1:C3.
        std::unique_ptr<ScDBData> pT1(new ScDBData(u"tableA"_ustr, 0, 0, 0, 0, 2));
        CPPUNIT_ASSERT(pDBs->getNamedDBs().insert(std::move(pT1)));
        std::unique_ptr<ScDBData> pT2(new ScDBData(u"tableB"_ustr, 0, 2, 0, 2, 2));
        CPPUNIT_ASSERT(pDBs->getNamedDBs().insert(std::move(pT2)));
    }

    insertRangeData(m_pDoc, ScAddress(0, 0, 0),
                    { { "Amount" }, { "1" }, { "2" }, { "4" } });
    insertRangeData(m_pDoc, ScAddress(2, 0, 0), { { "Amount" }, { "10" }, { "20" } });

    // Both formulas sit on the other sheet, outside either table.
    m_pDoc->SetString(ScAddress(0, 0, 1), u"=SUM(tableA[[Amount]])"_ustr);
    m_pDoc->SetString(ScAddress(0, 1, 1), u"=SUM(tableB[[Amount]])"_ustr);
    CPPUNIT_ASSERT_EQUAL(3.0, m_pDoc->GetValue(ScAddress(0, 0, 1)));
    CPPUNIT_ASSERT_EQUAL(30.0, m_pDoc->GetValue(ScAddress(0, 1, 1)));

    // Grow "tableA" by one row so it takes in A4.
    ScDBData* pLiveT1 = pDBs->getNamedDBs().findByUpperName(u"TABLEA"_ustr);
    CPPUNIT_ASSERT(pLiveT1);
    ScDBData aNewData(*pLiveT1);
    aNewData.SetArea(0, 0, 0, 0, 3);
    ScDBDocFunc(*m_xDocShell).ModifyDBData(aNewData);

    CPPUNIT_ASSERT_EQUAL_MESSAGE("resized table's reference takes in the new row", 7.0,
                                 m_pDoc->GetValue(ScAddress(0, 0, 1)));
    CPPUNIT_ASSERT_EQUAL_MESSAGE("other table's reference keeps its result", 30.0,
                                 m_pDoc->GetValue(ScAddress(0, 1, 1)));

    m_pDoc->DeleteTab(1);
    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncTableRefResizeKeepsListening)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);

    m_pDoc->InsertTab(0, u"Data"_ustr);

    // A header and 300 data rows, and a column of [@Col] formulas that read the two cells of
    // their own row.
    constexpr SCROW nLastRow = 300;
    ScDBCollection* pDBs = m_pDoc->GetDBCollection();
    CPPUNIT_ASSERT_MESSAGE("Failed to fetch DB collection object.", pDBs);
    {
        std::unique_ptr<ScDBData> pData(new ScDBData(u"table"_ustr, 0, 0, 0, 2, nLastRow));
        CPPUNIT_ASSERT(pDBs->getNamedDBs().insert(std::move(pData)));
    }
    m_pDoc->SetString(ScAddress(0, 0, 0), u"Year"_ustr);
    m_pDoc->SetString(ScAddress(1, 0, 0), u"Amount"_ustr);
    m_pDoc->SetString(ScAddress(2, 0, 0), u"Product"_ustr);
    for (SCROW nRow = 1; nRow <= nLastRow; ++nRow)
    {
        m_pDoc->SetValue(ScAddress(0, nRow, 0), 2000);
        m_pDoc->SetValue(ScAddress(1, nRow, 0), nRow);
        m_pDoc->SetString(ScAddress(2, nRow, 0), u"=table[@Year]*table[@Amount]"_ustr);
    }
    m_pDoc->RegroupFormulaCells(ScRange(2, 1, 0, 2, nLastRow, 0));
    const ScFormulaCell* pTop = m_pDoc->GetFormulaCell(ScAddress(2, 1, 0));
    CPPUNIT_ASSERT(pTop);
    CPPUNIT_ASSERT_EQUAL(nLastRow, pTop->GetSharedLength());

    // Growing the table recompiles the group, which ends listening cell by cell and then
    // listens again, while the broadcasters that ran out of listeners are kept.
    ScDBData* pLive = pDBs->getNamedDBs().findByUpperName(u"TABLE"_ustr);
    CPPUNIT_ASSERT(pLive);
    ScDBData aNewData(*pLive);
    aNewData.SetArea(0, 0, 0, 2, nLastRow + 1);
    ScDBDocFunc(*m_xDocShell).ModifyDBData(aNewData);

    // The formulas still follow the cells they read, at both ends of the group.
    m_pDoc->SetValue(ScAddress(0, 1, 0), 3);
    CPPUNIT_ASSERT_EQUAL(3.0, m_pDoc->GetValue(ScAddress(2, 1, 0)));
    m_pDoc->SetValue(ScAddress(1, nLastRow, 0), 2);
    CPPUNIT_ASSERT_EQUAL(4000.0, m_pDoc->GetValue(ScAddress(2, nLastRow, 0)));
    CPPUNIT_ASSERT_EQUAL(2000.0 * 150, m_pDoc->GetValue(ScAddress(2, 150, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncTableRefUndoInsertRowKeepsListening)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);

    m_pDoc->InsertTab(0, u"Data"_ustr);

    // A header and 300 data rows, and a column of [@Col] formulas that read the two cells of
    // their own row.
    constexpr SCROW nLastRow = 300;
    ScDBCollection* pDBs = m_pDoc->GetDBCollection();
    CPPUNIT_ASSERT_MESSAGE("Failed to fetch DB collection object.", pDBs);
    {
        std::unique_ptr<ScDBData> pData(new ScDBData(u"table"_ustr, 0, 0, 0, 2, nLastRow));
        CPPUNIT_ASSERT(pDBs->getNamedDBs().insert(std::move(pData)));
    }
    m_pDoc->SetString(ScAddress(0, 0, 0), u"Year"_ustr);
    m_pDoc->SetString(ScAddress(1, 0, 0), u"Amount"_ustr);
    m_pDoc->SetString(ScAddress(2, 0, 0), u"Product"_ustr);
    for (SCROW nRow = 1; nRow <= nLastRow; ++nRow)
    {
        m_pDoc->SetValue(ScAddress(0, nRow, 0), 2000);
        m_pDoc->SetValue(ScAddress(1, nRow, 0), nRow);
        m_pDoc->SetString(ScAddress(2, nRow, 0), u"=table[@Year]*table[@Amount]"_ustr);
    }
    m_pDoc->RegroupFormulaCells(ScRange(2, 1, 0, 2, nLastRow, 0));

    // Inserting a row inside the table grows its range, so the undo restores the old database
    // ranges and recompiles every formula, which ends listening and listens again cell by cell.
    const ScRange aRow(0, 100, 0, m_pDoc->MaxCol(), 100, 0);
    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SetMarkArea(aRow);
    CPPUNIT_ASSERT(m_xDocShell->GetDocFunc().InsertCells(aRow, &aMark, INS_INSROWS_BEFORE, true, true));
    CPPUNIT_ASSERT_EQUAL(u"=table[@Year]*table[@Amount]"_ustr, m_pDoc->GetFormula(2, nLastRow + 1, 0));

    SfxUndoManager* pUndoMgr = m_pDoc->GetUndoManager();
    CPPUNIT_ASSERT(pUndoMgr);
    pUndoMgr->Undo();
    CPPUNIT_ASSERT_EQUAL(u"=table[@Year]*table[@Amount]"_ustr, m_pDoc->GetFormula(2, nLastRow, 0));
    CPPUNIT_ASSERT(m_pDoc->GetFormula(2, nLastRow + 1, 0).isEmpty());

    // The formulas still follow the cells they read, at both ends of the column.
    m_pDoc->SetValue(ScAddress(0, 1, 0), 3);
    CPPUNIT_ASSERT_EQUAL(3.0, m_pDoc->GetValue(ScAddress(2, 1, 0)));
    m_pDoc->SetValue(ScAddress(1, nLastRow, 0), 2);
    CPPUNIT_ASSERT_EQUAL(4000.0, m_pDoc->GetValue(ScAddress(2, nLastRow, 0)));
    CPPUNIT_ASSERT_EQUAL(2000.0 * 150, m_pDoc->GetValue(ScAddress(2, 150, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncFTEST)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn auto calc on.

    m_pDoc->InsertTab(0, u"FTest"_ustr);

    ScAddress aPos(6, 0, 0);
    m_pDoc->SetString(aPos, u"=FTEST(A1:C3;D1:F3)"_ustr);
    m_pDoc->SetValue(0, 0, 0, 9.0); // A1
    OUString aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("FTEST should return #VALUE! for less than 2 values",
                                 u"#VALUE!"_ustr, aVal);
    m_pDoc->SetValue(0, 1, 0, 8.0); // A2
    aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("FTEST should return #VALUE! for less than 2 values",
                                 u"#VALUE!"_ustr, aVal);
    m_pDoc->SetValue(3, 0, 0, 5.0); // D1
    aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("FTEST should return #VALUE! for less than 2 values",
                                 u"#VALUE!"_ustr, aVal);
    m_pDoc->SetValue(3, 1, 0, 6.0); // D2
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of FTEST failed", 1.0000,
                                         m_pDoc->GetValue(aPos), 10e-4);
    m_pDoc->SetValue(1, 0, 0, 6.0); // B1
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of FTEST failed", 0.6222,
                                         m_pDoc->GetValue(aPos), 10e-4);
    m_pDoc->SetValue(1, 1, 0, 8.0); // B2
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of FTEST failed", 0.7732,
                                         m_pDoc->GetValue(aPos), 10e-4);
    m_pDoc->SetValue(4, 0, 0, 7.0); // E1
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of FTEST failed", 0.8194,
                                         m_pDoc->GetValue(aPos), 10e-4);
    m_pDoc->SetValue(4, 1, 0, 4.0); // E2
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of FTEST failed", 0.9674,
                                         m_pDoc->GetValue(aPos), 10e-4);
    m_pDoc->SetValue(2, 0, 0, 3.0); // C1
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of FTEST failed", 0.3402,
                                         m_pDoc->GetValue(aPos), 10e-4);
    m_pDoc->SetValue(5, 0, 0, 28.0); // F1
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of FTEST failed", 0.0161,
                                         m_pDoc->GetValue(aPos), 10e-4);
    m_pDoc->SetValue(2, 1, 0, 9.0); // C2
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of FTEST failed", 0.0063,
                                         m_pDoc->GetValue(aPos), 10e-4);
    m_pDoc->SetValue(5, 1, 0, 4.0); // F2
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of FTEST failed", 0.0081,
                                         m_pDoc->GetValue(aPos), 10e-4);
    m_pDoc->SetValue(0, 2, 0, 2.0); // A3
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of FTEST failed", 0.0122,
                                         m_pDoc->GetValue(aPos), 10e-4);
    m_pDoc->SetValue(3, 2, 0, 8.0); // D3
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of FTEST failed", 0.0178,
                                         m_pDoc->GetValue(aPos), 10e-4);
    m_pDoc->SetValue(1, 2, 0, 4.0); // B3
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of FTEST failed", 0.0093,
                                         m_pDoc->GetValue(aPos), 10e-4);
    m_pDoc->SetValue(4, 2, 0, 7.0); // E3
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of FTEST failed", 0.0132,
                                         m_pDoc->GetValue(aPos), 10e-4);
    m_pDoc->SetValue(5, 2, 0, 5.0); // F3
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of FTEST failed", 0.0168,
                                         m_pDoc->GetValue(aPos), 10e-4);
    m_pDoc->SetValue(2, 2, 0, 13.0); // C3
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of FTEST failed", 0.0422,
                                         m_pDoc->GetValue(aPos), 10e-4);

    m_pDoc->SetString(0, 2, 0, u"a"_ustr); // A3
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of FTEST failed", 0.0334,
                                         m_pDoc->GetValue(aPos), 10e-4);
    m_pDoc->SetString(2, 0, 0, u"b"_ustr); // C1
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of FTEST failed", 0.0261,
                                         m_pDoc->GetValue(aPos), 10e-4);
    m_pDoc->SetString(5, 1, 0, u"c"_ustr); // F2
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of FTEST failed", 0.0219,
                                         m_pDoc->GetValue(aPos), 10e-4);
    m_pDoc->SetString(4, 2, 0, u"d"_ustr); // E3
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of FTEST failed", 0.0161,
                                         m_pDoc->GetValue(aPos), 10e-4);
    m_pDoc->SetString(3, 2, 0, u"e"_ustr); // D3
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of FTEST failed", 0.0110,
                                         m_pDoc->GetValue(aPos), 10e-4);

    m_pDoc->DeleteTab(0);
    m_pDoc->InsertTab(0, u"FTest2"_ustr);

    /* Summary of the following test
       A1:A5   =  SQRT(C1*9/10)*{ 1.0, 1.0, 1.0, 1.0, 1.0 };
       A6:A10  = -SQRT(C1*9/10)*{ 1.0, 1.0, 1.0, 1.0, 1.0 };
       B1:B10  =  SQRT(C2*19/20)*{ 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0 };
       B11:B20 = -SQRT(C2*19/20)*{ 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0 };
       C1      =  POWER(1.5, D1)   ; This is going to be the sample variance of the vector A1:A10
       C2      =  POWER(1.5, D2)   ; This is going to be the sample variance of the vector B1:B20
       D1 and D2 are varied over { -5.0, -4.0, -3.0, -2.0, -1.0, 0.0, 1.0, 2.0, 3.0, 4.0, 5.0 }

       Result of FTEST(A1:A10;B1:B20) in Calc is compared with that from Octave's var_test() function for each value of D1 and D2.

       The minimum variance ratio obtained in this way is 0.017342 and the maximum variance ratio is 57.665039
    */

    const size_t nNumParams = 11;
    const double fParameter[nNumParams]
        = { -5.0, -4.0, -3.0, -2.0, -1.0, 0.0, 1.0, 2.0, 3.0, 4.0, 5.0 };

    // Results of var_test() from Octave
    const double fResults[nNumParams][nNumParams] = {
        { 0.9451191535603041, 0.5429768686792684, 0.213130093422756, 0.06607644828558357,
          0.0169804365506927, 0.003790723514148109, 0.0007645345628801703, 0.0001435746909905777,
          2.566562398786942e-05, 4.436218417280813e-06, 7.495090956766148e-07 },
        { 0.4360331979746912, 0.9451191535603054, 0.5429768686792684, 0.2131300934227565,
          0.06607644828558357, 0.0169804365506927, 0.003790723514148109, 0.0007645345628801703,
          0.0001435746909905777, 2.566562398786942e-05, 4.436218417280813e-06 },
        { 0.1309752286653509, 0.4360331979746914, 0.9451191535603058, 0.5429768686792684,
          0.2131300934227565, 0.06607644828558357, 0.0169804365506927, 0.003790723514148109,
          0.0007645345628801703, 0.0001435746909905777, 2.566562398786942e-05 },
        { 0.02453502500565108, 0.1309752286653514, 0.4360331979746914, 0.9451191535603058,
          0.5429768686792689, 0.2131300934227565, 0.06607644828558357, 0.0169804365506927,
          0.003790723514148109, 0.0007645345628801703, 0.0001435746909905777 },
        { 0.002886791075972228, 0.02453502500565108, 0.1309752286653514, 0.4360331979746914,
          0.9451191535603041, 0.5429768686792689, 0.2131300934227565, 0.06607644828558357,
          0.0169804365506927, 0.003790723514148109, 0.0007645345628801703 },
        { 0.0002237196492846927, 0.002886791075972228, 0.02453502500565108, 0.1309752286653509,
          0.4360331979746912, 0.9451191535603036, 0.5429768686792689, 0.2131300934227565,
          0.06607644828558357, 0.0169804365506927, 0.003790723514148109 },
        { 1.224926820153627e-05, 0.0002237196492846927, 0.002886791075972228, 0.02453502500565108,
          0.1309752286653509, 0.4360331979746914, 0.9451191535603054, 0.5429768686792684,
          0.2131300934227565, 0.06607644828558357, 0.0169804365506927 },
        { 5.109390206481379e-07, 1.224926820153627e-05, 0.0002237196492846927, 0.002886791075972228,
          0.02453502500565108, 0.1309752286653509, 0.4360331979746914, 0.9451191535603058,
          0.5429768686792684, 0.213130093422756, 0.06607644828558357 },
        { 1.739106880727093e-08, 5.109390206481379e-07, 1.224926820153627e-05,
          0.0002237196492846927, 0.002886791075972228, 0.02453502500565086, 0.1309752286653509,
          0.4360331979746914, 0.9451191535603041, 0.5429768686792684, 0.2131300934227565 },
        { 5.111255862999542e-10, 1.739106880727093e-08, 5.109390206481379e-07,
          1.224926820153627e-05, 0.0002237196492846927, 0.002886791075972228, 0.02453502500565108,
          0.1309752286653516, 0.4360331979746914, 0.9451191535603058, 0.5429768686792684 },
        { 1.354649725726631e-11, 5.111255862999542e-10, 1.739106880727093e-08,
          5.109390206481379e-07, 1.224926820153627e-05, 0.0002237196492846927, 0.002886791075972228,
          0.02453502500565108, 0.1309752286653509, 0.4360331979746914, 0.9451191535603054 }
    };

    m_pDoc->SetValue(3, 0, 0, fParameter[0]); // D1
    m_pDoc->SetValue(3, 1, 0, fParameter[0]); // D2
    aPos.Set(2, 0, 0); // C1
    m_pDoc->SetString(aPos, u"=POWER(1.5;D1)"_ustr); // C1
    aPos.Set(2, 1, 0); // C2
    m_pDoc->SetString(aPos, u"=POWER(1.5;D2)"_ustr); // C2
    for (SCROW nRow = 0; nRow < 5;
         ++nRow) // Set A1:A5  = SQRT(C1*9/10), and A6:A10 = -SQRT(C1*9/10)
    {
        aPos.Set(0, nRow, 0);
        m_pDoc->SetString(aPos, u"=SQRT(C1*9/10)"_ustr);
        aPos.Set(0, nRow + 5, 0);
        m_pDoc->SetString(aPos, u"=-SQRT(C1*9/10)"_ustr);
    }

    for (SCROW nRow = 0; nRow < 10;
         ++nRow) // Set B1:B10  = SQRT(C2*19/20), and B11:B20 = -SQRT(C2*19/20)
    {
        aPos.Set(1, nRow, 0);
        m_pDoc->SetString(aPos, u"=SQRT(C2*19/20)"_ustr);
        aPos.Set(1, nRow + 10, 0);
        m_pDoc->SetString(aPos, u"=-SQRT(C2*19/20)"_ustr);
    }

    aPos.Set(4, 0, 0); // E1
    m_pDoc->SetString(aPos, u"=FTEST(A1:A10;B1:B20)"_ustr);
    aPos.Set(4, 1, 0); // E2
    m_pDoc->SetString(aPos, u"=FTEST(B1:B20;A1:A10)"_ustr);

    ScAddress aPosRev(4, 1, 0); // E2
    aPos.Set(4, 0, 0); // E1

    for (size_t nFirstIdx = 0; nFirstIdx < nNumParams; ++nFirstIdx)
    {
        m_pDoc->SetValue(3, 0, 0, fParameter[nFirstIdx]); // Set D1
        for (size_t nSecondIdx = 0; nSecondIdx < nNumParams; ++nSecondIdx)
        {
            m_pDoc->SetValue(3, 1, 0, fParameter[nSecondIdx]); // Set D2
            double fExpected = fResults[nFirstIdx][nSecondIdx];
            // Here a dynamic error limit is used. This is to handle correctly when the expected value is lower than the fixed error limit of 10e-5
            CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of FTEST failed", fExpected,
                                                 m_pDoc->GetValue(aPos),
                                                 std::min(10e-5, fExpected * 0.0001));
            CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of FTEST failed", fExpected,
                                                 m_pDoc->GetValue(aPosRev),
                                                 std::min(10e-5, fExpected * 0.0001));
        }
    }
    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncFTESTBug)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn auto calc on.

    m_pDoc->InsertTab(0, u"FTest"_ustr);

    ScAddress aPos(9, 0, 0);
    m_pDoc->SetString(aPos, u"=FTEST(H1:H3;I1:I3)"_ustr);

    m_pDoc->SetValue(7, 0, 0, 9.0); // H1
    m_pDoc->SetValue(7, 1, 0, 8.0); // H2
    m_pDoc->SetValue(7, 2, 0, 6.0); // H3
    m_pDoc->SetValue(8, 0, 0, 5.0); // I1
    m_pDoc->SetValue(8, 1, 0, 7.0); // I2
    // tdf#93329
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of FTEST failed", 0.9046,
                                         m_pDoc->GetValue(aPos), 10e-4);

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncCHITEST)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn auto calc on.

    m_pDoc->InsertTab(0, u"ChiTest"_ustr);

    ScAddress aPos(6, 0, 0);
    // 2x2 matrices test
    m_pDoc->SetString(aPos, u"=CHITEST(A1:B2;D1:E2)"_ustr);
    OUString aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("CHITEST should return Err:502 for matrices with empty cells",
                                 u"Err:502"_ustr, aVal);

    m_pDoc->SetValue(0, 0, 0, 1.0); // A1
    m_pDoc->SetValue(0, 1, 0, 2.0); // A2
    m_pDoc->SetValue(1, 0, 0, 2.0); // B1
    m_pDoc->SetValue(1, 1, 0, 1.0); // B2
    aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("CHITEST should return Err:502 for matrix with empty cells",
                                 u"Err:502"_ustr, aVal);

    m_pDoc->SetValue(3, 0, 0, 2.0); // D1
    m_pDoc->SetValue(3, 1, 0, 3.0); // D2
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of CHITEST failed", 0.3613,
                                         m_pDoc->GetValue(aPos), 10e-4);

    m_pDoc->SetValue(4, 1, 0, 1.0); // E2
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of CHITEST failed", 0.3613,
                                         m_pDoc->GetValue(aPos), 10e-4);
    m_pDoc->SetValue(4, 0, 0, 3.0); // E1
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of CHITEST failed", 0.2801,
                                         m_pDoc->GetValue(aPos), 10e-4);
    m_pDoc->SetValue(4, 0, 0, 0.0); // E1
    aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("CHITEST should return #DIV/0 for expected values of 0",
                                 u"#DIV/0!"_ustr, aVal);
    m_pDoc->SetValue(4, 0, 0, 3.0); // E1
    m_pDoc->SetValue(1, 1, 0, 0.0); // B2
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of CHITEST failed", 0.1410,
                                         m_pDoc->GetValue(aPos), 10e-4);

    // 3x3 matrices test
    m_pDoc->SetString(aPos, u"=CHITEST(A1:C3;D1:F3)"_ustr);
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of CHITEST failed", 0.7051,
                                         m_pDoc->GetValue(aPos), 10e-4);

    m_pDoc->SetValue(2, 0, 0, 3.0); // C1
    m_pDoc->SetValue(2, 1, 0, 2.0); // C2
    m_pDoc->SetValue(2, 2, 0, 3.0); // C3
    m_pDoc->SetValue(0, 2, 0, 4.0); // A3
    m_pDoc->SetValue(1, 2, 0, 2.0); // B3
    m_pDoc->SetValue(5, 0, 0, 1.0); // F1
    m_pDoc->SetValue(5, 1, 0, 2.0); // F2
    m_pDoc->SetValue(5, 2, 0, 3.0); // F3
    m_pDoc->SetValue(3, 2, 0, 3.0); // D3
    m_pDoc->SetValue(4, 2, 0, 1.0); // E3
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of CHITEST failed", 0.1117,
                                         m_pDoc->GetValue(aPos), 10e-4);

    // test with strings
    m_pDoc->SetString(4, 2, 0, u"a"_ustr); // E3
    aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("CHITEST should return Err:502 for matrices with strings",
                                 u"Err:502"_ustr, aVal);
    m_pDoc->SetString(1, 2, 0, u"a"_ustr); // B3
    aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("CHITEST should return Err:502 for matrices with strings",
                                 u"Err:502"_ustr, aVal);
    m_pDoc->SetValue(4, 2, 0, 1.0); // E3
    aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("CHITEST should return Err:502 for matrices with strings",
                                 u"Err:502"_ustr, aVal);
    m_pDoc->SetValue(1, 2, 0, 2.0); // B3
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of CHITEST failed", 0.1117,
                                         m_pDoc->GetValue(aPos), 10e-4);

    m_pDoc->SetValue(4, 1, 0, 5.0); // E2
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of CHITEST failed", 0.0215,
                                         m_pDoc->GetValue(aPos), 10e-4);
    m_pDoc->SetValue(1, 2, 0, 1.0); // B3
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of CHITEST failed", 0.0328,
                                         m_pDoc->GetValue(aPos), 10e-4);
    m_pDoc->SetValue(5, 0, 0, 3.0); // F1
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of CHITEST failed", 0.1648,
                                         m_pDoc->GetValue(aPos), 10e-4);
    m_pDoc->SetValue(0, 1, 0, 3.0); // A2
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of CHITEST failed", 0.1870,
                                         m_pDoc->GetValue(aPos), 10e-4);
    m_pDoc->SetValue(3, 1, 0, 5.0); // D2
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of CHITEST failed", 0.1377,
                                         m_pDoc->GetValue(aPos), 10e-4);
    m_pDoc->SetValue(3, 2, 0, 4.0); // D3
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of CHITEST failed", 0.1566,
                                         m_pDoc->GetValue(aPos), 10e-4);

    m_pDoc->SetValue(0, 0, 0, 0.0); // A1
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of CHITEST failed", 0.0868,
                                         m_pDoc->GetValue(aPos), 10e-4);

    // no convergence error
    m_pDoc->SetValue(4, 0, 0, 1.0E308); // E1
    aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL(u"Err:523"_ustr, aVal);
    m_pDoc->SetValue(4, 0, 0, 3.0); // E1

    // zero in all cells
    m_pDoc->SetValue(0, 1, 0, 0.0); // A2
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of CHITEST failed", 0.0150,
                                         m_pDoc->GetValue(aPos), 10e-4);
    m_pDoc->SetValue(0, 2, 0, 0.0); // A3
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of CHITEST failed", 0.0026,
                                         m_pDoc->GetValue(aPos), 10e-4);
    m_pDoc->SetValue(1, 0, 0, 0.0); // B1
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of CHITEST failed", 0.00079,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetValue(1, 2, 0, 0.0); // B3
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of CHITEST failed", 0.0005,
                                         m_pDoc->GetValue(aPos), 10e-4);
    m_pDoc->SetValue(2, 0, 0, 0.0); // C1
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of CHITEST failed", 0.0001,
                                         m_pDoc->GetValue(aPos), 10e-4);
    m_pDoc->SetValue(2, 1, 0, 0.0); // C2
    m_pDoc->SetValue(2, 2, 0, 0.0); // C3
    m_pDoc->SetValue(3, 0, 0, 0.0); // D1
    aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("CHITEST should return #DIV/0! for matrices with empty",
                                 u"#DIV/0!"_ustr, aVal);
    m_pDoc->SetValue(3, 1, 0, 0.0); // D2
    m_pDoc->SetValue(3, 2, 0, 0.0); // D3
    m_pDoc->SetValue(4, 0, 0, 0.0); // E1
    m_pDoc->SetValue(4, 1, 0, 0.0); // E2
    m_pDoc->SetValue(4, 2, 0, 0.0); // E3
    m_pDoc->SetValue(5, 0, 0, 0.0); // F1
    m_pDoc->SetValue(5, 1, 0, 0.0); // F2
    m_pDoc->SetValue(5, 2, 0, 0.0); // F3
    aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("CHITEST should return #DIV/0! for matrices with empty",
                                 u"#DIV/0!"_ustr, aVal);

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncTTEST)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn auto calc on.

    m_pDoc->InsertTab(0, u"TTest"_ustr);

    ScAddress aPos(6, 0, 0);
    // type 1, mode/tails 1
    m_pDoc->SetString(aPos, u"=TTEST(A1:C3;D1:F3;1;1)"_ustr);
    OUString aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("TTEST should return #VALUE! for empty matrices", u"#VALUE!"_ustr,
                                 aVal);

    m_pDoc->SetValue(0, 0, 0, 8.0); // A1
    m_pDoc->SetValue(1, 0, 0, 2.0); // B1
    m_pDoc->SetValue(3, 0, 0, 3.0); // D1
    m_pDoc->SetValue(4, 0, 0, 1.0); // E1
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.18717,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetValue(2, 0, 0, 1.0); // C1
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.18717,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetValue(5, 0, 0, 6.0); // F1
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.45958,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetValue(0, 1, 0, -4.0); // A2
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.45958,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetValue(3, 1, 0, 1.0); // D2
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.35524,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetValue(1, 1, 0, 5.0); // B2
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.35524,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetValue(4, 1, 0, -2.0); // E2
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.41043,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetValue(2, 1, 0, -1.0); // C2
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.41043,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetValue(5, 1, 0, -3.0); // F2
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.34990,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetValue(0, 2, 0, 10.0); // A3
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.34990,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetValue(3, 2, 0, 10.0); // D3
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.34686,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetValue(1, 2, 0, 3.0); // B3
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.34686,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetValue(4, 2, 0, 9.0); // E3
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.47198,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetValue(2, 2, 0, -5.0); // C3
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.47198,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetValue(5, 2, 0, 6.0); // F3
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.25529,
                                         m_pDoc->GetValue(aPos), 10e-5);

    m_pDoc->SetString(1, 1, 0, u"a"_ustr); // B2
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.12016,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetString(4, 1, 0, u"b"_ustr); // E2
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.12016,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetString(2, 2, 0, u"c"_ustr); // C3
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.25030,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetString(5, 1, 0, u"d"_ustr); // F2
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.19637,
                                         m_pDoc->GetValue(aPos), 10e-5);

    // type 1, mode/tails 2
    m_pDoc->SetString(aPos, u"=TTEST(A1:C3;D1:F3;2;1)"_ustr);
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.39273,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetValue(1, 1, 0, 4.0); // B2
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.39273,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetValue(4, 1, 0, 3.0); // E2
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.43970,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetValue(2, 2, 0, -2.0); // C3
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.22217,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetValue(5, 1, 0, -10.0); // F2
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.64668,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetValue(0, 1, 0, 3.0); // A2
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.95266,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetValue(3, 2, 0, -1.0); // D3
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.62636,
                                         m_pDoc->GetValue(aPos), 10e-5);

    // type 2, mode/tails 2
    m_pDoc->SetString(aPos, u"=TTEST(A1:C3;D1:F3;2;2)"_ustr);
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.62549,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetValue(5, 1, 0, -1.0); // F2
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.94952,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetValue(2, 2, 0, 5.0); // C3
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.58876,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetValue(2, 1, 0, 2.0); // C2
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.43205,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetValue(3, 2, 0, -4.0); // D3
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.36165,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetValue(0, 1, 0, 1.0); // A2
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.44207,
                                         m_pDoc->GetValue(aPos), 10e-5);

    // type 3, mode/tails 1
    m_pDoc->SetString(aPos, u"=TTEST(A1:C3;D1:F3;1;3)"_ustr);
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.22132,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetValue(0, 0, 0, 1.0); // A1
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.36977,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetValue(0, 2, 0, -30.0); // A3
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.16871,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetValue(3, 1, 0, 5.0); // D2
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.14396,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetValue(5, 1, 0, 2.0); // F2
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.12590,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetValue(4, 2, 0, 2.0); // E3
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.16424,
                                         m_pDoc->GetValue(aPos), 10e-5);
    m_pDoc->SetValue(5, 0, 0, -1.0); // F1
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Calculation of TTEST failed", 0.21472,
                                         m_pDoc->GetValue(aPos), 10e-5);

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncSUMX2PY2)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn auto calc on.

    m_pDoc->InsertTab(0, u"SumX2PY2 Test"_ustr);

    OUString aVal;
    ScAddress aPos(6, 0, 0);
    m_pDoc->SetString(aPos, u"=SUMX2PY2(A1:C3;D1:F3)"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2PY2 failed", 0.0, m_pDoc->GetValue(aPos));

    m_pDoc->SetValue(0, 0, 0, 1.0); // A1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2PY2 failed", 0.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(3, 0, 0, 2.0); // D1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2PY2 failed", 5.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(1, 0, 0, 2.0); // B1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2PY2 failed", 5.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(4, 0, 0, 0.0); // E1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2PY2 failed", 9.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(2, 0, 0, 3.0); // C1
    m_pDoc->SetValue(5, 0, 0, 3.0); // F1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2PY2 failed", 27.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(0, 1, 0, 10.0); // A2
    m_pDoc->SetValue(3, 1, 0, -10.0); // D2
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2PY2 failed", 227.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(1, 1, 0, -5.0); // B2
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2PY2 failed", 227.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(4, 1, 0, -5.0); // E2
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2PY2 failed", 277.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(2, 1, 0, 0.0); // C2
    m_pDoc->SetValue(5, 1, 0, 0.0); // F2
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2PY2 failed", 277.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(0, 2, 0, -8.0); // A3
    m_pDoc->SetValue(3, 2, 0, 8.0); // D3
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2PY2 failed", 405.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(1, 2, 0, 0.0); // B3
    m_pDoc->SetValue(4, 2, 0, 0.0); // E3
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2PY2 failed", 405.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(2, 2, 0, 1.0); // C3
    m_pDoc->SetValue(5, 2, 0, 1.0); // F3
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2PY2 failed", 407.0, m_pDoc->GetValue(aPos));

    // add some strings
    m_pDoc->SetString(4, 1, 0, u"a"_ustr); // E2
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2PY2 failed", 357.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(1, 1, 0, u"a"_ustr); // B2
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2PY2 failed", 357.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(0, 0, 0, u"a"_ustr); // A1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2PY2 failed", 352.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(3, 0, 0, u"a"_ustr); // D1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2PY2 failed", 352.0, m_pDoc->GetValue(aPos));

    m_pDoc->SetString(aPos, u"=SUMX2PY2({1;2;3};{2;3;4})"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2PY2 failed", 43.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(aPos, u"=SUMX2PY2({1;2;3};{2;3})"_ustr);
    aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("SUMX2PY2 should return #VALUE! for matrices with different sizes",
                                 u"#VALUE!"_ustr, aVal);
    m_pDoc->SetString(aPos, u"=SUMX2PY2({1;2;3})"_ustr);
    aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("SUMX2PY2 needs two parameters", u"Err:511"_ustr, aVal);

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncSUMX2MY2)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn auto calc on.

    m_pDoc->InsertTab(0, u"SumX2MY2 Test"_ustr);

    OUString aVal;
    ScAddress aPos(6, 0, 0);
    m_pDoc->SetString(aPos, u"=SUMX2MY2(A1:C3;D1:F3)"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2MY2 failed", 0.0, m_pDoc->GetValue(aPos));

    m_pDoc->SetValue(0, 0, 0, 10.0); // A1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2MY2 failed", 0.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(3, 0, 0, -9.0); // D1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2MY2 failed", 19.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(1, 0, 0, 2.0); // B1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2MY2 failed", 19.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(4, 0, 0, 1.0); // E1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2MY2 failed", 22.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(2, 0, 0, 3.0); // C1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2MY2 failed", 22.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(5, 0, 0, 3.0); // F1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2MY2 failed", 22.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(0, 1, 0, 10.0); // A2
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2MY2 failed", 22.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(3, 1, 0, -10.0); // D2
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2MY2 failed", 22.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(1, 1, 0, -5.0); // B2
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2MY2 failed", 22.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(4, 1, 0, -5.0); // E2
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2MY2 failed", 22.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(2, 1, 0, -3.0); // C2
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2MY2 failed", 22.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(5, 1, 0, 3.0); // F2
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2MY2 failed", 22.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(0, 2, 0, -8.0); // A3
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2MY2 failed", 22.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(3, 2, 0, 3.0); // D3
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2MY2 failed", 77.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(1, 2, 0, 2.0); // B3
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2MY2 failed", 77.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(4, 2, 0, -6.0); // E3
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2MY2 failed", 45.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(2, 2, 0, -4.0); // C3
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2MY2 failed", 45.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(5, 2, 0, 6.0); // F3
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2MY2 failed", 25.0, m_pDoc->GetValue(aPos));

    // add some strings
    m_pDoc->SetString(5, 2, 0, u"a"_ustr); // F3
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2MY2 failed", 45.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(0, 2, 0, u"a"_ustr); // A3
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2MY2 failed", -10.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(1, 0, 0, u"a"_ustr); // B1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2MY2 failed", -13.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(3, 0, 0, u"a"_ustr); // D1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2MY2 failed", -32.0, m_pDoc->GetValue(aPos));

    m_pDoc->SetString(aPos, u"=SUMX2MY2({1;3;5};{0;4;4})"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2MY2 failed", 3.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(aPos, u"=SUMX2MY2({1;-3;-5};{0;-4;4})"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2MY2 failed", 3.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(aPos, u"=SUMX2MY2({9;5;1};{3;-3;3})"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMX2MY2 failed", 80.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(aPos, u"=SUMX2MY2({1;2;3};{2;3})"_ustr);
    aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("SUMX2MY2 should return #VALUE! for matrices with different sizes",
                                 u"#VALUE!"_ustr, aVal);
    m_pDoc->SetString(aPos, u"=SUMX2MY2({1;2;3})"_ustr);
    aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("SUMX2MY2 needs two parameters", u"Err:511"_ustr, aVal);

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncGCD)
{
#ifndef DISABLE_NAN_TESTS
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn auto calc on.

    m_pDoc->InsertTab(0, u"GCDTest"_ustr);

    OUString aVal;
    ScAddress aPos(4, 0, 0);

    m_pDoc->SetString(aPos, u"=GCD(A1)"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of GCD for failed", 0.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(0, 0, 0, 10.0); // A1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of GCD for failed", 10.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(0, 0, 0, -2.0); // A1
    aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("GCD should return Err:502 for values less than 0",
                                 u"Err:502"_ustr, aVal);
    m_pDoc->SetString(0, 0, 0, u"a"_ustr); // A1
    aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("GCD should return #VALUE! for a single string", u"#VALUE!"_ustr,
                                 aVal);

    m_pDoc->SetString(aPos, u"=GCD(A1:B2)"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of GCD for failed", 0.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(0, 1, 0, -12.0); // B1
    aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("GCD should return Err:502 for a matrix with values less than 0",
                                 u"Err:502"_ustr, aVal);
    m_pDoc->SetValue(0, 0, 0, 15.0); // A1
    m_pDoc->SetValue(0, 1, 0, 0.0); // B1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of GCD for failed", 15.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(1, 0, 0, 5.0); // B1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of GCD for failed", 5.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(0, 1, 0, 10.0); // A2
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of GCD for failed", 5.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(1, 0, 0, 30.0); // B1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of GCD for failed", 5.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(0, 0, 0, 20.0); // A1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of GCD for failed", 10.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(1, 1, 0, 120.0); // B2
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of GCD for failed", 10.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(0, 1, 0, 80.0); // A2
    m_pDoc->SetValue(1, 0, 0, 40.0); // B1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of GCD for failed", 20.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(1, 0, 0, 45.0); // B1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of GCD for failed", 5.0, m_pDoc->GetValue(aPos));

    // with floor
    m_pDoc->SetValue(1, 0, 0, 45.381); // B1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of GCD for failed", 5.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(1, 1, 0, 120.895); // B2
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of GCD for failed", 5.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(0, 0, 0, 20.97); // A1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of GCD for failed", 5.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(0, 1, 0, 10.15); // A2
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of GCD for failed", 5.0, m_pDoc->GetValue(aPos));

    // inline array
    m_pDoc->SetString(aPos, u"=GCD({3;6;9})"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of GCD for failed", 3.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(aPos, u"=GCD({150;0})"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of GCD for failed", 150.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(aPos, u"=GCD({-3;6;9})"_ustr);
    aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("GCD should return Err:502 for an array with values less than 0",
                                 u"Err:502"_ustr, aVal);
    m_pDoc->SetString(aPos, u"=GCD({\"a\";6;9})"_ustr);
    aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("GCD should return Err:502 for an array with strings",
                                 u"Err:502"_ustr, aVal);

    //many inline array
    m_pDoc->SetString(aPos, u"=GCD({6;6;6};{3;6;9})"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of GCD for failed", 3.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(aPos, u"=GCD({300;300;300};{150;0})"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of GCD for failed", 150.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(aPos, u"=GCD({3;6;9};{3;-6;9})"_ustr);
    aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("GCD should return Err:502 for an array with values less than 0",
                                 u"Err:502"_ustr, aVal);
    m_pDoc->SetString(aPos, u"=GCD({3;6;9};{\"a\";6;9})"_ustr);
    aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("GCD should return Err:502 for an array with strings",
                                 u"Err:502"_ustr, aVal);

    // inline list of values
    m_pDoc->SetString(aPos, u"=GCD(12;24;36;48;60)"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of GCD for failed", 12.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(aPos, u"=GCD(0;12;24;36;48;60)"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of GCD for failed", 12.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(aPos, u"=GCD(\"a\";1)"_ustr);
    aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("GCD should return #VALUE! for an array with strings",
                                 u"#VALUE!"_ustr, aVal);

    m_pDoc->DeleteTab(0);
#endif
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncLCM)
{
#ifndef DISABLE_NAN_TESTS
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn auto calc on.

    m_pDoc->InsertTab(0, u"LCMTest"_ustr);

    OUString aVal;
    ScAddress aPos(4, 0, 0);

    m_pDoc->SetString(aPos, u"=LCM(A1)"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of LCM for failed", 0.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(0, 0, 0, 10.0); // A1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of LCM for failed", 10.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(0, 0, 0, -2.0); // A1
    aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("LCM should return Err:502 for values less than 0",
                                 u"Err:502"_ustr, aVal);
    m_pDoc->SetString(0, 0, 0, u"a"_ustr); // A1
    aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("LCM should return #VALUE! for a single string", u"#VALUE!"_ustr,
                                 aVal);

    m_pDoc->SetString(aPos, u"=LCM(A1:B2)"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of GCD for failed", 1.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(0, 1, 0, -12.0); // B1
    aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("LCM should return Err:502 for a matrix with values less than 0",
                                 u"Err:502"_ustr, aVal);
    m_pDoc->SetValue(0, 0, 0, 15.0); // A1
    m_pDoc->SetValue(0, 1, 0, 0.0); // A2
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of LCM for failed", 0.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(1, 0, 0, 5.0); // B1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of LCM for failed", 0.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(0, 1, 0, 10.0); // A2
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of LCM for failed", 30.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(1, 0, 0, 30.0); // B1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of LCM for failed", 30.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(0, 0, 0, 20.0); // A1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of LCM for failed", 60.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(1, 1, 0, 125.0); // B2
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of LCM for failed", 1500.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(1, 0, 0, 99.0); // B1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of LCM for failed", 49500.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(0, 1, 0, 37.0); // A2
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of LCM for failed", 1831500.0,
                                 m_pDoc->GetValue(aPos));

    // with floor
    m_pDoc->SetValue(1, 0, 0, 99.89); // B1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of LCM for failed", 1831500.0,
                                 m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(1, 1, 0, 11.32); // B2
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of LCM for failed", 73260.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(0, 0, 0, 22.58); // A1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of LCM for failed", 7326.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(0, 1, 0, 3.99); // A2
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of LCM for failed", 198.0, m_pDoc->GetValue(aPos));

    // inline array
    m_pDoc->SetString(aPos, u"=LCM({3;6;9})"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of LCM for failed", 18.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(aPos, u"=LCM({150;0})"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of LCM for failed", 0.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(aPos, u"=LCM({-3;6;9})"_ustr);
    aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("LCM should return Err:502 for an array with values less than 0",
                                 u"Err:502"_ustr, aVal);
    m_pDoc->SetString(aPos, u"=LCM({\"a\";6;9})"_ustr);
    aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("LCM should return Err:502 for an array with strings",
                                 u"Err:502"_ustr, aVal);

    //many inline array
    m_pDoc->SetString(aPos, u"=LCM({6;6;6};{3;6;9})"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of LCM for failed", 18.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(aPos, u"=LCM({300;300;300};{150;0})"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of LCM for failed", 0.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(aPos, u"=LCM({3;6;9};{3;-6;9})"_ustr);
    aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("LCM should return Err:502 for an array with values less than 0",
                                 u"Err:502"_ustr, aVal);
    m_pDoc->SetString(aPos, u"=LCM({3;6;9};{\"a\";6;9})"_ustr);
    aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("LCM should return Err:502 for an array with strings",
                                 u"Err:502"_ustr, aVal);

    m_pDoc->SetString(aPos, u"=LCM(12;24;36;48;60)"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of LCM for failed", 720.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(aPos, u"=LCM(0;12;24;36;48;60)"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of LCM for failed", 0.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(aPos, u"=LCM(\"a\";1)"_ustr);
    aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("LCM should return #VALUE! for an array with strings",
                                 u"#VALUE!"_ustr, aVal);

    m_pDoc->DeleteTab(0);
#endif
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncSUMSQ)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn auto calc on.

    m_pDoc->InsertTab(0, u"SUMSQTest"_ustr);

    ScAddress aPos(4, 0, 0);

    m_pDoc->SetString(aPos, u"=SUMSQ(A1)"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMSQ for failed", 0.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(0, 0, 0, 1.0); // A1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMSQ for failed", 1.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(0, 0, 0, -1.0); // A1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMSQ for failed", 1.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(0, 1, 0, -2.0); // A2
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMSQ for failed", 1.0, m_pDoc->GetValue(aPos));

    m_pDoc->SetString(aPos, u"=SUMSQ(A1:A3)"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMSQ for failed", 5.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(1, 0, 0, 3.0); // B1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMSQ for failed", 5.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(aPos, u"=SUMSQ(A1:C3)"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMSQ for failed", 14.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(1, 1, 0, -4.0); // B2
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMSQ for failed", 30.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(1, 2, 0, u"a"_ustr); // B3
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMSQ with a string for failed", 30.0,
                                 m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(1, 2, 0, 0.0); // B3
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMSQ with a string for failed", 30.0,
                                 m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(0, 2, 0, 6.0); // A3
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMSQ with a string for failed", 66.0,
                                 m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(2, 0, 0, -5.0); // C1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMSQ with a string for failed", 91.0,
                                 m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(2, 1, 0, 3.0); // C2
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMSQ with a string for failed", 100.0,
                                 m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(2, 2, 0, 2.0); // C3
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMSQ with a string for failed", 104.0,
                                 m_pDoc->GetValue(aPos));

    // inline array
    m_pDoc->SetString(aPos, u"=SUMSQ({1;2;3})"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMSQ for failed", 14.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(aPos, u"=SUMSQ({3;6;9})"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMSQ for failed", 126.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(aPos, u"=SUMSQ({15;0})"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMSQ for failed", 225.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(aPos, u"=SUMSQ({-3;3;1})"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMSQ for failed", 19.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(aPos, u"=SUMSQ({\"a\";-4;-5})"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMSQ for failed", 41.0, m_pDoc->GetValue(aPos));

    m_pDoc->SetString(aPos, u"=SUMSQ({2;3};{4;5})"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMSQ for failed", 54.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(aPos, u"=SUMSQ({-3;3;1};{-1})"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMSQ for failed", 20.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(aPos, u"=SUMSQ({-4};{1;4;2};{-5;7};{9})"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMSQ for failed", 192.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(aPos, u"=SUMSQ({-2;2};{1};{-1};{0;0;0;4})"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMSQ for failed", 26.0, m_pDoc->GetValue(aPos));

    m_pDoc->SetString(aPos, u"=SUMSQ(4;1;-3)"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMSQ for failed", 26.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(aPos, u"=SUMSQ(0;5;13;-7;-4)"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMSQ for failed", 259.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(aPos, u"=SUMSQ(0;12;24;36;48;60)"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMSQ for failed", 7920.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(aPos, u"=SUMSQ(0;-12;-24;36;-48;60)"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUMSQ for failed", 7920.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetString(aPos, u"=SUMSQ(\"a\";1;\"d\";-4;2)"_ustr);
    OUString aVal = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("SUMSQ should return #VALUE! for an array with strings",
                                 u"#VALUE!"_ustr, aVal);

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncMDETERM)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn auto calc on.

    m_pDoc->InsertTab(0, u"MDETERM_test"_ustr);
    ScAddress aPos(8, 0, 0);
    static constexpr std::u16string_view aColCodes(u"ABCDEFGH");
    OUStringBuffer aFormulaBuffer("=MDETERM(A1:B2)");
    for (SCSIZE nSize = 3; nSize <= 8; nSize++)
    {
        double fVal = 1.0;
        // Generate a singular integer matrix
        for (SCROW nRow = 0; nRow < static_cast<SCROW>(nSize); nRow++)
        {
            for (SCCOL nCol = 0; nCol < static_cast<SCCOL>(nSize); nCol++)
            {
                m_pDoc->SetValue(nCol, nRow, 0, fVal);
                fVal += 1.0;
            }
        }
        aFormulaBuffer[12] = aColCodes[nSize - 1];
        aFormulaBuffer[13] = static_cast<sal_Unicode>('0' + nSize);
        m_pDoc->SetString(aPos, aFormulaBuffer.toString());

#if SAL_TYPES_SIZEOFPOINTER == 4
        // On crappy 32-bit targets, presumably without extended precision on
        // interim results or optimization not catching it, this test fails
        // when comparing to 0.0, so have a narrow error margin. See also
        // commit message of 8140309d636d4a870875f2dd75ed3dfff2c0fbaf
        CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(
            "Calculation of MDETERM incorrect for singular integer matrix", 0.0,
            m_pDoc->GetValue(aPos), 1e-12);
#else
        // Even on one (and only one) x86_64 target the result was
        // 6.34413156928661e-17 instead of 0.0 (tdf#99730) so lower the bar to
        // 10e-14.
        // Then again on aarch64, ppc64* and s390x it also fails.
        // Sigh... why do we even test this? The original complaint in tdf#32834
        // was about -9.51712667007776E-016
        CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(
            "Calculation of MDETERM incorrect for singular integer matrix", 0.0,
            m_pDoc->GetValue(aPos), 1e-14);
#endif
    }

    int const aVals[] = { 23, 31, 13, 12, 34, 64, 34, 31, 98, 32, 33, 63, 45, 54, 65, 76 };
    int nIdx = 0;
    for (SCROW nRow = 0; nRow < 4; nRow++)
        for (SCCOL nCol = 0; nCol < 4; nCol++)
            m_pDoc->SetValue(nCol, nRow, 0, static_cast<double>(aVals[nIdx++]));
    m_pDoc->SetString(aPos, u"=MDETERM(A1:D4)"_ustr);
    // Following test is conservative in the sense that on Linux x86_64 the error is less that 1.0E-9
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(
        "Calculation of MDETERM incorrect for non-singular integer matrix", -180655.0,
        m_pDoc->GetValue(aPos), 1.0E-6);
    m_pDoc->DeleteTab(0);
}

namespace
{
/// Element of a matrix whose values are listed column by column.
double lcl_GetElement(const std::vector<double>& rMatrix, size_t nRowCount, size_t nRow,
                      size_t nColumn)
{
    return rMatrix[nColumn * nRowCount + nRow];
}

/** Decompose a matrix and check everything the result promises: the shapes of
    the three factors, that the singular values are not negative and come
    largest first, that the vectors are of length one and mutually orthogonal,
    and that multiplying the factors back together gives the matrix again.
 */
sc::SingularValueDecompositionResult
decomposeAndCheckPromises(const std::vector<double>& rValues, size_t nRowCount, size_t nColumnCount)
{
    const size_t nRank = std::min(nRowCount, nColumnCount);

    sc::SingularValueDecompositionResult aResult;
    sc::DecomposeSingularValues(rValues, nRowCount, nColumnCount, aResult);

    CPPUNIT_ASSERT_MESSAGE("the columns reached mutual orthogonality", aResult.mbConverged);
    CPPUNIT_ASSERT_EQUAL(nRank, aResult.maSingularValues.size());
    CPPUNIT_ASSERT_EQUAL(nRowCount * nRank, aResult.maLeftVectors.size());
    CPPUNIT_ASSERT_EQUAL(nColumnCount * nRank, aResult.maRightVectors.size());

    for (size_t nIndex = 0; nIndex < nRank; ++nIndex)
    {
        CPPUNIT_ASSERT_MESSAGE("a singular value is not negative",
                               aResult.maSingularValues[nIndex] >= 0.0);
        if (nIndex > 0)
            CPPUNIT_ASSERT_MESSAGE("the singular values come largest first",
                                   aResult.maSingularValues[nIndex - 1]
                                       >= aResult.maSingularValues[nIndex]);
    }

    const double fLargest = aResult.maSingularValues[0];
    const double fTolerance
        = fLargest * static_cast<double>(nRank) * 32.0 * std::numeric_limits<double>::epsilon();

    for (size_t nRow = 0; nRow < nRowCount; ++nRow)
    {
        for (size_t nColumn = 0; nColumn < nColumnCount; ++nColumn)
        {
            KahanSum aSum;
            for (size_t nIndex = 0; nIndex < nRank; ++nIndex)
                aSum += lcl_GetElement(aResult.maLeftVectors, nRowCount, nRow, nIndex)
                        * aResult.maSingularValues[nIndex]
                        * lcl_GetElement(aResult.maRightVectors, nColumnCount, nColumn, nIndex);
            CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("the factors multiply back to the matrix",
                                                 lcl_GetElement(rValues, nRowCount, nRow, nColumn),
                                                 aSum.get(), fTolerance);
        }
    }

    // A left vector comes back as all zeros when no direction belongs to it,
    // which happens exactly when its singular value is negligible next to the
    // largest one.
    std::vector<bool> aLeftIsNull(nRank, false);
    for (size_t nIndex = 0; nIndex < nRank; ++nIndex)
    {
        bool bAllZero = true;
        for (size_t nRow = 0; nRow < nRowCount && bAllZero; ++nRow)
            bAllZero = lcl_GetElement(aResult.maLeftVectors, nRowCount, nRow, nIndex) == 0.0;
        aLeftIsNull[nIndex] = bAllZero;
        if (bAllZero)
            CPPUNIT_ASSERT_MESSAGE("only a negligible singular value has no direction",
                                   aResult.maSingularValues[nIndex] <= fLargest * 1e-14);
    }

    const double fUnitTolerance
        = static_cast<double>(nRank) * 32.0 * std::numeric_limits<double>::epsilon();
    for (size_t nFirst = 0; nFirst < nRank; ++nFirst)
    {
        for (size_t nSecond = nFirst; nSecond < nRank; ++nSecond)
        {
            const double fExpected = nFirst == nSecond ? 1.0 : 0.0;

            KahanSum aRightProduct;
            for (size_t nRow = 0; nRow < nColumnCount; ++nRow)
                aRightProduct
                    += lcl_GetElement(aResult.maRightVectors, nColumnCount, nRow, nFirst)
                       * lcl_GetElement(aResult.maRightVectors, nColumnCount, nRow, nSecond);
            CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("the right vectors are orthogonal unit vectors",
                                                 fExpected, aRightProduct.get(), fUnitTolerance);

            if (aLeftIsNull[nFirst] || aLeftIsNull[nSecond])
                continue;

            KahanSum aLeftProduct;
            for (size_t nRow = 0; nRow < nRowCount; ++nRow)
                aLeftProduct += lcl_GetElement(aResult.maLeftVectors, nRowCount, nRow, nFirst)
                                * lcl_GetElement(aResult.maLeftVectors, nRowCount, nRow, nSecond);
            CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("the left vectors are orthogonal unit vectors",
                                                 fExpected, aLeftProduct.get(), fUnitTolerance);
        }
    }

    return aResult;
}
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testSingularValuesOfDiagonalMatrixAreItsSortedMagnitudes)
{
    // The columns of a diagonal matrix already stand at right angles, so its
    // singular values are the sizes of the numbers on the diagonal, put in
    // order.
    const std::vector<double> aTwoByTwo{ 2.0, 0.0, 0.0, -3.0 };
    sc::SingularValueDecompositionResult aResult = decomposeAndCheckPromises(aTwoByTwo, 2, 2);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(3.0, aResult.maSingularValues[0], 1e-14);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(2.0, aResult.maSingularValues[1], 1e-14);

    // The negative sign cannot go into the singular value, so it lands in the
    // left vector.
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.0, lcl_GetElement(aResult.maLeftVectors, 2, 0, 0), 1e-14);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(-1.0, lcl_GetElement(aResult.maLeftVectors, 2, 1, 0), 1e-14);

    // Three distinct values pin that the sort permutes both families of
    // vectors the same way.
    const std::vector<double> aThreeByThree{ 1.0, 0.0, 0.0, 0.0, 5.0, 0.0, 0.0, 0.0, 3.0 };
    aResult = decomposeAndCheckPromises(aThreeByThree, 3, 3);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(5.0, aResult.maSingularValues[0], 1e-14);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(3.0, aResult.maSingularValues[1], 1e-14);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(1.0, aResult.maSingularValues[2], 1e-14);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testSingularValuesOfMixedMatrixMatchTheirInvariants)
{
    // Two columns that are neither parallel nor at right angles, the smallest
    // input whose singular values are not simply its elements. They are the
    // square roots of 45 and 5.
    const std::vector<double> aValues{ 3.0, 4.0, 0.0, 5.0 };
    const sc::SingularValueDecompositionResult aResult = decomposeAndCheckPromises(aValues, 2, 2);

    CPPUNIT_ASSERT_DOUBLES_EQUAL(std::sqrt(45.0), aResult.maSingularValues[0], 1e-13);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(std::sqrt(5.0), aResult.maSingularValues[1], 1e-13);

    // The singular values multiply to the size of the determinant and their
    // squares add up to the sum of the squares of all the elements.
    CPPUNIT_ASSERT_DOUBLES_EQUAL(15.0, aResult.maSingularValues[0] * aResult.maSingularValues[1],
                                 1e-13);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(50.0,
                                 aResult.maSingularValues[0] * aResult.maSingularValues[0]
                                     + aResult.maSingularValues[1] * aResult.maSingularValues[1],
                                 1e-12);

    CPPUNIT_ASSERT_MESSAGE("one rotation settles a two column matrix", aResult.mnSweepCount <= 2);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testRankDeficientInputLeavesNullDirectionUndetermined)
{
    // The second column is twice the first, so the matrix has rank one.
    const std::vector<double> aValues{ 1.0, 2.0, 3.0, 2.0, 4.0, 6.0 };
    const sc::SingularValueDecompositionResult aResult = decomposeAndCheckPromises(aValues, 3, 2);

    CPPUNIT_ASSERT_DOUBLES_EQUAL(std::sqrt(70.0), aResult.maSingularValues[0], 1e-13);
    CPPUNIT_ASSERT_MESSAGE("the second singular value counts as zero",
                           aResult.maSingularValues[1] < aResult.maSingularValues[0] * 1e-14);

    // No unit direction belongs to a singular value of zero, so the vector
    // comes back as zeros rather than as an arbitrary choice.
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.0, lcl_GetElement(aResult.maLeftVectors, 3, 0, 1), 0.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.0, lcl_GetElement(aResult.maLeftVectors, 3, 1, 1), 0.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.0, lcl_GetElement(aResult.maLeftVectors, 3, 2, 1), 0.0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testWideInputDecomposesLikeItsTranspose)
{
    // Two rows and three columns, so the work runs on the transpose and the
    // two families of vectors have to be swapped back afterwards.
    const std::vector<double> aWide{ 1.0, 4.0, 2.0, 5.0, 3.0, 6.0 };
    const sc::SingularValueDecompositionResult aWideResult = decomposeAndCheckPromises(aWide, 2, 3);

    const std::vector<double> aTall{ 1.0, 2.0, 3.0, 4.0, 5.0, 6.0 };
    const sc::SingularValueDecompositionResult aTallResult = decomposeAndCheckPromises(aTall, 3, 2);

    CPPUNIT_ASSERT_EQUAL(aTallResult.maSingularValues.size(), aWideResult.maSingularValues.size());
    for (size_t nIndex = 0; nIndex < aWideResult.maSingularValues.size(); ++nIndex)
        CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(
            "transposing a matrix leaves its singular values alone",
            aTallResult.maSingularValues[nIndex], aWideResult.maSingularValues[nIndex], 1e-13);

    // The squares of the singular values add up to the sum of the squares of
    // all the elements, which is 91 for both.
    CPPUNIT_ASSERT_DOUBLES_EQUAL(91.0,
                                 aWideResult.maSingularValues[0] * aWideResult.maSingularValues[0]
                                     + aWideResult.maSingularValues[1]
                                           * aWideResult.maSingularValues[1],
                                 1e-12);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testSingleValueInputCarriesItsSignInTheLeftVector)
{
    const std::vector<double> aSingle{ -5.0 };
    sc::SingularValueDecompositionResult aResult = decomposeAndCheckPromises(aSingle, 1, 1);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(5.0, aResult.maSingularValues[0], 1e-14);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(-1.0, aResult.maLeftVectors[0], 1e-14);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(1.0, aResult.maRightVectors[0], 1e-14);

    // A single column has no pair to rotate against, so it only gets scaled to
    // length one.
    const std::vector<double> aColumn{ 3.0, 4.0 };
    aResult = decomposeAndCheckPromises(aColumn, 2, 1);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aResult.maSingularValues.size());
    CPPUNIT_ASSERT_DOUBLES_EQUAL(5.0, aResult.maSingularValues[0], 1e-14);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.6, aResult.maLeftVectors[0], 1e-14);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.8, aResult.maLeftVectors[1], 1e-14);

    // The same values as a single row put that direction on the other side.
    const std::vector<double> aRow{ 3.0, 4.0 };
    aResult = decomposeAndCheckPromises(aRow, 1, 2);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aResult.maSingularValues.size());
    CPPUNIT_ASSERT_DOUBLES_EQUAL(5.0, aResult.maSingularValues[0], 1e-14);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(1.0, aResult.maLeftVectors[0], 1e-14);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.6, aResult.maRightVectors[0], 1e-14);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.8, aResult.maRightVectors[1], 1e-14);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testAllZeroInputHasNoSingularValueAboveZero)
{
    const std::vector<double> aValues(6, 0.0);
    sc::SingularValueDecompositionResult aResult;
    sc::DecomposeSingularValues(aValues, 3, 2, aResult);

    CPPUNIT_ASSERT(aResult.mbConverged);
    CPPUNIT_ASSERT_EQUAL(size_t(2), aResult.maSingularValues.size());
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.0, aResult.maSingularValues[0], 0.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.0, aResult.maSingularValues[1], 0.0);

    for (const double fValue : aResult.maLeftVectors)
        CPPUNIT_ASSERT_DOUBLES_EQUAL(0.0, fValue, 0.0);

    // Nothing rotates, so the right vectors are left as the axes they started
    // out as.
    const std::vector<double> aExpectedRight{ 1.0, 0.0, 0.0, 1.0 };
    CPPUNIT_ASSERT_MESSAGE("Right vectors must remain as the axes they started out as",
                           std::ranges::equal(aExpectedRight, aResult.maRightVectors));
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testScalingTheInputScalesOnlyTheSingularValues)
{
    const std::vector<double> aValues{ 1.0, 2.0, 3.0, 4.0, 5.0, 6.0 };
    const sc::SingularValueDecompositionResult aPlain = decomposeAndCheckPromises(aValues, 3, 2);

    // Every element is squared while an angle is worked out, so without a
    // scaling step these two would square to infinity and to zero.
    for (const double fFactor : { 1e200, 1e-200 })
    {
        std::vector<double> aScaled(aValues.size());
        std::transform(aValues.begin(), aValues.end(), aScaled.begin(),
                       [fFactor](double fValue) { return fValue * fFactor; });

        const sc::SingularValueDecompositionResult aResult
            = decomposeAndCheckPromises(aScaled, 3, 2);
        for (size_t nIndex = 0; nIndex < aResult.maSingularValues.size(); ++nIndex)
        {
            CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(
                "the singular values grow by the factor the matrix grew by",
                aPlain.maSingularValues[nIndex] * fFactor, aResult.maSingularValues[nIndex],
                aPlain.maSingularValues[0] * fFactor * 1e-13);
        }
        // The directions do not depend on how big the matrix is.
        for (size_t nIndex = 0; nIndex < aResult.maLeftVectors.size(); ++nIndex)
            CPPUNIT_ASSERT_DOUBLES_EQUAL(aPlain.maLeftVectors[nIndex],
                                         aResult.maLeftVectors[nIndex], 1e-13);
        for (size_t nIndex = 0; nIndex < aResult.maRightVectors.size(); ++nIndex)
            CPPUNIT_ASSERT_DOUBLES_EQUAL(aPlain.maRightVectors[nIndex],
                                         aResult.maRightVectors[nIndex], 1e-13);
    }
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testDecompositionSettlesWellWithinTheSweepLimit)
{
    // Twelve columns of forty values each, from a recurrence rather than a
    // random source so that the sweep count below is reproducible. The
    // recurrence runs far longer than the 480 values taken from it, so no two
    // columns come out alike and the matrix has full rank.
    const size_t nRowCount = 40;
    const size_t nColumnCount = 12;
    std::vector<double> aValues(nRowCount * nColumnCount);
    sal_uInt32 nState = 12345;
    for (double& rValue : aValues)
    {
        nState = nState * 1103515245 + 12345;
        rValue = static_cast<double>(static_cast<int>((nState >> 16) % 1000) - 500);
    }

    const sc::SingularValueDecompositionResult aResult
        = decomposeAndCheckPromises(aValues, nRowCount, nColumnCount);
    CPPUNIT_ASSERT_MESSAGE("the sweeps settle long before the limit stops them",
                           aResult.mnSweepCount <= 20);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncMSVD)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"MSVD_test"_ustr);

    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);

    // Three rows and two columns, the second column twice the first, so the
    // matrix has rank one and only one singular value above zero.
    const double aValues[3][2] = { { 1.0, 2.0 }, { 2.0, 4.0 }, { 3.0, 6.0 } };
    for (SCROW nRow = 0; nRow < 3; ++nRow)
        for (SCCOL nCol = 0; nCol < 2; ++nCol)
            m_pDoc->SetValue(nCol, nRow, 0, aValues[nRow][nCol]);

    // Left as three rows by two columns.
    m_pDoc->InsertMatrixFormula(3, 0, 4, 2, aMark, u"=MSVD(A1:B3;1)"_ustr);
    // The direction of the one column that carries a singular value above
    // zero, which is the shared direction of both input columns.
    const double fLength = std::sqrt(14.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(1.0 / fLength, m_pDoc->GetValue(ScAddress(3, 0, 0)), 1e-13);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(2.0 / fLength, m_pDoc->GetValue(ScAddress(3, 1, 0)), 1e-13);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(3.0 / fLength, m_pDoc->GetValue(ScAddress(3, 2, 0)), 1e-13);
    // Nothing points along the second singular value, so that column is zeros.
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.0, m_pDoc->GetValue(ScAddress(4, 0, 0)), 0.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.0, m_pDoc->GetValue(ScAddress(4, 1, 0)), 0.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.0, m_pDoc->GetValue(ScAddress(4, 2, 0)), 0.0);

    // The singular values fill a single column, and leaving the part out asks
    // for the same thing.
    m_pDoc->InsertMatrixFormula(5, 0, 5, 1, aMark, u"=MSVD(A1:B3;2)"_ustr);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(std::sqrt(70.0), m_pDoc->GetValue(ScAddress(5, 0, 0)), 1e-13);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.0, m_pDoc->GetValue(ScAddress(5, 1, 0)), 1e-13);
    m_pDoc->InsertMatrixFormula(6, 0, 6, 1, aMark, u"=MSVD(A1:B3)"_ustr);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(std::sqrt(70.0), m_pDoc->GetValue(ScAddress(6, 0, 0)), 1e-13);

    // Right as two rows by two columns, the input having two columns.
    m_pDoc->InsertMatrixFormula(7, 0, 8, 1, aMark, u"=MSVD(A1:B3;3)"_ustr);
    const double fRightLength = std::sqrt(5.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(1.0 / fRightLength, m_pDoc->GetValue(ScAddress(7, 0, 0)), 1e-13);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(2.0 / fRightLength, m_pDoc->GetValue(ScAddress(7, 1, 0)), 1e-13);

    // The singular values on a diagonal, so the whole decomposition can be
    // multiplied back together with MMULT.
    m_pDoc->InsertMatrixFormula(9, 0, 10, 1, aMark, u"=MSVD(A1:B3;4)"_ustr);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(std::sqrt(70.0), m_pDoc->GetValue(ScAddress(9, 0, 0)), 1e-13);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.0, m_pDoc->GetValue(ScAddress(10, 0, 0)), 1e-13);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.0, m_pDoc->GetValue(ScAddress(9, 1, 0)), 1e-13);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.0, m_pDoc->GetValue(ScAddress(10, 1, 0)), 1e-13);

    // Multiplying the three factors reproduces the input.
    m_pDoc->InsertMatrixFormula(
        3, 5, 4, 7, aMark,
        u"=MMULT(MMULT(MSVD(A1:B3;1);MSVD(A1:B3;4));TRANSPOSE(MSVD(A1:B3;3)))"_ustr);
    for (SCROW nRow = 0; nRow < 3; ++nRow)
        for (SCCOL nCol = 0; nCol < 2; ++nCol)
            CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(
                "the three factors multiply back to the input", aValues[nRow][nCol],
                m_pDoc->GetValue(ScAddress(3 + nCol, 5 + nRow, 0)), 1e-12);

    // A part outside the four the function offers is rejected.
    m_pDoc->SetString(ScAddress(0, 10, 0), u"=MSVD(A1:B3;0)"_ustr);
    CPPUNIT_ASSERT_EQUAL(int(FormulaError::NoValue), int(m_pDoc->GetErrCode(ScAddress(0, 10, 0))));
    m_pDoc->SetString(ScAddress(0, 11, 0), u"=MSVD(A1:B3;5)"_ustr);
    CPPUNIT_ASSERT_EQUAL(int(FormulaError::NoValue), int(m_pDoc->GetErrCode(ScAddress(0, 11, 0))));

    // Text where an array belongs gives an error rather than a number.
    m_pDoc->SetString(ScAddress(0, 12, 0), u"=MSVD(\"x\")"_ustr);
    CPPUNIT_ASSERT_MESSAGE("text is not an array to decompose",
                           m_pDoc->GetErrCode(ScAddress(0, 12, 0)) != FormulaError::NONE);

    // Text inside the range is rejected as well, the same as MDETERM and
    // MINVERSE reject it.
    m_pDoc->SetString(ScAddress(1, 2, 0), u"text"_ustr);
    m_pDoc->SetString(ScAddress(0, 13, 0), u"=MSVD(A1:B3;2)"_ustr);
    CPPUNIT_ASSERT_EQUAL(int(FormulaError::NoValue), int(m_pDoc->GetErrCode(ScAddress(0, 13, 0))));
    m_pDoc->SetValue(1, 2, 0, 6.0);

    // An error anywhere in the range comes back out, rather than being folded
    // into the arithmetic as a value that is not a number.
    m_pDoc->SetString(ScAddress(1, 2, 0), u"=1/0"_ustr);
    m_pDoc->SetString(ScAddress(0, 14, 0), u"=MSVD(A1:B3;2)"_ustr);
    CPPUNIT_ASSERT_EQUAL(int(FormulaError::DivisionByZero),
                         int(m_pDoc->GetErrCode(ScAddress(0, 14, 0))));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncMSVDCarriesANamespaceIntoDocuments)
{
    // Both file formats write the name in the space that marks it as belonging
    // to this implementation, so a reader that does not know it says so.
    CPPUNIT_ASSERT(m_pDoc->InsertTab(0, u"Test"_ustr));

    ScAddress aPosition(0, 0, 0);
    ScCompiler aCompiler(*m_pDoc, aPosition, FormulaGrammar::GRAM_ENGLISH);
    std::unique_ptr<ScTokenArray> pTokens(aCompiler.CompileString(u"=MSVD(A1:B2;2)"_ustr));
    CPPUNIT_ASSERT(pTokens);

    sc::TokenStringContext aOdfContext(*m_pDoc, formula::FormulaGrammar::GRAM_ODFF);
    const OUString aOdfFormula = pTokens->CreateString(aOdfContext, aPosition);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("the name written into an ODF spreadsheet", true,
                                 aOdfFormula.startsWith(u"COM.COLLABORAOFFICE.MSVD("));

    sc::TokenStringContext aOoxmlContext(*m_pDoc, formula::FormulaGrammar::GRAM_OOXML);
    const OUString aOoxmlFormula = pTokens->CreateString(aOoxmlContext, aPosition);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("the name written into an OOXML workbook", true,
                                 aOoxmlFormula.startsWith(u"_xlfn.COM.COLLABORAOFFICE.MSVD("));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFormulaErrorPropagation)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn auto calc on.

    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);
    ScAddress aPos, aPos2;
    static constexpr OUString aTRUE(u"TRUE"_ustr);
    static constexpr OUString aFALSE(u"FALSE"_ustr);

    aPos.Set(0, 0, 0); // A1
    m_pDoc->SetValue(aPos, 1.0);
    aPos.IncCol(); // B1
    m_pDoc->SetValue(aPos, 2.0);
    aPos.IncCol();

    aPos.IncRow(); // C2
    m_pDoc->SetString(aPos, u"=ISERROR(A1:B1+3)"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE(aPos.Format(ScRefFlags::VALID).toUtf8().getStr(), aTRUE,
                                 m_pDoc->GetString(aPos));

    aPos.IncRow(); // C3
    m_pDoc->SetString(aPos, u"=ISERROR(A1:B1+{3})"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE(aPos.Format(ScRefFlags::VALID).toUtf8().getStr(), aTRUE,
                                 m_pDoc->GetString(aPos));
    aPos.IncRow(); // C4
    aPos2 = aPos;
    aPos2.IncCol(); // D4
    m_pDoc->InsertMatrixFormula(aPos.Col(), aPos.Row(), aPos2.Col(), aPos2.Row(), aMark,
                                u"=ISERROR(A1:B1+{3})"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE(aPos.Format(ScRefFlags::VALID).toUtf8().getStr(), aFALSE,
                                 m_pDoc->GetString(aPos));
    CPPUNIT_ASSERT_EQUAL_MESSAGE(aPos2.Format(ScRefFlags::VALID).toUtf8().getStr(), aFALSE,
                                 m_pDoc->GetString(aPos2));

    aPos.IncRow(); // C5
    m_pDoc->SetString(aPos, u"=ISERROR({1;\"x\"}+{3;4})"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE(aPos.Format(ScRefFlags::VALID).toUtf8().getStr(), aFALSE,
                                 m_pDoc->GetString(aPos));
    aPos.IncRow(); // C6
    aPos2 = aPos;
    aPos2.IncCol(); // D6
    m_pDoc->InsertMatrixFormula(aPos.Col(), aPos.Row(), aPos2.Col(), aPos2.Row(), aMark,
                                u"=ISERROR({1;\"x\"}+{3;4})"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE(aPos.Format(ScRefFlags::VALID).toUtf8().getStr(), aFALSE,
                                 m_pDoc->GetString(aPos));
    CPPUNIT_ASSERT_EQUAL_MESSAGE(aPos2.Format(ScRefFlags::VALID).toUtf8().getStr(), aTRUE,
                                 m_pDoc->GetString(aPos2));

    aPos.IncRow(); // C7
    m_pDoc->SetString(aPos, u"=ISERROR({\"x\";2}+{3;4})"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE(aPos.Format(ScRefFlags::VALID).toUtf8().getStr(), aTRUE,
                                 m_pDoc->GetString(aPos));
    aPos.IncRow(); // C8
    aPos2 = aPos;
    aPos2.IncCol(); // D8
    m_pDoc->InsertMatrixFormula(aPos.Col(), aPos.Row(), aPos2.Col(), aPos2.Row(), aMark,
                                u"=ISERROR({\"x\";2}+{3;4})"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE(aPos.Format(ScRefFlags::VALID).toUtf8().getStr(), aTRUE,
                                 m_pDoc->GetString(aPos));
    CPPUNIT_ASSERT_EQUAL_MESSAGE(aPos2.Format(ScRefFlags::VALID).toUtf8().getStr(), aFALSE,
                                 m_pDoc->GetString(aPos2));

    aPos.IncRow(); // C9
    m_pDoc->SetString(aPos, u"=ISERROR(({1;\"x\"}+{3;4})-{5;6})"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE(aPos.Format(ScRefFlags::VALID).toUtf8().getStr(), aFALSE,
                                 m_pDoc->GetString(aPos));
    aPos.IncRow(); // C10
    aPos2 = aPos;
    aPos2.IncCol(); // D10
    m_pDoc->InsertMatrixFormula(aPos.Col(), aPos.Row(), aPos2.Col(), aPos2.Row(), aMark,
                                u"=ISERROR(({1;\"x\"}+{3;4})-{5;6})"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE(aPos.Format(ScRefFlags::VALID).toUtf8().getStr(), aFALSE,
                                 m_pDoc->GetString(aPos));
    CPPUNIT_ASSERT_EQUAL_MESSAGE(aPos2.Format(ScRefFlags::VALID).toUtf8().getStr(), aTRUE,
                                 m_pDoc->GetString(aPos2));

    aPos.IncRow(); // C11
    m_pDoc->SetString(aPos, u"=ISERROR(({\"x\";2}+{3;4})-{5;6})"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE(aPos.Format(ScRefFlags::VALID).toUtf8().getStr(), aTRUE,
                                 m_pDoc->GetString(aPos));
    aPos.IncRow(); // C12
    aPos2 = aPos;
    aPos2.IncCol(); // D12
    m_pDoc->InsertMatrixFormula(aPos.Col(), aPos.Row(), aPos2.Col(), aPos2.Row(), aMark,
                                u"=ISERROR(({\"x\";2}+{3;4})-{5;6})"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE(aPos.Format(ScRefFlags::VALID).toUtf8().getStr(), aTRUE,
                                 m_pDoc->GetString(aPos));
    CPPUNIT_ASSERT_EQUAL_MESSAGE(aPos2.Format(ScRefFlags::VALID).toUtf8().getStr(), aFALSE,
                                 m_pDoc->GetString(aPos2));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testTdf97369)
{
    const SCROW TOTAL_ROWS = 330;
    const SCROW ROW_RANGE = 10;
    const SCROW START1 = 9;
    const SCROW END1 = 159;
    const SCROW START2 = 169;
    const SCROW END2 = 319;

    const double SHIFT1 = 200;
    const double SHIFT2 = 400;

    CPPUNIT_ASSERT_MESSAGE("failed to insert sheet", m_pDoc->InsertTab(0, u"tdf97369"_ustr));

    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn on auto calc.

    // set up columns A, B, C
    for (SCROW i = 0; i < TOTAL_ROWS; ++i)
    {
        m_pDoc->SetValue(ScAddress(0, i, 0), i); // A
        m_pDoc->SetValue(ScAddress(1, i, 0), i + SHIFT1); // B
        m_pDoc->SetValue(ScAddress(2, i, 0), i + SHIFT2); // C
    }

    const ColumnTest columnTest(m_pDoc, TOTAL_ROWS, START1, END1, START2, END2);

    auto lExpectedinD = [=](SCROW n) { return 3.0 * (n - START1) + SHIFT1 + SHIFT2; };
    columnTest(3, u"=SUM(A1:C1)"_ustr, lExpectedinD);

    auto lExpectedinE = [=](SCROW) { return SHIFT1 + SHIFT2; };
    columnTest(4, u"=SUM(A$1:C$1)"_ustr, lExpectedinE);

    auto lExpectedinF = [](SCROW n) { return ((2 * n + 1 - ROW_RANGE) * ROW_RANGE) / 2.0; };
    columnTest(5, u"=SUM(A1:A10)"_ustr, lExpectedinF);

    auto lExpectedinG = [](SCROW n) { return ((n + 1) * n) / 2.0; };
    columnTest(6, u"=SUM(A$1:A10)"_ustr, lExpectedinG);

    auto lExpectedinH = [=](SCROW n) {
        return 3.0 * (((2 * n + 1 - ROW_RANGE) * ROW_RANGE) / 2) + ROW_RANGE * (SHIFT1 + SHIFT2);
    };
    columnTest(7, u"=SUM(A1:C10)"_ustr, lExpectedinH);

    auto lExpectedinI = [=](SCROW) {
        return 3.0 * (((2 * START1 + 1 - ROW_RANGE) * ROW_RANGE) / 2)
               + ROW_RANGE * (SHIFT1 + SHIFT2);
    };
    columnTest(8, u"=SUM(A$1:C$10)"_ustr, lExpectedinI);

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testTdf97587)
{
    const SCROW TOTAL_ROWS = 150;
    const SCROW ROW_RANGE = 10;

    CPPUNIT_ASSERT_MESSAGE("failed to insert sheet", m_pDoc->InsertTab(0, u"tdf97587"_ustr));

    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn on auto calc.

    std::set<SCROW> emptyCells = { 0, 100 };
    for (SCROW i = 0; i < ROW_RANGE; ++i)
    {
        emptyCells.insert(i + TOTAL_ROWS / 3);
        emptyCells.insert(i + TOTAL_ROWS);
    }

    // set up columns A
    for (SCROW i = 0; i < TOTAL_ROWS; ++i)
    {
        if (emptyCells.find(i) != emptyCells.end())
            continue;
        m_pDoc->SetValue(ScAddress(0, i, 0), 1.0);
    }

    ScDocument aClipDoc(SCDOCMODE_CLIP);
    ScMarkData aMark(m_pDoc->GetSheetLimits());

    ScAddress aPos(1, 0, 0);
    m_pDoc->SetString(aPos, u"=SUM(A1:A10)"_ustr);

    // Copy formula cell to clipboard.
    ScClipParam aClipParam(ScRange(aPos), false);
    aMark.SetMarkArea(ScRange(aPos));
    m_pDoc->CopyToClip(aClipParam, &aClipDoc, &aMark, false, false);

    // Paste it to first range.
    ScRange aDestRange(1, 1, 0, 1, TOTAL_ROWS + ROW_RANGE, 0);
    aMark.SetMarkArea(aDestRange);
    m_pDoc->CopyFromClip(aDestRange, aMark, InsertDeleteFlags::CONTENTS, nullptr, &aClipDoc);

    // Check the formula results in column B.
    for (SCROW i = 0; i < TOTAL_ROWS + 1; ++i)
    {
        int k = std::count_if(emptyCells.begin(), emptyCells.end(),
                              [=](SCROW n) { return (i <= n && n < i + ROW_RANGE); });
        double fExpected = ROW_RANGE - k;
        ASSERT_DOUBLES_EQUAL(fExpected, m_pDoc->GetValue(ScAddress(1, i, 0)));
    }
    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testTdf93415)
{
    CPPUNIT_ASSERT(m_pDoc->InsertTab(0, u"Sheet1"_ustr));

    ScCalcConfig aConfig;
    aConfig.SetStringRefSyntax(formula::FormulaGrammar::CONV_XL_R1C1);
    m_pDoc->SetCalcConfig(aConfig);
    m_pDoc->CalcAll();

    ScAddress aPos(0, 0, 0);
    m_pDoc->SetString(aPos, u"=ADDRESS(1;1;;;\"Sheet1\")"_ustr);

    // Without the fix in place, this would have failed with
    // - Expected: Sheet1!$A$1
    // - Actual  : Sheet1.$A$1
    CPPUNIT_ASSERT_EQUAL(u"Sheet1!$A$1"_ustr, m_pDoc->GetString(aPos));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testTdf132519)
{
    CPPUNIT_ASSERT(m_pDoc->InsertTab(0, u"Sheet1"_ustr));

    ScCalcConfig aConfig;
    aConfig.SetStringRefSyntax(formula::FormulaGrammar::CONV_XL_R1C1);
    m_pDoc->SetCalcConfig(aConfig);
    m_pDoc->CalcAll();

    m_pDoc->SetString(2, 0, 0, u"X"_ustr);
    m_pDoc->SetString(1, 0, 0, u"=CELL(\"ADDRESS\"; C1)"_ustr);
    m_pDoc->SetString(0, 0, 0, u"=INDIRECT(B1)"_ustr);

    // Without the fix in place, this test would have failed with
    // - Expected: X
    // - Actual  : #REF!
    CPPUNIT_ASSERT_EQUAL(u"X"_ustr, m_pDoc->GetString(0, 0, 0));

    CPPUNIT_ASSERT_EQUAL(u"R1C3"_ustr, m_pDoc->GetString(1, 0, 0));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testTdf127334)
{
    CPPUNIT_ASSERT(m_pDoc->InsertTab(0, u"Sheet1"_ustr));

    m_pDoc->SetString(
        0, 0, 0,
        u"= (((DATE(2019;9;17) + TIME(0;0;1)) - DATE(2019;9;17)) - TIME(0;0;1))/TIME(0;0;1)"_ustr);

    // Without the fix in place, this test would have failed with
    // - Expected: 0
    // - Actual  : 2.32e-07
    CPPUNIT_ASSERT_EQUAL(0.0, m_pDoc->GetValue(0, 0, 0));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testTdf100818)
{
    CPPUNIT_ASSERT(m_pDoc->InsertTab(0, u"Sheet1"_ustr));

    //Insert local range name
    ScRangeData* pLocal = new ScRangeData(*m_pDoc, u"local"_ustr, u"$Sheet1.$A$1"_ustr);
    std::unique_ptr<ScRangeName> pLocalRangeName(new ScRangeName);
    pLocalRangeName->insert(std::unique_ptr<ScRangeData>(pLocal));
    m_pDoc->SetRangeName(0, std::move(pLocalRangeName));

    m_pDoc->SetValue(0, 0, 0, 1.0);

    CPPUNIT_ASSERT(m_pDoc->InsertTab(1, u"Sheet2"_ustr));

    m_pDoc->SetString(0, 0, 1, u"=INDIRECT(\"Sheet1.local\")"_ustr);

    // Without the fix in place, this test would have failed with
    // - Expected: 1
    // - Actual  : #REF!
    CPPUNIT_ASSERT_EQUAL(u"1"_ustr, m_pDoc->GetString(0, 0, 1));

    m_pDoc->DeleteTab(1);
    m_pDoc->SetRangeName(0, nullptr); // Delete the names.
    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testMatConcat)
{
    CPPUNIT_ASSERT(m_pDoc->InsertTab(0, u"Test"_ustr));

    for (SCCOL nCol = 0; nCol < 10; ++nCol)
    {
        for (SCROW nRow = 0; nRow < 10; ++nRow)
        {
            m_pDoc->SetValue(ScAddress(nCol, nRow, 0), nCol * nRow);
        }
    }

    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);
    m_pDoc->InsertMatrixFormula(0, 12, 9, 21, aMark, u"=A1:J10&A1:J10"_ustr);

    for (SCCOL nCol = 0; nCol < 10; ++nCol)
    {
        for (SCROW nRow = 12; nRow < 22; ++nRow)
        {
            OUString aStr = m_pDoc->GetString(ScAddress(nCol, nRow, 0));
            CPPUNIT_ASSERT_EQUAL(OUString(OUString::number(nCol * (nRow - 12))
                                          + OUString::number(nCol * (nRow - 12))),
                                 aStr);
        }
    }

    { // Data in A12:B16
        std::vector<std::vector<const char*>> aData = {
            { "q", "w" }, { "a", "" }, { "", "x" }, { "", "" }, { "e", "r" },
        };

        ScAddress aPos(0, 11, 0);
        ScRange aRange = insertRangeData(m_pDoc, aPos, aData);
        CPPUNIT_ASSERT_EQUAL(aPos, aRange.aStart);
    }
    // Matrix formula in C17:C21
    m_pDoc->InsertMatrixFormula(2, 16, 2, 20, aMark, u"=A12:A16&B12:B16"_ustr);
    // Check proper concatenation including empty cells.
    OUString aStr;
    ScAddress aPos(2, 16, 0);
    aStr = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL(u"qw"_ustr, aStr);
    aPos.IncRow();
    aStr = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL(u"a"_ustr, aStr);
    aPos.IncRow();
    aStr = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL(u"x"_ustr, aStr);
    aPos.IncRow();
    aStr = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL(OUString(), aStr);
    aPos.IncRow();
    aStr = m_pDoc->GetString(aPos);
    CPPUNIT_ASSERT_EQUAL(u"er"_ustr, aStr);

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testMatConcatReplication)
{
    // if one of the matrices is a one column or row matrix
    // the matrix is replicated across the larger matrix
    CPPUNIT_ASSERT(m_pDoc->InsertTab(0, u"Test"_ustr));

    for (SCCOL nCol = 0; nCol < 10; ++nCol)
    {
        for (SCROW nRow = 0; nRow < 10; ++nRow)
        {
            m_pDoc->SetValue(ScAddress(nCol, nRow, 0), nCol * nRow);
        }
    }

    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);
    m_pDoc->InsertMatrixFormula(0, 12, 9, 21, aMark, u"=A1:J10&A1:J1"_ustr);

    for (SCCOL nCol = 0; nCol < 10; ++nCol)
    {
        for (SCROW nRow = 12; nRow < 22; ++nRow)
        {
            OUString aStr = m_pDoc->GetString(ScAddress(nCol, nRow, 0));
            CPPUNIT_ASSERT_EQUAL(OUString(OUString::number(nCol * (nRow - 12)) + "0"), aStr);
        }
    }

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testRefR1C1WholeCol)
{
    CPPUNIT_ASSERT(m_pDoc->InsertTab(0, u"Test"_ustr));

    ScAddress aPos(1, 1, 1);
    ScCompiler aComp(*m_pDoc, aPos, FormulaGrammar::GRAM_ENGLISH_XL_R1C1);
    std::unique_ptr<ScTokenArray> pTokens(aComp.CompileString(u"=C[10]"_ustr));
    sc::TokenStringContext aCxt(*m_pDoc, formula::FormulaGrammar::GRAM_ENGLISH);
    OUString aFormula = pTokens->CreateString(aCxt, aPos);

    CPPUNIT_ASSERT_EQUAL(u"L:L"_ustr, aFormula);

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testRefR1C1WholeRow)
{
    CPPUNIT_ASSERT(m_pDoc->InsertTab(0, u"Test"_ustr));

    ScAddress aPos(1, 1, 1);
    ScCompiler aComp(*m_pDoc, aPos, FormulaGrammar::GRAM_ENGLISH_XL_R1C1);
    std::unique_ptr<ScTokenArray> pTokens(aComp.CompileString(u"=R[3]"_ustr));
    sc::TokenStringContext aCxt(*m_pDoc, formula::FormulaGrammar::GRAM_ENGLISH);
    OUString aFormula = pTokens->CreateString(aCxt, aPos);

    CPPUNIT_ASSERT_EQUAL(u"5:5"_ustr, aFormula);

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testSingleCellCopyColumnLabel)
{
    ScDocOptions aOptions = m_pDoc->GetDocOptions();
    aOptions.SetLookUpColRowNames(true);
    m_pDoc->SetDocOptions(aOptions);
    m_pDoc->InsertTab(0, u"Test"_ustr);

    m_pDoc->SetString(0, 0, 0, u"a"_ustr);
    m_pDoc->SetValue(0, 1, 0, 1.0);
    m_pDoc->SetValue(0, 2, 0, 2.0);
    m_pDoc->SetValue(0, 3, 0, 3.0);
    m_pDoc->SetString(1, 1, 0, u"='a'"_ustr);

    double nVal = m_pDoc->GetValue(1, 1, 0);
    ASSERT_DOUBLES_EQUAL(1.0, nVal);

    ScDocument aClipDoc(SCDOCMODE_CLIP);
    copyToClip(m_pDoc, ScRange(1, 1, 0), &aClipDoc);
    pasteOneCellFromClip(m_pDoc, ScRange(1, 2, 0), &aClipDoc);
    nVal = m_pDoc->GetValue(1, 2, 0);
    ASSERT_DOUBLES_EQUAL(2.0, nVal);

    m_pDoc->DeleteTab(0);
}

// Significant whitespace operator intersection in Excel syntax, tdf#96426
CPPUNIT_TEST_FIXTURE(TestFormula2, testIntersectionOpExcel)
{
    CPPUNIT_ASSERT(m_pDoc->InsertTab(0, u"Test"_ustr));

    ScRangeName& rGlobalNames = m_pDoc->GetRangeName();
    // Horizontal cell range covering C2.
    rGlobalNames.insert(std::make_unique<ScRangeData>(*m_pDoc, u"horz"_ustr, u"$B$2:$D$2"_ustr));
    // Vertical cell range covering C2.
    rGlobalNames.insert(std::make_unique<ScRangeData>(*m_pDoc, u"vert"_ustr, u"$C$1:$C$3"_ustr));
    // Data in C2.
    m_pDoc->SetValue(2, 1, 0, 1.0);

    FormulaGrammarSwitch aFGSwitch(m_pDoc, formula::FormulaGrammar::GRAM_ENGLISH_XL_A1);

    // Choose formula positions that don't intersect with those data ranges.
    ScAddress aPos(0, 3, 0);
    m_pDoc->SetString(aPos, u"=B2:D2 C1:C3"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("A4 intersecting references failed", 1.0, m_pDoc->GetValue(aPos));
    aPos.IncRow();
    m_pDoc->SetString(aPos, u"=horz vert"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("A5 intersecting named expressions failed", 1.0,
                                 m_pDoc->GetValue(aPos));
    aPos.IncRow();
    m_pDoc->SetString(aPos, u"=(horz vert)*2"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("A6 calculating with intersecting named expressions failed", 2.0,
                                 m_pDoc->GetValue(aPos));
    aPos.IncRow();
    m_pDoc->SetString(aPos, u"=2*(horz vert)"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("A7 calculating with intersecting named expressions failed", 2.0,
                                 m_pDoc->GetValue(aPos));

    m_pDoc->DeleteTab(0);
}

//Test Subtotal and Aggregate during hide rows #tdf93171
CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncRowsHidden)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn auto calc on.
    m_pDoc->InsertTab(0, u"Test"_ustr);
    m_pDoc->SetValue(0, 0, 0, 1); //A1
    m_pDoc->SetValue(0, 1, 0, 2); //A2
    m_pDoc->SetValue(0, 2, 0, 4); //A3
    m_pDoc->SetValue(0, 3, 0, 8); //A4
    m_pDoc->SetValue(0, 4, 0, 16); //A5
    m_pDoc->SetValue(0, 5, 0, 32); //A6

    ScAddress aPos(0, 6, 0);
    m_pDoc->SetString(aPos, u"=SUBTOTAL(109; A1:A6)"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUBTOTAL failed", 63.0, m_pDoc->GetValue(aPos));
    //Hide row 1
    m_pDoc->SetRowHidden(0, 0, 0, true);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUBTOTAL failed", 62.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetRowHidden(0, 0, 0, false);
    //Hide row 2 and 3
    m_pDoc->SetRowHidden(1, 2, 0, true);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUBTOTAL failed", 57.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetRowHidden(1, 2, 0, false);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUBTOTAL failed", 63.0, m_pDoc->GetValue(aPos));

    m_pDoc->SetString(aPos, u"=AGGREGATE(9; 5; A1:A6)"_ustr); //9=SUM 5=Ignore only hidden rows
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of AGGREGATE failed", 63.0, m_pDoc->GetValue(aPos));
    //Hide row 1
    m_pDoc->SetRowHidden(0, 0, 0, true);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of AGGREGATE failed", 62.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetRowHidden(0, 0, 0, false);
    //Hide rows 3 to 5
    m_pDoc->SetRowHidden(2, 4, 0, true);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of AGGREGATE failed", 35.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetRowHidden(2, 4, 0, false);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of AGGREGATE failed", 63.0, m_pDoc->GetValue(aPos));

    m_pDoc->SetString(aPos, u"=SUM(A1:A6)"_ustr);
    m_pDoc->SetRowHidden(2, 4, 0, true);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Calculation of SUM failed", 63.0, m_pDoc->GetValue(aPos));

    m_pDoc->DeleteTab(0);
}

// Test COUNTIFS, SUMIFS, AVERAGEIFS in array context.
CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncSUMIFS)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn auto calc on.
    m_pDoc->InsertTab(0, u"Test"_ustr);

    // Data in A1:B7, query in A9:A11
    std::vector<std::vector<const char*>> aData = {
        { "a", "1" },  { "b", "2" },  { "c", "4" },  { "d", "8" },
        { "a", "16" }, { "b", "32" }, { "c", "64" }, { "" }, // {} doesn't work with some compilers
        { "a" },       { "b" },       { "c" },
    };

    insertRangeData(m_pDoc, ScAddress(0, 0, 0), aData);

    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);
    // Matrix formula in C8:C10 with SUMIFS
    m_pDoc->InsertMatrixFormula(2, 7, 2, 9, aMark, u"=SUMIFS(B1:B7;A1:A7;A9:A11)"_ustr);
    // Matrix formula in D8:D10 with COUNTIFS
    m_pDoc->InsertMatrixFormula(3, 7, 3, 9, aMark, u"=COUNTIFS(A1:A7;A9:A11)"_ustr);
    // Matrix formula in E8:E10 with AVERAGEIFS
    m_pDoc->InsertMatrixFormula(4, 7, 4, 9, aMark, u"=AVERAGEIFS(B1:B7;A1:A7;A9:A11)"_ustr);

    {
        // Result B1+B5, B2+B6, B3+B7 and counts and averages.
        std::vector<std::vector<const char*>> aCheck
            = { { "17", "2", "8.5" }, { "34", "2", "17" }, { "68", "2", "34" } };
        bool bGood = checkOutput(m_pDoc, ScRange(2, 7, 0, 4, 9, 0), aCheck,
                                 "SUMIFS, COUNTIFS and AVERAGEIFS in array context");
        CPPUNIT_ASSERT_MESSAGE("SUMIFS, COUNTIFS or AVERAGEIFS in array context failed", bGood);
    }

    // Matrix formula in G8:G10 with SUMIFS and reference list arrays.
    m_pDoc->InsertMatrixFormula(
        6, 7, 6, 9, aMark, u"=SUMIFS(OFFSET(B1;ROW(1:3);0;2);OFFSET(B1;ROW(1:3);0;2);\">4\")"_ustr);
    // Matrix formula in H8:H10 with COUNTIFS and reference list arrays.
    m_pDoc->InsertMatrixFormula(7, 7, 7, 9, aMark,
                                u"=COUNTIFS(OFFSET(B1;ROW(1:3);0;2);\">4\")"_ustr);
    // Matrix formula in I8:I10 with AVERAGEIFS and reference list arrays.
    m_pDoc->InsertMatrixFormula(
        8, 7, 8, 9, aMark,
        u"=AVERAGEIFS(OFFSET(B1;ROW(1:3);0;2);OFFSET(B1;ROW(1:3);0;2);\">4\")"_ustr);

    {
        // Result sums, counts and averages.
        std::vector<std::vector<const char*>> aCheck
            = { { "0", "0", "#DIV/0!" }, { "8", "1", "8" }, { "24", "2", "12" } };
        bool bGood = checkOutput(m_pDoc, ScRange(6, 7, 0, 8, 9, 0), aCheck,
                                 "SUMIFS, COUNTIFS and AVERAGEIFS with reference list arrays");
        CPPUNIT_ASSERT_MESSAGE("SUMIFS, COUNTIFS or AVERAGEIFS with reference list arrays failed",
                               bGood);
    }

    // Matrix formula in K8:K10 with SUMIFS and reference list array condition
    // and "normal" data range.
    m_pDoc->InsertMatrixFormula(10, 7, 10, 9, aMark,
                                u"=SUMIFS(B1:B2;OFFSET(B1;ROW(1:3);0;2);\">4\")"_ustr);
    // Matrix formula in L8:L10 with AVERAGEIFS and reference list array
    // condition and "normal" data range.
    m_pDoc->InsertMatrixFormula(11, 7, 11, 9, aMark,
                                u"=AVERAGEIFS(B1:B2;OFFSET(B1;ROW(1:3);0;2);\">4\")"_ustr);

    {
        // Result sums and averages.
        std::vector<std::vector<const char*>> aCheck
            = { { "0", "#DIV/0!" }, { "2", "2" }, { "3", "1.5" } };
        bool bGood = checkOutput(
            m_pDoc, ScRange(10, 7, 0, 11, 9, 0), aCheck,
            "SUMIFS, COUNTIFS and AVERAGEIFS with reference list array and normal range");
        CPPUNIT_ASSERT_MESSAGE(
            "SUMIFS, COUNTIFS or AVERAGEIFS with reference list array and normal range failed",
            bGood);
    }

    // Matrix formula in G18:G20 with SUMIFS and reference list arrays and a
    // "normal" criteria range.
    m_pDoc->InsertMatrixFormula(
        6, 17, 6, 19, aMark,
        u"=SUMIFS(OFFSET(B1;ROW(1:3);0;2);OFFSET(B1;ROW(1:3);0;2);\">4\";B1:B2;\">1\")"_ustr);
    // Matrix formula in H18:H20 with COUNTIFS and reference list arrays and a
    // "normal" criteria range.
    m_pDoc->InsertMatrixFormula(7, 17, 7, 19, aMark,
                                u"=COUNTIFS(OFFSET(B1;ROW(1:3);0;2);\">4\";B1:B2;\">1\")"_ustr);
    // Matrix formula in I18:I20 with AVERAGEIFS and reference list arrays and
    // a "normal" criteria range.
    m_pDoc->InsertMatrixFormula(
        8, 17, 8, 19, aMark,
        u"=AVERAGEIFS(OFFSET(B1;ROW(1:3);0;2);OFFSET(B1;ROW(1:3);0;2);\">4\";B1:B2;\">1\")"_ustr);

    {
        // Result sums, counts and averages.
        std::vector<std::vector<const char*>> aCheck
            = { { "0", "0", "#DIV/0!" }, { "8", "1", "8" }, { "16", "1", "16" } };
        bool bGood = checkOutput(m_pDoc, ScRange(6, 17, 0, 8, 19, 0), aCheck,
                                 "SUMIFS, COUNTIFS and AVERAGEIFS with reference list arrays and a "
                                 "normal criteria range");
        CPPUNIT_ASSERT_MESSAGE("SUMIFS, COUNTIFS or AVERAGEIFS with reference list arrays and a "
                               "normal criteria range failed",
                               bGood);
    }

    // Matrix formula in K18:K20 with SUMIFS and reference list array condition
    // and "normal" data range and a "normal" criteria range.
    m_pDoc->InsertMatrixFormula(10, 17, 10, 19, aMark,
                                u"=SUMIFS(B1:B2;OFFSET(B1;ROW(1:3);0;2);\">4\";B1:B2;\">1\")"_ustr);
    // Matrix formula in L18:L20 with AVERAGEIFS and reference list array
    // condition and "normal" data range and a "normal" criteria range.
    m_pDoc->InsertMatrixFormula(
        11, 17, 11, 19, aMark,
        u"=AVERAGEIFS(B1:B2;OFFSET(B1;ROW(1:3);0;2);\">4\";B1:B2;\">1\")"_ustr);

    {
        // Result sums and averages.
        std::vector<std::vector<const char*>> aCheck
            = { { "0", "#DIV/0!" }, { "2", "2" }, { "2", "2" } };
        bool bGood = checkOutput(m_pDoc, ScRange(10, 17, 0, 11, 19, 0), aCheck,
                                 "SUMIFS, COUNTIFS and AVERAGEIFS with reference list array and "
                                 "normal data and criteria range");
        CPPUNIT_ASSERT_MESSAGE("SUMIFS, COUNTIFS or AVERAGEIFS with reference list array and "
                               "normal data and criteria range failed",
                               bGood);
    }

    // Same, but swapped normal and array criteria.

    // Matrix formula in G28:G30 with SUMIFS and reference list arrays and a
    // "normal" criteria range, swapped.
    m_pDoc->InsertMatrixFormula(
        6, 27, 6, 29, aMark,
        u"=SUMIFS(OFFSET(B1;ROW(1:3);0;2);B1:B2;\">1\";OFFSET(B1;ROW(1:3);0;2);\">4\")"_ustr);
    // Matrix formula in H28:H30 with COUNTIFS and reference list arrays and a
    // "normal" criteria range, swapped.
    m_pDoc->InsertMatrixFormula(7, 27, 7, 29, aMark,
                                u"=COUNTIFS(B1:B2;\">1\";OFFSET(B1;ROW(1:3);0;2);\">4\")"_ustr);
    // Matrix formula in I28:I30 with AVERAGEIFS and reference list arrays and
    // a "normal" criteria range, swapped.
    m_pDoc->InsertMatrixFormula(
        8, 27, 8, 29, aMark,
        u"=AVERAGEIFS(OFFSET(B1;ROW(1:3);0;2);B1:B2;\">1\";OFFSET(B1;ROW(1:3);0;2);\">4\")"_ustr);

    {
        // Result sums, counts and averages.
        std::vector<std::vector<const char*>> aCheck
            = { { "0", "0", "#DIV/0!" }, { "8", "1", "8" }, { "16", "1", "16" } };
        bool bGood = checkOutput(m_pDoc, ScRange(6, 27, 0, 8, 29, 0), aCheck,
                                 "SUMIFS, COUNTIFS and AVERAGEIFS with reference list arrays and a "
                                 "normal criteria range, swapped");
        CPPUNIT_ASSERT_MESSAGE("SUMIFS, COUNTIFS or AVERAGEIFS with reference list arrays and a "
                               "normal criteria range failed, swapped",
                               bGood);
    }

    // Matrix formula in K28:K30 with SUMIFS and reference list array condition
    // and "normal" data range and a "normal" criteria range, swapped.
    m_pDoc->InsertMatrixFormula(10, 27, 10, 29, aMark,
                                u"=SUMIFS(B1:B2;B1:B2;\">1\";OFFSET(B1;ROW(1:3);0;2);\">4\")"_ustr);
    // Matrix formula in L28:L30 with AVERAGEIFS and reference list array
    // condition and "normal" data range and a "normal" criteria range,
    // swapped.
    m_pDoc->InsertMatrixFormula(
        11, 27, 11, 29, aMark,
        u"=AVERAGEIFS(B1:B2;B1:B2;\">1\";OFFSET(B1;ROW(1:3);0;2);\">4\")"_ustr);

    {
        // Result sums and averages.
        std::vector<std::vector<const char*>> aCheck
            = { { "0", "#DIV/0!" }, { "2", "2" }, { "2", "2" } };
        bool bGood = checkOutput(m_pDoc, ScRange(10, 27, 0, 11, 29, 0), aCheck,
                                 "SUMIFS, COUNTIFS and AVERAGEIFS with reference list array and "
                                 "normal data and criteria range, swapped");
        CPPUNIT_ASSERT_MESSAGE("SUMIFS, COUNTIFS or AVERAGEIFS with reference list array and "
                               "normal data and criteria range failed, swapped",
                               bGood);
    }

    m_pDoc->DeleteTab(0);
}

// Test that COUNTIF counts properly empty cells if asked to.
CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncCOUNTIFEmpty)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn auto calc on.
    m_pDoc->InsertTab(0, u"Test"_ustr);

    // Data in A1:A9.
    std::vector<std::vector<const char*>> aData
        = { { "" }, { "a" }, { "b" }, { "c" }, { "d" }, { "a" }, { "" }, { "b" }, { "c" } };

    insertRangeData(m_pDoc, ScAddress(0, 0, 0), aData);

    constexpr SCROW maxRow = 20; // so that the unittest is not slow in dbgutil builds
    SCROW startRow = 0;
    SCROW endRow = maxRow;
    SCCOL startCol = 0;
    SCCOL endCol = 0;
    // ScSortedRangeCache would normally shrink data range to this.
    CPPUNIT_ASSERT(m_pDoc->ShrinkToDataArea(0, startCol, startRow, endCol, endRow));
    CPPUNIT_ASSERT_EQUAL(SCROW(8), endRow);

    // But not if matching empty cells.
    m_pDoc->SetFormula(ScAddress(10, 0, 0),
                       "=COUNTIFS($A1:$A" + OUString::number(maxRow + 1) + "; \"\")",
                       formula::FormulaGrammar::GRAM_NATIVE_UI);
    CPPUNIT_ASSERT_EQUAL(double(maxRow + 1 - 7), m_pDoc->GetValue(ScAddress(10, 0, 0)));

    m_pDoc->DeleteTab(0);
}

// Test that COUNTIFS counts properly empty cells if asked to.
CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncCOUNTIFSRangeReduce)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn auto calc on.
    m_pDoc->InsertTab(0, u"Test"_ustr);

    // Data in A1:C9.
    std::vector<std::vector<const char*>> aData = { { "" },
                                                    { "a", "1", "1" },
                                                    { "b", "2", "2" },
                                                    { "c", "4", "3" },
                                                    { "d", "8", "4" },
                                                    { "a", "16", "5" },
                                                    { "" },
                                                    { "b", "", "6" },
                                                    { "c", "64", "7" } };

    insertRangeData(m_pDoc, ScAddress(0, 0, 0), aData);

    constexpr SCROW maxRow = 20; // so that the unittest is not slow in dbgutil builds
    ScRange aSubRange(ScAddress(0, 0, 0), ScAddress(2, maxRow, 0));
    m_pDoc->GetDataAreaSubrange(aSubRange);
    // This is the range the data should be reduced to in ScInterpreter::IterateParametersIfs().
    CPPUNIT_ASSERT_EQUAL(SCROW(1), aSubRange.aStart.Row());
    CPPUNIT_ASSERT_EQUAL(SCROW(8), aSubRange.aEnd.Row());

    m_pDoc->SetFormula(ScAddress(10, 0, 0),
                       "=COUNTIFS($A1:$A" + OUString::number(maxRow + 1) + "; \"\"; $B1:$B"
                           + OUString::number(maxRow + 1) + "; \"\"; $C1:$C"
                           + OUString::number(maxRow + 1) + "; \"\")",
                       formula::FormulaGrammar::GRAM_NATIVE_UI);
    // But it should find out that it can't range reduce and must count all the empty rows.
    CPPUNIT_ASSERT_EQUAL(double(maxRow + 1 - 7), m_pDoc->GetValue(ScAddress(10, 0, 0)));

    // Check also with criteria set as cell references, the middle one resulting in matching
    // empty cells (which should cause ScInterpreter::IterateParametersIfs() to undo
    // the range reduction). This should only match the A8-C8 row, but it also shouldn't crash.
    // Matching empty cells using a cell reference needs a formula to set the cell to
    // an empty string, plain empty cell wouldn't do, so use K2 for that.
    m_pDoc->SetFormula(ScAddress(10, 1, 0), u"=\"\""_ustr, formula::FormulaGrammar::GRAM_NATIVE_UI);
    m_pDoc->SetFormula(ScAddress(10, 0, 0),
                       "=COUNTIFS($A1:$A" + OUString::number(maxRow + 1) + "; A8; $B1:$B"
                           + OUString::number(maxRow + 1) + "; K2; $C1:$C"
                           + OUString::number(maxRow + 1) + "; C8)",
                       formula::FormulaGrammar::GRAM_NATIVE_UI);
    CPPUNIT_ASSERT_EQUAL(double(1), m_pDoc->GetValue(ScAddress(10, 0, 0)));

    m_pDoc->DeleteTab(0);
}

// Test SUBTOTAL with reference lists in array context.
CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncRefListArraySUBTOTAL)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn auto calc on.
    m_pDoc->InsertTab(0, u"Test"_ustr);

    m_pDoc->SetValue(0, 0, 0, 1.0); // A1
    m_pDoc->SetValue(0, 1, 0, 2.0); // A2
    m_pDoc->SetValue(0, 2, 0, 4.0); // A3
    m_pDoc->SetValue(0, 3, 0, 8.0); // A4
    m_pDoc->SetValue(0, 4, 0, 16.0); // A5
    m_pDoc->SetValue(0, 5, 0, 32.0); // A6

    // Matrix in B7:B9, individual SUM of A2:A3, A3:A4 and A4:A5
    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);
    m_pDoc->InsertMatrixFormula(1, 6, 1, 8, aMark, u"=SUBTOTAL(9;OFFSET(A1;ROW(1:3);0;2))"_ustr);
    ScAddress aPos(1, 6, 0);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("SUBTOTAL SUM for A2:A3 failed", 6.0, m_pDoc->GetValue(aPos));
    aPos.IncRow();
    CPPUNIT_ASSERT_EQUAL_MESSAGE("SUBTOTAL SUM for A3:A4 failed", 12.0, m_pDoc->GetValue(aPos));
    aPos.IncRow();
    CPPUNIT_ASSERT_EQUAL_MESSAGE("SUBTOTAL SUM for A4:A5 failed", 24.0, m_pDoc->GetValue(aPos));

    // Matrix in C7:C9, individual AVERAGE of A2:A3, A3:A4 and A4:A5
    m_pDoc->InsertMatrixFormula(2, 6, 2, 8, aMark, u"=SUBTOTAL(1;OFFSET(A1;ROW(1:3);0;2))"_ustr);
    aPos.Set(2, 6, 0);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("SUBTOTAL AVERAGE for A2:A3 failed", 3.0, m_pDoc->GetValue(aPos));
    aPos.IncRow();
    CPPUNIT_ASSERT_EQUAL_MESSAGE("SUBTOTAL AVERAGE for A3:A4 failed", 6.0, m_pDoc->GetValue(aPos));
    aPos.IncRow();
    CPPUNIT_ASSERT_EQUAL_MESSAGE("SUBTOTAL AVERAGE for A4:A5 failed", 12.0, m_pDoc->GetValue(aPos));

    // Matrix in D7:D9, individual MIN of A2:A3, A3:A4 and A4:A5
    m_pDoc->InsertMatrixFormula(3, 6, 3, 8, aMark, u"=SUBTOTAL(5;OFFSET(A1;ROW(1:3);0;2))"_ustr);
    aPos.Set(3, 6, 0);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("SUBTOTAL MIN for A2:A3 failed", 2.0, m_pDoc->GetValue(aPos));
    aPos.IncRow();
    CPPUNIT_ASSERT_EQUAL_MESSAGE("SUBTOTAL MIN for A3:A4 failed", 4.0, m_pDoc->GetValue(aPos));
    aPos.IncRow();
    CPPUNIT_ASSERT_EQUAL_MESSAGE("SUBTOTAL MIN for A4:A5 failed", 8.0, m_pDoc->GetValue(aPos));

    // Matrix in E7:E9, individual MAX of A2:A3, A3:A4 and A4:A5
    m_pDoc->InsertMatrixFormula(4, 6, 4, 8, aMark, u"=SUBTOTAL(4;OFFSET(A1;ROW(1:3);0;2))"_ustr);
    aPos.Set(4, 6, 0);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("SUBTOTAL MAX for A2:A3 failed", 4.0, m_pDoc->GetValue(aPos));
    aPos.IncRow();
    CPPUNIT_ASSERT_EQUAL_MESSAGE("SUBTOTAL MAX for A3:A4 failed", 8.0, m_pDoc->GetValue(aPos));
    aPos.IncRow();
    CPPUNIT_ASSERT_EQUAL_MESSAGE("SUBTOTAL MAX for A4:A5 failed", 16.0, m_pDoc->GetValue(aPos));

    // Matrix in F7:F9, individual STDEV of A2:A3, A3:A4 and A4:A5
    m_pDoc->InsertMatrixFormula(5, 6, 5, 8, aMark, u"=SUBTOTAL(7;OFFSET(A1;ROW(1:3);0;2))"_ustr);
    aPos.Set(5, 6, 0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("SUBTOTAL STDEV for A2:A3 failed", 1.414214,
                                         m_pDoc->GetValue(aPos), 1e-6);
    aPos.IncRow();
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("SUBTOTAL STDEV for A3:A4 failed", 2.828427,
                                         m_pDoc->GetValue(aPos), 1e-6);
    aPos.IncRow();
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("SUBTOTAL STDEV for A4:A5 failed", 5.656854,
                                         m_pDoc->GetValue(aPos), 1e-6);

    // Matrix in G7:G9, individual AVERAGE of A2:A3, A3:A4 and A4:A5
    // Plus two "ordinary" ranges, one before and one after.
    m_pDoc->InsertMatrixFormula(6, 6, 6, 8, aMark,
                                u"=SUBTOTAL(1;A1:A2;OFFSET(A1;ROW(1:3);0;2);A5:A6)"_ustr);
    aPos.Set(6, 6, 0);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("SUBTOTAL AVERAGE for A1:A2,A2:A3,A5:A6 failed", 9.5,
                                 m_pDoc->GetValue(aPos));
    aPos.IncRow();
    CPPUNIT_ASSERT_EQUAL_MESSAGE("SUBTOTAL AVERAGE for A1:A2,A3:A4,A5:A6 failed", 10.5,
                                 m_pDoc->GetValue(aPos));
    aPos.IncRow();
    CPPUNIT_ASSERT_EQUAL_MESSAGE("SUBTOTAL AVERAGE for A1:A2,A4:A5,A5:A6 failed", 12.5,
                                 m_pDoc->GetValue(aPos));

    // Matrix in H7:H9, individual MAX of A2:A3, A3:A4 and A4:A5
    // Plus two "ordinary" ranges, one before and one after.
    m_pDoc->InsertMatrixFormula(7, 6, 7, 8, aMark,
                                u"=SUBTOTAL(4;A1:A2;OFFSET(A1;ROW(1:3);0;2);A5:A6)"_ustr);
    aPos.Set(7, 6, 0);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("SUBTOTAL MAX for A1:A2,A2:A3,A5:A6 failed", 32.0,
                                 m_pDoc->GetValue(aPos));
    aPos.IncRow();
    CPPUNIT_ASSERT_EQUAL_MESSAGE("SUBTOTAL MAX for A1:A2,A3:A4,A5:A6 failed", 32.0,
                                 m_pDoc->GetValue(aPos));
    aPos.IncRow();
    CPPUNIT_ASSERT_EQUAL_MESSAGE("SUBTOTAL MAX for A1:A2,A4:A5,A5:A6 failed", 32.0,
                                 m_pDoc->GetValue(aPos));

    // Matrix in I7:I9, individual STDEV of A2:A3, A3:A4 and A4:A5
    // Plus two "ordinary" ranges, one before and one after.
    m_pDoc->InsertMatrixFormula(8, 6, 8, 8, aMark,
                                u"=SUBTOTAL(7;A1:A2;OFFSET(A1;ROW(1:3);0;2);A5:A6)"_ustr);
    aPos.Set(8, 6, 0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("SUBTOTAL STDEV for A1:A2,A2:A3,A5:A6 failed", 12.35718,
                                         m_pDoc->GetValue(aPos), 1e-5);
    aPos.IncRow();
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("SUBTOTAL STDEV for A1:A2,A3:A4,A5:A6 failed", 11.86170,
                                         m_pDoc->GetValue(aPos), 1e-5);
    aPos.IncRow();
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("SUBTOTAL STDEV for A1:A2,A4:A5,A5:A6 failed", 11.55422,
                                         m_pDoc->GetValue(aPos), 1e-5);

    // Empty two cells such that they affect two ranges.
    m_pDoc->SetString(0, 1, 0, u""_ustr); // A2
    m_pDoc->SetString(0, 2, 0, u""_ustr); // A3
    // Matrix in J7:J9, individual COUNTBLANK of A2:A3, A3:A4 and A4:A5
    m_pDoc->InsertMatrixFormula(9, 6, 9, 8, aMark, u"=COUNTBLANK(OFFSET(A1;ROW(1:3);0;2))"_ustr);
    aPos.Set(9, 6, 0);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("COUNTBLANK for A1:A2,A2:A3,A5:A6 failed", 2.0,
                                 m_pDoc->GetValue(aPos));
    aPos.IncRow();
    CPPUNIT_ASSERT_EQUAL_MESSAGE("COUNTBLANK for A1:A2,A3:A4,A5:A6 failed", 1.0,
                                 m_pDoc->GetValue(aPos));
    aPos.IncRow();
    CPPUNIT_ASSERT_EQUAL_MESSAGE("COUNTBLANK for A1:A2,A4:A5,A5:A6 failed", 0.0,
                                 m_pDoc->GetValue(aPos));

    // Restore these two cell values so we'd catch failures below.
    m_pDoc->SetValue(0, 1, 0, 2.0); // A2
    m_pDoc->SetValue(0, 2, 0, 4.0); // A3
    // Hide rows 2 to 4.
    m_pDoc->SetRowHidden(1, 3, 0, true);
    // Matrix in K7, array of references as OFFSET result.
    m_pDoc->InsertMatrixFormula(10, 6, 10, 6, aMark,
                                u"=SUM(SUBTOTAL(109;OFFSET(A1;ROW(A1:A7)-ROW(A1);;1)))"_ustr);
    aPos.Set(10, 6, 0);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("SUM SUBTOTAL failed", 49.0, m_pDoc->GetValue(aPos));
    aPos.IncRow();
    // ForceArray in K8, array of references as OFFSET result.
    m_pDoc->SetString(aPos, u"=SUMPRODUCT(SUBTOTAL(109;OFFSET(A1;ROW(A1:A7)-ROW(A1);;1)))"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("SUMPRODUCT SUBTOTAL failed", 49.0, m_pDoc->GetValue(aPos));

    m_pDoc->DeleteTab(0);
}

// tdf#115493 jump commands return the matrix result instead of the reference
// list array.
CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncJumpMatrixArrayIF)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn auto calc on.
    m_pDoc->InsertTab(0, u"Test"_ustr);

    m_pDoc->SetString(0, 0, 0, u"a"_ustr); // A1
    std::vector<std::vector<const char*>> aData
        = { { "a", "1" }, { "b", "2" }, { "a", "4" } }; // A7:B9
    insertRangeData(m_pDoc, ScAddress(0, 6, 0), aData);

    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);

    // Matrix in C10, summing B7,B9
    m_pDoc->InsertMatrixFormula(2, 9, 2, 9, aMark, u"=SUM(IF(EXACT(A7:A9;A$1);B7:B9;0))"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Formula C10 failed", 5.0, m_pDoc->GetValue(ScAddress(2, 9, 0)));

    // Matrix in C11, summing B7,B9
    m_pDoc->InsertMatrixFormula(
        2, 10, 2, 10, aMark,
        u"=SUM(IF(EXACT(OFFSET(A7;0;0):OFFSET(A7;2;0);A$1);OFFSET(A7;0;1):OFFSET(A7;2;1);0))"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Formula C11 failed", 5.0, m_pDoc->GetValue(ScAddress(2, 10, 0)));

    m_pDoc->DeleteTab(0);
}

// tdf#123477 OFFSET() returns the matrix result instead of the reference list
// array if result is not used as ReferenceOrRefArray.
CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncJumpMatrixArrayOFFSET)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn auto calc on.
    m_pDoc->InsertTab(0, u"Test"_ustr);

    std::vector<std::vector<const char*>> aData = { { "abc" }, { "bcd" }, { "cde" } };
    insertRangeData(m_pDoc, ScAddress(0, 0, 0), aData); // A1:A3

    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);

    // Matrix in C5:C7, COLUMN()-3 here offsets by 0 but the entire expression
    // is in array/matrix context.
    m_pDoc->InsertMatrixFormula(2, 4, 2, 6, aMark, u"=FIND(\"c\";OFFSET(A1:A3;0;COLUMN()-3))"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Formula C5 failed", 3.0, m_pDoc->GetValue(ScAddress(2, 4, 0)));
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Formula C6 failed", 2.0, m_pDoc->GetValue(ScAddress(2, 5, 0)));
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Formula C7 failed", 1.0, m_pDoc->GetValue(ScAddress(2, 6, 0)));

    m_pDoc->DeleteTab(0);
}

// Test iterations with circular chain of references.
CPPUNIT_TEST_FIXTURE(TestFormula2, testIterations)
{
    ScDocOptions aDocOpts = m_pDoc->GetDocOptions();
    aDocOpts.SetIter(true);
    m_pDoc->SetDocOptions(aDocOpts);

    m_pDoc->InsertTab(0, u"Test"_ustr);

    m_pDoc->SetValue(0, 0, 0, 0.01); // A1
    m_pDoc->SetString(0, 1, 0, u"=A1"_ustr); // A2
    m_pDoc->SetString(0, 2, 0, u"=COS(A2)"_ustr); // A3
    m_pDoc->CalcAll();

    // Establish reference cycle for the computation of the fixed point of COS() function
    m_pDoc->SetString(0, 0, 0, u"=A3"_ustr); // A1
    m_pDoc->CalcAll();

    CPPUNIT_ASSERT_EQUAL_MESSAGE("Cell A3 should not have any formula error", FormulaError::NONE,
                                 m_pDoc->GetErrCode(ScAddress(0, 2, 0)));
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("Iterations to calculate fixed point of cos() failed",
                                         0.7387, m_pDoc->GetValue(0, 2, 0), 1e-4);

    // Modify the formula
    m_pDoc->SetString(0, 2, 0, u"=COS(A2)+0.001"_ustr); // A3
    m_pDoc->CalcAll();

    CPPUNIT_ASSERT_EQUAL_MESSAGE("Cell A3 should not have any formula error after perturbation",
                                 FormulaError::NONE, m_pDoc->GetErrCode(ScAddress(0, 2, 0)));
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(
        "Iterations to calculate perturbed fixed point of cos() failed", 0.7399,
        m_pDoc->GetValue(0, 2, 0), 1e-4);

    m_pDoc->DeleteTab(0);

    aDocOpts.SetIter(false);
    m_pDoc->SetDocOptions(aDocOpts);
}

// tdf#111428 CellStoreEvent and its counter used for quick "has a column
// formula cells" must point to the correct column.
CPPUNIT_TEST_FIXTURE(TestFormula2, testInsertColCellStoreEventSwap)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn auto calc on.
    m_pDoc->InsertTab(0, u"Test"_ustr);

    m_pDoc->SetValue(0, 0, 0, 1.0); // A1
    m_pDoc->SetString(1, 0, 0, u"=A1"_ustr); // B1
    // Insert column left of B
    m_pDoc->InsertCol(ScRange(1, 0, 0, 1, m_pDoc->MaxRow(), 0));
    ScAddress aPos(2, 0, 0); // C1, new formula position
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Should be formula cell having value", 1.0,
                                 m_pDoc->GetValue(aPos));
    // After having swapped in an empty column, editing or adding a formula
    // cell has to use the correct store context. To test this,
    // ScDocument::SetString() can't be used as it doesn't expose the behavior
    // in question, use ScDocFunc::SetFormulaCell() instead which actually is
    // also called when editing a cell and creating a formula cell.
    ScFormulaCell* pCell = new ScFormulaCell(*m_pDoc, aPos, u"=A1+1"_ustr);
    ScDocFunc& rDocFunc = m_xDocShell->GetDocFunc();
    rDocFunc.SetFormulaCell(aPos, pCell, false); // C1, change formula
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Initial calculation failed", 2.0, m_pDoc->GetValue(aPos));
    m_pDoc->SetValue(0, 0, 0, 2.0); // A1, change value
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Recalculation failed", 3.0, m_pDoc->GetValue(aPos));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testTdf147398)
{
    m_pDoc->InsertTab(0, u"Test"_ustr);

    m_pDoc->SetString(0, 0, 0, u"=SUM(A3:A5)"_ustr);
    m_pDoc->SetString(0, 1, 0, u"=COUNT(A3:A5)"_ustr);
    m_pDoc->SetString(1, 0, 0, u"=SUM(B3:B5)"_ustr);
    m_pDoc->SetString(1, 1, 0, u"=COUNT(B3:B5)"_ustr);
    m_pDoc->SetString(2, 0, 0, u"=SUM(C3:C5)"_ustr);
    m_pDoc->SetString(2, 1, 0, u"=COUNT(C3:C5)"_ustr);
    m_pDoc->SetString(3, 0, 0, u"=SUM(D3:D5)"_ustr);
    m_pDoc->SetString(3, 1, 0, u"=COUNT(D3:D5)"_ustr);
    m_pDoc->SetString(4, 0, 0, u"=SUM(E3:E5)"_ustr);
    m_pDoc->SetString(4, 1, 0, u"=COUNT(E3:E5)"_ustr);

    m_pDoc->SetString(5, 0, 0, u"=SUM(A1:E1)/SUM(A2:E2)"_ustr);

    m_pDoc->SetValue(ScAddress(0, 2, 0), 50.0);
    m_pDoc->SetValue(ScAddress(0, 3, 0), 100.0);

    CPPUNIT_ASSERT_EQUAL(150.0, m_pDoc->GetValue(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(2.0, m_pDoc->GetValue(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(75.0, m_pDoc->GetValue(ScAddress(5, 0, 0)));

    m_pDoc->SetValue(ScAddress(1, 2, 0), 150.0);
    m_pDoc->SetValue(ScAddress(1, 3, 0), 200.0);

    CPPUNIT_ASSERT_EQUAL(150.0, m_pDoc->GetValue(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(2.0, m_pDoc->GetValue(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(350.0, m_pDoc->GetValue(ScAddress(1, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(2.0, m_pDoc->GetValue(ScAddress(1, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(125.0, m_pDoc->GetValue(ScAddress(5, 0, 0)));

    m_pDoc->SetValue(ScAddress(2, 2, 0), 250.0);
    m_pDoc->SetValue(ScAddress(2, 3, 0), 300.0);

    CPPUNIT_ASSERT_EQUAL(150.0, m_pDoc->GetValue(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(2.0, m_pDoc->GetValue(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(350.0, m_pDoc->GetValue(ScAddress(1, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(2.0, m_pDoc->GetValue(ScAddress(1, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(550.0, m_pDoc->GetValue(ScAddress(2, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(2.0, m_pDoc->GetValue(ScAddress(2, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(175.0, m_pDoc->GetValue(ScAddress(5, 0, 0)));

    m_pDoc->SetValue(ScAddress(3, 2, 0), 350.0);
    m_pDoc->SetValue(ScAddress(3, 3, 0), 400.0);

    CPPUNIT_ASSERT_EQUAL(150.0, m_pDoc->GetValue(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(2.0, m_pDoc->GetValue(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(350.0, m_pDoc->GetValue(ScAddress(1, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(2.0, m_pDoc->GetValue(ScAddress(1, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(550.0, m_pDoc->GetValue(ScAddress(2, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(2.0, m_pDoc->GetValue(ScAddress(2, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(750.0, m_pDoc->GetValue(ScAddress(3, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(2.0, m_pDoc->GetValue(ScAddress(3, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(225.0, m_pDoc->GetValue(ScAddress(5, 0, 0)));

    m_pDoc->SetValue(ScAddress(4, 2, 0), 450.0);
    m_pDoc->SetValue(ScAddress(4, 3, 0), 500.0);

    CPPUNIT_ASSERT_EQUAL(150.0, m_pDoc->GetValue(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(2.0, m_pDoc->GetValue(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(350.0, m_pDoc->GetValue(ScAddress(1, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(2.0, m_pDoc->GetValue(ScAddress(1, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(550.0, m_pDoc->GetValue(ScAddress(2, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(2.0, m_pDoc->GetValue(ScAddress(2, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(750.0, m_pDoc->GetValue(ScAddress(3, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(2.0, m_pDoc->GetValue(ScAddress(3, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(950.0, m_pDoc->GetValue(ScAddress(4, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(2.0, m_pDoc->GetValue(ScAddress(4, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(275.0, m_pDoc->GetValue(ScAddress(5, 0, 0)));

    m_pDoc->DeleteTab(0);
}

#ifdef LO_X86_SIMD_AVAILABLE
CPPUNIT_TEST_FIXTURE(TestFormula2, testTdf156985)
{
    m_pDoc->InsertTab(0, u"Test"_ustr);

    m_pDoc->SetString(0, 0, 0, u"=-170.87"_ustr);
    m_pDoc->SetString(0, 1, 0, u"-223.73"_ustr);
    m_pDoc->SetString(0, 2, 0, u"-12.58"_ustr);
    m_pDoc->SetString(0, 3, 0, u"234.98"_ustr);
    m_pDoc->SetString(0, 4, 0, u"172.2"_ustr);
    m_pDoc->SetString(0, 5, 0, u"=SUM(A1:A5)"_ustr);

    // Without the fix in place, this test would have failed with
    // - Expected: 0
    // - Actual  : -1.59872115546023e-14
    CPPUNIT_ASSERT_EQUAL(0.0, m_pDoc->GetValue(0, 5, 0));

    m_pDoc->DeleteTab(0);
}
#endif

CPPUNIT_TEST_FIXTURE(TestFormula2, testFormulaAfterDeleteRows)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn auto calc on.
    m_pDoc->InsertTab(0, u"Test"_ustr);

    // Fill A1:A70000 with 1.0
    std::vector<double> aVals(70000, 1.0);
    m_pDoc->SetValues(ScAddress(0, 0, 0), aVals);
    // Set A70001 with formula "=SUM(A1:A70000)"
    m_pDoc->SetString(0, 70000, 0, u"=SUM(A1:A70000)"_ustr);

    // Delete rows 2:69998
    m_pDoc->DeleteRow(ScRange(0, 1, 0, m_pDoc->MaxCol(), 69997, 0));

    const ScAddress aPos(0, 3, 0); // A4
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Wrong formula in A4.", u"=SUM(A1:A3)"_ustr,
                                 m_pDoc->GetFormula(aPos.Col(), aPos.Row(), aPos.Tab()));

    ASSERT_DOUBLES_EQUAL_MESSAGE("Wrong value at A4", 3.0, m_pDoc->GetValue(aPos));
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testRegexForXLOOKUP)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);

    // Temporarily switch regex search mode.
    bool bOldRegex = false;
    ScDocOptions aDocOpt = m_pDoc->GetDocOptions();
    if (aDocOpt.IsFormulaRegexEnabled())
    {
        aDocOpt.SetFormulaRegexEnabled(false);
        m_pDoc->SetDocOptions(aDocOpt);
        bOldRegex = true;
    }

    m_pDoc->InsertTab(0, u"Test1"_ustr);

    std::vector<std::vector<const char*>> aData = { { "Element", "Relative Atomic Mass" },
                                                    { "Hydrogen", "1.008" },
                                                    { "Helium", "4.003" },
                                                    { "Lithium", "6.94" },
                                                    { "Beryllium", "9.012" },
                                                    { "Boron", "10.81" },
                                                    { "Carbon", "12.011" },
                                                    { "Nitrogen", "14.007" },
                                                    { "Oxygen", "15.999" },
                                                    { "Florine", "18.998" },
                                                    { "Neon", "20.18" } };

    insertRangeData(m_pDoc, ScAddress(0, 0, 0), aData); // A1:B11
    m_pDoc->SetString(4, 14, 0, u"^bo.*"_ustr); // E15 - search regex string

    m_pDoc->SetFormula(ScAddress(5, 14, 0), u"=XLOOKUP(E15;A$2:A$11;B$2:B$11;;3)"_ustr,
                       formula::FormulaGrammar::GRAM_NATIVE_UI); // F15

    // Without the fix in place, this test would have failed with
    // - Expected: 10.81
    // - Actual  : 0
    CPPUNIT_ASSERT_EQUAL(10.81, m_pDoc->GetValue(5, 14, 0));

    // Switch back to wildcard mode if necessary.
    if (bOldRegex)
    {
        aDocOpt.SetFormulaRegexEnabled(true);
        m_pDoc->SetDocOptions(aDocOpt);
    }
    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testHoriQueryEmptyCell)
{
    //Tests for fix for tdf#170388 and tdf#170295
    m_pDoc->InsertTab(0, u"Test"_ustr);
    m_pDoc->SetString(0, 0, 0, u"x"_ustr); // col, row, tab
    m_pDoc->SetString(1, 0, 0, u"y"_ustr);
    m_pDoc->SetString(2, 0, 0, u"z"_ustr);

    // Count empty cells in range A1:H1
    m_pDoc->SetFormula(ScAddress(0, 2, 0), u"=COUNTIF(A1:H1;\"=\")"_ustr,
                       formula::FormulaGrammar::GRAM_NATIVE_UI);
    // Without fix, count was 0
    CPPUNIT_ASSERT_EQUAL_MESSAGE("COUNTIF equal empty", 5.0, m_pDoc->GetValue(ScAddress(0, 2, 0)));

    // Get address of first empty cell
    m_pDoc->SetFormula(ScAddress(0, 3, 0), u"=CELL(\"ADDRESS\"; XLOOKUP(;A1:H1;A1:H1))"_ustr,
                       formula::FormulaGrammar::GRAM_NATIVE_UI);
    // Without fix, reference was #N/A
    CPPUNIT_ASSERT_EQUAL_MESSAGE("XLOOKUP empty", u"$D$1"_ustr,
                                 m_pDoc->GetString(ScAddress(0, 3, 0)));

    // A reference to an empty cell looks for an empty cell as well, not for "".
    m_pDoc->SetFormula(ScAddress(0, 5, 0), u"=CELL(\"ADDRESS\"; XLOOKUP(I1;A1:H1;A1:H1))"_ustr,
                       formula::FormulaGrammar::GRAM_NATIVE_UI);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("XLOOKUP empty cell reference", u"$D$1"_ustr,
                                 m_pDoc->GetString(ScAddress(0, 5, 0)));

    // criterion <> counts empty cells too.
    m_pDoc->SetFormula(ScAddress(0, 4, 0), u"=COUNTIF(A1:H1;\"<>y\")"_ustr,
                       formula::FormulaGrammar::GRAM_NATIVE_UI);
    // Without fix, count was 2
    CPPUNIT_ASSERT_EQUAL_MESSAGE("COUNTIF not equal", 7.0, m_pDoc->GetValue(ScAddress(0, 4, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testXMatchEmptyCell)
{
    m_pDoc->InsertTab(0, u"Test"_ustr);
    m_pDoc->SetString(0, 0, 0, u"x"_ustr); // col, row, tab
    m_pDoc->SetString(1, 0, 0, u"y"_ustr);
    m_pDoc->SetString(2, 0, 0, u"z"_ustr);
    // D1:H1 stay empty, so the first empty cell is D1, at position 4.

    m_pDoc->SetFormula(ScAddress(0, 2, 0), u"=XMATCH(;A1:H1)"_ustr,
                       formula::FormulaGrammar::GRAM_NATIVE_UI);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("XMATCH empty", 4.0, m_pDoc->GetValue(ScAddress(0, 2, 0)));

    // A reference to an empty cell looks for an empty cell as well, not for "".
    m_pDoc->SetFormula(ScAddress(0, 3, 0), u"=XMATCH(I1;A1:H1)"_ustr,
                       formula::FormulaGrammar::GRAM_NATIVE_UI);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("XMATCH empty cell reference", 4.0,
                                 m_pDoc->GetValue(ScAddress(0, 3, 0)));

    // The search value reaches ScXMatch() as a matrix element under a JumpMatrix.
    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);
    m_pDoc->InsertMatrixFormula(0, 5, 0, 6, aMark, u"=XMATCH(I1:I2;A1:H1)"_ustr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("XMATCH empty from a matrix", 4.0,
                                 m_pDoc->GetValue(ScAddress(0, 5, 0)));
    CPPUNIT_ASSERT_EQUAL_MESSAGE("XMATCH empty from a matrix", 4.0,
                                 m_pDoc->GetValue(ScAddress(0, 6, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testHorizontalBinaryXMatchXLookup)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Test"_ustr);

    m_pDoc->SetString(5, 8, 0, u"a"_ustr);
    m_pDoc->SetString(6, 8, 0, u"b"_ustr);
    m_pDoc->SetString(7, 8, 0, u"c"_ustr);
    m_pDoc->SetString(8, 8, 0, u"d"_ustr);
    m_pDoc->SetValue(5, 9, 0, 10);
    m_pDoc->SetValue(6, 9, 0, 20);
    m_pDoc->SetValue(7, 9, 0, 30);
    m_pDoc->SetValue(8, 9, 0, 40);
    m_pDoc->SetValue(5, 10, 0, 4);
    m_pDoc->SetValue(6, 10, 0, 3);
    m_pDoc->SetValue(7, 10, 0, 2);
    m_pDoc->SetValue(8, 10, 0, 1);

    m_pDoc->SetFormula(ScAddress(0, 0, 0), u"=XMATCH(2;F11:I11;0;-2)"_ustr,
                       formula::FormulaGrammar::GRAM_NATIVE_UI);
    m_pDoc->SetFormula(ScAddress(0, 1, 0), u"=XMATCH(\"c\";F9:I9;0;2)"_ustr,
                       formula::FormulaGrammar::GRAM_NATIVE_UI);
    m_pDoc->SetFormula(ScAddress(0, 2, 0), u"=XLOOKUP(\"c\";F9:I9;F10:I10;;0;2)"_ustr,
                       formula::FormulaGrammar::GRAM_NATIVE_UI);
    m_pDoc->CalcAll();

    CPPUNIT_ASSERT_EQUAL(FormulaError::NONE, m_pDoc->GetErrCode(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(3.0, m_pDoc->GetValue(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(FormulaError::NONE, m_pDoc->GetErrCode(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(3.0, m_pDoc->GetValue(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(FormulaError::NONE, m_pDoc->GetErrCode(ScAddress(0, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(30.0, m_pDoc->GetValue(ScAddress(0, 2, 0)));

    m_pDoc->DeleteTab(0);
}

// Sorted rows and columns for the binary search modes of XMATCH and XLOOKUP.
void TestFormula2::insertSortedLookupData(ScDocument* pDoc)
{
    insertRangeData(pDoc, ScAddress(5, 8, 0),
                    { { "a", "b", "c", "d" }, // F9:I9, ascending
                      { "10", "20", "30", "40" }, // F10:I10
                      { "4", "3", "2", "1" }, // F11:I11, descending
                      { "d", "c", "b", "a" }, // F12:I12, descending
                      { "1", "2", "3", "4" } }); // F13:I13, ascending
    // C20:C23 and D20:D23 ascending, E20:E23 descending
    insertRangeData(pDoc, ScAddress(2, 19, 0),
                    { { "a", "1", "4" }, { "b", "2", "3" }, { "c", "3", "2" }, { "d", "4", "1" } });
}

namespace
{
// Enters the formulas in column A and lists every one with another result than expected.
void checkFormulaCases(ScDocument& rDoc, std::initializer_list<StrStrCheck> aCases)
{
    OUStringBuffer aWrong;
    SCROW nRow = 0;
    for (const StrStrCheck& rCase : aCases)
    {
        const ScAddress aPos(0, nRow++, 0);
        const OUString aFormula = OUString::createFromAscii(rCase.pVal);
        rDoc.SetFormula(aPos, aFormula, formula::FormulaGrammar::GRAM_NATIVE_UI);
        const OUString aResult = rDoc.GetString(aPos);
        if (!aResult.equalsAscii(rCase.pRes))
            aWrong.append(aFormula + " gives " + aResult + ", not "
                          + OUString::createFromAscii(rCase.pRes) + "\n");
    }
    CPPUNIT_ASSERT_EQUAL(OUString(), aWrong.makeStringAndClear());
}
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testBinaryXMatchXLookup)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Test"_ustr);
    insertSortedLookupData(m_pDoc);

    checkFormulaCases(
        *m_pDoc,
        { // exact match in a row, in the first, a middle and the last cell
          { "=XMATCH(\"a\";F9:I9;0;2)", "1" },
          { "=XMATCH(\"c\";F9:I9;0;2)", "3" },
          { "=XMATCH(\"d\";F9:I9;0;2)", "4" },
          { "=XMATCH(\"z\";F9:I9;0;2)", "#N/A" },
          { "=XMATCH(1;F13:I13;0;2)", "1" },
          { "=XMATCH(3;F13:I13;0;2)", "3" },
          { "=XMATCH(4;F13:I13;0;2)", "4" },
          { "=XMATCH(5;F13:I13;0;2)", "#N/A" },
          { "=XMATCH(\"d\";F12:I12;0;-2)", "1" },
          { "=XMATCH(\"c\";F12:I12;0;-2)", "2" },
          { "=XMATCH(\"a\";F12:I12;0;-2)", "4" },
          { "=XMATCH(4;F11:I11;0;-2)", "1" },
          { "=XMATCH(2;F11:I11;0;-2)", "3" },
          { "=XMATCH(1;F11:I11;0;-2)", "4" },
          { "=XLOOKUP(\"c\";F9:I9;F10:I10;;0;2)", "30" },
          { "=XLOOKUP(\"c\";F12:I12;F10:I10;;0;-2)", "20" },
          // the row starts with empty cells
          { "=XMATCH(\"c\";D9:I9;0;2)", "5" },
          // next smaller or next larger value in a row
          { "=XMATCH(2.5;F13:I13;-1;2)", "2" },
          { "=XMATCH(2.5;F13:I13;1;2)", "3" },
          { "=XMATCH(0;F13:I13;1;2)", "1" },
          { "=XMATCH(5;F13:I13;-1;2)", "4" },
          { "=XMATCH(5;F13:I13;1;2)", "#N/A" },
          { "=XMATCH(2.5;F11:I11;-1;-2)", "3" },
          { "=XMATCH(2.5;F11:I11;1;-2)", "2" },
          { "=XMATCH(5;F11:I11;-1;-2)", "1" },
          { "=XMATCH(0;F11:I11;1;-2)", "4" },
          { "=XMATCH(0;F11:I11;-1;-2)", "#N/A" },
          { "=XMATCH(\"bb\";F9:I9;-1;2)", "2" },
          { "=XMATCH(\"bb\";F9:I9;1;2)", "3" },
          { "=XMATCH(\"bb\";F12:I12;-1;-2)", "3" },
          { "=XMATCH(\"bb\";F12:I12;1;-2)", "2" },
          // the same in a column
          { "=XMATCH(\"a\";C20:C23;0;2)", "1" },
          { "=XMATCH(\"c\";C20:C23;0;2)", "3" },
          { "=XMATCH(\"d\";C20:C23;0;2)", "4" },
          { "=XMATCH(\"bb\";C20:C23;0;2)", "#N/A" },
          { "=XMATCH(\"0\";C20:C23;0;2)", "#N/A" },
          { "=XMATCH(\"z\";C20:C23;0;2)", "#N/A" },
          { "=XMATCH(2.5;D20:D23;0;2)", "#N/A" },
          { "=XMATCH(2;E20:E23;0;-2)", "3" },
          { "=XMATCH(2.5;E20:E23;0;-2)", "#N/A" },
          { "=XMATCH(\"bb\";C20:C23;-1;2)", "2" },
          { "=XMATCH(\"bb\";C20:C23;1;2)", "3" },
          { "=XMATCH(0;D20:D23;-1;2)", "#N/A" },
          { "=XMATCH(0;D20:D23;1;2)", "1" },
          { "=XMATCH(5;D20:D23;-1;2)", "4" },
          { "=XMATCH(5;D20:D23;1;2)", "#N/A" },
          { "=XMATCH(2.5;E20:E23;-1;-2)", "3" },
          { "=XMATCH(2.5;E20:E23;1;-2)", "2" },
          { "=XMATCH(\"c\";C20:C26;0;2)", "3" },
          { "=XMATCH(K9;C20:C23;0;2)", "#N/A" },
          { "=XLOOKUP(\"c\";C20:C23;D20:D23;;0;2)", "3" },
          { "=XLOOKUP(\"bb\";C20:C23;D20:D23;\"none\";0;2)", "none" } });

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testBinaryLookupEqualCells)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Test"_ustr);
    insertRangeData(m_pDoc, ScAddress(4, 14, 0), { { "1", "2", "2", "2", "3" } }); // E15:I15
    insertRangeData(m_pDoc, ScAddress(4, 16, 0), { { "3", "2", "2", "2", "1" } }); // E17:I17
    insertRangeData(m_pDoc, ScAddress(1, 19, 0),
                    { { "1" }, { "2" }, { "2" }, { "2" }, { "3" } }); // B20:B24

    // Of equal cells the first one is the hit in ascending data and the last one in
    // descending data.
    checkFormulaCases(*m_pDoc, { { "=XMATCH(2;E15:I15;0;2)", "2" },
                                 { "=XMATCH(2;E15:I15;-1;2)", "2" },
                                 { "=XMATCH(2;E15:I15;1;2)", "2" },
                                 { "=XMATCH(2.5;E15:I15;-1;2)", "4" },
                                 { "=XMATCH(1.5;E15:I15;1;2)", "2" },
                                 { "=XMATCH(2;B20:B24;0;2)", "2" },
                                 { "=XMATCH(2;E17:I17;0;-2)", "4" },
                                 { "=XMATCH(2;E17:I17;-1;-2)", "4" } });

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testHorizontalBinaryLookupNotFound)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Test"_ustr);
    insertSortedLookupData(m_pDoc);

    checkFormulaCases(*m_pDoc, { { "=XMATCH(\"bb\";F9:I9;0;2)", "#N/A" },
                                 { "=XMATCH(\"0\";F9:I9;0;2)", "#N/A" },
                                 { "=XMATCH(2.5;F13:I13;0;2)", "#N/A" },
                                 { "=XMATCH(0;F13:I13;0;2)", "#N/A" },
                                 { "=XMATCH(\"bb\";F12:I12;0;-2)", "#N/A" },
                                 { "=XMATCH(2.5;F11:I11;0;-2)", "#N/A" },
                                 { "=XLOOKUP(\"bb\";F9:I9;F10:I10;\"none\";0;2)", "none" } });

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testHorizontalBinaryLookupNoBestFit)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Test"_ustr);
    insertSortedLookupData(m_pDoc);

    // Nothing is smaller than the first cell of an ascending row, and nothing is larger than
    // the first cell of a descending one.
    checkFormulaCases(*m_pDoc, { { "=XMATCH(0;F13:I13;-1;2)", "#N/A" },
                                 { "=XMATCH(\"0\";F9:I9;-1;2)", "#N/A" },
                                 { "=XLOOKUP(0;F13:I13;F10:I10;\"none\";-1;2)", "none" },
                                 { "=XMATCH(5;F11:I11;1;-2)", "#N/A" },
                                 { "=XMATCH(\"z\";F12:I12;1;-2)", "#N/A" } });

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testHorizontalBinaryLookupPastData)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Test"_ustr);
    insertSortedLookupData(m_pDoc);

    // The ranges end right of column I, the last column that has cells.
    checkFormulaCases(*m_pDoc, { { "=XMATCH(2.5;F13:K13;-1;2)", "2" },
                                 { "=XMATCH(2.5;F13:K13;1;2)", "3" },
                                 { "=XMATCH(3;F13:K13;0;2)", "3" },
                                 { "=XMATCH(\"c\";F9:K9;0;2)", "3" },
                                 { "=XLOOKUP(\"c\";F9:K9;F10:K10;;0;2)", "30" },
                                 { "=XMATCH(\"z\";F9:K9;0;2)", "#N/A" },
                                 { "=XMATCH(2;F11:K11;0;-2)", "3" } });

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testHorizontalBinaryLookupEmptyValue)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Test"_ustr);
    insertSortedLookupData(m_pDoc);

    // K9 is empty. F9:I9 has no empty cell, F9:J9 ends with one.
    checkFormulaCases(*m_pDoc, { { "=XMATCH(K9;F9:I9;0;2)", "#N/A" },
                                 { "=XLOOKUP(K9;F9:I9;F10:I10;\"none\";0;2)", "none" },
                                 { "=XMATCH(K9;F9:J9;0;2)", "5" } });

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testBinaryLookupInArray)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Test"_ustr);

    checkFormulaCases(*m_pDoc, { { "=XMATCH(\"c\";{\"a\";\"b\";\"c\";\"d\"};0;2)", "3" },
                                 { "=XMATCH(\"bb\";{\"a\";\"b\";\"c\";\"d\"};0;2)", "#N/A" },
                                 { "=XMATCH(\"bb\";{\"a\";\"b\";\"c\";\"d\"};-1;2)", "2" },
                                 { "=XMATCH(\"bb\";{\"a\";\"b\";\"c\";\"d\"};1;2)", "3" },
                                 { "=XMATCH(\"c\";{\"a\"|\"b\"|\"c\"|\"d\"};0;2)", "3" },
                                 { "=XMATCH(3;{1;2;3;4};0;2)", "3" },
                                 { "=XMATCH(2.5;{1;2;3;4};0;2)", "#N/A" },
                                 { "=XMATCH(2.5;{1;2;3;4};-1;2)", "2" },
                                 { "=XMATCH(2.5;{1;2;3;4};1;2)", "3" },
                                 { "=XMATCH(2;{4;3;2;1};0;-2)", "3" },
                                 { "=XMATCH(2.5;{4;3;2;1};0;-2)", "#N/A" },
                                 { "=XMATCH(2.5;{4;3;2;1};-1;-2)", "3" },
                                 { "=XMATCH(2.5;{4;3;2;1};1;-2)", "2" },
                                 { "=XLOOKUP(\"c\";{\"a\";\"b\";\"c\";\"d\"};{10;20;30;40};;0;2)",
                                   "30" },
                                 // the value is before the first or after the last item
                                 { "=XMATCH(0;{1;2;3;4};-1;2)", "#N/A" },
                                 { "=XMATCH(0;{1;2;3;4};1;2)", "1" },
                                 { "=XMATCH(5;{1;2;3;4};-1;2)", "4" },
                                 { "=XMATCH(5;{1;2;3;4};1;2)", "#N/A" },
                                 { "=XMATCH(3.5;{1;2;3;4};1;2)", "4" },
                                 // MATCH takes the same way through the code
                                 { "=MATCH(2.5;{1;2;3;4};1)", "2" },
                                 { "=MATCH(5;{1;2;3;4};1)", "4" },
                                 { "=MATCH(0;{1;2;3;4};1)", "#N/A" },
                                 { "=MATCH(2.5;{4;3;2;1};-1)", "2" },
                                 { "=MATCH(0;{4;3;2;1};-1)", "4" },
                                 { "=MATCH(5;{4;3;2;1};-1)", "#N/A" },
                                 // equal items: the first one in ascending data, the last
                                 // one in descending data and for MATCH
                                 { "=XMATCH(2;{1;2;2;2;3};0;2)", "2" },
                                 { "=XMATCH(2;{1;2;2;2;3};-1;2)", "2" },
                                 { "=XMATCH(2;{1;2;2;2;3};1;2)", "2" },
                                 { "=XMATCH(2.5;{1;2;2;2;3};-1;2)", "4" },
                                 { "=XMATCH(1.5;{1;2;2;2;3};1;2)", "2" },
                                 { "=XMATCH(2;{3;2;2;2;1};0;-2)", "4" },
                                 { "=XMATCH(2;{3;2;2;2;1};-1;-2)", "4" },
                                 { "=MATCH(2;{1;2;2;2;3};1)", "4" } });

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testReverseLookupInArrayLastItem)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Test"_ustr);

    checkFormulaCases(*m_pDoc, { { "=XMATCH(4;{1;2;3;4};-1;-1)", "4" },
                                 { "=XMATCH(4.5;{1;2;3;4};-1;-1)", "4" },
                                 { "=XMATCH(3.5;{1;2;3;4};1;-1)", "4" },
                                 { "=XLOOKUP(4.5;{1;2;3;4};{10;20;30;40};;-1;-1)", "40" } });

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testBinaryLookupTextAmongOtherCells)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Test"_ustr);
    insertSortedLookupData(m_pDoc);
    // F16:I16 has numbers before the texts.
    insertRangeData(m_pDoc, ScAddress(5, 15, 0), { { "5", "10", "a", "b" } });
    // With M1 and A40 the empty cells at the end of F9:K9 and C20:C26 are inside the used
    // area of the sheet.
    m_pDoc->SetString(12, 0, 0, u"x"_ustr);
    m_pDoc->SetString(0, 39, 0, u"x"_ustr);

    checkFormulaCases(*m_pDoc, { { "=XMATCH(\"c\";F9:K9;0;2)", "3" },
                                 { "=XMATCH(\"d\";F9:K9;0;2)", "4" },
                                 { "=XMATCH(\"d\";C20:C26;0;2)", "4" },
                                 { "=XMATCH(\"\";F9:K9;0;2)", "#N/A" },
                                 { "=XMATCH(\"a\";F16:I16;0;2)", "3" },
                                 { "=XMATCH(\"b\";F16:I16;0;2)", "4" },
                                 { "=XMATCH(10;F16:I16;0;2)", "2" } });

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testVertQueryEmptyCell)
{
    //Test for fix for tdf#159544
    m_pDoc->InsertTab(0, u"Test"_ustr);

    // Data in A1:B10, with empty A3, A5, A6, A7, A9, A10
    m_pDoc->SetString(0, 0, 0, u"a"_ustr); // A1 col, row, tab
    m_pDoc->SetString(0, 1, 0, u"b"_ustr); // A2
    m_pDoc->SetString(0, 3, 0, u"d"_ustr); // A4
    m_pDoc->SetString(0, 7, 0, u"h"_ustr); // A8
    for (SCROW nRow = 0; nRow <= 9; ++nRow)
    {
        m_pDoc->SetValue(1, nRow, 0, nRow + 1);
    }

    m_pDoc->SetFormula(ScAddress(3, 0, 0), u"=COUNTIFS(A1:A10;\"=\";B1:B10;\">0\")"_ustr,
                       formula::FormulaGrammar::GRAM_NATIVE_UI);
    // As >0 is true for all cells in B1:B10, match is determined by empty cells in col A1:A10.
    // Without fix the range was reduced, so that B9 and B10 were not count and result was 4.
    CPPUNIT_ASSERT_EQUAL(6.0, m_pDoc->GetValue(ScAddress(3, 0, 0)));

    // Make sure the result is identical for exchanged queries. This tests that the range
    // reduction has actually been reversed.
    m_pDoc->SetFormula(ScAddress(3, 1, 0), u"=COUNTIFS($B1:$B10;\">0\";A1:A10;\"=\")"_ustr,
                       formula::FormulaGrammar::GRAM_NATIVE_UI);
    CPPUNIT_ASSERT_EQUAL(6.0, m_pDoc->GetValue(ScAddress(3, 1, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testSpillErrorBasic)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);

    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);

    // Put data in A2 that will block the spill range of a matrix formula.
    m_pDoc->SetValue(ScAddress(0, 1, 0), 99.0);

    // Insert a matrix formula in A1:A3 with spill check enabled.
    // A2 contains data, so this should produce a spill error on the origin cell A1.
    m_pDoc->InsertMatrixFormula(0, 0, 0, 2, aMark, u"=LEN(B1:B3)"_ustr, nullptr,
                                formula::FormulaGrammar::GRAM_DEFAULT, true);

    ScFormulaCell* pFormulaCell = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT_MESSAGE("A1 should contain a formula cell.", pFormulaCell != nullptr);

    // The origin cell should have the spill error.
    CPPUNIT_ASSERT_EQUAL_MESSAGE("A1 should have a spill error.", sal_Int32(FormulaError::Spill),
                                 sal_Int32(pFormulaCell->GetErrCode()));

    // Cell should display a spill error.
    CPPUNIT_ASSERT_EQUAL(u"#SPILL!"_ustr, m_pDoc->GetString(ScAddress(0, 0, 0)));

    // The master is collapsed to 1x1 in spill state so the blocker is preserved.
    SCCOL nCols = -1;
    SCROW nRows = -1;
    pFormulaCell->GetMatColsRows(nCols, nRows);
    CPPUNIT_ASSERT_EQUAL(SCCOL(1), nCols);
    CPPUNIT_ASSERT_EQUAL(SCROW(1), nRows);

    // The blocking cell A2 should still contain its original value.
    CPPUNIT_ASSERT_EQUAL(99.0, m_pDoc->GetValue(ScAddress(0, 1, 0)));

    // A3 should remain empty.
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_NONE, m_pDoc->GetCellType(ScAddress(0, 2, 0)));

    // Delete the blocker and the matrix should auto resolve and expand to 1x3.
    ScDocFunc& rFunc = m_xDocShell->GetDocFunc();
    ScMarkData aBlockerMark(m_pDoc->GetSheetLimits());
    aBlockerMark.SelectOneTable(0);
    aBlockerMark.SetMarkArea(ScRange(ScAddress(0, 1, 0)));
    rFunc.DeleteContents(aBlockerMark, InsertDeleteFlags::CONTENTS, true, true);

    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::NONE), sal_Int32(pFormulaCell->GetErrCode()));
    pFormulaCell->GetMatColsRows(nCols, nRows);
    CPPUNIT_ASSERT_EQUAL(SCCOL(1), nCols);
    CPPUNIT_ASSERT_EQUAL(SCROW(3), nRows);

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testSpillErrorNoBlockingData)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);

    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);

    // The target range A1:A3 is completely empty - no spill error should occur.
    m_pDoc->InsertMatrixFormula(0, 0, 0, 2, aMark, u"=LEN(B1:B3)"_ustr, nullptr,
                                formula::FormulaGrammar::GRAM_DEFAULT, true);

    ScFormulaCell* pFormulaCell = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT_MESSAGE("A1 should contain a formula cell.", pFormulaCell != nullptr);

    // No error - range was empty, so the matrix expanded normally.
    CPPUNIT_ASSERT_EQUAL_MESSAGE("A1 should have no error.", sal_Int32(FormulaError::NONE),
                                 sal_Int32(pFormulaCell->GetErrCode()));

    // Should be a 1x3 matrix.
    SCCOL nCols = -1;
    SCROW nRows = -1;
    pFormulaCell->GetMatColsRows(nCols, nRows);
    CPPUNIT_ASSERT_EQUAL(SCCOL(1), nCols);
    CPPUNIT_ASSERT_EQUAL(SCROW(3), nRows);

    // A2 and A3 should be matrix reference cells.
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_FORMULA, m_pDoc->GetCellType(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_FORMULA, m_pDoc->GetCellType(ScAddress(0, 2, 0)));

    const ScFormulaCell* pRef = m_pDoc->GetFormulaCell(ScAddress(0, 1, 0));
    CPPUNIT_ASSERT_MESSAGE("A2 should contain a formula cell.", pRef != nullptr);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("A2 should be a matrix reference cell.", ScMatrixMode::Reference,
                                 pRef->GetMatrixFlag());

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testSpillErrorMultiColumn)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);

    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);

    // Place blocking data at B2 (inside a 2x2 matrix range A1:B2).
    m_pDoc->SetString(ScAddress(1, 1, 0), u"blocker"_ustr);

    // Insert a 2x2 matrix formula in A1:B2 with spill check.
    m_pDoc->InsertMatrixFormula(0, 0, 1, 1, aMark, u"=LEN(C1:D2)"_ustr, nullptr,
                                formula::FormulaGrammar::GRAM_DEFAULT, true);

    ScFormulaCell* pFormulaCell = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT_MESSAGE("A1 should contain a formula cell.", pFormulaCell != nullptr);

    // Should be a spill error because B2 has data.
    CPPUNIT_ASSERT_EQUAL_MESSAGE("A1 should have a spill error.", sal_Int32(FormulaError::Spill),
                                 sal_Int32(pFormulaCell->GetErrCode()));

    // The blocking cell B2 should still contain its original string.
    CPPUNIT_ASSERT_EQUAL(u"blocker"_ustr, m_pDoc->GetString(ScAddress(1, 1, 0)));

    // A2, B1 should remain empty - no reference cells created.
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_NONE, m_pDoc->GetCellType(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_NONE, m_pDoc->GetCellType(ScAddress(1, 0, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testSpillErrorDisabledByDefault)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);

    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);

    // Place data in A2 that would block a spill.
    m_pDoc->SetValue(ScAddress(0, 1, 0), 42.0);

    // Insert a matrix formula without spill check.
    // This should succeed and overwrite A2.
    m_pDoc->InsertMatrixFormula(0, 0, 0, 2, aMark, u"=LEN(B1:B3)"_ustr);

    ScFormulaCell* pFormulaCell = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT_MESSAGE("A1 should contain a formula cell.", pFormulaCell != nullptr);

    // No spill error - overwrites existing cells.
    CPPUNIT_ASSERT_EQUAL_MESSAGE("A1 should have no error.", sal_Int32(FormulaError::NONE),
                                 sal_Int32(pFormulaCell->GetErrCode()));

    // Should be a 1x3 matrix.
    SCCOL nCols = -1;
    SCROW nRows = -1;
    pFormulaCell->GetMatColsRows(nCols, nRows);
    CPPUNIT_ASSERT_EQUAL(SCCOL(1), nCols);
    CPPUNIT_ASSERT_EQUAL(SCROW(3), nRows);

    // A2 should now be a matrix reference cell - old value was overwritten.
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_FORMULA, m_pDoc->GetCellType(ScAddress(0, 1, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testSpillErrorSingleCell)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);

    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);

    // A single-cell matrix formula should never produce a spill error,
    // because there's nothing to spill into.
    m_pDoc->SetValue(ScAddress(0, 1, 0), 99.0); // A2 has data, but range is only A1.
    m_pDoc->InsertMatrixFormula(0, 0, 0, 0, aMark, u"=SUM(B1:B3)"_ustr, nullptr,
                                formula::FormulaGrammar::GRAM_DEFAULT, true);

    ScFormulaCell* pFormulaCell = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT_MESSAGE("A1 should contain a formula cell.", pFormulaCell != nullptr);

    // No spill error for a 1x1 matrix.
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Single-cell matrix should not produce a spill error.",
                                 sal_Int32(FormulaError::NONE),
                                 sal_Int32(pFormulaCell->GetErrCode()));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testSpillErrorAutoExpand)
{
    // Test that auto-expanding array formulas produce a spill error
    // when the target range has non-empty cells.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);

    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    // Source data in B1:B3.
    m_pDoc->SetValue(ScAddress(1, 0, 0), 10.0);
    m_pDoc->SetValue(ScAddress(1, 1, 0), 20.0);
    m_pDoc->SetValue(ScAddress(1, 2, 0), 30.0);

    // Place a blocker in A2
    m_pDoc->SetString(ScAddress(0, 1, 0), u"blocker"_ustr);

    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);

    // Enter a formula via ScDocFunc::EnterMatrix simulating the auto-expand path
    ScRange aRange(0, 0, 0, 0, 2, 0); // A1:A3
    ScDocFunc& rDocFunc = m_xDocShell->GetDocFunc();
    rDocFunc.EnterMatrix(aRange, &aMark, nullptr, u"=B1:B3"_ustr, true, false, OUString(),
                         formula::FormulaGrammar::GRAM_DEFAULT, true);

    ScFormulaCell* pFormulaCell = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT_MESSAGE("A1 should contain a formula cell.", pFormulaCell != nullptr);

    // Should be a spill error - blocker in A2.
    CPPUNIT_ASSERT_EQUAL_MESSAGE("A1 should have a spill error.", sal_Int32(FormulaError::Spill),
                                 sal_Int32(pFormulaCell->GetErrCode()));
    CPPUNIT_ASSERT_EQUAL(u"#SPILL!"_ustr, m_pDoc->GetString(ScAddress(0, 0, 0)));

    // Blocker should still be there.
    CPPUNIT_ASSERT_EQUAL(u"blocker"_ustr, m_pDoc->GetString(ScAddress(0, 1, 0)));

    // A3 should remain empty.
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_NONE, m_pDoc->GetCellType(ScAddress(0, 2, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testSpillErrorAutoExpandEmpty)
{
    // Test that auto-expanding array formulas succeed when the range is empty.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);

    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    // Source data in B1:B3.
    m_pDoc->SetValue(ScAddress(1, 0, 0), 10.0);
    m_pDoc->SetValue(ScAddress(1, 1, 0), 20.0);
    m_pDoc->SetValue(ScAddress(1, 2, 0), 30.0);

    // A1:A3 is empty - auto-expand should work.
    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);

    ScRange aRange(0, 0, 0, 0, 2, 0); // A1:A3
    ScDocFunc& rDocFunc = m_xDocShell->GetDocFunc();
    rDocFunc.EnterMatrix(aRange, &aMark, nullptr, u"=B1:B3"_ustr, true, false, OUString(),
                         formula::FormulaGrammar::GRAM_DEFAULT, true);

    ScFormulaCell* pFormulaCell = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT_MESSAGE("A1 should contain a formula cell.", pFormulaCell != nullptr);

    // No spill error - range was empty.
    CPPUNIT_ASSERT_EQUAL_MESSAGE("A1 should have no error.", sal_Int32(FormulaError::NONE),
                                 sal_Int32(pFormulaCell->GetErrCode()));

    // The formula should have spilled into A2 and A3.
    CPPUNIT_ASSERT_EQUAL(10.0, m_pDoc->GetValue(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(20.0, m_pDoc->GetValue(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(30.0, m_pDoc->GetValue(ScAddress(0, 2, 0)));

    // A2 should be a matrix reference cell.
    const ScFormulaCell* pRef = m_pDoc->GetFormulaCell(ScAddress(0, 1, 0));
    CPPUNIT_ASSERT_MESSAGE("A2 should be a formula cell.", pRef != nullptr);
    CPPUNIT_ASSERT_EQUAL(ScMatrixMode::Reference, pRef->GetMatrixFlag());

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testSpillErrorOverwrites)
{
    // Test that no check for spill still overwrites
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);

    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->SetValue(ScAddress(1, 0, 0), 10.0);
    m_pDoc->SetValue(ScAddress(1, 1, 0), 20.0);
    m_pDoc->SetValue(ScAddress(1, 2, 0), 30.0);

    // Place a blocker.
    m_pDoc->SetString(ScAddress(0, 1, 0), u"blocker"_ustr);

    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);

    ScRange aRange(0, 0, 0, 0, 2, 0); // A1:A3
    ScDocFunc& rDocFunc = m_xDocShell->GetDocFunc();
    // Static Ctrl+Shift+Enter master: bDynamicArrayMaster=false.
    rDocFunc.EnterMatrix(aRange, &aMark, nullptr, u"=B1:B3"_ustr, true, false, OUString(),
                         formula::FormulaGrammar::GRAM_DEFAULT, false);

    ScFormulaCell* pFormulaCell = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT_MESSAGE("A1 should contain a formula cell.", pFormulaCell != nullptr);

    // No spill error
    CPPUNIT_ASSERT_EQUAL_MESSAGE("CSE should not produce a spill error.",
                                 sal_Int32(FormulaError::NONE),
                                 sal_Int32(pFormulaCell->GetErrCode()));

    // The blocker should have been overwritten.
    CPPUNIT_ASSERT_EQUAL(10.0, m_pDoc->GetValue(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(20.0, m_pDoc->GetValue(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(30.0, m_pDoc->GetValue(ScAddress(0, 2, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testSpillMatrixResolveAfterBlockerDelete)
{
    // A dynamic array formula whose spill range is blocked shows #SPILL!.
    // Deleting the blocker and running spill resolution expands the matrix
    // to the full result.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    // Source data B1:B4 with 4 unique values.
    m_pDoc->SetValue(ScAddress(1, 0, 0), 10.0);
    m_pDoc->SetValue(ScAddress(1, 1, 0), 20.0);
    m_pDoc->SetValue(ScAddress(1, 2, 0), 30.0);
    m_pDoc->SetValue(ScAddress(1, 3, 0), 40.0);

    // Place a blocker at A2.
    m_pDoc->SetString(ScAddress(0, 1, 0), u"blocker"_ustr);

    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);
    m_pDoc->InsertMatrixFormula(0, 0, 0, 0, aMark, u"=UNIQUE(B1:B4)"_ustr, nullptr,
                                formula::FormulaGrammar::GRAM_DEFAULT,
                                /*bDynamicArrayMaster=*/true);

    ScFormulaCell* pFormulaCell = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pFormulaCell);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::Spill), sal_Int32(pFormulaCell->GetErrCode()));

    // Clear the blocker and trigger spill resolution -> matrix should expand.
    m_pDoc->SetString(ScAddress(0, 1, 0), u""_ustr);
    m_xDocShell->ResolveSpilledOutputs();

    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::NONE), sal_Int32(pFormulaCell->GetErrCode()));
    SCCOL nCols = 0;
    SCROW nRows = 0;
    pFormulaCell->GetMatColsRows(nCols, nRows);
    CPPUNIT_ASSERT_EQUAL(SCCOL(1), nCols);
    CPPUNIT_ASSERT_EQUAL(SCROW(4), nRows);
    CPPUNIT_ASSERT_EQUAL(10.0, m_pDoc->GetValue(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(20.0, m_pDoc->GetValue(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(30.0, m_pDoc->GetValue(ScAddress(0, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(40.0, m_pDoc->GetValue(ScAddress(0, 3, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testSequenceFormulaResolveAfterBlockerIsDeleted)
{
    // Insert a SEQUENCE formula that is blocked by a blocker cell, which causes
    // a spill error, then remove the blocker and check the result was expanded.

    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    ScDocFunc& rFunc = m_xDocShell->GetDocFunc();
    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);

    // Blocker at A2
    rFunc.SetStringCell(ScAddress(0, 1, 0), u"blocker"_ustr, true);

    // SEQUENCE(4) entered, blocked by the bloker in A2
    rFunc.EnterMatrix(ScRange(0, 0, 0, 0, 3, 0), &aMark, nullptr, u"=SEQUENCE(4)"_ustr, true, false,
                      OUString(), formula::FormulaGrammar::GRAM_DEFAULT, true);

    // Spill error is expected
    ScFormulaCell* pFormulaCell = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pFormulaCell);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::Spill), sal_Int32(pFormulaCell->GetErrCode()));

    // The master must be collapsed to 1x1 so the blocker is preserved.
    SCCOL nCols = 0;
    SCROW nRows = 0;
    pFormulaCell->GetMatColsRows(nCols, nRows);
    CPPUNIT_ASSERT_EQUAL(SCCOL(1), nCols);
    CPPUNIT_ASSERT_EQUAL(SCROW(1), nRows);
    CPPUNIT_ASSERT_EQUAL(u"blocker"_ustr, m_pDoc->GetString(ScAddress(0, 1, 0)));

    // Delete the blocker - matrix must expand.
    ScMarkData aBlockerMark(m_pDoc->GetSheetLimits());
    aBlockerMark.SelectOneTable(0);
    aBlockerMark.SetMarkArea(ScRange(ScAddress(0, 1, 0)));
    rFunc.DeleteContents(aBlockerMark, InsertDeleteFlags::CONTENTS, true, true);

    // No error expected
    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::NONE), sal_Int32(pFormulaCell->GetErrCode()));

    // Result size should be 1x4
    pFormulaCell->GetMatColsRows(nCols, nRows);
    CPPUNIT_ASSERT_EQUAL(SCCOL(1), nCols);
    CPPUNIT_ASSERT_EQUAL(SCROW(4), nRows);

    // Expected result for a sequence formula
    CPPUNIT_ASSERT_EQUAL(1.0, m_pDoc->GetValue(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(2.0, m_pDoc->GetValue(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(3.0, m_pDoc->GetValue(ScAddress(0, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(4.0, m_pDoc->GetValue(ScAddress(0, 3, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testSpillMatrixCollapsesOnRefCellEdit)
{
    // Writing into a reference cell of an expanded matrix master collapses
    // the matrix to #SPILL!. The user visible UI flow is "type into a cell
    // covered by TRANSPOSE, SEQUENCE, ...". Both conventional matrix formulas
    // and dynamic array formulas behave the same way.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    // Source data A1:A4
    m_pDoc->SetValue(ScAddress(0, 0, 0), 10.0);
    m_pDoc->SetValue(ScAddress(0, 1, 0), 20.0);
    m_pDoc->SetValue(ScAddress(0, 2, 0), 30.0);
    m_pDoc->SetValue(ScAddress(0, 3, 0), 40.0);

    ScDocFunc& rFunc = m_xDocShell->GetDocFunc();
    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);

    // Add TRANSPOSE formula to  C1
    rFunc.EnterMatrix(ScRange(2, 0, 0, 5, 0, 0), &aMark, nullptr, u"=TRANSPOSE(A1:A4)"_ustr, true,
                      false, OUString(), formula::FormulaGrammar::GRAM_DEFAULT, true);

    ScFormulaCell* pFormulaCell = m_pDoc->GetFormulaCell(ScAddress(2, 0, 0));
    CPPUNIT_ASSERT(pFormulaCell);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::NONE), sal_Int32(pFormulaCell->GetErrCode()));
    CPPUNIT_ASSERT_EQUAL(10.0, m_pDoc->GetValue(ScAddress(2, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(40.0, m_pDoc->GetValue(ScAddress(5, 0, 0)));

    // User types into a reference cell. The master must collapse to #SPILL!
    // and the typed value must remain.
    rFunc.SetStringCell(ScAddress(4, 0, 0), u"blocker"_ustr, true);

    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::Spill), sal_Int32(pFormulaCell->GetErrCode()));
    SCCOL nCols = 0;
    SCROW nRows = 0;
    pFormulaCell->GetMatColsRows(nCols, nRows);
    CPPUNIT_ASSERT_EQUAL(SCCOL(1), nCols);
    CPPUNIT_ASSERT_EQUAL(SCROW(1), nRows);
    CPPUNIT_ASSERT_EQUAL(u"blocker"_ustr, m_pDoc->GetString(ScAddress(4, 0, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testWriteToMasterReplacesWholeMatrix)
{
    // Writing a value into the master cell of a multi-cell matrix replaces
    // the whole matrix (master plus reference cells) with the new value.

    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->SetValue(ScAddress(0, 0, 0), 10.0);
    m_pDoc->SetValue(ScAddress(0, 1, 0), 20.0);
    m_pDoc->SetValue(ScAddress(0, 2, 0), 30.0);
    m_pDoc->SetValue(ScAddress(0, 3, 0), 40.0);

    ScDocFunc& rFunc = m_xDocShell->GetDocFunc();
    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);

    // Enter TRANSPOSE formula
    rFunc.EnterMatrix(ScRange(2, 0, 0, 5, 0, 0), &aMark, nullptr, u"=TRANSPOSE(A1:A4)"_ustr, true,
                      false, OUString(), formula::FormulaGrammar::GRAM_DEFAULT, true);

    CPPUNIT_ASSERT_EQUAL(CELLTYPE_FORMULA, m_pDoc->GetCellType(ScAddress(2, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_FORMULA, m_pDoc->GetCellType(ScAddress(5, 0, 0)));

    // User selects only the master cell and types "hello".
    bool bDummy = false;
    rFunc.SetNormalString(bDummy, ScAddress(2, 0, 0), u"hello"_ustr, /*bApi*/ true);

    // The whole matrix should be gone. The typed value sits at the master cell.
    CPPUNIT_ASSERT_EQUAL(u"hello"_ustr, m_pDoc->GetString(ScAddress(2, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_NONE, m_pDoc->GetCellType(ScAddress(3, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_NONE, m_pDoc->GetCellType(ScAddress(4, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_NONE, m_pDoc->GetCellType(ScAddress(5, 0, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testDeleteMasterDeletesWholeMatrix)
{
    // Pressing Delete on the master cell of a multi-cell matrix deletes
    // the whole matrix (master plus reference cells), not just the master.
    // Without this, the matrix-fragment protection refuses the operation.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->SetValue(ScAddress(0, 0, 0), 10.0);
    m_pDoc->SetValue(ScAddress(0, 1, 0), 20.0);
    m_pDoc->SetValue(ScAddress(0, 2, 0), 30.0);
    m_pDoc->SetValue(ScAddress(0, 3, 0), 40.0);

    ScDocFunc& rFunc = m_xDocShell->GetDocFunc();
    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);

    // TRANSPOSE(A1:A4) at C1 expanded into 4x1.
    rFunc.EnterMatrix(ScRange(2, 0, 0, 5, 0, 0), &aMark, nullptr, u"=TRANSPOSE(A1:A4)"_ustr, true,
                      false, OUString(), formula::FormulaGrammar::GRAM_DEFAULT, true);

    CPPUNIT_ASSERT_EQUAL(CELLTYPE_FORMULA, m_pDoc->GetCellType(ScAddress(2, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_FORMULA, m_pDoc->GetCellType(ScAddress(5, 0, 0)));

    // User selects the master cell (single cell) and presses Delete.
    ScMarkData aMasterMark(m_pDoc->GetSheetLimits());
    aMasterMark.SelectOneTable(0);
    aMasterMark.SetMarkArea(ScRange(ScAddress(2, 0, 0)));
    rFunc.DeleteContents(aMasterMark, InsertDeleteFlags::CONTENTS, true, true);

    // Master and all reference cells must be empty.
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_NONE, m_pDoc->GetCellType(ScAddress(2, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_NONE, m_pDoc->GetCellType(ScAddress(3, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_NONE, m_pDoc->GetCellType(ScAddress(4, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_NONE, m_pDoc->GetCellType(ScAddress(5, 0, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testSpillMatrixUndoRedoRefCellBlocker)
{
    // Writing a blocker into a reference cell of an expanded matrix
    // collapses the master to #SPILL!. Undoing that write must restore
    // the reference cell and re-expand the matrix. The blocker no
    // longer exists so the master should be back to its full result.
    // Redo must re-blocker and re-collapse.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->SetValue(ScAddress(1, 0, 0), 10.0);
    m_pDoc->SetValue(ScAddress(1, 1, 0), 20.0);
    m_pDoc->SetValue(ScAddress(1, 2, 0), 30.0);
    m_pDoc->SetValue(ScAddress(1, 3, 0), 40.0);

    ScDocFunc& rFunc = m_xDocShell->GetDocFunc();
    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);

    // UNIQUE(B1:B4) expanded into A1:A4.
    rFunc.EnterMatrix(ScRange(0, 0, 0, 0, 3, 0), &aMark, nullptr, u"=UNIQUE(B1:B4)"_ustr, true,
                      false, OUString(), formula::FormulaGrammar::GRAM_DEFAULT, true);

    ScFormulaCell* pFormulaCell = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pFormulaCell);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::NONE), sal_Int32(pFormulaCell->GetErrCode()));

    auto assertExpanded = [&](const char* label) {
        SCCOL nCols = 0;
        SCROW nRows = 0;
        pFormulaCell->GetMatColsRows(nCols, nRows);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(label, sal_Int32(FormulaError::NONE),
                                     sal_Int32(pFormulaCell->GetErrCode()));
        CPPUNIT_ASSERT_EQUAL_MESSAGE(label, SCCOL(1), nCols);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(label, SCROW(4), nRows);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(label, 10.0, m_pDoc->GetValue(ScAddress(0, 0, 0)));
        CPPUNIT_ASSERT_EQUAL_MESSAGE(label, 20.0, m_pDoc->GetValue(ScAddress(0, 1, 0)));
        CPPUNIT_ASSERT_EQUAL_MESSAGE(label, 30.0, m_pDoc->GetValue(ScAddress(0, 2, 0)));
        CPPUNIT_ASSERT_EQUAL_MESSAGE(label, 40.0, m_pDoc->GetValue(ScAddress(0, 3, 0)));
    };

    assertExpanded("Initial state");

    // Add a blocker into a reference cell.
    bool bDummy = false;
    rFunc.SetNormalString(bDummy, ScAddress(0, 3, 0), u"blocker"_ustr, /*bApi*/ true);

    // Master should collapse.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::Spill), sal_Int32(pFormulaCell->GetErrCode()));
    CPPUNIT_ASSERT_EQUAL(u"blocker"_ustr, m_pDoc->GetString(ScAddress(0, 3, 0)));

    SfxUndoManager* pUndoManager = m_pDoc->GetUndoManager();
    CPPUNIT_ASSERT(pUndoManager);

    // Undo - matrix must be fully expanded again, blocker gone.
    pUndoManager->Undo();
    assertExpanded("After Undo");

    // Redo - blocker back, master collapsed.
    pUndoManager->Redo();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::Spill), sal_Int32(pFormulaCell->GetErrCode()));
    CPPUNIT_ASSERT_EQUAL(u"blocker"_ustr, m_pDoc->GetString(ScAddress(0, 3, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testSpillMatrixUndoOfDeleteRestoresTracking)
{
    // Deleting the master cell of an expanded matrix removes the whole
    // matrix and untracks it. Undoing must restore the matrix and put it
    // back in the expanded matrix tracking set, so a subsequent blocker
    // write into one of the reference cells can collapse it to #SPILL!.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->SetValue(ScAddress(0, 0, 0), 10.0);
    m_pDoc->SetValue(ScAddress(0, 1, 0), 20.0);
    m_pDoc->SetValue(ScAddress(0, 2, 0), 30.0);
    m_pDoc->SetValue(ScAddress(0, 3, 0), 40.0);

    ScDocFunc& rFunc = m_xDocShell->GetDocFunc();
    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);

    // TRANSPOSE expanded into C1:F1.
    rFunc.EnterMatrix(ScRange(2, 0, 0, 5, 0, 0), &aMark, nullptr, u"=TRANSPOSE(A1:A4)"_ustr, true,
                      false, OUString(), formula::FormulaGrammar::GRAM_DEFAULT, true);

    ScFormulaCell* pFormulaCell = m_pDoc->GetFormulaCell(ScAddress(2, 0, 0));
    CPPUNIT_ASSERT(pFormulaCell);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::NONE), sal_Int32(pFormulaCell->GetErrCode()));

    // Delete the master cell - whole matrix should vanish.
    ScMarkData aMasterMark(m_pDoc->GetSheetLimits());
    aMasterMark.SelectOneTable(0);
    aMasterMark.SetMarkArea(ScRange(ScAddress(2, 0, 0)));
    rFunc.DeleteContents(aMasterMark, InsertDeleteFlags::CONTENTS, true, true);
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_NONE, m_pDoc->GetCellType(ScAddress(2, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_NONE, m_pDoc->GetCellType(ScAddress(5, 0, 0)));

    // Undo - matrix back.
    SfxUndoManager* pUndoManager = m_pDoc->GetUndoManager();
    CPPUNIT_ASSERT(pUndoManager);
    pUndoManager->Undo();

    pFormulaCell = m_pDoc->GetFormulaCell(ScAddress(2, 0, 0));
    CPPUNIT_ASSERT(pFormulaCell);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::NONE), sal_Int32(pFormulaCell->GetErrCode()));
    CPPUNIT_ASSERT_EQUAL(10.0, m_pDoc->GetValue(ScAddress(2, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(40.0, m_pDoc->GetValue(ScAddress(5, 0, 0)));

    // Drop a blocker into a reference cell - master must collapse.
    bool bDummy = false;
    rFunc.SetNormalString(bDummy, ScAddress(3, 0, 0), u"blocker"_ustr, /*bApi*/ true);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::Spill), sal_Int32(pFormulaCell->GetErrCode()));
    CPPUNIT_ASSERT_EQUAL(u"blocker"_ustr, m_pDoc->GetString(ScAddress(3, 0, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testSpillMatrixContractionOnValueChange)
{
    // A dynamic array formula shrinks when its source data produces fewer
    // values: the matrix contracts and the freed cells are cleared.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->SetValue(ScAddress(1, 0, 0), 10.0);
    m_pDoc->SetValue(ScAddress(1, 1, 0), 20.0);
    m_pDoc->SetValue(ScAddress(1, 2, 0), 30.0);
    m_pDoc->SetValue(ScAddress(1, 3, 0), 40.0);

    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);
    m_pDoc->InsertMatrixFormula(0, 0, 0, 3, aMark, u"=UNIQUE(B1:B4)"_ustr, nullptr,
                                formula::FormulaGrammar::GRAM_DEFAULT,
                                /*bDynamicArrayMaster=*/true);

    ScFormulaCell* pFormulaCell = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pFormulaCell);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::NONE), sal_Int32(pFormulaCell->GetErrCode()));

    // Make B4 a duplicate of B1 -> UNIQUE returns only 3 values.
    m_pDoc->SetValue(ScAddress(1, 3, 0), 10.0);
    m_pDoc->CalcFormulaTree();

    SCCOL nCols = 0;
    SCROW nRows = 0;
    pFormulaCell->GetMatColsRows(nCols, nRows);
    CPPUNIT_ASSERT_EQUAL(SCCOL(1), nCols);
    CPPUNIT_ASSERT_EQUAL(SCROW(3), nRows);

    CPPUNIT_ASSERT_EQUAL(10.0, m_pDoc->GetValue(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(20.0, m_pDoc->GetValue(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(30.0, m_pDoc->GetValue(ScAddress(0, 2, 0)));
    // A4 cell should be cleared.
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_NONE, m_pDoc->GetCellType(ScAddress(0, 3, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testSpillMatrixAutoResolveOnValueChange)
{
    // Both directions of auto-spill via AutoCalc. A blocked matrix shows
    // #SPILL!. Shrinking the result to fit auto-resolves it. Growing it
    // back re-triggers #SPILL! and clears the materialised cells.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->SetValue(ScAddress(1, 0, 0), 10.0);
    m_pDoc->SetValue(ScAddress(1, 1, 0), 20.0);
    m_pDoc->SetValue(ScAddress(1, 2, 0), 30.0);
    m_pDoc->SetValue(ScAddress(1, 3, 0), 40.0);

    // Blocker at A4 - inside the 4-row spill range.
    m_pDoc->SetString(ScAddress(0, 3, 0), u"blocker"_ustr);

    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);
    m_pDoc->InsertMatrixFormula(0, 0, 0, 0, aMark, u"=UNIQUE(B1:B4)"_ustr, nullptr,
                                formula::FormulaGrammar::GRAM_DEFAULT,
                                /*bDynamicArrayMaster=*/true);

    ScFormulaCell* pFormulaCell = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pFormulaCell);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::Spill), sal_Int32(pFormulaCell->GetErrCode()));

    // Make B4 a duplicate - now UNIQUE returns 3 values, fitting in A1:A3.
    // A4's "blocker" is outside the spill range, so the spill auto-resolves.
    m_pDoc->SetValue(ScAddress(1, 3, 0), 10.0);

    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::NONE), sal_Int32(pFormulaCell->GetErrCode()));
    SCCOL nCols = 0;
    SCROW nRows = 0;
    pFormulaCell->GetMatColsRows(nCols, nRows);
    CPPUNIT_ASSERT_EQUAL(SCCOL(1), nCols);
    CPPUNIT_ASSERT_EQUAL(SCROW(3), nRows);
    CPPUNIT_ASSERT_EQUAL(10.0, m_pDoc->GetValue(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(20.0, m_pDoc->GetValue(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(30.0, m_pDoc->GetValue(ScAddress(0, 2, 0)));

    // Blocker must be preserved.
    CPPUNIT_ASSERT_EQUAL(u"blocker"_ustr, m_pDoc->GetString(ScAddress(0, 3, 0)));

    // Restore B4 to a unique value
    m_pDoc->SetValue(ScAddress(1, 3, 0), 40.0);

    pFormulaCell = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pFormulaCell);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::Spill), sal_Int32(pFormulaCell->GetErrCode()));
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_NONE, m_pDoc->GetCellType(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_NONE, m_pDoc->GetCellType(ScAddress(0, 2, 0)));
    // Blocker must be preserved.
    CPPUNIT_ASSERT_EQUAL(u"blocker"_ustr, m_pDoc->GetString(ScAddress(0, 3, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testSpillMatrixComplexScenario)
{
    // End-to-end check via ScDocFunc: covers spill, auto-resolve
    // and re-collapse along the same code path a user edit goes
    // through.

    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    ScDocFunc& rFunc = m_xDocShell->GetDocFunc();
    rFunc.SetValueCell(ScAddress(1, 0, 0), 10.0, false);
    rFunc.SetValueCell(ScAddress(1, 1, 0), 20.0, false);
    rFunc.SetValueCell(ScAddress(1, 2, 0), 30.0, false);
    rFunc.SetValueCell(ScAddress(1, 3, 0), 40.0, false);

    // Blocker at A4 - inside the 4-row spill range.
    rFunc.SetStringCell(ScAddress(0, 3, 0), u"blocker"_ustr, true);

    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);
    m_pDoc->InsertMatrixFormula(0, 0, 0, 0, aMark, u"=UNIQUE(B1:B4)"_ustr, nullptr,
                                formula::FormulaGrammar::GRAM_DEFAULT,
                                /*bDynamicArrayMaster=*/true);

    // We expect the spill error
    ScFormulaCell* pFormulaCell = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pFormulaCell);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::Spill), sal_Int32(pFormulaCell->GetErrCode()));

    // Change B4 to the same value as preceeding value, so UNIQUE shrinks to 3 rows
    rFunc.SetValueCell(ScAddress(1, 3, 0), 10.0, false);

    // Spill auto resolves. A4's "blocker" is outside the new range.
    pFormulaCell = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pFormulaCell);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::NONE), sal_Int32(pFormulaCell->GetErrCode()));
    CPPUNIT_ASSERT_EQUAL(10.0, m_pDoc->GetValue(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(20.0, m_pDoc->GetValue(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(30.0, m_pDoc->GetValue(ScAddress(0, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(u"blocker"_ustr, m_pDoc->GetString(ScAddress(0, 3, 0)));

    // Restore B4 to a unique value, so UNIQUE wants 4 rows again
    rFunc.SetValueCell(ScAddress(1, 3, 0), 40.0, false);

    // A4's "blocker" now blocks, matrix must collapse to 1x1 with #SPILL! and
    // A2 and A3 ref cells must be cleared.
    pFormulaCell = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pFormulaCell);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::Spill), sal_Int32(pFormulaCell->GetErrCode()));
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_NONE, m_pDoc->GetCellType(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_NONE, m_pDoc->GetCellType(ScAddress(0, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(u"blocker"_ustr, m_pDoc->GetString(ScAddress(0, 3, 0)));

    // Clear the blocker - formula should expand
    rFunc.SetStringCell(ScAddress(0, 3, 0), u""_ustr, false);

    pFormulaCell = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pFormulaCell);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::NONE), sal_Int32(pFormulaCell->GetErrCode()));
    CPPUNIT_ASSERT_EQUAL(10.0, m_pDoc->GetValue(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(20.0, m_pDoc->GetValue(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(30.0, m_pDoc->GetValue(ScAddress(0, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(40.0, m_pDoc->GetValue(ScAddress(0, 3, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testSpillMatrixUndoRedoBlockerDelete)
{
    // UNIQUE blocked by a cell shows #SPILL!. Removing the blocker via
    // expands the matrix. Undo must restore the blocker and the #SPILL!
    // state. Redo must clear the blocker and expand the matrix again.

    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    // Source data and blocker.
    insertRangeData(m_pDoc, ScAddress(0, 0, 0),
                    {
                        { nullptr, "10" },
                        { "blocker", "20" },
                        { nullptr, "30" },
                        { nullptr, "40" },
                    });

    ScDocFunc& rFunc = m_xDocShell->GetDocFunc();
    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);

    // UNIQUE matrix at A1.
    rFunc.EnterMatrix(ScRange(ScAddress(0, 0, 0)), &aMark, nullptr, u"=UNIQUE(B1:B4)"_ustr, true,
                      false, OUString(), formula::FormulaGrammar::GRAM_DEFAULT,
                      /*bDynamicArrayMaster*/ true);

    ScFormulaCell* pFormulaCell = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pFormulaCell);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::Spill), sal_Int32(pFormulaCell->GetErrCode()));

    // Delete the blocker.
    ScMarkData aBlockerMark(m_pDoc->GetSheetLimits());
    aBlockerMark.SelectOneTable(0);
    aBlockerMark.SetMarkArea(ScRange(ScAddress(0, 1, 0)));
    rFunc.DeleteContents(aBlockerMark, InsertDeleteFlags::CONTENTS, true, true);

    auto assertExpanded = [&](const char* label) {
        SCCOL nCols = 0;
        SCROW nRows = 0;
        pFormulaCell->GetMatColsRows(nCols, nRows);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(label, sal_Int32(FormulaError::NONE),
                                     sal_Int32(pFormulaCell->GetErrCode()));
        CPPUNIT_ASSERT_EQUAL_MESSAGE(label, SCCOL(1), nCols);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(label, SCROW(4), nRows);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(label, 10.0, m_pDoc->GetValue(ScAddress(0, 0, 0)));
        CPPUNIT_ASSERT_EQUAL_MESSAGE(label, 20.0, m_pDoc->GetValue(ScAddress(0, 1, 0)));
        CPPUNIT_ASSERT_EQUAL_MESSAGE(label, 30.0, m_pDoc->GetValue(ScAddress(0, 2, 0)));
        CPPUNIT_ASSERT_EQUAL_MESSAGE(label, 40.0, m_pDoc->GetValue(ScAddress(0, 3, 0)));
    };

    assertExpanded("After Delete");

    // Undo - blocker should be back, matrix should re-spill.
    SfxUndoManager* pUndoManager = m_pDoc->GetUndoManager();
    CPPUNIT_ASSERT(pUndoManager);
    pUndoManager->Undo();

    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::Spill), sal_Int32(pFormulaCell->GetErrCode()));
    CPPUNIT_ASSERT_EQUAL(u"#SPILL!"_ustr, m_pDoc->GetString(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"blocker"_ustr, m_pDoc->GetString(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(OUString(), m_pDoc->GetString(ScAddress(0, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(OUString(), m_pDoc->GetString(ScAddress(0, 3, 0)));

    // Redo - blocker cleared, matrix expanded again.
    pUndoManager->Redo();

    assertExpanded("After Redo");

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testSpillMatrixUndoRedoInputChange)
{
    // UNIQUE blocked by a cell shows #SPILL!. Changing the source data so
    // the result no longer overflows the declared range resolves the
    // spill. The matrix expands to fit. Undo of the source change must
    // restore the spilled state and redo must resolve it again.

    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    // Source data and blocker.
    insertRangeData(m_pDoc, ScAddress(0, 0, 0),
                    {
                        { nullptr, "10" },
                        { nullptr, "20" },
                        { nullptr, "30" },
                        { "blocker", "40" },
                    });

    ScDocFunc& rFunc = m_xDocShell->GetDocFunc();
    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);

    // UNIQUE matrix at A1.
    rFunc.EnterMatrix(ScRange(ScAddress(0, 0, 0)), &aMark, nullptr, u"=UNIQUE(B1:B4)"_ustr, true,
                      false, OUString(), formula::FormulaGrammar::GRAM_DEFAULT,
                      /*bDynamicArrayMaster*/ true);

    ScFormulaCell* pFormulaCell = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pFormulaCell);

    auto assertSpilled = [&](const char* label) {
        CPPUNIT_ASSERT_EQUAL_MESSAGE(label, sal_Int32(FormulaError::Spill),
                                     sal_Int32(pFormulaCell->GetErrCode()));
        CPPUNIT_ASSERT_EQUAL_MESSAGE(label, u"#SPILL!"_ustr, m_pDoc->GetString(ScAddress(0, 0, 0)));
        CPPUNIT_ASSERT_EQUAL_MESSAGE(label, OUString(), m_pDoc->GetString(ScAddress(0, 1, 0)));
        CPPUNIT_ASSERT_EQUAL_MESSAGE(label, OUString(), m_pDoc->GetString(ScAddress(0, 2, 0)));
        CPPUNIT_ASSERT_EQUAL_MESSAGE(label, u"blocker"_ustr, m_pDoc->GetString(ScAddress(0, 3, 0)));
    };

    auto assertResolved = [&](const char* label) {
        // UNIQUE collapsed to three values, fits in A1:A3, blocker at A4
        // is outside the matrix range and stays.
        SCCOL nCols = 0;
        SCROW nRows = 0;
        pFormulaCell->GetMatColsRows(nCols, nRows);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(label, sal_Int32(FormulaError::NONE),
                                     sal_Int32(pFormulaCell->GetErrCode()));
        CPPUNIT_ASSERT_EQUAL_MESSAGE(label, SCCOL(1), nCols);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(label, SCROW(3), nRows);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(label, 10.0, m_pDoc->GetValue(ScAddress(0, 0, 0)));
        CPPUNIT_ASSERT_EQUAL_MESSAGE(label, 20.0, m_pDoc->GetValue(ScAddress(0, 1, 0)));
        CPPUNIT_ASSERT_EQUAL_MESSAGE(label, 30.0, m_pDoc->GetValue(ScAddress(0, 2, 0)));
        CPPUNIT_ASSERT_EQUAL_MESSAGE(label, u"blocker"_ustr, m_pDoc->GetString(ScAddress(0, 3, 0)));
    };

    assertSpilled("Initial");

    // Change value 40 to 10, which resolves the blockage as the data fits
    // the available output range.
    rFunc.SetValueCell(ScAddress(1, 3, 0), 10.0, /*bInteraction*/ false);
    assertResolved("After value change");

    SfxUndoManager* pUndoManager = m_pDoc->GetUndoManager();
    CPPUNIT_ASSERT(pUndoManager);

    pUndoManager->Undo();
    assertSpilled("After Undo");

    pUndoManager->Redo();
    assertResolved("After Redo");

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testDynamicArrayFlagCopy)
{
    // The mbDynamicArrayFunction flag on FormulaTokenArray is set by the
    // compiler when it sees UNIQUE, FILTER, SORT... (dynamic array formula).
    // The flag must survive copy, move, clone operations otherwise a cloned
    // formula silently loses its dynamic array behaviour.

    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->SetValue(ScAddress(1, 0, 0), 10.0);
    m_pDoc->SetValue(ScAddress(1, 1, 0), 20.0);

    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);
    m_pDoc->InsertMatrixFormula(0, 0, 0, 0, aMark, u"=UNIQUE(B1:B2)"_ustr, nullptr,
                                formula::FormulaGrammar::GRAM_DEFAULT, true);

    const ScFormulaCell* pCell = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pCell);
    const ScTokenArray* pCode = pCell->GetCode();
    CPPUNIT_ASSERT(pCode);
    CPPUNIT_ASSERT_MESSAGE("dynamic array flag should be true for UNIQUE",
                           pCode->HasDynamicArrayFunction());

    // Copy
    ScTokenArray aCopy(*pCode);
    CPPUNIT_ASSERT_MESSAGE("dynamic array flag should survive copy",
                           aCopy.HasDynamicArrayFunction());

    // Move
    ScTokenArray aSource(*pCode);
    ScTokenArray aMoved(std::move(aSource));
    CPPUNIT_ASSERT_MESSAGE("dynamic array flag should survive move",
                           aMoved.HasDynamicArrayFunction());

    // Clone
    std::unique_ptr<ScTokenArray> pClone = pCode->Clone();
    CPPUNIT_ASSERT_MESSAGE("dynamic array flag should survive Clone",
                           pClone->HasDynamicArrayFunction());

    // CloneValue
    ScTokenArray aCloneValue = pCode->CloneValue();
    CPPUNIT_ASSERT_MESSAGE("dynamic array flag should survive CloneValue",
                           aCloneValue.HasDynamicArrayFunction());

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testSingleValueOperator)
{
    // @ collapses an array operand or a bare range to a single slot.

    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    // @SEQUENCE collapses the spilled array. The row below stays empty.
    m_pDoc->SetFormula(ScAddress(0, 0, 0), u"=@SEQUENCE(4)"_ustr,
                       formula::FormulaGrammar::GRAM_NATIVE);
    CPPUNIT_ASSERT_EQUAL(1.0, m_pDoc->GetValue(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_NONE, m_pDoc->GetCellType(ScAddress(0, 1, 0)));

    // Bare-range @ picks the slot whose row matches the formula row,
    // and pushes #VALUE! when no slot matches.
    m_pDoc->SetValue(ScAddress(1, 1, 0), 7.0);
    m_pDoc->SetValue(ScAddress(1, 2, 0), 9.0);
    m_pDoc->SetValue(ScAddress(1, 3, 0), 11.0);
    m_pDoc->SetFormula(ScAddress(3, 1, 0), u"=@B2:B4"_ustr, formula::FormulaGrammar::GRAM_NATIVE);
    m_pDoc->SetFormula(ScAddress(3, 2, 0), u"=@B2:B4"_ustr, formula::FormulaGrammar::GRAM_NATIVE);
    m_pDoc->SetFormula(ScAddress(3, 3, 0), u"=@B2:B4"_ustr, formula::FormulaGrammar::GRAM_NATIVE);
    m_pDoc->SetFormula(ScAddress(3, 4, 0), u"=@B2:B4"_ustr, formula::FormulaGrammar::GRAM_NATIVE);
    CPPUNIT_ASSERT_EQUAL(7.0, m_pDoc->GetValue(ScAddress(3, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(9.0, m_pDoc->GetValue(ScAddress(3, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(11.0, m_pDoc->GetValue(ScAddress(3, 3, 0)));
    CPPUNIT_ASSERT_EQUAL(FormulaError::NoValue, m_pDoc->GetErrCode(ScAddress(3, 4, 0)));

    // @ on a computed expression returns the upper-left of the
    // produced array, even when the formula sits in a row that does
    // not overlap the source.
    m_pDoc->SetFormula(ScAddress(0, 5, 0), u"=@(B2:B3+0)"_ustr,
                       formula::FormulaGrammar::GRAM_NATIVE);
    CPPUNIT_ASSERT_EQUAL(7.0, m_pDoc->GetValue(ScAddress(0, 5, 0)));
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_NONE, m_pDoc->GetCellType(ScAddress(0, 6, 0)));

    // Two @-collapsed sub-expressions joined by a binary operator stay
    // scalar. Without the collapse on each side the addition would see
    // two arrays and produce one too, leaving the row below populated.
    m_pDoc->SetFormula(ScAddress(0, 8, 0), u"=@((B2:B3+0)) + @((B2:B3+0))"_ustr,
                       formula::FormulaGrammar::GRAM_NATIVE);
    CPPUNIT_ASSERT_EQUAL(14.0, m_pDoc->GetValue(ScAddress(0, 8, 0)));
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_NONE, m_pDoc->GetCellType(ScAddress(0, 9, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testDynamicArrayMasterSurvivesCellCopy)
{
    // A copy of a dynamic-array master is itself a dynamic-array master.

    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->SetFormula(ScAddress(0, 0, 0), u"=SEQUENCE(4)"_ustr,
                       formula::FormulaGrammar::GRAM_NATIVE);
    ScFormulaCell* pCell = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pCell);

    // A fresh formula cell is not a dynamic-array master by default.
    CPPUNIT_ASSERT(!pCell->IsDynamicArrayMaster());

    pCell->SetDynamicArrayMaster(true);
    CPPUNIT_ASSERT(pCell->IsDynamicArrayMaster());

    std::unique_ptr<ScFormulaCell> pClone(pCell->Clone());
    CPPUNIT_ASSERT(pClone);
    CPPUNIT_ASSERT(pClone->IsDynamicArrayMaster());

    pCell->SetDynamicArrayMaster(false);
    std::unique_ptr<ScFormulaCell> pPlainClone(pCell->Clone());
    CPPUNIT_ASSERT(pPlainClone);
    CPPUNIT_ASSERT(!pPlainClone->IsDynamicArrayMaster());

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testSingleValueDroppedOnOdfSave)
{
    // ODF has no place for the @ implicit-intersection operator. The
    // formula compiler strips @ on save regardless of the ODF version.

    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->SetFormula(ScAddress(0, 0, 0), u"=@TRANSPOSE(B1:B4)"_ustr,
                       formula::FormulaGrammar::GRAM_NATIVE);
    ScFormulaCell* pCell = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pCell);
    CPPUNIT_ASSERT(pCell->GetCode());

    sc::CompileFormulaContext aContext(*m_pDoc, formula::FormulaGrammar::GRAM_ODFF);
    aContext.setODFSavingVersion(SvtSaveOptions::ODFSVER_014_EXTENDED);
    ScCompiler aCompiler(aContext, pCell->aPos, *pCell->GetCode());
    OUStringBuffer aBuffer;
    aCompiler.CreateStringFromTokenArray(aBuffer);
    CPPUNIT_ASSERT_EQUAL(u"TRANSPOSE([.B1:.B4])"_ustr, aBuffer.makeStringAndClear());

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testDynamicArrayMasterGrowsOnRecalc)
{
    // A matrix master flagged dynamic grows its declared range on recalc
    // to match the actual result, even when the top-level call is not in
    // HasDynamicArrayFunction. TRANSPOSE is one such call.

    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->SetValue(ScAddress(1, 0, 0), 10.0);
    m_pDoc->SetValue(ScAddress(1, 1, 0), 20.0);
    m_pDoc->SetValue(ScAddress(1, 2, 0), 30.0);
    m_pDoc->SetValue(ScAddress(1, 3, 0), 40.0);

    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);

    // 1x1 static master at A6 with =TRANSPOSE(B1:B4). The flag stays off so
    // the cell does not auto-resize on the first interpret. The test then
    // opts the cell into dynamic-array mode and verifies the resize.
    m_pDoc->InsertMatrixFormula(0, 5, 0, 5, aMark, u"=TRANSPOSE(B1:B4)"_ustr, nullptr,
                                formula::FormulaGrammar::GRAM_DEFAULT);
    m_pDoc->CalcAll();

    ScFormulaCell* pMaster = m_pDoc->GetFormulaCell(ScAddress(0, 5, 0));
    CPPUNIT_ASSERT(pMaster);

    // Without the flag the declared 1x1 range is honoured even though the
    // result is wider.
    SCCOL nDeclCols = 0;
    SCROW nDeclRows = 0;
    pMaster->GetMatColsRows(nDeclCols, nDeclRows);
    CPPUNIT_ASSERT_EQUAL(SCCOL(1), nDeclCols);
    CPPUNIT_ASSERT_EQUAL(SCROW(1), nDeclRows);

    // Opt the cell into dynamic-array mode and recalc. The declared range
    // should now grow to 4x1 and the spilled values should land in B6:D6.
    pMaster->SetDynamicArrayMaster(true);
    pMaster->SetDirty();
    m_pDoc->CalcAll();

    pMaster->GetMatColsRows(nDeclCols, nDeclRows);
    CPPUNIT_ASSERT_EQUAL(SCCOL(4), nDeclCols);
    CPPUNIT_ASSERT_EQUAL(SCROW(1), nDeclRows);
    CPPUNIT_ASSERT_EQUAL(10.0, m_pDoc->GetValue(ScAddress(0, 5, 0)));
    CPPUNIT_ASSERT_EQUAL(20.0, m_pDoc->GetValue(ScAddress(1, 5, 0)));
    CPPUNIT_ASSERT_EQUAL(30.0, m_pDoc->GetValue(ScAddress(2, 5, 0)));
    CPPUNIT_ASSERT_EQUAL(40.0, m_pDoc->GetValue(ScAddress(3, 5, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testDynamicArrayMasterFlagDrivesRangeReferenceResize)
{
    // A bare multi-cell range reference at the top grows the declared
    // range on recalc when the cell carries the dynamic-array flag.

    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->SetValue(ScAddress(1, 0, 0), 10.0);
    m_pDoc->SetValue(ScAddress(1, 1, 0), 20.0);
    m_pDoc->SetValue(ScAddress(1, 2, 0), 30.0);
    m_pDoc->SetValue(ScAddress(1, 3, 0), 40.0);

    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);

    // 1x1 static master at A6 with =B1:B4. The flag stays off so the cell
    // does not auto-resize on the first interpret. The test then opts the
    // cell into dynamic-array mode and verifies the resize.
    m_pDoc->InsertMatrixFormula(0, 5, 0, 5, aMark, u"=B1:B4"_ustr, nullptr,
                                formula::FormulaGrammar::GRAM_DEFAULT);
    m_pDoc->CalcAll();

    ScFormulaCell* pMaster = m_pDoc->GetFormulaCell(ScAddress(0, 5, 0));
    CPPUNIT_ASSERT(pMaster);

    SCCOL nDeclCols = 0;
    SCROW nDeclRows = 0;
    pMaster->GetMatColsRows(nDeclCols, nDeclRows);
    CPPUNIT_ASSERT_EQUAL(SCCOL(1), nDeclCols);
    CPPUNIT_ASSERT_EQUAL(SCROW(1), nDeclRows);

    pMaster->SetDynamicArrayMaster(true);
    pMaster->SetDirty();
    m_pDoc->CalcAll();

    pMaster->GetMatColsRows(nDeclCols, nDeclRows);
    CPPUNIT_ASSERT_EQUAL(SCCOL(1), nDeclCols);
    CPPUNIT_ASSERT_EQUAL(SCROW(4), nDeclRows);
    CPPUNIT_ASSERT_EQUAL(10.0, m_pDoc->GetValue(ScAddress(0, 5, 0)));
    CPPUNIT_ASSERT_EQUAL(20.0, m_pDoc->GetValue(ScAddress(0, 6, 0)));
    CPPUNIT_ASSERT_EQUAL(30.0, m_pDoc->GetValue(ScAddress(0, 7, 0)));
    CPPUNIT_ASSERT_EQUAL(40.0, m_pDoc->GetValue(ScAddress(0, 8, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testDynamicArrayResizeDuringCopyToClip)
{
    // A dynamic-array resize queued during CopyToClip must run after the clipboard clone is made.

    m_pDoc->SetAutoCalc(false);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->SetValue(ScAddress(1, 0, 0), 10.0);
    m_pDoc->SetValue(ScAddress(1, 1, 0), 20.0);
    m_pDoc->SetValue(ScAddress(1, 2, 0), 30.0);
    m_pDoc->SetValue(ScAddress(1, 3, 0), 40.0);

    // 1x1 master whose actual result wants 1x4, so Interpret will queue an expand.
    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);
    m_pDoc->InsertMatrixFormula(0, 0, 0, 0, aMark, u"=UNIQUE(B1:B4)"_ustr, nullptr,
                                formula::FormulaGrammar::GRAM_DEFAULT,
                                /*bDynamicArrayMaster=*/true);

    ScFormulaCell* pMaster = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pMaster);
    CPPUNIT_ASSERT(pMaster->GetDirty());
    SCCOL nDeclCols = 0;
    SCROW nDeclRows = 0;
    pMaster->GetMatColsRows(nDeclCols, nDeclRows);
    CPPUNIT_ASSERT_EQUAL(SCCOL(1), nDeclCols);
    CPPUNIT_ASSERT_EQUAL(SCROW(1), nDeclRows);

    // AutoCalc on so the handler's Interpret call actually runs.
    m_pDoc->SetAutoCalc(true);

    ScDocument aClipDoc(SCDOCMODE_CLIP);
    ScRange aRange(0, 0, 0, 0, 0, 0);
    ScClipParam aClipParam(aRange, false);
    m_pDoc->CopyToClip(aClipParam, &aClipDoc, &aMark, false, false);

    // Clipboard reflects the 1x1 visible at copy time, not the post-resize 1x4.
    ScFormulaCell* pClipMaster = aClipDoc.GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pClipMaster);
    SCCOL nClipCols = 0;
    SCROW nClipRows = 0;
    pClipMaster->GetMatColsRows(nClipCols, nClipRows);
    CPPUNIT_ASSERT_EQUAL(SCCOL(1), nClipCols);
    CPPUNIT_ASSERT_EQUAL(SCROW(1), nClipRows);

    // The deferred expand should have run by now, so the source is 1x4.
    pMaster->GetMatColsRows(nDeclCols, nDeclRows);
    CPPUNIT_ASSERT_EQUAL(SCCOL(1), nDeclCols);
    CPPUNIT_ASSERT_EQUAL(SCROW(4), nDeclRows);
    CPPUNIT_ASSERT_EQUAL(10.0, m_pDoc->GetValue(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(20.0, m_pDoc->GetValue(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(30.0, m_pDoc->GetValue(ScAddress(0, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(40.0, m_pDoc->GetValue(ScAddress(0, 3, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testDynamicArrayResizeDuringCopyStaticToDocument)
{
    // A dynamic-array resize must not run mid-walk. The hand-rolled loop tracks rows itself and drifts.

    m_pDoc->SetAutoCalc(false);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->SetValue(ScAddress(1, 0, 0), 10.0);
    m_pDoc->SetValue(ScAddress(1, 1, 0), 20.0);
    m_pDoc->SetValue(ScAddress(1, 2, 0), 30.0);
    m_pDoc->SetValue(ScAddress(1, 3, 0), 40.0);

    // 1x1 master whose actual result wants 1x4.
    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);
    m_pDoc->InsertMatrixFormula(0, 0, 0, 0, aMark, u"=UNIQUE(B1:B4)"_ustr, nullptr,
                                formula::FormulaGrammar::GRAM_DEFAULT, true);

    // Static cell past the spill range. Iterator drift would misplace it.
    m_pDoc->SetValue(ScAddress(0, 5, 0), 999.0);

    m_pDoc->SetAutoCalc(true);

    ScDocShellRef xDestSh
        = new ScDocShell(SfxModelFlags::EMBEDDED_OBJECT | SfxModelFlags::DISABLE_EMBEDDED_SCRIPTS
                         | SfxModelFlags::DISABLE_DOCUMENT_RECOVERY);
    xDestSh->DoInitUnitTest();
    ScDocument* pDestDoc = &xDestSh->GetDocument();
    pDestDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->CopyStaticToDocument(ScRange(0, 0, 0, 0, 5, 0), 0, *pDestDoc);

    // A6 in src must reach A6 in dest, not a row the iterator drifted onto.
    CPPUNIT_ASSERT_EQUAL(999.0, pDestDoc->GetValue(ScAddress(0, 5, 0)));

    pDestDoc->DeleteTab(0);
    xDestSh->DoClose();
    xDestSh.clear();
    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testDynamicArrayResizeDuringCopyUpdated)
{
    // CopyUpdated reuses CopyToClipHandler, so it shares the same mid-walk-resize hazard.

    m_pDoc->SetAutoCalc(false);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->SetValue(ScAddress(1, 0, 0), 10.0);
    m_pDoc->SetValue(ScAddress(1, 1, 0), 20.0);
    m_pDoc->SetValue(ScAddress(1, 2, 0), 30.0);
    m_pDoc->SetValue(ScAddress(1, 3, 0), 40.0);

    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);
    m_pDoc->InsertMatrixFormula(0, 0, 0, 0, aMark, u"=UNIQUE(B1:B4)"_ustr, nullptr,
                                formula::FormulaGrammar::GRAM_DEFAULT, true);

    ScFormulaCell* pMaster = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pMaster);
    CPPUNIT_ASSERT(pMaster->GetDirty());

    m_pDoc->SetAutoCalc(true);

    // Position doc selects A1. Dest doc collects clones.
    ScDocument aPosDoc(SCDOCMODE_UNDO);
    aPosDoc.InitUndo(*m_pDoc, 0, 0, true, true);
    aPosDoc.SetValue(ScAddress(0, 0, 0), 1.0);

    ScDocument aDestDoc(SCDOCMODE_UNDO);
    aDestDoc.InitUndo(*m_pDoc, 0, 0, false, false);
    aDestDoc.AddUndoTab(0, 0);

    m_pDoc->CopyUpdated(&aPosDoc, &aDestDoc);

    // Dest clone reflects the pre-resize 1x1, not the post-resize 1x4.
    ScFormulaCell* pDestMaster = aDestDoc.GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pDestMaster);
    SCCOL nClipCols = 0;
    SCROW nClipRows = 0;
    pDestMaster->GetMatColsRows(nClipCols, nClipRows);
    CPPUNIT_ASSERT_EQUAL(SCCOL(1), nClipCols);
    CPPUNIT_ASSERT_EQUAL(SCROW(1), nClipRows);

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testEnterMatrixUndoRedoKeepsDynamicFlag)
{
    // Entering a dynamic-array master through EnterMatrix, undoing,
    // and redoing must restore the dynamic-array flag on the redone
    // cell.

    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->SetValue(ScAddress(1, 0, 0), 10.0);
    m_pDoc->SetValue(ScAddress(1, 1, 0), 20.0);
    m_pDoc->SetValue(ScAddress(1, 2, 0), 30.0);
    m_pDoc->SetValue(ScAddress(1, 3, 0), 40.0);

    ScDocFunc& rFunc = m_xDocShell->GetDocFunc();
    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);

    rFunc.EnterMatrix(ScRange(ScAddress(0, 0, 0)), &aMark, nullptr, u"=UNIQUE(B1:B4)"_ustr, true,
                      false, OUString(), formula::FormulaGrammar::GRAM_DEFAULT,
                      /*bDynamicArrayMaster*/ true);

    ScFormulaCell* pCell = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pCell);
    CPPUNIT_ASSERT(pCell->IsDynamicArrayMaster());

    SfxUndoManager* pUndoManager = m_pDoc->GetUndoManager();
    CPPUNIT_ASSERT(pUndoManager);

    pUndoManager->Undo();
    CPPUNIT_ASSERT(!m_pDoc->GetFormulaCell(ScAddress(0, 0, 0)));

    pUndoManager->Redo();

    pCell = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pCell);
    CPPUNIT_ASSERT(pCell->IsDynamicArrayMaster());

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testUnknownNameRoundTrip)
{
    // An unknown name evaluates to a name error and its text survives in the
    // stored formula expression.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    ScAddress aPosition(0, 0, 0);
    m_pDoc->SetString(aPosition, u"=ZZUNKNOWNZZ"_ustr);

    CPPUNIT_ASSERT_EQUAL(u"#NAME?"_ustr, m_pDoc->GetString(aPosition));

    // Casing of the round-tripped name is not guaranteed, so match without
    // regard to case.
    OUString aFormula = m_pDoc->GetFormula(0, 0, 0);
    CPPUNIT_ASSERT(!aFormula.isEmpty());
    CPPUNIT_ASSERT_MESSAGE(aFormula.toUtf8().getStr(),
                           aFormula.equalsIgnoreAsciiCase(u"=ZZUNKNOWNZZ"));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testCopyCellDropsAutoDynamicEligibility)
{
    // A clone (paste, fill, transpose) drops the auto-promotion
    // eligibility, even at a destination position that would
    // otherwise promote.

    m_pDoc->SetAutoCalc(false);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->SetValue(ScAddress(0, 0, 0), 10.0);
    m_pDoc->SetValue(ScAddress(0, 1, 0), 20.0);
    m_pDoc->SetValue(ScAddress(0, 2, 0), 30.0);
    m_pDoc->SetValue(ScAddress(0, 3, 0), 40.0);

    ScAddress aSourcePos(2, 0, 0);
    ScCompiler aComp(*m_pDoc, aSourcePos, m_pDoc->GetGrammar(), false, false);
    std::unique_ptr<ScTokenArray> pCode = aComp.CompileString(u"=UNIQUE(A1:A4)"_ustr);
    auto pSource = new ScFormulaCell(*m_pDoc, aSourcePos, std::move(pCode));
    pSource->SetAutoDynamicArrayEligible(true);
    m_pDoc->SetFormulaCell(aSourcePos, pSource);

    ScAddress aCopyPos(3, 0, 0);
    auto pCopy = new ScFormulaCell(*pSource, *m_pDoc, aCopyPos);
    m_pDoc->SetFormulaCell(aCopyPos, pCopy);

    m_pDoc->SetAutoCalc(true);
    m_pDoc->CalcAll();

    CPPUNIT_ASSERT(pSource->IsDynamicArrayMaster());
    CPPUNIT_ASSERT(!pCopy->IsDynamicArrayMaster());
    CPPUNIT_ASSERT_EQUAL(ScMatrixMode::NONE, pCopy->GetMatrixFlag());

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncLetWithOdffParameters)
{
    // A LET whose bound parameters use the ODFF _xlpm. prefix evaluates to the
    // right value. The prefix starts with an underscore, which keeps the name
    // from looking like an ordinary name to the compiler, so the bound
    // parameters have to be resolved even in that case.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    ScAddress aPosition(0, 0, 0);
    m_pDoc->SetFormula(aPosition,
                       u"=COM.MICROSOFT.LET("
                       "_xlpm.first;5;"
                       "_xlpm.second;SUM(_xlpm.first;5);"
                       "_xlpm.third;SUM(_xlpm.second;5);"
                       "SUM(_xlpm.second;_xlpm.third))"_ustr,
                       formula::FormulaGrammar::GRAM_ODFF);

    CPPUNIT_ASSERT_EQUAL(25.0, m_pDoc->GetValue(aPosition));
    CPPUNIT_ASSERT_EQUAL(u"25"_ustr, m_pDoc->GetString(aPosition));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncLetNameShadowing)
{
    // A name bound inside a LET subformula hides an outer LET name of the same
    // spelling, so the inner formula computes with its own binding.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    // The LAMBDA parameter x hides the LET name x, so f(7) is 7*3.
    ScAddress aPos(0, 0, 0);
    m_pDoc->SetString(aPos, u"=LET(x;5;f;LAMBDA(x;x*3);f(7))"_ustr);
    CPPUNIT_ASSERT_EQUAL(21.0, m_pDoc->GetValue(aPos));

    // A parameter of another spelling computes the same value.
    aPos.IncRow();
    m_pDoc->SetString(aPos, u"=LET(x;5;f;LAMBDA(z;z*3);f(7))"_ustr);
    CPPUNIT_ASSERT_EQUAL(21.0, m_pDoc->GetValue(aPos));

    // A LET name that no parameter rebinds stays visible in the lambda body.
    aPos.IncRow();
    m_pDoc->SetString(aPos, u"=LET(x;5;f;LAMBDA(z;z*3+x);f(7))"_ustr);
    CPPUNIT_ASSERT_EQUAL(26.0, m_pDoc->GetValue(aPos));

    // A nested LET rebinding x in its first binding: the inner result uses the
    // inner x, the rest of the outer formula still the outer one.
    aPos.IncRow();
    m_pDoc->SetString(aPos, u"=LET(x;5;LET(x;7;x*2)+x)"_ustr);
    CPPUNIT_ASSERT_EQUAL(19.0, m_pDoc->GetValue(aPos));

    // The same with the rebinding in the second binding of the inner LET.
    aPos.IncRow();
    m_pDoc->SetString(aPos, u"=LET(x;5;LET(y;1;x;7;x*2)+x)"_ustr);
    CPPUNIT_ASSERT_EQUAL(19.0, m_pDoc->GetValue(aPos));

    // The value expression of the rebinding sees the outer x.
    aPos.IncRow();
    m_pDoc->SetString(aPos, u"=LET(x;5;LET(y;1;x;x+2;x*9)+x)"_ustr);
    CPPUNIT_ASSERT_EQUAL(68.0, m_pDoc->GetValue(aPos));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testCallBuiltInThroughCallable)
{
    // A built-in function used as a value and then called gets routed through
    // the call operator. It returns the same result as calling the built-in
    // directly.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    // Parenthesizing SUM turns it into a callable, and the following argument
    // list calls it.
    ScAddress aPos(0, 0, 0);
    m_pDoc->SetString(aPos, u"=(SUM)(1;2;3)"_ustr);
    CPPUNIT_ASSERT_EQUAL(6.0, m_pDoc->GetValue(aPos));

    // Binding a built-in to a LET parameter and calling that parameter takes
    // the same call path.
    aPos.IncRow();
    m_pDoc->SetString(aPos, u"=LET(f;SUM;f(1;2;3))"_ustr);
    CPPUNIT_ASSERT_EQUAL(6.0, m_pDoc->GetValue(aPos));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testCallBuiltInZeroAndOneArg)
{
    // A built-in called through the call operator returns the same value with
    // no arguments and with one argument as the built-in does on its own.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    // PI takes no arguments, so the empty list calls it with nothing.
    ScAddress aPos(0, 0, 0);
    m_pDoc->SetString(aPos, u"=(PI)()"_ustr);
    CPPUNIT_ASSERT_EQUAL(M_PI, m_pDoc->GetValue(aPos));

    // ABS takes one argument.
    aPos.IncRow();
    m_pDoc->SetString(aPos, u"=(ABS)(-5)"_ustr);
    CPPUNIT_ASSERT_EQUAL(5.0, m_pDoc->GetValue(aPos));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testCallBuiltInChosenByFunction)
{
    // A built-in picked by IF and then called through an open paren that
    // follows the closing paren of IF returns the chosen built-in's value.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    // A true condition makes IF yield SUM.
    ScAddress aPos(0, 0, 0);
    m_pDoc->SetString(aPos, u"=IF(TRUE();SUM;MAX)(1;2;3)"_ustr);
    CPPUNIT_ASSERT_EQUAL(6.0, m_pDoc->GetValue(aPos));

    // A false condition makes IF yield MAX.
    aPos.IncRow();
    m_pDoc->SetString(aPos, u"=IF(FALSE();SUM;MAX)(1;2;3)"_ustr);
    CPPUNIT_ASSERT_EQUAL(3.0, m_pDoc->GetValue(aPos));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testCallableCallAsCallableArgument)
{
    // A call through the call operator used as an argument to another such call
    // evaluates inner first and feeds its value to the outer call.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    ScAddress aPos(0, 0, 0);
    m_pDoc->SetString(aPos, u"=(SUM)((MAX)(1;2);3)"_ustr);
    CPPUNIT_ASSERT_EQUAL(5.0, m_pDoc->GetValue(aPos));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testCallableWhereNumberExpected)
{
    // A callable handed to an operator that expects a number resolves to an
    // illegal parameter error.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    ScAddress aPos(0, 0, 0);
    m_pDoc->SetString(aPos, u"=(SUM)+1"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"Err:504"_ustr, m_pDoc->GetString(aPos));

    aPos.IncRow();
    m_pDoc->SetString(aPos, u"=SUM+1"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"Err:504"_ustr, m_pDoc->GetString(aPos));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testAtFormulaIgnoresDynamicArrayMasterFlag)
{
    // An @-prefixed formula opts out of dynamic-array spilling.
    // SetDynamicArrayMaster ignores a request to enable the flag on
    // such a cell, so an OOXML cm="1" arriving on an @-cell does not
    // turn into a #SPILL! at interpret time.

    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->SetValue(ScAddress(0, 0, 0), 1.0);
    m_pDoc->SetValue(ScAddress(0, 1, 0), 2.0);
    m_pDoc->SetValue(ScAddress(0, 2, 0), 3.0);

    m_pDoc->SetFormula(ScAddress(1, 0, 0), u"=@(A1:A3+0)"_ustr,
                       formula::FormulaGrammar::GRAM_NATIVE);
    ScFormulaCell* pCell = m_pDoc->GetFormulaCell(ScAddress(1, 0, 0));
    CPPUNIT_ASSERT(pCell);

    pCell->SetDynamicArrayMaster(true);
    CPPUNIT_ASSERT(!pCell->IsDynamicArrayMaster());
    CPPUNIT_ASSERT_EQUAL(1.0, m_pDoc->GetValue(ScAddress(1, 0, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testMatrixConcatRendersBooleansAsTrueFalse)
{
    // A boolean value pulled into a string context renders as the
    // string "TRUE" or "FALSE", not "1" or "0". The plain non-matrix
    // concatenation already does this; the matrix paths through
    // ScMatrixImpl::GetString and ScMatrixImpl::MatConcat are the
    // ones the fix in this commit covers.

    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    // Plain scalar concatenation. Already works, kept here so a
    // regression in this baseline path shows up too.
    m_pDoc->SetString(ScAddress(0, 0, 0), u"=TRUE&\"!\""_ustr);
    m_pDoc->SetString(ScAddress(0, 1, 0), u"=FALSE&\"!\""_ustr);
    CPPUNIT_ASSERT_EQUAL(u"TRUE!"_ustr, m_pDoc->GetString(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"FALSE!"_ustr, m_pDoc->GetString(ScAddress(0, 1, 0)));

    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);

    // Matrix concatenated with a scalar string -> ScMatrixImpl::GetString.
    m_pDoc->InsertMatrixFormula(1, 0, 1, 1, aMark, u"={TRUE|FALSE}&\"!\""_ustr);
    CPPUNIT_ASSERT_EQUAL(u"TRUE!"_ustr, m_pDoc->GetString(ScAddress(1, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"FALSE!"_ustr, m_pDoc->GetString(ScAddress(1, 1, 0)));

    // Matrix concatenated with another matrix -> ScMatrixImpl::MatConcat.
    m_pDoc->InsertMatrixFormula(2, 0, 2, 1, aMark, u"={TRUE|FALSE}&{\"a\"|\"b\"}"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"TRUEa"_ustr, m_pDoc->GetString(ScAddress(2, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"FALSEb"_ustr, m_pDoc->GetString(ScAddress(2, 1, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testAutoSpillFromChooseAndLet)
{
    // A UI-typed CHOOSE or LET whose result is a multi-cell array
    // auto-promotes the cell to a dynamic-array master and spills
    // the result. CHOOSE inspects each alternative slice and reports
    // array if any one of them produces an array. LET recurses into
    // the body slice.

    m_pDoc->SetAutoCalc(false);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->SetValue(ScAddress(0, 0, 0), 1.0);
    m_pDoc->SetValue(ScAddress(0, 1, 0), 2.0);
    m_pDoc->SetValue(ScAddress(0, 2, 0), 3.0);
    m_pDoc->SetValue(ScAddress(1, 0, 0), 10.0);
    m_pDoc->SetValue(ScAddress(1, 1, 0), 20.0);
    m_pDoc->SetValue(ScAddress(1, 2, 0), 30.0);

    // CHOOSE(2; A1:A3; B1:B3) picks B1:B3, a 3x1 column array. The
    // cell at D1 spills into D1:D3 with 10, 20 and 30.
    ScAddress aChoosePos(3, 0, 0);
    ScCompiler aChooseComp(*m_pDoc, aChoosePos, m_pDoc->GetGrammar(), false, false);
    std::unique_ptr<ScTokenArray> pChooseCode
        = aChooseComp.CompileString(u"=CHOOSE(2; A1:A3; B1:B3)"_ustr);
    auto pChooseCell = new ScFormulaCell(*m_pDoc, aChoosePos, std::move(pChooseCode));
    pChooseCell->SetAutoDynamicArrayEligible(true);
    m_pDoc->SetFormulaCell(aChoosePos, pChooseCell);

    // LET(x; A1:A3; x*2) binds x to A1:A3 and doubles it. The cell
    // at E1 spills into E1:E3 with 2, 4 and 6.
    ScAddress aLetPos(4, 0, 0);
    ScCompiler aLetComp(*m_pDoc, aLetPos, m_pDoc->GetGrammar(), false, false);
    std::unique_ptr<ScTokenArray> pLetCode = aLetComp.CompileString(u"=LET(x; A1:A3; x*2)"_ustr);
    auto pLetCell = new ScFormulaCell(*m_pDoc, aLetPos, std::move(pLetCode));
    pLetCell->SetAutoDynamicArrayEligible(true);
    m_pDoc->SetFormulaCell(aLetPos, pLetCell);

    m_pDoc->SetAutoCalc(true);
    m_pDoc->CalcAll();

    CPPUNIT_ASSERT_MESSAGE("CHOOSE with a range branch should auto-spill",
                           pChooseCell->IsDynamicArrayMaster());
    CPPUNIT_ASSERT_EQUAL(10.0, m_pDoc->GetValue(ScAddress(3, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(20.0, m_pDoc->GetValue(ScAddress(3, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(30.0, m_pDoc->GetValue(ScAddress(3, 2, 0)));

    CPPUNIT_ASSERT_MESSAGE("LET binding a range should auto-spill",
                           pLetCell->IsDynamicArrayMaster());
    CPPUNIT_ASSERT_EQUAL(2.0, m_pDoc->GetValue(ScAddress(4, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(4.0, m_pDoc->GetValue(ScAddress(4, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(6.0, m_pDoc->GetValue(ScAddress(4, 2, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testDynamicArrayIsFormula)
{
    // ISFORMULA is true for the master of a dynamic-array spill and
    // false for the cells it spilled into, even though the spilled
    // data came from formulas. The same input entered as a classic
    // array formula keeps every cell a formula.
    m_pDoc->SetAutoCalc(false);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->SetString(ScAddress(1, 0, 0), u"=1+10"_ustr);
    m_pDoc->SetString(ScAddress(1, 1, 0), u"=1+20"_ustr);
    m_pDoc->SetString(ScAddress(1, 2, 0), u"=1+30"_ustr);

    // A1 spills =B1:B3 into A1:A3 as a dynamic-array master.
    ScAddress aPos(0, 0, 0);
    ScCompiler aComp(*m_pDoc, aPos, m_pDoc->GetGrammar(), false, false);
    std::unique_ptr<ScTokenArray> pCode = aComp.CompileString(u"=B1:B3"_ustr);
    auto pCell = new ScFormulaCell(*m_pDoc, aPos, std::move(pCode));
    pCell->SetAutoDynamicArrayEligible(true);
    m_pDoc->SetFormulaCell(aPos, pCell);
    m_pDoc->SetAutoCalc(true);
    m_pDoc->CalcAll();
    CPPUNIT_ASSERT(pCell->IsDynamicArrayMaster());

    // A source cell is a real formula, but the cells the master
    // spilled into are not.
    m_pDoc->SetString(ScAddress(6, 0, 0), u"=ISFORMULA(B1)"_ustr);
    CPPUNIT_ASSERT_EQUAL(1.0, m_pDoc->GetValue(ScAddress(6, 0, 0)));

    m_pDoc->SetString(ScAddress(4, 0, 0), u"=ISFORMULA(A1)"_ustr);
    m_pDoc->SetString(ScAddress(4, 1, 0), u"=ISFORMULA(A2)"_ustr);
    m_pDoc->SetString(ScAddress(4, 2, 0), u"=ISFORMULA(A3)"_ustr);
    CPPUNIT_ASSERT_EQUAL(1.0, m_pDoc->GetValue(ScAddress(4, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(0.0, m_pDoc->GetValue(ScAddress(4, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(0.0, m_pDoc->GetValue(ScAddress(4, 2, 0)));

    // The range form agrees cell by cell: ISFORMULA over A1:A3 gives
    // true, false, false across H1:H3.
    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);
    m_pDoc->InsertMatrixFormula(7, 0, 7, 2, aMark, u"=ISFORMULA(A1:A3)"_ustr);
    CPPUNIT_ASSERT_EQUAL(1.0, m_pDoc->GetValue(ScAddress(7, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(0.0, m_pDoc->GetValue(ScAddress(7, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(0.0, m_pDoc->GetValue(ScAddress(7, 2, 0)));

    // The same =B1:B3 entered as a classic array formula at D1:D3
    // keeps every cell a formula.
    m_pDoc->InsertMatrixFormula(3, 0, 3, 2, aMark, u"=B1:B3"_ustr);
    m_pDoc->SetString(ScAddress(5, 0, 0), u"=ISFORMULA(D1)"_ustr);
    m_pDoc->SetString(ScAddress(5, 1, 0), u"=ISFORMULA(D2)"_ustr);
    m_pDoc->SetString(ScAddress(5, 2, 0), u"=ISFORMULA(D3)"_ustr);
    CPPUNIT_ASSERT_EQUAL(1.0, m_pDoc->GetValue(ScAddress(5, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(1.0, m_pDoc->GetValue(ScAddress(5, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(1.0, m_pDoc->GetValue(ScAddress(5, 2, 0)));

    m_pDoc->DeleteTab(0);
}

namespace
{
// Sets the native formula separators while the object lives, and puts
// the previous separators back when it is destroyed.
class FormulaSeparatorsSwitch
{
    OUString maPreviousSeparator;
    OUString maPreviousColumnSeparator;
    OUString maPreviousRowSeparator;

public:
    FormulaSeparatorsSwitch(const OUString& rSeparator, const OUString& rColumnSeparator,
                            const OUString& rRowSeparator)
        : maPreviousSeparator(ScCompiler::GetNativeSymbol(ocSep))
        , maPreviousColumnSeparator(ScCompiler::GetNativeSymbol(ocArrayColSep))
        , maPreviousRowSeparator(ScCompiler::GetNativeSymbol(ocArrayRowSep))
    {
        ScCompiler::UpdateSeparatorsNative(rSeparator, rColumnSeparator, rRowSeparator);
    }

    ~FormulaSeparatorsSwitch()
    {
        ScCompiler::UpdateSeparatorsNative(maPreviousSeparator, maPreviousColumnSeparator,
                                           maPreviousRowSeparator);
    }
};
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncARRAYTOTEXTBooleanLocale)
{
    // A boolean lists as TRUE or FALSE in the current locale, so under a
    // German locale ARRAYTOTEXT writes WAHR and FALSCH.
    SvtSysLocaleOptions aLocaleOptions;
    const OUString aPreviousLocale = aLocaleOptions.GetLanguageTag().getBcp47();
    aLocaleOptions.SetLocaleConfigString(u"de-DE"_ustr);
    aLocaleOptions.Commit();
    comphelper::ScopeGuard aLocaleGuard([&aLocaleOptions, &aPreviousLocale] {
        aLocaleOptions.SetLocaleConfigString(aPreviousLocale);
        aLocaleOptions.Commit();
    });
    FormulaSeparatorsSwitch aSeparatorsSwitch(u";"_ustr, u"."_ustr, u";"_ustr);

    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    // Two boolean source cells.
    m_pDoc->SetString(ScAddress(0, 0, 0), u"=TRUE()"_ustr);
    m_pDoc->SetString(ScAddress(0, 1, 0), u"=FALSE()"_ustr);

    // A single boolean lists in the locale's words.
    m_pDoc->SetString(ScAddress(1, 0, 0), u"=ARRAYTOTEXT(A1)"_ustr);
    m_pDoc->SetString(ScAddress(1, 1, 0), u"=ARRAYTOTEXT(A2)"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"WAHR"_ustr, m_pDoc->GetString(ScAddress(1, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"FALSCH"_ustr, m_pDoc->GetString(ScAddress(1, 1, 0)));

    // A range lists each boolean, joined in row order with "; ".
    m_pDoc->SetString(ScAddress(1, 2, 0), u"=ARRAYTOTEXT(A1:A2)"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"WAHR; FALSCH"_ustr, m_pDoc->GetString(ScAddress(1, 2, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncARRAYTOTEXTFormulaSeparators)
{
    // Under a German locale the decimal separator is a comma. ARRAYTOTEXT
    // separates the values with the formula separators, here the German
    // defaults: ";" between function arguments, "." between array columns
    // and ";" between array rows.
    SvtSysLocaleOptions aLocaleOptions;
    const OUString aPreviousLocale = aLocaleOptions.GetLanguageTag().getBcp47();
    aLocaleOptions.SetLocaleConfigString(u"de-DE"_ustr);
    aLocaleOptions.Commit();
    comphelper::ScopeGuard aLocaleGuard([&aLocaleOptions, &aPreviousLocale] {
        aLocaleOptions.SetLocaleConfigString(aPreviousLocale);
        aLocaleOptions.Commit();
    });
    FormulaSeparatorsSwitch aSeparatorsSwitch(u";"_ustr, u"."_ustr, u";"_ustr);

    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    // A1:B2 holds a decimal number, a text, an integer and a boolean.
    m_pDoc->SetValue(ScAddress(0, 0, 0), 1.5);
    m_pDoc->SetString(ScAddress(1, 0, 0), u"x"_ustr);
    m_pDoc->SetValue(ScAddress(0, 1, 0), 2.0);
    m_pDoc->SetString(ScAddress(1, 1, 0), u"=TRUE()"_ustr);

    // The concise format joins the values in row order with the function
    // separator and a space.
    m_pDoc->SetString(ScAddress(3, 0, 0), u"=ARRAYTOTEXT(A1:B2)"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"1,5; x; 2; WAHR"_ustr, m_pDoc->GetString(ScAddress(3, 0, 0)));

    // The strict format writes an array constant with the array column and
    // row separators.
    m_pDoc->SetString(ScAddress(3, 1, 0), u"=ARRAYTOTEXT(A1:B2;1)"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"{1,5.\"x\";2.WAHR}"_ustr, m_pDoc->GetString(ScAddress(3, 1, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncARRAYTOTEXTErrorInOneCellRange)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    FormulaSeparatorsSwitch aSeparatorsSwitch(u";"_ustr, u","_ustr, u";"_ustr);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    // A1 holds an error and B1 a number.
    m_pDoc->SetString(ScAddress(0, 0, 0), u"=1/0"_ustr);
    m_pDoc->SetValue(ScAddress(1, 0, 0), 2.0);

    // A range of one cell is a single value, like a reference to that cell, so its error is
    // the result.
    m_pDoc->SetString(ScAddress(2, 0, 0), u"=ARRAYTOTEXT(A1:A1;1)"_ustr);
    m_pDoc->SetString(ScAddress(2, 1, 0), u"=ARRAYTOTEXT(TRIMRANGE(A1:A5);1)"_ustr);
    CPPUNIT_ASSERT_EQUAL(FormulaError::DivisionByZero, m_pDoc->GetErrCode(ScAddress(2, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(FormulaError::DivisionByZero, m_pDoc->GetErrCode(ScAddress(2, 1, 0)));

    // In a range of several cells the error is written as its text.
    m_pDoc->SetString(ScAddress(2, 2, 0), u"=ARRAYTOTEXT(A1:B1;1)"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"{#DIV/0!,2}"_ustr, m_pDoc->GetString(ScAddress(2, 2, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncEXPANDSingleValue)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    FormulaSeparatorsSwitch aSeparatorsSwitch(u";"_ustr, u","_ustr, u";"_ustr);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    // A number or a text expands like a 1 by 1 array, padded with #N/A or the pad value.
    m_pDoc->SetString(ScAddress(0, 0, 0), u"=ARRAYTOTEXT(EXPAND(1;2;2);1)"_ustr);
    m_pDoc->SetString(ScAddress(0, 1, 0), u"=ARRAYTOTEXT(EXPAND(\"x\";1;3;0);1)"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"{1,#N/A;#N/A,#N/A}"_ustr, m_pDoc->GetString(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"{\"x\",0,0}"_ustr, m_pDoc->GetString(ScAddress(0, 1, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncVALUETOTEXTConvertsInBothFormats)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    // A1:A6 holds a text, a text with a double quote, a number, a boolean, an error and an
    // empty cell.
    m_pDoc->SetString(ScAddress(0, 0, 0), u"apple"_ustr);
    m_pDoc->SetString(ScAddress(0, 1, 0), u"say \"hi\""_ustr);
    m_pDoc->SetValue(ScAddress(0, 2, 0), 1234.01234);
    m_pDoc->SetString(ScAddress(0, 3, 0), u"=TRUE()"_ustr);
    m_pDoc->SetString(ScAddress(0, 4, 0), u"=1/0"_ustr);

    // The concise format gives text as it is.
    m_pDoc->SetString(ScAddress(1, 0, 0), u"=VALUETOTEXT(A1)"_ustr);
    m_pDoc->SetString(ScAddress(1, 1, 0), u"=VALUETOTEXT(A2;0)"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"apple"_ustr, m_pDoc->GetString(ScAddress(1, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"say \"hi\""_ustr, m_pDoc->GetString(ScAddress(1, 1, 0)));

    // The strict format quotes text and doubles each double quote inside it.
    m_pDoc->SetString(ScAddress(2, 0, 0), u"=VALUETOTEXT(A1;1)"_ustr);
    m_pDoc->SetString(ScAddress(2, 1, 0), u"=VALUETOTEXT(A2;1)"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"\"apple\""_ustr, m_pDoc->GetString(ScAddress(2, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"\"say \"\"hi\"\"\""_ustr, m_pDoc->GetString(ScAddress(2, 1, 0)));

    // A number and a boolean read the same in both formats, and the result is text.
    m_pDoc->SetString(ScAddress(1, 2, 0), u"=VALUETOTEXT(A3)"_ustr);
    m_pDoc->SetString(ScAddress(2, 2, 0), u"=VALUETOTEXT(A3;1)"_ustr);
    m_pDoc->SetString(ScAddress(1, 3, 0), u"=VALUETOTEXT(A4)"_ustr);
    m_pDoc->SetString(ScAddress(2, 3, 0), u"=VALUETOTEXT(A4;1)"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"1234.01234"_ustr, m_pDoc->GetString(ScAddress(1, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(u"1234.01234"_ustr, m_pDoc->GetString(ScAddress(2, 2, 0)));
    CPPUNIT_ASSERT(!m_pDoc->HasValueData(ScAddress(1, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(u"TRUE"_ustr, m_pDoc->GetString(ScAddress(1, 3, 0)));
    CPPUNIT_ASSERT_EQUAL(u"TRUE"_ustr, m_pDoc->GetString(ScAddress(2, 3, 0)));

    // An error stays an error, and an empty cell gives empty text.
    m_pDoc->SetString(ScAddress(1, 4, 0), u"=VALUETOTEXT(A5;1)"_ustr);
    m_pDoc->SetString(ScAddress(1, 5, 0), u"=VALUETOTEXT(A6;1)"_ustr);
    CPPUNIT_ASSERT_EQUAL(FormulaError::DivisionByZero, m_pDoc->GetErrCode(ScAddress(1, 4, 0)));
    CPPUNIT_ASSERT_EQUAL(OUString(), m_pDoc->GetString(ScAddress(1, 5, 0)));

    // Values given in the formula convert the same way as cell contents.
    m_pDoc->SetString(ScAddress(3, 0, 0), u"=VALUETOTEXT(\"pear\";1)"_ustr);
    m_pDoc->SetString(ScAddress(3, 1, 0), u"=VALUETOTEXT(FALSE();1)"_ustr);
    m_pDoc->SetString(ScAddress(3, 2, 0), u"=VALUETOTEXT(2.5;1)"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"\"pear\""_ustr, m_pDoc->GetString(ScAddress(3, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"FALSE"_ustr, m_pDoc->GetString(ScAddress(3, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u"2.5"_ustr, m_pDoc->GetString(ScAddress(3, 2, 0)));

    // A format other than 0 or 1 is #VALUE!.
    m_pDoc->SetString(ScAddress(3, 3, 0), u"=VALUETOTEXT(A1;2)"_ustr);
    CPPUNIT_ASSERT_EQUAL(FormulaError::NoValue, m_pDoc->GetErrCode(ScAddress(3, 3, 0)));

    // In an array formula each value of a range converts on its own.
    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);
    m_pDoc->InsertMatrixFormula(4, 0, 4, 2, aMark, u"=VALUETOTEXT(A1:A3;1)"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"\"apple\""_ustr, m_pDoc->GetString(ScAddress(4, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"\"say \"\"hi\"\"\""_ustr, m_pDoc->GetString(ScAddress(4, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u"1234.01234"_ustr, m_pDoc->GetString(ScAddress(4, 2, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncTRIMRANGEDropsBlankEdgeLines)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    // The data sits in B2:D4 of A1:E6. Row 1, rows 5 and 6, column A and column E are blank.
    m_pDoc->SetValue(ScAddress(1, 1, 0), 1.0);
    m_pDoc->SetValue(ScAddress(3, 1, 0), 2.0);
    m_pDoc->SetString(ScAddress(2, 2, 0), u"x"_ustr);
    m_pDoc->SetValue(ScAddress(3, 3, 0), 4.0);

    // By default the blank rows and columns at both ends go.
    m_pDoc->SetString(ScAddress(7, 0, 0), u"=CELL(\"address\";TRIMRANGE(A1:E6))"_ustr);
    m_pDoc->SetString(ScAddress(7, 1, 0), u"=ROWS(TRIMRANGE(A1:E6))"_ustr);
    m_pDoc->SetString(ScAddress(7, 2, 0), u"=COLUMNS(TRIMRANGE(A1:E6))"_ustr);
    m_pDoc->SetString(ScAddress(7, 3, 0), u"=SUM(TRIMRANGE(A1:E6))"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"$B$2"_ustr, m_pDoc->GetString(ScAddress(7, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(3.0, m_pDoc->GetValue(ScAddress(7, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(3.0, m_pDoc->GetValue(ScAddress(7, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(7.0, m_pDoc->GetValue(ScAddress(7, 3, 0)));

    // Trimming only the trailing lines keeps the leading blank row and column.
    m_pDoc->SetString(ScAddress(8, 0, 0), u"=CELL(\"address\";TRIMRANGE(A1:E6;2;2))"_ustr);
    m_pDoc->SetString(ScAddress(8, 1, 0), u"=ROWS(TRIMRANGE(A1:E6;2;2))"_ustr);
    m_pDoc->SetString(ScAddress(8, 2, 0), u"=COLUMNS(TRIMRANGE(A1:E6;2;2))"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"$A$1"_ustr, m_pDoc->GetString(ScAddress(8, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(4.0, m_pDoc->GetValue(ScAddress(8, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(4.0, m_pDoc->GetValue(ScAddress(8, 2, 0)));

    // Trimming only the leading lines keeps the trailing blank rows and column.
    m_pDoc->SetString(ScAddress(9, 0, 0), u"=CELL(\"address\";TRIMRANGE(A1:E6;1;1))"_ustr);
    m_pDoc->SetString(ScAddress(9, 1, 0), u"=ROWS(TRIMRANGE(A1:E6;1;1))"_ustr);
    m_pDoc->SetString(ScAddress(9, 2, 0), u"=COLUMNS(TRIMRANGE(A1:E6;1;1))"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"$B$2"_ustr, m_pDoc->GetString(ScAddress(9, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(5.0, m_pDoc->GetValue(ScAddress(9, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(4.0, m_pDoc->GetValue(ScAddress(9, 2, 0)));

    // Mode 0 leaves that direction alone.
    m_pDoc->SetString(ScAddress(10, 0, 0), u"=ROWS(TRIMRANGE(A1:E6;0;3))"_ustr);
    m_pDoc->SetString(ScAddress(10, 1, 0), u"=COLUMNS(TRIMRANGE(A1:E6;0;3))"_ustr);
    CPPUNIT_ASSERT_EQUAL(6.0, m_pDoc->GetValue(ScAddress(10, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(3.0, m_pDoc->GetValue(ScAddress(10, 1, 0)));

    // A whole column trims down to the rows with data.
    m_pDoc->SetString(ScAddress(11, 0, 0), u"=ROWS(TRIMRANGE(D:D))"_ustr);
    m_pDoc->SetString(ScAddress(11, 1, 0), u"=CELL(\"address\";TRIMRANGE(D:D))"_ustr);
    CPPUNIT_ASSERT_EQUAL(3.0, m_pDoc->GetValue(ScAddress(11, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"$D$2"_ustr, m_pDoc->GetString(ScAddress(11, 1, 0)));

    // A formula with an empty text result is content, so its row stays.
    m_pDoc->SetString(ScAddress(2, 5, 0), u"=\"\""_ustr);
    CPPUNIT_ASSERT_EQUAL(5.0, m_pDoc->GetValue(ScAddress(7, 1, 0)));
    m_pDoc->SetEmptyCell(ScAddress(2, 5, 0));
    CPPUNIT_ASSERT_EQUAL(3.0, m_pDoc->GetValue(ScAddress(7, 1, 0)));

    // A blank range is #REF!. A trim mode outside 0 to 3 or with a fraction is #VALUE!.
    m_pDoc->SetString(ScAddress(12, 0, 0), u"=TRIMRANGE(F1:F6)"_ustr);
    m_pDoc->SetString(ScAddress(12, 1, 0), u"=ROWS(TRIMRANGE(A1:E6;4))"_ustr);
    m_pDoc->SetString(ScAddress(12, 2, 0), u"=ROWS(TRIMRANGE(A1:E6;2.9))"_ustr);
    m_pDoc->SetString(ScAddress(12, 3, 0), u"=ROWS(TRIMRANGE(A1:E6;3;0.5))"_ustr);
    CPPUNIT_ASSERT_EQUAL(FormulaError::NoRef, m_pDoc->GetErrCode(ScAddress(12, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(FormulaError::NoValue, m_pDoc->GetErrCode(ScAddress(12, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(FormulaError::NoValue, m_pDoc->GetErrCode(ScAddress(12, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(FormulaError::NoValue, m_pDoc->GetErrCode(ScAddress(12, 3, 0)));

    // An array trims its empty elements, and an empty text counts as content.
    m_pDoc->SetString(ScAddress(13, 0, 0), u"=ROWS(TRIMRANGE(IF(A1:A6=\"\";\"\";A1:A6)))"_ustr);
    m_pDoc->SetString(ScAddress(13, 1, 0), u"=COLUMNS(TRIMRANGE(CHOOSECOLS(A1:E6;1;2;3;4;5)))"_ustr);
    m_pDoc->SetString(ScAddress(13, 2, 0), u"=ROWS(TRIMRANGE(CHOOSECOLS(A1:E6;1;2;3;4;5)))"_ustr);
    CPPUNIT_ASSERT_EQUAL(6.0, m_pDoc->GetValue(ScAddress(13, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(3.0, m_pDoc->GetValue(ScAddress(13, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(3.0, m_pDoc->GetValue(ScAddress(13, 2, 0)));

    // On its own in a cell the trimmed range spills its values.
    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);
    m_pDoc->InsertMatrixFormula(14, 0, 14, 0, aMark, u"=TRIMRANGE(A1:E6)"_ustr, nullptr,
                                formula::FormulaGrammar::GRAM_DEFAULT,
                                /*bDynamicArrayMaster=*/true);
    ScFormulaCell* pFormulaCell = m_pDoc->GetFormulaCell(ScAddress(14, 0, 0));
    CPPUNIT_ASSERT(pFormulaCell);
    // The formula is computed when its result is first read, and the result spills at the end of
    // that computation.
    CPPUNIT_ASSERT_EQUAL(FormulaError::NONE, pFormulaCell->GetErrCode());
    SCCOL nColumns = 0;
    SCROW nRows = 0;
    pFormulaCell->GetMatColsRows(nColumns, nRows);
    CPPUNIT_ASSERT_EQUAL(SCCOL(3), nColumns);
    CPPUNIT_ASSERT_EQUAL(SCROW(3), nRows);
    CPPUNIT_ASSERT_EQUAL(1.0, m_pDoc->GetValue(ScAddress(14, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"x"_ustr, m_pDoc->GetString(ScAddress(15, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(4.0, m_pDoc->GetValue(ScAddress(16, 2, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testTrimReferenceOperators)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    // The data sits in B2:D4 of A1:E6. Row 1, rows 5 and 6, column A and column E are blank.
    m_pDoc->SetValue(ScAddress(1, 1, 0), 1.0);
    m_pDoc->SetValue(ScAddress(3, 1, 0), 2.0);
    m_pDoc->SetString(ScAddress(2, 2, 0), u"x"_ustr);
    m_pDoc->SetValue(ScAddress(3, 3, 0), 4.0);

    // A dot on both sides of the range operator trims the blank lines at both ends.
    m_pDoc->SetString(ScAddress(7, 0, 0), u"=SUM(A1.:.E6)"_ustr);
    m_pDoc->SetString(ScAddress(7, 1, 0), u"=CELL(\"address\";A1.:.E6)"_ustr);
    m_pDoc->SetString(ScAddress(7, 2, 0), u"=ROWS(A1.:.E6)*10+COLUMNS(A1.:.E6)"_ustr);
    CPPUNIT_ASSERT_EQUAL(7.0, m_pDoc->GetValue(ScAddress(7, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"$B$2"_ustr, m_pDoc->GetString(ScAddress(7, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(33.0, m_pDoc->GetValue(ScAddress(7, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(A1.:.E6)"_ustr, m_pDoc->GetFormula(7, 0, 0));

    // A dot before the range operator trims only the leading lines, a dot after it only the
    // trailing ones.
    m_pDoc->SetString(ScAddress(8, 0, 0), u"=ROWS(A1.:E6)*10+COLUMNS(A1.:E6)"_ustr);
    m_pDoc->SetString(ScAddress(8, 1, 0), u"=ROWS(A1:.E6)*10+COLUMNS(A1:.E6)"_ustr);
    CPPUNIT_ASSERT_EQUAL(54.0, m_pDoc->GetValue(ScAddress(8, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(44.0, m_pDoc->GetValue(ScAddress(8, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=ROWS(A1.:E6)*10+COLUMNS(A1.:E6)"_ustr, m_pDoc->GetFormula(8, 0, 0));
    CPPUNIT_ASSERT_EQUAL(u"=ROWS(A1:.E6)*10+COLUMNS(A1:.E6)"_ustr, m_pDoc->GetFormula(8, 1, 0));

    // Whole columns and whole rows trim down to the lines with data. Row 4 holds only D4.
    m_pDoc->SetString(ScAddress(9, 0, 0), u"=CELL(\"address\";D.:.D)"_ustr);
    m_pDoc->SetString(ScAddress(9, 1, 0), u"=ROWS(D:.D)"_ustr);
    m_pDoc->SetString(ScAddress(9, 2, 0), u"=CELL(\"address\";4.:.4)"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"$D$2"_ustr, m_pDoc->GetString(ScAddress(9, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(4.0, m_pDoc->GetValue(ScAddress(9, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u"$D$4"_ustr, m_pDoc->GetString(ScAddress(9, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=CELL(\"address\";D.:.D)"_ustr, m_pDoc->GetFormula(9, 0, 0));
    CPPUNIT_ASSERT_EQUAL(u"=ROWS(D:.D)"_ustr, m_pDoc->GetFormula(9, 1, 0));
    CPPUNIT_ASSERT_EQUAL(u"=CELL(\"address\";4.:.4)"_ustr, m_pDoc->GetFormula(9, 2, 0));

    // A range with a sheet name keeps the name.
    m_pDoc->SetString(ScAddress(10, 0, 0), u"=SUM($Sheet1.A1.:.E6)"_ustr);
    CPPUNIT_ASSERT_EQUAL(7.0, m_pDoc->GetValue(ScAddress(10, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM($Sheet1.A1.:.E6)"_ustr, m_pDoc->GetFormula(10, 0, 0));

    // The operator also has a function name, and a call to a range reads back as the operator.
    m_pDoc->SetString(ScAddress(11, 0, 0), u"=SUM(TRO_TRAILING(A1:E6))"_ustr);
    CPPUNIT_ASSERT_EQUAL(7.0, m_pDoc->GetValue(ScAddress(11, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(A1:.E6)"_ustr, m_pDoc->GetFormula(11, 0, 0));

    // A blank range is #REF!.
    m_pDoc->SetString(ScAddress(12, 0, 0), u"=SUM(F1.:.F6)"_ustr);
    CPPUNIT_ASSERT_EQUAL(FormulaError::NoRef, m_pDoc->GetErrCode(ScAddress(12, 0, 0)));

    // On its own in a cell the trimmed range spills its values.
    ScMarkData aMark(m_pDoc->GetSheetLimits());
    aMark.SelectOneTable(0);
    m_pDoc->InsertMatrixFormula(14, 0, 14, 0, aMark, u"=A1.:.E6"_ustr, nullptr,
                                formula::FormulaGrammar::GRAM_DEFAULT,
                                /*bDynamicArrayMaster=*/true);
    ScFormulaCell* pFormulaCell = m_pDoc->GetFormulaCell(ScAddress(14, 0, 0));
    CPPUNIT_ASSERT(pFormulaCell);
    CPPUNIT_ASSERT_EQUAL(FormulaError::NONE, pFormulaCell->GetErrCode());
    SCCOL nColumns = 0;
    SCROW nRows = 0;
    pFormulaCell->GetMatColsRows(nColumns, nRows);
    CPPUNIT_ASSERT_EQUAL(SCCOL(3), nColumns);
    CPPUNIT_ASSERT_EQUAL(SCROW(3), nRows);
    CPPUNIT_ASSERT_EQUAL(u"x"_ustr, m_pDoc->GetString(ScAddress(15, 1, 0)));

    {
        // The same operators read and write in the A1 syntax with sheet names before an
        // exclamation mark.
        FormulaGrammarSwitch aFGSwitch(m_pDoc, formula::FormulaGrammar::GRAM_ENGLISH_XL_A1);
        m_pDoc->SetString(ScAddress(13, 0, 0), u"=SUM(Sheet1!A1.:.E6)"_ustr);
        m_pDoc->SetString(ScAddress(13, 1, 0), u"=ROWS(D:.D)"_ustr);
        CPPUNIT_ASSERT_EQUAL(7.0, m_pDoc->GetValue(ScAddress(13, 0, 0)));
        CPPUNIT_ASSERT_EQUAL(4.0, m_pDoc->GetValue(ScAddress(13, 1, 0)));
        CPPUNIT_ASSERT_EQUAL(u"=SUM(Sheet1!A1.:.E6)"_ustr, m_pDoc->GetFormula(13, 0, 0));
        CPPUNIT_ASSERT_EQUAL(u"=ROWS(D:.D)"_ustr, m_pDoc->GetFormula(13, 1, 0));
    }

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFormulaSeparatorsChangedBackForgetReplacedSymbols)
{
    // After the array separators change and change back, the symbols that stood in for them in
    // between are no longer read as separators.
    {
        FormulaSeparatorsSwitch aSeparatorsSwitch(u";"_ustr, u"\\"_ustr, u"`"_ustr);
    }
    ScCompiler aCompiler(*m_pDoc, ScAddress(), FormulaGrammar::GRAM_NATIVE);
    const OpCodeHashMap& rHashMap
        = aCompiler.GetOpCodeMap(css::sheet::FormulaLanguage::NATIVE)->getHashMap();
    CPPUNIT_ASSERT(!rHashMap.contains(u"\\"_ustr));
    CPPUNIT_ASSERT(!rHashMap.contains(u"`"_ustr));
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testCalculationErrorConstant)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    // The #CALC! error can be written in a formula like the other error values, and it is of
    // error type 14.
    m_pDoc->SetString(ScAddress(0, 0, 0), u"=#CALC!"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"#CALC!"_ustr, m_pDoc->GetString(ScAddress(0, 0, 0)));
    m_pDoc->SetString(ScAddress(0, 1, 0), u"=ERROR.TYPE(#CALC!)"_ustr);
    CPPUNIT_ASSERT_EQUAL(14.0, m_pDoc->GetValue(ScAddress(0, 1, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testExternalNameAsArgumentHasNoParameters)
{
    // An add-in name that stands in an argument position rather than being
    // called must compile with a parameter count of zero. When the count kept
    // whatever value the previously built token had left behind, interpreting
    // the formula tried to pop that many arguments off the stack and underflowed
    // it.
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    // MONTHS is a date add-in function. Here it fills the lookup-array position
    // of VLOOKUP, so it is a plain operand and not a call with its own
    // arguments.
    m_pDoc->SetFormula(ScAddress(0, 0, 0),
                       u"=VLOOKUP(MONTH(D8)&\"/\"&YEAR(D8),MONTHS,2)"_ustr,
                       formula::FormulaGrammar::GRAM_OOXML);

    const ScFormulaCell* pCell = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pCell);
    const ScTokenArray* pCode = pCell->GetCode();
    CPPUNIT_ASSERT(pCode);

    const FormulaExternalToken* pExternal = nullptr;
    FormulaToken** ppTokens = pCode->GetCode();
    for (sal_uInt16 nIdx = 0; nIdx < pCode->GetCodeLen(); ++nIdx)
    {
        FormulaToken* pToken = ppTokens[nIdx];
        if (pToken->GetOpCode() == ocExternal && pToken->GetType() == svExternal)
        {
            pExternal = static_cast<const FormulaExternalToken*>(pToken);
            break;
        }
    }
    CPPUNIT_ASSERT_MESSAGE("the add-in name resolves to an external token",
                           pExternal);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), static_cast<sal_Int32>(pExternal->GetByte()));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testUndoDeleteTabRestoresCrossSheetFormula)
{
    // cool#15924: deleting a sheet turns a formula on another sheet that
    // refers to it into a #REF! error. Undoing the delete brought the
    // deleted sheet back, but the #REF! error was left in place on the
    // other sheet instead of the original formula.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true); // turn auto calc on.

    m_pDoc->InsertTab(0, u"Sheet1"_ustr);
    m_pDoc->InsertTab(1, u"Sheet2"_ustr);

    m_pDoc->SetValue(ScAddress(0, 0, 0), 42.0);
    m_pDoc->SetString(ScAddress(0, 0, 1), u"=Sheet1.A1"_ustr);
    CPPUNIT_ASSERT_EQUAL(42.0, m_pDoc->GetValue(ScAddress(0, 0, 1)));

    ScDocFunc& rFunc = m_xDocShell->GetDocFunc();
    CPPUNIT_ASSERT(rFunc.DeleteTable(0, true));

    // The formula is now on the remaining sheet's tab 0 and broken.
    FormulaError nError = m_pDoc->GetErrCode(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT_MESSAGE("Formula should be a #REF! error after the referenced sheet is deleted.",
                           nError != FormulaError::NONE);

    SfxUndoManager* pUndoMgr = m_pDoc->GetUndoManager();
    CPPUNIT_ASSERT(pUndoMgr);
    pUndoMgr->Undo();

    // Without the fix, the formula stayed "=#REF!" and its value stayed an error.
    CPPUNIT_ASSERT_EQUAL(u"=Sheet1.A1"_ustr, m_pDoc->GetFormula(0, 0, 1));
    CPPUNIT_ASSERT_EQUAL(42.0, m_pDoc->GetValue(ScAddress(0, 0, 1)));

    m_pDoc->DeleteTab(1);
    m_pDoc->DeleteTab(0);
}

namespace
{
// Read a token array back as an OOXML formula string, the way an XLSX save does.
OUString printAsOoxml(ScDocument& rDocument, ScTokenArray& rCode, const ScAddress& rPosition)
{
    sc::CompileFormulaContext aContext(rDocument, formula::FormulaGrammar::GRAM_OOXML);
    ScCompiler aCompiler(aContext, rPosition, rCode);
    OUStringBuffer aBuffer;
    aCompiler.CreateStringFromTokenArray(aBuffer);
    return aBuffer.makeStringAndClear();
}

// Add a call whose function name is gone, the shape an xls with an unknown function
// leaves behind.
void addCallWithoutName(ScTokenArray& rCode)
{
    rCode.AddOpCode(ocNoName);
    rCode.AddOpCode(ocOpen);
    ScSingleRefData aReference;
    aReference.InitAddress(ScAddress(0, 0, 0));
    rCode.AddSingleReference(aReference);
    rCode.AddOpCode(ocClose);
}

std::unique_ptr<ScTokenArray> compileInNativeGrammar(ScDocument& rDocument,
                                                     const OUString& rFormula,
                                                     const ScAddress& rPosition)
{
    ScCompiler aCompiler(rDocument, rPosition, formula::FormulaGrammar::GRAM_NATIVE, true, false);
    std::unique_ptr<ScTokenArray> pCode = aCompiler.CompileString(rFormula);
    CPPUNIT_ASSERT(pCode);
    return pCode;
}

// Compile a formula in native grammar down to RPN and return the parse error.
// FormulaError::NONE means the whole formula parsed as one expression.
FormulaError parseErrorInNativeGrammar(ScDocument& rDocument, const OUString& rFormula)
{
    const ScAddress aPosition(1, 0, 0);
    std::unique_ptr<ScTokenArray> pCode = compileInNativeGrammar(rDocument, rFormula, aPosition);
    ScCompiler aCompiler(rDocument, aPosition, *pCode, formula::FormulaGrammar::GRAM_NATIVE);
    aCompiler.CompileTokenArray();
    return pCode->GetCodeError();
}

// Compile a formula in a grammar where a blank is the intersection operator and print it as
// OOXML. Calc A1 uses an exclamation mark for that operator instead.
OUString compileInXlA1SyntaxAndPrintAsOoxml(ScDocument& rDocument, const OUString& rFormula)
{
    const ScAddress aPosition(1, 0, 0);
    ScCompiler aCompiler(rDocument, aPosition, formula::FormulaGrammar::GRAM_ENGLISH_XL_A1,
                         true, false);
    std::unique_ptr<ScTokenArray> pCode = aCompiler.CompileString(rFormula);
    CPPUNIT_ASSERT(pCode);
    ScCompiler aRpnCompiler(rDocument, aPosition, *pCode,
                            formula::FormulaGrammar::GRAM_ENGLISH_XL_A1);
    aRpnCompiler.CompileTokenArray();
    return printAsOoxml(rDocument, *pCode, aPosition);
}

// Compile a formula in native grammar and print it as OOXML.
OUString compileAndPrintAsOoxml(ScDocument& rDocument, const OUString& rFormula)
{
    const ScAddress aPosition(1, 0, 0);
    std::unique_ptr<ScTokenArray> pCode = compileInNativeGrammar(rDocument, rFormula, aPosition);
    return printAsOoxml(rDocument, *pCode, aPosition);
}

// The same, with the @ marker an xls import adds put in first.
OUString resolveAndPrintAsOoxml(ScDocument& rDocument, const OUString& rFormula)
{
    const ScAddress aPosition(1, 0, 0);
    std::unique_ptr<ScTokenArray> pCode = compileInNativeGrammar(rDocument, rFormula, aPosition);
    ScFormulaCell::ResolveImplicitIntersection(*pCode, rDocument, aPosition);
    return printAsOoxml(rDocument, *pCode, aPosition);
}

} // end anonymous namespace

CPPUNIT_TEST_FIXTURE(TestFormula2, testFunctionValueKeepsItsNameThroughOOXML)
{
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    // OOXML writes a function passed as a value with the _xleta. prefix, which takes the place of
    // the _xlfn. prefix of a newer function. A called function keeps its usual name. Reading the
    // OOXML formula back gives the same function.
    const std::vector<std::tuple<OUString, OUString, OpCode>> aFormulas{
        { u"GROUPBY(A1:A4;B1:B4;SUM)"_ustr, u"_xlfn.GROUPBY(A1:A4,B1:B4,_xleta.SUM)"_ustr, ocSum },
        { u"GROUPBY(A1:A4;B1:B4;HSTACK(SUM;PERCENTOF))"_ustr,
          u"_xlfn.GROUPBY(A1:A4,B1:B4,_xlfn.HSTACK(_xleta.SUM,_xleta.PERCENTOF))"_ustr,
          ocPercentOf },
        { u"BYCOL(A1:B4;SORT)"_ustr, u"_xlfn.BYCOL(A1:B4,_xleta.SORT)"_ustr, ocSort },
        { u"PERCENTOF(A1;A1:A4)"_ustr, u"_xlfn.PERCENTOF(A1,A1:A4)"_ustr, ocPercentOf },
    };
    for (const auto& [aNative, aOoxml, eFunction] : aFormulas)
    {
        CPPUNIT_ASSERT_EQUAL(aOoxml, compileAndPrintAsOoxml(*m_pDoc, aNative));

        const ScAddress aPosition(1, 0, 0);
        ScCompiler aCompiler(*m_pDoc, aPosition, formula::FormulaGrammar::GRAM_OOXML);
        std::unique_ptr<ScTokenArray> pCode = aCompiler.CompileString(aOoxml);
        CPPUNIT_ASSERT(pCode);
        CPPUNIT_ASSERT_MESSAGE(aOoxml.toUtf8().getStr(), pCode->HasOpCode(eFunction));
        CPPUNIT_ASSERT_EQUAL(aOoxml, printAsOoxml(*m_pDoc, *pCode, aPosition));
    }

    // A function token written on its own, outside of its formula, is written with its usual
    // name, as nothing tells a call from a value there.
    {
        ScTokenArray aEmptyCode(*m_pDoc);
        ScCompiler aCompiler(*m_pDoc, ScAddress(1, 0, 0), aEmptyCode,
                             formula::FormulaGrammar::GRAM_OOXML);
        const formula::FormulaTokenRef xSum = new formula::FormulaByteToken(ocSum);
        OUString aString;
        aCompiler.CreateStringFromToken(aString, xSum.get());
        CPPUNIT_ASSERT_EQUAL(u"SUM"_ustr, aString);
    }

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testCallWithoutNameSavesAsErrorInOoxml)
{
    // A call with no function name has no spelling in OOXML, so the whole formula
    // saves as a plain error string.
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    ScTokenArray aCode(*m_pDoc);
    addCallWithoutName(aCode);

    CPPUNIT_ASSERT_EQUAL(u"#REF!"_ustr, printAsOoxml(*m_pDoc, aCode, ScAddress(1, 0, 0)));

    // The error stands for the whole formula, so an @ in front of the call goes
    // with it.
    ScTokenArray aMarkedCode(*m_pDoc);
    aMarkedCode.AddOpCode(ocSingleValue);
    addCallWithoutName(aMarkedCode);

    CPPUNIT_ASSERT_EQUAL(u"#REF!"_ustr, printAsOoxml(*m_pDoc, aMarkedCode, ScAddress(1, 0, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testImplicitIntersectionWrapsPrefixOperatorWithItsOperand)
{
    // The sign belongs inside the wrapper, however many signs there are and
    // whatever they apply to.
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE(-A1:A3)"_ustr,
                         resolveAndPrintAsOoxml(*m_pDoc, u"-A1:A3"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE(+A1:A3)"_ustr,
                         resolveAndPrintAsOoxml(*m_pDoc, u"+A1:A3"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE(--A1:A3)"_ustr,
                         resolveAndPrintAsOoxml(*m_pDoc, u"--A1:A3"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE(-TRANSPOSE(A1:A3))"_ustr,
                         resolveAndPrintAsOoxml(*m_pDoc, u"-TRANSPOSE(A1:A3)"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE(-(A1:A3))"_ustr,
                         resolveAndPrintAsOoxml(*m_pDoc, u"-(A1:A3)"_ustr));

    // A sign parsed with the @ already in front of it gets the binary opcode rather
    // than the negation one, and still belongs inside the wrapper.
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE(-A1:A3)"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"@-A1:A3"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE(--A1:A3)"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"@--A1:A3"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE(-SUM(A1:A3))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"@-SUM(A1:A3)"_ustr));

    // A sign between two @ markers applies to what the inner one produces, so it
    // sits between the two wrappers.
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE(-_xlfn.SINGLE(A1:A3))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"@-@A1:A3"_ustr));

    // A sign in front of an @ the formula already carries applies to the value the
    // @ produces, so it stays outside the wrapper.
    CPPUNIT_ASSERT_EQUAL(u"-_xlfn.SINGLE(A1:A3)"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"-@A1:A3"_ustr));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testImplicitIntersectionTakesOperandWhole)
{
    // The wrapper encloses the whole operand, whatever form the operand takes.
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);
    m_pDoc->GetRangeName().insert(
        std::make_unique<ScRangeData>(
            *m_pDoc, u"myrange"_ustr, u"$Sheet1.$A$1:$A$3"_ustr, ScAddress(1, 0, 0)));

    // A name reaches the writer as its own token rather than as a push.
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE(myrange)"_ustr,
                         resolveAndPrintAsOoxml(*m_pDoc, u"myrange"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE(-myrange)"_ustr,
                         resolveAndPrintAsOoxml(*m_pDoc, u"-myrange"_ustr));

    // An inline matrix reaches the writer as one push, brackets and all. Its column
    // separator is a comma, which does not turn a parenthesized matrix into a union
    // list, so the group's own pair still serves as the wrapper's.
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE({1,2})"_ustr,
                         resolveAndPrintAsOoxml(*m_pDoc, u"{1;2}"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE({1,2})"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"@({1;2})"_ustr));

    // Whitespace between the @ and its operand goes inside the wrapper.
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE( A1:A3)"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"@ A1:A3"_ustr));

    // An operand built with the range operator keeps all of itself inside.
    CPPUNIT_ASSERT_EQUAL(u"A1:INDEX(B1:B10,5)"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"A1:INDEX(B1:B10;5)"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE(A1:INDEX(B1:B10,5))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"@A1:INDEX(B1:B10;5)"_ustr));
    // The @ the resolve step adds to such a formula wraps the same way.
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE(A1:INDEX(B1:B10,5))"_ustr,
                         resolveAndPrintAsOoxml(*m_pDoc, u"A1:INDEX(B1:B10;5)"_ustr));

    // An arithmetic operator is above the @ in the grammar, so it ends the operand and the
    // wrapper closes before it.
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE(A1:A3)+1"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"@A1:A3+1"_ustr));

    // Whitespace between a function name and its parenthesis is dropped on save,
    // and the call stays inside the wrapper as if it had never been there.
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE(SUM(A1:A3))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"@SUM (A1:A3)"_ustr));

    // AND and OR carry operator opcodes although they are written as calls, so
    // neither name ends the operand in front of it.
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE(AND(A1:A3))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"@AND(A1:A3)"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE(OR(A1:A3))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"@OR(A1:A3)"_ustr));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testImplicitIntersectionMarkersWrapOneAnother)
{
    // Each @ takes a wrapper of its own around the one behind it.
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    ScTokenArray aCode(*m_pDoc);
    aCode.AddOpCode(ocSingleValue);
    aCode.AddOpCode(ocSingleValue);
    ScSingleRefData aReference;
    aReference.InitAddress(ScAddress(0, 0, 0));
    aCode.AddSingleReference(aReference);

    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE(_xlfn.SINGLE($A$1))"_ustr,
                         printAsOoxml(*m_pDoc, aCode, ScAddress(1, 0, 0)));

    // An @ on an argument inside a wrapped call takes a wrapper of its own too.
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE(SUM(_xlfn.SINGLE(A1:A3)))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"@SUM(@A1:A3)"_ustr));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testSpilledRangeBindsTighterThanSignAndMarker)
{
    // The # postfix becomes _xlfn.ANCHORARRAY around the operand before it, and binds
    // tighter than a sign or an @ in front of that operand. A document from another
    // application has the same nesting, so these are the forms actually in use.
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    // On its own the wrapper encloses just the reference before the #.
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.ANCHORARRAY(A1)"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"A1#"_ustr));

    // An already parenthesised operand keeps its parentheses inside the wrapper.
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.ANCHORARRAY((A1))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"(A1)#"_ustr));

    // The sign stays outside the wrapper.
    CPPUNIT_ASSERT_EQUAL(u"-_xlfn.ANCHORARRAY(A1)"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"-A1#"_ustr));

    // A percent sign after the # ends up after both wrappers.
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE(_xlfn.ANCHORARRAY(A1))%"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"@A1#%"_ustr));

    // The @ wrapper goes around the # one, whatever form the operand takes.
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE(_xlfn.ANCHORARRAY(A1))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"@A1#"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE(_xlfn.ANCHORARRAY((A1:A3)))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"@(A1:A3)#"_ustr));

    // Whitespace between the operand and the # stays with the operand.
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE(_xlfn.ANCHORARRAY(A1 ))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"@A1 #"_ustr));

    // Whitespace in front of an operand stays outside the wrappers around it.
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE( _xlfn.ANCHORARRAY(A1))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"@ A1#"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"SUM( _xlfn.SINGLE(_xlfn.ANCHORARRAY(A1)))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"SUM( @A1#)"_ustr));

    // Whitespace before the operator that ends the operand stays outside the wrapper as well,
    // so the operand is still one parenthesised group and that pair serves as the call's.
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE(A1) + 1"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"@(A1) + 1"_ustr));

    // A # on an argument inside a wrapped call wraps just that argument.
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE(SUM(_xlfn.ANCHORARRAY(A1)))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"@SUM(A1#)"_ustr));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testIntersectionNextToASpilledRangeSurvives)
{
    // A # on either operand leaves the intersection operator between them alone, because the
    // spill range the # yields is a reference like any other operand.
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    CPPUNIT_ASSERT_EQUAL(u"A1:A5 _xlfn.ANCHORARRAY(C1)"_ustr,
                         compileInXlA1SyntaxAndPrintAsOoxml(*m_pDoc, u"=A1:A5 C1#"_ustr));

    // Same with the # on the operand before the blank.
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.ANCHORARRAY(A1) C1"_ustr,
                         compileInXlA1SyntaxAndPrintAsOoxml(*m_pDoc, u"=A1# C1"_ustr));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testPostfixOperatorWithoutAFactorIsNoFormula)
{
    // The # binds to the factor before it and a percent sign ends that factor, so a # or a
    // union operator after one has nothing to bind to and the formula doesn't parse. OOXML
    // has no spelling for either shape.
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    CPPUNIT_ASSERT_EQUAL(FormulaError::OperatorExpected,
                         parseErrorInNativeGrammar(*m_pDoc, u"=A1%#"_ustr));
    CPPUNIT_ASSERT_EQUAL(FormulaError::OperatorExpected,
                         parseErrorInNativeGrammar(*m_pDoc, u"=A1%~B2%"_ustr));

    // The same operators parse fine when there is a factor in front of them.
    CPPUNIT_ASSERT_EQUAL(FormulaError::NONE, parseErrorInNativeGrammar(*m_pDoc, u"=A1#"_ustr));
    CPPUNIT_ASSERT_EQUAL(FormulaError::NONE, parseErrorInNativeGrammar(*m_pDoc, u"=A1#%"_ustr));
    CPPUNIT_ASSERT_EQUAL(FormulaError::NONE, parseErrorInNativeGrammar(*m_pDoc, u"=A1~B2%"_ustr));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testSpilledRangeOperatorNextToAnExclamationMark)
{
    // A # before an exclamation mark lexes as the start of an error constant and swallows
    // the mark, so the intersection operator is gone and the formula doesn't parse.
    // Parentheses keep them apart, the only way to write such an intersection.
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    const FormulaError eRunTogether = parseErrorInNativeGrammar(*m_pDoc, u"=A1#!C1"_ustr);
    CPPUNIT_ASSERT_MESSAGE("=A1#!C1 should not read as a formula",
                           FormulaError::NONE != eRunTogether);
    CPPUNIT_ASSERT_EQUAL(FormulaError::NONE,
                         parseErrorInNativeGrammar(*m_pDoc, u"=(A1#)!C1"_ustr));

    // An exclamation mark before the # is fine, nothing runs the two together in that order.
    CPPUNIT_ASSERT_EQUAL(FormulaError::NONE,
                         parseErrorInNativeGrammar(*m_pDoc, u"=A1:C2!A1#"_ustr));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testSpilledRangeDroppedWithNoFactorInFrontOfIt)
{
    // A percent sign ends the factor before it, so a # after one has nothing to enclose and
    // is dropped. OOXML has no spelling for that shape either, and no parse produces one.
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    CPPUNIT_ASSERT_EQUAL(u"A1%"_ustr, compileAndPrintAsOoxml(*m_pDoc, u"A1%#"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE(A1)%"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"@A1%#"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE(-A1)%"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"@-A1%#"_ustr));

    // A union list that comes after an @ wrapper closed by the percent sign starts before
    // that wrapper.
    CPPUNIT_ASSERT_EQUAL(u"(_xlfn.SINGLE(-A1)%,B2)"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"@-A1%~B2"_ustr));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testUnionSavesAsParenthesizedListInOoxml)
{
    // OOXML spells the union operator with the same comma that separates arguments,
    // so a union expression takes parentheses of its own to stay one argument.
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    CPPUNIT_ASSERT_EQUAL(u"(A1,B2)"_ustr, compileAndPrintAsOoxml(*m_pDoc, u"A1~B2"_ustr));
    // One pair encloses the whole list, however many parts it has.
    CPPUNIT_ASSERT_EQUAL(u"(A1,B2,C3)"_ustr, compileAndPrintAsOoxml(*m_pDoc, u"A1~B2~C3"_ustr));

    CPPUNIT_ASSERT_EQUAL(u"SUM((A1,B2))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"SUM(A1~B2)"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"INDEX((A1:B3,D1:E3),1,1,2)"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"INDEX(A1:B3~D1:E3;1;1;2)"_ustr));
    // AND and OR open an argument list too, although their opcodes are operators.
    CPPUNIT_ASSERT_EQUAL(u"AND((A1,B2))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"AND(A1~B2)"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"OR((A1,B2))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"OR(A1~B2)"_ustr));

    // A sign applies to the whole union, so the list's parentheses sit inside it.
    CPPUNIT_ASSERT_EQUAL(u"-(A1,B2)"_ustr, compileAndPrintAsOoxml(*m_pDoc, u"-A1~B2"_ustr));
    // The list ends where an operator of looser binding follows.
    CPPUNIT_ASSERT_EQUAL(u"(1+(A1,B2))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"(1+A1~B2)"_ustr));

    // Not doubling the pair is what holds a formula's shape over round trips.
    CPPUNIT_ASSERT_EQUAL(u"(A1,B2)"_ustr, compileAndPrintAsOoxml(*m_pDoc, u"(A1~B2)"_ustr));
    // Whitespace in front of the list is not part of it, so the group's pair serves.
    CPPUNIT_ASSERT_EQUAL(u"( A1,B2)"_ustr, compileAndPrintAsOoxml(*m_pDoc, u"( A1~B2)"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"SUM((A1,B2))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"SUM((A1~B2))"_ustr));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testUnionStaysInsideImplicitIntersectionWrapper)
{
    // The union binds tighter than the @, so the parenthesized list sits inside the
    // _xlfn.SINGLE wrapper and keeps the wrapper to one argument.
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE((A1,B2))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"@A1~B2"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE((A1,B2))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"@(A1~B2)"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"SUM(_xlfn.SINGLE((A1,B2)))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"SUM(@A1~B2)"_ustr));

    // With the @ inside the group, one pair of parentheses cannot serve both, so
    // the list takes a pair of its own.
    CPPUNIT_ASSERT_EQUAL(u"(_xlfn.SINGLE((A1,B2)))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"(@A1~B2)"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"SUM((_xlfn.SINGLE((A1,B2))))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"SUM((@A1~B2))"_ustr));

    // That holds on either side of whitespace behind the group's parenthesis.
    CPPUNIT_ASSERT_EQUAL(u"( _xlfn.SINGLE((A1,B2)))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"( @A1~B2)"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"(_xlfn.SINGLE( (A1,B2)))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"(@ A1~B2)"_ustr));

    // A # takes the list part before it, and an @ in front of that part wraps around the #.
    CPPUNIT_ASSERT_EQUAL(u"(A1,_xlfn.SINGLE(_xlfn.ANCHORARRAY(B2)))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"A1~@B2#"_ustr));

    // An already parenthesised union list fills the wrapper on its own, for either operator.
    // Both forms show up in documents from another application.
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.ANCHORARRAY((A1,B2))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"(A1~B2)#"_ustr));

    // A percent sign closes the wrapper before it, so the union list that opens after it
    // starts at the wrapper and the scope's parentheses hold the list.
    CPPUNIT_ASSERT_EQUAL(u"(_xlfn.SINGLE( A1)%,B2)"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"(@ A1%~B2)"_ustr));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testPostfixOperatorsBindWhereTheGrammarPutsThem)
{
    // The # takes the factor before it and nothing wider. The % is above every reference
    // operator, so it takes the whole expression in front of it instead. A document from
    // another application draws the same line.
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    // One part of a union list is a factor, so the # takes that part and the % the list.
    CPPUNIT_ASSERT_EQUAL(u"(A1,_xlfn.ANCHORARRAY(B2))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"A1~B2#"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"(A1,B2)%"_ustr, compileAndPrintAsOoxml(*m_pDoc, u"A1~B2%"_ustr));

    // The first part of the list is a factor too, so a # there takes only that part and the
    // list's own parentheses end up outside the wrapper.
    CPPUNIT_ASSERT_EQUAL(u"(_xlfn.ANCHORARRAY(A1),B2)"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"A1#~B2"_ustr));

    // A range reference is a single factor and goes inside the wrapper as a whole. A range
    // built with the range operator has a factor on either side, and the # takes only the
    // one before it.
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.ANCHORARRAY(A1:A3)"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"A1:A3#"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"A1:_xlfn.ANCHORARRAY(INDEX(B1:B10,5))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"A1:INDEX(B1:B10;5)#"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.ANCHORARRAY(A1):C1"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"A1#:C1"_ustr));

    // A percent sign is above the union operator, so the one after the list goes after the
    // list's own parentheses, while the one on the first part stays where it is.
    CPPUNIT_ASSERT_EQUAL(u"(A1%,B2)%"_ustr, compileAndPrintAsOoxml(*m_pDoc, u"A1%~B2%"_ustr));

    // A prefix sign is above the # too, so it stays outside the wrapper.
    CPPUNIT_ASSERT_EQUAL(u"(A1,-_xlfn.ANCHORARRAY(B2))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"A1~-B2#"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"SUM((A1,-_xlfn.ANCHORARRAY(B2)))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"SUM(A1~-B2#)"_ustr));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testAnOperatorOnAUnionListHasNoValue)
{
    // A union list holds several ranges, so there is no single value for an operator to work
    // on and the formula gives #VALUE!. The producing application does the same.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->SetValue(ScAddress(0, 0, 0), 100.0);
    m_pDoc->SetValue(ScAddress(0, 1, 0), 400.0);
    m_pDoc->SetValue(ScAddress(1, 0, 0), 200.0);

    m_pDoc->SetString(ScAddress(3, 0, 0), u"=(A1~B1)%"_ustr);
    CPPUNIT_ASSERT_EQUAL(FormulaError::NoValue, m_pDoc->GetErrCode(ScAddress(3, 0, 0)));

    // A percent sign written on the last part of the list is the same, because it is above
    // the union operator wherever it is put.
    m_pDoc->SetString(ScAddress(3, 1, 0), u"=(A1~B1%)"_ustr);
    CPPUNIT_ASSERT_EQUAL(FormulaError::NoValue, m_pDoc->GetErrCode(ScAddress(3, 1, 0)));

    // SUM takes the list as a whole, so the one that fails is the operator after it.
    m_pDoc->SetString(ScAddress(3, 2, 0), u"=SUM((A1~B1)%)"_ustr);
    CPPUNIT_ASSERT_EQUAL(FormulaError::NoValue, m_pDoc->GetErrCode(ScAddress(3, 2, 0)));

    // A list isn't a string either.
    m_pDoc->SetString(ScAddress(3, 3, 0), u"=(A1~B1)&\"x\""_ustr);
    CPPUNIT_ASSERT_EQUAL(FormulaError::NoValue, m_pDoc->GetErrCode(ScAddress(3, 3, 0)));

    // On its own the list is still a reference list that SUM adds up, written either way.
    m_pDoc->SetString(ScAddress(3, 5, 0), u"=SUM((A1~B1))"_ustr);
    CPPUNIT_ASSERT_EQUAL(300.0, m_pDoc->GetValue(ScAddress(3, 5, 0)));
    m_pDoc->SetString(ScAddress(3, 6, 0), u"=SUM((A1;B1))"_ustr);
    CPPUNIT_ASSERT_EQUAL(300.0, m_pDoc->GetValue(ScAddress(3, 6, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testAValueAmongTheUnionListPartsHasNoValue)
{
    // A union joins references, so a part that turned its reference into a value leaves
    // nothing to join and the list gives #VALUE!. The producing application agrees.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->SetValue(ScAddress(0, 0, 0), 100.0);
    m_pDoc->SetValue(ScAddress(1, 0, 0), 200.0);

    // The percent sign sits on a reference, so the part joins and the calculation complains.
    m_pDoc->SetFormula(ScAddress(3, 0, 0), u"=(A1, B1%)"_ustr,
                       formula::FormulaGrammar::GRAM_OOXML);
    CPPUNIT_ASSERT_EQUAL(FormulaError::NoValue, m_pDoc->GetErrCode(ScAddress(3, 0, 0)));

    // A chain of percent signs is the same.
    m_pDoc->SetFormula(ScAddress(3, 1, 0), u"=(A1, B1%%)"_ustr,
                       formula::FormulaGrammar::GRAM_OOXML);
    CPPUNIT_ASSERT_EQUAL(FormulaError::NoValue, m_pDoc->GetErrCode(ScAddress(3, 1, 0)));

    // Same on a middle part, which no file has: the producing application allows a percent
    // sign only on the last one.
    m_pDoc->SetFormula(ScAddress(3, 5, 0), u"=(A1, B1%, A1)"_ustr,
                       formula::FormulaGrammar::GRAM_OOXML);
    CPPUNIT_ASSERT_EQUAL(FormulaError::NoValue, m_pDoc->GetErrCode(ScAddress(3, 5, 0)));

    // An arithmetic operator after the reference makes a value of it too.
    m_pDoc->SetFormula(ScAddress(3, 2, 0), u"=(A1, B1+A1)"_ustr,
                       formula::FormulaGrammar::GRAM_OOXML);
    CPPUNIT_ASSERT_EQUAL(FormulaError::NoValue, m_pDoc->GetErrCode(ScAddress(3, 2, 0)));

    // Written out, the union joins anything beside it, so a plain number or string errors too.
    m_pDoc->SetString(ScAddress(3, 3, 0), u"=(A1~5)"_ustr);
    CPPUNIT_ASSERT_EQUAL(FormulaError::NoValue, m_pDoc->GetErrCode(ScAddress(3, 3, 0)));
    m_pDoc->SetString(ScAddress(3, 4, 0), u"=(A1~\"x\")"_ustr);
    CPPUNIT_ASSERT_EQUAL(FormulaError::NoValue, m_pDoc->GetErrCode(ScAddress(3, 4, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testAUnionListPartJoinsWhenItBeginsWithAReference)
{
    // The separator joins two parts into a union if the left returns a reference and the
    // right starts with one, or with a function that returns one.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->SetValue(ScAddress(0, 0, 0), 100.0);
    m_pDoc->SetValue(ScAddress(1, 0, 0), 200.0);

    // A nested list works on either side of the separator, and a cell in both counts twice.
    m_pDoc->SetFormula(ScAddress(3, 0, 0), u"=SUM((A1, (A1,B1)))"_ustr,
                       formula::FormulaGrammar::GRAM_OOXML);
    CPPUNIT_ASSERT_EQUAL(400.0, m_pDoc->GetValue(ScAddress(3, 0, 0)));
    m_pDoc->SetFormula(ScAddress(3, 1, 0), u"=SUM(((A1,B1), B1))"_ustr,
                       formula::FormulaGrammar::GRAM_OOXML);
    CPPUNIT_ASSERT_EQUAL(500.0, m_pDoc->GetValue(ScAddress(3, 1, 0)));

    // IF, CHOOSE and INDEX return a reference, so a part can start with any of them.
    m_pDoc->SetFormula(ScAddress(3, 2, 0), u"=SUM((A1, IF(TRUE,B1)))"_ustr,
                       formula::FormulaGrammar::GRAM_OOXML);
    CPPUNIT_ASSERT_EQUAL(300.0, m_pDoc->GetValue(ScAddress(3, 2, 0)));
    m_pDoc->SetFormula(ScAddress(3, 3, 0), u"=SUM((A1, CHOOSE(1,B1)))"_ustr,
                       formula::FormulaGrammar::GRAM_OOXML);
    CPPUNIT_ASSERT_EQUAL(300.0, m_pDoc->GetValue(ScAddress(3, 3, 0)));
    m_pDoc->SetFormula(ScAddress(3, 4, 0), u"=SUM((B1, INDEX(A1:B1,1,1)))"_ustr,
                       formula::FormulaGrammar::GRAM_OOXML);
    CPPUNIT_ASSERT_EQUAL(300.0, m_pDoc->GetValue(ScAddress(3, 4, 0)));

    // In a longer list every separator joins in turn, onto the union built so far.
    m_pDoc->SetFormula(ScAddress(3, 5, 0), u"=SUM((A1, B1, A1))"_ustr,
                       formula::FormulaGrammar::GRAM_OOXML);
    CPPUNIT_ASSERT_EQUAL(400.0, m_pDoc->GetValue(ScAddress(3, 5, 0)));

    // IFS, SWITCH and XLOOKUP return a reference too.
    m_pDoc->SetFormula(ScAddress(3, 11, 0), u"=SUM((A1, _xlfn.IFS(TRUE, B1)))"_ustr,
                       formula::FormulaGrammar::GRAM_OOXML);
    CPPUNIT_ASSERT_EQUAL(300.0, m_pDoc->GetValue(ScAddress(3, 11, 0)));
    m_pDoc->SetFormula(ScAddress(3, 12, 0), u"=SUM((A1, _xlfn.SWITCH(1,1,B1)))"_ustr,
                       formula::FormulaGrammar::GRAM_OOXML);
    CPPUNIT_ASSERT_EQUAL(300.0, m_pDoc->GetValue(ScAddress(3, 12, 0)));
    m_pDoc->SetFormula(ScAddress(3, 13, 0), u"=SUM((A1, _xlfn.XLOOKUP(200, B1:B1, B1:B1)))"_ustr,
                       formula::FormulaGrammar::GRAM_OOXML);
    CPPUNIT_ASSERT_EQUAL(300.0, m_pDoc->GetValue(ScAddress(3, 13, 0)));

    // An error constant part becomes the result of the union, wherever the blank around the
    // separator is.
    m_pDoc->SetFormula(ScAddress(3, 14, 0), u"=(A1, #REF!)"_ustr,
                       formula::FormulaGrammar::GRAM_OOXML);
    CPPUNIT_ASSERT_EQUAL(FormulaError::NoRef, m_pDoc->GetErrCode(ScAddress(3, 14, 0)));
    m_pDoc->SetFormula(ScAddress(3, 16, 0), u"=(A1 ,#REF!)"_ustr,
                       formula::FormulaGrammar::GRAM_OOXML);
    CPPUNIT_ASSERT_EQUAL(FormulaError::NoRef, m_pDoc->GetErrCode(ScAddress(3, 16, 0)));

    // The same list read the way it arrives from a file: no leading equals sign, and the
    // implicit intersections worked out during the parse.
    {
        ScCompiler aCompiler(*m_pDoc, ScAddress(3, 17, 0), formula::FormulaGrammar::GRAM_OOXML,
                             true, false);
        std::unique_ptr<ScTokenArray> pArray = aCompiler.CompileString(u"(A1 ,#REF!)"_ustr);
        aCompiler.CompileTokenArray();
        m_pDoc->SetFormula(ScAddress(3, 17, 0), *pArray);
        CPPUNIT_ASSERT_EQUAL(FormulaError::NoRef, m_pDoc->GetErrCode(ScAddress(3, 17, 0)));
    }

    // An @ part sits on the reference after it, and a bare list has no value anyway.
    m_pDoc->SetFormula(ScAddress(3, 15, 0), u"=(A1, _xlfn.SINGLE(B1))"_ustr,
                       formula::FormulaGrammar::GRAM_OOXML);
    CPPUNIT_ASSERT_EQUAL(FormulaError::NoValue, m_pDoc->GetErrCode(ScAddress(3, 15, 0)));

    // Shapes the producing application refuses, so no file has them. A part not starting
    // with a reference stays out of the list, leaving two expressions that do not parse.
    const std::vector<OUString> aRefusedShapes = {
        u"=(A1%, B1)"_ustr, u"=(A1, -B1)"_ustr, u"=(A1, 5)"_ustr,
        u"=(A1, \"x\")"_ustr, u"=(A1, SUM(A1:B1))"_ustr,
    };
    SCROW nRow = 6;
    for (const OUString& rShape : aRefusedShapes)
    {
        m_pDoc->SetFormula(ScAddress(3, nRow, 0), rShape, formula::FormulaGrammar::GRAM_OOXML);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(OUStringToOString(rShape, RTL_TEXTENCODING_UTF8).getStr(),
                                     FormulaError::OperatorExpected,
                                     m_pDoc->GetErrCode(ScAddress(3, nRow, 0)));
        ++nRow;
    }

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testAFunctionCallMayFollowTheRangeOperator)
{
    // A1:IF has letters that are also a valid column name, so the symbol lexes like a range
    // but names none. The parenthesis after it makes it a range operator followed by a call,
    // so the reference in front stands on its own and the call gives the other end of the
    // range.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->SetValue(ScAddress(0, 0, 0), 100.0);
    m_pDoc->SetValue(ScAddress(0, 1, 0), 40.0);

    m_pDoc->SetFormula(ScAddress(3, 0, 0), u"=SUM(A1:IF(TRUE,A2))"_ustr,
                       formula::FormulaGrammar::GRAM_OOXML);
    CPPUNIT_ASSERT_EQUAL(140.0, m_pDoc->GetValue(ScAddress(3, 0, 0)));

    // The display grammar reads the symbol the same way.
    m_pDoc->SetString(ScAddress(3, 1, 0), u"=SUM(A1:IF(TRUE();A2))"_ustr);
    CPPUNIT_ASSERT_EQUAL(140.0, m_pDoc->GetValue(ScAddress(3, 1, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testAUnionListMeetsTheIntersectionOperator)
{
    // A parenthesised union list is a reference like any other, so the whitespace
    // intersection operator takes it as the left operand. The whitespace is an operator only
    // under the OOXML grammar, the way a formula arrives from a file, so compile it that way.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->SetValue(ScAddress(0, 0, 0), 100.0);
    m_pDoc->SetValue(ScAddress(1, 0, 0), 200.0);
    m_pDoc->SetValue(ScAddress(0, 1, 0), 40.0);
    m_pDoc->SetValue(ScAddress(1, 1, 0), 300.0);

    auto setOoxmlFormula = [this](const ScAddress& rPosition, const OUString& rFormula) {
        ScCompiler aCompiler(*m_pDoc, rPosition, formula::FormulaGrammar::GRAM_OOXML);
        std::unique_ptr<ScTokenArray> pArray = aCompiler.CompileString(rFormula);
        aCompiler.CompileTokenArray();
        m_pDoc->SetFormula(rPosition, *pArray);
    };

    setOoxmlFormula(ScAddress(3, 0, 0), u"=SUM((A1:B1, A2:B2) A1:A2)"_ustr);
    CPPUNIT_ASSERT_EQUAL(140.0, m_pDoc->GetValue(ScAddress(3, 0, 0)));

    // A parenthesised expression works on the right of the operator the same way. The blank
    // before the parenthesis keeps it a group instead of a call.
    setOoxmlFormula(ScAddress(3, 1, 0), u"=SUM(A1:B1 (A1:B1))"_ustr);
    CPPUNIT_ASSERT_EQUAL(300.0, m_pDoc->GetValue(ScAddress(3, 1, 0)));
    setOoxmlFormula(ScAddress(3, 2, 0), u"=SUM((A1:B1, A2:B2) (A1:B1, A2:B2))"_ustr);
    CPPUNIT_ASSERT_EQUAL(640.0, m_pDoc->GetValue(ScAddress(3, 2, 0)));

    // A union list can be the right operand as well as the left one.
    setOoxmlFormula(ScAddress(3, 4, 0), u"=SUM(A1:A2 (A1:B1, A2:B2))"_ustr);
    CPPUNIT_ASSERT_EQUAL(140.0, m_pDoc->GetValue(ScAddress(3, 4, 0)));

    // Ranges that share no cell intersect to nothing, which is the #NULL! error.
    setOoxmlFormula(ScAddress(3, 3, 0), u"=A1:B1 (A2:B2)"_ustr);
    CPPUNIT_ASSERT_EQUAL(FormulaError::NoCode, m_pDoc->GetErrCode(ScAddress(3, 3, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testUnionParenthesesEncloseExactlyTheirList)
{
    // The list's opening parenthesis moves the text behind it along, and a wrapper
    // spliced afterwards still lands where its own operand begins.
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    ScSingleRefData aFirst;
    aFirst.InitAddress(ScAddress(0, 0, 0));
    ScSingleRefData aSecond;
    aSecond.InitAddress(ScAddress(1, 1, 0));

    // An @ behind the union operator, a shape no parse of a formula produces.
    ScTokenArray aMarkerInList(*m_pDoc);
    aMarkerInList.AddSingleReference(aFirst);
    aMarkerInList.AddOpCode(ocUnion);
    aMarkerInList.AddOpCode(ocSingleValue);
    aMarkerInList.AddSingleReference(aSecond);

    CPPUNIT_ASSERT_EQUAL(u"($A$1,_xlfn.SINGLE($B$2))"_ustr,
                         printAsOoxml(*m_pDoc, aMarkerInList, ScAddress(1, 0, 0)));

    // Same for a percent sign before the union operator. The sign comes after the first part
    // of the list, so the list still starts before that part.
    ScTokenArray aPercentInList(*m_pDoc);
    aPercentInList.AddSingleReference(aFirst);
    aPercentInList.AddOpCode(ocPercentSign);
    aPercentInList.AddOpCode(ocUnion);
    aPercentInList.AddSingleReference(aSecond);

    CPPUNIT_ASSERT_EQUAL(u"($A$1%,$B$2)"_ustr,
                         printAsOoxml(*m_pDoc, aPercentInList, ScAddress(1, 0, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testWrappersDroppedFromTextThatDidNotParse)
{
    // Text that no parse could read cannot take parentheses, so every wrapper around
    // it is left out, however many markers stand in front of it or follow it.
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    // A prefix sign is kept while the @ is left out.
    ScTokenArray aSigned(*m_pDoc);
    aSigned.AddOpCode(ocSingleValue);
    aSigned.AddOpCode(ocAdd);
    aSigned.AddBad(u"PW value"_ustr);

    CPPUNIT_ASSERT_EQUAL(u"+PW value"_ustr, printAsOoxml(*m_pDoc, aSigned, ScAddress(1, 0, 0)));

    ScTokenArray aNestedMarkers(*m_pDoc);
    aNestedMarkers.AddOpCode(ocSingleValue);
    aNestedMarkers.AddOpCode(ocSingleValue);
    aNestedMarkers.AddBad(u"PW value"_ustr);

    CPPUNIT_ASSERT_EQUAL(u"PW value"_ustr,
                         printAsOoxml(*m_pDoc, aNestedMarkers, ScAddress(1, 0, 0)));

    ScTokenArray aSpilled(*m_pDoc);
    aSpilled.AddOpCode(ocSingleValue);
    aSpilled.AddBad(u"PW value"_ustr);
    aSpilled.AddOpCode(ocSpill);

    CPPUNIT_ASSERT_EQUAL(u"PW value"_ustr, printAsOoxml(*m_pDoc, aSpilled, ScAddress(1, 0, 0)));

    // A union list that reaches such text goes without its parentheses too.
    ScTokenArray aUnion(*m_pDoc);
    ScSingleRefData aReference;
    aReference.InitAddress(ScAddress(0, 0, 0));
    aUnion.AddSingleReference(aReference);
    aUnion.AddOpCode(ocUnion);
    aUnion.AddBad(u"PW value"_ustr);

    CPPUNIT_ASSERT_EQUAL(u"$A$1,PW value"_ustr, printAsOoxml(*m_pDoc, aUnion, ScAddress(1, 0, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testImplicitIntersectionDroppedWhenItHasNoOperand)
{
    // An @ with nothing behind it to enclose is left out of the saved formula.
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    ScTokenArray aMarkerOnly(*m_pDoc);
    aMarkerOnly.AddOpCode(ocSingleValue);

    CPPUNIT_ASSERT_EQUAL(OUString(), printAsOoxml(*m_pDoc, aMarkerOnly, ScAddress(1, 0, 0)));

    // The same holds when the operand behind the @ is another @ with nothing of its
    // own behind it.
    ScTokenArray aMarkersOnly(*m_pDoc);
    aMarkersOnly.AddOpCode(ocSingleValue);
    aMarkersOnly.AddOpCode(ocSingleValue);

    CPPUNIT_ASSERT_EQUAL(OUString(), printAsOoxml(*m_pDoc, aMarkersOnly, ScAddress(1, 0, 0)));

    // A missing argument writes nothing, so it gives the wrapper nothing to enclose
    // either.
    ScTokenArray aMissingOperand(*m_pDoc);
    aMissingOperand.AddOpCode(ocSingleValue);
    aMissingOperand.AddOpCode(ocMissing);

    CPPUNIT_ASSERT_EQUAL(OUString(), printAsOoxml(*m_pDoc, aMissingOperand, ScAddress(1, 0, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testImplicitIntersectionWrapsWholeTableReference)
{
    // A structured table reference is more than one token, and the wrapper goes around
    // all of them.
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    // A two-column table over A1:B4 whose header row names the columns.
    std::unique_ptr<ScDBData> pData(new ScDBData(u"table"_ustr, 0, 0, 0, 1, 3));
    CPPUNIT_ASSERT(m_pDoc->GetDBCollection()->getNamedDBs().insert(std::move(pData)));
    m_pDoc->SetString(ScAddress(0, 0, 0), u"Header1"_ustr);
    m_pDoc->SetString(ScAddress(1, 0, 0), u"Header2"_ustr);

    CPPUNIT_ASSERT_EQUAL(u"table[[Header1]]"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"table[[Header1]]"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE(table[[Header1]])"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"@table[[Header1]]"_ustr));

    // A reference of several bracketed items has a separator of its own inside, and
    // still goes into the wrapper whole.
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE(table[[#Data],[Header1]])"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"@table[[#Data];[Header1]]"_ustr));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testImplicitIntersectionKeepsOffsetParameterErrorRewrite)
{
    // An OFFSET call whose first argument is not a reference saves that argument as a
    // reference error, with or without an @ in front of the call.
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    CPPUNIT_ASSERT_EQUAL(u"OFFSET(#REF!,0,2)"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"OFFSET(\"x\";0;2)"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"_xlfn.SINGLE(OFFSET(#REF!,0,2))"_ustr,
                         compileAndPrintAsOoxml(*m_pDoc, u"@OFFSET(\"x\";0;2)"_ustr));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testLongImplicitIntersectionChainSavesCompletely)
{
    // A formula may carry as many @ markers as the token array holds, and the writer
    // gets through all of them.
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    ScTokenArray aCode(*m_pDoc);
    // 30000 pairs stay under the 65535 token limit while going deeper than any stack
    // of nested calls can follow.
    for (sal_Int32 nPair = 0; nPair < 30000; ++nPair)
    {
        aCode.AddOpCode(ocSingleValue);
        aCode.AddOpCode(ocAdd);
    }
    ScSingleRefData aReference;
    aReference.InitAddress(ScAddress(0, 0, 0));
    aCode.AddSingleReference(aReference);

    const OUString aFormula = printAsOoxml(*m_pDoc, aCode, ScAddress(1, 0, 0));
    CPPUNIT_ASSERT(!aFormula.isEmpty());

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testAReferenceListTakesAFunctionResult)
{
    // A reference list is built from the parts of a parenthesised expression, and a part can
    // be the result of a function that returns a reference. INDEX is one of those, so SUM
    // adds the cell it picked to the rest of the list.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->SetValue(ScAddress(0, 0, 0), 100.0);
    m_pDoc->SetValue(ScAddress(0, 1, 0), 400.0);
    m_pDoc->SetValue(ScAddress(1, 0, 0), 200.0);

    m_pDoc->SetString(ScAddress(3, 0, 0), u"=SUM((INDEX(A1:A2;2);B1))"_ustr);
    CPPUNIT_ASSERT_EQUAL(600.0, m_pDoc->GetValue(ScAddress(3, 0, 0)));

    m_pDoc->DeleteTab(0);
}

// Malformed adjacent numbers must keep their source spelling in saved formulas.
CPPUNIT_TEST_FIXTURE(TestFormula2, testMalformedAdjacentNumbersPreserveTheirSpelling)
{
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);
    const ScAddress aPosition(0, 0, 0);

    // Adjacent decimal numbers are invalid, but must not acquire another zero
    // when the tokens are converted back to formula text.
    for (const OUString& rFormula :
         { u"=11.3.5"_ustr,   u"=11.3.50"_ustr,   u"=11.3.5.7"_ustr,  u"=11.3.5e-2"_ustr,
           u"=1..5"_ustr,     u"=1.2e3.5"_ustr,   u"=1.2e-3.5"_ustr,  u"=(1).5"_ustr,
           u"=SUM(1).5"_ustr, u"=\"str\".5"_ustr, u"=1%.5"_ustr,      u"=1.2e3."_ustr,
           u"=1.e3."_ustr,    u"=1.2e3.e2"_ustr,  u"=1.2e3.e-2"_ustr, u"=1.."_ustr,
           u"=1.2e-3."_ustr,  u"=1.2e3..5"_ustr,  u"=1.2e3.٥"_ustr,   u"=1.2e3.５"_ustr })
    {
        checkMalformedFormula(aPosition, rFormula, FormulaGrammar::GRAM_ENGLISH,
                              FormulaError::OperatorExpected);
    }

    // A leading decimal after an operator is still an ordinary number.
    m_pDoc->SetFormula(aPosition, u"=11.3+.5"_ustr, FormulaGrammar::GRAM_ENGLISH);
    CPPUNIT_ASSERT_EQUAL(FormulaError::NONE, m_pDoc->GetErrCode(aPosition));
    ASSERT_DOUBLES_EQUAL(11.8, m_pDoc->GetValue(aPosition));
    CPPUNIT_ASSERT_EQUAL(u"=11.3+0.5"_ustr, m_pDoc->GetFormulaCell(aPosition)->GetFormula(
                                                FormulaGrammar::GRAM_ENGLISH));
    // Invalid array contents retain their tokens when array merging fails.
    for (const OUString& rFormula :
         { u"={11.3.5;1}"_ustr, u"={1.2e3.5;1}"_ustr, u"={1.2e3.;1}"_ustr })
    {
        checkMalformedFormula(aPosition, rFormula, FormulaGrammar::GRAM_ENGLISH,
                              FormulaError::BadArrayContent);
    }
    m_pDoc->SetFormula(aPosition, u"={.5;1}"_ustr, FormulaGrammar::GRAM_ENGLISH);
    CPPUNIT_ASSERT_EQUAL(FormulaError::NONE, m_pDoc->GetErrCode(aPosition));
    CPPUNIT_ASSERT_EQUAL(u"={0.5;1}"_ustr, m_pDoc->GetFormulaCell(aPosition)->GetFormula(
                                               FormulaGrammar::GRAM_ENGLISH));
    for (const OUString& rFormula : { u"=SUM(1.2e3.;1)"_ustr, u"=IF(1;1.2e3.;2)"_ustr })
    {
        checkMalformedFormula(aPosition, rFormula, FormulaGrammar::GRAM_ENGLISH);
    }
    // Two numbers inside a function argument report a missing operator, not a
    // missing bracket.
    for (const OUString& rFormula : { u"=SUM(1 2)"_ustr, u"=IF(1;1 2;2)"_ustr })
    {
        checkMalformedFormula(aPosition, rFormula, FormulaGrammar::GRAM_ENGLISH,
                              FormulaError::OperatorExpected);
    }
    // Two bad tokens that are not numbers report the missing bracket.
    checkMalformedFormula(aPosition, u"=SUM(#getting_data)"_ustr, FormulaGrammar::GRAM_ENGLISH,
                          FormulaError::PairExpected);
    for (const OUString& rFormula : { u"=1.2e3"_ustr, u"=1200."_ustr })
    {
        m_pDoc->SetFormula(aPosition, rFormula, FormulaGrammar::GRAM_ENGLISH);
        CPPUNIT_ASSERT_EQUAL(FormulaError::NONE, m_pDoc->GetErrCode(aPosition));
        ASSERT_DOUBLES_EQUAL(1200.0, m_pDoc->GetValue(aPosition));
    }
    m_pDoc->DeleteTab(0);
}

// API-supplied function and array separators take precedence over decimal scanning.
CPPUNIT_TEST_FIXTURE(TestFormula2, testFormulaParserHonorsMappedSeparators)
{
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);
    cpo::uno::Reference<css::lang::XMultiServiceFactory> xFactory(
        m_xDocShell->SfxObjectShell::GetModel(), cpo::uno::UNO_QUERY_THROW);
    cpo::uno::Reference<css::sheet::XFormulaOpCodeMapper> xMapper(
        xFactory->createInstance(u"com.sun.star.sheet.FormulaOpCodeMapper"_ustr),
        cpo::uno::UNO_QUERY_THROW);
    const auto aOriginalMap = xMapper->getAvailableMappings(
        css::sheet::FormulaLanguage::ENGLISH, css::sheet::FormulaMapGroup::ALL_EXCEPT_SPECIAL);
    cpo::uno::Reference<css::sheet::XFormulaParser> xParser(
        xFactory->createInstance(u"com.sun.star.sheet.FormulaParser"_ustr),
        cpo::uno::UNO_QUERY_THROW);
    cpo::uno::Reference<css::beans::XPropertySet> xProperties(xParser, cpo::uno::UNO_QUERY_THROW);
    xProperties->setPropertyValue(u"CompileEnglish"_ustr, cpo::uno::Any(true));
    const ScAddress aPosition(0, 0, 0);
    const css::table::CellAddress aReference;
    // The scanner gives actual argument/array separators precedence over
    // decimals, including in API-supplied formula languages.
    for (const OpCode eSeparator : { ocSep, ocArrayColSep, ocArrayRowSep })
    {
        auto aMap = aOriginalMap;
        for (auto& rEntry : asNonConstRange(aMap))
            if (rEntry.Token.OpCode == eSeparator)
                rEntry.Name = u"."_ustr;
        xProperties->setPropertyValue(u"OpCodeMap"_ustr, cpo::uno::Any(aMap));
        const OUString aFormula = eSeparator == ocSep ? u"=SUM(1.2)"_ustr : u"=SUM({1.2})"_ustr;
        auto aTokens = xParser->parseFormula(aFormula, aReference);
        auto pCode = std::make_unique<ScTokenArray>(*m_pDoc);
        CPPUNIT_ASSERT(ScTokenConversion::ConvertToTokenArray(*m_pDoc, *pCode, aTokens));
        m_pDoc->SetFormulaCell(aPosition, new ScFormulaCell(*m_pDoc, aPosition, std::move(pCode)));
        CPPUNIT_ASSERT_EQUAL(FormulaError::NONE, m_pDoc->GetErrCode(aPosition));
        ASSERT_DOUBLES_EQUAL(3.0, m_pDoc->GetValue(aPosition));
        CPPUNIT_ASSERT_EQUAL(aFormula.copy(1), xParser->printFormula(aTokens, aReference));
    }
    m_pDoc->DeleteTab(0);
}

// Malformed formulas must round-trip across locales and formula grammars.
CPPUNIT_TEST_FIXTURE(TestFormula2, testMalformedFormulaRoundTripsAcrossLocales)
{
    SvtSysLocaleOptions aLocaleOptions;
    const OUString aPreviousLocale = aLocaleOptions.GetLanguageTag().getBcp47();
    comphelper::ScopeGuard aLocaleGuard([&aLocaleOptions, &aPreviousLocale] {
        aLocaleOptions.SetLocaleConfigString(aPreviousLocale);
        aLocaleOptions.Commit();
    });

    m_pDoc->InsertTab(0, u"Sheet1"_ustr);
    const ScAddress aPosition(0, 0, 0);
    for (const OUString& rLocale : { u"fr-FR"_ustr, u"de-DE"_ustr })
    {
        aLocaleOptions.SetLocaleConfigString(rLocale);
        aLocaleOptions.Commit();
        // This is the formula obtained by replacing + with PLUS in =1+2,5.
        m_pDoc->SetFormula(aPosition, u"=1PLUS2,5"_ustr, FormulaGrammar::GRAM_NATIVE);
        CPPUNIT_ASSERT_EQUAL(FormulaError::OperatorExpected, m_pDoc->GetErrCode(aPosition));
        const OUString aReconstructed
            = m_pDoc->GetFormulaCell(aPosition)->GetFormula(FormulaGrammar::GRAM_NATIVE);
        CPPUNIT_ASSERT_EQUAL(u"=1plus2,5"_ustr, aReconstructed);
        m_pDoc->SetFormula(aPosition, aReconstructed, FormulaGrammar::GRAM_NATIVE);
        CPPUNIT_ASSERT_EQUAL(FormulaError::OperatorExpected, m_pDoc->GetErrCode(aPosition));
        CPPUNIT_ASSERT_EQUAL(u"=1plus2,5"_ustr, m_pDoc->GetFormulaCell(aPosition)->GetFormula(
                                                    FormulaGrammar::GRAM_NATIVE));

        // The preceding operand can also be a reference, string, parenthesized
        // expression or a percentage, rather than only a number or bad name.
        for (const OUString& rFormula :
             { u"=A1,5"_ustr, u"=\"str\",5"_ustr, u"=(1),5"_ustr, u"=1%,5"_ustr, u"=1,,5"_ustr,
               u"=1,2e3,5"_ustr, u"=1,2e-3,5"_ustr, u"=1,2e3,"_ustr, u"=1,2e3,e2"_ustr,
               u"=1,,"_ustr })
            checkMalformedFormula(aPosition, rFormula, FormulaGrammar::GRAM_NATIVE,
                                  FormulaError::OperatorExpected);

        m_pDoc->SetFormula(aPosition, u"=1+2,5"_ustr, FormulaGrammar::GRAM_NATIVE);
        CPPUNIT_ASSERT_EQUAL(FormulaError::NONE, m_pDoc->GetErrCode(aPosition));
        ASSERT_DOUBLES_EQUAL(3.5, m_pDoc->GetValue(aPosition));

        m_pDoc->SetFormula(aPosition, u"=1\u202f234"_ustr, FormulaGrammar::GRAM_NATIVE);
        CPPUNIT_ASSERT(m_pDoc->GetErrCode(aPosition) != FormulaError::NONE);
        CPPUNIT_ASSERT_EQUAL(u"=1\u202f234"_ustr, m_pDoc->GetFormulaCell(aPosition)->GetFormula(
                                                      FormulaGrammar::GRAM_NATIVE));
        if (rLocale == u"fr-FR")
        {
            // This locale accepts NBSP grouping; it is part of one number,
            // rather than whitespace skipped between separate operands.
            m_pDoc->SetFormula(aPosition, u"=1\u00a0234"_ustr, FormulaGrammar::GRAM_NATIVE);
            CPPUNIT_ASSERT_EQUAL(FormulaError::NONE, m_pDoc->GetErrCode(aPosition));
            ASSERT_DOUBLES_EQUAL(1234.0, m_pDoc->GetValue(aPosition));
        }

        // English grammar still uses English numeric tokenization when a
        // repeated decimal separator requires the i18n scanner fallback.
        for (const OUString& rFormula :
             { u"=1.2e-3."_ustr, u"=1.2e-3.e2"_ustr, u"=SUM(1.2e-3.;1)"_ustr })
            checkMalformedFormula(aPosition, rFormula, FormulaGrammar::GRAM_ENGLISH);
        m_pDoc->SetFormula(aPosition, u"=1.2e-3"_ustr, FormulaGrammar::GRAM_ENGLISH);
        CPPUNIT_ASSERT_EQUAL(FormulaError::NONE, m_pDoc->GetErrCode(aPosition));
        ASSERT_DOUBLES_EQUAL(0.0012, m_pDoc->GetValue(aPosition));
        m_pDoc->SetFormula(aPosition, u"=1,234"_ustr, FormulaGrammar::GRAM_ENGLISH);
        CPPUNIT_ASSERT_EQUAL(FormulaError::NONE, m_pDoc->GetErrCode(aPosition));
        ASSERT_DOUBLES_EQUAL(1234.0, m_pDoc->GetValue(aPosition));
    }
    m_pDoc->DeleteTab(0);
}

// Valid NBSP formula whitespace must be omitted by ODF formula serialization.
CPPUNIT_TEST_FIXTURE(TestFormula2, testValidNBSPFormulasSerializeSafelyAsODFF)
{
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);
    const ScAddress aPosition(0, 0, 0);
    sc::CompileFormulaContext aOdfContext(*m_pDoc, FormulaGrammar::GRAM_ODFF);
    aOdfContext.setODFSavingVersion(SvtSaveOptions::ODFSVER_014_EXTENDED);
    for (const OUString& rFormula : { u"=1+\u00a02"_ustr, u"=SUM(\u00a01;2)"_ustr })
    {
        m_pDoc->SetFormula(aPosition, rFormula, FormulaGrammar::GRAM_ENGLISH);
        CPPUNIT_ASSERT_EQUAL(FormulaError::NONE, m_pDoc->GetErrCode(aPosition));
        ASSERT_DOUBLES_EQUAL(3.0, m_pDoc->GetValue(aPosition));
        const OUString aODFF = m_pDoc->GetFormulaCell(aPosition)->GetFormula(aOdfContext);
        CPPUNIT_ASSERT_EQUAL(sal_Int32(-1), aODFF.indexOf(u'\u00a0'));
        m_pDoc->SetFormula(aPosition, aODFF, FormulaGrammar::GRAM_ODFF);
        CPPUNIT_ASSERT_EQUAL(FormulaError::NONE, m_pDoc->GetErrCode(aPosition));
        ASSERT_DOUBLES_EQUAL(3.0, m_pDoc->GetValue(aPosition));
    }

    // Ordinary ASCII whitespace remains in the ODFF formula.
    m_pDoc->SetFormula(aPosition, u"=1+ 2"_ustr, FormulaGrammar::GRAM_ENGLISH);
    CPPUNIT_ASSERT_EQUAL(u"=1+ 2"_ustr, m_pDoc->GetFormulaCell(aPosition)->GetFormula(aOdfContext));
    m_pDoc->DeleteTab(0);
}

// Malformed numbers must keep their original spelling when formulas are rebuilt.
CPPUNIT_TEST_FIXTURE(TestFormula2, testMalformedNumericSpelling)
{
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);
    const ScAddress aPosition(1, 0, 0);
    for (const OUString& rFormula :
         { u"=1E03 .50"_ustr, u"=1e3\t002.5000"_ustr, u"=1e3.50"_ustr, u"=1.2e-3."_ustr,
           u"=1e3.e2"_ustr, u"=SUM(1E03 .50;2)"_ustr, u"={1E03 .50;2}"_ustr })
        checkMalformedFormula(aPosition, rFormula, FormulaGrammar::GRAM_ENGLISH);

    // Preserve only malformed boundaries. Operators end adjacency, and valid
    // inline arrays still merge into matrices and normalize their numbers.
    m_pDoc->SetFormula(aPosition, u"=1e3+bad"_ustr, FormulaGrammar::GRAM_ENGLISH);
    CPPUNIT_ASSERT_EQUAL(u"=1000+bad"_ustr, m_pDoc->GetFormulaCell(aPosition)->GetFormula(
                                                FormulaGrammar::GRAM_ENGLISH));
    m_pDoc->SetFormula(aPosition, u"=SUM({1e3;2};3 .50)"_ustr, FormulaGrammar::GRAM_ENGLISH);
    CPPUNIT_ASSERT_EQUAL(
        u"=SUM({1000;2};3 .50)"_ustr,
        m_pDoc->GetFormulaCell(aPosition)->GetFormula(FormulaGrammar::GRAM_ENGLISH));
    for (const OUString& rFormula : { u"=@.5"_ustr, u"=LAMBDA(x;x)(.5)"_ustr })
    {
        m_pDoc->SetFormula(aPosition, rFormula, FormulaGrammar::GRAM_ENGLISH);
        CPPUNIT_ASSERT_EQUAL(FormulaError::NONE, m_pDoc->GetErrCode(aPosition));
        ASSERT_DOUBLES_EQUAL(0.5, m_pDoc->GetValue(aPosition));
    }
    m_pDoc->DeleteTab(0);
}

// Malformed operands separated by Unicode whitespace must keep that separator.
CPPUNIT_TEST_FIXTURE(TestFormula2, testMalformedNumericWhitespace)
{
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);
    const ScAddress aPosition(1, 0, 0);
    for (const OUString& rFormula :
         { u"=1\u202f234"_ustr, u"=1\u00a0234"_ustr, u"=1E03\u202f002.5000"_ustr,
           u"=SUM(1\u202f234;2)"_ustr, u"={1\u202f234;2}"_ustr, u"=1\u202f\u00a0\u202f234"_ustr })
        checkMalformedFormula(aPosition, rFormula, FormulaGrammar::GRAM_ENGLISH);
    m_pDoc->DeleteTab(0);
}

// UNO-parsed malformed formulas must retain source text through token round-trips.
CPPUNIT_TEST_FIXTURE(TestFormula2, testMalformedNumericTokenRoundTrip)
{
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);
    const ScAddress aPosition(1, 0, 0);
    cpo::uno::Reference<css::lang::XMultiServiceFactory> xFactory(
        m_xDocShell->SfxObjectShell::GetModel(), cpo::uno::UNO_QUERY_THROW);
    cpo::uno::Reference<css::sheet::XFormulaParser> xParser(
        xFactory->createInstance(u"com.sun.star.sheet.FormulaParser"_ustr),
        cpo::uno::UNO_QUERY_THROW);
    cpo::uno::Reference<css::beans::XPropertySet> xProperties(xParser, cpo::uno::UNO_QUERY_THROW);
    xProperties->setPropertyValue(u"CompileEnglish"_ustr, cpo::uno::Any(true));
    const css::table::CellAddress aReference(0, aPosition.Col(), aPosition.Row());
    for (const OUString& rFormula :
         { u"=1E03 .50"_ustr, u"=1e3\u202f002.5000"_ustr, u"=A1\u202f.50"_ustr })
    {
        // The UNO parser returns source tokens without running the RPN compiler.
        const auto aTokens = xParser->parseFormula(rFormula, aReference);
        CPPUNIT_ASSERT_EQUAL(rFormula.copy(1), xParser->printFormula(aTokens, aReference));
        auto pCode = std::make_unique<ScTokenArray>(*m_pDoc);
        CPPUNIT_ASSERT(ScTokenConversion::ConvertToTokenArray(*m_pDoc, *pCode, aTokens));
        m_pDoc->SetFormulaCell(aPosition, new ScFormulaCell(*m_pDoc, aPosition, std::move(pCode)));
        CPPUNIT_ASSERT(m_pDoc->GetErrCode(aPosition) != FormulaError::NONE);
        CPPUNIT_ASSERT_EQUAL(
            rFormula, m_pDoc->GetFormulaCell(aPosition)->GetFormula(FormulaGrammar::GRAM_ENGLISH));
    }

    // Copying, moving and cloning must preserve source spelling and references.
    const OUString aRepresentative = u"=A1\u202f.50"_ustr;
    m_pDoc->SetFormula(aPosition, aRepresentative, FormulaGrammar::GRAM_ENGLISH);
    const ScTokenArray* pOriginal = m_pDoc->GetFormulaCell(aPosition)->GetCode();
    ScTokenArray aCopy(*pOriginal);
    ScTokenArray aMoved(std::move(aCopy));
    auto pClone = pOriginal->Clone();
    for (ScTokenArray* pArray : { &aMoved, pClone.get() })
    {
        ScCompiler aCompiler(*m_pDoc, aPosition, *pArray, FormulaGrammar::GRAM_ENGLISH);
        OUStringBuffer aBuffer;
        aCompiler.CreateStringFromTokenArray(aBuffer);
        CPPUNIT_ASSERT_EQUAL(aRepresentative.copy(1), aBuffer.makeStringAndClear());
    }

    // Preserve references as references, including in an erroneous formula.
    ScDocument aClipDoc(SCDOCMODE_CLIP);
    copyToClip(m_pDoc, ScRange(aPosition), &aClipDoc);
    const ScAddress aDestination(1, 1, 0);
    pasteOneCellFromClip(m_pDoc, ScRange(aDestination), &aClipDoc);
    CPPUNIT_ASSERT_EQUAL(
        u"=A2\u202f.50"_ustr,
        m_pDoc->GetFormulaCell(aDestination)->GetFormula(FormulaGrammar::GRAM_ENGLISH));
    ScCompiler aCompiler(*m_pDoc, aDestination, *m_pDoc->GetFormulaCell(aDestination)->GetCode(),
                         FormulaGrammar::GRAM_ODFF);
    OUStringBuffer aBuffer;
    aCompiler.CreateStringFromTokenArray(aBuffer);
    CPPUNIT_ASSERT_EQUAL(u"[.A2]\u202f.50"_ustr, aBuffer.makeStringAndClear());
    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncPERCENTOFReturnsTheShareOfTheTotal)
{
    // PERCENTOF gives the sum of a subset as a fraction of the sum of all values.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    m_pDoc->SetValue(ScAddress(0, 0, 0), 10.0);
    m_pDoc->SetValue(ScAddress(0, 1, 0), 20.0);
    m_pDoc->SetValue(ScAddress(0, 2, 0), 30.0);
    m_pDoc->SetValue(ScAddress(0, 3, 0), 40.0);
    m_pDoc->SetString(ScAddress(0, 4, 0), u"text"_ustr);

    // The amounts carry a currency format.
    SvNumberFormatter* pFormatter = m_pDoc->GetFormatTable();
    sal_uInt32 nCurrencyFormat
        = pFormatter->GetFormatIndex(NF_CURRENCY_1000DEC2, LANGUAGE_ENGLISH_US);
    ScPatternAttr aFormatAttr(m_pDoc->getCellAttributeHelper());
    aFormatAttr.ItemSetPut(SfxUInt32Item(ATTR_VALUE_FORMAT, nCurrencyFormat));
    m_pDoc->ApplyPatternAreaTab(0, 0, 0, 3, 0, aFormatAttr);

    m_pDoc->SetString(ScAddress(1, 0, 0), u"=PERCENTOF(A1:A2;A1:A4)"_ustr);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.3, m_pDoc->GetValue(ScAddress(1, 0, 0)), 1e-12);
    // The result is a plain number, whatever format the amounts carry.
    ScFormulaCell* pCell = m_pDoc->GetFormulaCell(ScAddress(1, 0, 0));
    CPPUNIT_ASSERT(pCell);
    CPPUNIT_ASSERT_EQUAL(SvNumFormatType::NUMBER, pCell->GetFormatType());

    // Text in a range adds nothing to either sum.
    m_pDoc->SetString(ScAddress(1, 1, 0), u"=PERCENTOF(A4:A5;A1:A5)"_ustr);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.4, m_pDoc->GetValue(ScAddress(1, 1, 0)), 1e-12);

    // The subset can be a single number.
    m_pDoc->SetString(ScAddress(1, 2, 0), u"=PERCENTOF(10;A1:A4)"_ustr);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.1, m_pDoc->GetValue(ScAddress(1, 2, 0)), 1e-12);

    // An array expression is evaluated as an array without array entry, so the
    // condition keeps only the values above 15 in the subset.
    m_pDoc->SetString(ScAddress(1, 3, 0), u"=PERCENTOF(A1:A4*(A1:A4>15);A1:A4)"_ustr);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.9, m_pDoc->GetValue(ScAddress(1, 3, 0)), 1e-12);

    // Empty cells sum to zero, and a zero total gives a division error.
    m_pDoc->SetString(ScAddress(1, 4, 0), u"=PERCENTOF(A1;C1:C2)"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"#DIV/0!"_ustr, m_pDoc->GetString(ScAddress(1, 4, 0)));

    // An error value in either argument gives #NUM!, whatever the error was.
    m_pDoc->SetString(ScAddress(1, 5, 0), u"=PERCENTOF(NA();A1:A4)"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"#NUM!"_ustr, m_pDoc->GetString(ScAddress(1, 5, 0)));
    m_pDoc->SetString(ScAddress(1, 6, 0), u"=PERCENTOF(A1:A4;NA())"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"#NUM!"_ustr, m_pDoc->GetString(ScAddress(1, 6, 0)));
    m_pDoc->SetString(ScAddress(3, 0, 0), u"=1/0"_ustr);
    m_pDoc->SetString(ScAddress(1, 7, 0), u"=PERCENTOF(A1;A1:D1)"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"#NUM!"_ustr, m_pDoc->GetString(ScAddress(1, 7, 0)));

    // A logical value in a range adds nothing, both a formula result and a number with a
    // boolean format.
    m_pDoc->SetString(ScAddress(4, 0, 0), u"=TRUE()"_ustr);
    m_pDoc->SetValue(ScAddress(4, 1, 0), 10.0);
    m_pDoc->SetValue(ScAddress(4, 2, 0), 1.0);
    const sal_uInt32 nBooleanFormat = pFormatter->GetFormatIndex(NF_BOOLEAN, LANGUAGE_ENGLISH_US);
    ScPatternAttr aBooleanAttr(m_pDoc->getCellAttributeHelper());
    aBooleanAttr.ItemSetPut(SfxUInt32Item(ATTR_VALUE_FORMAT, nBooleanFormat));
    m_pDoc->ApplyPatternAreaTab(4, 2, 4, 2, 0, aBooleanAttr);
    m_pDoc->SetString(ScAddress(1, 8, 0), u"=PERCENTOF(E1:E3;A1:A4)"_ustr);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.1, m_pDoc->GetValue(ScAddress(1, 8, 0)), 1e-12);

    // A logical value or a number as text given directly counts as its number.
    m_pDoc->SetString(ScAddress(1, 9, 0), u"=PERCENTOF(TRUE();4)"_ustr);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.25, m_pDoc->GetValue(ScAddress(1, 9, 0)), 1e-12);
    m_pDoc->SetString(ScAddress(1, 10, 0), u"=PERCENTOF(\"1\";4)"_ustr);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.25, m_pDoc->GetValue(ScAddress(1, 10, 0)), 1e-12);
    m_pDoc->SetString(ScAddress(1, 11, 0), u"=PERCENTOF(\"abc\";4)"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"#VALUE!"_ustr, m_pDoc->GetString(ScAddress(1, 11, 0)));

    // An empty argument counts as 0, so an empty total divides by zero.
    m_pDoc->SetString(ScAddress(1, 12, 0), u"=PERCENTOF(5;)"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"#DIV/0!"_ustr, m_pDoc->GetString(ScAddress(1, 12, 0)));

    m_pDoc->DeleteTab(0);
}

namespace
{
void insertSpillingFormula(ScDocument& rDocument, const ScAddress& rPosition,
                           const OUString& rFormula)
{
    ScMarkData aMark(rDocument.GetSheetLimits());
    aMark.SelectOneTable(rPosition.Tab());
    rDocument.InsertMatrixFormula(rPosition.Col(), rPosition.Row(), rPosition.Col(),
                                  rPosition.Row(), aMark, rFormula, nullptr,
                                  formula::FormulaGrammar::GRAM_DEFAULT,
                                  /*bDynamicArrayMaster=*/true);
    // The formula is computed when its result is first read, and the result spills at the end of
    // that computation.
    ScFormulaCell* pCell = rDocument.GetFormulaCell(rPosition);
    CPPUNIT_ASSERT(pCell);
    pCell->GetErrCode();
}

// Checks the grid that spills from rPosition: its size and the text that each of its cells shows.
// Both grids are compared as one text, rows separated by ";" and cells by ",", so a failure shows
// the whole spilled result.
void assertSpilledGrid(ScDocument& rDocument, const ScAddress& rPosition,
                       const std::vector<std::vector<OUString>>& rExpected)
{
    ScFormulaCell* pCell = rDocument.GetFormulaCell(rPosition);
    CPPUNIT_ASSERT(pCell);
    SCCOL nColumns = 0;
    SCROW nRows = 0;
    pCell->GetMatColsRows(nColumns, nRows);

    OUStringBuffer aExpected;
    for (size_t nRow = 0; nRow < rExpected.size(); ++nRow)
    {
        if (nRow > 0)
            aExpected.append(';');
        for (size_t nColumn = 0; nColumn < rExpected[nRow].size(); ++nColumn)
        {
            if (nColumn > 0)
                aExpected.append(',');
            aExpected.append(rExpected[nRow][nColumn]);
        }
    }
    OUStringBuffer aActual;
    for (SCROW nRow = 0; nRow < nRows; ++nRow)
    {
        if (nRow > 0)
            aActual.append(';');
        for (SCCOL nColumn = 0; nColumn < nColumns; ++nColumn)
        {
            if (nColumn > 0)
                aActual.append(',');
            aActual.append(rDocument.GetString(
                ScAddress(rPosition.Col() + nColumn, rPosition.Row() + nRow, rPosition.Tab())));
        }
    }
    const OUString aFormula = pCell->GetFormula();
    CPPUNIT_ASSERT_EQUAL_MESSAGE(aFormula.toUtf8().getStr(), aExpected.makeStringAndClear(),
                                 aActual.makeStringAndClear());
}

// Keys in T1:T4 and amounts in U1:U4. The keys b and B differ only in case.
void fillGroupByKeysAndAmounts(ScDocument& rDocument)
{
    rDocument.SetString(ScAddress(19, 0, 0), u"a"_ustr);
    rDocument.SetString(ScAddress(19, 1, 0), u"b"_ustr);
    rDocument.SetString(ScAddress(19, 2, 0), u"c"_ustr);
    rDocument.SetString(ScAddress(19, 3, 0), u"B"_ustr);
    rDocument.SetValue(ScAddress(20, 0, 0), 5.0);
    rDocument.SetValue(ScAddress(20, 1, 0), 10.0);
    rDocument.SetValue(ScAddress(20, 2, 0), 10.0);
    rDocument.SetValue(ScAddress(20, 3, 0), 20.0);
}

// Two key columns in T1:U3 and amounts in V1:V3. The second row spells the first key "A".
void fillGroupByTwoKeyColumns(ScDocument& rDocument)
{
    rDocument.SetString(ScAddress(19, 0, 0), u"a"_ustr);
    rDocument.SetString(ScAddress(19, 1, 0), u"A"_ustr);
    rDocument.SetString(ScAddress(19, 2, 0), u"b"_ustr);
    rDocument.SetString(ScAddress(20, 0, 0), u"x"_ustr);
    rDocument.SetString(ScAddress(20, 1, 0), u"y"_ustr);
    rDocument.SetString(ScAddress(20, 2, 0), u"x"_ustr);
    rDocument.SetValue(ScAddress(21, 0, 0), 1.0);
    rDocument.SetValue(ScAddress(21, 1, 0), 2.0);
    rDocument.SetValue(ScAddress(21, 2, 0), 3.0);
}
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncGROUPBYSumsEachGroupWithAGrandTotal)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);
    fillGroupByKeysAndAmounts(*m_pDoc);

    // The groups are sorted by key, and keys that differ only in case form one group.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 0, 0), u"=GROUPBY(T1:T4;U1:U4;SUM)"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 0, 0),
                      { { u"a"_ustr, u"5"_ustr },
                        { u"b"_ustr, u"30"_ustr },
                        { u"c"_ustr, u"10"_ustr },
                        { u"Total"_ustr, u"45"_ustr } });

    // Each value column gets its own result column. Here the keys are also the first value
    // column.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 10, 0), u"=GROUPBY(T1:T4;T1:U4;COUNTA)"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 10, 0),
                      { { u"a"_ustr, u"1"_ustr, u"1"_ustr },
                        { u"b"_ustr, u"2"_ustr, u"2"_ustr },
                        { u"c"_ustr, u"1"_ustr, u"1"_ustr },
                        { u"Total"_ustr, u"4"_ustr, u"4"_ustr } });

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncGROUPBYHeaderRow)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);
    m_pDoc->SetString(ScAddress(19, 0, 0), u"Item"_ustr);
    m_pDoc->SetString(ScAddress(20, 0, 0), u"Amount"_ustr);
    m_pDoc->SetString(ScAddress(19, 1, 0), u"a"_ustr);
    m_pDoc->SetString(ScAddress(19, 2, 0), u"b"_ustr);
    m_pDoc->SetValue(ScAddress(20, 1, 0), 1.0);
    m_pDoc->SetValue(ScAddress(20, 2, 0), 2.0);

    // Text above a number in the values is taken as a header row. With one key column the
    // header row is left out of the result.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 0, 0), u"=GROUPBY(T1:T3;U1:U3;SUM)"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 0, 0),
                      { { u"a"_ustr, u"1"_ustr },
                        { u"b"_ustr, u"2"_ustr },
                        { u"Total"_ustr, u"3"_ustr } });

    // Field headers 3 shows the header row of the data.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 10, 0), u"=GROUPBY(T1:T3;U1:U3;SUM;3)"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 10, 0),
                      { { u"Item"_ustr, u"Amount"_ustr },
                        { u"a"_ustr, u"1"_ustr },
                        { u"b"_ustr, u"2"_ustr },
                        { u"Total"_ustr, u"3"_ustr } });

    // Field headers 2 takes every row as data and shows generated names.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 20, 0), u"=GROUPBY(T2:T3;U2:U3;SUM;2)"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 20, 0),
                      { { u"Row Field 1"_ustr, u"Value 1"_ustr },
                        { u"a"_ustr, u"1"_ustr },
                        { u"b"_ustr, u"2"_ustr },
                        { u"Total"_ustr, u"3"_ustr } });

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncGROUPBYSubtotals)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);
    fillGroupByTwoKeyColumns(*m_pDoc);

    // Depth 2 adds a subtotal after each group of the first key column. A subtotal row leaves
    // the second key column empty. Every row of the group spells the first key as its first row
    // does.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 0, 0), u"=GROUPBY(T1:U3;V1:V3;SUM;;2)"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 0, 0),
                      { { u"a"_ustr, u"x"_ustr, u"1"_ustr },
                        { u"a"_ustr, u"y"_ustr, u"2"_ustr },
                        { u"a"_ustr, u""_ustr, u"3"_ustr },
                        { u"b"_ustr, u"x"_ustr, u"3"_ustr },
                        { u"b"_ustr, u""_ustr, u"3"_ustr },
                        { u"Grand Total"_ustr, u""_ustr, u"6"_ustr } });

    // A negative depth puts every total above the rows it sums.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 10, 0), u"=GROUPBY(T1:U3;V1:V3;SUM;;-2)"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 10, 0),
                      { { u"Grand Total"_ustr, u""_ustr, u"6"_ustr },
                        { u"a"_ustr, u""_ustr, u"3"_ustr },
                        { u"a"_ustr, u"x"_ustr, u"1"_ustr },
                        { u"a"_ustr, u"y"_ustr, u"2"_ustr },
                        { u"b"_ustr, u""_ustr, u"3"_ustr },
                        { u"b"_ustr, u"x"_ustr, u"3"_ustr } });

    // By default there is only the grand total, also with two key columns. Depth 0 has no totals.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 20, 0), u"=GROUPBY(T1:U3;V1:V3;SUM)"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 20, 0),
                      { { u"a"_ustr, u"x"_ustr, u"1"_ustr },
                        { u"a"_ustr, u"y"_ustr, u"2"_ustr },
                        { u"b"_ustr, u"x"_ustr, u"3"_ustr },
                        { u"Total"_ustr, u""_ustr, u"6"_ustr } });
    insertSpillingFormula(*m_pDoc, ScAddress(0, 30, 0), u"=GROUPBY(T1:U3;V1:V3;SUM;;0)"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 30, 0),
                      { { u"a"_ustr, u"x"_ustr, u"1"_ustr },
                        { u"a"_ustr, u"y"_ustr, u"2"_ustr },
                        { u"b"_ustr, u"x"_ustr, u"3"_ustr } });

    // A value sort orders every level by its subtotals, and by default it shows them. Groups
    // with the same subtotal keep the order of their keys.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 50, 0), u"=GROUPBY(T1:U3;V1:V3;SUM;;;-3)"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 50, 0),
                      { { u"a"_ustr, u"y"_ustr, u"2"_ustr },
                        { u"a"_ustr, u"x"_ustr, u"1"_ustr },
                        { u"a"_ustr, u""_ustr, u"3"_ustr },
                        { u"b"_ustr, u"x"_ustr, u"3"_ustr },
                        { u"b"_ustr, u""_ustr, u"3"_ustr },
                        { u"Grand Total"_ustr, u""_ustr, u"6"_ustr } });

    // In a table each key column sorts on its own and there are no subtotals.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 40, 0),
                          u"=GROUPBY(T1:U3;V1:V3;SUM;;;{-2;1};;1)"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 40, 0),
                      { { u"a"_ustr, u"y"_ustr, u"2"_ustr },
                        { u"a"_ustr, u"x"_ustr, u"1"_ustr },
                        { u"b"_ustr, u"x"_ustr, u"3"_ustr },
                        { u"Total"_ustr, u""_ustr, u"6"_ustr } });

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncGROUPBYSortAndFilter)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);
    fillGroupByKeysAndAmounts(*m_pDoc);

    // A negative sort entry for the value column puts the largest group first. The total stays
    // at the bottom.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 0, 0), u"=GROUPBY(T1:T4;U1:U4;SUM;;;-2)"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 0, 0),
                      { { u"b"_ustr, u"30"_ustr },
                        { u"c"_ustr, u"10"_ustr },
                        { u"a"_ustr, u"5"_ustr },
                        { u"Total"_ustr, u"45"_ustr } });

    // A negative sort entry for the key column sorts the keys in descending order.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 10, 0), u"=GROUPBY(T1:T4;U1:U4;SUM;;;-1)"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 10, 0),
                      { { u"c"_ustr, u"10"_ustr },
                        { u"b"_ustr, u"30"_ustr },
                        { u"a"_ustr, u"5"_ustr },
                        { u"Total"_ustr, u"45"_ustr } });

    // The filter leaves out the row of a, so the total only sums the rows that are left.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 20, 0),
                          u"=GROUPBY(T1:T4;U1:U4;SUM;;;;U1:U4>5)"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 20, 0),
                      { { u"b"_ustr, u"30"_ustr },
                        { u"c"_ustr, u"10"_ustr },
                        { u"Total"_ustr, u"40"_ustr } });

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncGROUPBYFunctionArgument)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);
    fillGroupByKeysAndAmounts(*m_pDoc);

    // PERCENTOF receives the values of each group and all values, so every group gets its share
    // and the total is the whole.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 0, 0), u"=GROUPBY(T1:T4;U1:U4;PERCENTOF)"_ustr);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(5.0 / 45.0, m_pDoc->GetValue(ScAddress(1, 0, 0)), 1e-12);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(30.0 / 45.0, m_pDoc->GetValue(ScAddress(1, 1, 0)), 1e-12);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(10.0 / 45.0, m_pDoc->GetValue(ScAddress(1, 2, 0)), 1e-12);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(1.0, m_pDoc->GetValue(ScAddress(1, 3, 0)), 1e-12);

    // A LAMBDA with one parameter receives the values of the group.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 10, 0),
                          u"=GROUPBY(T1:T4;U1:U4;LAMBDA(x;MAX(x)-MIN(x)))"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 10, 0),
                      { { u"a"_ustr, u"0"_ustr },
                        { u"b"_ustr, u"10"_ustr },
                        { u"c"_ustr, u"0"_ustr },
                        { u"Total"_ustr, u"15"_ustr } });

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncGROUPBYSeveralFunctions)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);
    // The results show the names of the functions as text. With label lookup a later formula
    // reads such a name as the label of the cells under it, not as the function.
    ScDocOptions aOptions = m_pDoc->GetDocOptions();
    aOptions.SetLookUpColRowNames(false);
    m_pDoc->SetDocOptions(aOptions);
    fillGroupByKeysAndAmounts(*m_pDoc);

    // Functions side by side give a result column each, under a header row with their names.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 0, 0),
                          u"=GROUPBY(T1:T4;U1:U4;HSTACK(SUM;COUNT))"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 0, 0),
                      { { u""_ustr, u"SUM"_ustr, u"COUNT"_ustr },
                        { u"a"_ustr, u"5"_ustr, u"1"_ustr },
                        { u"b"_ustr, u"30"_ustr, u"2"_ustr },
                        { u"c"_ustr, u"10"_ustr, u"1"_ustr },
                        { u"Total"_ustr, u"45"_ustr, u"4"_ustr } });

    // Functions on top of each other give every group a row each, with the names after the keys.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 10, 0),
                          u"=GROUPBY(T1:T4;U1:U4;VSTACK(SUM;COUNT))"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 10, 0),
                      { { u"a"_ustr, u"SUM"_ustr, u"5"_ustr },
                        { u"a"_ustr, u"COUNT"_ustr, u"1"_ustr },
                        { u"b"_ustr, u"SUM"_ustr, u"30"_ustr },
                        { u"b"_ustr, u"COUNT"_ustr, u"2"_ustr },
                        { u"c"_ustr, u"SUM"_ustr, u"10"_ustr },
                        { u"c"_ustr, u"COUNT"_ustr, u"1"_ustr },
                        { u"Total"_ustr, u"SUM"_ustr, u"45"_ustr },
                        { u"Total"_ustr, u"COUNT"_ustr, u"4"_ustr } });

    // A second row or column beside the functions gives their labels.
    insertSpillingFormula(
        *m_pDoc, ScAddress(0, 30, 0),
        u"=GROUPBY(T1:T4;U1:U4;VSTACK(HSTACK(SUM;COUNT);{\"Amount\";\"Rows\"}))"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 30, 0),
                      { { u""_ustr, u"Amount"_ustr, u"Rows"_ustr },
                        { u"a"_ustr, u"5"_ustr, u"1"_ustr },
                        { u"b"_ustr, u"30"_ustr, u"2"_ustr },
                        { u"c"_ustr, u"10"_ustr, u"1"_ustr },
                        { u"Total"_ustr, u"45"_ustr, u"4"_ustr } });
    insertSpillingFormula(
        *m_pDoc, ScAddress(0, 40, 0),
        u"=GROUPBY(T1:T4;U1:U4;HSTACK(VSTACK(SUM;COUNT);{\"Amount\"|\"Rows\"}))"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 40, 0),
                      { { u"a"_ustr, u"Amount"_ustr, u"5"_ustr },
                        { u"a"_ustr, u"Rows"_ustr, u"1"_ustr },
                        { u"b"_ustr, u"Amount"_ustr, u"30"_ustr },
                        { u"b"_ustr, u"Rows"_ustr, u"2"_ustr },
                        { u"c"_ustr, u"Amount"_ustr, u"10"_ustr },
                        { u"c"_ustr, u"Rows"_ustr, u"1"_ustr },
                        { u"Total"_ustr, u"Amount"_ustr, u"45"_ustr },
                        { u"Total"_ustr, u"Rows"_ustr, u"4"_ustr } });

    // Functions side by side pair up with the value columns, SUM with the amounts and MAX with the
    // doubled amounts. A sort entry counts the result columns.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 50, 0),
                          u"=GROUPBY(T1:T4;HSTACK(U1:U4;U1:U4*2);HSTACK(SUM;MAX);;;-3)"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 50, 0),
                      { { u""_ustr, u"SUM"_ustr, u"MAX"_ustr },
                        { u"b"_ustr, u"30"_ustr, u"40"_ustr },
                        { u"c"_ustr, u"10"_ustr, u"20"_ustr },
                        { u"a"_ustr, u"5"_ustr, u"10"_ustr },
                        { u"Total"_ustr, u"45"_ustr, u"40"_ustr } });

    // Functions on top of each other on several value columns show the name of the value column
    // of each row after the function names, when the field headers are shown.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 60, 0),
                          u"=GROUPBY(T1:T4;HSTACK(U1:U4;U1:U4*2);VSTACK(SUM;MAX);2)"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 60, 0),
                      { { u"Row Field 1"_ustr, u""_ustr, u""_ustr, u""_ustr },
                        { u"a"_ustr, u"SUM"_ustr, u"Value 1"_ustr, u"5"_ustr },
                        { u"a"_ustr, u"MAX"_ustr, u"Value 2"_ustr, u"10"_ustr },
                        { u"b"_ustr, u"SUM"_ustr, u"Value 1"_ustr, u"30"_ustr },
                        { u"b"_ustr, u"MAX"_ustr, u"Value 2"_ustr, u"40"_ustr },
                        { u"c"_ustr, u"SUM"_ustr, u"Value 1"_ustr, u"10"_ustr },
                        { u"c"_ustr, u"MAX"_ustr, u"Value 2"_ustr, u"20"_ustr },
                        { u"Total"_ustr, u"SUM"_ustr, u"Value 1"_ustr, u"45"_ustr },
                        { u"Total"_ustr, u"MAX"_ustr, u"Value 2"_ustr, u"40"_ustr } });

    // A LAMBDA among the functions is labeled CUSTOM.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 80, 0),
                          u"=GROUPBY(T1:T4;U1:U4;HSTACK(SUM;LAMBDA(x;MAX(x)-MIN(x))))"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 80, 0),
                      { { u""_ustr, u"SUM"_ustr, u"CUSTOM"_ustr },
                        { u"a"_ustr, u"5"_ustr, u"0"_ustr },
                        { u"b"_ustr, u"30"_ustr, u"10"_ustr },
                        { u"c"_ustr, u"10"_ustr, u"0"_ustr },
                        { u"Total"_ustr, u"45"_ustr, u"15"_ustr } });

    // A single function with its label beside it, on two value columns, gives every group one row
    // per value column.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 90, 0),
                          u"=GROUPBY(T1:T4;HSTACK(U1:U4;U1:U4*2);HSTACK(\"Amount\";SUM);2)"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 90, 0),
                      { { u"Row Field 1"_ustr, u""_ustr, u""_ustr, u""_ustr },
                        { u"a"_ustr, u"Amount"_ustr, u"Value 1"_ustr, u"5"_ustr },
                        { u"a"_ustr, u"Amount"_ustr, u"Value 2"_ustr, u"10"_ustr },
                        { u"b"_ustr, u"Amount"_ustr, u"Value 1"_ustr, u"30"_ustr },
                        { u"b"_ustr, u"Amount"_ustr, u"Value 2"_ustr, u"60"_ustr },
                        { u"c"_ustr, u"Amount"_ustr, u"Value 1"_ustr, u"10"_ustr },
                        { u"c"_ustr, u"Amount"_ustr, u"Value 2"_ustr, u"20"_ustr },
                        { u"Total"_ustr, u"Amount"_ustr, u"Value 1"_ustr, u"45"_ustr },
                        { u"Total"_ustr, u"Amount"_ustr, u"Value 2"_ustr, u"90"_ustr } });

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncGROUPBYInvalidArguments)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);
    fillGroupByKeysAndAmounts(*m_pDoc);

    const std::vector<OUString> aFormulas{
        // The keys and the values have a different number of rows.
        u"=GROUPBY(T1:T4;U1:U3;SUM)"_ustr,
        // Subtotals need a second key column.
        u"=GROUPBY(T1:T4;U1:U4;SUM;;2)"_ustr,
        u"=GROUPBY(T1:T4;U1:U4;SUM;4)"_ustr,
        // Sort entries count from 1 and stay inside the result.
        u"=GROUPBY(T1:T4;U1:U4;SUM;;;0)"_ustr,
        u"=GROUPBY(T1:T4;U1:U4;SUM;;;3)"_ustr,
        // Several sort entries may only name key columns.
        u"=GROUPBY(T1:T4;U1:U4;SUM;;;{1;2})"_ustr,
        // The filter leaves no rows.
        u"=GROUPBY(T1:T4;U1:U4;SUM;;;;T1:T4=\"z\")"_ustr,
        u"=GROUPBY(T1:T4;U1:U4;SUM;;;;;2)"_ustr,
        // A stack of functions needs one label per function, and holds one row or one column of
        // functions.
        u"=GROUPBY(T1:T4;U1:U4;VSTACK(HSTACK(SUM;COUNT);{\"a\";\"b\";\"c\"}))"_ustr,
        u"=GROUPBY(T1:T4;U1:U4;VSTACK(HSTACK(SUM;COUNT);HSTACK(MIN;MAX)))"_ustr,
        // Several functions, side by side or on top of each other, need one value column, or one
        // value column per function.
        u"=GROUPBY(T1:T4;HSTACK(U1:U4;U1:U4);HSTACK(SUM;COUNT;MAX))"_ustr,
        u"=GROUPBY(T1:T4;HSTACK(U1:U4;U1:U4);VSTACK(SUM;COUNT;MAX))"_ustr,
    };
    for (size_t nIndex = 0; nIndex < aFormulas.size(); ++nIndex)
    {
        const ScAddress aPosition(0, nIndex, 0);
        m_pDoc->SetString(aPosition, aFormulas[nIndex]);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(aFormulas[nIndex].toUtf8().getStr(), u"#VALUE!"_ustr,
                                     m_pDoc->GetString(aPosition));
    }

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncGROUPBYRecalculatesWithItsInput)
{
    // GROUPBY recalculates when its input changes, not on every change in the document. A
    // volatile function in a LAMBDA that it calls makes the formula volatile.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);
    fillGroupByKeysAndAmounts(*m_pDoc);

    insertSpillingFormula(*m_pDoc, ScAddress(0, 0, 0), u"=GROUPBY(T1:T4;U1:U4;SUM)"_ustr);
    insertSpillingFormula(*m_pDoc, ScAddress(0, 10, 0),
                          u"=GROUPBY(T1:T4;U1:U4;LAMBDA(x;SUM(x)+RAND()*0))"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"5"_ustr, m_pDoc->GetString(ScAddress(1, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"5"_ustr, m_pDoc->GetString(ScAddress(1, 10, 0)));

    const ScFormulaCell* pCell = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pCell);
    CPPUNIT_ASSERT(!pCell->GetCode()->IsRecalcModeAlways());
    const ScFormulaCell* pLambdaCell = m_pDoc->GetFormulaCell(ScAddress(0, 10, 0));
    CPPUNIT_ASSERT(pLambdaCell);
    CPPUNIT_ASSERT(pLambdaCell->GetCode()->IsRecalcModeAlways());

    // The input changes as a user edit changes it, because a volatile formula recalculates on the
    // broadcast that follows every user edit.
    m_xDocShell->GetDocFunc().SetValueCell(ScAddress(20, 0, 0), 7.0, false);
    CPPUNIT_ASSERT_EQUAL(u"7"_ustr, m_pDoc->GetString(ScAddress(1, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"7"_ustr, m_pDoc->GetString(ScAddress(1, 10, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncGROUPBYLogicalKeys)
{
    FormulaSeparatorsSwitch aSeparatorsSwitch(u";"_ustr, u","_ustr, u";"_ustr);
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);

    // TRUE and the number 1 are different keys. Logical keys sort after the numbers and the
    // text, and stay logical values in the result.
    const std::vector<OUString> aKeys{ u"=TRUE()"_ustr,  u"1"_ustr, u"b"_ustr,
                                       u"=FALSE()"_ustr, u"B"_ustr, u"=TRUE()"_ustr };
    for (SCROW nRow = 0; nRow < 6; ++nRow)
    {
        m_pDoc->SetString(ScAddress(19, nRow, 0), aKeys[nRow]);
        m_pDoc->SetValue(ScAddress(20, nRow, 0), nRow + 1);
    }
    m_pDoc->SetString(ScAddress(0, 0, 0), u"=ARRAYTOTEXT(GROUPBY(T1:T6;U1:U6;SUM);1)"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"{1,2;\"b\",8;FALSE,4;TRUE,7;\"Total\",21}"_ustr,
                         m_pDoc->GetString(ScAddress(0, 0, 0)));

    // The same holds in an array formula.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 1, 0),
                          u"=ARRAYTOTEXT(GROUPBY(T1:T6;U1:U6;SUM);1)"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"{1,2;\"b\",8;FALSE,4;TRUE,7;\"Total\",21}"_ustr,
                         m_pDoc->GetString(ScAddress(0, 1, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncGROUPBYFunctionGivingAnArray)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);
    fillGroupByKeysAndAmounts(*m_pDoc);

    // A function that gives an array for a group, instead of one value, makes the whole result
    // the #CALC! error.
    m_pDoc->SetString(ScAddress(0, 0, 0), u"=GROUPBY(T1:T4;U1:U4;LAMBDA(x;x))"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"#CALC!"_ustr, m_pDoc->GetString(ScAddress(0, 0, 0)));

    m_pDoc->DeleteTab(0);
}

namespace
{
// Regions in T1:T6, years in U1:U6 and amounts in V1:V6. North has no amount in 2023.
void fillPivotByRegionsAndYears(ScDocument& rDocument)
{
    const std::vector<std::pair<OUString, double>> aRegionsAndYears{
        { u"East"_ustr, 2023 }, { u"West"_ustr, 2023 }, { u"East"_ustr, 2024 },
        { u"West"_ustr, 2024 }, { u"East"_ustr, 2023 }, { u"North"_ustr, 2024 },
    };
    const std::vector<double> aAmounts{ 30, 20, 50, 10, 40, 5 };
    for (SCROW nRow = 0; nRow < 6; ++nRow)
    {
        rDocument.SetString(ScAddress(19, nRow, 0), aRegionsAndYears[nRow].first);
        rDocument.SetValue(ScAddress(20, nRow, 0), aRegionsAndYears[nRow].second);
        rDocument.SetValue(ScAddress(21, nRow, 0), aAmounts[nRow]);
    }
}
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncPIVOTBYCrossTable)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);
    fillPivotByRegionsAndYears(*m_pDoc);

    // The regions go down and the years across, with a Total column and a Total row. The corner
    // cell is empty, and so is the cell of a region and a year without rows.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 0, 0), u"=PIVOTBY(T1:T6;U1:U6;V1:V6;SUM)"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 0, 0),
                      { { u""_ustr, u"2023"_ustr, u"2024"_ustr, u"Total"_ustr },
                        { u"East"_ustr, u"70"_ustr, u"50"_ustr, u"120"_ustr },
                        { u"North"_ustr, u""_ustr, u"5"_ustr, u"5"_ustr },
                        { u"West"_ustr, u"20"_ustr, u"10"_ustr, u"30"_ustr },
                        { u"Total"_ustr, u"90"_ustr, u"65"_ustr, u"155"_ustr } });

    // Without row keys the result is one row of column totals, and without column keys it is
    // one column of row totals.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 10, 0), u"=PIVOTBY(;U1:U6;V1:V6;SUM)"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 10, 0),
                      { { u"2023"_ustr, u"2024"_ustr, u"Total"_ustr },
                        { u"90"_ustr, u"65"_ustr, u"155"_ustr } });
    insertSpillingFormula(*m_pDoc, ScAddress(0, 20, 0), u"=PIVOTBY(T1:T6;;V1:V6;SUM)"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 20, 0),
                      { { u"East"_ustr, u"120"_ustr },
                        { u"North"_ustr, u"5"_ustr },
                        { u"West"_ustr, u"30"_ustr },
                        { u"Total"_ustr, u"155"_ustr } });

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncPIVOTBYTotalsAndSort)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);
    fillPivotByRegionsAndYears(*m_pDoc);

    // Negative depths put the Total row at the top and the Total column on the left.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 0, 0),
                          u"=PIVOTBY(T1:T6;U1:U6;V1:V6;SUM;;-1;;-1)"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 0, 0),
                      { { u""_ustr, u"Total"_ustr, u"2023"_ustr, u"2024"_ustr },
                        { u"Total"_ustr, u"155"_ustr, u"90"_ustr, u"65"_ustr },
                        { u"East"_ustr, u"120"_ustr, u"70"_ustr, u"50"_ustr },
                        { u"North"_ustr, u"5"_ustr, u""_ustr, u"5"_ustr },
                        { u"West"_ustr, u"30"_ustr, u"20"_ustr, u"10"_ustr } });

    // The rows sort by their total, largest first, also with the Total row turned off.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 10, 0),
                          u"=PIVOTBY(T1:T6;U1:U6;V1:V6;SUM;;0;-2)"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 10, 0),
                      { { u""_ustr, u"2023"_ustr, u"2024"_ustr, u"Total"_ustr },
                        { u"East"_ustr, u"70"_ustr, u"50"_ustr, u"120"_ustr },
                        { u"West"_ustr, u"20"_ustr, u"10"_ustr, u"30"_ustr },
                        { u"North"_ustr, u""_ustr, u"5"_ustr, u"5"_ustr } });

    // With the Total column turned off there is no total to sort by, and the rows keep the order
    // of their keys.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 40, 0),
                          u"=PIVOTBY(T1:T6;U1:U6;V1:V6;SUM;;0;-2;0)"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 40, 0),
                      { { u""_ustr, u"2023"_ustr, u"2024"_ustr },
                        { u"East"_ustr, u"70"_ustr, u"50"_ustr },
                        { u"North"_ustr, u""_ustr, u"5"_ustr },
                        { u"West"_ustr, u"20"_ustr, u"10"_ustr } });

    // The column sort puts the later year first.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 20, 0),
                          u"=PIVOTBY(T1:T6;U1:U6;V1:V6;SUM;;;;;-1)"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 20, 0),
                      { { u""_ustr, u"2024"_ustr, u"2023"_ustr, u"Total"_ustr },
                        { u"East"_ustr, u"50"_ustr, u"70"_ustr, u"120"_ustr },
                        { u"North"_ustr, u"5"_ustr, u""_ustr, u"5"_ustr },
                        { u"West"_ustr, u"10"_ustr, u"20"_ustr, u"30"_ustr },
                        { u"Total"_ustr, u"65"_ustr, u"90"_ustr, u"155"_ustr } });

    // With two value columns, a second header row names them and every year gets two columns.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 30, 0),
                          u"=PIVOTBY(T1:T6;U1:U6;HSTACK(V1:V6;V1:V6*2);SUM;;;;0)"_ustr);
    assertSpilledGrid(
        *m_pDoc, ScAddress(0, 30, 0),
        { { u""_ustr, u"2023"_ustr, u"2023"_ustr, u"2024"_ustr, u"2024"_ustr },
          { u""_ustr, u"Value 1"_ustr, u"Value 2"_ustr, u"Value 1"_ustr, u"Value 2"_ustr },
          { u"East"_ustr, u"70"_ustr, u"140"_ustr, u"50"_ustr, u"100"_ustr },
          { u"North"_ustr, u""_ustr, u""_ustr, u"5"_ustr, u"10"_ustr },
          { u"West"_ustr, u"20"_ustr, u"40"_ustr, u"10"_ustr, u"20"_ustr },
          { u"Total"_ustr, u"90"_ustr, u"180"_ustr, u"65"_ustr, u"130"_ustr } });

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncPIVOTBYRelativeTo)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);
    // Products in T1:T4, countries in U1:U4 and amounts in V1:V4. The amounts make each share an
    // exact decimal.
    m_pDoc->SetString(ScAddress(19, 0, 0), u"Apples"_ustr);
    m_pDoc->SetString(ScAddress(19, 1, 0), u"Apples"_ustr);
    m_pDoc->SetString(ScAddress(19, 2, 0), u"Pears"_ustr);
    m_pDoc->SetString(ScAddress(19, 3, 0), u"Pears"_ustr);
    m_pDoc->SetString(ScAddress(20, 0, 0), u"Mexico"_ustr);
    m_pDoc->SetString(ScAddress(20, 1, 0), u"USA"_ustr);
    m_pDoc->SetString(ScAddress(20, 2, 0), u"Mexico"_ustr);
    m_pDoc->SetString(ScAddress(20, 3, 0), u"USA"_ustr);
    m_pDoc->SetValue(ScAddress(21, 0, 0), 10.0);
    m_pDoc->SetValue(ScAddress(21, 1, 0), 30.0);
    m_pDoc->SetValue(ScAddress(21, 2, 0), 30.0);
    m_pDoc->SetValue(ScAddress(21, 3, 0), 90.0);

    // By default PERCENTOF gets the column total, so every column sums to 1.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 0, 0),
                          u"=PIVOTBY(T1:T4;U1:U4;V1:V4;PERCENTOF)"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 0, 0),
                      { { u""_ustr, u"Mexico"_ustr, u"USA"_ustr, u"Total"_ustr },
                        { u"Apples"_ustr, u"0.25"_ustr, u"0.25"_ustr, u"0.25"_ustr },
                        { u"Pears"_ustr, u"0.75"_ustr, u"0.75"_ustr, u"0.75"_ustr },
                        { u"Total"_ustr, u"1"_ustr, u"1"_ustr, u"1"_ustr } });

    // Relative to 1 gives the row total, so every row sums to 1.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 10, 0),
                          u"=PIVOTBY(T1:T4;U1:U4;V1:V4;PERCENTOF;;;;;;;1)"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 10, 0),
                      { { u""_ustr, u"Mexico"_ustr, u"USA"_ustr, u"Total"_ustr },
                        { u"Apples"_ustr, u"0.25"_ustr, u"0.75"_ustr, u"1"_ustr },
                        { u"Pears"_ustr, u"0.25"_ustr, u"0.75"_ustr, u"1"_ustr },
                        { u"Total"_ustr, u"0.25"_ustr, u"0.75"_ustr, u"1"_ustr } });

    // Relative to 2 gives the grand total. A LAMBDA with two parameters gets the same values.
    insertSpillingFormula(
        *m_pDoc, ScAddress(0, 20, 0),
        u"=PIVOTBY(T1:T4;U1:U4;V1:V4;LAMBDA(part;whole;SUM(part)/SUM(whole));;;;;;;2)"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 20, 0),
                      { { u""_ustr, u"Mexico"_ustr, u"USA"_ustr, u"Total"_ustr },
                        { u"Apples"_ustr, u"0.0625"_ustr, u"0.1875"_ustr, u"0.25"_ustr },
                        { u"Pears"_ustr, u"0.1875"_ustr, u"0.5625"_ustr, u"0.75"_ustr },
                        { u"Total"_ustr, u"0.25"_ustr, u"0.75"_ustr, u"1"_ustr } });

    // Relative to 3 gives the total of the parent column group in the same row, and 4 the total
    // of the parent row group in the same column. With one key level the parent is the grand
    // total, so 3 gives the row total and 4 the column total.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 30, 0),
                          u"=PIVOTBY(T1:T4;U1:U4;V1:V4;PERCENTOF;;;;;;;3)"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 30, 0),
                      { { u""_ustr, u"Mexico"_ustr, u"USA"_ustr, u"Total"_ustr },
                        { u"Apples"_ustr, u"0.25"_ustr, u"0.75"_ustr, u"1"_ustr },
                        { u"Pears"_ustr, u"0.25"_ustr, u"0.75"_ustr, u"1"_ustr },
                        { u"Total"_ustr, u"0.25"_ustr, u"0.75"_ustr, u"1"_ustr } });
    insertSpillingFormula(*m_pDoc, ScAddress(0, 40, 0),
                          u"=PIVOTBY(T1:T4;U1:U4;V1:V4;PERCENTOF;;;;;;;4)"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 40, 0),
                      { { u""_ustr, u"Mexico"_ustr, u"USA"_ustr, u"Total"_ustr },
                        { u"Apples"_ustr, u"0.25"_ustr, u"0.25"_ustr, u"0.25"_ustr },
                        { u"Pears"_ustr, u"0.75"_ustr, u"0.75"_ustr, u"0.75"_ustr },
                        { u"Total"_ustr, u"1"_ustr, u"1"_ustr, u"1"_ustr } });

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncPIVOTBYSeveralFunctions)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);
    // The results show the names of the functions as text. With label lookup a later formula
    // reads such a name as the label of the cells under it, not as the function.
    ScDocOptions aOptions = m_pDoc->GetDocOptions();
    aOptions.SetLookUpColRowNames(false);
    m_pDoc->SetDocOptions(aOptions);
    fillPivotByRegionsAndYears(*m_pDoc);

    // Functions side by side give every column group a column each, and their names go in a header
    // row under the years.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 0, 0),
                          u"=PIVOTBY(T1:T6;U1:U6;V1:V6;HSTACK(SUM;COUNT))"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 0, 0),
                      { { u""_ustr, u"2023"_ustr, u"2023"_ustr, u"2024"_ustr, u"2024"_ustr,
                          u"Total"_ustr, u"Total"_ustr },
                        { u""_ustr, u"SUM"_ustr, u"COUNT"_ustr, u"SUM"_ustr, u"COUNT"_ustr,
                          u"SUM"_ustr, u"COUNT"_ustr },
                        { u"East"_ustr, u"70"_ustr, u"2"_ustr, u"50"_ustr, u"1"_ustr, u"120"_ustr,
                          u"3"_ustr },
                        { u"North"_ustr, u""_ustr, u""_ustr, u"5"_ustr, u"1"_ustr, u"5"_ustr,
                          u"1"_ustr },
                        { u"West"_ustr, u"20"_ustr, u"1"_ustr, u"10"_ustr, u"1"_ustr, u"30"_ustr,
                          u"2"_ustr },
                        { u"Total"_ustr, u"90"_ustr, u"3"_ustr, u"65"_ustr, u"3"_ustr,
                          u"155"_ustr, u"6"_ustr } });

    // Functions on top of each other give every row group a row each, with the names in a column
    // after the regions.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 10, 0),
                          u"=PIVOTBY(T1:T6;U1:U6;V1:V6;VSTACK(SUM;COUNT))"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 10, 0),
                      { { u""_ustr, u""_ustr, u"2023"_ustr, u"2024"_ustr, u"Total"_ustr },
                        { u"East"_ustr, u"SUM"_ustr, u"70"_ustr, u"50"_ustr, u"120"_ustr },
                        { u"East"_ustr, u"COUNT"_ustr, u"2"_ustr, u"1"_ustr, u"3"_ustr },
                        { u"North"_ustr, u"SUM"_ustr, u""_ustr, u"5"_ustr, u"5"_ustr },
                        { u"North"_ustr, u"COUNT"_ustr, u""_ustr, u"1"_ustr, u"1"_ustr },
                        { u"West"_ustr, u"SUM"_ustr, u"20"_ustr, u"10"_ustr, u"30"_ustr },
                        { u"West"_ustr, u"COUNT"_ustr, u"1"_ustr, u"1"_ustr, u"2"_ustr },
                        { u"Total"_ustr, u"SUM"_ustr, u"90"_ustr, u"65"_ustr, u"155"_ustr },
                        { u"Total"_ustr, u"COUNT"_ustr, u"3"_ustr, u"3"_ustr, u"6"_ustr } });

    // Functions side by side on two value columns pair up with them, and the function names set
    // the columns apart without a row of value names.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 50, 0),
                          u"=PIVOTBY(T1:T6;U1:U6;HSTACK(V1:V6;V1:V6*2);HSTACK(SUM;MAX);;;;0)"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 50, 0),
                      { { u""_ustr, u"2023"_ustr, u"2023"_ustr, u"2024"_ustr, u"2024"_ustr },
                        { u""_ustr, u"SUM"_ustr, u"MAX"_ustr, u"SUM"_ustr, u"MAX"_ustr },
                        { u"East"_ustr, u"70"_ustr, u"80"_ustr, u"50"_ustr, u"100"_ustr },
                        { u"North"_ustr, u""_ustr, u""_ustr, u"5"_ustr, u"10"_ustr },
                        { u"West"_ustr, u"20"_ustr, u"40"_ustr, u"10"_ustr, u"20"_ustr },
                        { u"Total"_ustr, u"90"_ustr, u"80"_ustr, u"65"_ustr, u"100"_ustr } });

    // A single function with its label beside it, on two value columns, gives every row group one
    // row per value column.
    insertSpillingFormula(
        *m_pDoc, ScAddress(0, 60, 0),
        u"=PIVOTBY(T1:T6;U1:U6;HSTACK(V1:V6;V1:V6*2);HSTACK(\"Amount\";SUM);;;;0)"_ustr);
    assertSpilledGrid(*m_pDoc, ScAddress(0, 60, 0),
                      { { u""_ustr, u""_ustr, u"2023"_ustr, u"2024"_ustr },
                        { u""_ustr, u""_ustr, u""_ustr, u""_ustr },
                        { u"East"_ustr, u"Amount"_ustr, u"70"_ustr, u"50"_ustr },
                        { u"East"_ustr, u"Amount"_ustr, u"140"_ustr, u"100"_ustr },
                        { u"North"_ustr, u"Amount"_ustr, u""_ustr, u"5"_ustr },
                        { u"North"_ustr, u"Amount"_ustr, u""_ustr, u"10"_ustr },
                        { u"West"_ustr, u"Amount"_ustr, u"20"_ustr, u"10"_ustr },
                        { u"West"_ustr, u"Amount"_ustr, u"40"_ustr, u"20"_ustr },
                        { u"Total"_ustr, u"Amount"_ustr, u"90"_ustr, u"65"_ustr },
                        { u"Total"_ustr, u"Amount"_ustr, u"180"_ustr, u"130"_ustr } });

    // PERCENTOF among several functions still compares each cell with its total.
    insertSpillingFormula(*m_pDoc, ScAddress(0, 30, 0),
                          u"=PIVOTBY(T1:T6;;V1:V6;HSTACK(SUM;PERCENTOF))"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"SUM"_ustr, m_pDoc->GetString(ScAddress(1, 30, 0)));
    CPPUNIT_ASSERT_EQUAL(u"PERCENTOF"_ustr, m_pDoc->GetString(ScAddress(2, 30, 0)));
    CPPUNIT_ASSERT_EQUAL(u"East"_ustr, m_pDoc->GetString(ScAddress(0, 31, 0)));
    CPPUNIT_ASSERT_DOUBLES_EQUAL(120.0, m_pDoc->GetValue(ScAddress(1, 31, 0)), 1e-12);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(120.0 / 155.0, m_pDoc->GetValue(ScAddress(2, 31, 0)), 1e-12);
    CPPUNIT_ASSERT_EQUAL(u"Total"_ustr, m_pDoc->GetString(ScAddress(0, 34, 0)));
    CPPUNIT_ASSERT_DOUBLES_EQUAL(1.0, m_pDoc->GetValue(ScAddress(2, 34, 0)), 1e-12);

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncPIVOTBYInvalidArguments)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);
    fillPivotByRegionsAndYears(*m_pDoc);

    const std::vector<OUString> aFormulas{
        // Both the row keys and the column keys are left out.
        u"=PIVOTBY(;;V1:V6;SUM)"_ustr,
        // The column keys have a different number of rows.
        u"=PIVOTBY(T1:T6;U1:U5;V1:V6;SUM)"_ustr,
        // Subtotals need a second key column.
        u"=PIVOTBY(T1:T6;U1:U6;V1:V6;SUM;;2)"_ustr,
        u"=PIVOTBY(T1:T6;U1:U6;V1:V6;SUM;;;;2)"_ustr,
        // Column sort entries count the column keys and the values.
        u"=PIVOTBY(T1:T6;U1:U6;V1:V6;SUM;;;;;3)"_ustr,
        u"=PIVOTBY(T1:T6;U1:U6;V1:V6;PERCENTOF;;;;;;;5)"_ustr,
    };
    for (size_t nIndex = 0; nIndex < aFormulas.size(); ++nIndex)
    {
        const ScAddress aPosition(0, nIndex, 0);
        m_pDoc->SetString(aPosition, aFormulas[nIndex]);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(aFormulas[nIndex].toUtf8().getStr(), u"#VALUE!"_ustr,
                                     m_pDoc->GetString(aPosition));
    }

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncPIVOTBYRecalculatesWithItsInput)
{
    // PIVOTBY recalculates when its input changes, not on every change in the document.
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);
    fillPivotByRegionsAndYears(*m_pDoc);

    insertSpillingFormula(*m_pDoc, ScAddress(0, 0, 0), u"=PIVOTBY(T1:T6;U1:U6;V1:V6;SUM)"_ustr);
    // East in 2023 is the first result.
    CPPUNIT_ASSERT_EQUAL(u"70"_ustr, m_pDoc->GetString(ScAddress(1, 1, 0)));
    const ScFormulaCell* pCell = m_pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pCell);
    CPPUNIT_ASSERT(!pCell->GetCode()->IsRecalcModeAlways());

    m_pDoc->SetValue(ScAddress(21, 0, 0), 35.0);
    CPPUNIT_ASSERT_EQUAL(u"75"_ustr, m_pDoc->GetString(ScAddress(1, 1, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(TestFormula2, testFuncPIVOTBYFunctionGivingAnArray)
{
    sc::AutoCalcSwitch aACSwitch(*m_pDoc, true);
    m_pDoc->InsertTab(0, u"Sheet1"_ustr);
    fillPivotByRegionsAndYears(*m_pDoc);

    // A function that gives an array for a cell, instead of one value, makes the whole result
    // the #CALC! error.
    m_pDoc->SetString(ScAddress(0, 0, 0), u"=PIVOTBY(T1:T6;U1:U6;V1:V6;LAMBDA(x;x))"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"#CALC!"_ustr, m_pDoc->GetString(ScAddress(0, 0, 0)));
    m_pDoc->SetString(ScAddress(1, 0, 0), u"=ERROR.TYPE(A1)"_ustr);
    CPPUNIT_ASSERT_EQUAL(14.0, m_pDoc->GetValue(ScAddress(1, 0, 0)));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
