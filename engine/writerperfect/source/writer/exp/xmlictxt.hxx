/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include <cpo/xml/sax/XDocumentHandler.hpp>

#include <cppuhelper/implbase.hxx>
#include <rtl/ref.hxx>

namespace writerperfect::exp
{
class XMLImport;

/// Base class for a handler of a single XML element during ODF -> librevenge conversion.
class XMLImportContext : public cppu::WeakImplHelper<cpo::xml::sax::XDocumentHandler>
{
public:
    XMLImportContext(XMLImport& rImport);
    XMLImport& GetImport() { return mrImport; }

    virtual rtl::Reference<XMLImportContext>
    CreateChildContext(const OUString& rName,
                       const cpo::uno::Reference<cpo::xml::sax::XAttributeList>& xAttribs);

    // XDocumentHandler
    void startDocument() override;
    void endDocument() override;
    void
    startElement(const OUString& rName,
                 const cpo::uno::Reference<cpo::xml::sax::XAttributeList>& xAttribs) override;
    void endElement(const OUString& rName) override;
    void characters(const OUString& rChars) override;
    void ignorableWhitespace(const OUString& rWhitespaces) override;
    void processingInstruction(const OUString& rTarget, const OUString& rData) override;
    void
    setDocumentLocator(const cpo::uno::Reference<cpo::xml::sax::XLocator>& xLocator) override;

private:
    XMLImport& mrImport;
};

} // namespace writerperfect::exp

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
