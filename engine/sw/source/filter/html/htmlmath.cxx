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

#include <sal/config.h>

#include <algorithm>
#include <exception>
#include <string_view>
#include <unordered_set>
#include <utility>

#include <com/sun/star/beans/PropertyValue.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/embed/Aspects.hpp>
#include <com/sun/star/embed/XEmbeddedObject.hpp>
#include <com/sun/star/embed/XStorage.hpp>
#include <com/sun/star/io/XInputStream.hpp>
#include <comphelper/diagnose_ex.hxx>
#include <comphelper/embeddedobjectcontainer.hxx>
#include <comphelper/propertyvalue.hxx>
#include <comphelper/seqstream.hxx>
#include <comphelper/xmlencode.hxx>
#include <editeng/adjustitem.hxx>
#include <rtl/character.hxx>
#include <rtl/textenc.h>
#include <rtl/ustring.hxx>
#include <svl/itemset.hxx>
#include <svtools/embedhlp.hxx>
#include <svtools/htmltokn.h>
#include <vcl/mapmod.hxx>

#include <IDocumentContentOperations.hxx>
#include <IDocumentStylePoolAccess.hxx>
#include <doc.hxx>
#include <docsh.hxx>
#include <fmtanchr.hxx>
#include <fmtcntnt.hxx>
#include <fmtfsize.hxx>
#include <frmfmt.hxx>
#include <hintids.hxx>
#include <ndindex.hxx>
#include <ndole.hxx>
#include <pam.hxx>
#include <poolfmt.hxx>

#include "swhtml.hxx"

using namespace com::sun::star;
using namespace ::cpo;

namespace
{
constexpr OUString MATHML_NAMESPACE = u"http://www.w3.org/1998/Math/MathML"_ustr;

// Max tracked nesting depth (<math> included). StarMath's layout (SmNode::Prepare) rejects trees
// deeper than 1024 levels, and one element can create several levels.
constexpr size_t MAX_MATH_ELEMENTS = 256;

// Max Math object loads attempted per import while fuzzing; later formulas fall back to text.
constexpr size_t MAX_FUZZING_MATH_OBJECTS = 64;

// Get the local name of aName without its namespace prefix.
std::u16string_view getLocalName(std::u16string_view aName)
{
    const size_t nColon = aName.rfind(':');
    return nColon == std::u16string_view::npos ? aName : aName.substr(nColon + 1);
}

// Get the namespace prefix of aName including the colon, or empty if none.
std::u16string_view getPrefix(std::u16string_view aName)
{
    return aName.substr(0, aName.size() - getLocalName(aName).size());
}

// Test whether StarMath keeps the text content of aLocalName.
bool isMathTextElement(std::u16string_view aLocalName)
{
    return aLocalName == u"mi" || aLocalName == u"mn" || aLocalName == u"mo"
           || aLocalName == u"mtext" || aLocalName == u"ms";
}

// Test whether aLocalName is an HTML table structure tag that closes an open formula in a table.
// Departing from HTML5 here keeps unclosed formulas from swallowing later cells.
bool isHtmlTableTag(std::u16string_view aLocalName)
{
    static constexpr std::u16string_view aTableTags[]
        = { u"caption", u"table", u"tbody", u"td", u"tfoot", u"th", u"thead", u"tr" };
    return std::find(std::begin(aTableTags), std::end(aTableTags), aLocalName)
           != std::end(aTableTags);
}

// Test whether aLocalName is an HTML block end tag that closes an unclosed text element or
// annotation. Departing from HTML5 here keeps unclosed elements from swallowing later blocks.
bool isHtmlBlockEnd(std::u16string_view aLocalName)
{
    static constexpr std::u16string_view aBlockEnds[]
        = { u"address", u"blockquote", u"body", u"center", u"dd",   u"dir",  u"div", u"dl",
            u"dt",      u"h1",         u"h2",   u"h3",     u"h4",   u"h5",   u"h6",  u"li",
            u"listing", u"menu",       u"ol",   u"p",      u"pre",  u"ul",   u"xmp" };
    return std::find(std::begin(aBlockEnds), std::end(aBlockEnds), aLocalName)
           != std::end(aBlockEnds);
}

// Test whether start tag aLocalName breaks out of MathML per HTML foreign-content rules.
// Read options only for <font> to leave other replayed tags untouched for their handlers.
bool isHtmlForeignBreakout(std::u16string_view aLocalName, HTMLParser& rParser)
{
    static constexpr std::u16string_view aBreakouts[]
        = { u"b",       u"big",   u"blockquote", u"body",   u"br",     u"center", u"code", u"dd",
            u"div",     u"dl",    u"dt",         u"em",     u"embed",  u"h1",     u"h2",   u"h3",
            u"h4",      u"h5",    u"h6",         u"head",   u"hr",     u"i",      u"img",  u"li",
            u"listing", u"menu",  u"meta",       u"nobr",   u"ol",     u"p",      u"pre",  u"ruby",
            u"s",       u"small", u"span",       u"strike", u"strong", u"sub",    u"sup",  u"table",
            u"tt",      u"u",     u"ul",         u"var" };
    if (std::find(std::begin(aBreakouts), std::end(aBreakouts), aLocalName) != std::end(aBreakouts))
        return true;
    if (aLocalName != u"font")
        return false;
    const HTMLOptions& rOptions = rParser.GetOptions();
    return std::any_of(rOptions.begin(), rOptions.end(),
                       [](const HTMLOption& rOption)
                       {
                           return rOption.GetToken() == HtmlOptionId::COLOR
                                  || rOption.GetToken() == HtmlOptionId::FACE
                                  || rOption.GetToken() == HtmlOptionId::SIZE;
                       });
}
}

bool SwHTMLParser::IsHtmlEmbeddedContent(HtmlTokenId nToken, bool bXHTML)
{
    switch (nToken)
    {
        case HtmlTokenId::IMAGE:
        case HtmlTokenId::EMBED:
        case HtmlTokenId::IFRAME_ON:
        case HtmlTokenId::INPUT:
        case HtmlTokenId::SELECT_ON:
        case HtmlTokenId::TEXTAREA_ON:
        case HtmlTokenId::MARQUEE_ON:
            return true;
        case HtmlTokenId::OBJECT_ON:
            return bXHTML;
        default:
            return false;
    }
}

bool SwHTMLParser::IsAfterMathBlock() const
{
    return m_oAfterMathBlockNode
           && m_pPam->GetPoint()->GetNode() == m_oAfterMathBlockNode->GetNode();
}

// Start collecting MathML if the current unknown tag is <math>.
bool SwHTMLParser::NewMath()
{
    if (getLocalName(sSaveToken.toAsciiLowerCase()) != u"math")
        return false;

    if (!bFuzzing || m_nMathObjects < MAX_FUZZING_MATH_OBJECTS)
        m_aMathML.append("<?xml version=\"1.0\" encoding=\"UTF-8\"?>");
    AddMathToken(HtmlTokenId::UNKNOWNCONTROL_ON);
    // Ignored unknown tags (comments, PIs) leave m_nMathDepth at 0.
    if (!m_nMathDepth)
    {
        m_aMathML.setLength(0);
        m_bMathIgnoredTag = false;
        return false;
    }

    // Remember active tokenizer modes so InsertMath() can undo changes made inside <math>.
    m_bMathRestartPRE = IsReadPRE();
    m_bMathRestartListing = IsReadListing();
    m_bMathWasInHeader = IsInHeader();

    // Route tokens through NextToken() inside a table to let table end tags close unclosed <math>.
    m_bCallNextToken = bool(m_xTable);
    return true;
}

// Add one token to the open <math> element. Return true when the formula ends.
bool SwHTMLParser::AddMathToken(HtmlTokenId nToken)
{
    // Treat preformatted CDATA sections (sent as UNKNOWNCONTROL_ON) as CDATA.
    if (nToken == HtmlTokenId::UNKNOWNCONTROL_ON && sSaveToken == "![CDATA[")
        nToken = HtmlTokenId::CDATA;

    const bool bAfterIgnoredTag = std::exchange(m_bMathIgnoredTag, false);
    const bool bAfterUntrackedMath = std::exchange(m_bMathUntrackedMathTag, false);
    const bool bSkipXml
        = m_bMathTooDeep || (bFuzzing && m_nMathObjects >= MAX_FUZZING_MATH_OBJECTS);
    std::u16string_view aText;
    switch (nToken)
    {
        case HtmlTokenId::TEXTTOKEN:
        case HtmlTokenId::CDATA:
        case HtmlTokenId::RAWDATA:
            aText = aToken;
            break;

        // Map tokenizer line/form breaks to whitespace.
        case HtmlTokenId::NEWPARA:
            aText = u"\n";
            break;

        case HtmlTokenId::LINEFEEDCHAR:
            aText = u" ";
            break;

        case HtmlTokenId::NONBREAKSPACE:
            aText = u"\u00A0";
            break;

        case HtmlTokenId::SOFTHYPH:
            aText = u"\u00AD";
            break;

        case HtmlTokenId::NONE:
        case HtmlTokenId::COMMENT:
            return false;

        default:
        {
            // Ignore comments, PIs (in preformatted text), and <% %> server tags.
            if (nToken == HtmlTokenId::UNKNOWNCONTROL_ON
                && (sSaveToken.isEmpty() || sSaveToken[0] == '!' || sSaveToken[0] == '?'
                    || sSaveToken[0] == '%'))
            {
                m_bMathIgnoredTag = true;
                return false;
            }

            if (nToken >= HtmlTokenId::ONOFF_START && isOffToken(nToken))
            {
                const OUString aName = sSaveToken.toAsciiLowerCase();
                // Self-closing tags send a nameless end token. Ignore one after an ignored tag.
                if (aName.isEmpty() && bAfterIgnoredTag)
                    return false;
                // Past the tracked depth, let table end tags break out and let the open annotation
                // close normally; otherwise count down untracked elements and nested <math> tags.
                if (m_nMathUntracked)
                {
                    const std::u16string_view aLocalName = getLocalName(aName);
                    if (m_xTable && isHtmlTableTag(aLocalName))
                    {
                        SkipToken();
                        return true;
                    }
                    if (!m_nMathAnnotation || aName != m_aMathElements[m_nMathAnnotation - 1])
                    {
                        --m_nMathUntracked;
                        if (aName.isEmpty())
                        {
                            if (bAfterUntrackedMath)
                                --m_nMathUntrackedMath;
                            return false;
                        }
                        if (aLocalName == u"math")
                        {
                            if (m_nMathUntrackedMath)
                            {
                                --m_nMathUntrackedMath;
                                return false;
                            }
                            return true;
                        }
                        return false;
                    }
                    m_nMathUntracked = 0;
                    m_nMathUntrackedMath = 0;
                }
                // Match the innermost open element named aName, or the top element for a nameless
                // end token.
                size_t nMatch = m_aMathElements.size();
                bool bMismatchedMathEnd = false;
                if (!aName.isEmpty())
                {
                    while (nMatch > 0 && m_aMathElements[nMatch - 1] != aName)
                        --nMatch;
                    if (!nMatch && getLocalName(aName) == u"math")
                    {
                        // A </math> with a mismatched prefix closes the innermost <math> and
                        // falls back to text.
                        bMismatchedMathEnd = true;
                        nMatch = m_aMathElements.size();
                        while (nMatch > 0 && getLocalName(m_aMathElements[nMatch - 1]) != u"math")
                            --nMatch;
                    }
                }
                if (!nMatch)
                {
                    const std::u16string_view aLocalName = getLocalName(aName);
                    if ((m_nMathAnnotation || m_nMathTextElement)
                        && !(m_xTable && isHtmlTableTag(aLocalName))
                        && !isHtmlBlockEnd(aLocalName))
                        return false;
                    // End the formula on an unmatched closing tag and replay it.
                    SkipToken();
                    return true;
                }
                // Pop and close every open element down to the matched element.
                while (m_aMathElements.size() >= nMatch)
                {
                    const OUString aEnded = std::move(m_aMathElements.back());
                    m_aMathElements.pop_back();
                    const std::u16string_view aEndedLocal = getLocalName(aEnded);
                    const bool bInAnnotation = m_nMathAnnotation != 0;
                    if (m_aMathElements.size() < m_nMathAnnotation)
                    {
                        m_nMathAnnotation = 0;
                        m_bMathTeX = false;
                        m_bMathHtmlAnnotation = false;
                        m_aMathAnnotationText.setLength(0);
                    }
                    if (!bInAnnotation && !bSkipXml)
                    {
                        if (aEndedLocal == u"math" && m_nMathDepth == 1)
                            m_aMathML.append(OUString::Concat("</") + getPrefix(aEnded) + "mrow>");
                        m_aMathML.append("</" + aEnded + ">");
                    }
                    if (aEndedLocal == u"math")
                    {
                        if (m_nMathDepth == 1)
                        {
                            // Keep m_nMathDepth non-zero on a mismatched </math> so InsertMath()
                            // falls back to text.
                            if (!bMismatchedMathEnd)
                                --m_nMathDepth;
                            return true;
                        }
                        --m_nMathDepth;
                    }
                }
                if (m_aMathElements.size() < m_nMathTextElement)
                    m_nMathTextElement = 0;
                return false;
            }

            // End the formula before <script> or <style> outside an annotation and replay it.
            if ((nToken == HtmlTokenId::SCRIPT_ON || nToken == HtmlTokenId::STYLE_ON)
                && !m_nMathAnnotation)
            {
                SkipToken();
                return true;
            }

            const OUString aName = sSaveToken.toAsciiLowerCase();
            const std::u16string_view aLocalName = getLocalName(aName);
            const std::u16string_view aPrefix = getPrefix(aName);

            // Outside HTML annotations and text elements, end the formula at an HTML breakout tag.
            // In tables outside HTML annotations, also end at table structure start tags.
            // In a text element outside an annotation, end it at embedded content. Replay the tag.
            if ((!m_bMathHtmlAnnotation && !m_nMathTextElement
                 && isHtmlForeignBreakout(aLocalName, *this))
                || (m_xTable && !m_bMathHtmlAnnotation && isHtmlTableTag(aLocalName))
                || (m_nMathTextElement
                    && (!m_nMathAnnotation || m_nMathTextElement < m_nMathAnnotation)
                    && IsHtmlEmbeddedContent(nToken, m_bXHTML)))
            {
                SkipToken();
                return true;
            }

            // Undo tokenizer modes turned on for a tag that did not break out of <math>.
            switch (nToken)
            {
                case HtmlTokenId::PREFORMTXT_ON:
                    if (!m_bMathRestartPRE)
                        FinishPRE();
                    break;
                case HtmlTokenId::LISTING_ON:
                    if (!m_bMathRestartListing)
                        FinishListing();
                    break;
                case HtmlTokenId::XMP_ON:
                    FinishXMP();
                    break;
                case HtmlTokenId::TEXTAREA_ON:
                    FinishTextArea();
                    break;
                default:
                    break;
            }

            const bool bAnnotation = aLocalName == u"annotation" || aLocalName == u"annotation-xml";

            // Track any element other than <mrow>, <semantics>, or an annotation.
            // A <math> without one falls back to text.
            if (m_nMathDepth && !m_nMathAnnotation && !bAnnotation && aLocalName != u"mrow"
                && aLocalName != u"semantics")
                m_bMathChild = true;

            // Skip serializing annotation subtrees. StarMath ignores them except StarMath
            // annotations, which must not override the presentation MathML.
            const bool bWriteXml = !m_nMathAnnotation && !bAnnotation && !bSkipXml;
            bool bTeX = false;
            bool bHtmlAnnotation = false;
            if (bWriteXml)
            {
                // Emit the MathML namespace on the root element, since HTML leaves it implied.
                OUString aNamespace;
                if (!m_nMathDepth)
                {
                    aNamespace = aPrefix.empty()
                                     ? u"xmlns"_ustr
                                     : OUString(OUString::Concat("xmlns:")
                                                + aPrefix.substr(0, aPrefix.size() - 1));
                }
                std::unordered_set<OUString> aSeenOptions;
                m_aMathML.append("<" + aName);
                // Keep line breaks in the root's alttext, which GetOptions() deletes by default.
                // It has no HtmlOptionId of its own.
                const HtmlOptionId eKeepLineBreaks = HtmlOptionId::UNKNOWN;
                for (const HTMLOption& rOption :
                     GetOptions(m_nMathDepth ? nullptr : &eKeepLineBreaks))
                {
                    const OUString aOptionName = rOption.GetTokenString().toAsciiLowerCase();
                    // Keep the first of duplicate attributes, as HTML does.
                    if (!aSeenOptions.insert(aOptionName).second)
                        continue;
                    // Replace any existing root namespace declaration with MATHML_NAMESPACE below.
                    if (!aNamespace.isEmpty() && aOptionName == aNamespace)
                        continue;
                    // Turn the line breaks that were kept into spaces.
                    const OUString aValue = rOption.GetString()
                                                .replaceAll(u"\r\n", u" ")
                                                .replace('\n', ' ')
                                                .replace('\r', ' ');
                    m_aMathML.append(" " + aOptionName + "=\""
                                     + comphelper::string::encodeForXml(aValue) + "\"");
                    if (!m_nMathDepth && aOptionName == "display")
                        m_bMathBlock = aValue.equalsIgnoreAsciiCase("block");
                    else if (!m_nMathDepth && aOptionName == "alttext")
                        m_aMathAltText = aValue;
                }
                if (!aNamespace.isEmpty())
                    m_aMathML.append(" " + aNamespace + "=\"" + MATHML_NAMESPACE + "\"");
            }
            else if (!m_nMathAnnotation && bAnnotation)
            {
                for (const HTMLOption& rOption : GetOptions())
                {
                    if (rOption.GetTokenString().equalsIgnoreAsciiCase("encoding"))
                    {
                        const OUString& rValue = rOption.GetString();
                        if (aLocalName == u"annotation")
                        {
                            bTeX = rValue.equalsIgnoreAsciiCase("TeX")
                                   || rValue.equalsIgnoreAsciiCase("application/x-tex")
                                   || rValue.equalsIgnoreAsciiCase("LaTeX")
                                   || rValue.equalsIgnoreAsciiCase("application/x-latex");
                        }
                        else
                        {
                            bHtmlAnnotation
                                = rValue.equalsIgnoreAsciiCase("text/html")
                                  || rValue.equalsIgnoreAsciiCase("application/xhtml+xml");
                        }
                        break;
                    }
                }
            }

            if (nToken < HtmlTokenId::ONOFF_START)
            {
                if (bWriteXml)
                    m_aMathML.append("/>");
                return false;
            }
            if (bWriteXml)
            {
                m_aMathML.append(">");
                // Wrap <math> children in <mrow> because StarMath puts each root child on its own
                // line.
                if (!m_nMathDepth)
                    m_aMathML.append(OUString::Concat("<") + aPrefix + "mrow>");
            }

            // Past the nesting limit, only count open elements and fall back outside annotations.
            if (m_aMathElements.size() == MAX_MATH_ELEMENTS)
            {
                if (!m_nMathAnnotation)
                    m_bMathTooDeep = true;
                ++m_nMathUntracked;
                if (aLocalName == u"math")
                {
                    ++m_nMathUntrackedMath;
                    m_bMathUntrackedMathTag = true;
                }
                return false;
            }
            if (aLocalName == u"math")
                ++m_nMathDepth;
            m_aMathElements.push_back(aName);
            if (!m_nMathTextElement && isMathTextElement(aLocalName))
                m_nMathTextElement = m_aMathElements.size();
            if (!m_nMathAnnotation && bAnnotation)
            {
                m_nMathAnnotation = m_aMathElements.size();
                m_bMathTeX = bTeX;
                m_bMathHtmlAnnotation = bHtmlAnnotation;
                // Separate multiple TeX annotations with whitespace.
                if (m_bMathTeX && !m_aMathTeX.isEmpty()
                    && !rtl::isAsciiWhiteSpace(m_aMathTeX[m_aMathTeX.getLength() - 1]))
                    m_aMathTeX.append(' ');
            }
            return false;
        }
    }

    // Collect fallback text separately from annotations, skipping RAWDATA (script/style bodies).
    if (!m_nMathAnnotation)
    {
        if (nToken != HtmlTokenId::RAWDATA)
            m_aMathText.append(aText);
        if (!bSkipXml)
            m_aMathML.append(comphelper::string::encodeForXml(aText));
    }
    else if (nToken != HtmlTokenId::RAWDATA)
        (m_bMathTeX ? m_aMathTeX : m_aMathAnnotationText).append(aText);
    return false;
}

// Insert the collected <math> element as an OLE Math object.
// On failure, populate aToken with fallback text (TeX, alttext or plain text) and
// return false.
bool SwHTMLParser::InsertMath()
{
    // Snapshot and reset math parser state before creating the object or falling back to text.
    const bool bComplete = !m_nMathDepth;
    const bool bTooDeep = m_bMathTooDeep;
    const bool bChild = m_bMathChild;
    const bool bBlock = m_bMathBlock;
    const bool bOpenTeX = m_bMathTeX;
    const OString aMathML(
        OUStringToOString(m_aMathML.makeStringAndClear(), RTL_TEXTENCODING_UTF8));
    const OUString aTeX(m_aMathTeX.makeStringAndClear().trim());
    const OUString aText(m_aMathText.makeStringAndClear().trim());
    const OUString aOpenAnnotation(m_aMathAnnotationText.makeStringAndClear().trim());
    const OUString aAltText(std::exchange(m_aMathAltText, OUString()).trim());
    m_aMathElements.clear();
    m_nMathDepth = 0;
    m_nMathAnnotation = 0;
    m_nMathTextElement = 0;
    m_nMathUntracked = 0;
    m_nMathUntrackedMath = 0;
    m_bMathTeX = false;
    m_bMathHtmlAnnotation = false;
    m_bMathTooDeep = false;
    m_bMathChild = false;
    m_bMathIgnoredTag = false;
    m_bMathUntrackedMathTag = false;
    m_bMathBlock = false;
    m_bCallNextToken = false;

    const bool bRestartPRE = std::exchange(m_bMathRestartPRE, false);
    const bool bRestartListing = std::exchange(m_bMathRestartListing, false);
    const bool bWasInHeader = std::exchange(m_bMathWasInHeader, false);
    if (bRestartPRE)
    {
        if (!IsReadPRE())
            StartPRE();
    }
    else
        FinishPRE();
    if (bRestartListing)
    {
        if (!IsReadListing())
            StartListing();
    }
    else
        FinishListing();
    FinishXMP();
    if (!bWasInHeader)
        FinishHeader();

    uno::Reference<embed::XEmbeddedObject> xObj;
    OUString aObjName;
    Size aSize;
    SwDocShell* pDocSh = m_xDoc->GetDocShell();
    auto cleanupObj = [&]()
    {
        // Clean up the object and any empty storage element left behind by a failed load.
        if (xObj.is())
            pDocSh->GetEmbeddedObjectContainer().CloseEmbeddedObject(xObj);
        xObj.clear();
        try
        {
            const uno::Reference<embed::XStorage>& xStorage = pDocSh->GetStorage();
            if (xStorage.is() && !aObjName.isEmpty() && xStorage->hasByName(aObjName))
                xStorage->removeElement(aObjName);
        }
        catch (const uno::Exception&)
        {
            TOOLS_WARN_EXCEPTION("sw.html", "SwHTMLParser::InsertMath: storage element kept");
        }
    };
    auto fallbackToText = [&]()
    {
        // The text of an unclosed formula can hold content that follows it, which a closed TeX
        // annotation and alttext lack.
        if (!aTeX.isEmpty() && (bComplete || bOpenTeX))
            aToken = aTeX;
        else if (bComplete && !aAltText.isEmpty())
            aToken = aAltText;
        else
            aToken = aText;
        // Append text from an unclosed non-TeX annotation.
        if (!aOpenAnnotation.isEmpty())
        {
            if (!aToken.isEmpty())
                aToken.append(' ');
            aToken.append(aOpenAnnotation);
        }
    };

    // Create the embedded Math object if the formula is complete, within the depth and fuzzing
    // limits, and non-empty. Keep text fallback for TeX-only formulas and <object> fallback.
    if (bComplete && !bTooDeep && bChild && (!aText.isEmpty() || aTeX.isEmpty())
        && m_aEmbeds.empty() && pDocSh
        && (!bFuzzing || m_nMathObjects < MAX_FUZZING_MATH_OBJECTS))
    {
        // Count the load attempt, so rejected formulas count toward the fuzzing cap too.
        ++m_nMathObjects;
        // Import the MathML stream into the document storage. Layout may throw std::exception.
        bool bMade = false;
        try
        {
            const uno::Sequence<sal_Int8> aData(reinterpret_cast<const sal_Int8*>(aMathML.getStr()),
                                                aMathML.getLength());
            const uno::Sequence<beans::PropertyValue> aMedium{
                comphelper::makePropertyValue(
                    u"InputStream"_ustr,
                    uno::Reference<io::XInputStream>(new comphelper::SequenceInputStream(aData))),
                comphelper::makePropertyValue(u"URL"_ustr, u"private:stream"_ustr),
                comphelper::makePropertyValue(u"FilterName"_ustr, u"MathML XML (Math)"_ustr),
                // Fail instead of dropping or changing part of the formula.
                comphelper::makePropertyValue(u"FilterOptions"_ustr, u"RejectLossy"_ustr),
                comphelper::makePropertyValue(u"DocumentBaseURL"_ustr, m_sBaseURL)
            };
            xObj = pDocSh->GetEmbeddedObjectContainer().InsertEmbeddedObject(aMedium, aObjName,
                                                                             &m_sBaseURL);
            if (xObj.is())
            {
                // Force text mode for inline formulas and display mode for block formulas.
                try
                {
                    uno::Reference<beans::XPropertySet> xFormula(xObj->getComponent(),
                                                                 uno::UNO_QUERY_THROW);
                    xFormula->setPropertyValue(u"IsTextMode"_ustr, uno::Any(!bBlock));
                }
                catch (const uno::Exception&)
                {
                    TOOLS_WARN_EXCEPTION("sw.html", "SwHTMLParser::InsertMath: no text mode");
                }
                const MapMode aMapMode(MapUnit::MapTwip);
                aSize = svt::EmbeddedObjectRef(xObj, embed::Aspects::MSOLE_CONTENT)
                            .GetSize(&aMapMode);
                bMade = true;
            }
        }
        catch (const uno::Exception&)
        {
            TOOLS_WARN_EXCEPTION("sw.html", "SwHTMLParser::InsertMath: no Math object");
        }
        catch (const std::exception& rException)
        {
            SAL_WARN("sw.html", "SwHTMLParser::InsertMath: no Math object: " << rException.what());
        }
        if (!bMade)
            cleanupObj();
    }

    if (!xObj.is())
    {
        fallbackToText();
        return false;
    }

    // Place display formulas in their own paragraph.
    if ((bBlock || IsAfterMathBlock()) && m_pPam->GetPoint()->GetContentIndex())
        AppendTextNode(AM_NOSPACE);

    SfxItemSetFixed<RES_FRMATR_BEGIN, RES_FRMATR_END - 1> aFrameSet(m_xDoc->GetAttrPool());
    aFrameSet.Put(SwFormatAnchor(RndStdIds::FLY_AS_CHAR));
    aFrameSet.Put(SwFormatFrameSize(SwFrameSize::Fixed, aSize.Width(), aSize.Height()));
    // Insert the OLE frame by storage name to avoid duplicating it.
    // FLY_AS_CHAR frames do not need RegisterFlyFrame().
    SwFlyFrameFormat* pFlyFormat = m_xDoc->getIDocumentContentOperations().InsertOLE(
        *m_pPam, aObjName, embed::Aspects::MSOLE_CONTENT, &aFrameSet, nullptr);
    if (!pFlyFormat)
    {
        cleanupObj();
        fallbackToText();
        return false;
    }

    // Center display formulas unless an enclosing block sets alignment. Apply after InsertOLE()
    // so a floated table that follows does not drop it.
    if (bBlock)
        InsertAttr(SvxAdjustItem(SvxAdjust::Center, RES_PARATR_ADJUST), false);

    pFlyFormat->SetDerivedFrom(m_xDoc->getIDocumentStylePoolAccess().GetFrameFormatFromPool(
        SwPoolFormatId::FRM_FORMEL));
    // Load the OLE object into the node now so undo/delete cleans up its storage.
    const SwNodeIndex aOLEIdx(*pFlyFormat->GetContent().GetContentIdx(), 1);
    if (SwOLENode* pOLENd = aOLEIdx.GetNode().GetOLENode())
    {
        SwOLEObj& rOLEObj = pOLENd->GetOLEObj();
        rOLEObj.GetOleRef();
        // Second call registers it in the running-object cache so old formulas can unload.
        rOLEObj.GetOleRef();
    }

    // Drop temporary paragraph attributes now that the paragraph has content.
    m_aParaAttrs.clear();
    if (bBlock)
        m_oAfterMathBlockNode.emplace(m_pPam->GetPoint()->GetNode());
    return true;
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
