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

#include <sal/config.h>

#include <com/sun/star/lang/IndexOutOfBoundsException.hpp>
#include <o3tl/safeint.hxx>
#include <comphelper/accessiblerelationsethelper.hxx>
#include <comphelper/sequence.hxx>

using namespace ::com::sun::star;

namespace
{
css::accessibility::AccessibleRelation
lcl_getRelationByType(std::vector<css::accessibility::AccessibleRelation>& raRelations,
                      AccessibleRelationType eRelationType)
{
    for (const auto& aRelation : raRelations)
    {
        if (aRelation.RelationType == eRelationType)
            return aRelation;
    }
    return css::accessibility::AccessibleRelation();
}
}

AccessibleRelationSetHelper::AccessibleRelationSetHelper ()
{
}

AccessibleRelationSetHelper::AccessibleRelationSetHelper (const AccessibleRelationSetHelper& rHelper)
    : cppu::WeakImplHelper<XAccessibleRelationSet>(rHelper),
      maRelations(rHelper.maRelations)
{
}

rtl::Reference<AccessibleRelationSetHelper> AccessibleRelationSetHelper::Clone() const
{
    std::scoped_lock aGuard (maMutex);
    return new AccessibleRelationSetHelper(*this);
}

AccessibleRelationSetHelper::~AccessibleRelationSetHelper()
{
}

sal_Int32 SAL_CALL
    AccessibleRelationSetHelper::getRelationCount(  )
{
    std::scoped_lock aGuard (maMutex);

    return maRelations.size();
}

css::accessibility::AccessibleRelation SAL_CALL
AccessibleRelationSetHelper::getRelation(sal_Int32 nIndex)
{
    std::scoped_lock aGuard (maMutex);

    if ((nIndex < 0) || (o3tl::make_unsigned(nIndex) >= maRelations.size()))
        throw lang::IndexOutOfBoundsException();

    return maRelations[nIndex];
}

sal_Bool SAL_CALL
    AccessibleRelationSetHelper::containsRelation(AccessibleRelationType eRelationType)
{
    std::scoped_lock aGuard (maMutex);

    css::accessibility::AccessibleRelation defaultRelation; // default is INVALID
    css::accessibility::AccessibleRelation relationByType
        = lcl_getRelationByType(maRelations, eRelationType);
    return relationByType.RelationType != defaultRelation.RelationType;
}

css::accessibility::AccessibleRelation SAL_CALL
AccessibleRelationSetHelper::getRelationByType(AccessibleRelationType eRelationType)
{
    std::scoped_lock aGuard (maMutex);

    return lcl_getRelationByType(maRelations, eRelationType);
}

void AccessibleRelationSetHelper::AddRelation(
    const css::accessibility::AccessibleRelationType eRelationType,
    const css::uno::Sequence<css::uno::Reference<css::accessibility::XAccessible>>& rTargetSet)
{
    std::scoped_lock aGuard (maMutex);

    for (auto& aRelation: maRelations)
    {
        if (aRelation.RelationType == eRelationType)
        {
            aRelation.TargetSet = comphelper::concatSequences(aRelation.TargetSet, rTargetSet);
            return;
        }
    }
    maRelations.push_back(css::accessibility::AccessibleRelation(eRelationType, rTargetSet));
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
