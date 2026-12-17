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

#ifndef INCLUDED_UNOTOOLS_ACCESSIBLERELATIONSETHELPER_HXX
#define INCLUDED_UNOTOOLS_ACCESSIBLERELATIONSETHELPER_HXX

#include <unotools/unotoolsdllapi.h>

#include <com/sun/star/accessibility/XAccessibleRelationSet.hpp>
#include <cppuhelper/implbase.hxx>
#include <mutex>
#include <vector>

using css::accessibility::AccessibleRelationType;

//= XAccessibleRelationSet helper classes

//... namespace utl .......................................................
namespace utl
{
/** @descr
        This base class provides an implementation of the
        <code>AccessibleRelationSet</code> service.
*/
class UNOTOOLS_DLLPUBLIC AccessibleRelationSetHelper final
    : public cppu::WeakImplHelper<css::accessibility::XAccessibleRelationSet>
{
public:
    AccessibleRelationSetHelper();

    css::uno::Reference<css::accessibility::XAccessibleRelationSet> Clone() const;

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

    /// @throws uno::RuntimeException
    void AddRelation(const css::accessibility::AccessibleRelation& rRelation);

    //=====  XTypeProvider  ===================================================

    /** Returns a sequence of all supported interfaces.
    */
    virtual css::uno::Sequence<css::uno::Type> SAL_CALL getTypes() override;

private:
    /// Mutex guarding this object.
    mutable std::mutex maMutex;
    /// The implementation of this helper interface.
    std::vector<css::accessibility::AccessibleRelation> maRelations;
};
}
//... namespace utl .......................................................
#endif

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
