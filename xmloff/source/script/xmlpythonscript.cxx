/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <sal/config.h>

#include "xmlpythonscript.hxx"

#include <config_features.h>
#include <sal/log.hxx>
#include <xmloff/xmlnamespace.hxx>
#include <xmloff/xmltoken.hxx>

#include <com/sun/star/document/XStorageBasedDocument.hpp>
#include <com/sun/star/embed/ElementModes.hpp>
#include <com/sun/star/embed/XTransactedObject.hpp>
#include <com/sun/star/frame/XModel.hpp>
#include <com/sun/star/io/TextOutputStream.hpp>
#include <com/sun/star/xml/sax/SAXException.hpp>

#include <utility>

namespace xmloff
{
namespace
{
class PythonEmbeddedLibraryElement : public SvXMLImportContext
{
private:
    css::uno::Reference<css::io::XTextOutputStream2> m_xOutput;

public:
    PythonEmbeddedLibraryElement(SvXMLImport& rImport,
                                 const css::uno::Reference<css::embed::XStorage>& xStorage,
                                 std::u16string_view aLibName);

    css::uno::Reference<XFastContextHandler> SAL_CALL createFastChildContext(
        sal_Int32 Element,
        const css::uno::Reference<css::xml::sax::XFastAttributeList>& Attribs) override;
    void SAL_CALL endFastElement(sal_Int32) override;
};

class PythonSourceCodeElement : public SvXMLImportContext
{
private:
    css::uno::Reference<css::io::XTextOutputStream2> m_xOutput;

public:
    PythonSourceCodeElement(SvXMLImport& rImport,
                            const css::uno::Reference<css::io::XTextOutputStream2>& xOutput);

    void SAL_CALL characters(const OUString& rChars) override;
};

PythonStorageData lcl_getStorage(const css::uno::Reference<css::frame::XModel>& xModel)
{
    PythonStorageData aData;

    css::uno::Reference<css::document::XStorageBasedDocument> xDocument(xModel,
                                                                        css::uno::UNO_QUERY);

    if (!xDocument.is())
        return aData;

    aData.m_xDocumentStorage = xDocument->getDocumentStorage();
    css::uno::Reference<css::embed::XStorage>* pxStorage = &aData.m_xDocumentStorage;

    static const OUString aStorageParts[PythonStorageData::N_PARTS] = {
        u"Scripts"_ustr,
        u"python"_ustr,
    };

    for (size_t i = 0; i < std::size(aStorageParts); ++i)
    {
        if (!pxStorage->is())
            break;

        aData.m_xStorageParts[i]
            = (*pxStorage)->openStorageElement(aStorageParts[i], css::embed::ElementModes::WRITE);
        pxStorage = aData.m_xStorageParts + i;
    }

    return aData;
}

PythonEmbeddedLibraryElement::PythonEmbeddedLibraryElement(
    SvXMLImport& rImport, const css::uno::Reference<css::embed::XStorage>& xStorage,
    std::u16string_view sLibName)
    : SvXMLImportContext(rImport)
{
    if (!xStorage.is())
        return;

    css::uno::Reference<css::io::XStream> xStream
        = xStorage->openStreamElement(sLibName + u".py"_ustr, css::embed::ElementModes::WRITE);
    m_xOutput = css::io::TextOutputStream::create(GetImport().GetComponentContext());
    m_xOutput->setOutputStream(xStream->getOutputStream());
}

css::uno::Reference<css::xml::sax::XFastContextHandler>
PythonEmbeddedLibraryElement::createFastChildContext(
    sal_Int32 nElement, const css::uno::Reference<css::xml::sax::XFastAttributeList>&)
{
    if (!IsTokenInNamespace(nElement, XML_NAMESPACE_OOO))
    {
        throw css::xml::sax::SAXException(u"illegal namespace!"_ustr,
                                          css::uno::Reference<css::uno::XInterface>(),
                                          css::uno::Any());
    }

    if (!IsTokenInNamespace(nElement, XML_NAMESPACE_OOO))
    {
        throw css::xml::sax::SAXException(u"illegal namespace!"_ustr,
                                          css::uno::Reference<XInterface>(), css::uno::Any());
    }

    if ((nElement & TOKEN_MASK) != token::XML_SOURCE_CODE)
    {
        throw css::xml::sax::SAXException(u"expected source-code element!"_ustr,
                                          css::uno::Reference<css::uno::XInterface>(),
                                          css::uno::Any());
    }

    if (!m_xOutput.is())
        return nullptr;

    return new PythonSourceCodeElement(GetImport(), m_xOutput);
}

void PythonEmbeddedLibraryElement::endFastElement(sal_Int32)
{
    if (m_xOutput.is())
        m_xOutput->closeOutput();
}

PythonSourceCodeElement::PythonSourceCodeElement(
    SvXMLImport& rImport, const css::uno::Reference<css::io::XTextOutputStream2>& xOutput)
    : SvXMLImportContext(rImport)
    , m_xOutput(xOutput)
{
}

void PythonSourceCodeElement::characters(const OUString& rChars) { m_xOutput->writeString(rChars); }

} // anonymous namespace

PythonLibrariesElement::PythonLibrariesElement(
    SvXMLImport& rImport, const css::uno::Reference<css::frame::XModel>& xModel)
    : SvXMLImportContext(rImport)
    , m_aStorage(lcl_getStorage(xModel))
{
}

css::uno::Reference<css::xml::sax::XFastContextHandler>
PythonLibrariesElement::createFastChildContext(
    sal_Int32 nElement, const css::uno::Reference<css::xml::sax::XFastAttributeList>& xAttributes)
{
    if (!IsTokenInNamespace(nElement, XML_NAMESPACE_OOO))
    {
        throw css::xml::sax::SAXException(u"illegal namespace!"_ustr,
                                          css::uno::Reference<css::uno::XInterface>(),
                                          css::uno::Any());
    }

    if ((nElement & TOKEN_MASK) != token::XML_LIBRARY_EMBEDDED)
    {
        throw css::xml::sax::SAXException(u"expected library-embedded element!"_ustr,
                                          css::uno::Reference<css::uno::XInterface>(),
                                          css::uno::Any());
    }

    css::uno::Reference<css::embed::XStorage>& rxLastStoragePart
        = m_aStorage.m_xStorageParts[PythonStorageData::N_PARTS - 1];

    if (!rxLastStoragePart.is())
        return nullptr;

    OUString sName = xAttributes->getValue(NAMESPACE_TOKEN(XML_NAMESPACE_OOO) | token::XML_NAME);

    return new PythonEmbeddedLibraryElement(GetImport(), rxLastStoragePart, sName);
}

void SAL_CALL PythonLibrariesElement::endFastElement(sal_Int32)
{
    for (size_t i = PythonStorageData::N_PARTS; i > 0; --i)
    {
        if (css::uno::Reference<css::embed::XTransactedObject> xTransactedObject(
                m_aStorage.m_xStorageParts[i - 1], css::uno::UNO_QUERY);
            xTransactedObject.is())
        {
            xTransactedObject->commit();
        }
    }
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
