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

#ifndef INCLUDED_SVX_SOURCE_INC_XMLXTEXP_HXX
#define INCLUDED_SVX_SOURCE_INC_XMLXTEXP_HXX

#include <xmloff/xmlexp.hxx>

namespace com::sun::star {
    namespace container { class XNameContainer; }
    namespace document { class XGraphicStorageHandler; }
}
namespace cpo::xml::sax { class XDocumentHandler; }
namespace cpo::uno { template<class X> class Reference; }

class SvxXMLXTableExportComponent final : public SvXMLExport
{
public:
    SvxXMLXTableExportComponent(
        const cpo::uno::Reference< cpo::uno::XComponentContext >& xContext,
        const cpo::uno::Reference< cpo::xml::sax::XDocumentHandler > & xHandler,
        const cpo::uno::Reference< css::container::XNameContainer > & xTable,
        cpo::uno::Reference<css::document::XGraphicStorageHandler> const & xGraphicStorageHandler);

    virtual ~SvxXMLXTableExportComponent() override;

    /// @throws cpo::uno::RuntimeException
    static bool save( const OUString& rURL,
                      const cpo::uno::Reference< css::container::XNameContainer >& xTable,
                      const cpo::uno::Reference< css::embed::XStorage > &xStorage );

    // methods without content:
    virtual void ExportAutoStyles_() override;
    virtual void ExportMasterStyles_() override;
    virtual void ExportContent_() override;

private:
    bool exportTable() noexcept;
    const cpo::uno::Reference< css::container::XNameContainer > & mxTable;
};

#endif

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
