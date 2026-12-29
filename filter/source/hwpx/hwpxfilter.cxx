/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "hwpxfilter.hxx"
#include "hwpxdocument.hxx"

#include <com/sun/star/io/XInputStream.hpp>
#include <com/sun/star/uno/XComponentContext.hpp>
#include <comphelper/sequenceashashmap.hxx>
#include <cppuhelper/supportsservice.hxx>
#include <unotools/mediadescriptor.hxx>

namespace hwpx
{

sal_Bool SAL_CALL
HwpxFilter::filter(const css::uno::Sequence<css::beans::PropertyValue>& /*aDescriptor*/)
{
    // The HWPX reader is not implemented yet.
    return false;
}

void SAL_CALL HwpxFilter::cancel() {}

void SAL_CALL
HwpxFilter::setTargetDocument(const css::uno::Reference<css::lang::XComponent>& xDocument)
{
    m_xDocument = xDocument;
}

OUString SAL_CALL HwpxFilter::detect(css::uno::Sequence<css::beans::PropertyValue>& rDescriptor)
{
    OUString aTypeName;
    comphelper::SequenceAsHashMap aMediaDescriptor(rDescriptor);

    utl::MediaDescriptor::addInputStream(aMediaDescriptor);

    css::uno::Reference<css::io::XInputStream> xInputStream(
        aMediaDescriptor[utl::MediaDescriptor::PROP_INPUTSTREAM], css::uno::UNO_QUERY);

    if (hwpx::isHwpxPackage(xInputStream))
        aTypeName = u"writer_HWPX"_ustr;

    aMediaDescriptor >> rDescriptor;
    return aTypeName;
}

OUString SAL_CALL HwpxFilter::getImplementationName()
{
    return u"com.sun.star.comp.Writer.HWPXImportFilter"_ustr;
}

sal_Bool SAL_CALL HwpxFilter::supportsService(const OUString& rServiceName)
{
    return cppu::supportsService(this, rServiceName);
}

css::uno::Sequence<OUString> SAL_CALL HwpxFilter::getSupportedServiceNames()
{
    return { u"com.sun.star.document.ImportFilter"_ustr,
             u"com.sun.star.document.ExtendedTypeDetection"_ustr };
}

} // namespace hwpx

extern "C" SAL_DLLPUBLIC_EXPORT css::uno::XInterface*
hwpx_HWPXImportFilter_get_implementation(css::uno::XComponentContext*,
                                         css::uno::Sequence<css::uno::Any> const&)
{
    return cppu::acquire(new hwpx::HwpxFilter());
}
