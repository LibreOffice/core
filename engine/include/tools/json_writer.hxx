/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */
#pragma once

#include <sal/config.h>

#include <tools/toolsdllapi.h>
#include <o3tl/concepts.hxx>
#include <rtl/string.hxx>
#include <rtl/ustring.hxx>

#include <cstddef>
#include <string_view>

/** Simple JSON encoder designed specifically for COKit purposes.
 *
 * (1) Minimal allocations/re-allocations/copying
 * (2) Small/simple JSON documents
 * (3) ascii property names
 */
namespace tools
{
class TOOLS_DLLPUBLIC JsonWriter
{
public:
    // Auto-closes the node. What startNode(), startArray(), startAnonArray()
    // and startStruct() return, kept for as long as the node is open.
    template <char closing> struct ScopedJsonWriterNode
    {
        JsonWriter& mrWriter;
        ~ScopedJsonWriterNode() { mrWriter.endNode(closing); }
    };

private:
    rtl_String* mpBuffer;
    char* mPos;
    int mSpaceAllocated;
    int mStartNodeCount;
    bool mbFirstFieldInNode;
    bool mbClosed; // cannot add to it anymore

public:
    /// What finishAndGetAsOString returns when nothing was put into the document.
    static constexpr OString EMPTY_DOCUMENT = "{ }"_ostr;

    JsonWriter();
    ~JsonWriter();

    [[nodiscard]] ScopedJsonWriterNode<'}'> startNode(std::string_view nodeName);
    /// A node whose name is any text, written escaped as UTF-8.
    [[nodiscard]] ScopedJsonWriterNode<'}'> startNode(std::u16string_view nodeName);
    [[nodiscard]] ScopedJsonWriterNode<']'> startArray(std::string_view nodeName);
    /// An array whose name is any text, written escaped as UTF-8.
    [[nodiscard]] ScopedJsonWriterNode<']'> startArray(std::u16string_view nodeName);
    [[nodiscard]] ScopedJsonWriterNode<']'> startAnonArray();
    [[nodiscard]] ScopedJsonWriterNode<'}'> startStruct();

    void put(std::u16string_view pPropName, std::u16string_view rPropValue);

    void put(std::string_view pPropName, const OUString& rPropValue);
    // Assumes utf-8 property value encoding
    void put(std::string_view pPropName, std::string_view rPropValue);
    void put(std::string_view pPropName, const char* pPropVal)
    {
        put(pPropName, std::string_view(pPropVal));
    }
    template <size_t N> void put(std::string_view pPropName, const char (&pPropVal)[N])
    {
        put(pPropName, std::string_view(pPropVal, N));
    }

    template <typename N, std::enable_if_t<std::is_arithmetic_v<N>, int> = 0>
    void put(std::string_view pPropName, N n)
    {
        putLiteral(pPropName, OString::number(n));
    }
    void put(std::string_view pPropName, bool);
    void putNull(std::string_view pPropName) { putLiteral(pPropName, "null"); }
    /// A null whose name is any text, written escaped as UTF-8.
    void putNull(std::u16string_view pPropName) { putLiteral(pPropName, "null"); }

    void putSimpleValue(std::u16string_view rPropValue);

    /// Put a numeric value as a raw JSON number, not as a quoted
    /// string. Use this when emitting numbers inside an array.
    template <o3tl::arithmetic N> void putSimpleValue(N n) { putRaw(OString::number(n)); }

    /// This assumes that this data belongs at this point in the stream, and is valid, and properly encoded
    void putRaw(std::string_view);

    /// Put nSize bytes from pData as a base64 string, after aPrefix, such as the start of a data
    /// URL. The prefix is written as it is, so it must need no escaping.
    void putBase64(std::string_view pPropName, std::string_view aPrefix, const void* pData,
                   std::size_t nSize);

    /** Closes the tags, and returns data.
     * After this no more document modifications may be written. */
    OString finishAndGetAsOString();

    /** Closes the tags, and returns data.
     * After this no more document modifications may be written. */
    std::string finishAndGetAsStdString();

    // The JSON string for value, escaped the same way as the strings in a document (e.g., to build
    // JSON text that is not an object):
    static OString quote(std::u16string_view value);

private:
    void endNode(char closing);
    void addCommaBeforeField();
    void writeEscapedOUString(std::u16string_view rPropVal);
    void writeEscapedUtf8(std::string_view rPropVal);
    void closeDocument();
    void ensureSpace(std::size_t noMoreBytesRequired);
    void ensureSpaceAndWriteNameColon(std::string_view name, std::size_t valSize);
    void putLiteral(std::string_view propName, std::string_view propValue);
    /// A name that is any text, written escaped as UTF-8.
    void putLiteral(std::u16string_view propName, std::string_view propValue);

    // overflow validation in debug mode
    static constexpr unsigned char JSON_WRITER_DEBUG_MARKER = 0xde;

    inline void addValidationMark()
    {
#ifndef NDEBUG
        *(mpBuffer->buffer + mSpaceAllocated - 1) = JSON_WRITER_DEBUG_MARKER;
#endif
    }

    inline void validate()
    {
#ifndef NDEBUG
        unsigned char c = *(mpBuffer->buffer + mSpaceAllocated - 1);
        assert(c == JSON_WRITER_DEBUG_MARKER);
#endif
    }
};
}
/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
