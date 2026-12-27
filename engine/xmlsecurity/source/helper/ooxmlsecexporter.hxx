/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include <memory>

#include <svl/sigstruct.hxx>

namespace com::sun::star
{
namespace embed
{
class XStorage;
}
}
namespace cpo::xml::sax { class XDocumentHandler; }
namespace cpo::uno { class XComponentContext; }

/// Writes a single OOXML digital signature.
class OOXMLSecExporter
{
    struct Impl;
    std::unique_ptr<Impl> m_pImpl;

public:
    OOXMLSecExporter(const cpo::uno::Reference<cpo::uno::XComponentContext>& xComponentContext,
                     const cpo::uno::Reference<css::embed::XStorage>& xRootStorage,
                     const cpo::uno::Reference<cpo::xml::sax::XDocumentHandler>& xDocumentHandler,
                     const SignatureInformation& rInformation);
    ~OOXMLSecExporter();
    void writeSignature();
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
