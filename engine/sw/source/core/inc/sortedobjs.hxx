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
#ifndef INCLUDED_SW_SOURCE_CORE_INC_SORTEDOBJS_HXX
#define INCLUDED_SW_SOURCE_CORE_INC_SORTEDOBJS_HXX

#include <vector>
#include <sal/types.h>
#include <swdllapi.h>

class SwAnchoredObject;

/// While alive (during a layout action or initial frame creation), sort keys are assumed not to
/// change, so SwSortedObjs::Insert() checks each list only before its first insert in the scope.
class SW_DLLPUBLIC SwSortedObjsFreezeScope final
{
private:
    sal_uInt64 mnPreviousEpoch;

public:
    SwSortedObjsFreezeScope();
    ~SwSortedObjsFreezeScope();

    SwSortedObjsFreezeScope(const SwSortedObjsFreezeScope&) = delete;
    SwSortedObjsFreezeScope& operator=(const SwSortedObjsFreezeScope&) = delete;
};

/** class for collecting anchored objects

    for #i28701#
    Anchored objects can be inserted and deleted. The entries can be directly
    accessed via index.
    An anchored object is inserted sorted. The sort criteria are:
    - anchor type
      - order 1: to-page, 2: to-fly, 3: to-paragraph|to-character|as-character
    - anchor node
    - wrapping style (inclusive layer)
      - order 1: wrapping style != css::text::WrapTextMode_THROUGH and not in hell layer,
        2: wrapping style = css::text::WrapTextMode_THROUGH or in hell layer
    - wrapping style influence
      - order 1: NONE_SUCCESSIVE_POSITIONED, 2: NONE_CONCURRENT_POSITIONED
    - again anchor type
      - order 1: to-paragraph, 2: to-character, 3: as-character
    - anchor node position
    - internal anchor order number
    - split fly precede / follow relation
      - order 1: precede, 2: follow
    If one of the sort criteria attributes of an anchored object changes,
    the sorting has to be updated - use method <Update(..)>
*/
class SW_DLLPUBLIC SwSortedObjs
{
    private:
        std::vector< SwAnchoredObject* > maSortedObjLst;
        std::vector< SwAnchoredObject* > maObjectsNeedingAnchorFrameCheck;
        sal_uInt64 mnLastFreezeEpoch;
        bool mbAlwaysCheckInFreezeEpoch;

    public:
        typedef std::vector<SwAnchoredObject*>::const_iterator const_iterator;
        SwSortedObjs();
        ~SwSortedObjs();

        size_t size() const;

        /** direct access to the entries

            @param _nIndex
            input parameter - index of entry, valid value range [0..size()-1]
        */
        SwAnchoredObject* operator[]( size_t _nIndex ) const;
        const_iterator begin() const
            { return maSortedObjLst.cbegin(); };
        const_iterator end() const
            { return maSortedObjLst.cend(); };

        const std::vector<SwAnchoredObject*>& GetObjectsNeedingAnchorFrameCheck() const
            { return maObjectsNeedingAnchorFrameCheck; }

        // Check before frame-side assertions/operations that happen before Insert().
        void CheckSortedBeforeInsert(const SwAnchoredObject* pNewObject = nullptr);
        bool Insert(SwAnchoredObject& _rAnchoredObj, bool bSortedAlreadyChecked = false);

        void Remove( SwAnchoredObject& _rAnchoredObj );

        bool Contains( const SwAnchoredObject& _rAnchoredObj ) const;

        /** method to update the position of the given anchored object in the
            sorted list

            @return boolean, indicating success of the update.
        */
        void Update(const SwAnchoredObject& _rAnchoredObj);
        void UpdateAll();

        /** Position of object <_rAnchoredObj> in sorted list

            Returns the number of the list position of object <_rAnchoredObj>.
            Returns <size()>, if object isn't contained in list.

            @return size_t
            Number of the list position of object <_rAnchoredObj>
        */
        size_t ListPosOf( const SwAnchoredObject& _rAnchoredObj ) const;

        bool is_sorted() const;
};

#endif

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
