/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <sal/config.h>

#include <xmloff/xmlexp.hxx>
#include <xmloff/xmlnamespace.hxx>
#include <xmloff/xmlpythonexport.hxx>

#include <com/sun/star/document/XStorageBasedDocument.hpp>
#include <com/sun/star/embed/ElementModes.hpp>
#include <com/sun/star/embed/XStorage.hpp>
#include <com/sun/star/frame/XModel.hpp>
#include <com/sun/star/io/TextInputStream.hpp>

namespace xmloff
{
namespace
{
// Helper class to open the script/libraries tags and close them on destruction
class LibraryElements
{
public:
    LibraryElements(SvXMLExport& rExport);

private:
    SvXMLElementExport m_aScriptElement, m_aLibrariesElement;
};

LibraryElements::LibraryElements(SvXMLExport& rExport)
    : m_aScriptElement(rExport, XML_NAMESPACE_OFFICE,
                       (rExport.AddAttribute(XML_NAMESPACE_SCRIPT, token::XML_LANGUAGE,
                                             GetXMLToken(token::XML_NP_OOO) + ":Python"),
                        token::XML_SCRIPT),
                       true, true)
    , m_aLibrariesElement(rExport, XML_NAMESPACE_OOO, token::XML_LIBRARIES, true, true)
{
}

void exportStream(const css::uno::Reference<css::io::XStream>& xStream, SvXMLExport& rExport)
{
    css::uno::Reference<css::io::XTextInputStream2> xTextInput
        = css::io::TextInputStream::create(rExport.getComponentContext());
    xTextInput->setInputStream(xStream->getInputStream());
    rExport.Characters(xTextInput->readString(css::uno::Sequence<sal_Unicode>(), false));
}

void exportFromStorage(const css::uno::Reference<css::embed::XStorage>& xStorage,
                       SvXMLExport& rExport)
{
    std::optional<LibraryElements> aLibraryElements;

    for (const auto& sName : xStorage->getElementNames())
    {
        if (!xStorage->isStreamElement(sName))
            continue;

        OUString sLibraryName;

        if (!sName.endsWith(u".py", &sLibraryName))
            continue;

        // Lazily open the script and libraries tags the first time we encounter a library so that
        // we don’t add them to documents that don’t have any Python scripts
        if (!aLibraryElements)
            aLibraryElements.emplace(rExport);

        rExport.AddAttribute(XML_NAMESPACE_OOO, token::XML_NAME, sLibraryName);
        SvXMLElementExport aLibraryEmbedded(rExport, XML_NAMESPACE_OOO, token::XML_LIBRARY_EMBEDDED,
                                            true, true);
        SvXMLElementExport aSourceCode(rExport, XML_NAMESPACE_OOO, token::XML_SOURCE_CODE, true,
                                       false);

        exportStream(xStorage->openStreamElement(sName, css::embed::ElementModes::READ), rExport);
    }
}
} // anonymous namespace

void exportPythonScripts(const css::uno::Reference<css::frame::XModel>& xModel,
                         SvXMLExport& rExport)
{
    css::uno::Reference<css::document::XStorageBasedDocument> xDocument(xModel,
                                                                        css::uno::UNO_QUERY);

    if (!xDocument.is())
        return;

    css::uno::Reference<css::embed::XStorage> xDocumentStorage = xDocument->getDocumentStorage();

    if (!xDocumentStorage.is())
        return;

    css::uno::Reference<css::embed::XStorage>* pxStorage = &xDocumentStorage;

    static const OUString aStorageParts[] = {
        u"Scripts"_ustr,
        u"python"_ustr,
    };
    css::uno::Reference<css::embed::XStorage> axStorage[std::size(aStorageParts)];

    for (size_t i = 0; i < std::size(aStorageParts); ++i)
    {
        try
        {
            if (!(*pxStorage)->isStorageElement(aStorageParts[i]))
                return;
        }
        catch (const css::container::NoSuchElementException&)
        {
            return;
        }

        axStorage[i]
            = (*pxStorage)->openStorageElement(aStorageParts[i], css::embed::ElementModes::READ);

        if (!axStorage[i].is())
            return;

        pxStorage = axStorage + i;
    }

    exportFromStorage(*pxStorage, rExport);
}
} // xmloff namespace

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
