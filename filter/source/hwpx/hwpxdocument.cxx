
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "hwpxdocument.hxx"

#include <com/sun/star/embed/ElementModes.hpp>
#include <com/sun/star/embed/XStorage.hpp>
#include <com/sun/star/io/XStream.hpp>
#include <comphelper/storagehelper.hxx>

#include <cstring>

namespace
{
constexpr char MIME_TYPE[] = "application/hwp+zip";

bool lclHasStream(const css::uno::Reference<css::embed::XStorage>& xStorage, const OUString& rName)
{
    return xStorage.is() && xStorage->hasByName(rName) && xStorage->isStreamElement(rName);
}

bool lclHasHwpxMimeType(const css::uno::Reference<css::embed::XStorage>& xStorage)
{
    if (!lclHasStream(xStorage, u"mimetype"_ustr))
        return false;

    const auto xMimeStream
        = xStorage->openStreamElement(u"mimetype"_ustr, css::embed::ElementModes::READ);
    const auto xInputStream = xMimeStream->getInputStream();

    css::uno::Sequence<sal_Int8> aMimeType;
    xInputStream->readBytes(aMimeType, sizeof(MIME_TYPE));

    return aMimeType.getLength() == sizeof(MIME_TYPE) - 1
           && std::memcmp(aMimeType.getConstArray(), MIME_TYPE, sizeof(MIME_TYPE) - 1) == 0;
}
}

namespace hwpx
{
bool isHwpxPackage(const css::uno::Reference<css::io::XInputStream>& xInputStream)
{
    if (!xInputStream.is())
        return false;

    try
    {
        const auto xStorage = comphelper::OStorageHelper::GetStorageOfFormatFromInputStream(
            ZIP_STORAGE_FORMAT_STRING, xInputStream);

        if (!lclHasHwpxMimeType(xStorage))
            return false;

        const auto xContents
            = xStorage->openStorageElement(u"Contents"_ustr, css::embed::ElementModes::READ);

        return lclHasStream(xContents, u"content.hpf"_ustr)
               && lclHasStream(xContents, u"header.xml"_ustr)
               && lclHasStream(xContents, u"section0.xml"_ustr);
    }
    catch (const css::uno::Exception&)
    {
        return false;
    }
}
}
