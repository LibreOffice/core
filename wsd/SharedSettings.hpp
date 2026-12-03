/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include <common/JsonUtil.hpp>
#include <wsd/CacheUtil.hpp>

#include <Poco/DigestEngine.h>
#include <Poco/JSON/Object.h>
#include <Poco/SHA2Engine.h>
#include <Poco/URI.h>

#include <string>

/// The shared settings a CheckFileInfo answer names: the URI the settings are fetched from
/// and the configuration id derived from it. The id is "shared-" followed by the SHA-256, in hex,
/// of its source: the scheme, host and port of the WOPI host that answered, "-", the cache id of
/// the URI, and "-" and the stamp when the answer carries one. All are empty when the answer names
/// no SharedSettings.
class SharedSettings
{
public:
    SharedSettings(const Poco::URI& wopiUrl, const Poco::JSON::Object::Ptr& wopiInfo)
    {
        if (auto settingsJSON = wopiInfo->getObject("SharedSettings"))
        {
            JsonUtil::findJSONValue(settingsJSON, "uri", _uri);
            _configIdSource = wopiUrl.getScheme() + '_' + wopiUrl.getHost() + ':'
                              + std::to_string(wopiUrl.getPort()) + '-'
                              + Cache::getConfigId(_uri);

            std::string stamp;
            JsonUtil::findJSONValue(settingsJSON, "stamp", stamp);
            if (!stamp.empty())
                _configIdSource.append("-").append(stamp);

            Poco::SHA2Engine engine(Poco::SHA2Engine::SHA_256);
            engine.update(_configIdSource);
            _configId = "shared-" + Poco::DigestEngine::digestToHex(engine.digest());
        }
    }

    const std::string& getConfigId() const { return _configId; }

    const std::string& getConfigIdSource() const { return _configIdSource; }

    const std::string& getUri() const { return _uri; }

private:
    std::string _uri;
    std::string _configIdSource;
    std::string _configId;
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
