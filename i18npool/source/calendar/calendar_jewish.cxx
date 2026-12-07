/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the LibreOffice project.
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


#include <calendar_jewish.hxx>
#include <nativenumbersupplier.hxx>

#include <com/sun/star/i18n/CalendarDisplayCode.hpp>
#include <com/sun/star/i18n/NativeNumberMode.hpp>
#include <unicode/gregocal.h>

using namespace ::com::sun::star::i18n;

namespace i18npool {

// not used
//static UErrorCode status; // status is shared in all calls to Calendar, it has to be reset for each call.

Calendar_jewish::Calendar_jewish()
{
    UErrorCode status = U_ZERO_ERROR;
    m_xHebrew.reset(icu::Calendar::createInstance(icu::Locale("@calendar=hebrew"), status));
    assert(status == U_ZERO_ERROR);
    cCalendar = u"com.sun.star.i18n.Calendar_jewish"_ustr;
}

// The following C++ code is translated from the Lisp code in
// ``Calendrical Calculations'' by Nachum Dershowitz and Edward M. Reingold,
// Software---Practice & Experience, vol. 20, no. 9 (September, 1990),
// pp. 899--928.

// This code is in the public domain, but any use of it
// should acknowledge its source.
// https://web.archive.org/web/20010222054702/http://www.ntu.edu.sg/home/ayxyan/date1.txt

// True if year is an Hebrew leap year
static bool HebrewLeapYear(sal_Int32 year) {
    return ((((7 * year) + 1) % 19) < 7);
}

// map field value from gregorian calendar to other calendar, it can be overwritten by derived class.
void Calendar_jewish::mapFromGregorian()
{
    int year = fieldValue[CalendarFieldIndex::YEAR];
    if (fieldValue[CalendarFieldIndex::ERA] == 0)
        year = 1 - year;
    int month = fieldValue[CalendarFieldIndex::MONTH];
    int day = fieldValue[CalendarFieldIndex::DAY_OF_MONTH];

    UErrorCode status = U_ZERO_ERROR;
    icu::GregorianCalendar greg(year, month, day, status);
    assert(status == U_ZERO_ERROR);
    UDate udate = greg.getTime(status);
    assert(status == U_ZERO_ERROR);
    m_xHebrew->setTime(udate, status);
    assert(status == U_ZERO_ERROR);

    year = m_xHebrew->get(UCAL_YEAR, status);
    assert(status == U_ZERO_ERROR);
    month = m_xHebrew->get(UCAL_MONTH, status); // 0-indexed (0 = Tishrei, 5 = Adar I, 6 = Adar/Adar II)
    assert(status == U_ZERO_ERROR);
    day = m_xHebrew->get(UCAL_DATE, status);
    assert(status == U_ZERO_ERROR);

    // Convert from civil to ecclesiastical calendar.
    sal_Int16 nMonth;
    if (month >= 7) // Nisan..Elul
        nMonth = month - 7;
    else if (month <= 4) // Tishri..Shevat
        nMonth = month + 6;
    else if (month == 5) // Adar I
        nMonth = 11;
    else // Adar, or Adar II in a leap year
        nMonth = HebrewLeapYear(year) ? 12 : 11;

    fieldValue[CalendarFieldIndex::ERA] = year <= 0 ? 0 : 1;
    fieldValue[CalendarFieldIndex::MONTH] = nMonth;
    fieldValue[CalendarFieldIndex::DAY_OF_MONTH] = static_cast<sal_Int16>(day);
    fieldValue[CalendarFieldIndex::YEAR] = static_cast<sal_Int16>(year <= 0 ? 1 - year : year);
}

#define FIELDS  ((1 << CalendarFieldIndex::ERA) | (1 << CalendarFieldIndex::YEAR) | (1 << CalendarFieldIndex::MONTH) | (1 << CalendarFieldIndex::DAY_OF_MONTH))
// map field value from other calendar to gregorian calendar, it should be implemented.
void Calendar_jewish::mapToGregorian()
{
    if (!(fieldSet & FIELDS))
        return;

    int year = fieldSetValue[CalendarFieldIndex::YEAR];
    if (fieldSetValue[CalendarFieldIndex::ERA] == 0)
        year = 1 - year;
    int month = fieldSetValue[CalendarFieldIndex::MONTH];

    // Convert from ecclesiastical to civil calendar.
    int nCivilMonth;
    if (month <= 5) // Nisan..Elul
        nCivilMonth = month + 7;
    else if (month <= 10) // Tishri..Shevat
        nCivilMonth = month - 6;
    else if (month == 11) // Adar I in a leap year, else Adar
        nCivilMonth = HebrewLeapYear(year) ? 5 : 6;
    else // Adar II
        nCivilMonth = 6;

    UErrorCode status = U_ZERO_ERROR;
    m_xHebrew->clear();
    m_xHebrew->set(year, nCivilMonth, fieldSetValue[CalendarFieldIndex::DAY_OF_MONTH]);
    UDate udate = m_xHebrew->getTime(status);
    assert(status == U_ZERO_ERROR);
    icu::GregorianCalendar greg(status);
    assert(status == U_ZERO_ERROR);
    greg.setTime(udate, status);
    assert(status == U_ZERO_ERROR);

    fieldSetValue[CalendarFieldIndex::ERA] = static_cast<sal_Int16>(greg.get(UCAL_ERA, status));
    fieldSetValue[CalendarFieldIndex::YEAR] = static_cast<sal_Int16>(greg.get(UCAL_YEAR, status));
    fieldSetValue[CalendarFieldIndex::MONTH] = static_cast<sal_Int16>(greg.get(UCAL_MONTH, status));
    fieldSetValue[CalendarFieldIndex::DAY_OF_MONTH] = static_cast<sal_Int16>(greg.get(UCAL_DATE, status));
    assert(status == U_ZERO_ERROR);
    fieldSet |= FIELDS;
}

// Methods in XExtendedCalendar
OUString SAL_CALL
Calendar_jewish::getDisplayString( sal_Int32 nCalendarDisplayCode, sal_Int16 /*nNativeNumberMode*/ )
{
    const sal_Int16 nNativeNumberMode = NativeNumberMode::NATNUM2;  // make Hebrew number for Jewish calendar

    if (nCalendarDisplayCode == CalendarDisplayCode::SHORT_YEAR) {
        sal_Int32 value = getValue(CalendarFieldIndex::YEAR) % 1000; // take last 3 digits
        return mxNatNum->getNativeNumberString(OUString::number(value), aLocale, nNativeNumberMode );
    }
    else
        return Calendar_gregorian::getDisplayString(nCalendarDisplayCode, nNativeNumberMode );
}

}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
