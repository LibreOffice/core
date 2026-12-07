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

/*
 * Installation and management of configuration presets.
 * Functions: applyPresetConfig()
 */

#pragma once

#include <net/Socket.hpp>
#include <wsd/CacheUtil.hpp>

#include <Poco/Timestamp.h>

#include <functional>
#include <memory>
#include <set>
#include <string>
#include <vector>

class ClientSession;

class PresetsInstallTask : public std::enable_shared_from_this<PresetsInstallTask>
{
public:
    /// Called when the install is over. success is false only when the list of presets could not
    /// be read, so nothing was installed. A preset that could not be fetched does not fail the
    /// install: it is left out, and its destination path is in failedPresets.
    using FinishedCallback =
        std::function<void(bool success, const std::vector<std::string>& failedPresets)>;

private:
    // At most this many preset fetches run at once; the rest wait in _queuedPresets. Opening one
    // connection per preset in a single burst can exceed a host's or proxy's per-client connection
    // limit, turning one dropped connection into a document that never finishes loading. A user
    // report (cool#16075) put that limit somewhere between 8 and 9 simultaneous connections on
    // their setup; 4 stays comfortably under limits of that order while still fetching several
    // presets in parallel rather than falling back to one at a time.
    static constexpr std::size_t MaxConcurrentFetches = 4;

    std::set<std::string> _installingPresets;
    std::vector<CacheQuery> _queuedPresets;
    std::shared_ptr<ClientSession> _session;
    std::string _configId;
    std::string _presetsPath;
    // True for the presets of a whole configuration, which every user of that configuration
    // shares. False for the presets of one individual user:
    bool _sharedPresets;
    // Extension ids the integrator advertised for this round; anything present on disk under
    // <extensions>/ but not in this set after the install completes is a leftover from a prior
    // round (the integrator dropped that entry) and gets swept on completion:
    std::set<std::string> _expectedExtensions;
    // Time when this task started; the stale-extension sweep skips dirs whose last-modified time is
    // newer than this so a concurrent install task on the same configId (e.g. another
    // DocumentBroker for a sibling doc) cannot have its just-unpacked content wiped by ours:
    Poco::Timestamp _installStartTime;
    std::vector<FinishedCallback> _installFinishedCBs;
    // Destination paths of the presets whose fetch failed; those are left out.
    std::vector<std::string> _failedPresets;
    std::weak_ptr<SocketPoll> _poll;
    int _idCount;
    bool _reportedStatus;
    bool _overallSuccess;

    void asyncInstall(const std::string& uri, const std::string& stamp,
                      const std::string& fileName,
                      const std::shared_ptr<ClientSession>& session);

    // Starts the next queued preset fetch, if any and if a fetch slot is free.
    void launchNextPreset();

    void installPresetStarted(const std::string& id);

    void installPresetFinished(const std::string& id, const std::string& fileName,
                               bool presetResult);

    void completed();

    // Remove on-disk extension directories that the integrator no longer advertises in the current
    // settings round:
    void sweepStaleExtensions();

    void addGroup(const Poco::JSON::Object::Ptr& settings, const std::string& groupName,
                  std::vector<CacheQuery>& queries);

public:
    PresetsInstallTask(const std::shared_ptr<SocketPoll>& poll, const std::string& configId,
                       const std::string& presetsPath, bool sharedPresets,
                       const FinishedCallback& installFinishedCB);

    bool empty() const
    {
        return _installingPresets.empty();
    }

    void appendCallback(const FinishedCallback& installFinishedCB)
    {
        _installFinishedCBs.emplace_back(installFinishedCB);
    }

    void install(const Poco::JSON::Object::Ptr& settings,
                 const std::shared_ptr<ClientSession>& session);
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
