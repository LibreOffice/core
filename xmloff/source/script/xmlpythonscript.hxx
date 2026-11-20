/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include <sal/config.h>

#include <rtl/ustrbuf.hxx>
#include <xmloff/xmlimp.hxx>

namespace com::sun::star::embed
{
class XStorage;
}

namespace com::sun::star::frame
{
class XModel;
}

namespace xmloff
{
struct PythonStorageData
{
    static constexpr size_t N_PARTS = 2;
    css::uno::Reference<css::embed::XStorage> m_xDocumentStorage;
    css::uno::Reference<css::embed::XStorage> m_xStorageParts[N_PARTS];
};

class PythonLibrariesElement : public SvXMLImportContext
{
private:
    PythonStorageData m_aStorage;

public:
    PythonLibrariesElement(SvXMLImport& rImport,
                           const css::uno::Reference<css::frame::XModel>& xModel);

    css::uno::Reference<XFastContextHandler> SAL_CALL createFastChildContext(
        sal_Int32 Element,
        const css::uno::Reference<css::xml::sax::XFastAttributeList>& Attribs) override;
    void SAL_CALL endFastElement(sal_Int32 Element) override;
};

} // namespace xmloff

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
