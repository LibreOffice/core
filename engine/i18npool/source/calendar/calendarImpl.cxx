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

#include <calendarImpl.hxx>
#include <calendar_gregorian.hxx>
#include <localedata.hxx>
#include <comphelper/processfactory.hxx>
#include <cppuhelper/supportsservice.hxx>

#include <cpo/uno/XComponentContext.hpp>

using namespace ::cpo::uno;
using namespace ::com::sun::star::i18n;
using namespace ::cpo::uno;

namespace i18npool {

CalendarImpl::CalendarImpl() : m_xContext(comphelper::getProcessComponentContext())
{
}

CalendarImpl::CalendarImpl(const Reference< XComponentContext > &rxContext) : m_xContext(rxContext)
{
    if (!m_xContext.is())
        throw RuntimeException(u"CalendarImpl::CalendarImpl: empty m_xContext"_ustr);
}

CalendarImpl::~CalendarImpl()
{
}

void
CalendarImpl::loadDefaultCalendarTZ( const css::lang::Locale& rLocale, const OUString& rTimeZone )
{
    const Sequence< Calendar2 > xC = LocaleDataImpl::get()->getAllCalendars2(rLocale);
    auto pCal = std::find_if(xC.begin(), xC.end(), [](const Calendar2& rCal) { return rCal.Default; });
    if (pCal == xC.end())
        throw RuntimeException(u"CalendarImpl::loadDefaultCalendarTZ: no default calendar found for this locale"_ustr);
    loadCalendarTZ(pCal->Name, rLocale, rTimeZone);
}

void
CalendarImpl::loadCalendarTZ( const OUString& uniqueID, const css::lang::Locale& rLocale, const OUString& rTimeZone )
{
    Reference < XCalendar > xNewCalendar;
    const OUString aCacheID( uniqueID + "_" + rTimeZone + "_" + rLocale.Language + "_" + rLocale.Country + "_" + rLocale.Variant);

    for (sal_Int32 i = 0; i < sal::static_int_cast<sal_Int32>(lookupTable.size()); i++) {
        lookupTableItem &listItem = lookupTable[i];
        if (aCacheID == listItem.m_aCacheID) {
            m_xCalendar = listItem.xCalendar;
            return;
        }
    }

    Reference < XInterface > xI = m_xContext->getServiceManager()->createInstanceWithContext(
              "com.sun.star.i18n.Calendar_" + uniqueID, m_xContext);

    if ( ! xI.is() ) {
        // check if the calendar is defined in localedata, load gregorian calendar service.
        const Sequence< Calendar2 > xC = LocaleDataImpl::get()->getAllCalendars2(rLocale);
        if (std::any_of(xC.begin(), xC.end(), [&uniqueID](const Calendar2& rCal) { return uniqueID == rCal.Name; }))
            xI = m_xContext->getServiceManager()->createInstanceWithContext(u"com.sun.star.i18n.Calendar_gregorian"_ustr, m_xContext);
    }

    if ( !xI.is() )
        throw RuntimeException(u"CalendarImpl::loadCalendarTZ: no calendar found for this locale"_ustr);
    xNewCalendar.set(xI, UNO_QUERY);

    bool bTimeZone = true;
    if (!rTimeZone.isEmpty())
    {
        /* XXX NOTE: currently (2019-06-19) calendar implementations derive
         * from Calendar_gregorian, even Hijri and Jewish. If that should
         * change in future this should be adapted. */
        Calendar_gregorian* pCal = dynamic_cast<Calendar_gregorian*>(xNewCalendar.get());
        bTimeZone = (pCal && pCal->setTimeZone(rTimeZone));
        if (!bTimeZone)
            // The calendar is usable but is not in the expected time zone.
            throw RuntimeException(u"CalendarImpl::loadCalendarTZ: the calendar is usable but is not in the expected time zone"_ustr);
    }

    xNewCalendar->loadCalendar(uniqueID, rLocale);

    lookupTable.emplace_back( aCacheID, xNewCalendar );

    m_xCalendar = xNewCalendar;
}

Calendar2
CalendarImpl::getLoadedCalendar2()
{
    if (!m_xCalendar.is())
        throw RuntimeException(u"CalendarImpl::getLoadedCalendar2: no calendar"_ustr);
    return m_xCalendar->getLoadedCalendar2();
}

::css::i18n::Calendar
CalendarImpl::getLoadedCalendar()
{
    if (!m_xCalendar.is())
        throw RuntimeException(u"CalendarImpl::getLoadedCalendar: no calendar"_ustr);
    return m_xCalendar->getLoadedCalendar();
}

Sequence< OUString >
CalendarImpl::getAllCalendars( const css::lang::Locale& rLocale )
{
    const Sequence< Calendar2 > xC = LocaleDataImpl::get()->getAllCalendars2(rLocale);
    Sequence< OUString > xSeq( xC.getLength() );
    std::transform(xC.begin(), xC.end(), xSeq.getArray(),
        [](const Calendar2& rCal) { return rCal.Name; });
    return xSeq;
}

void
CalendarImpl::setDateTime( double fTimeInDays )
{
    if (!m_xCalendar.is())
        throw RuntimeException(u"CalendarImpl::setDateTime: no calendar"_ustr);
    m_xCalendar->setDateTime( fTimeInDays );
}

double
CalendarImpl::getDateTime()
{
    if (!m_xCalendar.is())
        throw RuntimeException(u"CalendarImpl::getDateTime: no calendar"_ustr);
    return m_xCalendar->getDateTime();
}

void
CalendarImpl::setLocalDateTime( double fTimeInDays )
{
    if (!m_xCalendar.is())
        throw RuntimeException(u"CalendarImpl::setLocalDateTime: no calendar"_ustr);
    m_xCalendar->setLocalDateTime( fTimeInDays );
}

double
CalendarImpl::getLocalDateTime()
{
    if (!m_xCalendar.is())
        throw RuntimeException(u"CalendarImpl::getLocalDateTime: no calendar"_ustr);
    return m_xCalendar->getLocalDateTime();
}

void CalendarImpl::loadDefaultCalendar( const css::lang::Locale& rLocale )
{
    loadDefaultCalendarTZ( rLocale, OUString());
}

void CalendarImpl::loadCalendar( const OUString& uniqueID, const css::lang::Locale& rLocale )
{
    loadCalendarTZ( uniqueID, rLocale, OUString());
}

OUString
CalendarImpl::getUniqueID()
{
    if (!m_xCalendar.is())
        throw RuntimeException(u"CalendarImpl::getUniqueID: no calendar"_ustr);
    return m_xCalendar->getUniqueID();
}

void
CalendarImpl::setValue( sal_Int16 fieldIndex, sal_Int16 value )
{
    if (!m_xCalendar.is())
        throw RuntimeException(u"CalendarImpl::setValue: no calendar"_ustr);
    m_xCalendar->setValue( fieldIndex, value );
}

sal_Int16
CalendarImpl::getValue( sal_Int16 fieldIndex )
{
    if (!m_xCalendar.is())
        throw RuntimeException(u"CalendarImpl::getValue: no calendar"_ustr);
    return m_xCalendar->getValue( fieldIndex );
}

void
CalendarImpl::addValue( sal_Int16 fieldIndex, sal_Int32 amount )
{
    if (!m_xCalendar.is())
        throw RuntimeException(u"CalendarImpl::addValue: no calendar"_ustr);
    m_xCalendar->addValue( fieldIndex, amount);
}

sal_Int16
CalendarImpl::getFirstDayOfWeek()
{
    if (!m_xCalendar.is())
        throw RuntimeException(u"CalendarImpl::getFirstDayOfWeek: no calendar"_ustr);
    return m_xCalendar->getFirstDayOfWeek();
}

void
CalendarImpl::setFirstDayOfWeek( sal_Int16 day )
{
    if (!m_xCalendar.is())
        throw RuntimeException(u"CalendarImpl::setFirstDayOfWeek: no calendar"_ustr);
    m_xCalendar->setFirstDayOfWeek(day);
}

void
CalendarImpl::setMinimumNumberOfDaysForFirstWeek( sal_Int16 days )
{
    if (!m_xCalendar.is())
        throw RuntimeException(u"CalendarImpl::setMinimumNumberOfDaysForFirstWeek: no calendar"_ustr);
    m_xCalendar->setMinimumNumberOfDaysForFirstWeek(days);
}

sal_Int16
CalendarImpl::getMinimumNumberOfDaysForFirstWeek()
{
    if (!m_xCalendar.is())
        throw RuntimeException(u"CalendarImpl::getMinimumNumberOfDaysForFirstWeek: no calendar"_ustr);
    return m_xCalendar->getMinimumNumberOfDaysForFirstWeek();
}


OUString
CalendarImpl::getDisplayName( sal_Int16 displayIndex, sal_Int16 idx, sal_Int16 nameType )
{
    if (!m_xCalendar.is())
        throw RuntimeException(u"CalendarImpl::getDisplayName: no calendar"_ustr);
    return m_xCalendar->getDisplayName( displayIndex, idx, nameType );
}

sal_Int16
CalendarImpl::getNumberOfMonthsInYear()
{
    if (!m_xCalendar.is())
        throw RuntimeException(u"CalendarImpl::setDisplayName: no calendar"_ustr);
    return m_xCalendar->getNumberOfMonthsInYear();
}


sal_Int16
CalendarImpl::getNumberOfDaysInWeek()
{
    if (!m_xCalendar.is())
        throw RuntimeException(u"CalendarImpl::getNumberOfDaysInWeek: no calendar"_ustr);
    return m_xCalendar->getNumberOfDaysInWeek();
}


Sequence< CalendarItem >
CalendarImpl::getDays()
{
    if (!m_xCalendar.is())
        throw RuntimeException(u"CalendarImpl::setNumberOfDaysInWeek: no calendar"_ustr);
    return m_xCalendar->getDays();
}


Sequence< CalendarItem >
CalendarImpl::getMonths()
{
    if (!m_xCalendar.is())
        throw RuntimeException(u"CalendarImpl::getMonths: no calendar"_ustr);
    return m_xCalendar->getMonths();
}


Sequence< CalendarItem2 >
CalendarImpl::getDays2()
{
    if (!m_xCalendar.is())
        throw RuntimeException(u"CalendarImpl::getDays2: no calendar"_ustr);
    return m_xCalendar->getDays2();
}


Sequence< CalendarItem2 >
CalendarImpl::getMonths2()
{
    if (!m_xCalendar.is())
        throw RuntimeException(u"CalendarImpl::getMonths2: no calendar"_ustr);
    return m_xCalendar->getMonths2();
}


Sequence< CalendarItem2 >
CalendarImpl::getGenitiveMonths2()
{
    if (!m_xCalendar.is())
        throw RuntimeException(u"CalendarImpl::getGenitiveMonths2: no calendar"_ustr);
    return m_xCalendar->getGenitiveMonths2();
}


Sequence< CalendarItem2 >
CalendarImpl::getPartitiveMonths2()
{
    if (!m_xCalendar.is())
        throw RuntimeException(u"CalendarImpl::getPartitiveMonths2: no calendar"_ustr);
    return m_xCalendar->getPartitiveMonths2();
}


bool
CalendarImpl::isValid()
{
    if (!m_xCalendar.is())
        throw RuntimeException(u"CalendarImpl::isValid: no calendar"_ustr);
    return m_xCalendar->isValid();
}

OUString
CalendarImpl::getDisplayString( sal_Int32 nCalendarDisplayCode, sal_Int16 nNativeNumberMode )
{
    if (!m_xCalendar.is())
        throw RuntimeException(u"CalendarImpl::getDisplayString: no calendar"_ustr);
    return m_xCalendar->getDisplayString(nCalendarDisplayCode, nNativeNumberMode);
}

OUString
CalendarImpl::getImplementationName()
{
    return u"com.sun.star.i18n.CalendarImpl"_ustr;
}

bool
CalendarImpl::supportsService(const OUString& rServiceName)
{
    return cppu::supportsService(this, rServiceName);
}

Sequence< OUString >
CalendarImpl::getSupportedServiceNames()
{
    return { u"com.sun.star.i18n.LocaleCalendar"_ustr };
}

}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
