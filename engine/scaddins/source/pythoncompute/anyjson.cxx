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

#include "anyjson.hxx"

#include <comphelper/sequence.hxx>
#include <cpo/uno/Sequence.hxx>
#include <orcus/json_parser.hpp>
#include <rtl/textcvt.h>
#include <rtl/ustring.hxx>
#include <sal/log.hxx>
#include <tools/json_writer.hxx>

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace co::pythoncompute;

cpo::uno::Any co::pythoncompute::makeFormulaErrorAny(FormulaError e)
{
    // Prefer void for #N/A — SetResult maps TypeClass_VOID → NotAvailable.
    if (e == FormulaError::NotAvailable)
        return cpo::uno::Any();
    return cpo::uno::Any(CreateDoubleError(e));
}

namespace
{
/** Detect 1×N or N×1 nested sequences and flatten to a 1D JSON array. */
template <typename T>
bool tryFlattenRowOrCol(const cpo::uno::Sequence<cpo::uno::Sequence<T>>& aGrid,
                        cpo::uno::Sequence<T>& rFlat)
{
    const sal_Int32 nRows = aGrid.getLength();
    if (nRows <= 0)
        return false;
    if (nRows == 1)
    {
        rFlat = aGrid[0];
        return true;
    }
    for (sal_Int32 r = 0; r < nRows; ++r)
    {
        if (aGrid[r].getLength() != 1)
            return false;
    }
    rFlat.realloc(nRows);
    auto* p = rFlat.getArray();
    for (sal_Int32 r = 0; r < nRows; ++r)
        p[r] = aGrid[r][0];
    return true;
}

void writeAnyValue(tools::JsonWriter& rWriter, const cpo::uno::Any& aValue,
                   std::optional<std::string_view> oName = std::nullopt);

template <typename Fn>
void withArray(tools::JsonWriter& rWriter, std::optional<std::string_view> oName, Fn fn)
{
    if (oName)
    {
        auto aArr = rWriter.startArray(*oName);
        fn();
    }
    else
    {
        auto aArr = rWriter.startAnonArray();
        fn();
    }
}

void writeNull(tools::JsonWriter& rWriter, std::optional<std::string_view> oName)
{
    if (oName)
    {
        std::string field = "\"";
        field += *oName;
        field += "\": null";
        rWriter.putRaw(field);
    }
    else
        rWriter.putRaw("null");
}

/** A numeric Any as double. Any's own >>= (double&) does not take the 64-bit integer
 *  types, so they are read as such and converted here. */
double numericAnyToDouble(const cpo::uno::Any& aValue)
{
    switch (aValue.getValueTypeClass())
    {
        case cpo::uno::TypeClass_HYPER:
        {
            sal_Int64 n = 0;
            aValue >>= n;
            return static_cast<double>(n);
        }
        case cpo::uno::TypeClass_UNSIGNED_HYPER:
        {
            sal_uInt64 n = 0;
            aValue >>= n;
            return static_cast<double>(n);
        }
        default:
        {
            double f = 0.0;
            aValue >>= f;
            return f;
        }
    }
}

void writeNumber(tools::JsonWriter& rWriter, std::optional<std::string_view> oName, double f)
{
    if (std::isnan(f) || std::isinf(f))
        writeNull(rWriter, oName);
    else if (oName)
        rWriter.put(*oName, f);
    else
        rWriter.putSimpleValue(f);
}

void writeSequenceElements(tools::JsonWriter& rWriter,
                           const cpo::uno::Sequence<cpo::uno::Any>& aSeq)
{
    for (sal_Int32 i = 0; i < aSeq.getLength(); ++i)
        writeAnyValue(rWriter, aSeq[i]);
}

void writeAnyGrid(tools::JsonWriter& rWriter,
                  const cpo::uno::Sequence<cpo::uno::Sequence<cpo::uno::Any>>& aGrid,
                  std::optional<std::string_view> oName)
{
    cpo::uno::Sequence<cpo::uno::Any> aRowCol;
    if (tryFlattenRowOrCol(aGrid, aRowCol))
    {
        withArray(rWriter, oName, [&]() { writeSequenceElements(rWriter, aRowCol); });
        return;
    }
    withArray(rWriter, oName, [&]() {
        for (sal_Int32 r = 0; r < aGrid.getLength(); ++r)
        {
            auto aInner = rWriter.startAnonArray();
            writeSequenceElements(rWriter, aGrid[r]);
        }
    });
}

void writeDoubleGrid(tools::JsonWriter& rWriter,
                     const cpo::uno::Sequence<cpo::uno::Sequence<double>>& aGrid,
                     std::optional<std::string_view> oName)
{
    cpo::uno::Sequence<double> aRowCol;
    if (tryFlattenRowOrCol(aGrid, aRowCol))
    {
        withArray(rWriter, oName, [&]() {
            for (sal_Int32 i = 0; i < aRowCol.getLength(); ++i)
                writeNumber(rWriter, std::nullopt, aRowCol[i]);
        });
        return;
    }
    withArray(rWriter, oName, [&]() {
        for (sal_Int32 r = 0; r < aGrid.getLength(); ++r)
        {
            auto aInner = rWriter.startAnonArray();
            for (sal_Int32 c = 0; c < aGrid[r].getLength(); ++c)
                writeNumber(rWriter, std::nullopt, aGrid[r][c]);
        }
    });
}

void writeAnyValue(tools::JsonWriter& rWriter, const cpo::uno::Any& aValue,
                   std::optional<std::string_view> oName)
{
    if (!aValue.hasValue())
    {
        writeNull(rWriter, oName);
        return;
    }

    switch (aValue.getValueTypeClass())
    {
        case cpo::uno::TypeClass_BOOLEAN:
        {
            bool b = false;
            aValue >>= b;
            if (oName)
                rWriter.put(*oName, b);
            else
                rWriter.putRaw(b ? "true" : "false");
            return;
        }
        case cpo::uno::TypeClass_BYTE:
        case cpo::uno::TypeClass_SHORT:
        case cpo::uno::TypeClass_UNSIGNED_SHORT:
        case cpo::uno::TypeClass_LONG:
        case cpo::uno::TypeClass_UNSIGNED_LONG:
        case cpo::uno::TypeClass_HYPER:
        case cpo::uno::TypeClass_UNSIGNED_HYPER:
        case cpo::uno::TypeClass_FLOAT:
        case cpo::uno::TypeClass_DOUBLE:
            writeNumber(rWriter, oName, numericAnyToDouble(aValue));
            return;
        case cpo::uno::TypeClass_STRING:
        {
            OUString s;
            aValue >>= s;
            if (oName)
                rWriter.put(*oName, s);
            else
                rWriter.putSimpleValue(s);
            return;
        }
        case cpo::uno::TypeClass_SEQUENCE:
        {
            // Calc ranges arrive as Sequence<Sequence<Any>> — try grids first.
            // Sequence<Any> is a distinct UNO type and must not gate grids.
            cpo::uno::Sequence<cpo::uno::Sequence<cpo::uno::Any>> aGrid;
            if (aValue >>= aGrid)
            {
                writeAnyGrid(rWriter, aGrid, oName);
                return;
            }
            cpo::uno::Sequence<cpo::uno::Sequence<double>> aDGrid;
            if (aValue >>= aDGrid)
            {
                writeDoubleGrid(rWriter, aDGrid, oName);
                return;
            }
            cpo::uno::Sequence<cpo::uno::Any> aFlat;
            if (aValue >>= aFlat)
            {
                withArray(rWriter, oName, [&]() { writeSequenceElements(rWriter, aFlat); });
                return;
            }
            cpo::uno::Sequence<double> aDRow;
            if (aValue >>= aDRow)
            {
                withArray(rWriter, oName, [&]() {
                    for (sal_Int32 i = 0; i < aDRow.getLength(); ++i)
                        writeNumber(rWriter, std::nullopt, aDRow[i]);
                });
                return;
            }
            cpo::uno::Sequence<OUString> aSRow;
            if (aValue >>= aSRow)
            {
                withArray(rWriter, oName, [&]() {
                    for (sal_Int32 i = 0; i < aSRow.getLength(); ++i)
                        rWriter.putSimpleValue(aSRow[i]);
                });
                return;
            }
            break;
        }
        default:
            break;
    }
    SAL_INFO("scaddins.pythoncompute", "anyToJson: unsupported type -> null");
    writeNull(rWriter, oName);
}

// Convert promoted list elements into a 2D Any grid for ScSequenceToMatrix::CreateMixedMatrix,
// or an empty string for []. Return false if they cannot form one rectangular 2D matrix.
bool elemsToAny(const std::vector<cpo::uno::Any>& elems, cpo::uno::Any& rOut)
{
    // Map [] to an empty cell like JSON null.
    if (elems.empty())
    {
        rOut <<= OUString();
        return true;
    }
    if (elems[0].getValueTypeClass() != cpo::uno::TypeClass_SEQUENCE)
    {
        // Treat a flat scalar list as one 1×N row and reject any nested list after a scalar.
        for (const auto& e : elems)
        {
            if (e.getValueTypeClass() == cpo::uno::TypeClass_SEQUENCE)
                return false;
        }
        rOut <<= cpo::uno::Sequence<cpo::uno::Sequence<cpo::uno::Any>>{
            comphelper::containerToSequence(elems) };
        return true;
    }
    // Stack 1×N row grids of equal length into an R×N grid, rejecting anything else.
    std::vector<cpo::uno::Sequence<cpo::uno::Any>> aRows;
    aRows.reserve(elems.size());
    for (const auto& e : elems)
    {
        cpo::uno::Sequence<cpo::uno::Sequence<cpo::uno::Any>> aRowGrid;
        if (!(e >>= aRowGrid) || aRowGrid.getLength() != 1
            || (!aRows.empty() && aRowGrid[0].getLength() != aRows[0].getLength()))
            return false;
        aRows.push_back(aRowGrid[0]);
    }
    rOut <<= comphelper::containerToSequence(aRows);
    return true;
}

std::optional<cpo::uno::Any> toCellValue(const cpo::uno::Any& aIn)
{
    cpo::uno::Sequence<cpo::uno::Any> aSeq;
    if (aIn >>= aSeq)
    {
        // Map zero-column rows ([[]], [[],[]]) to an empty cell like [] and null.
        if (aSeq.hasElements()
            && std::all_of(aSeq.begin(), aSeq.end(), [](const cpo::uno::Any& e) {
                   cpo::uno::Sequence<cpo::uno::Any> aRow;
                   return (e >>= aRow) && !aRow.hasElements();
               }))
            return cpo::uno::Any(OUString());
        std::vector<cpo::uno::Any> elems;
        elems.reserve(static_cast<size_t>(aSeq.getLength()));
        for (sal_Int32 i = 0; i < aSeq.getLength(); ++i)
        {
            std::optional<cpo::uno::Any> oElem = toCellValue(aSeq[i]);
            if (!oElem)
                return std::nullopt;
            elems.push_back(std::move(*oElem));
        }
        cpo::uno::Any aGrid;
        if (!elemsToAny(elems, aGrid))
            return std::nullopt;
        return aGrid;
    }
    if (!aIn.hasValue())
        return cpo::uno::Any(OUString());
    return aIn;
}

// Max JSON nesting depth for a reply, counting its outer object.
// Deeper replies are rejected, which also bounds toCellValue's recursion.
constexpr int kMaxJsonDepth = 64;

// Decode strict UTF-8 in s to rOut. Reject overlong, surrogate, and >U+10FFFF sequences.
bool decodeUtf8(std::string_view s, OUString& rOut)
{
    return rtl_convertStringToUString(&rOut.pData, s.data(), s.size(), RTL_TEXTENCODING_UTF8,
                                      RTL_TEXTTOUNICODE_FLAGS_UNDEFINED_ERROR
                                          | RTL_TEXTTOUNICODE_FLAGS_MBUNDEFINED_ERROR
                                          | RTL_TEXTTOUNICODE_FLAGS_INVALID_ERROR);
}

// Top-level reply member currently being read.
enum class ReplyMember
{
    Other,
    Id,
    Status,
    Error,
    Transient,
    Images,
    Result,
};

ReplyMember replyMemberOf(std::string_view sKey)
{
    if (sKey == "id")
        return ReplyMember::Id;
    if (sKey == "status")
        return ReplyMember::Status;
    if (sKey == "error")
        return ReplyMember::Error;
    if (sKey == "transient")
        return ReplyMember::Transient;
    if (sKey == "images")
        return ReplyMember::Images;
    if (sKey == "result")
        return ReplyMember::Result;
    return ReplyMember::Other;
}

// Parse a reply in one orcus::json_parser pass for jsonResultToAny and toCellValue.
// Check strict UTF-8 on keys and strings, known-member types, depth, and no objects in result.
// Mark a violation bad and keep reading. A later "id" is still captured.
class ReplyHandler final : public orcus::json_handler
{
public:
    // Clear rId and fill it as soon as "id" is read.
    // This preserves it across a later parse error or exception.
    explicit ReplyHandler(OUString& rId)
        : mrId(rId)
    {
        mrId.clear();
    }

    void begin_object()
    {
        // Only the reply itself, objects inside images, and unknown members may be objects.
        if (mnDepth > 0 && meMember != ReplyMember::Other
            && (meMember != ReplyMember::Images || mnDepth == 1))
            markBad();
        enter();
    }

    void end_object() { --mnDepth; }

    void begin_array()
    {
        if (mnDepth == 0)
            markBad(); // the reply is not an object
        else if (meMember == ReplyMember::Result)
            maStack.emplace_back();
        else if (mnDepth == 1 && meMember == ReplyMember::Images)
            mbImages = true;
        else if (mnDepth == 1 && meMember != ReplyMember::Other)
            markBad();
        enter();
    }

    void end_array()
    {
        --mnDepth;
        if (meMember != ReplyMember::Result)
            return;
        const cpo::uno::Any aArray(comphelper::containerToSequence(maStack.back()));
        maStack.pop_back();
        value(aArray);
    }

    void object_key(std::string_view sKey, bool)
    {
        OUString aKey;
        if (!decodeUtf8(sKey, aKey))
            markBad();
        if (mnDepth == 1)
            meMember = replyMemberOf(sKey);
    }

    void string(std::string_view sValue, bool)
    {
        OUString aValue;
        if (decodeUtf8(sValue, aValue))
            value(cpo::uno::Any(aValue));
        else
            markBad();
    }

    void number(double fValue) { value(cpo::uno::Any(fValue)); }
    void boolean_true() { value(cpo::uno::Any(true)); }
    void boolean_false() { value(cpo::uno::Any(false)); }
    void null() { value(cpo::uno::Any()); }

    bool isBad() const { return mbBad; }
    const OUString& getStatus() const { return maStatus; }
    const OUString& getError() const { return maError; }
    bool isTransient() const { return mbTransient; }
    bool hasImages() const { return mbImages; }
    const std::optional<cpo::uno::Any>& getResult() const { return moResult; }

private:
    void value(const cpo::uno::Any& aValue)
    {
        if (mnDepth == 0)
        {
            markBad(); // the reply is not an object
            return;
        }
        if (mnDepth > 1)
        {
            // Inside the result, mnDepth > 1 means inside one of its arrays (objects are bad).
            if (meMember == ReplyMember::Result)
                maStack.back().push_back(aValue);
            return;
        }
        switch (meMember)
        {
            case ReplyMember::Id:
                if (!(aValue >>= mrId))
                    markBad();
                break;
            case ReplyMember::Status:
                if (!(aValue >>= maStatus))
                    markBad();
                break;
            case ReplyMember::Error:
                if (!(aValue >>= maError))
                    markBad();
                break;
            case ReplyMember::Transient:
                if (!(aValue >>= mbTransient))
                    markBad();
                break;
            case ReplyMember::Images:
                markBad(); // a scalar where the array belongs
                break;
            case ReplyMember::Result:
                moResult = aValue;
                break;
            case ReplyMember::Other:
                break;
        }
    }

    void markBad()
    {
        mbBad = true;
        meMember = ReplyMember::Other; // ignore the rest of this member
        maStack.clear();
    }

    void enter()
    {
        if (++mnDepth > kMaxJsonDepth)
            markBad(); // orcus's own nesting limit still bounds its recursion
    }

    OUString& mrId;
    OUString maStatus;
    OUString maError;
    std::optional<cpo::uno::Any> moResult;
    std::vector<std::vector<cpo::uno::Any>> maStack; // the result's open arrays, innermost last
    int mnDepth = 0;
    ReplyMember meMember = ReplyMember::Other;
    bool mbTransient = false;
    bool mbImages = false;
    bool mbBad = false;
};
} // namespace

OUString co::pythoncompute::anyToJsonFragment(const cpo::uno::Any& aValue)
{
    // JsonWriter always builds an object document. Wrap as {"_": VALUE} then strip.
    tools::JsonWriter aWriter;
    writeAnyValue(aWriter, aValue, "_");
    const std::string aDoc = aWriter.finishAndGetAsStdString();
    const std::string_view s(aDoc);
    const size_t nColon = s.find(':');
    if (nColon == std::string_view::npos || s.size() < 3)
        return u"null"_ustr;
    size_t nStart = nColon + 1;
    while (nStart < s.size() && s[nStart] == ' ')
        ++nStart;
    size_t nEnd = s.size();
    if (nEnd > 0 && s[nEnd - 1] == '}')
        --nEnd;
    while (nEnd > nStart && s[nEnd - 1] == ' ')
        --nEnd;
    return OUString::fromUtf8(s.substr(nStart, nEnd - nStart));
}

std::string co::pythoncompute::buildExecuteRequestJson(
    const OUString& sRequestId, const OUString& sCode,
    const cpo::uno::Sequence<cpo::uno::Any>& aData)
{
    tools::JsonWriter aWriter;
    aWriter.put("id", sRequestId);
    aWriter.put("code", sCode);
    aWriter.put("mode", std::string_view("isolated"));
    if (aData.getLength() == 1)
        writeAnyValue(aWriter, aData[0], "data");
    else if (aData.getLength() > 1)
    {
        auto aArr = aWriter.startArray("data");
        writeSequenceElements(aWriter, aData);
    }
    return aWriter.finishAndGetAsStdString();
}

co::pythoncompute::ResultKind co::pythoncompute::jsonResultToAny(std::string_view jsonUtf8,
                                                                  cpo::uno::Any& rOut,
                                                                  OUString& rError,
                                                                  OUString* pId)
{
    rError.clear();
    OUString sId;
    if (!pId)
        pId = &sId;
    ReplyHandler aReply(*pId);
    bool bParsed = true;
    try
    {
        orcus::json_parser<ReplyHandler> aParser(jsonUtf8, aReply);
        aParser.parse();
    }
    catch (const orcus::parse_error&)
    {
        bParsed = false;
    }
    if (!bParsed || aReply.isBad())
    {
        rError = u"Python compute result JSON parse failed"_ustr;
        rOut = makeFormulaErrorAny(FormulaError::NoValue);
        return ResultKind::ServiceError;
    }

    if (aReply.getStatus() == u"error")
    {
        if (!aReply.getError().isEmpty())
            rError = aReply.getError();
        else
            rError = u"Python compute error"_ustr;
        // Admin-off path from coolwsd — show a clear cell marker (like #BUSY!),
        // not opaque #VALUE!, so operators can see the feature flag without logs.
        const bool bDisabled = rError == u"Python compute is disabled";
        if (bDisabled)
            rOut <<= u"#DISABLED"_ustr;
        else
            rOut = makeFormulaErrorAny(FormulaError::NoValue);
        // Retry errors the reply marks transient, except #DISABLED.
        // Errors from user code are not marked transient and stay final.
        return (!bDisabled && aReply.isTransient()) ? ResultKind::TransientError
                                                    : ResultKind::ServiceError;
    }

    if (!aReply.getResult())
    {
        rError = u"Python compute response missing result"_ustr;
        rOut = makeFormulaErrorAny(FormulaError::NoValue);
        return ResultKind::ServiceError;
    }

    const std::optional<cpo::uno::Any> oResult = toCellValue(*aReply.getResult());
    if (!oResult)
    {
        rError = u"Python compute result JSON parse failed"_ustr;
        rOut = makeFormulaErrorAny(FormulaError::NoValue);
        return ResultKind::ServiceError;
    }

    // images[] only — Classic inserts plots; Online v1: short message
    const bool bResultNull
        = !oResult->hasValue()
          || (oResult->getValueTypeClass() == cpo::uno::TypeClass_STRING && [&]() {
                 OUString s;
                 return (*oResult >>= s) && s.isEmpty();
             }());
    // JSON null, [] and [[]] map to empty OUString above; treat that as null result.
    if (aReply.hasImages() && bResultNull)
    {
        rOut <<= u"Image generated (plot insert not supported yet)"_ustr;
        return ResultKind::Ok;
    }

    rOut = *oResult;
    return ResultKind::Ok;
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
