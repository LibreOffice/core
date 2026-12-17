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

#pragma once

#include <comphelper/OAccessible.hxx>
#include <comphelper/comphelperdllapi.h>
#include <cppuhelper/implbase.hxx>
#include <rtl/ref.hxx>

#include <com/sun/star/accessibility/XAccessibleRelationSet.hpp>

#include <mutex>
#include <vector>

using css::accessibility::AccessibleRelationType;

namespace comphelper
{
struct AccessibleRelation
{
    css::accessibility::AccessibleRelationType eRelationType;
    std::vector<rtl::Reference<comphelper::OAccessible>> aTargets;

    AccessibleRelation(css::accessibility::AccessibleRelationType eType,
                       const std::vector<rtl::Reference<comphelper::OAccessible>>& rTargets)
        : eRelationType(eType)
        , aTargets(rTargets)
    {
    }
};
}

/** @descr
        This base class provides an implementation of the
        <code>XAccessibleRelationSet</code> UNO interface.
*/
class COMPHELPER_DLLPUBLIC AccessibleRelationSetHelper final
    : public cppu::WeakImplHelper<css::accessibility::XAccessibleRelationSet>
{
public:
    AccessibleRelationSetHelper();

    rtl::Reference<AccessibleRelationSetHelper> Clone() const;

private:
    AccessibleRelationSetHelper(const AccessibleRelationSetHelper& rHelper);
    virtual ~AccessibleRelationSetHelper() override;

public:
    //=====  XAccessibleRelationSet  ==========================================
    virtual sal_Int32 SAL_CALL getRelationCount() override;
    virtual css::accessibility::AccessibleRelation SAL_CALL getRelation(sal_Int32 nIndex) override;
    virtual sal_Bool SAL_CALL
    containsRelation(css::accessibility::AccessibleRelationType eRelationType) override;
    virtual css::accessibility::AccessibleRelation SAL_CALL
    getRelationByType(AccessibleRelationType eRelationType) override;

    void AddRelation(const css::accessibility::AccessibleRelationType eRelationType,
                     const std::vector<rtl::Reference<comphelper::OAccessible>>& rTargets);

private:
    /// Mutex guarding this object.
    mutable std::mutex maMutex;
    /// The implementation of this helper interface.
    std::vector<comphelper::AccessibleRelation> maRelations;
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
