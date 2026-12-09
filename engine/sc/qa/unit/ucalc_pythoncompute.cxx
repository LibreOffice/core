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

// Calc with the =PY() add-in. Module_sc.mk builds this test only with Python compute on Linux.

#include "helper/qahelper.hxx"

#include <document.hxx>
#include <formulacell.hxx>

#include <bridge.h>
#include <formula/errorcodes.hxx>
#include <tools/json_writer.hxx>
#include <vcl/scheduler.hxx>
#include <vcl/svapp.hxx>

#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>

#include <memory>
#include <sstream>
#include <stdlib.h>
#include <string>
#include <string_view>

class PythonComputeTest : public ScUcalcTestBase
{
};

namespace
{
int countRequest(void* pUserData, const char* pJson, int32_t nLen)
{
    // The kit's callback writes a socket: never under Solar. (An assert would be swallowed
    // by take_requests; refusing makes the emit count fail instead.)
    if (Application::GetSolarMutex().IsCurrentThread())
        return 0;
    auto* pLast = static_cast<std::string*>(pUserData);
    pLast->assign(pJson, nLen);
    return 1;
}

/// Takes the queued requests as the kit does and returns how many there were. rLast gets the
/// last one.
int takeRequests(std::string& rLast)
{
    SolarMutexReleaser aReleaser; // take_requests must run without Solar
    return pythoncompute_take_requests(countRequest, &rLast);
}

/// The "id" of a request, read with a real JSON parser.
std::string requestId(const std::string& rJson)
{
    std::stringstream aStream(rJson);
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    return aTree.get<std::string>("id");
}

/// Takes the one queued request and returns its id. Fails if not exactly one is queued.
std::string takeOneRequestId()
{
    std::string aLast;
    CPPUNIT_ASSERT_EQUAL(1, takeRequests(aLast));
    return requestId(aLast);
}

/// Hands rReply to the add-in, as the kit does with a result from coolwsd.
void complete(const OString& rReply)
{
    SolarMutexReleaser aReleaser; // complete takes Solar itself
    CPPUNIT_ASSERT_EQUAL(1, pythoncompute_complete(rReply.getStr(), rReply.getLength()));
}

/// Takes the one queued request and answers it with fResult as an ok result.
void completeOk(double fResult)
{
    tools::JsonWriter aWriter;
    aWriter.put("id", takeOneRequestId());
    aWriter.put("status", "ok");
    aWriter.put("result", fResult);
    complete(aWriter.finishAndGetAsOString());
}

/// Takes the one queued request and answers it with the text sResult as an ok result.
void completeOk(std::string_view sResult)
{
    tools::JsonWriter aWriter;
    aWriter.put("id", takeOneRequestId());
    aWriter.put("status", "ok");
    aWriter.put("result", sResult);
    complete(aWriter.finishAndGetAsOString());
}

// The AddIn only queues requests when the Online kit brokers them (kit/Kit.cpp).
struct KitBrokers
{
    KitBrokers() { setenv("COOL_PYTHON_COMPUTE", "1", 1); }
    ~KitBrokers() { unsetenv("COOL_PYTHON_COMPUTE"); }
};

struct ResetAddIn
{
    ~ResetAddIn() { pythoncompute_reset_for_tests(); } // also if an assert fails
};
}

CPPUNIT_TEST_FIXTURE(PythonComputeTest, testPythonComputeErrorNoStorm)
{
    // A real cell and Calc's own ScAddInListener. After an error result, recalcs and
    // scheduler idle inside the retry window send no new request.
    KitBrokers aKitBrokers;

    // Enter a =PY() cell and interpret it.
    m_pDoc->InsertTab(0, u"Py"_ustr);
    const ScAddress aA1(0, 0, 0);
    m_pDoc->SetString(aA1, u"=PY(\"result=1\")"_ustr);
    m_pDoc->CalcAll();

    ResetAddIn aReset;

    // Take the queued requests, as the kit does.
    std::string aLast;
    int nEmits = takeRequests(aLast);
    // CalcAll interpreted A1 once; its one =PY() call queued one request.
    CPPUNIT_ASSERT_EQUAL(1, nEmits);
    const std::string aId = requestId(aLast);
    CPPUNIT_ASSERT(aId.starts_with("py-"));

    // Answer with a transient error, as coolwsd does for its own errors (transport, timeout).
    tools::JsonWriter aWriter;
    aWriter.put("id", aId);
    aWriter.put("status", "error");
    aWriter.put("error", "boom");
    aWriter.put("transient", true);
    complete(aWriter.finishAndGetAsOString());

    // Recalculate many times inside the retry window (seconds; this loop takes milliseconds).
    for (int i = 0; i < 20; ++i)
    {
        Scheduler::ProcessEventsToIdle();
        m_pDoc->CalcAll();
        nEmits += takeRequests(aLast);
    }
    // Still 1: a transient error is cached, and the same code is not sent again until the retry
    // window (kRetryAfterMs in bridge.cxx) is over. Each CalcAll interpreted A1, but getPy()
    // returned the cached result, which holds #VALUE!, without queuing a request.
    CPPUNIT_ASSERT_EQUAL(1, nEmits);
    // A service error shows as #VALUE! (anyjson.cxx jsonResultToAny).
    CPPUNIT_ASSERT_EQUAL(u"#VALUE!"_ustr, m_pDoc->GetString(aA1));

    // Control: once the window is over, the next CalcAll sends the request again.
    pythoncompute_set_retry_ms_for_tests(0);
    m_pDoc->CalcAll();
    nEmits += takeRequests(aLast);
    CPPUNIT_ASSERT_EQUAL(2, nEmits);

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(PythonComputeTest, testPythonComputeBusy)
{
    // A =PY() cell that waits for its result has the Busy error, shown as #BUSY!. A finished
    // result that is the text #BUSY! is that text. A formula that uses a waiting cell is Busy,
    // and so is a LAMBDA body that calls =PY().
    KitBrokers aKitBrokers;
    ResetAddIn aReset;

    // Enter a =PY() cell whose result is the text #BUSY!, and a formula that uses it.
    m_pDoc->InsertTab(0, u"Py"_ustr);
    const ScAddress aA1(0, 0, 0);
    const ScAddress aB1(1, 0, 0);
    m_pDoc->SetString(aA1, u"=PY(\"result='#BUSY!'\")"_ustr);
    m_pDoc->SetString(aB1, u"=A1+1"_ustr);
    m_pDoc->CalcAll();

    // A1 has sent its request and waits: it has the Busy error, and so does B1.
    CPPUNIT_ASSERT_EQUAL(u"#BUSY!"_ustr, m_pDoc->GetString(aA1));
    CPPUNIT_ASSERT_EQUAL(FormulaError::Busy, m_pDoc->GetErrCode(aA1));
    CPPUNIT_ASSERT_EQUAL(FormulaError::Busy, m_pDoc->GetErrCode(aB1));

    {
        // A clone of a Busy cell is Busy. Only the original listens for the result, so a clone
        // is dirty, except in a clipboard document.
        const ScFormulaCell* pOriginal = m_pDoc->GetFormulaCell(aA1);
        CPPUNIT_ASSERT(pOriginal);
        CPPUNIT_ASSERT(!pOriginal->GetDirty());
        std::unique_ptr<ScFormulaCell> pClone(pOriginal->Clone());
        CPPUNIT_ASSERT(pClone->GetDirty());
        ScDocument aClipDoc(SCDOCMODE_CLIP);
        ScFormulaCell aClipClone(*pOriginal, aClipDoc, aA1);
        CPPUNIT_ASSERT_EQUAL(FormulaError::Busy, aClipClone.GetErrCode());
        CPPUNIT_ASSERT(!aClipClone.GetDirty());
    }

    // Answer A1's request with the text #BUSY!. A1 shows the same text, but now as a string
    // with no error.
    completeOk("#BUSY!");
    Scheduler::ProcessEventsToIdle();
    m_pDoc->CalcAll();
    CPPUNIT_ASSERT_EQUAL(u"#BUSY!"_ustr, m_pDoc->GetString(aA1));
    CPPUNIT_ASSERT_EQUAL(FormulaError::NONE, m_pDoc->GetErrCode(aA1));

    // Enter a LAMBDA whose body calls =PY(). The cell is Busy until the result comes.
    const ScAddress aA2(0, 1, 0);
    m_pDoc->SetString(aA2, u"=LAMBDA(a; PY(\"result=2\"))(1)"_ustr);
    m_pDoc->CalcAll();
    CPPUNIT_ASSERT_EQUAL(u"#BUSY!"_ustr, m_pDoc->GetString(aA2));
    CPPUNIT_ASSERT_EQUAL(FormulaError::Busy, m_pDoc->GetErrCode(aA2));

    // Answer the request. The cell gets the value.
    completeOk(2);
    Scheduler::ProcessEventsToIdle();
    m_pDoc->CalcAll();
    CPPUNIT_ASSERT_EQUAL(FormulaError::NONE, m_pDoc->GetErrCode(aA2));
    CPPUNIT_ASSERT_EQUAL(2.0, m_pDoc->GetValue(aA2));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(PythonComputeTest, testPythonComputeBusyTwoCalls)
{
    // Busy ends the interpretation of a formula like any error: the second =PY() call of a
    // formula sends its request once the first call has its result.
    KitBrokers aKitBrokers;
    ResetAddIn aReset;

    // Enter a formula with two =PY() calls. The first call is Busy, so the cell is Busy.
    m_pDoc->InsertTab(0, u"Py"_ustr);
    const ScAddress aA1(0, 0, 0);
    m_pDoc->SetString(aA1, u"=PY(\"result=1\")+PY(\"result=2\")"_ustr);
    m_pDoc->CalcAll();
    CPPUNIT_ASSERT_EQUAL(FormulaError::Busy, m_pDoc->GetErrCode(aA1));

    // Answer the first call, the only request queued. Now the second call is Busy.
    completeOk(1);
    Scheduler::ProcessEventsToIdle();
    m_pDoc->CalcAll();
    CPPUNIT_ASSERT_EQUAL(FormulaError::Busy, m_pDoc->GetErrCode(aA1));

    // Answer the second call. The cell gets the sum.
    completeOk(2);
    Scheduler::ProcessEventsToIdle();
    m_pDoc->CalcAll();
    CPPUNIT_ASSERT_EQUAL(3.0, m_pDoc->GetValue(aA1));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(PythonComputeTest, testPythonComputeBusyDependents)
{
    // A Busy cell is Busy in every formula that uses it: through a single reference, a range, a
    // chain, and from another sheet. When its result comes, each of them is dirty and gets its
    // value with no full recalculation.
    KitBrokers aKitBrokers;
    ResetAddIn aReset;

    // A2 is a =PY() cell between two values. The formulas in row 1 and on sheet Other use it.
    m_pDoc->InsertTab(0, u"Py"_ustr);
    m_pDoc->InsertTab(1, u"Other"_ustr);
    const ScAddress aA1(0, 0, 0);
    const ScAddress aA2(0, 1, 0);
    const ScAddress aA3(0, 2, 0);
    const ScAddress aB1(1, 0, 0);
    const ScAddress aC1(2, 0, 0);
    const ScAddress aD1(3, 0, 0);
    const ScAddress aOtherA1(0, 0, 1);
    m_pDoc->SetValue(aA1, 1.0);
    m_pDoc->SetString(aA2, u"=PY(\"result=2\")"_ustr);
    m_pDoc->SetValue(aA3, 3.0);
    m_pDoc->SetString(aB1, u"=A2+1"_ustr);
    m_pDoc->SetString(aC1, u"=SUM(A1:A3)"_ustr);
    m_pDoc->SetString(aD1, u"=C1*2"_ustr);
    m_pDoc->SetString(aOtherA1, u"=SUM($Py.A1:A3)"_ustr);
    m_pDoc->CalcAll();

    // A2 waits for its result, and every formula that uses it is Busy.
    CPPUNIT_ASSERT_EQUAL(FormulaError::Busy, m_pDoc->GetErrCode(aA2));
    CPPUNIT_ASSERT_EQUAL(FormulaError::Busy, m_pDoc->GetErrCode(aB1));
    CPPUNIT_ASSERT_EQUAL(FormulaError::Busy, m_pDoc->GetErrCode(aC1));
    CPPUNIT_ASSERT_EQUAL(FormulaError::Busy, m_pDoc->GetErrCode(aD1));
    CPPUNIT_ASSERT_EQUAL(FormulaError::Busy, m_pDoc->GetErrCode(aOtherA1));

    // Answer A2's request.
    completeOk(2);

    // No CalcAll: the result marks the dependents dirty, and reading a cell interprets it.
    CPPUNIT_ASSERT_EQUAL(2.0, m_pDoc->GetValue(aA2));
    CPPUNIT_ASSERT_EQUAL(3.0, m_pDoc->GetValue(aB1));
    CPPUNIT_ASSERT_EQUAL(6.0, m_pDoc->GetValue(aC1));
    CPPUNIT_ASSERT_EQUAL(12.0, m_pDoc->GetValue(aD1));
    CPPUNIT_ASSERT_EQUAL(6.0, m_pDoc->GetValue(aOtherA1));

    m_pDoc->DeleteTab(1);
    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(PythonComputeTest, testPythonComputeBusyRangeArg)
{
    // A =PY() call whose range argument holds a Busy cell is Busy and sends no request. Once
    // that cell has its result, the call sends its request.
    KitBrokers aKitBrokers;
    ResetAddIn aReset;

    // A2 is a =PY() cell between two values. B1 passes A1:A3 to another =PY() call.
    m_pDoc->InsertTab(0, u"Py"_ustr);
    const ScAddress aA1(0, 0, 0);
    const ScAddress aA2(0, 1, 0);
    const ScAddress aA3(0, 2, 0);
    const ScAddress aB1(1, 0, 0);
    m_pDoc->SetValue(aA1, 1.0);
    m_pDoc->SetString(aA2, u"=PY(\"result=2\")"_ustr);
    m_pDoc->SetValue(aA3, 3.0);
    m_pDoc->SetString(aB1, u"=PY(\"result=sum(data)\";A1:A3)"_ustr);
    m_pDoc->CalcAll();

    // The range holds the Busy A2, so B1 is Busy too.
    CPPUNIT_ASSERT_EQUAL(FormulaError::Busy, m_pDoc->GetErrCode(aA2));
    CPPUNIT_ASSERT_EQUAL(FormulaError::Busy, m_pDoc->GetErrCode(aB1));
    CPPUNIT_ASSERT_EQUAL(u"#BUSY!"_ustr, m_pDoc->GetString(aB1));

    // Answer A2's request. completeOk() fails unless exactly one request is queued, so B1 has
    // sent none.
    completeOk(2);
    CPPUNIT_ASSERT_EQUAL(2.0, m_pDoc->GetValue(aA2));

    // Reading B1 interprets it. The range is complete now, so B1 sends its request and waits.
    CPPUNIT_ASSERT_EQUAL(FormulaError::Busy, m_pDoc->GetErrCode(aB1));

    // Answer B1's request. B1 gets the value.
    completeOk(6);
    CPPUNIT_ASSERT_EQUAL(FormulaError::NONE, m_pDoc->GetErrCode(aB1));
    CPPUNIT_ASSERT_EQUAL(6.0, m_pDoc->GetValue(aB1));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_TEST_FIXTURE(PythonComputeTest, testPythonComputeErrorRangeArg)
{
    // A range argument that holds an error other than Busy is still Err:504, and the add-in is
    // not called.
    KitBrokers aKitBrokers;
    ResetAddIn aReset;

    // A1:A2 holds a value and #N/A. B1 passes A1:A2 to a =PY() call.
    m_pDoc->InsertTab(0, u"Py"_ustr);
    const ScAddress aB1(1, 0, 0);
    m_pDoc->SetValue(ScAddress(0, 0, 0), 1.0);
    m_pDoc->SetString(ScAddress(0, 1, 0), u"=NA()"_ustr);
    m_pDoc->SetString(aB1, u"=PY(\"result=1\";A1:A2)"_ustr);
    m_pDoc->CalcAll();

    // B1 is Err:504, not Busy, and no request is queued.
    CPPUNIT_ASSERT_EQUAL(FormulaError::IllegalParameter, m_pDoc->GetErrCode(aB1));
    std::string aLast;
    CPPUNIT_ASSERT_EQUAL(0, takeRequests(aLast));

    m_pDoc->DeleteTab(0);
}

// SUM over a =PY() call returning a numeric list should add every element, not only the first.
CPPUNIT_TEST_FIXTURE(PythonComputeTest, testPythonComputeListInSum)
{
    KitBrokers aKitBrokers;
    ResetAddIn aReset;

    // Enter a formula that sums a =PY() call.
    m_pDoc->InsertTab(0, u"Py"_ustr);
    const ScAddress aA1(0, 0, 0);
    m_pDoc->SetString(aA1, u"=SUM(PY(\"result=[2,3]\"))"_ustr);
    m_pDoc->CalcAll();
    CPPUNIT_ASSERT_EQUAL(FormulaError::Busy, m_pDoc->GetErrCode(aA1));

    // Answer the request with [2, 3].
    tools::JsonWriter aWriter;
    aWriter.put("id", takeOneRequestId());
    aWriter.put("status", "ok");
    {
        auto aResult = aWriter.startArray("result");
        aWriter.putSimpleValue(2);
        aWriter.putSimpleValue(3);
    }
    complete(aWriter.finishAndGetAsOString());
    Scheduler::ProcessEventsToIdle();
    m_pDoc->CalcAll();

    CPPUNIT_ASSERT_EQUAL(FormulaError::NONE, m_pDoc->GetErrCode(aA1));
    CPPUNIT_ASSERT_EQUAL(5.0, m_pDoc->GetValue(aA1));

    m_pDoc->DeleteTab(0);
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
