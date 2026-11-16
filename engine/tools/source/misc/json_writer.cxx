/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <tools/json_writer.hxx>
#include <comphelper/base64.hxx>
#include <o3tl/safeint.hxx>
#include <o3tl/string_view.hxx>
#include <stdio.h>
#include <algorithm>
#include <cstddef>
#include <cstring>
#include <new>
#include <rtl/math.hxx>

namespace tools
{
/** These buffers are short-lived, so rather waste some space and avoid the cost of
 * repeated calls into the allocator */
constexpr int DEFAULT_BUFFER_SIZE = 2048;

JsonWriter::JsonWriter()
    : mpBuffer(rtl_string_alloc(DEFAULT_BUFFER_SIZE))
    , mPos(mpBuffer->buffer)
    , mSpaceAllocated(DEFAULT_BUFFER_SIZE)
    , mStartNodeCount(0)
    , mbFirstFieldInNode(true)
    , mbClosed(false)
{
    *mPos = '{';
    ++mPos;
    *mPos = ' ';
    ++mPos;

    addValidationMark();
}

JsonWriter::~JsonWriter()
{
    assert(mbClosed && "forgot to extract data?");
    rtl_string_release(mpBuffer);
}

JsonWriter::ScopedJsonWriterNode<'}'> JsonWriter::startNode(std::string_view pNodeName)
{
    putLiteral(pNodeName, "{ ");

    mStartNodeCount++;
    mbFirstFieldInNode = true;

    return { *this };
}

JsonWriter::ScopedJsonWriterNode<'}'> JsonWriter::startNode(std::u16string_view pNodeName)
{
    putLiteral(pNodeName, "{ ");

    mStartNodeCount++;
    mbFirstFieldInNode = true;

    return { *this };
}

void JsonWriter::endNode(char closing)
{
    assert(mStartNodeCount && "mismatched StartNode/EndNode somewhere");
    --mStartNodeCount;
    ensureSpace(1);
    *mPos = closing;
    ++mPos;
    mbFirstFieldInNode = false;

    validate();
}

JsonWriter::ScopedJsonWriterNode<']'> JsonWriter::startArray(std::string_view pNodeName)
{
    putLiteral(pNodeName, "[ ");

    mStartNodeCount++;
    mbFirstFieldInNode = true;

    return { *this };
}

JsonWriter::ScopedJsonWriterNode<']'> JsonWriter::startArray(std::u16string_view pNodeName)
{
    putLiteral(pNodeName, "[ ");

    mStartNodeCount++;
    mbFirstFieldInNode = true;

    return { *this };
}

JsonWriter::ScopedJsonWriterNode<']'> JsonWriter::startAnonArray()
{
    putRaw("[ ");

    mStartNodeCount++;
    mbFirstFieldInNode = true;

    return { *this };
}

JsonWriter::ScopedJsonWriterNode<'}'> JsonWriter::startStruct()
{
    putRaw("{ ");

    mStartNodeCount++;
    mbFirstFieldInNode = true;

    return { *this };
}

static char getEscapementChar(char ch)
{
    switch (ch)
    {
        case '\b':
            return 'b';
        case '\t':
            return 't';
        case '\n':
            return 'n';
        case '\f':
            return 'f';
        case '\r':
            return 'r';
        default:
            return ch;
    }
}

static bool writeEscapedSequence(sal_uInt32 ch, char*& pos)
{
    switch (ch)
    {
        case '\b':
        case '\t':
        case '\n':
        case '\f':
        case '\r':
        case '"':
        case '/':
        case '\\':
            *pos++ = '\\';
            *pos++ = getEscapementChar(ch);
            return true;
        default:
            if (ch <= 0x1f || ch == 0x2028 || ch == 0x2029)
            {
                // control characters, plus special processing of U+2028 and U+2029, which are valid
                // JSON, but invalid JavaScript. Write them in escaped '\u2028' or '\u2029' form
                int written = snprintf(pos, 7, "\\u%.4x", static_cast<unsigned int>(ch));
                if (written > 0)
                    pos += written;
                return true;
            }
            return false;
    }
}

static void writeEscapedString(std::u16string_view rPropVal, char *& pos)
{
    *pos = '"';
    ++pos;

    // Convert from UTF-16 to UTF-8 and perform escaping
    std::size_t i = 0;
    while (i < rPropVal.size())
    {
        sal_uInt32 ch = o3tl::iterateCodePoints(rPropVal, &i);
        if (writeEscapedSequence(ch, pos))
            continue;
        if (ch <= 0x7F)
        {
            *pos = static_cast<char>(ch);
            ++pos;
        }
        else if (ch <= 0x7FF)
        {
            *pos = 0xC0 | (ch >> 6); /* 110xxxxx */
            ++pos;
            *pos = 0x80 | (ch & 0x3F); /* 10xxxxxx */
            ++pos;
        }
        else if (ch <= 0xFFFF)
        {
            *pos = 0xE0 | (ch >> 12); /* 1110xxxx */
            ++pos;
            *pos = 0x80 | ((ch >> 6) & 0x3F); /* 10xxxxxx */
            ++pos;
            *pos = 0x80 | (ch & 0x3F); /* 10xxxxxx */
            ++pos;
        }
        else
        {
            *pos = 0xF0 | (ch >> 18); /* 11110xxx */
            ++pos;
            *pos = 0x80 | ((ch >> 12) & 0x3F); /* 10xxxxxx */
            ++pos;
            *pos = 0x80 | ((ch >> 6) & 0x3F); /* 10xxxxxx */
            ++pos;
            *pos = 0x80 | (ch & 0x3F); /* 10xxxxxx */
            ++pos;
        }
    }

    *pos = '"';
    ++pos;
}

void JsonWriter::writeEscapedOUString(std::u16string_view rPropVal)
{
    writeEscapedString(rPropVal, mPos);

    validate();
}

OString JsonWriter::quote(std::u16string_view value) {
    auto const string = rtl_string_alloc(value.size() * 6 + 2);
    char * pos = string->buffer;
    writeEscapedString(value, pos);
    *pos = '\0';
    string->length = pos - string->buffer;
    return OString(string, SAL_NO_ACQUIRE);
}

void JsonWriter::put(std::u16string_view pPropName, std::u16string_view rPropVal)
{
    // The name and the value can be any text,
    // if the string only contains of 0x2028, it will be expanded 6 times (see writeEscapedSequence)
    ensureSpace((pPropName.size() + rPropVal.size()) * 6 + 8);

    addCommaBeforeField();

    writeEscapedOUString(pPropName);

    memcpy(mPos, ": ", 2);
    mPos += 2;

    writeEscapedOUString(rPropVal);

    validate();
}

void JsonWriter::put(std::string_view pPropName, const OUString& rPropVal)
{
    // Values can be any UTF-8,
    // if the string only contains of 0x2028, it will be expanded 6 times (see writeEscapedSequence)
    const std::size_t nWorstCasePropValLength
        = static_cast<std::size_t>(rPropVal.getLength()) * 6 + 2;
    ensureSpaceAndWriteNameColon(pPropName, nWorstCasePropValLength);

    writeEscapedOUString(rPropVal);
}

void JsonWriter::put(std::string_view pPropName, std::string_view rPropVal)
{
    // a control character is escaped as \u00XX, six times its length, plus quotes
    auto nWorstCasePropValLength = rPropVal.size() * 6 + 2;
    ensureSpaceAndWriteNameColon(pPropName, nWorstCasePropValLength);

    writeEscapedUtf8(rPropVal);

    validate();
}

void JsonWriter::writeEscapedUtf8(std::string_view rPropVal)
{
    *mPos = '"';
    ++mPos;

    // copy and perform escaping
    for (size_t i = 0; i < rPropVal.size(); ++i)
    {
        char ch = rPropVal[i];
        if (ch == 0)
            break;
        // Special processing of U+2028 and U+2029
        if (ch == '\xE2' && i + 2 < rPropVal.size() && rPropVal[i + 1] == '\x80'
            && (rPropVal[i + 2] == '\xA8' || rPropVal[i + 2] == '\xA9'))
        {
            writeEscapedSequence(rPropVal[i + 2] == '\xA8' ? 0x2028 : 0x2029, mPos);
            i += 2;
        }
        else if (!writeEscapedSequence(static_cast<sal_uInt32>(ch), mPos))
        {
            *mPos = ch;
            ++mPos;
        }
    }

    *mPos = '"';
    ++mPos;
}

void JsonWriter::put(std::string_view pPropName, bool nPropVal)
{
    putLiteral(pPropName, nPropVal ? std::string_view("true") : std::string_view("false"));
}

void JsonWriter::putSimpleValue(std::u16string_view rPropVal)
{
    auto nWorstCasePropValLength = rPropVal.size() * 6;
    ensureSpace(nWorstCasePropValLength + 4);

    addCommaBeforeField();

    writeEscapedOUString(rPropVal);
}

void JsonWriter::putBase64(std::string_view pPropName, std::string_view aPrefix,
                           const void* pData, std::size_t nSize)
{
    const std::size_t nEncodedSize = comphelper::Base64::encodedSize(nSize);
    ensureSpaceAndWriteNameColon(pPropName, aPrefix.size() + nEncodedSize + 2);

    *mPos = '"';
    ++mPos;
    memcpy(mPos, aPrefix.data(), aPrefix.size());
    mPos += aPrefix.size();
    comphelper::Base64::encode(mPos, pData, nSize);
    mPos += nEncodedSize;
    *mPos = '"';
    ++mPos;

    validate();
}

void JsonWriter::putRaw(std::string_view rRawBuf)
{
    ensureSpace(rRawBuf.size() + 2);

    addCommaBeforeField();

    memcpy(mPos, rRawBuf.data(), rRawBuf.size());
    mPos += rRawBuf.size();

    validate();
}

void JsonWriter::addCommaBeforeField()
{
    if (mbFirstFieldInNode)
        mbFirstFieldInNode = false;
    else
    {
        *mPos = ',';
        ++mPos;
        *mPos = ' ';
        ++mPos;
    }
}

void JsonWriter::ensureSpace(std::size_t noMoreBytesRequired)
{
    assert(!mbClosed && "already extracted data");
    const std::size_t currentUsed = mPos - mpBuffer->buffer;
    if (noMoreBytesRequired >= o3tl::make_unsigned(mSpaceAllocated) - currentUsed)
    {
        if (noMoreBytesRequired >= SAL_MAX_INT32 - currentUsed)
            throw std::bad_alloc();
        const sal_Int32 newSize = static_cast<sal_Int32>(
            std::min<std::size_t>((currentUsed + noMoreBytesRequired) * 2, SAL_MAX_INT32));
        rtl_String* pNewBuffer = rtl_string_alloc(newSize);
        if (!pNewBuffer)
            throw std::bad_alloc();
        memcpy(pNewBuffer->buffer, mpBuffer->buffer, currentUsed);
        rtl_string_release(mpBuffer);
        mpBuffer = pNewBuffer;
        mPos = mpBuffer->buffer + currentUsed;
        mSpaceAllocated = newSize;

        addValidationMark();
    }
}

void JsonWriter::ensureSpaceAndWriteNameColon(std::string_view name, std::size_t valSize)
{
    // a control character in the name is escaped as \u00XX, six times its length
    ensureSpace(name.size() * 6 + valSize + 6);

    addCommaBeforeField();

    writeEscapedUtf8(name);
    memcpy(mPos, ": ", 2);
    mPos += 2;
}

void JsonWriter::putLiteral(std::string_view propName, std::string_view propValue)
{
    ensureSpaceAndWriteNameColon(propName, propValue.size());
    memcpy(mPos, propValue.data(), propValue.size());
    mPos += propValue.size();

    validate();
}

void JsonWriter::putLiteral(std::u16string_view propName, std::string_view propValue)
{
    // an escaped UTF-16 code unit takes at most 6 bytes, see writeEscapedSequence
    ensureSpace(propName.size() * 6 + propValue.size() + 6);

    addCommaBeforeField();

    writeEscapedOUString(propName);
    memcpy(mPos, ": ", 2);
    mPos += 2;
    memcpy(mPos, propValue.data(), propValue.size());
    mPos += propValue.size();

    validate();
}

OString JsonWriter::finishAndGetAsOString()
{
    assert(mStartNodeCount == 0 && "did not close all nodes");
    assert(!mbClosed && "data already extracted");
    ensureSpace(2);
    // add closing brace
    *mPos = '}';
    ++mPos;
    // null-terminate
    *mPos = 0;
    mbClosed = true;

    mpBuffer->length = mPos - mpBuffer->buffer;
    return mpBuffer;
}

std::string JsonWriter::finishAndGetAsStdString()
{
    assert(mStartNodeCount == 0 && "did not close all nodes");
    assert(!mbClosed && "data already extracted");
    ensureSpace(2);
    // add closing brace
    *mPos = '}';
    ++mPos;
    mbClosed = true;

    mpBuffer->length = mPos - mpBuffer->buffer;
    return std::string(mpBuffer->buffer, mpBuffer->length);
}

} // namespace tools
/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
