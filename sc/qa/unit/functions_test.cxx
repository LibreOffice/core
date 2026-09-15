/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "functions_test.hxx"
#include <tools/stream.hxx>
#include <unotools/tempfile.hxx>
#include <sfx2/docfile.hxx>
#include <sfx2/docfilt.hxx>
#include <document.hxx>

#include <rtl/math.hxx>

FunctionsTest::FunctionsTest():
    ScFilterTestBase()
{
}

void FunctionsTest::checkResults(std::u16string_view rURL, const ScDocShellRef &rDocShRef, bool bExport)
{
    rDocShRef->DoHardRecalc();

    ScDocument& rDoc = rDocShRef->GetDocument();
    bool bSkip = false;

    if(!rtl::math::approxEqual(1.0, rDoc.GetValue(1, 2, 0)))
    {
        // Cell B3 in Sheet1 has the cumulative success/failure result.
        // Try to find the actual failure.
        for(SCTAB tab = 1; tab <= rDoc.GetMaxTableNumber(); ++tab)
        {
            // Column "Function" has the result value, column "Expected" has the expected
            // value, Column "Correct" has the check result (1 or 0), column "FunctionString" has
            // the formula text.

            SCCOL nExpectedCol = 0;
            SCCOL nCorrectCol = 0;
            SCCOL nFunctStringCol = 0;
            for(SCCOL col = 0; col <= rDoc.MaxCol(); ++col)
            {
                if(rDoc.GetString(col, 0, tab) == "Expected")
                    nExpectedCol = col;
                else if(rDoc.GetString(col, 0, tab) == "Correct")
                    nCorrectCol = col;
                else if(rDoc.GetString(col, 0, tab) == "FunctionString")
                {
                    nFunctStringCol = col;
                    break; // Should be the last one
                }
            }

            // Ignore sheets without the Expected/Correct/FunctionString columns
            // when a formula is known to fail at export time
            if (bSkip && !nExpectedCol && !nCorrectCol && !nFunctStringCol)
                break;

            CPPUNIT_ASSERT_MESSAGE("Column \"Expected\" not found", nExpectedCol != 0);
            CPPUNIT_ASSERT_MESSAGE("Column \"Correct\" not found", nCorrectCol != 0);
            CPPUNIT_ASSERT_MESSAGE("Column \"FunctionString\" not found", nFunctStringCol != 0);
            CPPUNIT_ASSERT_EQUAL_MESSAGE(
                    "Function columns != Expected columns", nExpectedCol, static_cast<SCCOL>(nCorrectCol - nExpectedCol));

            SCROW maxRow = rDoc.GetLastDataRow(tab, nCorrectCol, nCorrectCol, rDoc.MaxRow());
            for(SCROW row = 1; row <= maxRow; ++row)
            {
                if(!rDoc.HasData(nCorrectCol, row, tab))
                    continue;
                if (!rtl::math::approxEqual(1.0, rDoc.GetValue(nCorrectCol, row, tab)))
                {
                    OUString aFunction(rDoc.GetString(nFunctStringCol, row, tab));
                    if (bExport && maIgnoredExportFunctions.contains(aFunction))
                    {
                        bSkip = true;
                        continue;
                    }

                    OUStringBuffer result;
                    OUStringBuffer expected;
                    for (SCCOL nOffset = 0; nOffset < nExpectedCol; ++ nOffset)
                    {
                        if (rDoc.HasValueData(nExpectedCol + nOffset, row, tab))
                        {
                            // snprintf provides requested precision, unlike OUString::number, which
                            // rounds to 15 decimals
                            char buf[25];
                            int len = snprintf(buf, 25, "%.17G", rDoc.GetValue(0 + nOffset, row, tab));
                            result.append( OUString::createFromAscii(std::string_view(buf, len)) );
                            len = snprintf(buf, 25, "%.17G", rDoc.GetValue(nExpectedCol + nOffset, row, tab));
                            expected.append( OUString::createFromAscii(std::string_view(buf, len)) );
                        }
                        else
                        {
                            result.append(rDoc.GetString(0 + nOffset, row, tab));
                            expected.append(rDoc.GetString(nExpectedCol + nOffset, row, tab));
                        }

                        if (nOffset < nExpectedCol - 1)
                        {
                            result.append(", ");
                            expected.append(", ");
                        }
                    }
                    CPPUNIT_FAIL( OUString( "Testing " + OUString::Concat(rURL) + " failed, "
                                + rDoc.GetAllTableNames()[tab] + ".A" + OUString::number(row+1)
                                + " \'" + aFunction + "\'"
                                " result: '" + result
                                + "', expected: '" + expected + "'")
                            .toUtf8().getStr());
                }
            }
        }
    }
    if (!bSkip)
        CPPUNIT_ASSERT_DOUBLES_EQUAL(1.0, rDoc.GetValue(1, 2, 0), 1e-14);
}

bool FunctionsTest::load(const OUString& rFilter, const OUString& rURL,
        const OUString& rUserData, SfxFilterFlags nFilterFlags,
        SotClipboardFormatId nClipboardID,
        unsigned int nFilterVersion)
{
    ScDocShellRef xDocShRef = loadDoc(rURL, rFilter, rUserData,
        OUString(), nFilterFlags, nClipboardID, nFilterVersion );
    CPPUNIT_ASSERT(xDocShRef.is());

    checkResults(rURL, xDocShRef, /*bExport*/ false);

    auto pExportFilter
        = std::make_shared<SfxFilter>(rFilter, OUString(), nFilterFlags, nClipboardID, OUString(),
                                      OUString(), rUserData, "private:factory/scalc");
    pExportFilter->SetVersion(nFilterVersion);

    // Save the document
    utl::TempFileNamed aTempFile;
    aTempFile.EnableKillingFile();
    SfxMedium aDstMed(aTempFile.GetURL(), StreamMode::STD_WRITE);
    aDstMed.SetFilter(pExportFilter);
    CPPUNIT_ASSERT(xDocShRef->DoSaveAs(aDstMed));
    xDocShRef->DoClose();

    // Reopen it again
    xDocShRef = loadDoc(aTempFile.GetURL(), rFilter, rUserData,
        OUString(), nFilterFlags, nClipboardID, nFilterVersion );
    CPPUNIT_ASSERT(xDocShRef.is());

    checkResults(aTempFile.GetURL(), xDocShRef, /*bExport*/ true);

    xDocShRef->DoClose();

    return true;
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
