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

#include "transliteration_commonclass.hxx"

namespace i18nutil { class oneToOneMapping; }

namespace i18npool {

typedef sal_Unicode (*TransFunc)(const sal_Unicode);

class transliteration_OneToOne : public transliteration_commonclass
{
public:
        OUString
        transliterateImpl( const OUString& inStr, sal_Int32 startPos, sal_Int32 nCount, boost::container::small_vector< sal_Int32, 64 >* pOffset ) override;

        sal_Unicode
        transliterateChar2Char( sal_Unicode inChar) override;

        // Methods which are shared.
        sal_Int16 getType() override;

        OUString
        foldingImpl( const OUString& inStr, sal_Int32 startPos, sal_Int32 nCount, boost::container::small_vector< sal_Int32, 64 >* pOffset ) override;

        bool
        equals( const OUString& str1, sal_Int32 pos1, sal_Int32 nCount1, sal_Int32& nMatch1,
                const OUString& str2, sal_Int32 pos2, sal_Int32 nCount2, sal_Int32& nMatch2 ) override;

        cpo::uno::Sequence< OUString >
        transliterateRange( const OUString& str1, const OUString& str2 ) override;

protected:
        TransFunc func;
        i18nutil::oneToOneMapping *table;
};

#define TRANSLITERATION_ONETOONE( name ) \
class name final : public transliteration_OneToOne \
{ \
public: \
    name (); \
    OUString \
    transliterateImpl( const OUString& inStr, sal_Int32 startPos, sal_Int32 nCount, boost::container::small_vector< sal_Int32, 64 >* pOffset ) \
     override; \
    sal_Unicode \
    transliterateChar2Char( sal_Unicode inChar) \
     override; \
};

TRANSLITERATION_ONETOONE( fullwidthToHalfwidth )
TRANSLITERATION_ONETOONE( FULLWIDTHKATAKANA_HALFWIDTHKATAKANA )
TRANSLITERATION_ONETOONE( FULLWIDTH_HALFWIDTH_LIKE_ASC )

class halfwidthToFullwidth final : public transliteration_OneToOne
{
public:
    halfwidthToFullwidth();
    OUString
    transliterateImpl( const OUString& inStr, sal_Int32 startPos, sal_Int32 nCount, boost::container::small_vector< sal_Int32, 64 >* pOffset ) override;
};
class HALFWIDTHKATAKANA_FULLWIDTHKATAKANA final : public transliteration_OneToOne
{
public:
    HALFWIDTHKATAKANA_FULLWIDTHKATAKANA();
    OUString
    transliterateImpl( const OUString& inStr, sal_Int32 startPos, sal_Int32 nCount, boost::container::small_vector< sal_Int32, 64 >* pOffset ) override;
};
class HALFWIDTH_FULLWIDTH_LIKE_JIS final : public transliteration_OneToOne
{
public:
    HALFWIDTH_FULLWIDTH_LIKE_JIS();
    OUString
    transliterateImpl( const OUString& inStr, sal_Int32 startPos, sal_Int32 nCount, boost::container::small_vector< sal_Int32, 64 >* pOffset ) override;
};

#undef TRANSLITERATION_ONETOONE

#define TRANSLITERATION_ONETOONE( name ) \
class name final : public transliteration_OneToOne \
{ \
public: \
    name (); \
};

TRANSLITERATION_ONETOONE(hiraganaToKatakana)
TRANSLITERATION_ONETOONE(katakanaToHiragana)
TRANSLITERATION_ONETOONE(largeToSmall_ja_JP)
TRANSLITERATION_ONETOONE(smallToLarge_ja_JP)

#undef TRANSLITERATION_ONETOONE

}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
