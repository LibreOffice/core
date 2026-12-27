/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include <rtl/ref.hxx>

#include "xmlictxt.hxx"

namespace writerperfect::exp
{
/// Handler for <draw:frame>.
class XMLTextFrameContext : public XMLImportContext
{
public:
    XMLTextFrameContext(XMLImport& rImport);

    rtl::Reference<XMLImportContext>
    CreateChildContext(const OUString& rName,
                       const cpo::uno::Reference<cpo::xml::sax::XAttributeList>& xAttribs) override;

    void
    startElement(const OUString& rName,
                 const cpo::uno::Reference<cpo::xml::sax::XAttributeList>& xAttribs) override;
    void endElement(const OUString& rName) override;
};

} // namespace writerperfect::exp

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
