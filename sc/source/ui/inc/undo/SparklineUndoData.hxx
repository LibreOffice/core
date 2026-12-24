/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 */

#pragma once

#include <address.hxx>
#include <rangelst.hxx>
#include <memory>
#include <utility>

namespace sc
{
class SparklineGroup;

/** State of one sparkline before it is grouped or ungrouped, which is restored at undo */
struct SparklineUndoData
{
    SparklineUndoData(ScAddress const& rAddress, ScRangeList aDataRangeList,
                      std::shared_ptr<sc::SparklineGroup> pGroup)
        : m_aAddress(rAddress)
        , m_aDataRangeList(std::move(aDataRangeList))
        , m_pSparklineGroup(std::move(pGroup))
    {
    }

    ScAddress m_aAddress;
    ScRangeList m_aDataRangeList;
    std::shared_ptr<sc::SparklineGroup> m_pSparklineGroup;
};

} // namespace sc

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
