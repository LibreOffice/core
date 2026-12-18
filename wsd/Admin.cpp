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
 * Implementation of administrative interface and websocket handlers.
 * Classes: AdminSocketHandler, MonitorSocketHandler, Admin
 */

#include <config.h>

#include "Admin.hpp"

#include <common/Anonymizer.hpp>
#include <common/Common.hpp>
#include <common/ConfigUtil.hpp>
#include <common/JsonUtil.hpp>
#include <common/Log.hpp>
#include <common/NumUtil.hpp>
#include <common/Protocol.hpp>
#include <common/SigUtil.hpp>
#include <common/StringVector.hpp>
#include <common/Unit.hpp>
#include <common/Uri.hpp>
#include <common/Util.hpp>
#include <net/Socket.hpp>
#if ENABLE_SSL
#include <net/SslSocket.hpp>
#endif
#include <net/WebSocketHandler.hpp>
#include <wsd/AdminModel.hpp>
#include <wsd/Auth.hpp>
#include <wsd/COOLWSD.hpp>

#include <Poco/JSON/Object.h>
#include <Poco/Net/HTTPRequest.h>

#include <algorithm>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <iomanip>
#include <set>
#include <sstream>
#include <string>
#include <poll.h>
#include <unistd.h>

using namespace COOLProtocol;

using Poco::Util::Application;

/// Process incoming websocket messages
void AdminSocketHandler::handleMessage(const std::vector<char> &payload)
{
    // FIXME: check fin, code etc.
    const std::string firstLine = getFirstLine(payload);
    StringVector tokens(StringVector::tokenize(firstLine, ' '));
    LOG_TRC("Recv: " << firstLine << " tokens " << tokens.size());

    if (tokens.empty())
    {
        LOG_TRC("too few tokens");
        return;
    }

    AdminModel& model = _admin->getModel();

    if (tokens.equals(0, "auth"))
    {
        std::string jwtToken;
        if (tokens.size() < 2 || !COOLProtocol::getTokenString(tokens[1], "jwt", jwtToken))
        {
            LOG_DBG("Auth command without any token");
            sendTextMessage("InvalidAuthToken");
            shutdown();
            ignoreInput();
            return;
        }

        bool decoded = true;
        try
        {
            jwtToken = Uri::decode(jwtToken);
        }
        catch (const Poco::URISyntaxException&)
        {
            decoded = false;
        }
        LOG_INF("Verifying JWT token: " << jwtToken);
        JWTAuth authAgent("admin", "admin", "admin");
        if (decoded && authAgent.verify(jwtToken))
        {
            LOG_TRC("JWT token is valid");
            _isAuthenticated = true;
            return;
        }
        else
        {
            LOG_DBG("Invalid auth token");
            sendTextMessage("InvalidAuthToken");
            shutdown();
            ignoreInput();
            return;
        }
    }

    if (!_isAuthenticated)
    {
        LOG_DBG("Not authenticated - message is '" << firstLine << "' " <<
                tokens.size() << " first: '" << tokens[0] << '\'');
        sendTextMessage("NotAuthenticated");
        shutdown();
        ignoreInput();
        return;
    }
    else if (tokens.equals(0, "documents") ||
             tokens.equals(0, "active_users_count") ||
             tokens.equals(0, "active_docs_count") ||
             tokens.equals(0, "mem_stats") ||
             tokens.equals(0, "cpu_stats") ||
             tokens.equals(0, "sent_activity") ||
             tokens.equals(0, "recv_activity") ||
             tokens.equals(0, "connection_activity") ||
             tokens.equals(0, "server_audit"))
    {
        const std::string result = model.query(tokens[0]);
        if (!result.empty())
            sendTextFrame(tokens[0] + ' ' + result);
    }
    else if (tokens.equals(0, "history"))
    {
        sendTextFrame("{ \"History\": " + model.getAllHistory() + '}');
    }
    else if (tokens.equals(0, "version"))
    {
        // Send COOL version information
        sendTextFrame("coolserver " + Util::getVersionJSON(EnableExperimental));

        // Send LOKit version information, and how it differs from ours, if it does.
        const std::shared_ptr<const COOLWSD::KitVersion> kitVersion = COOLWSD::getKitVersion();
        std::string lokitVersion = kitVersion->json;
        Poco::JSON::Object::Ptr versionObject;
        if (!kitVersion->mismatch.empty() && JsonUtil::parseJSON(lokitVersion, versionObject))
        {
            versionObject->set("Mismatch", kitVersion->mismatch);
            std::ostringstream oss;
            versionObject->stringify(oss);
            lokitVersion = oss.str();
        }

        sendTextFrame("lokitversion " + lokitVersion);
    }
    else if (tokens.equals(0, "subscribe") && tokens.size() > 1)
    {
        for (std::size_t i = 0; i < tokens.size() - 1; i++)
        {
            model.subscribe(_sessionId, tokens[i + 1]);
        }
    }
    else if (tokens.equals(0, "unsubscribe") && tokens.size() > 1)
    {
        for (std::size_t i = 0; i < tokens.size() - 1; i++)
        {
            model.unsubscribe(_sessionId, tokens[i + 1]);
        }
    }
    else if (tokens.equals(0, "mem_consumed"))
        sendTextFrame("mem_consumed " + std::to_string(_admin->getTotalMemoryUsage()));

    else if (tokens.equals(0, "total_avail_mem"))
        sendTextFrame("total_avail_mem " + std::to_string(_admin->getTotalAvailableMemory()));

    else if (tokens.equals(0, "sent_bytes"))
        sendTextFrame("sent_bytes " + std::to_string(model.getSentBytesTotal() / 1024));

    else if (tokens.equals(0, "recv_bytes"))
        sendTextFrame("recv_bytes " + std::to_string(model.getRecvBytesTotal() / 1024));

    else if (tokens.equals(0, "uptime"))
        sendTextFrame("uptime " + std::to_string(AdminModel::getServerUptimeSecs()));

    else if (tokens.equals(0, "log_lines"))
        sendTextFrame("log_lines " + _admin->getLogLines());

    else if (tokens.equals(0, "kill") && tokens.size() == 2)
    {
        try
        {
            const int pid = NumUtil::stoi(tokens[1]);
            LOG_INF("Admin request to kill PID: " << pid);

            std::set<pid_t> pids = model.getDocumentPids();
            if (pids.find(pid) != pids.end())
            {
                if (Admin::logAdminAction())
                {
                    LOG_ANY("Admin request to kill document ["
                            << Anonymizer::anonymizeUrl(model.getFilename(pid)) << "] with pid ["
                            << pid << "] and source IPAddress [" << _clientIPAdress << ']');
                }
                SigUtil::killChild(pid, SIGKILL);
            }
            else
            {
                LOG_ERR("Invalid PID to kill (not a document pid)");
            }
        }
        catch (std::invalid_argument&)
        {
            LOG_ERR("Invalid PID to kill (invalid argument): " << tokens[1]);
        }
        catch (std::out_of_range&)
        {
            LOG_ERR("Invalid PID to kill (out of range): " << tokens[1]);
        }
    }
    else if (tokens.equals(0, "settings"))
    {
        // for now, we have only these settings
        std::ostringstream oss;
        oss << "settings "
               "mem_stats_size=" << model.query("mem_stats_size") << ' '
            << "mem_stats_interval=" << _admin->getMemStatsInterval().count() << ' '
            << "cpu_stats_size="  << model.query("cpu_stats_size") << ' '
            << "cpu_stats_interval=" << _admin->getCpuStatsInterval().count() << ' '
            << "net_stats_size=" << model.query("net_stats_size") << ' '
            << "net_stats_interval=" << _admin->getNetStatsInterval().count() << ' '
            << "connection_stats_size=" << model.query("connection_stats_size") << ' '
            << "global_host_tcp_connections=" << net::Defaults.maxExtConnections << ' ';

        const DocProcSettings& docProcSettings = _admin->getDefDocProcSettings();
        oss << "limit_virt_mem_mb=" << docProcSettings.getLimitVirtMemMb() << ' '
            << "limit_stack_mem_kb=" << docProcSettings.getLimitStackMemKb() << ' '
            << "limit_file_size_mb=" << docProcSettings.getLimitFileSizeMb() << ' '
            << "limit_num_open_files=" << docProcSettings.getLimitNumberOpenFiles() << ' ';

        sendTextFrame(oss.str());
    }
    else if (tokens.equals(0, "channel_list"))
    {
        sendTextFrame("channel_list " + _admin->getChannelLogLevels());
    }
    else if (tokens.equals(0, "shutdown"))
    {
        LOG_INF("Setting ShutdownRequestFlag: Shutdown requested by admin.");
        if (Admin::logAdminAction())
        {
            LOG_ANY("Shutdown requested by admin with source IPAddress [" << _clientIPAdress
                                                                          << ']');
        }
        SigUtil::requestShutdown();
        return;
    }
    else if (tokens.equals(0, "set") && tokens.size() > 1)
    {
        for (size_t i = 1; i < tokens.size(); i++)
        {
            StringVector setting(StringVector::tokenize(tokens[i], '='));
            int settingVal = 0;
            try
            {
                settingVal = NumUtil::stoi(setting[1]);
            }
            catch (const std::exception&)
            {
                LOG_ERR("Invalid setting value: " << setting[1] <<
                        " for " << setting[0]);
                return;
            }

            const std::string settingName = setting[0];
            if (settingName == "mem_stats_size")
            {
                if (settingVal != std::stol(model.query(settingName)))
                {
                    model.setMemStatsSize(settingVal);
                }
            }
            else if (settingName == "mem_stats_interval")
            {
                const std::chrono::milliseconds interval{ settingVal };
                if (interval != _admin->getMemStatsInterval())
                {
                    _admin->rescheduleMemTimer(interval);
                    model.clearMemStats();
                    model.notify("settings mem_stats_interval=" + std::to_string(_admin->getMemStatsInterval().count()));
                }
            }
            else if (settingName == "cpu_stats_size")
            {
                if (settingVal != std::stol(model.query(settingName)))
                {
                    model.setCpuStatsSize(settingVal);
                }
            }
            else if (settingName == "cpu_stats_interval")
            {
                const std::chrono::milliseconds interval{ settingVal };
                if (interval != _admin->getCpuStatsInterval())
                {
                    _admin->rescheduleCpuTimer(interval);
                    model.clearCpuStats();
                    model.notify("settings cpu_stats_interval=" + std::to_string(_admin->getCpuStatsInterval().count()));
                }
            }
            else if (COOLProtocol::matchPrefix("limit_", settingName))
            {
                DocProcSettings docProcSettings = _admin->getDefDocProcSettings();
                if (settingName == "limit_virt_mem_mb")
                    docProcSettings.setLimitVirtMemMb(settingVal);
                else if (settingName == "limit_stack_mem_kb")
                    docProcSettings.setLimitStackMemKb(settingVal);
                else if (settingName == "limit_file_size_mb")
                    docProcSettings.setLimitFileSizeMb(settingVal);
                else if (settingName == "limit_num_open_files")
                    docProcSettings.setLimitNumberOpenFiles(settingVal);
                else
                    LOG_ERR("Unknown limit: " << settingName);

                model.notify("settings " + settingName + '=' + std::to_string(settingVal));
                _admin->setDefDocProcSettings(docProcSettings, true);
            }
        }
    }
    else if (tokens.equals(0, "update-log-levels") && tokens.size() > 1)
    {
        for (size_t i = 1; i < tokens.size(); i++)
        {
            StringVector _channel(StringVector::tokenize(tokens[i], '='));
            if (_channel.size() == 2)
            {
                _admin->setChannelLogLevel((_channel[0] != "?" ? _channel[0]: ""), _channel[1]);
            }
        }
        // Let's send back the current log levels in return. So the user can be sure of the values.
        sendTextFrame("channel_list " + _admin->getChannelLogLevels());
    }
    else if (tokens.equals(0, "updateroutetoken") && tokens.size() > 1)
    {
        // parse the json object of serverId to routeToken
        Poco::JSON::Object::Ptr object;
        if (JsonUtil::parseJSON(tokens[1], object))
        {
            std::string routeToken =
                JsonUtil::getJSONValue<std::string>(object, Util::getProcessIdentifier());
            if (!routeToken.empty())
            {
                COOLWSD::alertAllUsersInternal("updateroutetoken " + routeToken);
                COOLWSD::setRouteToken(std::move(routeToken));
            }
            else
            {
                LOG_ERR("Failed to update the route token, invalid serverId to routeToken json : "
                        << tokens[1]);
            }
        }
        else
        {
            LOG_ERR("Failed to update the route token, invalid JSON parsing: " << tokens[1]);
        }
    }
    else if (tokens.equals(0, "migrate"))
    {
        // migrate <saved|unsaved|readonly> <docKey> <routeToken> <serverId>
        if (tokens.size() < 5)
        {
            LOG_WRN("Incomplete migrate command with " << tokens.size()
                                                       << " arguments, five are expected");
            return;
        }

        const std::string docStatus = tokens[1];
        const std::string dockey = tokens[2];
        const std::string routeToken = tokens[3];
        const std::string serverId = tokens[4];
        if (dockey.empty() || routeToken.empty() || serverId.empty())
        {
            LOG_WRN("Empty argument in migrate command for docKey [" << dockey << ']');
            return;
        }

        // A document that is saved or read-only is handed over straight away. The state the
        // controller names only decides whether a save is asked for first, so a document that
        // has been saved since the controller looked at it still migrates.
        const bool alreadySaved = model.isDocSaved(dockey) || model.isDocReadOnly(dockey);
        const bool needsSave = !alreadySaved && docStatus == "unsaved";
        if (!needsSave && !alreadySaved)
        {
            LOG_WRN("Not migrating docKey [" << dockey << "], it is modified and the controller "
                                                "expects it to be ["
                                             << docStatus << "], so no save was asked for");
        }
        else
        {
            model.setMigratingInfo(dockey, routeToken, serverId);

            if (needsSave)
                COOLWSD::autoSave(dockey);

            // The route token and the server id come off the wire, so let the JSON writer quote
            // them.
            Poco::JSON::Object migrate;
            migrate.set("afterSave", false);
            migrate.set("saved", alreadySaved);
            migrate.set("routeToken", routeToken);
            migrate.set("serverId", serverId);
            std::ostringstream oss;
            oss << "migrate: ";
            migrate.stringify(oss);
            COOLWSD::alertUserInternal(dockey, oss.str());
        }

        if (SigUtil::getShutdownRequestFlag())
            COOLWSD::setMigrationMsgReceived(dockey);
    }
    else if (tokens.equals(0, "wopiSrcMap"))
    {
        sendTextFrame(model.getWopiSrcMap());
    }
    else if(tokens.equals(0, "verifyauth"))
    {
        std::string jwtToken;
        if (tokens.size() < 3 || !COOLProtocol::getTokenString(tokens[1], "jwt", jwtToken))
        {
            LOG_DBG("Auth command without a token or an id");
            sendTextFrame("InvalidAuthToken");
            return;
        }
        std::string id;
        (void)COOLProtocol::getTokenString(tokens[2], "id", id);

        try
        {
            jwtToken = Uri::decode(jwtToken);
        }
        catch (const Poco::URISyntaxException& exception)
        {
            LOG_DBG("Invalid URI syntax: " << exception.what());
        }

        LOG_INF("Verifying JWT token: " << jwtToken);
        JWTAuth authAgent("admin", "admin", "admin");
        if (authAgent.verify(jwtToken))
        {
            LOG_TRC("JWT token is valid");
            sendTextFrame("ValidAuthToken " + id);
        }
        else
        {
            LOG_DBG("Invalid auth token");
            sendTextFrame("InvalidAuthToken " + id);
        }
    }
    else if(tokens.equals(0, "closemonitor"))
    {
       _admin->setCloseMonitorFlag();
    }
}

std::atomic<uint64_t> AdminSocketHandler::NextSessionId(1);

AdminSocketHandler::AdminSocketHandler(Admin* adminManager,
                                       const std::weak_ptr<StreamSocket>& socket,
                                       const Poco::Net::HTTPRequest& request,
                                       bool allowedOrigin)
    : WebSocketHandler(socket.lock(), request, allowedOrigin)
    , _admin(adminManager)
    , _isAuthenticated(false)
{
    _sessionId = NextSessionId++;
    _clientIPAdress = socket.lock()->clientAddress();
}

AdminSocketHandler::AdminSocketHandler(Admin* adminManager)
    : WebSocketHandler(/* isClient = */ true, /* isMasking = */ true),
      _admin(adminManager),
      _isAuthenticated(true)
{
    _sessionId = NextSessionId++;
}

void AdminSocketHandler::sendTextFrame(const std::string& message)
{
    if constexpr (!Util::isFuzzing())
    {
        UNITWSD_CALL(onAdminQueryMessage(message));
    }

    if (_isAuthenticated)
    {
        LOG_TRC("send admin text frame '" << message << '\'');
        sendTextMessage(message);
    }
    else
        LOG_TRC("Skip sending message to non-authenticated client: '" << message << '\'');
}

void AdminSocketHandler::subscribeAsync(const std::shared_ptr<AdminSocketHandler>& handler)
{
    Admin &admin = Admin::instance();

    admin.addCallback([handler]
        {
            Admin &adminIn = Admin::instance();
            adminIn.getModel().subscribe(handler->_sessionId, handler);
        });
}

bool AdminSocketHandler::handleInitialRequest(
    const std::weak_ptr<StreamSocket> &socketWeak,
    const Poco::Net::HTTPRequest& request,
    bool allowedOrigin)
{
    if (!COOLWSD::AdminEnabled)
    {
        LOG_ERR_S("Request for disabled admin console");
        return false;
    }

    std::shared_ptr<StreamSocket> socket = socketWeak.lock();
    if (!socket)
    {
        LOG_ERR_S("Invalid socket while reading initial request");
        return false;
    }

    const std::string& requestURI = request.getURI();
    StringVector pathTokens(StringVector::tokenize(requestURI, '/'));

    if (request.has("Upgrade") && Util::iequal(request["Upgrade"], "websocket"))
    {
        Admin &admin = Admin::instance();
        auto handler = std::make_shared<AdminSocketHandler>(&admin, socketWeak,
                                                            request, allowedOrigin);
        socket->setHandler(handler);

        AdminSocketHandler::subscribeAsync(handler);

        return true;
    }

    http::Response response(http::StatusCode::BadRequest);
    response.setContentLength(0);
    LOG_INF_S("Admin::handleInitialRequest bad request");
    socket->send(response);

    return false;
}

/// An admin command processor.
Admin::Admin()
    : SocketPoll("admin")
    , _totalSysMemKb(Util::getTotalSystemMemoryKb())
    , _totalAvailMemKb(_totalSysMemKb)
    , _lastTotalMemory(0)
    , _lastJiffies(0)
    , _lastSentCount(0)
    , _lastRecvCount(0)
    , _cpuStatsTaskIntervalMs(DefStatsIntervalMs)
    , _memStatsTaskIntervalMs(DefStatsIntervalMs * 2)
    , _netStatsTaskIntervalMs(DefStatsIntervalMs * 2)
    , _cleanupIntervalMs(DefStatsIntervalMs * 10)
    , _forKitPid(-1)
{
    LOG_INF("Admin ctor");

    LOG_TRC("Total system memory:  " << _totalSysMemKb << " KB");

    // If there is a cgroup limit that is smaller still, apply it.
    const std::size_t cgroupMemLimitKb = Util::getCGroupMemLimit() / 1024;
    if (cgroupMemLimitKb > 0 && cgroupMemLimitKb < _totalAvailMemKb)
    {
        LOG_TRC("cgroup memory limit: " << cgroupMemLimitKb << " KB");
        _totalAvailMemKb = cgroupMemLimitKb;
    }
    else
        LOG_TRC("no cgroup memory limit");

    // If there is a cgroup soft-limit that is smaller still, apply that.
    const std::size_t cgroupMemSoftLimitKb = Util::getCGroupMemSoftLimit() / 1024;
    if (cgroupMemSoftLimitKb > 0 && cgroupMemSoftLimitKb < _totalAvailMemKb)
    {
        LOG_TRC("cgroup memory soft limit: " << cgroupMemSoftLimitKb << " KB");
        _totalAvailMemKb = cgroupMemSoftLimitKb;
    }
    else
        LOG_TRC("no cgroup memory soft limit");

    // Reserve some minimum memory (1 MB, arbitrarily)
    // as headroom. Otherwise, coolwsd might fail to
    // clean-up Kits when we run out, and by then we die.
    // This should be enough to update DocBroker containers,
    // take locks, print logs, etc. during cleaning up.
    std::size_t minHeadroomKb = 1024;

    // If we have a manual percentage cap, apply it.
    const double memLimit = ConfigUtil::getConfigValue<double>("memproportion", 80.0);
    if (memLimit > 0.0)
    {
        const double headroom = _totalAvailMemKb * (100. - memLimit) / 100.;
        if (minHeadroomKb < headroom)
            minHeadroomKb = static_cast<std::size_t>(headroom);
    }

    if (_totalAvailMemKb > minHeadroomKb)
    {
        _totalAvailMemKb -= minHeadroomKb;
    }

    if (Util::getCGroupMemUsage() > 0)
        LOG_INF("Memory usage is read from the cgroup: memory.current less inactive_file");
    else
        LOG_INF("Memory usage is estimated: coolwsd PSS, forkit RSS and dirty pages of the kits");

    const size_t totalUsedMemKb = getTotalMemoryUsage();
    _model.addMemStats(totalUsedMemKb);

    LOG_INF(
        std::setprecision(2)
        << "Total available memory: " << _totalAvailMemKb << " KB ("
        << _totalAvailMemKb / (1024 * 1024.) << " GB), System memory: " << _totalSysMemKb << " KB ("
        << _totalSysMemKb / (1024 * 1024.) << " GB), cgroup limit: " << cgroupMemLimitKb
        << " KB, cgroup soft-limit: " << cgroupMemSoftLimitKb
        << " KB, configured memproportion: " << memLimit << "%, actual percentage of system total: "
        << (_totalSysMemKb ? (_totalAvailMemKb * 100. / _totalSysMemKb) : 100)
        << "%, current usage: " << totalUsedMemKb << " KB ("
        << (_totalAvailMemKb ? (totalUsedMemKb * 100. / _totalAvailMemKb) : 100) << "% of limit)");

    if (_totalAvailMemKb < 1000 * 1024)
        LOG_ERR("Low memory condition detected: only " << _totalAvailMemKb / 1024
                                                       << " MB of RAM available");

    LOG_INF("Hardware threads: " << std::thread::hardware_concurrency());
}

Admin::~Admin()
{
    LOG_INF("~Admin dtor.");
}

void Admin::pollingThread()
{
    _model.setThreadOwner(ProcUtil::getThreadId());

    std::chrono::steady_clock::time_point lastCPU = std::chrono::steady_clock::now();
    std::chrono::steady_clock::time_point lastMem = lastCPU;
    std::chrono::steady_clock::time_point lastNet = lastCPU;
    std::chrono::steady_clock::time_point lastCleanup = lastCPU;

    const static auto SystemClockTicks = sysconf(_SC_CLK_TCK);
    static constexpr auto MaxProximityToTargetPeriod = MinStatsIntervalMs / 8;

    while (!isStop() && !SigUtil::getShutdownRequestFlag())
    {
        const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();

        auto cpuWait = _cpuStatsTaskIntervalMs -
            std::chrono::duration_cast<std::chrono::milliseconds>(now - lastCPU);
        if (cpuWait <= MaxProximityToTargetPeriod) // Close enough
        {
            const size_t currentJiffies = getTotalCpuUsage();
            const size_t cpuPercent =
                100 * 1000 * currentJiffies / (SystemClockTicks * _cpuStatsTaskIntervalMs.count());
            _model.addCpuStats(cpuPercent);

            cpuWait += _cpuStatsTaskIntervalMs;
            lastCPU = now;
        }

        auto memWait = _memStatsTaskIntervalMs -
            std::chrono::duration_cast<std::chrono::milliseconds>(now - lastMem);
        if (memWait <= MaxProximityToTargetPeriod) // Close enough
        {
            // disable watchdog to avoid Document::updateMemoryDirty noise
            disableWatchdog();
            _model.UpdateMemoryDirty();
            enableWatchdog();

            const size_t totalMem = getTotalMemoryUsage();
            _model.addMemStats(totalMem);

            if (totalMem != _lastTotalMemory)
            {
                // If our total memory consumption is above limit, cleanup
                triggerMemoryCleanup(totalMem);

                _lastTotalMemory = totalMem;
            }

            notifyDocsMemDirtyChanged();

            memWait += _memStatsTaskIntervalMs;
            lastMem = now;
        }

        auto netWait = _netStatsTaskIntervalMs -
            std::chrono::duration_cast<std::chrono::milliseconds>(now - lastNet);
        if (netWait <= MaxProximityToTargetPeriod) // Close enough
        {
            const uint64_t sentCount = _model.getSentBytesTotal();
            const uint64_t recvCount = _model.getRecvBytesTotal();

            _model.addSentStats(sentCount - _lastSentCount);
            _model.addRecvStats(recvCount - _lastRecvCount);
            _model.addConnectionStats(StreamSocket::getExternalConnectionCount());

            if (_lastRecvCount != recvCount || _lastSentCount != sentCount)
            {
                LOGA_TRC(Admin, "Total Data sent: " << sentCount << ", recv: " << recvCount);
                _lastRecvCount = recvCount;
                _lastSentCount = sentCount;
            }

            netWait += _netStatsTaskIntervalMs;
            lastNet = now;
        }

        auto cleanupWait = _cleanupIntervalMs;
        if (_defDocProcSettings.getCleanupSettings().getEnable())
        {
            if (now > lastCleanup)
            {
                cleanupWait -=
                    std::chrono::duration_cast<std::chrono::milliseconds>(now - lastCleanup);
            }

            if (cleanupWait <= MaxProximityToTargetPeriod) // Close enough
            {
                cleanupResourceConsumingDocs();
                if (_defDocProcSettings.getCleanupSettings().getLostKitGracePeriod())
                    cleanupLostKits();

                cleanupWait += _cleanupIntervalMs;
                lastCleanup = now;
            }
        }

        // (re)-connect (with sync. DNS - urk) to one monitor at a time, the one whose retry
        // interval elapsed first.
        auto earliest = std::min_element(_pendingConnects.begin(), _pendingConnects.end(),
                                         [](const MonitorConnectRecord& lhs,
                                            const MonitorConnectRecord& rhs)
                                         { return lhs.getWhen() < rhs.getWhen(); });
        if (earliest != _pendingConnects.end() && earliest->getWhen() < now)
        {
            const std::string uri = earliest->getUri();
            _pendingConnects.erase(earliest);
            connectToMonitorSync(uri);
        }

        bool dumpMetrics = true;
        if (_dumpMetrics.compare_exchange_strong(dumpMetrics, false))
        {
            std::ostringstream oss(Util::makeDumpStateStream());
            oss << "Start Admin " << getpid() << " Dump State:\n";

            dumpState(oss);

            oss << "End Admin " << getpid() << " Dump State.\n";

            const std::string str = oss.str();
            fprintf(stderr, "%s", str.c_str());
            LOG_WRN(str);
        }

        // Handle websockets & other work.
        const auto timeout =
            capAndRoundInterval(std::min({ cpuWait, memWait, netWait, cleanupWait }));
        LOGA_TRC(Admin, "Admin poll for " << timeout);
        pollUntilDeadline(now + timeout); // continue with ms for admin, settings etc.
    }

    if (!COOLWSD::IndirectionServerEnabled)
        return;

    // Without a monitor connection to the controller nothing will hand these documents a new
    // route, so every DocumentBroker is told the migration message it waits for has arrived and
    // cleans its document up.
    //
    // The controller is the monitor named by indirection_endpoint.controller_monitor_url. A
    // configuration that names none falls back to a monitor whose address carries the word
    // controller.
    const std::string controllerUri =
        ConfigUtil::getString("indirection_endpoint.controller_monitor_url", "");
    bool controllerMonitorConnection = false;
    bool controllerFoundNotConnected = false;
    std::string openMonitors;
    for (const auto& pair : _monitorSockets)
    {
        if (!openMonitors.empty())
            openMonitors += ", ";
        openMonitors += pair.first;

        const bool isController = controllerUri.empty()
                                      ? pair.first.find("controller") != std::string::npos
                                      : Util::iequal(pair.first, controllerUri);
        if (!isController)
            continue;

        if (pair.second->isConnected())
        {
            controllerMonitorConnection = true;
            break;
        }

        controllerFoundNotConnected = true;
    }

    if (!controllerMonitorConnection)
    {
        LOG_ERR("Monitor connection to the controller doesn't exist, skipping shutdown migration. "
                "The controller is "
                << (controllerUri.empty()
                        ? std::string("the monitor whose address carries the word controller, "
                                      "since indirection_endpoint.controller_monitor_url is empty")
                        : "indirection_endpoint.controller_monitor_url [" + controllerUri + ']')
                << ". Monitors currently open: [" << openMonitors << "]. "
                << (controllerFoundNotConnected
                        ? "The controller was among them, but its socket is not connected."
                        : "None of them is the controller."));
        COOLWSD::setAllMigrationMsgReceived();
        return;
    }

    _model.sendShutdownReceivedMsg();

    static const std::chrono::microseconds closeMonitorMsgTimeout = ConfigUtil::getConfigValue(
        "indirection_endpoint.migration_timeout_secs", std::chrono::seconds(180));

    std::chrono::time_point<std::chrono::steady_clock> closeMonitorMsgStartTime =
        std::chrono::steady_clock::now();
    while (!_closeMonitor)
    {
        LOG_DBG("Waiting for migration to complete before closing the monitor");
        const auto now = std::chrono::steady_clock::now();
        const auto elapsedMicroS =
            std::chrono::duration_cast<std::chrono::microseconds>(now - closeMonitorMsgStartTime);
        if (elapsedMicroS > closeMonitorMsgTimeout)
        {
            LOG_WRN("Timed out waiting for the migration server to respond within the configured "
                    "timeout of "
                    << closeMonitorMsgTimeout);
            break;
        }
        poll(closeMonitorMsgTimeout - elapsedMicroS);
    }

    // if monitor closes early we set the _migrateMsgReceived for each docbroker
    // so that docbroker can cleanup the documents
    if (_closeMonitor)
        COOLWSD::setAllMigrationMsgReceived();
}

void Admin::modificationAlert(const std::string& docKey, pid_t pid, bool value){
    addCallback([this, docKey, pid, value] { _model.modificationAlert(docKey, pid, value); });
}

void Admin::uploadedAlert(const std::string& docKey, pid_t pid, bool value)
{
    addCallback([this, docKey, pid, value] { _model.uploadedAlert(docKey, pid, value); });
}

void Admin::mergeServerAudit(const std::map<std::string, std::string>& entries)
{
    addCallback([this, entries] { _model.mergeServerAudit(entries); });
}

void Admin::addDoc(const std::string& docKey, pid_t pid, const std::string& filename,
                   const std::string& sessionId, const std::string& userName, const std::string& userId,
                   const std::weak_ptr<FILE>& smapsFp, const std::string& wopiSrc, bool readOnly)
{
    addCallback([this, docKey, pid, filename, sessionId, userName, userId, smapsFp, wopiSrc, readOnly] {
        _model.addDocument(docKey, pid, filename, sessionId, userName, userId, smapsFp, Poco::URI(wopiSrc), readOnly);
    });
}

void Admin::rmDoc(const std::string& docKey, const std::string& sessionId)
{
    addCallback([this, docKey, sessionId] { _model.removeDocument(docKey, sessionId); });
}

void Admin::rmDoc(const std::string& docKey)
{
    LOG_INF("Removing complete doc [" << docKey << "] from Admin.");
    addCallback([this, docKey]{ _model.removeDocument(docKey); });
}

void Admin::rescheduleMemTimer(std::chrono::milliseconds interval)
{
    _memStatsTaskIntervalMs = capAndRoundInterval(interval);
    LOG_INF("Memory stats interval changed - New interval: " << _memStatsTaskIntervalMs);
    _netStatsTaskIntervalMs = capAndRoundInterval(interval); // Until we support modifying this.
    LOG_INF("Network stats interval changed - New interval: " << _netStatsTaskIntervalMs);
    wakeup();
}

void Admin::rescheduleCpuTimer(std::chrono::milliseconds interval)
{
    _cpuStatsTaskIntervalMs = capAndRoundInterval(interval);
    LOG_INF("CPU stats interval changed - New interval: " << _cpuStatsTaskIntervalMs);
    wakeup();
}

std::time_t Admin::getLastActivityTime() const
{
    return _model.getLastActivityTime();
}

size_t Admin::getTotalMemoryUsage() const
{
    // The cgroup holds coolwsd, the forkit and the kits, and counts their memory as the kernel
    // does when it applies the cgroup limit.
    const size_t cgroupUsageKb = Util::getCGroupMemUsage() / 1024;
    if (cgroupUsageKb > 0)
        return cgroupUsageKb;

    // To simplify and clarify this; since load, link and pre-init all
    // inside the forkit - we should account all of our fixed cost of
    // memory to the forkit; and then count only dirty pages in the clients
    // since we know that they share everything else with the forkit.
    const size_t forkitRssKb = ProcUtil::getMemoryUsageRSS(_forKitPid);
    const size_t wsdPssKb = ProcUtil::getMemoryUsagePSS(ProcUtil::getProcessId());
    const size_t kitsDirtyKb = _model.getKitsMemoryUsage();
    const size_t totalMem = wsdPssKb + forkitRssKb + kitsDirtyKb;

    return totalMem;
}

size_t Admin::getTotalCpuUsage() const
{
    const size_t forkitJ = ProcUtil::getCpuUsage(_forKitPid);
    const size_t wsdJ = ProcUtil::getCpuUsage(ProcUtil::getProcessId());

    if (_lastJiffies == 0)
    {
        _lastJiffies = forkitJ + wsdJ;
        return 0;
    }

    const size_t kitsJ = _model.getKitsJiffies();
    const size_t totalJ = ((forkitJ + wsdJ) - _lastJiffies) + kitsJ;
    _lastJiffies = forkitJ + wsdJ;

    return totalJ;
}

std::chrono::milliseconds Admin::getMemStatsInterval() const
{
    ASSERT_CORRECT_THREAD();
    return _memStatsTaskIntervalMs;
}

std::chrono::milliseconds Admin::getCpuStatsInterval() const
{
    ASSERT_CORRECT_THREAD();
    return _cpuStatsTaskIntervalMs;
}

std::chrono::milliseconds Admin::getNetStatsInterval() const
{
    ASSERT_CORRECT_THREAD();
    return _netStatsTaskIntervalMs;
}

std::string Admin::getChannelLogLevels() const
{
    std::string result = "wsd=" + Log::getLogLevelName("wsd");

    result += " kit=" + (_forkitLogLevel.empty() != true ? _forkitLogLevel: Log::getLogLevelName("wsd"));

    return result;
}

void Admin::setChannelLogLevel(const std::string& channelName, std::string level)
{
    ASSERT_CORRECT_THREAD();

    if (channelName == "wsd")
        Log::setLogLevelByName("wsd", level);

    else if (channelName == "kit")
    {
        COOLWSD::setLogLevelsOfKits(level); // For current kits.
        COOLWSD::sendMessageToForKit("setloglevel " + level); // For forkit and future kits.
        _forkitLogLevel = std::move(level); // We will remember this setting rather than asking forkit its loglevel.
    }
}

std::string Admin::getLogLines() const
{
    ASSERT_CORRECT_THREAD();

    try
    {
        static const std::string fName = ConfigUtil::getPathFromConfig("logging.file.property[0]");
        std::ifstream infile(fName);

        std::size_t lineCount = 500;
        std::string line;
        std::deque<std::string> lines;

        while (std::getline(infile, line))
        {
            std::istringstream iss(line);
            lines.push_back(line);
            if (lines.size() > lineCount)
            {
                lines.pop_front();
            }
        }

        infile.close();

        if (lines.size() < lineCount)
        {
            lineCount = lines.size();
        }

        line.clear(); // Use the same variable to include result.
        if (lineCount > 0)
        {
            line.reserve(lineCount * 128); // Avoid repeated resizing.
            // Newest will be on top.
            for (std::size_t i = lineCount; i-- > 0;)
            {
                line += '\n';
                line += lines[i];
            }
        }

        return line;
    }
    catch (const std::exception&) {
        return "Could not read the log file.";
    }
}

AdminModel& Admin::getModel()
{
    return _model;
}

void Admin::updateLastActivityTime(const std::string& docKey)
{
    addCallback([this, docKey]{ _model.updateLastActivityTime(docKey); });
}


void Admin::addBytes(const std::string& docKey, uint64_t sent, uint64_t recv)
{
    addCallback([this, docKey, sent, recv] { _model.addBytes(docKey, sent, recv); });
}

void Admin::setViewLoadDuration(const std::string& docKey, const std::string& sessionId, std::chrono::milliseconds viewLoadDuration)
{
    addCallback([this, docKey, sessionId, viewLoadDuration]{ _model.setViewLoadDuration(docKey, sessionId, viewLoadDuration); });
}

void Admin::setDocWopiDownloadDuration(const std::string& docKey, std::chrono::milliseconds wopiDownloadDuration)
{
    addCallback([this, docKey, wopiDownloadDuration]{ _model.setDocWopiDownloadDuration(docKey, wopiDownloadDuration); });
}

void Admin::setDocWopiUploadDuration(const std::string& docKey, const std::chrono::milliseconds uploadDuration)
{
    addCallback([this, docKey, uploadDuration]{ _model.setDocWopiUploadDuration(docKey, uploadDuration); });
}

void Admin::addErrorExitCounters(unsigned segFaultCount, unsigned killedCount,
                                 unsigned oomKilledCount)
{
    addCallback([this, segFaultCount, killedCount, oomKilledCount]
                { _model.addErrorExitCounters(segFaultCount, killedCount, oomKilledCount); });
}

void Admin::addLostKitsTerminated(unsigned lostKitsTerminated)
{
    addCallback([this, lostKitsTerminated]{ _model.addLostKitsTerminated(lostKitsTerminated); });
}

void Admin::addSaveError(std::string name)
{
    addCallback([this, name = std::move(name)] { _model.addSaveError(name); });
}

void Admin::routeTokenSanityCheck()
{
    addCallback([this] { _model.routeTokenSanityCheck(); });
}

void Admin::sendShutdownReceivedMsg()
{
    addCallback([this] { _model.sendShutdownReceivedMsg(); });
}

void Admin::notifyForkit()
{
    std::ostringstream oss;
    oss << "setconfig limit_virt_mem_mb " << _defDocProcSettings.getLimitVirtMemMb() << '\n'
        << "setconfig limit_stack_mem_kb " << _defDocProcSettings.getLimitStackMemKb() << '\n'
        << "setconfig limit_file_size_mb " << _defDocProcSettings.getLimitFileSizeMb() << '\n'
        << "setconfig limit_num_open_files " << _defDocProcSettings.getLimitNumberOpenFiles() << '\n';

    COOLWSD::sendMessageToForKit(oss.str());
}

namespace
{
/// Similar to std::clamp(), old libstdc++ doesn't have it.
template <typename T> T clamp(const T& n, const T& lower, const T& upper)
{
    return std::max(lower, std::min(n, upper));
}
} // namespace

size_t Admin::getMemoryCleanupThresholdKb() const
{
    static const double memLimit = ConfigUtil::getConfigValue<double>("memproportion", 80.0);
    return memLimit == 0.0 ? 0 : _totalAvailMemKb;
}

void Admin::triggerMemoryCleanup(const size_t totalMem)
{
    // Trigger mem cleanup when we are consuming too much memory (as configured by sysadmin)
    // A memproportion of 0 turns the cleanup off. Otherwise the proportion is already applied to
    // _totalAvailMemKb, as the headroom taken off in the constructor.
    static const double memLimit = ConfigUtil::getConfigValue<double>("memproportion", 80.0);
    if (memLimit == 0.0 || _totalAvailMemKb == 0)
    {
        LOGA_TRC(Admin, "Total memory consumed: " << totalMem <<
                " KB. Not configured to do memory cleanup. Skipping memory cleanup.");
        return;
    }

    LOGA_TRC(Admin, "Total memory consumed: " << totalMem << " KB. Available memory: "
                                              << _totalAvailMemKb << " KB.");

    const double memToFreePercentage =
        (totalMem / static_cast<double>(_totalAvailMemKb) - 1.) * 100.;
    int64_t memToFreeKb = clamp<double>(static_cast<double>(totalMem) - _totalAvailMemKb, 0,
                                        std::numeric_limits<int>::max());

    // Don't kill documents to save a MB or two.
    constexpr int64_t MinMemToFreeKB = 1024;
    if (memToFreeKb <= MinMemToFreeKB)
    {
        return;
    }

    ++_memoryCleanupPassCount;

    // prepare document list sorted by most idle times
    const std::vector<DocBasicInfo> docList = _model.getDocumentsSortedByIdle();

    LOG_WRN("OOM: Memory to free: " << memToFreePercentage << "% (" << memToFreeKb
                                    << " KB) of the available memory of " << _totalAvailMemKb
                                    << " KB, from " << docList.size() << " docs");

    for (const auto& doc : docList)
    {
        LOG_TRC("OOM Document: DocKey: [" << doc.getDocKey() << "], Idletime: ["
                                          << doc.getIdleTime() << "]," " Saved: ["
                                          << doc.getSaved() << "], Mem: [" << doc.getMem() << ']');
        if (doc.getSaved())
        {
            // Kill the saved documents first.
            LOG_WRN("OOM: Killing saved document with DocKey ["
                    << doc.getDocKey() << "], Idletime: [" << doc.getIdleTime() << "] using "
                    << doc.getMem() << " KB - vs. memToFree " << memToFreeKb << " KB");
            COOLWSD::closeDocument(doc.getDocKey(), "oom");
            ++_memoryCleanupCloseCount;

            memToFreeKb -= doc.getMem();
        }
        else if (doc.getIdleTime() > 30 /* seconds */)
        {
            // Save unsaved documents.
            LOG_DBG("Saving document: DocKey [" << doc.getDocKey() << ']');
            COOLWSD::autoSave(doc.getDocKey());
            ++_memoryCleanupSaveCount;

            // Account for things that are saving in the same way
            // We don't want to allocate a lot of memory saving
            // things either.
            memToFreeKb -= doc.getMem();
        }

        if (memToFreeKb <= MinMemToFreeKB)
            break;
    }
    if (memToFreeKb > MinMemToFreeKB)
    {
        ++_memoryCleanupTooFewDocsCount;
        LOG_WRN("OOM: failed to identify enough inactive documents to cleanup");
        // FIXME: perhaps we should then target the largest documents ...
    }
}

void Admin::notifyDocsMemDirtyChanged()
{
    _model.notifyDocsMemDirtyChanged();
}

void Admin::cleanupResourceConsumingDocs()
{
    _model.cleanupResourceConsumingDocs();
}

void Admin::cleanupLostKits()
{
    if (Util::isKitInProcess())
        return; // we might look lost ourselves.

    static std::map<pid_t, std::time_t> mapKitsLost;
    std::set<pid_t> internalKitPids;
    std::vector<int> kitPids;
    int pid;
    unsigned lostKitsTerminated = 0;
    size_t gracePeriod = _defDocProcSettings.getCleanupSettings().getLostKitGracePeriod();

    internalKitPids = COOLWSD::getKitPids();
    AdminModel::getKitPidsFromSystem(&kitPids);

    for (auto itProc = kitPids.begin(); itProc != kitPids.end(); itProc ++)
    {
        pid = *itProc;
        if (internalKitPids.find(pid) == internalKitPids.end())
        {
            // Check if this is our kit process (forked from our ForKit process)
            if (ProcUtil::getStatFromPid(pid, 3) == size_t(_forKitPid))
                mapKitsLost.insert(std::pair<pid_t, std::time_t>(pid, std::time(nullptr)));
        }
        else
            mapKitsLost.erase(pid);
    }

    for (auto itLost = mapKitsLost.begin(); itLost != mapKitsLost.end();)
    {
        if (std::time(nullptr) - itLost->second > time_t(gracePeriod))
        {
            pid = itLost->first;
            if (::kill(pid, 0) == 0)
            {
                if (::kill(pid, SIGKILL) == -1)
                    LOG_ERR("Detected lost kit [" << pid << "]. Failed to send SIGKILL.");
                else
                {
                    lostKitsTerminated ++;
                    LOG_ERR("Detected lost kit [" << pid << "]. Sent SIGKILL for termination.");
                }
            }

            itLost = mapKitsLost.erase(itLost);
        }
        else
            itLost ++;
    }

    if (lostKitsTerminated)
        Admin::instance().addLostKitsTerminated(lostKitsTerminated);
}

void Admin::dumpState(std::ostream& os) const
{
    SocketPoll::dumpState(os);

    os << "Monitor sockets: " << _monitorSockets.size() << ":\n";
    if (!_monitorSockets.empty())
    {
        for (const auto& socket : _monitorSockets)
        {
            os << socket.first << ": " << (socket.second->isConnected() ? "" : "dis")
               << "connected\n";
        }
    }

    const auto now = std::chrono::steady_clock::now();
    os << "Pending monitor connects: " << _pendingConnects.size() << ":\n";
    for (const auto& pending : _pendingConnects)
    {
        const auto remaining =
            std::chrono::duration_cast<std::chrono::milliseconds>(pending.getWhen() - now);
        if (remaining >= std::chrono::milliseconds::zero())
            os << pending.getUri() << ": due in " << remaining << '\n';
        else
            os << pending.getUri() << ": overdue by " << -remaining << '\n';
    }

    os << "Admin Metrics:\n";
    getMetrics(os);
    os << '\n';
}

MonitorSocketHandler::MonitorSocketHandler(Admin *admin, const std::string &uri)
    : AdminSocketHandler(admin)
    , _uri(uri)
    , _connecting(true)
{
}

int MonitorSocketHandler::getPollEvents(std::chrono::steady_clock::time_point now,
                    int64_t &timeoutMaxMicroS)
{
    if (_connecting)
    {
        LOG_TRC("Waiting for outbound connection to complete");
        return POLLOUT;
    }
    else
        return AdminSocketHandler::getPollEvents(now, timeoutMaxMicroS);
}

void MonitorSocketHandler::performWrites(std::size_t capacity)
{
    LOG_TRC("Outbound monitor - connected");
    _connecting = false;
    return AdminSocketHandler::performWrites(capacity);
}

/// Schedules another attempt at this monitor, after the retry interval the
/// configuration gives it, and says what left it needing one. It returns false
/// when the configuration names no such monitor, in which case nothing is
/// scheduled.
static bool scheduleMonitorRetry(const std::string& uri, const std::string_view reason)
{
    const std::string uriWithoutParam = uri.substr(0, uri.find('?'));
    for (const auto& monitor : Admin::getMonitorList())
    {
        if (!Util::iequal(monitor.first, uriWithoutParam))
            continue;

        LOG_ERR("Monitor " << uri << ' ' << reason << ", re-trying in " << monitor.second
                           << " seconds");
        Admin::instance().scheduleMonitorConnect(
            uri, std::chrono::steady_clock::now() + std::chrono::seconds(monitor.second));
        return true;
    }
    return false;
}

/// Takes the socket out of the map, so the next attempt at this monitor starts a new connection,
/// and schedules that attempt while the configuration still names the monitor.
void MonitorSocketHandler::onDisconnect()
{
    Admin::instance().deleteMonitorSocket(_uri.substr(0, _uri.find('?')));

    if (!scheduleMonitorRetry(_uri, "dis-connected"))
        LOG_TRC("Remove monitor " << _uri);
}

void Admin::connectToMonitorSync(const std::string &uri)
{
    ASSERT_CORRECT_THREAD();

    const std::string uriWithoutParam = uri.substr(0, uri.find('?'));
    if (_monitorSockets.find(uriWithoutParam) != _monitorSockets.end())
    {
        LOG_TRC("Monitor connection with uri:" << uri << " already exist");
        return;
    }

    LOG_TRC("Add monitor " << uri);
    auto handler = std::make_shared<MonitorSocketHandler>(this, uri);
    if (!insertNewWebSocketSync(Poco::URI(uri), handler))
    {
        // The monitor stays out of _monitorSockets, so the attempt scheduled here gets
        // past the check above and connects again.
        if (!scheduleMonitorRetry(uri, "could not be reached"))
            LOG_TRC("Remove monitor " << uri);
        return;
    }

    static const bool logMonitorConnect =
        ConfigUtil::getConfigValue<bool>("admin_console.logging.monitor_connect", true);
    if (logMonitorConnect)
    {
        LOG_ANY("Connected to remote monitor with uri [" << uriWithoutParam << ']');
    }

    _monitorSockets.insert({uriWithoutParam, handler});
    AdminSocketHandler::subscribeAsync(handler);
}

void Admin::scheduleMonitorConnect(const std::string &uri, std::chrono::steady_clock::time_point when)
{
    ASSERT_CORRECT_THREAD();

    MonitorConnectRecord todo;
    todo.setWhen(when);
    todo.setUri(uri);
    _pendingConnects.push_back(std::move(todo));
}

void Admin::getMetrics(std::ostream& metrics) const
{
    const size_t memAvail = getTotalAvailableMemory();
    const size_t memUsed = getTotalMemoryUsage();

    metrics << "global_host_system_memory_bytes " << _totalSysMemKb * 1024 << '\n';
    metrics << "global_host_tcp_connections " << net::Defaults.maxExtConnections << '\n';
    metrics << "global_memory_available_bytes " << memAvail * 1024 << '\n';
    metrics << "global_memory_used_bytes " << memUsed * 1024 << '\n';
    // The used memory can exceed the available memory, which leaves out the memproportion
    // headroom, so the free memory stops at 0.
    const size_t memFree = memUsed < memAvail ? memAvail - memUsed : 0;
    metrics << "global_memory_free_bytes " << memFree * 1024 << '\n';
    metrics << "global_memory_cleanup_threshold_bytes " << getMemoryCleanupThresholdKb() * 1024
            << '\n';
    metrics << '\n';

    metrics << "memory_cleanup_pass_count " << _memoryCleanupPassCount << '\n';
    metrics << "memory_cleanup_close_count " << _memoryCleanupCloseCount << '\n';
    metrics << "memory_cleanup_save_count " << _memoryCleanupSaveCount << '\n';
    metrics << "memory_cleanup_too_few_documents_count " << _memoryCleanupTooFewDocsCount
            << '\n';
    metrics << '\n';

    _model.getMetrics(metrics);
}

void Admin::sendMetrics(const std::shared_ptr<StreamSocket>& socket,
                        const std::shared_ptr<http::Response>& response) const
{
    std::ostringstream oss;
    getMetrics(oss);

    response->setConnectionToken(http::Header::ConnectionToken::Close);
    response->setBody(oss.str(), "text/plain");

    socket->send(*response);
    socket->asyncShutdown();

    static bool skipAuthentication =
        ConfigUtil::getConfigValue<bool>("security.enable_metrics_unauthenticated", false);
    static bool showLog =
        ConfigUtil::getConfigValue<bool>("admin_console.logging.metrics_fetch", true);
    if (!skipAuthentication && showLog)
    {
        LOG_ANY("Metrics endpoint has been accessed by source IPAddress [" << socket->clientAddress() << ']');
    }
}

void Admin::start()
{
    startThread();
    startMonitors();
}

std::vector<std::pair<std::string, int>> Admin::getMonitorList()
{
    std::vector<std::pair<std::string, int>> monitorList;
    for (size_t i = 0;; ++i)
    {
        const std::string path = "monitors.monitor[" + std::to_string(i) + ']';
        const std::string uri = ConfigUtil::getString(path, "");
        const auto retryInterval = ConfigUtil::getConfigValue<int>(path + "[@retryInterval]", 20);
        if (!ConfigUtil::has(path))
            break;
        if (!uri.empty())
        {
            Poco::URI monitor(uri);
            if (monitor.getScheme() == "wss" || monitor.getScheme() == "ws")
                monitorList.push_back(std::make_pair(uri, retryInterval));
            else
                LOG_ERR("Unhandled monitor URI: '" << uri << "' should be \"wss://foo:1234/baa\"");
        }
    }
    return monitorList;
}

void Admin::startMonitors()
{
    bool haveMonitors = false;
    for (const auto& monitor : getMonitorList())
    {
        addCallback(
            [this, monitor]
            {
                scheduleMonitorConnect(monitor.first + "?ServerId=" + Util::getProcessIdentifier(),
                                       std::chrono::steady_clock::now());
            });
        haveMonitors = true;
    }

    if (!haveMonitors)
        LOG_TRC("No monitors configured.");
}

void Admin::updateMonitors()
{
    // The configuration is read here, on the thread that has just rewritten it, and applied on
    // the Admin thread, which owns the monitor sockets.
    std::set<std::string> configured;
    for (const auto& monitor : getMonitorList())
        configured.insert(monitor.first);

    addCallback(
        [this, configured = std::move(configured)]
        {
            for (auto it = _monitorSockets.begin(); it != _monitorSockets.end();)
            {
                if (configured.find(it->first) != configured.end())
                {
                    ++it;
                    continue;
                }

                LOG_TRC("Remove monitor " << it->first << ", the configuration no longer names it");
                it->second->shutdown();
                it = _monitorSockets.erase(it);
            }

            startMonitors();
        });
}

void Admin::deleteMonitorSocket(const std::string& uriWithoutParam)
{
    ASSERT_CORRECT_THREAD();

    _monitorSockets.erase(uriWithoutParam);
}

void Admin::stop()
{
    joinThread();
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
