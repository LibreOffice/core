/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 */

#include <pdf/ExternalPDFStreams.hxx>

#include <algorithm>
#include <functional>
#include <string_view>

namespace vcl
{
sal_Int32 ExternalPDFStreams::store(BinaryDataContainer const& rDataContainer)
{
    const sal_uInt8* pData = rDataContainer.getData();
    const size_t nSize = rDataContainer.getSize();
    const size_t nHash = std::hash<std::string_view>()(
        std::string_view(reinterpret_cast<const char*>(pData), nSize));

    // a stream with the same hash is the same stream only when its bytes are the same
    const auto [itBegin, itEnd] = maStreamIndexMap.equal_range(nHash);
    for (auto it = itBegin; it != itEnd; ++it)
    {
        const BinaryDataContainer& rStored = maStreamList[it->second].maDataContainer;
        if (rStored.getSize() == nSize && std::equal(pData, pData + nSize, rStored.getData()))
            return it->second;
    }

    auto& rExternalStream = maStreamList.emplace_back();
    rExternalStream.maDataContainer = rDataContainer;
    const sal_Int32 nIndex = maStreamList.size() - 1;
    maStreamIndexMap.emplace(nHash, nIndex);
    return nIndex;
}

ExternalPDFStream& ExternalPDFStreams::get(sal_uInt32 nIndex) { return maStreamList.at(nIndex); }
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
