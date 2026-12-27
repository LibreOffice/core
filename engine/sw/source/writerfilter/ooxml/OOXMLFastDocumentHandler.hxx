/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 * This file incorporates work covered by the following license notice:
 *
 *   Licensed to the Apache Software Foundation (ASF) under one or more
 *   contributor license agreements. See the NOTICE file distributed
 *   with this work for additional information regarding copyright
 *   ownership. The ASF licenses this file to you under the Apache
 *   License, Version 2.0 (the "License"); you may not use this file
 *   except in compliance with the License. You may obtain a copy of
 *   the License at http://www.apache.org/licenses/LICENSE-2.0 .
 */

#pragma once

#include <cpo/uno/XComponentContext.hpp>
#include <cppuhelper/implbase.hxx>
#include <cpo/xml/sax/XFastDocumentHandler.hpp>
#include <dmapper/resourcemodel.hxx>
#include <ooxml/OOXMLDocument.hxx>
#include <rtl/ref.hxx>

namespace writerfilter::ooxml
{

class OOXMLFastContextHandler;

class OOXMLFastDocumentHandler : public cppu::WeakImplHelper<cpo::xml::sax::XFastDocumentHandler>
{
public:
    OOXMLFastDocumentHandler(
        cpo::uno::Reference< cpo::uno::XComponentContext > context,
        Stream* pStream,
        OOXMLDocument* pDocument,
        sal_Int32 nXNoteId );
    virtual ~OOXMLFastDocumentHandler() override;

    // cpo::xml::sax::XFastDocumentHandler:
    virtual void startDocument() override;
    virtual void endDocument() override;
    virtual void processingInstruction( const OUString& rTarget, const OUString& rData ) override;
    virtual void setDocumentLocator
    (const cpo::uno::Reference< cpo::xml::sax::XLocator > & xLocator) override;

    // cpo::xml::sax::XFastContextHandler:
    virtual void startFastElement
    (::sal_Int32 Element,
     const cpo::uno::Reference< cpo::xml::sax::XFastAttributeList > & Attribs) override;
    virtual void startUnknownElement
    (const OUString & Namespace,
     const OUString & Name,
     const cpo::uno::Reference< cpo::xml::sax::XFastAttributeList > & Attribs) override;
    virtual void endFastElement(::sal_Int32 Element) override;
    virtual void endUnknownElement
    (const OUString & Namespace,
     const OUString & Name) override;
    virtual cpo::uno::Reference< cpo::xml::sax::XFastContextHandler >
    createFastChildContext
    (::sal_Int32 Element,
     const cpo::uno::Reference< cpo::xml::sax::XFastAttributeList > & Attribs) override;
    virtual cpo::uno::Reference< cpo::xml::sax::XFastContextHandler >
    createUnknownChildContext
    (const OUString & Namespace,
     const OUString & Name,
     const cpo::uno::Reference< cpo::xml::sax::XFastAttributeList > & Attribs) override;
    virtual void characters(const OUString & aChars) override;

    void setIsSubstream( bool bSubstream );

private:
    OOXMLFastDocumentHandler(OOXMLFastDocumentHandler const &) = delete;
    void operator =(OOXMLFastDocumentHandler const &) = delete;

    cpo::uno::Reference< cpo::uno::XComponentContext > m_xContext;

    Stream * mpStream;
    OOXMLDocument* mpDocument;
    sal_Int32 mnXNoteId;
    mutable rtl::Reference<OOXMLFastContextHandler> mxContextHandler;
    rtl::Reference<OOXMLFastContextHandler> const & getContextHandler() const;
};
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
