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
 * Implementation of client request routing and handling.
 * Classes: ClientRequestDispatcher
 */

#include <config.h>

#include <wsd/ClientRequestDispatcher.hpp>
#include <wsd/ContentType.hpp>

#if ENABLE_FEATURE_LOCK
#include <common/CommandControl.hpp>
#endif

#include <common/Anonymizer.hpp>
#include <common/ConfigUtil.hpp>
#include <common/HexUtil.hpp>
#include <common/JsonUtil.hpp>
#include <common/NumUtil.hpp>
#include <common/RegexUtil.hpp>
#include <common/StateEnum.hpp>
#include <common/Util.hpp>
#include <net/AsyncDNS.hpp>
#include <net/HttpHelper.hpp>
#include <net/HttpRequest.hpp>
#include <net/NetUtil.hpp>
#include <net/Socket.hpp>
#include <net/Uri.hpp>
#include <wsd/COOLWSD.hpp>
#include <wsd/ClientSession.hpp>
#include <wsd/DocumentBroker.hpp>
#include <wsd/RemoteDocumentBroker.hpp>
#include <wsd/Exceptions.hpp>
#include <wsd/FilePlugin.hpp>
#include <wsd/FilePluginSignIn.hpp>
#include <wsd/FileServer.hpp>
#include <wsd/McpRequests.hpp>
#include <wsd/ProofKey.hpp>
#include <wsd/ProxyRequestHandler.hpp>
#include <wsd/RequestDetails.hpp>
#include <wsd/RequestVettingStation.hpp>
#include <wsd/UserMessages.hpp>

#if !MOBILEAPP
#include <common/JailUtil.hpp>
#include <wsd/Admin.hpp>
#include <wsd/HealthCheck.hpp>
#include <wsd/HostUtil.hpp>
#include <wsd/SpecialBrokers.hpp>
#include <wsd/CollabBroker.hpp>
#include <wsd/CollabFileProxy.hpp>
#include <wsd/CollabSocketHandler.hpp>
#include <wsd/PreviewCache.hpp>
#include <wsd/PreviewSession.hpp>
#include <wsd/SharedSettings.hpp>
#include <wsd/Storage.hpp>
#include <wsd/wopi/CheckFileInfo.hpp>
#include <net/WebSocketHandler.hpp>
#endif // !MOBILEAPP

#include <Poco/DOM/AutoPtr.h>
#include <Poco/DOM/DOMParser.h>
#include <Poco/DOM/DOMWriter.h>
#include <Poco/DOM/Document.h>
#include <Poco/DOM/Element.h>
#include <Poco/DOM/NodeList.h>
#include <Poco/File.h>
#include <Poco/MemoryStream.h>
#include <Poco/Net/HTMLForm.h>
#include <Poco/Net/HTTPRequest.h>
#include <Poco/Net/NetException.h>
#include <Poco/Net/PartHandler.h>
#include <Poco/Path.h>
#include <Poco/SAX/InputSource.h>
#include <Poco/StreamCopier.h>

#include <algorithm>
#include <map>
#include <set>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

std::map<std::string, std::string> ClientRequestDispatcher::StaticFileContentCache;

std::size_t ClientRequestDispatcher::NextRvsCleanupSize = RvsLowWatermark;
Util::UnorderedStringMap<std::shared_ptr<RequestVettingStation>>
    ClientRequestDispatcher::RequestVettingStations;

#if !MOBILEAPP
constexpr std::string_view MEDIA_STR = "str";
constexpr std::string_view MEDIA_MP4 = "url";
#endif

namespace
{

#if ENABLE_SUPPORT_KEY
/// Used in support key enabled builds
inline void shutdownLimitReached(const std::shared_ptr<ProtocolHandlerInterface>& proto)
{
    if (!proto)
        return;

    std::ostringstream oss;
    oss << "error: cmd=socket kind=hardlimitreached params=" << COOLWSD::MaxDocuments << ","
        << COOLWSD::MaxConnections;
    const std::string error = oss.str();
    LOG_INF("Sending client 'hardlimitreached' message: " << error);

    try
    {
        // Let the client know we are shutting down.
        proto->sendTextMessage(error);

        // Shutdown.
        proto->shutdown(true, error);
    }
    catch (const std::exception& ex)
    {
        LOG_ERR("Error while shutting down socket on reaching limit: " << ex.what());
    }
}
#endif

} // end anonymous namespace

std::pair<std::shared_ptr<DocumentBroker>, std::string>
findOrCreateDocBroker(DocumentBroker::ChildType type, const std::string& uri,
                      const std::string& docKey, const std::string& configId, const std::string& id,
                      const Poco::URI& uriPublic, unsigned mobileAppDocId)
{
    LOG_INF("Find or create DocBroker for docKey ["
            << docKey << "] for session [" << id << "] on url ["
            << Anonymizer::anonymizeUrl(uriPublic.toString()) << ']' << " with configid "
            << configId);

    std::unique_lock<std::mutex> docBrokersLock(DocBrokersMutex);

    COOLWSD::cleanupDocBrokers();

    if (SigUtil::getShutdownRequestFlag())
    {
        // TerminationFlag implies ShutdownRequested.
        LOG_WRN((SigUtil::getTerminationFlag() ? "TerminationFlag" : "ShudownRequestedFlag")
                << " set. Not loading new session [" << id << "] for docKey [" << docKey << ']');

        return std::make_pair(nullptr, "error: cmd=load kind=recycling");
    }

    std::shared_ptr<DocumentBroker> docBroker;

    // Lookup this document.
    const auto it = DocBrokers.find(docKey);
    if (it != DocBrokers.end() && it->second)
    {
        // Get the DocumentBroker from the Cache.
        LOG_DBG("Found DocumentBroker with docKey [" << docKey << ']');
        docBroker = it->second;

        // Destroying the document? Let the client reconnect.
        if (docBroker->isUnloadingUnrecoverably())
        {
            LOG_WRN("DocBroker [" << docKey
                                  << "] is unloading. Rejecting client request to load session ["
                                  << id << ']');

            return std::make_pair(nullptr, "error: cmd=load kind=docunloading");
        }

#if DOCS_SHARE_PROCESS
        // Each opening of a document in the app has its own mobileAppDocId. A broker with the
        // same key under another id belongs to an earlier opening of the same file. While that
        // one is on its way out, the client waits and asks again, as it does for any unloading
        // document, and the new opening then gets a broker and a kit document of its own.
        if (docBroker->getMobileAppDocId() != mobileAppDocId && docBroker->isUnloading())
        {
            LOG_WRN("DocBroker [" << docKey << "] of appDocId [" << docBroker->getMobileAppDocId()
                                  << "] is unloading. Rejecting client request to load session ["
                                  << id << "] of appDocId [" << mobileAppDocId << ']');

            return std::make_pair(nullptr, "error: cmd=load kind=docunloading");
        }
        if (docBroker->getMobileAppDocId() != mobileAppDocId)
        {
            // The app gives each opening its own id, so this session joins a document that
            // another opening still has loaded.
            LOG_WRN("DocBroker [" << docKey << "] of appDocId [" << docBroker->getMobileAppDocId()
                                  << "] takes session [" << id << "] of appDocId ["
                                  << mobileAppDocId << ']');
        }
#endif
    }
    else
    {
        LOG_DBG("No DocumentBroker with docKey [" << docKey
                                                  << "] found. Creating new Child and Document");
    }

    if (SigUtil::getShutdownRequestFlag())
    {
        // TerminationFlag implies ShutdownRequested.
        LOG_ERR((SigUtil::getTerminationFlag() ? "TerminationFlag" : "ShudownRequestedFlag")
                << " set. Not loading new session [" << id << "] for docKey [" << docKey << ']');

        return std::make_pair(nullptr, "error: cmd=load kind=recycling");
    }

    if (!docBroker)
    {
        Util::assertIsLocked(DocBrokersMutex);
        if (DocBrokers.size() + 1 > COOLWSD::MaxDocuments)
        {
            LOG_WRN("Maximum number of open documents of "
                    << COOLWSD::MaxDocuments << " reached while loading new session [" << id
                    << "] for docKey [" << docKey << ']');
            if constexpr (ConfigUtil::isSupportKeyEnabled())
            {
                std::ostringstream oss;
                oss << "error: cmd=socket kind=hardlimitreached params=" << COOLWSD::MaxDocuments
                    << "," << COOLWSD::MaxConnections;
                return std::make_pair(nullptr, oss.str());
            }
        }

        // Set the one we just created.
        LOG_DBG("New DocumentBroker for docKey [" << docKey << ']');
        docBroker = DocumentBroker::create(type, uri, uriPublic, docKey, configId, mobileAppDocId);
        docBroker->loadTimings().record("docBrokerCreated");
        DocBrokers.emplace(docKey, docBroker);
        LOG_TRC("Have " << DocBrokers.size() << " DocBrokers after inserting [" << docKey << ']');
    }

    return std::make_pair(docBroker, std::string());
}

#if !MOBILEAPP

namespace {

/// For clipboard setting
class ClipboardPartHandler : public Poco::Net::PartHandler
{
    std::string _filename;

public:
    /// Afterwards someone else is responsible for cleaning that up.
    void takeFile() { _filename.clear(); }

    ClipboardPartHandler(std::string filename)
        : _filename(std::move(filename))
    {
    }

    virtual ~ClipboardPartHandler()
    {
        if (!_filename.empty())
        {
            LOG_TRC("Remove temporary clipboard file '" << _filename << '\'');
            StatelessBatchBroker::removeFile(_filename);
        }
    }

    virtual void handlePart(const Poco::Net::MessageHeader& /* header */,
                            std::istream& stream) override
    {
        LOG_DBG("Storing incoming clipboard to: " << _filename);

        // Copy the stream to _filename.
        std::ofstream fileStream;
        fileStream.open(_filename);

        Poco::StreamCopier::copyStream(stream, fileStream);
        fileStream.close();
    }
};

/// Handles the filename part of the convert-to POST request payload,
/// Also owns the file - cleaning it up when destroyed.
class ConvertToPartHandler : public Poco::Net::PartHandler
{
    /// Parameter name -> filename map.
    AdditionalFilePaths _filenames;

public:
    const AdditionalFilePaths& getFilenames() const { return _filenames; }

    /// Afterwards someone else is responsible for cleaning that up.
    void takeFiles() { _filenames.clear(); }

    ConvertToPartHandler() = default;

    ~ConvertToPartHandler() override
    {
        for (const auto& it : _filenames)
        {
            const std::string& filename = it.second;
            LOG_TRC("Remove un-handled temporary file '" << filename << '\'');
            StatelessBatchBroker::removeFile(filename);
        }
    }

    virtual void handlePart(const Poco::Net::MessageHeader& header, std::istream& stream) override
    {
        // Extract filename and put it to a temporary directory.
        std::string disp;
        Poco::Net::NameValueCollection params;
        if (header.has("Content-Disposition"))
        {
            std::string cd = header.get("Content-Disposition");
            Poco::Net::MessageHeader::splitParameters(cd, disp, params);
        }

        if (!params.has("filename"))
            return;

        // The temporary directory is child-root/<CHILDROOT_TMP_INCOMING_PATH>.
        // Always create a random sub-directory to avoid file-name collision.
        Poco::Path tempPath = Poco::Path::forDirectory(
            FileUtil::createRandomTmpDir(COOLWSD::ChildRoot +
                                         JailUtil::CHILDROOT_TMP_INCOMING_PATH) +
            '/');
        LOG_TRC("Created temporary convert-to/insert path: " << tempPath.toString());

        // Prevent user inputting anything funny here.
        std::string fileParam = params.get("filename");
        std::string cleanFilename = Util::cleanupFilename(fileParam);
        if (fileParam != cleanFilename)
            LOG_DBG("Unexpected characters in conversion filename '"
                    << fileParam << "' cleaned to '" << cleanFilename << "'");

        // A "filename" should always be a filename, not a path
        const Poco::Path filenameParam(cleanFilename);
        if (filenameParam.getFileName() == "callback:")
            tempPath.setFileName("incoming_file"); // A sensible name.
        else
            tempPath.setFileName(Util::cleanupFilename(filenameParam.getFileName()));
        std::string paramName = "data";
        if (params.has("name"))
        {
            paramName = params.get("name");
        }
        _filenames[paramName] = tempPath.toString();
        LOG_DBG("Storing incoming file to: " << _filenames[paramName]);

        // Copy the stream to the temp path.
        std::ofstream fileStream;
        fileStream.open(tempPath.toString());
        Poco::StreamCopier::copyStream(stream, fileStream);
        fileStream.close();
    }
};

class RenderSearchResultPartHandler : public Poco::Net::PartHandler
{
private:
    std::string _filename;
    std::shared_ptr<std::vector<char>> _pSearchResultContent;

public:
    std::string getFilename() const { return _filename; }

    /// Afterwards someone else is responsible for cleaning that up.
    void takeFile() { _filename.clear(); }

    const std::shared_ptr<std::vector<char>>& getSearchResultContent() const
    {
        return _pSearchResultContent;
    }

    RenderSearchResultPartHandler() = default;

    virtual ~RenderSearchResultPartHandler()
    {
        if (!_filename.empty())
        {
            LOG_TRC("Remove un-handled temporary file '" << _filename << '\'');
            StatelessBatchBroker::removeFile(_filename);
        }
    }

    virtual void handlePart(const Poco::Net::MessageHeader& header, std::istream& stream) override
    {
        // Extract filename and put it to a temporary directory.
        std::string label;
        Poco::Net::NameValueCollection content;
        if (header.has("Content-Disposition"))
        {
            Poco::Net::MessageHeader::splitParameters(header.get("Content-Disposition"), label,
                                                      content);
        }

        std::string name = content.get("name", "");
        if (name == "document")
        {
            std::string filename = content.get("filename", "");

            const Poco::Path filenameParam(filename);

            // The temporary directory is child-root/<JAIL_TMP_INCOMING_PATH>.
            // Always create a random sub-directory to avoid file-name collision.
            Poco::Path tempPath = Poco::Path::forDirectory(
                FileUtil::createRandomTmpDir(COOLWSD::ChildRoot +
                                             JailUtil::CHILDROOT_TMP_INCOMING_PATH) +
                '/');

            LOG_TRC("Created temporary render-search-result file path: " << tempPath.toString());

            // Prevent user inputting anything funny here.
            // A "filename" should always be a filename, not a path

            if (filenameParam.getFileName() == "callback:")
                tempPath.setFileName("incoming_file"); // A sensible name.
            else
                tempPath.setFileName(Util::cleanupFilename(filenameParam.getFileName()));
            _filename = tempPath.toString();

            // Copy the stream to _filename.
            std::ofstream fileStream;
            fileStream.open(_filename);
            Poco::StreamCopier::copyStream(stream, fileStream);
            fileStream.close();
        }
        else if (name == "result")
        {
            // Copy content from the stream into a std::vector<char>
            _pSearchResultContent = std::make_shared<std::vector<char>>(
                std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
        }
    }
};

}

namespace {

/// The net.post_allow network entry that holds just this address. A network entry matches an IPv4
/// address in its IPv4-mapped IPv6 form too.
std::string postAllowNetwork(std::string address)
{
    if (address.starts_with("::ffff:") && address.find('.') != std::string::npos)
        address.erase(0, 7);
    return address + (address.find(':') == std::string::npos ? "/32" : "/128");
}

class ConvertToAddressResolver : public std::enable_shared_from_this<ConvertToAddressResolver>
{
    std::shared_ptr<ConvertToAddressResolver> _selfLifecycle;
    std::vector<std::string> _addressesToResolve;
    ClientRequestDispatcher::AsyncFn _asyncCb;
    bool _allow;
    bool _capabilityQuery;

    void logAddressIsDenied(const std::string& addressToCheck) const
    {
        // capability queries if convert-to is available in order to put that
        // info in its results. If disallowed this isn't an attempt by an
        // unauthorized host to use convert-to, only a query to report if it is
        // possible to use convert-to.
        if (_capabilityQuery)
            LOG_DBG("convert-to: Requesting address is denied: " << addressToCheck);
        else
            LOG_WRN("convert-to: Requesting address is denied: " << addressToCheck);
    }

public:

    ConvertToAddressResolver(std::vector<std::string> addressesToResolve, bool capabilityQuery,
                             ClientRequestDispatcher::AsyncFn asyncCb)
        : _addressesToResolve(std::move(addressesToResolve))
        , _asyncCb(std::move(asyncCb))
        , _allow(true)
        , _capabilityQuery(capabilityQuery)
    {
    }

    void testHostName(const std::string& hostToCheck)
    {
        _allow &= HostUtil::allowedWopiHost(hostToCheck);
    }

    // synchronous case
    bool syncProcess()
    {
        assert(!_asyncCb);
        while (!_addressesToResolve.empty())
        {
            const std::string& addressToCheck = _addressesToResolve.back();

            try
            {
                std::string resolvedHostName = net::canonicalHostName(addressToCheck);
                testHostName(resolvedHostName);
            }
            catch (const Poco::Exception& exc)
            {
                LOG_ERR_S("net::canonicalHostName(\"" << addressToCheck
                                                      << "\") failed: " << exc.displayText());
                // We can't find out the hostname, and it already failed the IP check
                _allow = false;
            }

            if (_allow)
            {
                LOG_INF_S("convert-to: Requesting address is allowed: " << addressToCheck);
            }
            else
            {
                logAddressIsDenied(addressToCheck);
                break;
            }

            _addressesToResolve.pop_back();
        }
        return _allow;
    }

    // asynchronous case
    void startAsyncProcessing()
    {
        assert(_asyncCb);
        _selfLifecycle = shared_from_this();
        dispatchNextLookup();
    }

    std::string toState() const
    {
        std::string state = "ConvertToAddressResolver: ";
        for (const auto& address : _addressesToResolve)
            state += address + ", ";
        state += "\n";
        return state;
    }

    void dispatchNextLookup()
    {
        net::AsyncDNS::DNSThreadFn pushHostnameResolvedToPoll = [this](const net::HostEntry& hostEntry) {
            COOLWSD::getWebServerPoll()->addCallback([this, hostEntry]() {
                hostnameResolved(hostEntry);
            });
        };

        net::AsyncDNS::DNSThreadDumpStateFn dumpState = [this]() -> std::string {
            return toState();
        };

        net::AsyncDNS::lookup(_addressesToResolve.back(), std::move(pushHostnameResolvedToPoll),
                              std::move(dumpState));
    }

    void hostnameResolved(const net::HostEntry& hostEntry)
    {
        if (hostEntry.good())
            testHostName(hostEntry.getCanonicalName());
        else
        {
            LOG_ERR_S("canonicalHostName failed: " << hostEntry.errorMessage());
            // We can't find out the hostname, and it already failed the IP check
            _allow = false;
        }

        const std::string& addressToCheck = _addressesToResolve.back();
        if (_allow)
            LOG_INF_S("convert-to: Requesting address is allowed: " << addressToCheck);
        else
            logAddressIsDenied(addressToCheck);
        _addressesToResolve.pop_back();

        // If hostToCheck is not allowed, or there are no addresses
        // left to check, then do callback and end
        if (!_allow || _addressesToResolve.empty())
        {
            _asyncCb(_allow);
            _selfLifecycle.reset();
            return;
        }
        dispatchNextLookup();
    }
};

}

bool ClientRequestDispatcher::allowPostFrom(const std::string& address)
{
    static bool init = false;
    static RegexUtil::RegexListMatcher hosts;
    if (!init)
    {
        // Parse the host allow settings. Each entry is either a network in
        // CIDR notation or a regular expression matched against the address.
        for (const std::string& path : ConfigUtil::getIndexedKeys("net.post_allow", "host"))
        {
            const std::string host = ConfigUtil::getString(path, "");
            if (!host.empty())
            {
                LOG_INF_S("Adding trusted POST_ALLOW host: [" << host << ']');
                hosts.allow(host);
            }
        }

        init = true;
    }

    return hosts.match(address);
}

bool ClientRequestDispatcher::allowConvertTo(const std::string& address,
                                             const Poco::Net::HTTPRequest& request,
                                             bool capabilityQuery, const AsyncFn& asyncCb)
{
    if (!allowPostFrom(address))
    {
        std::string hint;
        if (HostUtil::allowedWopiHost(request.getHost()))
            hint = ". If this is the address of the WOPI host, add the network " +
                   postAllowNetwork(address) + " to net.post_allow";
        LOG_WRN_S("convert-to: Requesting address is denied: " << address << hint);
        if (asyncCb)
            asyncCb(false);
        return false;
    }

    LOG_TRC_S("convert-to: Requesting address is allowed: " << address);

    std::vector<std::string> addressesToResolve;

    // Handle forwarded header and make sure all participating IPs are allowed
    if (request.has("X-Forwarded-For"))
    {
        std::string forwardedData = request.get("X-Forwarded-For");
        LOG_INF_S("convert-to: X-Forwarded-For is: " << forwardedData);
        StringVector tokens = StringVector::tokenize(std::move(forwardedData), ',');
        for (const auto& token : tokens)
        {
            std::string param = tokens.getParam(token);
            std::string addressToCheck = Util::trim(param);
            if (!allowPostFrom(addressToCheck))
            {
                // postpone resolving addresses until later
                addressesToResolve.push_back(std::move(addressToCheck));
                continue;
            }

            LOG_INF_S("convert-to: Requesting address is allowed: " << addressToCheck);
        }
    }

    if (addressesToResolve.empty())
    {
        if (asyncCb)
            asyncCb(true);
        return true;
    }

    auto resolver = std::make_shared<ConvertToAddressResolver>(std::move(addressesToResolve),
                                                               capabilityQuery, asyncCb);
    if (asyncCb)
    {
        resolver->startAsyncProcessing();
        return false;
    }
    return resolver->syncProcess();
}

#endif // !MOBILEAPP

std::atomic<uint64_t> ClientRequestDispatcher::NextConnectionId(1);

void ClientRequestDispatcher::onConnect(const std::shared_ptr<StreamSocket>& socket)
{
    assert(socket && "Expected a valid socket in ClientRequestDispatcher::onConnect()");
    _id = HexUtil::encodeId(NextConnectionId++, 3);
    _socket = socket;
    _lastSeenHTTPHeader = socket->getLastSeenTime();
    setLogContext(socket->getFD());
    LOG_TRC("Connected #" << socket->getFD() << " (connection " << _id
                          << ") to ClientRequestDispatcher " << this);
}

namespace
{
#if !MOBILEAPP
/// Starts an asynchronous CheckFileInfo request in parallel to serving
/// static files. At this point, we don't have the client's WebSocket
/// yet, and we're proactively trying to authenticate the client.
void launchAsyncCheckFileInfo(
    const std::string& id, const FileServerRequestHandler::ResourceAccessDetails& accessDetails,
    Util::UnorderedStringMap<std::shared_ptr<RequestVettingStation>>& requestVettingStations,
    const std::size_t highWatermark)
{
    const std::string requestKey = RequestDetails::getRequestKey(
        accessDetails.wopiSrc(), accessDetails.accessToken());
    LOG_DBG("RequestKey: [" << requestKey << "], wopiSrc: [" << accessDetails.wopiSrc()
            << "], accessToken: [" << accessDetails.accessToken() << "], noAuthHeader: ["
            << accessDetails.noAuthHeader() << ']');

    std::vector<std::string> options = {
        "access_token=" + accessDetails.accessToken(), "access_token_ttl=0"
    };

    if (!accessDetails.noAuthHeader().empty())
        options.push_back("no_auth_header=" + accessDetails.noAuthHeader());

    if (!accessDetails.permission().empty())
        options.push_back("permission=" + accessDetails.permission());

#if ENABLE_DEBUG
    if (!accessDetails.wopiConfigId().empty())
        options.push_back("configid=" + accessDetails.wopiConfigId());

    // Carry the debug user id into the proactive CheckFileInfo so the session's
    // public URI identifies the user (the built-in test wopi server uses a fixed
    // access token and cannot otherwise tell users apart).
    if (!accessDetails.userId().empty())
        options.push_back("userid=" + accessDetails.userId());

    if (!accessDetails.ownerId().empty())
        options.push_back("ownerid=" + accessDetails.ownerId());
#endif

    const RequestDetails fullRequestDetails(accessDetails.wopiSrc(), options, /*compat=*/std::string());

    if (requestVettingStations.find(requestKey) != requestVettingStations.end())
    {
        LOG_TRC("Found RVS under key: " << requestKey << ", nothing to do");
    }
    else if (requestVettingStations.size() >= highWatermark)
    {
        LOG_WRN("RequestVettingStations in flight ("
                << requestVettingStations.size() << ") hit the high-watermark (" << highWatermark
                << "); suppressing ahead-of-time CheckFileInfo");
    }
    else
    {
        LOG_TRC("Creating RVS with key: " << requestKey << ", for DocumentLoadURI: "
                                          << fullRequestDetails.getDocumentURI());
        auto it = requestVettingStations.emplace(
            requestKey, std::make_shared<RequestVettingStation>(
                            COOLWSD::getWebServerPoll(), fullRequestDetails));

        // Start async CheckFileInfo, ahead of getting the client WS.
        it.first->second->handleRequest(id);
    }
}

void socketEraseConsumedBytes(const std::shared_ptr<StreamSocket>& socket, size_t headerSize,
                              size_t contentSize, bool eraseBody)
{
    if( socket->getInBuffer().size() > 0 ) // erase request from inBuffer if not cleared by ignoreInput
    {
        // Remove the request header from our input buffer
        socket->eraseFirstInputBytes(headerSize);
        if (eraseBody)
            socket->eraseFirstInputBytes(contentSize);
    }
}
#endif // !MOBILEAPP
} // namespace

bool ClientRequestDispatcher::checkTimeout(std::chrono::steady_clock::time_point now)
{
#if !MOBILEAPP
    if (!_mcpUpload || !_mcpUpload->isPastDeadline(now))
        return false;

    // Dropping the sink removes its file and gives its room in the store back.
    LOG_WRN("MCP: closing an upload that did not arrive whole in the time it was given");
    _mcpUpload.reset();
    _postContentPending = 0;

    std::shared_ptr<StreamSocket> socket = _socket.lock();
    if (socket)
    {
        HttpHelper::sendErrorAndShutdown(http::StatusCode::RequestTimeout, socket);
        socket->shutdownConnection();
    }
    return true;
#else
    (void)now;
    return false;
#endif
}

#if !MOBILEAPP
/// Answers a conversion request with 503 Service Unavailable when the server already runs as many
/// conversions as it may. Returns true when the request was answered that way.
static bool refuseConversionWhenBusy(const std::shared_ptr<StreamSocket>& socket)
{
    if (!COOLWSD::isConversionLimitReached())
        return false;

    LOG_WRN("Refusing a conversion request from " << socket->clientAddress() << ": "
                                                  << COOLWSD::MaxConversions
                                                  << " conversions are running already");
    HttpHelper::sendErrorAndShutdown(http::StatusCode::ServiceUnavailable, socket,
                                     "too many conversions are running", "Retry-After: 5\r\n");
    return true;
}

/// Returns true when the request asks for a conversion or another job that runs in a batch kit.
static bool isConversionRequest(const RequestDetails& requestDetails)
{
    return requestDetails.equals(1, "convert-to") ||
           requestDetails.equals(1, "extract-link-targets") ||
           requestDetails.equals(1, "extract-document-structure") ||
           requestDetails.equals(1, "transform-document-structure") ||
           requestDetails.equals(1, "get-thumbnail") ||
           requestDetails.equals(1, "render-search-result");
}

bool ClientRequestDispatcher::refuseConversionEarly(const Poco::Net::HTTPRequest& request,
                                                    const std::shared_ptr<StreamSocket>& socket)
{
    if (request.getMethod() != Poco::Net::HTTPRequest::HTTP_POST)
        return false;

    // Every conversion endpoint has one of these words in its address.
    const std::string& uri = request.getURI();
    if (uri.find("convert-to") == std::string::npos && uri.find("extract-") == std::string::npos &&
        uri.find("transform-") == std::string::npos &&
        uri.find("get-thumbnail") == std::string::npos &&
        uri.find("render-search-result") == std::string::npos)
        return false;

    // Reading the details strips the service root from the address, so it reads a copy.
    Poco::Net::HTTPRequest requestCopy(request);
    try
    {
        const RequestDetails requestDetails(requestCopy, COOLWSD::ServiceRoot);
        if (requestDetails.isWebSocket() ||
            !(requestDetails.equals(RequestDetails::Field::Type, "cool") ||
              requestDetails.equals(RequestDetails::Field::Type, "lool")) ||
            !isConversionRequest(requestDetails))
            return false;
    }
    catch (const std::exception& exc)
    {
        // An address that cannot be read is left to the dispatcher, which answers it.
        LOG_DBG_S("Leaving an unreadable address to the dispatcher: " << exc.what());
        return false;
    }

    if (!allowPostFrom(socket->clientAddress()))
        return false;

    return refuseConversionWhenBusy(socket);
}
#endif // !MOBILEAPP

void ClientRequestDispatcher::handleIncomingMessage(SocketDisposition& disposition)
{
    std::shared_ptr<StreamSocket> socket = _socket.lock();
    if (!socket)
    {
        LOG_ERR("Invalid socket while handling incoming client request");
        return;
    }

#if !MOBILEAPP
    // Input after the upgrade belongs to the WebSocketHandler that replaces this handler.
    if (socket->isWebSocket())
        return;

    if (!ConfigUtil::isSslEnabled() && socket->sniffSSL())
    {
        LOG_ERR("Looks like SSL/TLS traffic on plain http port");
        HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, socket);
        return;
    }

    const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    std::chrono::duration<float, std::milli> delayMs = now - _lastSeenHTTPHeader;

    Poco::Net::HTTPRequest request;
    ssize_t headerSize;
    if (_postContentPending && _mcpUpload)
    {
        const std::streamsize available =
            std::min<std::streamsize>(_postContentPending, socket->getInBuffer().size());
        const bool written =
            _mcpUpload->write(socket->getInBuffer().data(), NumUtil::makeUnsigned(available));
        socket->eraseFirstInputBytes(available);
        _postContentPending -= available;
        if (!written)
        {
            _postContentPending = 0;
            _mcpUpload.reset();
            HttpHelper::sendErrorAndShutdown(http::StatusCode::InternalServerError, socket);
            socket->ignoreInput();
            return;
        }

        if (!_postContentPending)
        {
            _mcpUpload->finish(socket);
            _mcpUpload.reset();
        }
        return;
    }

    if (_postContentPending)
    {
        std::streamsize available = std::min<std::streamsize>(_postContentPending,
                                                              socket->getInBuffer().size());
        _postStream.write(socket->getInBuffer().data(), available);
        socket->eraseFirstInputBytes(available);
        _postContentPending -= available;
        if (_postContentPending)
        {
            // not complete, accumulate more
            return;
        }

        ssize_t messageSize = _postStream.tellp();
        _postStream.seekg(0);

        headerSize = socket->readHeader("Client", _postStream, messageSize, request, delayMs);
        if (headerSize < 0)
        {
            // something rotten happened
            socket->asyncShutdown();
            socket->ignoreInput();
        }
        else
        {
            socket->handleExpect(request.get("Expect", std::string()));

            _postStream.seekg(0);
            handleFullMessage(request, _postStream, disposition, socket, headerSize, messageSize - headerSize, false, now);
        }

        _postStream.close();
        _postFileDir.reset();

        return;
    }

    size_t inBufferSize = socket->getInBuffer().size();

#if 0 // debug a specific command's payload
        if (Util::findInVector(socket->getInBuffer(), "insertfile") != std::string::npos)
        {
            std::ostringstream oss(Util::makeDumpStateStream());
            oss << "Debug - specific command:\n";
            socket->dumpState(oss);
            LOG_INF(oss.str());
        }
#endif

    headerSize = readHeader(socket, request, delayMs);
    if (headerSize < 0)
        return;

    assert(!_postStream.is_open() && !_postFileDir && !_postContentPending && !_mcpUpload);

    // A request for the Model Context Protocol endpoint is weighed as soon as its header is in, so
    // a request that is refused is answered and closed before its body is read.
    if (McpRequests::refuseMcpRequestEarly(request, socket))
    {
        socket->ignoreInput();
        return;
    }

    // A conversion request is also weighed as soon as its header is in.
    if (refuseConversionEarly(request, socket))
        return;

    // start streaming condition
    const bool canStreamToFile =
        request.getMethod() == Poco::Net::HTTPRequest::HTTP_POST &&
        request.getContentLength() > MaxInMemoryHttpRequestSize && // avoid disk I/O for small data
        !request.getChunkedTransferEncoding() && // ignore chunked transfer for now
        !request.has("ProxyPrefix"); // proxy mode assumes nothing consumed

    // A large upload to the Model Context Protocol endpoint is written as it arrives straight to
    // the file that the store adopts once the upload is whole.
    if (canStreamToFile && McpRequests::isMcpUpload(request))
    {
        bool storeFull = false;
        _mcpUpload = McpUploadSink::start(request, storeFull, now);
        if (!_mcpUpload)
        {
            if (storeFull)
                HttpHelper::sendErrorAndShutdown(
                    http::StatusCode::InsufficientStorage, socket,
                    "The server holds too many uploaded documents. Try again later.\n");
            else
                HttpHelper::sendErrorAndShutdown(http::StatusCode::InternalServerError, socket);
            socket->ignoreInput();
            return;
        }

        socket->handleExpect(request.get("Expect", std::string()));
        socket->eraseFirstInputBytes(headerSize);
        _postContentPending = request.getContentLength();
        _lastSeenHTTPHeader = now;
        return;
    }

    if (canStreamToFile)
    {
        assert(request.getContentLength() != Poco::Net::HTTPMessage::UNKNOWN_CONTENT_LENGTH &&
               "Expected a known Content-Length");
        _postFileDir = std::make_unique<FileUtil::OwnedFile>(FileUtil::createRandomTmpDir(
                    COOLWSD::ChildRoot + JailUtil::CHILDROOT_TMP_INCOMING_PATH) + '/', true);
        std::string postFilename = _postFileDir->_file + "poststream";
        _postStream.open(postFilename.c_str(), std::fstream::in | std::fstream::out | std::fstream::trunc);
        if (!_postStream)
        {
            LOG_ERR("Unable to open [" << postFilename << "] for POST streaming");
            _postFileDir.reset();
        }
        else
        {
            _postStream.write(socket->getInBuffer().data(), headerSize);
            socket->eraseFirstInputBytes(headerSize);
            _postContentPending = request.getContentLength();
            return;
        }
    }

    StreamSocket::MessageMap map;
    if (!socket->parseHeader("Client", headerSize, inBufferSize, request, delayMs, map))
        return;

    socket->handleExpect(request.get("Expect", std::string()));

    if (!socket->checkChunks(request, headerSize, map, delayMs))
        return;

    // We may need to re-write the chunks moving the inBuffer.
    socket->compactChunks(map);

    Poco::MemoryInputStream message(socket->getInBuffer().data(), socket->getInBuffer().size());
    handleFullMessage(request, message, disposition, socket, map._headerSize, map._messageSize - map._headerSize, true, now);

#else // !MOBILEAPP
    Poco::Net::HTTPRequest request;

    // In the iOS app, the URL of the document is sent over the FakeSocket by the code in
    // -[DocumentViewController userContentController:didReceiveScriptMessage:] when it gets the
    // HULLO message from the JavaScript in global.js.

    // The Android app and the CODA apps do it in some similar place. All of them send the
    // appDocId after the URL. The branch without one below is a fallback.

    // Unwrap what StreamSocket::readIncomingData() did
    ssize_t len;
    memcpy(&len, socket->getInBuffer().data(), sizeof(ssize_t));
    const char* payload = socket->getInBuffer().data() + sizeof(ssize_t);
    const std::string_view payloadView(payload, len);
    auto const space = payloadView.find(' ');
    if (space != std::string_view::npos)
    {
        // The message is "<url> <appDocId>" and, optionally, a third "<originalUrl>"
        // token: the URL of the file the user actually opened, when the embedder
        // loaded a working copy under a different URL (the macOS app loads from a
        // temp dir). URLs are percent-encoded, so a space reliably separates tokens.
        const std::string_view rest = payloadView.substr(space + 1);
        const auto space2 = rest.find(' ');
        const std::string_view appDocIdView
            = space2 == std::string_view::npos ? rest : rest.substr(0, space2);
        const std::string originalDocUrl
            = space2 == std::string_view::npos ? std::string() : std::string(rest.substr(space2 + 1));

        auto [mobileAppDocId, docIdOk] = NumUtil::u32FromString(appDocIdView);
        if (!docIdOk)
        {
            mobileAppDocId = 0;
            LOG_ERR("Bad document ID \"" << appDocIdView << "\" in \"" << payloadView << "\"");
        }

        LOG_INF("App handshake for appDocId ["
                << mobileAppDocId << "] with URL [" << payloadView.substr(0, space)
                << "] and original URL [" << originalDocUrl << ']');

        handleClientWsUpgrade(request,
                              RequestDetails(std::string(payloadView.substr(0, space))),
                              disposition, socket, mobileAppDocId, originalDocUrl);
    }
    else
    {
        // no appDocId provided
        LOG_INF("App handshake with no appDocId, URL [" << payloadView << ']');

        handleClientWsUpgrade(
            request,
            RequestDetails(std::string(payloadView)),
            disposition, socket);
    }
    socket->getInBuffer().clear();
#endif // MOBILEAPP
}

ssize_t ClientRequestDispatcher::readHeader(const std::shared_ptr<StreamSocket>& socket,
                                            Poco::Net::HTTPRequest& request,
                                            std::chrono::duration<float, std::milli> delayMs)
{
    const std::string_view buffer = socket->getInBuffer().view();
    assert(_headerPos <= buffer.size() &&
           "Unexpected buffer shrunk under us — _headerPos is stale");
    _headerPos = _headerPos > buffer.size() ? 0 : _headerPos; // Recover in release builds.

    // Find the end of the header, if any.
    static constexpr std::string_view marker("\r\n\r\n");
    const auto headerSize = buffer.find(marker, _headerPos);
    if ((headerSize == std::string_view::npos ? buffer.size() : headerSize) >
        static_cast<std::size_t>(http::Header::MaxHeaderLen))
    {
        LOG_DBG("parseHeader: the header is longer than " << http::Header::MaxHeaderLen
                                                          << " bytes, refusing the request");
        _headerPos = 0;
        HttpHelper::sendErrorAndShutdown(http::StatusCode::RequestHeaderFieldsTooLarge, socket);
        return -1;
    }

    if (headerSize == std::string_view::npos)
    {
        // A partial marker could span the boundary, so back up by marker.size()-1.
        _headerPos = buffer.size() >= marker.size() ? buffer.size() - marker.size() + 1 : 0;
        LOG_TRC("parseHeader: doesn't have enough data for the header yet. delay "
                << delayMs.count() << "ms");
        return -1;
    }

    // We found the end-of-header marker; Clear to allow for scanning again.
    _headerPos = 0;

    static constexpr std::chrono::duration<float, std::milli> DelayMax =
        std::chrono::duration_cast<std::chrono::milliseconds>(SocketPoll::DefaultPollTimeoutMicroS);
    const size_t messagesize = buffer.size();
    try
    {
        // Include the marker.
        Poco::MemoryInputStream startmessage(socket->getInBuffer().data(),
                                             headerSize + marker.size());
        request.read(startmessage);
    }
    catch (const Poco::Net::NotAuthenticatedException& exc)
    {
        LOG_DBG("parseHeader: Exception caught with "
                << messagesize << " bytes, shutdown: " << exc.displayText() << ", delay "
                << delayMs.count() << "ms");
        socket->asyncShutdown();
        return -1;
    }
    catch (const Poco::Net::UnsupportedRedirectException& exc)
    {
        LOG_DBG("parseHeader: Exception caught with "
                << messagesize << " bytes, shutdown: " << exc.displayText() << ", delay "
                << delayMs.count() << "ms");
        socket->asyncShutdown();
        return -1;
    }
    catch (const Poco::Net::HTTPException& exc)
    {
        LOG_DBG("parseHeader: Exception caught with "
                << messagesize << " bytes, shutdown: " << exc.displayText() << ", delay "
                << delayMs.count() << "ms");
        socket->asyncShutdown();
        return -1;
    }
    catch (const Poco::Exception& exc)
    {
        if (delayMs > DelayMax)
        {
            LOG_DBG("parseHeader: Exception caught with "
                    << messagesize << " bytes, shutdown: " << exc.displayText() << ", delay "
                    << delayMs.count() << "ms");
            socket->asyncShutdown();
        }
        else
        {
            LOG_DBG("parseHeader: Exception caught with "
                    << messagesize << " bytes, continue: " << exc.displayText() << ", delay "
                    << delayMs.count() << "ms");
        }
        return -1;
    }
    catch (const std::exception& exc)
    {
        if (delayMs > DelayMax)
        {
            LOG_DBG("parseHeader: Exception caught with "
                    << messagesize << " bytes, shutdown: " << exc.what() << ", delay "
                    << delayMs.count() << "ms");
            socket->asyncShutdown();
        }
        else
        {
            LOG_DBG("parseHeader: Exception caught with "
                    << messagesize << " bytes, continue: " << exc.what() << ", delay "
                    << delayMs.count() << "ms");
        }
        return -1;
    }

    return headerSize + marker.size();
}

namespace
{

#if !MOBILEAPP
bool allowedOriginByHost(const std::string& host, const std::string& actualOrigin)
{
    // always allow https host to match origin
    if (net::sameOrigin("https://" + host, actualOrigin))
        return true;
    // allow http too if not ssl enabled
    if (!ConfigUtil::isSslEnabled() && net::sameOrigin("http://" + host, actualOrigin))
        return true;
    return false;
}

template <typename T> bool allowedOrigin(const T& request, const RequestDetails& requestDetails)
{
    // Bypass the Origin check for /cool/ws (or legacy /cool/<docURI>/ws) when the request carries
    // WOPISrc plus a non-empty access_token: that token is the actual authentication credential,
    // and the Origin check (anti-XSRF defence) has nothing left to defend.  WOPI auth uses no
    // implicit browser credential (the access_token rides in the query string, not cookies), so an
    // attacker either has the token (and could use curl) or does not (and CheckFileInfo rejects it
    // downstream).  We presence-check only, not validate, because validating would need a
    // synchronous WOPI round-trip at upgrade time; a bogus token costs at most one round-trip
    // before the WOPI handshake fails.  The path-segment gate scopes the bypass to the document WS
    // upgrade so it cannot fire for /cool/adminws, whose cookie-based JWT auth really does need the
    // Origin check.
    if (requestDetails.equals(RequestDetails::Field::Type, "cool")
        && (requestDetails.equals(1, "ws") || requestDetails.equals(2, "ws"))
        && !requestDetails.getField(RequestDetails::Field::WOPISrc).empty())
    {
        std::string accessToken;
        if (requestDetails.getParamByName("access_token", accessToken)
            && !accessToken.empty())
        {
            LOG_TRC("Allowed Origin: WOPI-token-authenticated request, skipping Origin check");
            return true;
        }
    }

    auto const it = request.find("Origin");
    if (it == request.end())
    {
        LOG_ERR("Rejecting message with no Origin header");
        return false;
    }

    const std::string actualOrigin = it->second;
    const ServerURL cnxDetails(requestDetails);

    if (net::sameOrigin(cnxDetails.getWebServerUrl(), actualOrigin))
    {
        LOG_TRC("Allowed Origin: " << actualOrigin << " to match " << cnxDetails.getWebServerUrl());
        return true;
    }

    const std::string host = request.get("Host");
    if (allowedOriginByHost(host, actualOrigin))
    {
        LOG_DBG("Allowed Origin: " << actualOrigin << " to match against host: " << host);
        return true;
    }
    if (host != COOLWSD::ServerName && !COOLWSD::ServerName.empty() &&
        allowedOriginByHost(COOLWSD::ServerName, actualOrigin))
    {
        LOG_DBG("Allowed Origin: " << actualOrigin << " to match ServerName: " << COOLWSD::ServerName);
        return true;
    }

    LOG_ERR("Rejecting origin [" << actualOrigin << "] expected [" << cnxDetails.getWebServerUrl() << "] instead");

    return false;
}
#else
template <typename T>
bool allowedOrigin([[maybe_unused]] const T& request,
                   [[maybe_unused]] const RequestDetails& requestDetails)
{
    return true;
}
#endif
}

#if !MOBILEAPP
void ClientRequestDispatcher::handleFullMessage(Poco::Net::HTTPRequest& request,
                                                std::istream& message,
                                                SocketDisposition& disposition,
                                                const std::shared_ptr<StreamSocket>& socket,
                                                size_t headerSize,
                                                size_t contentSize,
                                                bool eraseMessageFromSocket,
                                                std::chrono::steady_clock::time_point now)
{
    const size_t preInBufferSz = socket->getInBuffer().size();

    _lastSeenHTTPHeader = now;

    const bool closeConnection = !request.getKeepAlive(); // HTTP/1.1: closeConnection true w/ "Connection: close" only!
    LOG_DBG("Handling request: " << Anonymizer::hideAuthorization(request.getURI())
            << ", closeConnection: " << closeConnection);

    ClientRequestDispatcher::MessageResult result = handleMessage(request, message, disposition, socket, headerSize);
    if (result == MessageResult::Ignore)
        return;

    bool servedSync = result == MessageResult::ServedSync;

    if (eraseMessageFromSocket)
        socketEraseConsumedBytes(socket, headerSize, contentSize,
                                 result != MessageResult::ServedAsyncBodyPending);

    finishedMessage(request, socket, servedSync, preInBufferSz);
}

ClientRequestDispatcher::MessageResult ClientRequestDispatcher::handleMessage(Poco::Net::HTTPRequest& request,
                                                                              std::istream& message,
                                                                              SocketDisposition& disposition,
                                                                              const std::shared_ptr<StreamSocket>& socket,
                                                                              size_t headerSize)
{
    const bool closeConnection = !request.getKeepAlive(); // HTTP/1.1: closeConnection true w/ "Connection: close" only!
    LOG_DBG("Handling request: " << request << ", closeConnection: " << closeConnection);

    // denotes whether the request has been served synchronously
    bool servedSync = false;
    bool bodyPending = false;

    try
    {
        // update the read cursor - headers are not altered by chunks.
        message.seekg(headerSize, std::ios::beg);

        // re-write ServiceRoot and cache.
        RequestDetails requestDetails(request, COOLWSD::ServiceRoot);
        // LOG_TRC("Request details " << requestDetails.toString());

        // Config & security ...
        if (requestDetails.isProxy())
        {
            if (!COOLWSD::IsProxyPrefixEnabled)
            {
                LOG_ERR("ProxyPrefix but not enabled");
                throw BadRequestException(
                    "ProxyPrefix present but net.proxy_prefix is not enabled");
            }
#if ENABLE_DEBUG
            bool isLocal = true;
#else
            bool isLocal = socket->isLocal();
#endif
            if (!isLocal)
            {
                LOG_ERR("ProxyPrefix request from non-local socket");
                throw BadRequestException("ProxyPrefix request from non-local socket");
            }
        }

        CleanupRequestVettingStations();

        // Routing
        const bool isUnitTesting = UnitWSD::isUnitTesting();
        // The endpoints of client document loading (whose /cool/collab/ws has the shape of a
        // document WebSocket address /cool/<document>/ws):
        const bool isCollab = requestDetails.equals(RequestDetails::Field::Type, "cool")
                              && requestDetails.equals(1, "collab");
        bool handledByUnitTesting = false;
        if (isUnitTesting)
        {
            LOG_DBG("Unit-Test: handleHttpRequest: " << request.getURI());
            handledByUnitTesting = UnitWSD::get().handleHttpRequest(request, message, socket);
            if (!handledByUnitTesting)
            {
                LOG_DBG("Unit-Test: parallelizeCheckInfo: " << request.getURI());
                auto mapAccessDetails = UnitWSD::get().parallelizeCheckInfo(request, message, socket);
                if (!mapAccessDetails.empty())
                {
                    LOG_DBG("Unit-Test: launchAsyncCheckFileInfo: " << request.getURI());
                    auto accessDetails = FileServerRequestHandler::ResourceAccessDetails(
                        mapAccessDetails.at("wopiSrc"),
                        mapAccessDetails.at("accessToken"),
                        mapAccessDetails.at("noAuthHeader"),
                        mapAccessDetails.at("permission"),
                        mapAccessDetails.at("configid"));
                    launchAsyncCheckFileInfo(_id, accessDetails, RequestVettingStations,
                                             RvsHighWatermark);
                }
            }
        }

        if (handledByUnitTesting)
        {
            // Unit testing, nothing to do here
        }
        else if (requestDetails.equals(RequestDetails::Field::Type, "browser") ||
                 requestDetails.equals(RequestDetails::Field::Type, "wopi"))
        {
            // File server
            assert(socket && "Must have a valid socket");
            static constexpr std::string_view ProxyRemoteStatic = "/remote/static/";
            const auto& uri = requestDetails.getURI();
            const auto pos = uri.find(ProxyRemoteStatic);
            if (pos != std::string::npos)
            {
#if ENABLE_FEATURE_LOCK
                const Poco::URI unlockImageUri =
                    CommandControl::LockManager::getUnlockImageUri();
                if (!unlockImageUri.empty())
                {
                    const std::string serverUri =
                        unlockImageUri.getScheme() + "://" + unlockImageUri.getAuthority();
                    ProxyRequestHandler::handleRequest(
                        uri.substr(pos + sizeof("/remote/static") - 1), socket, serverUri);
                    servedSync = true;
                }
#endif
                if (!servedSync)
                    HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, socket);
            }
            else
            {
                FileServerRequestHandler::ResourceAccessDetails accessDetails;
                servedSync = COOLWSD::FileRequestHandler->handleRequest(
                    request, requestDetails, message, socket, accessDetails);
                if (accessDetails.isValid())
                {
                    LOG_ASSERT_MSG(
                        Uri::decode(requestDetails.getField(RequestDetails::Field::WOPISrc)) ==
                            Uri::decode(accessDetails.wopiSrc()),
                        "Expected identical WOPISrc in the request as in cool.html");

                    launchAsyncCheckFileInfo(_id, accessDetails, RequestVettingStations,
                                             RvsHighWatermark);
                }
            }
        }
        else if (requestDetails.equals(RequestDetails::Field::Type, "cool") &&
                 requestDetails.equals(1, "adminws"))
        {
            // Admin connections
            LOG_INF("Admin request: " << request.getURI());
            const bool allowed = allowedOrigin(request, requestDetails);
            if (allowed && AdminSocketHandler::handleInitialRequest(_socket, request, allowed))
            {
                // Hand the socket over to the Admin poll.
                disposition.setTransfer(Admin::instance(),
                                        [](const std::shared_ptr<Socket>& /*moveSocket*/) {});
            }
            else
            {
                if (!allowed)
                {
                    LOG_ERR(
                        "Rejecting admin WebSocket upgrade due to disallowed origin for request: "
                        << request);
                    HttpHelper::sendErrorAndShutdown(http::StatusCode::Forbidden, socket);
                }
                else
                {
                    LOG_ERR("Rejecting admin WebSocket upgrade due to bad/invalid request: "
                            << request);
                    HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, socket);
                }
            }
        }
        else if (requestDetails.equals(RequestDetails::Field::Type, "cool") &&
                 requestDetails.equals(1, "getMetrics"))
        {
            // See metrics.txt
            std::shared_ptr<http::Response> response =
                std::make_shared<http::Response>(http::StatusCode::OK);

            try
            {
                /* WARNING: security point, we may skip authentication */
                bool skipAuthentication = ConfigUtil::getConfigValue<bool>(
                    "security.enable_metrics_unauthenticated", false);
                if (!skipAuthentication)
                    if (!FileServerRequestHandler::isAdminLoggedIn(request, *response))
                        throw Poco::Net::NotAuthenticatedException("Invalid admin login");
            }
            catch (const Poco::Net::NotAuthenticatedException&)
            {
                //LOG_ERR("FileServerRequestHandler::NotAuthenticated: " << exc.displayText());
                http::Response httpResponse(http::StatusCode::Unauthorized);
                httpResponse.set("Content-Type", "text/html; charset=UTF-8");
                httpResponse.set("WWW-authenticate", "Basic realm=\"online\"");
                socket->sendAndShutdown(httpResponse);
                socket->ignoreInput();
                return MessageResult::Ignore;
            }

            FileServerRequestHandler::hstsHeaders(*response);
            response->add("Last-Modified", Util::getHttpTimeNow());
            // Prevent caching proxies from serving stale metrics
            response->add("Cache-Control", "no-cache");
            // Ask UAs to block if they detect any XSS attempt
            response->add("X-XSS-Protection", "1; mode=block");
            // No referrer-policy
            response->add("Referrer-Policy", "no-referrer");
            response->add("X-Content-Type-Options", "nosniff");

            disposition.setTransfer(Admin::instance(),
                                    [response=std::move(response)](const std::shared_ptr<Socket>& moveSocket)
                                    {
                                        const std::shared_ptr<StreamSocket> streamSocket =
                                            std::static_pointer_cast<StreamSocket>(moveSocket);
                                        Admin::instance().sendMetrics(streamSocket, response);
                                    });
        }
        else if (requestDetails.isGetOrHead("/"))
            servedSync = handleRootRequest(requestDetails, socket);

        else if (requestDetails.isGet("/favicon.ico"))
            servedSync = handleFaviconRequest(requestDetails, socket);

        else if (requestDetails.equals(0, "hosting"))
        {
            if (requestDetails.equals(1, "discovery"))
                servedSync = handleWopiDiscoveryRequest(requestDetails, socket);
            else if (requestDetails.equals(1, "capabilities"))
                servedSync = handleCapabilitiesRequest(request, socket);
            else if (requestDetails.equals(1, "wopiAccessCheck"))
            {
                const std::string text(std::istreambuf_iterator<char>(message), {});
                handleWopiAccessCheckRequest(request, text, socket);
            }
            else
                HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, socket);
        }
        else if (requestDetails.isGet("/robots.txt"))
            servedSync = handleRobotsTxtRequest(request, socket);

        // See healthchecks.txt
        else if (requestDetails.equals(0, "livez") || requestDetails.equals(0, "readyz"))
            servedSync = HealthCheck::handleRequest(request, socket);

        else if (requestDetails.equals(RequestDetails::Field::Type, "cool") &&
                 requestDetails.equals(1, "media"))
            servedSync = handleMediaRequest(request, disposition, socket, false);

        else if (requestDetails.equals(RequestDetails::Field::Type, "cool") &&
                 requestDetails.equals(1, "mediaVTT"))
            servedSync = handleMediaRequest(request, disposition, socket, true);

        else if (requestDetails.equals(RequestDetails::Field::Type, "cool") &&
                 requestDetails.equals(1, "clipboard"))
        {
            servedSync = handleClipboardRequest(request, message, disposition, socket);
        }
        else if (requestDetails.equals(RequestDetails::Field::Type, "cool") &&
                 requestDetails.equals(1, "links") &&
                 (request.getMethod() == Poco::Net::HTTPRequest::HTTP_POST ||
                  request.getMethod() == Poco::Net::HTTPRequest::HTTP_OPTIONS))
        {
            servedSync = handleLinksRequest(request, message, disposition, socket);
        }
        else if (requestDetails.equals(RequestDetails::Field::Type, "cool") &&
                 requestDetails.equals(1, "signature"))
        {
            servedSync = handleSignatureRequest(request, socket);
        }
#if !MOBILEAPP
        else if (requestDetails.equals(RequestDetails::Field::Type, "cool") &&
                 requestDetails.equals(1, "signin") && requestDetails.equals(2, "callback") &&
                 request.getMethod() == Poco::Net::HTTPRequest::HTTP_GET &&
                 FilePlugin::needsSignIn())
        {
            FilePluginSignIn::handleCallback(socket);
            servedSync = true;
        }
        else if (requestDetails.equals(RequestDetails::Field::Type, "cool") &&
                 requestDetails.equals(1, "preview") && requestDetails.equals(3, "content") &&
                 request.getMethod() == Poco::Net::HTTPRequest::HTTP_GET)
        {
            // /cool/preview/<tag>/content: the tag is the third segment of the path.
            servedSync = handlePreviewContentRequest(request, requestDetails[2], disposition,
                                                     socket);
        }
        else if (requestDetails.equals(RequestDetails::Field::Type, "cool") &&
                 requestDetails.equals(1, "preview") &&
                 request.getMethod() == Poco::Net::HTTPRequest::HTTP_GET)
        {
            servedSync = handlePreviewIndexRequest(request, socket);
        }
#endif // !MOBILEAPP

        else if (requestDetails.isProxy() && !isCollab &&
                 (requestDetails.equals(1, "ws") || requestDetails.equals(2, "ws")))
        {
            // The new WebSocket URL has 'ws' as the second segment; support both old and new.
            servedSync = handleClientProxyRequest(request, requestDetails, message, disposition);
            bodyPending = !servedSync;
        }
        else if (requestDetails.isWebSocket() && !isCollab &&
                 requestDetails.equals(RequestDetails::Field::Type, "cool") &&
                 (requestDetails.equals(1, "ws") || requestDetails.equals(2, "ws")))
        {
            // The new WebSocket URL has 'ws' as the second segment; support both old and new.
            servedSync = handleClientWsUpgrade(request, requestDetails, disposition, socket);
        }

        else if (isCollab && !COOLWSD::ClientDocumentLoadingEnabled)
        {
            LOG_ERR(
                "/cool/collab request while client document loading is disabled: "
                << requestDetails.toString());
            HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, socket);
            return MessageResult::Ignore;
        }
        else if (isCollab && requestDetails.equals(2, "fetch"))
        {
            // /cool/collab/fetch?token=... endpoint - download via token from WebSocket fetch
            // command
            LOG_INF("CollabFetch request: " << Anonymizer::hideAuthorization(request.getURI()));

            if (request.getMethod() != Poco::Net::HTTPRequest::HTTP_GET) {
                HttpHelper::sendErrorAndShutdown(http::StatusCode::MethodNotAllowed, socket);
                return MessageResult::Ignore;
            }

            // Extract token from query parameters
            std::string token;
            Poco::URI requestUri(request.getURI());
            for (const auto& param : requestUri.getQueryParameters())
            {
                if (param.first == "token")
                {
                    token = param.second;
                    break;
                }
            }

            if (token.empty())
            {
                LOG_ERR("Missing token parameter in collab fetch request");
                HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, socket);
                return MessageResult::Ignore;
            }

            // Look up and consume the fetch request
            CollabFetchRequest fetchRequest;
            if (!consumeCollabFetchRequest(token, fetchRequest))
            {
                LOG_ERR("Invalid or expired token in collab fetch request");
                HttpHelper::sendErrorAndShutdown(http::StatusCode::Unauthorized, socket);
                return MessageResult::Ignore;
            }

            // Verify the CollabBroker still exists with active handlers
            // This ensures the WebSocket connection is still live
            auto broker = findCollabBroker(fetchRequest.docKey);
            if (!broker)
            {
                LOG_ERR("CollabFetch: No active collab session for docKey ["
                        << fetchRequest.docKey << ']');
                HttpHelper::sendErrorAndShutdown(http::StatusCode::Gone, socket);
                return MessageResult::Ignore;
            }

            // Verify the broker access token (handles rotation gracefully)
            if (!broker->matchesAccessToken(fetchRequest.brokerTag))
            {
                LOG_ERR("CollabFetch: Invalid broker access token for docKey ["
                        << fetchRequest.docKey << ']');
                HttpHelper::sendErrorAndShutdown(http::StatusCode::Unauthorized, socket);
                return MessageResult::Ignore;
            }

            if (!broker->hasHandler(fetchRequest.handlerId)) {
                LOG_ERR(
                    "CollabFetch: The connection that asked for the fetch is closed for docKey ["
                    << fetchRequest.docKey << ']');
                HttpHelper::sendErrorAndShutdown(http::StatusCode::Gone, socket);
                return MessageResult::Ignore;
            }

            LOG_INF("CollabFetch: proxying download for stream [" << fetchRequest.stream
                    << "] from [" << Anonymizer::anonymizeUrl(fetchRequest.streamUrl) << ']');

            // Create a proxy to handle the download (bypasses CheckFileInfo)
            auto proxy = std::make_shared<CollabFileProxy>(
                _id, requestDetails, socket, fetchRequest.wopiSrc, fetchRequest.accessToken);

            // Download directly from the pre-configured stream URL
            proxy->handleFetchRequest(fetchRequest.streamUrl, fetchRequest.wopiContents,
                                      COOLWSD::getWebServerPoll(), disposition,
                                      CollabSocketHandler::settingsSecretFields(
                                          fetchRequest.stream, fetchRequest.streamUrl));
        }
        else if (isCollab && requestDetails.equals(2, "put"))
        {
            // /cool/collab/put?token=... endpoint - upload via token from WebSocket upload command
            LOG_INF("CollabPut request: " << Anonymizer::hideAuthorization(request.getURI()));

            if (request.getMethod() != Poco::Net::HTTPRequest::HTTP_POST) {
                HttpHelper::sendErrorAndShutdown(http::StatusCode::MethodNotAllowed, socket);
                return MessageResult::Ignore;
            }

            // Extract token from query parameters
            std::string token;
            Poco::URI requestUri(request.getURI());
            for (const auto& param : requestUri.getQueryParameters())
            {
                if (param.first == "token")
                {
                    token = param.second;
                    break;
                }
            }

            if (token.empty())
            {
                LOG_ERR("Missing token parameter in collab put request");
                HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, socket);
                return MessageResult::Ignore;
            }

            // Look up and consume the upload request
            CollabUploadRequest uploadRequest;
            if (!consumeCollabUploadRequest(token, uploadRequest))
            {
                LOG_ERR("Invalid or expired token in collab put request");
                HttpHelper::sendErrorAndShutdown(http::StatusCode::Unauthorized, socket);
                return MessageResult::Ignore;
            }

            // Verify the CollabBroker still exists with active handlers
            auto broker = findCollabBroker(uploadRequest.docKey);
            if (!broker)
            {
                LOG_ERR("CollabPut: No active collab session for docKey ["
                        << uploadRequest.docKey << ']');
                HttpHelper::sendErrorAndShutdown(http::StatusCode::Gone, socket);
                return MessageResult::Ignore;
            }

            // Verify the broker access token (handles rotation gracefully)
            if (!broker->matchesAccessToken(uploadRequest.brokerTag))
            {
                LOG_ERR("CollabPut: Invalid broker access token for docKey ["
                        << uploadRequest.docKey << ']');
                HttpHelper::sendErrorAndShutdown(http::StatusCode::Unauthorized, socket);
                return MessageResult::Ignore;
            }

            if (!broker->hasHandler(uploadRequest.handlerId)) {
                LOG_ERR(
                    "CollabPut: The connection that asked for the upload is closed for docKey ["
                    << uploadRequest.docKey << ']');
                HttpHelper::sendErrorAndShutdown(http::StatusCode::Gone, socket);
                return MessageResult::Ignore;
            }

            LOG_INF("CollabPut: proxying upload to ["
                    << Anonymizer::anonymizeUrl(uploadRequest.targetUrl) << ']');

            // Create a proxy to handle the upload (bypasses CheckFileInfo)
            auto proxy = std::make_shared<CollabFileProxy>(
                _id, requestDetails, socket, uploadRequest.wopiSrc,
                uploadRequest.accessToken);

            // Upload directly to the pre-authorized target URL
            proxy->handleUploadRequest(uploadRequest.targetUrl, uploadRequest.lastModifiedTime,
                                       uploadRequest.supportsLocks, message,
                                       COOLWSD::getWebServerPoll(), disposition);
        }
        else if (isCollab && requestDetails.equals(2, "avatar"))
        {
            // /cool/collab/avatar?userId=...&token=...&WOPISrc=...
            // Proxies the per-user avatar image from the
            // integrator so peers can load it without
            // needing the integrator's cookies.
            LOG_INF("CollabAvatar request: " << Anonymizer::hideAuthorization(request.getURI()));

            if (request.getMethod() != Poco::Net::HTTPRequest::HTTP_GET) {
                HttpHelper::sendErrorAndShutdown(http::StatusCode::MethodNotAllowed, socket);
                return MessageResult::Ignore;
            }

            Poco::URI requestUri(request.getURI());
            std::string wopiSrc, userId, token;
            for (const auto& param : requestUri.getQueryParameters())
            {
                if (param.first == "WOPISrc") wopiSrc = param.second;
                else if (param.first == "userId") userId = param.second;
                else if (param.first == "token") token = param.second;
            }

            if (wopiSrc.empty() || userId.empty() || token.empty())
            {
                HttpHelper::sendErrorAndShutdown(
                    http::StatusCode::BadRequest, socket);
                return MessageResult::Ignore;
            }

            auto broker = findCollabBroker(RequestDetails::getDocKey(wopiSrc));
            if (!broker || !broker->matchesAccessToken(token))
            {
                HttpHelper::sendErrorAndShutdown(
                    http::StatusCode::Unauthorized, socket);
                return MessageResult::Ignore;
            }

            auto avatar = broker->lookupAvatar(userId);
            if (avatar.url.empty())
            {
                HttpHelper::sendErrorAndShutdown(
                    http::StatusCode::NotFound, socket);
                return MessageResult::Ignore;
            }

            // Proxy the download via CollabFileProxy.
            auto proxy = std::make_shared<CollabFileProxy>(
                _id, requestDetails, socket, broker->getWopiSrc(),
                "");
            proxy->handleFetchRequest(avatar.url, false,
                COOLWSD::getWebServerPoll(), disposition);
        }
        else if (isCollab && requestDetails.equals(2, "ws") && requestDetails.isWebSocket())
        {
            // /cool/collab/ws WebSocket endpoint
            LOG_INF("Collab request: " << Anonymizer::hideAuthorization(request.getURI()));

            // Extract WOPISrc from query parameters
            std::string wopiSrc;
            Poco::URI requestUri(request.getURI());
            for (const auto& param : requestUri.getQueryParameters())
            {
                if (param.first == "WOPISrc")
                {
                    wopiSrc = param.second;
                    break;
                }
            }

            if (wopiSrc.empty())
            {
                LOG_ERR("Missing WOPISrc parameter in collab request");
                HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, socket);
                return MessageResult::Ignore;
            }

            // Any Origin can upgrade (the access token in the first message is what authenticates
            // the connection, as the access_token in the address does for /cool/ws, which then
            // skips its Origin check too):
            auto handler = std::make_shared<CollabSocketHandler>(socket, request, true, wopiSrc);
            handler->closeOnPongTimeout();
            socket->setHandler(handler);
        }

        else if (McpRequests::isMcpRequest(requestDetails))
        {
            servedSync = McpRequests::handleMcpRequest(request, requestDetails, message,
                                                       disposition, socket);
        }
        else if (!requestDetails.isWebSocket() && !isCollab &&
                 (requestDetails.equals(RequestDetails::Field::Type, "cool") ||
                  requestDetails.equals(RequestDetails::Field::Type, "lool")))
        {
            // All post requests have url prefix 'cool', except when the prefix
            // is 'lool' e.g. when integrations use the old /lool/convert-to endpoint
            servedSync = handlePostRequest(requestDetails, request, message, disposition, socket);
        }
        else if (requestDetails.equals(RequestDetails::Field::Type, "wasm"))
        {
            if (!COOLWSD::WASMEnabled)
            {
                LOG_ERR(
                    "WASM document request while WASM is disabled: " << requestDetails.toString());

                // Bad request.
                HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, socket);
                return MessageResult::Ignore;
            }

            // Tunnel to WASM.
            _wopiProxy = std::make_shared<WopiProxy>(_id, requestDetails, socket);
            _wopiProxy->handleRequest(message, COOLWSD::getWebServerPoll(), disposition);
        }
        else
        {
            LOG_WRN("Unknown resource: " << requestDetails.toString());

            // Bad request.
            HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, socket);
            return MessageResult::Ignore;
        }
    }
    catch (const BadRequestException& exc)
    {
        LOG_ERR("Bad request: " << request << ", closeConnection: " << closeConnection
                                << ", socket-data: ["
                                << Anonymizer::hideAuthorization(
                                       COOLProtocol::getAbbreviatedMessage(socket->getInBuffer()))
                                << "]: " << exc.what());

        // Bad request.
        HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, socket);
        return MessageResult::Ignore;
    }
    catch (const std::exception& exc)
    {
        LOG_ERR("Exception while processing incoming request: "
                << request << ", closeConnection: " << closeConnection << ", socket-data: ["
                << Anonymizer::hideAuthorization(
                       COOLProtocol::getAbbreviatedMessage(socket->getInBuffer()))
                << "]: " << exc.what());

        // Bad request.
        // NOTE: Check _wsState to choose between HTTP response or WebSocket (app-level) error.
        HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, socket);
        return MessageResult::Ignore;
    }

    if (servedSync)
        return MessageResult::ServedSync;
    return bodyPending ? MessageResult::ServedAsyncBodyPending : MessageResult::ServedAsync;
}

void ClientRequestDispatcher::finishedMessage(const Poco::Net::HTTPRequest& request,
                                              const std::shared_ptr<StreamSocket>& socket,
                                              bool servedSync, size_t preInBufferSz)
{
    const bool closeConnection = !request.getKeepAlive();

    if (servedSync && closeConnection && !socket->isShutdown())
    {
        LOG_DBG("Handled request: " << Anonymizer::hideAuthorization(request.getURI())
                << ", inBuf[sz " << preInBufferSz << " -> " << socket->getInBuffer().size()
                << ", rm " <<  (preInBufferSz-socket->getInBuffer().size())
                << "], served and closing connection.");
        socket->asyncShutdown();
        socket->ignoreInput();
    }
    else
        LOG_DBG("Handled request: " << Anonymizer::hideAuthorization(request.getURI())
                << ", inBuf[sz " << preInBufferSz << " -> " << socket->getInBuffer().size()
                << ", rm " <<  (preInBufferSz-socket->getInBuffer().size())
                << "], connection open " << !socket->isShutdown());
}

bool ClientRequestDispatcher::handleRootRequest(const RequestDetails& requestDetails,
                                                const std::shared_ptr<StreamSocket>& socket)
{
    assert(socket && "Must have a valid socket");

    LOG_DBG("HTTP request: " << requestDetails.getURI());
    const std::string responseString = "OK";

    http::Response httpResponse(http::StatusCode::OK);
    FileServerRequestHandler::hstsHeaders(httpResponse);
    httpResponse.setContentLength(responseString.size());
    httpResponse.set("Content-Type", "text/plain");
    httpResponse.set("Last-Modified", Util::getHttpTimeNow());
    if( requestDetails.closeConnection() )
        httpResponse.setConnectionToken(http::Header::ConnectionToken::Close);
    httpResponse.writeData(socket->getOutBuffer());
    if (requestDetails.isGet())
        socket->send(responseString);
    if (socket->attemptWrites())
        LOG_INF("Sent / response successfully");
    else
        LOG_INF("Sent / response partially");
    return true;
}

bool ClientRequestDispatcher::handleFaviconRequest(const RequestDetails& requestDetails,
                                                   const std::shared_ptr<StreamSocket>& socket)
{
    assert(socket && "Must have a valid socket");

    LOG_TRC_S("Favicon request: " << requestDetails.getURI());
    http::Response response(http::StatusCode::OK);
    FileServerRequestHandler::hstsHeaders(response);
    response.setContentType("image/vnd.microsoft.icon");
    if( requestDetails.closeConnection() )
        response.setConnectionToken(http::Header::ConnectionToken::Close);
    std::string faviconPath = Poco::Path(Util::getApplicationPath(), "favicon.ico").toString();
    if (!Poco::File(faviconPath).exists())
        faviconPath = COOLWSD::FileServerRoot + "/favicon.ico";

    HttpHelper::sendFile(socket, faviconPath, response);
    return true;
}

bool ClientRequestDispatcher::handleWopiDiscoveryRequest(
    const RequestDetails& requestDetails, const std::shared_ptr<StreamSocket>& socket)
{
    assert(socket && "Must have a valid socket");

    LOG_DBG("Wopi discovery request: " << requestDetails.getURI());

    std::string xml = getFileContent("discovery.xml");
    bool isSsl =
#if ENABLE_SSL
        (ConfigUtil::isSslEnabled() || ConfigUtil::isSSLTermination());
#else
        false;
#endif
    std::string srvUrl = (isSsl ? "https://" : "http://")
        + (COOLWSD::ServerName.empty() ? requestDetails.getHostUntrusted() : COOLWSD::ServerName) +
        COOLWSD::ServiceRoot;
    if (requestDetails.isProxy())
        srvUrl = requestDetails.getProxyPrefix();
    Poco::replaceInPlace(xml, std::string("%SRV_URI%"), srvUrl);
    Poco::replaceInPlace(xml, std::string("%SRV_PROTO%"), std::string(isSsl ? "https" : "http"));
    bool isInternal = ConfigUtil::getConfigValue<bool>("storage.wopi.internal_zone", false);
    Poco::replaceInPlace(xml, std::string("%WOPI_NET_ZONE%"), std::string(isInternal ? "internal" : "external"));

    http::Response httpResponse(http::StatusCode::OK);
    FileServerRequestHandler::hstsHeaders(httpResponse);
    httpResponse.setBody(xml, "text/xml");
    httpResponse.set("Last-Modified", Util::getHttpTimeNow());
    httpResponse.set("X-Content-Type-Options", "nosniff");
    // Discovery XML depends on the request host and config; prevent caching proxies from serving it to other hosts
    httpResponse.set("Cache-Control", "no-cache");
    if( requestDetails.closeConnection() )
        httpResponse.setConnectionToken(http::Header::ConnectionToken::Close);
    LOG_TRC("Sending back discovery.xml: " << xml);
    socket->send(httpResponse);
    LOG_INF("Sent discovery.xml successfully.");
    return true;
}

//static
void ClientRequestDispatcher::sendResult(const std::shared_ptr<StreamSocket>& socket, CheckStatus result)
{
    std::string output = R"({"status": ")" + JsonUtil::escapeJSONValue(nameShort(result)) + "\"}\n";

    http::Response jsonResponse(http::StatusCode::OK);
    FileServerRequestHandler::hstsHeaders(jsonResponse);
    jsonResponse.set("Last-Modified", Util::getHttpTimeNow());
    jsonResponse.setBody(std::move(output), "application/json");
    jsonResponse.set("X-Content-Type-Options", "nosniff");

    socket->sendAndShutdown(jsonResponse);
    LOG_INF_S("Wopi Access Check request, result: " << nameShort(result));
}

bool ClientRequestDispatcher::handleWopiAccessCheckRequest(
    const Poco::Net::HTTPRequest& request, const std::string& text,
    const std::shared_ptr<StreamSocket>& socket)
{
    assert(socket && "Must have a valid socket");

    LOG_DBG("Wopi Access Check request: " << request.getURI());

    LOG_TRC("Wopi Access Check request text: " << text);

    std::string callbackUrlStr;

    Poco::JSON::Object::Ptr jsonObject;
    if (!JsonUtil::parseJSON(text, jsonObject))
    {
        LOG_WRN("Wopi Access Check request error, json object expected got ["
                << text << "] on request to URL: " << request.getURI());

        HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, socket);
        return false;
    }

    if (!JsonUtil::findJSONValue(jsonObject, "callbackUrl", callbackUrlStr))
    {
        LOG_WRN("Wopi Access Check request error, missing key callbackUrl expected got ["
                << text << "] on request to URL: " << request.getURI());

        HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, socket);
        return false;
    }

    LOG_TRC("Wopi Access Check request callbackUrlStr: " << callbackUrlStr);

    std::string scheme, host, portStr, pathAndQuery;
    if (!net::parseUri(callbackUrlStr, scheme, host, portStr, pathAndQuery)) {
        LOG_WRN("Wopi Access Check request error, invalid url ["
                << callbackUrlStr << "] on request to URL: " << request.getURI() << scheme);

        HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, socket);
        return false;
    }

    http::Session::Protocol protocol = http::Session::Protocol::HttpSsl;
    int port = 443;
    if (scheme == "https://" || scheme.empty()) {
        // empty scheme assumes https
    } else if (scheme == "http://") {
        protocol = http::Session::Protocol::HttpUnencrypted;
        port = 80;
    } else {
        LOG_WRN("Wopi Access Check request error, bad request protocol ["
                << text << "] on request to URL: " << request.getURI() << scheme);

        HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, socket);
        return false;
    }

    if (!portStr.empty() && !net::parsePort(portStr, port))
    {
        LOG_WRN("Wopi Access Check request error, invalid port ["
                << portStr << "] on request to URL: " << request.getURI());
        HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, socket);
        return false;
    }

    LOG_TRC("Wopi Access Check request scheme: " << scheme << " " << port);

    if (scheme.empty())
    {
        sendResult(socket, CheckStatus::NoScheme);
        return true;
    }
#if ENABLE_SSL
    // if the wopi hosts uses https, so must cool or it will have Mixed Content errors
    if (protocol == http::Session::Protocol::HttpSsl &&
        !(ConfigUtil::isSslEnabled() || ConfigUtil::isSSLTermination()))
    {
        sendResult(socket, CheckStatus::NotHttps);
        return true;
    }
#endif

    if (HostUtil::isWopiHostsEmpty())
        // make sure the wopi hosts settings are loaded
        StorageBase::initialize();

    bool wopiHostAllowed = false;
    if (Util::iequal(ConfigUtil::getString("storage.wopi.alias_groups[@mode]", "first"), "first"))
        // if first mode was selected and wopi Hosts are empty
        // the domain is allowed, as it will be the effective "first" host
        wopiHostAllowed = HostUtil::isWopiHostsEmpty();

    if (!wopiHostAllowed) {
        LOG_TRC("Wopi Access Check, matching allowed wopi host for host " << host << " port "
                                                                          << port);
        wopiHostAllowed = HostUtil::allowedWopiHost(host, port);
    }
    if (!wopiHostAllowed)
    {
        LOG_TRC("Wopi Access Check, wopi host not allowed " << host);
        sendResult(socket, CheckStatus::WopiHostNotAllowed);
        return true;
    }

    http::Request httpRequest(pathAndQuery.empty() ? "/" : pathAndQuery);
    auto httpProbeSession = http::Session::create(std::move(host), protocol, port);
    httpProbeSession->setTimeout(std::chrono::seconds(2));

    std::weak_ptr<StreamSocket> socketWeak(socket);
    const std::string logPfx = getLogPrefix();

    httpProbeSession->setConnectFailHandler(
        [socketWeak, callbackUrlStr, logPfx](const std::shared_ptr<http::Session>& probeSession)
        {
            CheckStatus status = CheckStatus::UnspecifiedError;

            const auto result = probeSession->connectionResult();

            if (result == net::AsyncConnectResult::UnknownHostError || result == net::AsyncConnectResult::HostNameError)
            {
                status = CheckStatus::HostNotFound;
            }

#if ENABLE_SSL
            if (result == net::AsyncConnectResult::SSLHandShakeFailure) {
                status = CheckStatus::SslHandshakeFail;
            }

            auto sslResult = probeSession->getSslVerifyResult();
            if (sslResult != X509_V_OK)
            {
                if (sslResult == X509_V_ERR_DEPTH_ZERO_SELF_SIGNED_CERT) {
                    status = CheckStatus::SelfSignedCertificate;
                } else if (sslResult == X509_V_ERR_CERT_HAS_EXPIRED) {
                    status = CheckStatus::ExpiredCertificate;
                } else {
                    status = CheckStatus::CertificateValidation;
                    LOG_DBG_S(logPfx << "Result ssl: " << probeSession->getSslVerifyMessage());
                }
            }
#endif

            std::shared_ptr<StreamSocket> destSocket = socketWeak.lock();
            if (!destSocket)
            {
                LOG_ERR_S(logPfx << "Invalid socket while sending wopi access check result for: "
                        << callbackUrlStr);
                return;
            }
            sendResult(destSocket, status);
    });

    auto finishHandler = [socketWeak, callbackUrlStr = std::move(callbackUrlStr), logPfx]
                          (const std::shared_ptr<http::Session>& probeSession)
    {
        LOG_TRC_S(logPfx << "finishHandler ");

        const auto lastErrno = errno;

        const std::shared_ptr<http::Response> httpResponse = probeSession->response();
        const http::Response::State responseState = httpResponse->state();
        const http::StatusCode statusCode = httpResponse->statusCode();
        LOG_DBG_S(logPfx << "Wopi Access Check: got response state: " << responseState << " "
                                               ", response status code: " << statusCode << " "
                                               ", last errno: " << lastErrno);

        CheckStatus status = statusCode == http::StatusCode::OK ? CheckStatus::Ok: CheckStatus::NotHttpSuccess;

        if (responseState != http::Response::State::Complete)
        {
            // are TLS errors here ?
            status = CheckStatus::UnspecifiedError;
        }

        if (responseState == http::Response::State::Timeout)
            status = CheckStatus::Timeout;


        const auto result = probeSession->connectionResult();

        if (result == net::AsyncConnectResult::UnknownHostError)
            status = CheckStatus::HostNotFound;

        if (result == net::AsyncConnectResult::ConnectionError)
            status = CheckStatus::ConnectionAborted;

#if ENABLE_SSL
        auto sslResult = probeSession->getSslVerifyResult();
        if (sslResult != X509_V_OK)
        {
            if (sslResult == X509_V_ERR_DEPTH_ZERO_SELF_SIGNED_CERT) {
                // means we aren't checking certificate or we'd have a connectionFail
                status = CheckStatus::Ok;
            } else {
                status = CheckStatus::CertificateValidation;
                LOG_WRN_S(logPfx << "Unexpected failed Result ssl in a connection success: " << probeSession->getSslVerifyMessage());
            }
        }
#endif

        std::shared_ptr<StreamSocket> destSocket = socketWeak.lock();
        if (!destSocket)
        {
            LOG_ERR_S(logPfx
                << "Invalid socket while sending wopi access check result for: " << callbackUrlStr);
            return;
        }
        sendResult(destSocket, status);
    };

    httpProbeSession->setFinishedHandler(std::move(finishHandler));
    httpProbeSession->asyncRequest(httpRequest, COOLWSD::getWebServerPoll());

    return true;
}

bool ClientRequestDispatcher::handleClipboardRequest(const Poco::Net::HTTPRequest& request,
                                                     std::istream& message,
                                                     SocketDisposition& disposition,
                                                     const std::shared_ptr<StreamSocket>& socket)
{
    assert(socket && "Must have a valid socket");

    LOG_DBG_S(
        "Clipboard " << ((request.getMethod() == Poco::Net::HTTPRequest::HTTP_GET) ? "GET" : "POST")
                     << " request: " << request.getURI());

    Poco::URI requestUri(request.getURI());
    Poco::URI::QueryParameters params = requestUri.getQueryParameters();
    std::string WOPISrc, serverId, viewId, tag, mime, charset;

    for (const auto& it : params)
    {
        if (it.first == "WOPISrc")
            WOPISrc = it.second;
        else if (it.first == "ServerId")
            serverId = it.second;
        else if (it.first == "ViewId")
            viewId = it.second;
        else if (it.first == "Tag")
            tag = it.second;
        else if (it.first == "MimeType")
            mime = it.second;
        else if (it.first == "charset")
            charset = it.second;
    }

    if (!charset.empty())
        mime += ";charset=" + charset;

    if (serverId != Util::getProcessIdentifier())
    {
        LOG_ERR_S("Cluster configuration error: mis-matching serverid ["
                  << serverId << "] vs. [" << Util::getProcessIdentifier() << "] with tag [" << tag
                  << "] on request to URL: " << request.getURI());

        // Report that this is an incorrect instance.
        HttpHelper::sendErrorAndShutdown(
            http::StatusCode::BadRequest, socket,
            "wrong server (expected: " + Util::getProcessIdentifier() + ", requested: " + serverId +
                "), this is likely an issue with your reverse proxy configuration, See "
                "https://sdk.collaboraonline.com/docs/installation/Proxy_settings.html");
        return true;
    }

    // Verify that the WOPISrc is properly encoded.
    if (!HttpHelper::verifyWOPISrc(request.getURI(), WOPISrc, socket))
    {
        return false;
    }

    const auto docKey = RequestDetails::getDocKey(WOPISrc);
    LOG_TRC_S("Clipboard request for us: [" << serverId << "] with tag [" << tag << "] on docKey ["
                                            << docKey << ']');

    std::shared_ptr<DocumentBroker> docBroker;
    {
        std::unique_lock<std::mutex> docBrokersLock(DocBrokersMutex);
        auto it = DocBrokers.find(docKey);
        if (it != DocBrokers.end())
            docBroker = it->second;
    }

    DocumentBroker::ClipboardRequest type;
    if (request.getMethod() != Poco::Net::HTTPRequest::HTTP_GET)
        type = DocumentBroker::CLIP_REQUEST_SET;
    else
    {
        if (mime == "text/html")
            type = DocumentBroker::CLIP_REQUEST_GET_RICH_HTML_ONLY;
        else if (mime == "text/html,text/plain;charset=utf-8")
            type = DocumentBroker::CLIP_REQUEST_GET_HTML_PLAIN_ONLY;
        else if (mime == "text/markdown;charset=utf-8")
            type = DocumentBroker::CLIP_REQUEST_GET_MARKDOWN_ONLY;
        else
            type = DocumentBroker::CLIP_REQUEST_GET;
    }

    // If we have a valid docBroker, use it.
    // Note: there is a race here as DocBroker may
    // have already exited its SocketPoll, but we
    // haven't cleaned up the DocBrokers container.
    // Since we don't care about creating a new one,
    // we simply go to the fallback below.
    if (docBroker && docBroker->isAlive())
    {
        std::string clipFile;
        std::shared_ptr<FileUtil::OwnedFile> stagedClipFile;
        if (type == DocumentBroker::CLIP_REQUEST_SET)
        {
            const std::string clipName = "setclipboard." + Util::rng::getFilename(16);

#if !MOBILEAPP
            // Kept outside the jail until it is processed, then moved in.
            clipFile = COOLWSD::ChildRoot + JailUtil::CHILDROOT_TMP_INCOMING_PATH + '/' + clipName;
            const std::string localClipFile = clipFile;
#else
            std::string jailId = docBroker->getJailId();

            auto [clipDir, jailDir] = FileUtil::buildPathsToJail(COOLWSD::EnableMountNamespaces, COOLWSD::NoCapsForKit,
                                                                 COOLWSD::ChildRoot + jailId,
                                                                 JAILED_DOCUMENT_ROOT + std::string("clipboards"));

            const std::string localClipFile = clipDir + '/' + clipName;
            clipFile = jailDir + '/' + clipName;
#endif

            ClipboardPartHandler handler(localClipFile);
            Poco::Net::HTMLForm form(request, message, handler);
            if (FileUtil::Stat(localClipFile).size())
            {
                handler.takeFile();
#if !MOBILEAPP
                stagedClipFile = std::make_shared<FileUtil::OwnedFile>(clipFile);
#endif
            }
            else
            {
                LOG_ERR_S("Invalid zero size set clipboard content with tag ["
                          << tag << "] on docKey [" << docKey << ']');
                clipFile.clear();
            }
        }

        // Do things in the right thread.
        LOG_TRC_S("Move clipboard request tag [" << tag << "] to docbroker thread with "
                                                 << (!clipFile.empty() ? FileUtil::Stat(clipFile).size() : 0)
                                                 << " bytes of data");
        docBroker->setupTransfer(
            disposition,
            [docBroker, type, viewId=std::move(viewId),
             tag=std::move(tag), clipFile=std::move(clipFile),
             stagedClipFile=std::move(stagedClipFile)](const std::shared_ptr<Socket>& moveSocket)
            {
                auto streamSocket = std::static_pointer_cast<StreamSocket>(moveSocket);
                docBroker->handleClipboardRequest(type, streamSocket, viewId, tag, clipFile,
                                                  stagedClipFile);
            });
        LOG_TRC_S("queued clipboard command " << type << " on docBroker fetch");
    }
    // fallback to persistent clipboards if we can
    else if (!DocumentBroker::handlePersistentClipboardRequest(type, socket, tag, false))
    {
        LOG_ERR_S("Invalid clipboard request to server ["
                  << serverId << "] with tag [" << tag << "] and broker [" << docKey
                  << "]: " << (docBroker ? "" : "not ") << "found");

        std::string errMsg = "Empty clipboard item / session tag " + tag;

        // Bad request.
        HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, socket, errMsg);
        return true;
    }
    return false;
}

#if !MOBILEAPP
namespace
{
/// The HTTP status a storage answer to CheckFileInfo maps to when the answer is not a pass.
http::StatusCode statusForCheckFileInfo(const CheckFileInfo::State state)
{
    switch (state)
    {
        case CheckFileInfo::State::Unauthorized:
            return http::StatusCode::Unauthorized;
        case CheckFileInfo::State::Fail:
            return http::StatusCode::NotFound;
        case CheckFileInfo::State::None:
        case CheckFileInfo::State::Active:
        case CheckFileInfo::State::NoAnswer:
        case CheckFileInfo::State::Transient:
        case CheckFileInfo::State::Pass:
            break;
    }
    return http::StatusCode::BadGateway;
}
} // namespace

bool ClientRequestDispatcher::handlePreviewIndexRequest(const Poco::Net::HTTPRequest& request,
                                                        const std::shared_ptr<StreamSocket>& socket)
{
    assert(socket && "Must have a valid socket");

    // The URI carries the token, so it is logged anonymized only.
    LOG_DBG_S("Preview index request: " << Anonymizer::anonymizeUrl(request.getURI()));

    if (!RemoteDocumentBroker::isEnabled())
    {
        LOG_ERR_S("Preview index request rejected: remote_links is disabled in the configuration");
        HttpHelper::sendErrorAndShutdown(http::StatusCode::ServiceUnavailable, socket,
                                         "slide previews are disabled");
        return true;
    }

    std::string wopiSrc;
    std::string accessToken;
    const Poco::URI requestUri(request.getURI());
    for (const auto& param : requestUri.getQueryParameters())
    {
        if (param.first == "WOPISrc")
            wopiSrc = param.second;
        else if (param.first == "access_token")
            accessToken = param.second;
    }

    if (wopiSrc.empty())
    {
        LOG_ERR_S("Preview index request without a WOPISrc query parameter");
        HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, socket, "missing WOPISrc");
        return true;
    }

    // Verify that the WOPISrc is properly encoded.
    if (!HttpHelper::verifyWOPISrc(request.getURI(), wopiSrc, socket))
    {
        LOG_ERR_S("Preview index request with an unencoded WOPISrc, rejected");
        return false;
    }

    if (accessToken.empty())
    {
        LOG_ERR_S("Preview index request without an access_token query parameter");
        HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, socket,
                                         "missing access_token");
        return true;
    }

    // The document without the token names the storage to check and the document to key on.
    Poco::URI wopiUri = RequestDetails::sanitizeURI(wopiSrc);
    Poco::URI::QueryParameters queryParams = wopiUri.getQueryParameters();
    std::erase_if(queryParams, [](const auto& param)
                  { return param.first == "access_token" || param.first == "permission"; });
    wopiUri.setQueryParameters(queryParams);

    if (StorageBase::validate(wopiUri, /*takeOwnership=*/false) != StorageBase::StorageType::Wopi)
    {
        LOG_ERR_S("Preview index request rejected: the WOPISrc is not an allowed WOPI host: "
                  << Anonymizer::anonymizeUrl(wopiUri.toString()));
        HttpHelper::sendErrorAndShutdown(http::StatusCode::Forbidden, socket,
                                         "the storage is not allowed");
        return true;
    }

    // The view the previews are read through is read-only, whatever the token allows.
    Poco::URI uriPublic(wopiUri);
    uriPublic.addQueryParameter("access_token", accessToken);
    uriPublic.addQueryParameter("permission", "readonly");

    LOG_INF_S("Preview index request for [" << Anonymizer::anonymizeUrl(wopiUri.toString())
                                            << "], asking the storage");

    // The storage decides whether the token reaches the document. Nothing here outlives the
    // socket, so the answer is handled from what is captured and never from this handler.
    auto onFinish = [weakSocket = std::weak_ptr<StreamSocket>(socket),
                     id = _id](CheckFileInfo& checkFileInfo)
    {
        const std::shared_ptr<StreamSocket> requestSocket = weakSocket.lock();
        if (!requestSocket)
        {
            LOG_DBG_S("Preview index request abandoned before the storage answered");
            return;
        }

        const CheckFileInfo::State state = checkFileInfo.state();
        if (state != CheckFileInfo::State::Pass || !checkFileInfo.wopiInfo())
        {
            LOG_ERR_S("Preview index request refused by the storage: "
                      << CheckFileInfo::name(state));
            HttpHelper::sendErrorAndShutdown(statusForCheckFileInfo(state), requestSocket,
                                             "the storage refused the request");
            return;
        }

        Poco::URI documentUri = checkFileInfo.url();
        const std::string docKey = RequestDetails::getDocKey(documentUri);
        std::unique_ptr<WopiStorage::WOPIFileInfo> fileInfo =
            checkFileInfo.wopiFileInfo(documentUri);

        if (fileInfo)
        {
            if (!fileInfo->allowsCleanExport())
            {
                LOG_WRN_S("Preview index request for [" << docKey
                                                        << "] refused: the host allows no export "
                                                           "for this user");
                HttpHelper::sendErrorAndShutdown(http::StatusCode::Forbidden, requestSocket,
                                                 "the host allows no export of this document");
                return;
            }

            // The cache holds the previews of this version of the file, so the file is not opened.
            Poco::JSON::Object::Ptr cached = PreviewCache::lookup(
                docKey, fileInfo->getLastModifiedServerTimeString(), fileInfo->getSize());
            if (cached)
            {
                // The storage names the file now, which a rename may have changed.
                if (Poco::JSON::Object::Ptr file = cached->getObject("file"))
                    file->set("name", fileInfo->getFilename());

                const std::string tag = PreviewSession::generateTag();
                PreviewCache::registerTag(tag, docKey);

                Poco::URI document(documentUri);
                document.setQueryParameters(Poco::URI::QueryParameters());
                const long ttl = PreviewSession::TagTtl.count();

                http::Response response(http::StatusCode::OK);
                response.add("X-Content-Type-Options", "nosniff");
                response.set("Cache-Control", "no-store");
                response.setBody(PreviewCache::buildAnswer(cached, tag, ttl, document),
                                 "application/json");
                requestSocket->sendAndShutdown(response);
                return;
            }
        }

        const SharedSettings sharedSettings(checkFileInfo.url(), checkFileInfo.wopiInfo());

        auto [docBroker, error] =
            findOrCreateDocBroker(DocumentBroker::ChildType::Interactive, documentUri.toString(),
                                  docKey, sharedSettings.getConfigId(), id, documentUri,
                                  /*mobileAppDocId=*/0);
        if (!docBroker)
        {
            LOG_ERR_S("Preview index request for [" << docKey << "] has no document: " << error);
            HttpHelper::sendErrorAndShutdown(http::StatusCode::ServiceUnavailable, requestSocket,
                                             "the document cannot be opened");
            return;
        }

        auto wopiFileInfo =
            std::make_shared<std::unique_ptr<WopiStorage::WOPIFileInfo>>(std::move(fileInfo));

        // The document's own thread opens the view and answers on the moved socket.
        docBroker->setupTransfer(
            *COOLWSD::getWebServerPoll(), weakSocket,
            [docBroker, id, documentUri = std::move(documentUri),
             wopiFileInfo = std::move(wopiFileInfo)](const std::shared_ptr<Socket>& moveSocket)
            {
                docBroker->handlePreviewIndex(std::static_pointer_cast<StreamSocket>(moveSocket),
                                              id, documentUri, std::move(*wopiFileInfo));
            });
    };

    _previewCheckFileInfo = std::make_shared<CheckFileInfo>(COOLWSD::getWebServerPoll(),
                                                            uriPublic, std::move(onFinish));
    if (!_previewCheckFileInfo->checkFileInfo(HTTP_REDIRECTION_LIMIT))
    {
        LOG_ERR_S("Preview index request could not ask the storage");
        HttpHelper::sendErrorAndShutdown(http::StatusCode::BadGateway, socket,
                                         "the storage cannot be reached");
        return true;
    }

    return false;
}

bool ClientRequestDispatcher::handlePreviewContentRequest(
    const Poco::Net::HTTPRequest& request, std::string tag, SocketDisposition& disposition,
    const std::shared_ptr<StreamSocket>& socket)
{
    assert(socket && "Must have a valid socket");

    LOG_DBG_S("Preview content request: " << Anonymizer::anonymizeUrl(request.getURI()));

    if (!RemoteDocumentBroker::isEnabled())
    {
        LOG_ERR_S("Preview content request rejected: remote_links is disabled in the "
                  "configuration");
        HttpHelper::sendErrorAndShutdown(http::StatusCode::ServiceUnavailable, socket,
                                         "slide previews are disabled");
        return true;
    }

    std::string wopiSrc;
    std::string serverId;
    std::string guid;
    const Poco::URI requestUri(request.getURI());
    for (const auto& param : requestUri.getQueryParameters())
    {
        if (param.first == "WOPISrc")
            wopiSrc = param.second;
        else if (param.first == "ServerId")
            serverId = param.second;
        else if (param.first == "slide")
            guid = param.second;
    }

    if (serverId != Util::getProcessIdentifier())
    {
        LOG_ERR_S("Cluster configuration error: mis-matching serverid ["
                  << serverId << "] vs. [" << Util::getProcessIdentifier()
                  << "] on a preview content request");
        HttpHelper::sendErrorAndShutdown(
            http::StatusCode::BadRequest, socket,
            "wrong server, this is likely an issue with your reverse proxy configuration, See "
            "https://sdk.collaboraonline.com/docs/installation/Proxy_settings.html");
        return true;
    }

    if (wopiSrc.empty())
    {
        LOG_ERR_S("Preview content request without a WOPISrc query parameter");
        HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, socket, "missing WOPISrc");
        return true;
    }

    if (!HttpHelper::verifyWOPISrc(request.getURI(), wopiSrc, socket))
    {
        LOG_ERR_S("Preview content request with an unencoded WOPISrc, rejected");
        return false;
    }

    if (!PreviewSession::isWellFormedTag(tag))
    {
        LOG_ERR_S("Preview content request with a tag of an unexpected syntax, rejected");
        HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, socket, "bad tag");
        return true;
    }

    if (guid.empty())
    {
        LOG_ERR_S("Preview content request without a slide query parameter");
        HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, socket, "missing slide");
        return true;
    }

    // A tag the cache handed out, or one a preview session made a name for its cached
    // pictures, is answered from the disk, whether its document is open or not.
    std::string picture;
    switch (PreviewCache::readPicture(tag, guid, picture))
    {
        case PreviewCache::Lookup::Found:
        {
            http::Response response(http::StatusCode::OK);
            response.add("X-Content-Type-Options", "nosniff");
            response.set("Cache-Control", "private, max-age=" +
                                              std::to_string(
                                                  PreviewCache::remainingTtlSeconds(tag)));
            response.setBody(std::move(picture), std::string(PreviewCache::PictureMime));
            socket->sendAndShutdown(response);
            return true;
        }
        case PreviewCache::Lookup::UnknownSlide:
            HttpHelper::sendErrorAndShutdown(http::StatusCode::NotFound, socket, "no such slide");
            return true;
        case PreviewCache::Lookup::Missing:
            HttpHelper::sendErrorAndShutdown(http::StatusCode::Gone, socket,
                                             "the cached previews are gone");
            return true;
        case PreviewCache::Lookup::UnknownTag:
            break;
    }

    const std::string docKey = RequestDetails::getDocKey(wopiSrc);
    std::shared_ptr<DocumentBroker> docBroker;
    {
        std::unique_lock<std::mutex> docBrokersLock(DocBrokersMutex);
        const auto it = DocBrokers.find(docKey);
        if (it != DocBrokers.end())
            docBroker = it->second;
    }

    // A tag lives with its document, so a document that is gone has no tag to answer with.
    if (!docBroker || !docBroker->isAlive())
    {
        LOG_DBG_S("Preview content request for a document that is not open: [" << docKey << ']');
        HttpHelper::sendErrorAndShutdown(http::StatusCode::Gone, socket,
                                         "the preview tag is gone");
        return true;
    }

    docBroker->setupTransfer(disposition,
                             [docBroker, tag = std::move(tag),
                              guid = std::move(guid)](const std::shared_ptr<Socket>& moveSocket)
                             {
                                 docBroker->handlePreviewContent(
                                     std::static_pointer_cast<StreamSocket>(moveSocket), tag,
                                     guid);
                             });

    return true;
}
#endif // !MOBILEAPP

bool ClientRequestDispatcher::handleLinksRequest(
    const Poco::Net::HTTPRequest& request, std::istream& message, SocketDisposition& disposition,
    const std::shared_ptr<StreamSocket>& socket)
{
    assert(socket && "Must have a valid socket");

    LOG_DBG_S("Links request: " << Anonymizer::anonymizeUrl(request.getURI()));

    // The integrator's page may send the POST from the browser, where it is cross-origin, so
    // every answer, the errors too, lets a page of any origin read it. The caller proves its
    // right with the nonce or the access token in the body, never with the origin.
    const std::string corsHeader = "Access-Control-Allow-Origin: *\r\n";
    if (!RemoteDocumentBroker::isEnabled())
    {
        LOG_ERR_S("Links request rejected: remote_links is disabled in the "
                  "configuration: "
                  << Anonymizer::anonymizeUrl(request.getURI()));
        HttpHelper::sendErrorAndShutdown(http::StatusCode::Forbidden, socket,
                                         "remote links are disabled", corsHeader);
        return true;
    }

    // The OPTIONS the browser sends before a JSON POST is answered with what the POST may
    // carry, on a server that takes the POST at all.
    if (request.getMethod() == Poco::Net::HTTPRequest::HTTP_OPTIONS)
    {
        const std::string preflightHeaders = corsHeader +
                                             "Access-Control-Allow-Methods: POST, OPTIONS\r\n"
                                             "Access-Control-Allow-Headers: Content-Type\r\n"
                                             "Access-Control-Max-Age: 86400\r\n";
        HttpHelper::sendErrorAndShutdown(http::StatusCode::NoContent, socket, std::string_view(),
                                         preflightHeaders);
        return true;
    }

    if (request.getContentLength() > MaxInMemoryHttpRequestSize)
    {
        LOG_ERR_S("Links request rejected: the body is "
                  << request.getContentLength() << " bytes, over the " << MaxInMemoryHttpRequestSize
                  << " a remote link is named in: "
                  << Anonymizer::anonymizeUrl(request.getURI()));
        HttpHelper::sendErrorAndShutdown(http::StatusCode::PayloadTooLarge, socket,
                                         "body too large", corsHeader);
        return true;
    }

    std::string wopiSrc;
    const Poco::URI requestUri(request.getURI());
    for (const auto& param : requestUri.getQueryParameters())
    {
        if (param.first == "WOPISrc")
            wopiSrc = param.second;
    }

    if (wopiSrc.empty())
    {
        LOG_ERR_S("Links request without a WOPISrc query parameter: "
                  << Anonymizer::anonymizeUrl(request.getURI()));
        HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, socket, "missing WOPISrc",
                                         corsHeader);
        return true;
    }

    // Verify that the WOPISrc is properly encoded.
    if (!HttpHelper::verifyWOPISrc(request.getURI(), wopiSrc))
    {
        LOG_ERR_S("Links request with an invalid or unencoded WOPISrc, rejected: "
                  << Anonymizer::anonymizeUrl(request.getURI()));
        HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, socket, "invalid WOPISrc",
                                         corsHeader);
        return true;
    }

    // Tokens travel only in the body, never in the URL. The caller proves it
    // acts for one of the document's views either by echoing that view's
    // one-time link token, or by giving the access token the view opened the
    // document with, which the storage that issued it knows. A remote link
    // names the remote document, the token to reach it, its name, when it was
    // last modified and the persistent link the document's pages store for it.
    // The links go in Links, and the request registers all of them at once:
    //   { "Nonce": "<the view's one-time link token>",
    //     "AccessToken": "<the view's access token for this document>",
    //     "Links": [ { "WOPISrc": "...", "AccessToken": "...",
    //                  "BaseFileName": "...", "LastModifiedTime": "...",
    //                  "PersistentLink": "<the reference the document's pages store for
    //                                     this file>" }, ... ] }
    // The older form names one link in Link, an object with the same fields.
    // It is still accepted in place of Links, never alongside it.
    const std::string body(std::istreambuf_iterator<char>(message), {});
    std::string oneTimeToken;
    std::string documentAccessToken;
    std::vector<RemoteLinkRegistration> links;
    bool incomplete = false;
    Poco::JSON::Object::Ptr object;
    if (JsonUtil::parseJSON(body, object))
    {
        JsonUtil::findJSONValue(object, "Nonce", oneTimeToken);
        JsonUtil::findJSONValue(object, "AccessToken", documentAccessToken);

        // A view reaches a remote link by its persistent link alone, so a link needs one, of
        // the expected syntax.
        const auto readLink = [&links, &incomplete, &request](const Poco::JSON::Object::Ptr& link)
        {
            if (!link)
            {
                incomplete = true;
                return;
            }

            RemoteLinkRegistration registration;
            registration.readFrom(link);

            if (!RemoteLink::isValidPersistentLink(registration.persistentLink))
            {
                LOG_WRN_S("Links request for ["
                          << Anonymizer::anonymizeUrl(request.getURI())
                          << "] names a persistent link of an unexpected syntax, ignored");
                registration.persistentLink.clear();
            }

            if (!registration.isComplete())
            {
                LOG_ERR_S("Links request for ["
                          << Anonymizer::anonymizeUrl(request.getURI())
                          << "] names an incomplete link (have WOPISrc: "
                          << !registration.wopiSrc.empty()
                          << ", AccessToken: " << !registration.accessToken.empty()
                          << ", PersistentLink: " << !registration.persistentLink.empty() << ')');
                incomplete = true;
                return;
            }

            if (!HostUtil::allowedWopiUrl(registration.wopiSrc))
            {
                LOG_ERR_S("Links request for ["
                          << Anonymizer::anonymizeUrl(request.getURI())
                          << "] names a link on a host that is not allowed");
                incomplete = true;
                return;
            }

            links.push_back(std::move(registration));
        };

        if (object->has("Link") && object->has("Links"))
        {
            LOG_ERR_S("Links request for [" << Anonymizer::anonymizeUrl(request.getURI())
                                            << "] carries both Link and Links");
            incomplete = true;
        }
        else if (object->has("Links"))
        {
            const auto array = object->getArray("Links");
            if (!array)
                incomplete = true;
            for (std::size_t i = 0; array && i < array->size(); ++i)
                readLink(JsonUtil::getObject(array, i));
        }
        else if (object->has("Link"))
            readLink(object->getObject("Link"));
    }

    // A request that names no view, no link, a link that cannot be reached, a link on a host
    // that is not allowed, or both Link and Links registers nothing.
    if ((oneTimeToken.empty() && documentAccessToken.empty()) || links.empty() || incomplete)
    {
        LOG_ERR_S("Links request rejected: incomplete body (have Nonce: "
                  << !oneTimeToken.empty() << ", AccessToken: " << !documentAccessToken.empty()
                  << ", links: " << links.size() << ", incomplete: " << incomplete
                  << "): " << Anonymizer::anonymizeUrl(request.getURI()));
        HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, socket,
                                         "missing Nonce or AccessToken, or Links", corsHeader);
        return true;
    }

    const std::string docKey = RequestDetails::getDocKey(wopiSrc);
    std::shared_ptr<DocumentBroker> docBroker;
    {
        std::unique_lock<std::mutex> docBrokersLock(DocBrokersMutex);
        const auto it = DocBrokers.find(docKey);
        if (it != DocBrokers.end())
            docBroker = it->second;
    }

    // A document that is not open has no view, so the token names none, and the answer is the
    // one a wrong token gets.
    if (!docBroker || !docBroker->isAlive())
    {
        LOG_ERR_S("Links request rejected: no live document for docKey [" << docKey
                                                                          << ']');
        HttpHelper::sendErrorAndShutdown(http::StatusCode::Unauthorized, socket, "invalid token",
                                         corsHeader);
        return true;
    }

    docBroker->setupTransfer(
        disposition,
        [docBroker, oneTimeToken = std::move(oneTimeToken),
         documentAccessToken = std::move(documentAccessToken), links = std::move(links),
         corsHeader](const std::shared_ptr<Socket>& moveSocket)
        {
            auto streamSocket = std::static_pointer_cast<StreamSocket>(moveSocket);

            // The remote documents' tokens become private to the views that
            // hold the one-time token or opened the document with the access
            // token. A request that names no view is refused, and a one-time
            // token is consumed on success, once for all the links.
            if (!docBroker->registerRemoteDocumentLinks(oneTimeToken, documentAccessToken, links))
            {
                LOG_ERR_S("Links request for [" << docBroker->getDocKey()
                                                << "] names no view of the document");
                HttpHelper::sendErrorAndShutdown(http::StatusCode::Unauthorized, streamSocket,
                                                 "invalid token", corsHeader);
                return;
            }

            http::Response httpResponse(http::StatusCode::OK);
            httpResponse.setContentLength(0);
            httpResponse.add("Access-Control-Allow-Origin", "*");
            streamSocket->sendAndShutdown(httpResponse);
        });

    return true;
}

namespace
{
bool handleStaticRequest(const Poco::Net::HTTPRequest& request,
                         const std::shared_ptr<StreamSocket>& socket,
                         const std::string& responseString,
                         const std::string& contentType)
{
    assert(socket && "Must have a valid socket");

    LOG_DBG_S("HTTP request: " << request.getURI());

    http::Response httpResponse(http::StatusCode::OK);
    FileServerRequestHandler::hstsHeaders(httpResponse);
    httpResponse.set("Last-Modified", Util::getHttpTimeNow());
    httpResponse.setContentLength(responseString.size());
    httpResponse.set("Content-Type", contentType);
    if( !request.getKeepAlive() )
        httpResponse.setConnectionToken(http::Header::ConnectionToken::Close);
    httpResponse.writeData(socket->getOutBuffer());

    if (request.getMethod() == Poco::Net::HTTPRequest::HTTP_GET)
    {
        socket->send(responseString);
    }

    if (socket->attemptWrites())
        LOG_INF("Sent static response successfully");
    else
        LOG_INF("Sent static response partially");
    return true;
}
}

bool ClientRequestDispatcher::handleSignatureRequest(const Poco::Net::HTTPRequest& request,
                                                     const std::shared_ptr<StreamSocket>& socket)
{
    const std::string responseString = R"html(
<!doctype html>
<html>
    <head>
        <script type="text/javascript">
            document.addEventListener("DOMContentLoaded", function() {
                window.opener.postMessage({
                    sender: 'EIDEASY_SINGLE_METHOD_SIGNATURE',
                    type: 'SUCCESS',
                });
            });
        </script>
    </head>
    <body>
    </body>
</html>
)html";
    const std::string contentType = "text/html";
    return handleStaticRequest(request, socket, responseString, contentType);
}

bool ClientRequestDispatcher::handleRobotsTxtRequest(const Poco::Net::HTTPRequest& request,
                                                     const std::shared_ptr<StreamSocket>& socket)
{
    const std::string responseString = "User-agent: *\nDisallow: /\n";
    const std::string contentType = "text/plain";
    return handleStaticRequest(request, socket, responseString, contentType);
}

bool ClientRequestDispatcher::handleMediaRequest(const Poco::Net::HTTPRequest& request,
                                                 SocketDisposition& disposition,
                                                 const std::shared_ptr<StreamSocket>& socket,
                                                 bool bVTT)
{
    assert(socket && "Must have a valid socket");

    Poco::URI requestUri(request.getURI());
    Poco::URI::QueryParameters params = requestUri.getQueryParameters();
    std::string WOPISrc, serverId, viewId, tag, mime, mediaKey;
    for (const auto& it : params)
    {
        if (it.first == "WOPISrc")
            WOPISrc = it.second;
        else if (it.first == "ServerId")
            serverId = it.second;
        else if (it.first == "ViewId")
            viewId = it.second;
        else if (it.first == "Tag")
            tag = it.second;
        else if (it.first == "MimeType")
            mime = it.second;
        else if (it.first == "MediaKey")
            mediaKey = it.second;
    }

    LOG_DBG_S("Media request for us: [" << serverId << "] with tag [" << tag << "] and viewId ["
                                        << viewId << ']');

    if (serverId != Util::getProcessIdentifier())
    {
        LOG_ERR_S("Cluster configuration error: mis-matching serverid ["
                  << serverId << "] vs. [" << Util::getProcessIdentifier()
                  << "] on media request with tag [" << tag
                  << "] on request to URL: " << request.getURI());

        // Report that this is an incorrect instance.
        HttpHelper::sendErrorAndShutdown(
            http::StatusCode::BadRequest, socket,
            "wrong server (expected: " + Util::getProcessIdentifier() + ", requested: " + serverId +
                "), this is likely an issue with your reverse proxy configuration, See "
                "https://sdk.collaboraonline.com/docs/installation/Proxy_settings.html");
        return true;
    }

    // Verify that the WOPISrc is properly encoded.
    if (!HttpHelper::verifyWOPISrc(request.getURI(), WOPISrc, socket))
    {
        return false;
    }

    const auto docKey = RequestDetails::getDocKey(WOPISrc);
    LOG_TRC_S("Looking up DocBroker with docKey [" << docKey << "] referenced in WOPISrc ["
                                                   << WOPISrc << "] in media request");

    std::shared_ptr<DocumentBroker> docBroker;
    {
        std::unique_lock<std::mutex> docBrokersLock(DocBrokersMutex);
        auto it = DocBrokers.find(docKey);
        if (it == DocBrokers.end())
        {
            LOG_ERR_S("Unknown DocBroker with docKey [" << docKey << "] referenced in WOPISrc ["
                                                        << WOPISrc << "] in media request");

            HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, socket);
            return true;
        }

        docBroker = it->second;
    }

    // If we have a valid docBroker, use it.
    // Note: there is a race here as DocBroker may
    // have already exited its SocketPoll, but we
    // haven't cleaned up the DocBrokers container.
    // Since we don't care about creating a new one,
    // we simply go to the fallback below.
    if (docBroker && docBroker->isAlive())
    {
        // Do things in the right thread.
        LOG_TRC_S("Move media request " << tag << " to docbroker thread");

        docBroker->setupTransfer(
            disposition,
            [docBroker, range = request.get("Range", "none"), tag = std::move(tag),
             mediaKey = std::move(mediaKey), field = std::string(bVTT ? MEDIA_STR : MEDIA_MP4)](
                const std::shared_ptr<Socket>& moveSocket)
            { docBroker->handleMediaRequest(range, moveSocket, tag, mediaKey, field); });
        return false; // async
    }

    LOG_ERR_S("DocBroker with docKey [" << docKey << "] is not alive for media request");
    HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, socket);
    return true;
}

bool ClientRequestDispatcher::handlePostRequest(const RequestDetails& requestDetails,
                                                const Poco::Net::HTTPRequest& request,
                                                std::istream& message,
                                                SocketDisposition& disposition,
                                                const std::shared_ptr<StreamSocket>& socket)
{
    assert(socket && "Must have a valid socket");

    LOG_INF("Post request: [" << Anonymizer::anonymizeUrl(requestDetails.getURI()) << ']');

    if (requestDetails.equals(1, "convert-to") ||
        requestDetails.equals(1, "extract-link-targets") ||
        requestDetails.equals(1, "extract-document-structure") ||
        requestDetails.equals(1, "transform-document-structure") ||
        requestDetails.equals(1, "get-thumbnail"))
    {
        // Validate sender - FIXME: should do this even earlier.
        if (!allowConvertTo(socket->clientAddress(), request, false, nullptr))
        {
            LOG_WRN(
                "Conversion requests not allowed from this address: " << socket->clientAddress());
            HttpHelper::sendErrorAndShutdown(http::StatusCode::Forbidden, socket);
            return true;
        }

        if (refuseConversionWhenBusy(socket))
            return true;

        ConvertToPartHandler handler;
        Poco::Net::HTMLForm form(request, message, handler);

        std::string format = (form.has("format") ? form.get("format") : "");
        // prefer what is in the URI
        if (requestDetails.size() > 2)
            format = requestDetails[2];

        bool hasRequiredParameters = true;
        if (requestDetails.equals(1, "convert-to") && format.empty())
            hasRequiredParameters = false;

        // The format becomes the extension of the output file name.
        if (!format.empty() && !FileUtil::isPlainExtension(format))
            hasRequiredParameters = false;

        const AdditionalFilePaths& fromPaths = handler.getFilenames();
        std::string fromPath;
        auto it = fromPaths.find("data");
        if (it != fromPaths.end())
        {
            fromPath = it->second;
        }
        if (fromPath.empty() && fromPaths.size() == 1)
        {
            // Compatibility: if there is a single stream, then allow any name and assume 'data'.
            it = fromPaths.begin();
            fromPath = it->second;
        }
        LOG_INF("Conversion request for URI [" << fromPath << "] format [" << format << "].");
        if (!fromPath.empty() && hasRequiredParameters)
        {
            Poco::URI uriPublic = RequestDetails::sanitizeLocalPath(fromPath);
            AdditionalFilePocoUris additionalFileUrisPublic;
            for (const auto& key : {"template", "compare"})
            {
                it = fromPaths.find(key);
                if (it == fromPaths.end())
                {
                    continue;
                }

                additionalFileUrisPublic[key] = RequestDetails::sanitizeLocalPath(it->second);
            }
            const std::string docKey = RequestDetails::getDocKey(uriPublic);

            std::string options;
            if (form.has("options"))
            {
                // Allow specifying options as-is, in case only data + format are used.
                options = form.get("options");
            }

            const bool fullSheetPreview = form.has("FullSheetPreview") &&
                                          form.get("FullSheetPreview") == "true" &&
                                          format == "pdf" && ContentType::isSpreadsheet(fromPath);

            const std::string pdfVer = (form.has("PDFVer") ? form.get("PDFVer") : std::string());
            if (!pdfVer.empty())
            {
                if (strcasecmp(pdfVer.c_str(), "PDF/A-1b") &&
                    strcasecmp(pdfVer.c_str(), "PDF/A-2b") &&
                    strcasecmp(pdfVer.c_str(), "PDF/A-3b") &&
                    strcasecmp(pdfVer.c_str(), "PDF/A-4") &&
                    strcasecmp(pdfVer.c_str(), "PDF-1.5") &&
                    strcasecmp(pdfVer.c_str(), "PDF-1.6") &&
                    strcasecmp(pdfVer.c_str(), "PDF-1.7") &&
                    strcasecmp(pdfVer.c_str(), "PDF-2.0"))
                {
                    LOG_ERR("Wrong PDF type: " << pdfVer << ". Conversion aborted.");
                    HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, socket);
                    return true;
                }
            }

            if (form.has("infilterOptions"))
            {
                options += ",infilterOptions=" + form.get("infilterOptions");
            }

            const std::string lang = (form.has("lang") ? form.get("lang") : std::string());
            const std::string target = (form.has("target") ? form.get("target") : std::string());
            const std::string filter = (form.has("filter") ? form.get("filter") : std::string());

            std::string encodedTransformJSON;
            if (form.has("transform"))
            {
                std::string transformJSON = form.get("transform");
                Poco::URI::encode(transformJSON, "", encodedTransformJSON);
            }

            // This lock could become a bottleneck.
            // In that case, we can use a pool and index by publicPath.
            std::unique_lock<std::mutex> docBrokersLock(DocBrokersMutex);

            LOG_DBG("New DocumentBroker for docKey [" << docKey << "].");
            auto docBroker = getConvertToBrokerImplementation(
                requestDetails[1], fromPath, uriPublic, docKey, format, options, lang, target,
                filter, encodedTransformJSON);
            docBroker->setPdfVersion(pdfVer);
            docBroker->setFullSheetPreview(fullSheetPreview);
            handler.takeFiles();

            COOLWSD::cleanupDocBrokers();

            DocBrokers.emplace(docKey, docBroker);
            LOG_TRC("Have " << DocBrokers.size() << " DocBrokers after inserting [" << docKey
                            << "].");

            docBroker->startConversion(disposition, _id, additionalFileUrisPublic);
        }
        else
        {
            LOG_INF("Missing parameters for conversion request.");
            HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, socket);
            return true;
        }
        return false;
    }

    if (requestDetails.equals(2, "insertfile"))
    {
        LOG_INF("Insert file request.");

        ConvertToPartHandler handler;
        Poco::Net::HTMLForm form(request, message, handler);

        // The view uploading is the one whose access_token or access_header the form carries.
        const std::string credential =
            form.get("access_token", form.get("access_header", std::string()));
        if (!credential.empty() && handler.getFilenames().size() == 1)
        {
            // Validate the docKey
            const std::string decodedUri = requestDetails.getDocumentURI();
            const std::string docKey = RequestDetails::getDocKey(decodedUri);

            std::unique_lock<std::mutex> docBrokersLock(DocBrokersMutex);
            auto docBrokerIt = DocBrokers.find(docKey);

            if (docBrokerIt == DocBrokers.end() || !docBrokerIt->second->isAlive())
            {
                throw BadRequestException("DocKey [" + docKey + "] is invalid.");
            }
            std::shared_ptr<DocumentBroker> docBroker = docBrokerIt->second;
            docBrokersLock.unlock();

            const std::string filename = handler.getFilenames().begin()->second;
            handler.takeFiles();

            // Do things in the right thread.
            docBroker->setupTransfer(
                disposition,
                [docBroker, credential, filename](const std::shared_ptr<Socket>& moveSocket)
                { docBroker->handleUploadRequest(moveSocket, credential, filename); });
            return false; // async
        }
    }
    else if (requestDetails.equals(2, "download"))
    {
        LOG_INF("File download request.");
        // TODO: Check that the user in question has access to this file!

        // 1. Validate the dockey
        const std::string decodedUri = requestDetails.getDocumentURI();
        const std::string docKey = RequestDetails::getDocKey(decodedUri);

        std::unique_lock<std::mutex> docBrokersLock(DocBrokersMutex);
        auto docBrokerIt = DocBrokers.find(docKey);
        if (docBrokerIt == DocBrokers.end() || !docBrokerIt->second->isAlive())
        {
            throw BadRequestException("DocKey [" + docKey + "] is invalid.");
        }
        std::shared_ptr<DocumentBroker> docBroker = docBrokerIt->second;
        docBrokersLock.unlock();

        const Poco::URI postRequestUri(request.getURI());
        const Poco::URI::QueryParameters postRequestQueryParams =
            postRequestUri.getQueryParameters();
        bool serveAsAttachment = true;
        const auto attachmentIt =
            std::find_if(postRequestQueryParams.begin(), postRequestQueryParams.end(),
                         [](const std::pair<std::string, std::string>& element)
                         { return element.first == "attachment"; });
        if (attachmentIt != postRequestQueryParams.end())
            serveAsAttachment = attachmentIt->second != "0";

        docBroker->setupTransfer(
            disposition,
            [docBroker, downloadId = requestDetails[3],
             serveAsAttachment](const std::shared_ptr<Socket>& moveSocket)
            { docBroker->handleDownloadRequest(moveSocket, downloadId, serveAsAttachment); });
        return false; // async
    }
    else if (requestDetails.equals(1, "render-search-result"))
    {
        // Validate sender - FIXME: should do this even earlier.
        if (!allowConvertTo(socket->clientAddress(), request, false, nullptr))
        {
            LOG_WRN("Render-search-result requests not allowed from this address: "
                    << socket->clientAddress());
            HttpHelper::sendErrorAndShutdown(http::StatusCode::Forbidden, socket);
            return true;
        }

        if (refuseConversionWhenBusy(socket))
            return true;

        RenderSearchResultPartHandler handler;
        Poco::Net::HTMLForm form(request, message, handler);

        const std::string fromPath = handler.getFilename();

        LOG_INF("Create render-search-result POST command handler");

        if (fromPath.empty())
            return false;

        Poco::URI uriPublic = RequestDetails::sanitizeLocalPath(fromPath);
        const std::string docKey = RequestDetails::getDocKey(uriPublic);

        // This lock could become a bottleneck.
        // In that case, we can use a pool and index by publicPath.
        std::unique_lock<std::mutex> docBrokersLock(DocBrokersMutex);

        LOG_DBG("New DocumentBroker for docKey [" << docKey << "].");
        auto docBroker = std::make_shared<RenderSearchResultBroker>(
            fromPath, uriPublic, docKey, handler.getSearchResultContent());
        handler.takeFile();

        COOLWSD::cleanupDocBrokers();

        DocBrokers.emplace(docKey, docBroker);
        LOG_TRC("Have " << DocBrokers.size() << " DocBrokers after inserting [" << docKey << "].");

        if (!docBroker->executeCommand(disposition, _id))
        {
            LOG_WRN("Failed to create Client Session with id [" << _id << "] on docKey [" << docKey
                                                                << "].");
            COOLWSD::cleanupDocBrokers();
        }

        return false;
    }

    throw BadRequestException("Invalid or unknown request.");
}

bool ClientRequestDispatcher::handleClientProxyRequest(const Poco::Net::HTTPRequest&,
                                                       const RequestDetails& requestDetails,
                                                       std::istream&,
                                                       SocketDisposition& disposition)
{
    // cf. RequestVettingStation::handleRequest ...
    const std::string url = requestDetails.getDocumentURI();

    LOG_INF("URL [" << Anonymizer::anonymizeUrl(url) << "] for Proxy request.");
    auto uriPublic = RequestDetails::sanitizeURI(url);
    const auto docKey = RequestDetails::getDocKey(uriPublic);
    if (Anonymizer::enabled())
    {
        const std::string fileId = Uri::getFilenameFromURL(Uri::decode(docKey));
        Anonymizer::mapAnonymized(fileId,
                                  fileId); // Identity mapping, since fileId is already obfuscated
    }

    LOG_INF("Starting Proxy request handler for session ["
            << _id << "] on url [" << Anonymizer::anonymizeUrl(url) << "].");

    // Check if readonly session is required.
    const bool isReadOnly = Uri::hasReadonlyPermission(uriPublic.toString());

    LOG_INF("URL [" << Anonymizer::anonymizeUrl(url) << "] is "
                    << (isReadOnly ? "readonly" : "writable") << '.');

    // Request a kit process for this doc.
    std::pair<std::shared_ptr<DocumentBroker>, std::string> pair
        = findOrCreateDocBroker(DocumentBroker::ChildType::Interactive, url, docKey, /*TODO*/ "",
                              _id, uriPublic, /*mobileAppDocId=*/0);
    auto docBroker = pair.first;

    if (!docBroker)
    {
        const auto& errorMsg = pair.second;
        LOG_ERR("Failed to find document [" << docKey << "]: " << errorMsg);
        // badness occurred:
        auto streamSocket = std::static_pointer_cast<StreamSocket>(disposition.getSocket());
        HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, streamSocket);
        // FIXME: send docunloading & re-try on client ?
        return true;
    }

    // need to move into the DocumentBroker context before doing session lookup / creation etc.
    docBroker->setupTransfer(
        disposition,
        [docBroker, id = _id, uriPublic = std::move(uriPublic), isReadOnly,
         requestDetails](const std::shared_ptr<Socket>& moveSocket)
        {
            // Now inside the document broker thread ...
            LOG_TRC_S("In the docbroker thread for " << docBroker->getDocKey());

            const int fd = moveSocket->getFD();
            auto streamSocket = std::static_pointer_cast<StreamSocket>(moveSocket);
            try
            {
                docBroker->handleProxyRequest(id, uriPublic, isReadOnly, requestDetails,
                                              streamSocket);
                return;
            }
            catch (const UnauthorizedRequestException& exc)
            {
                LOG_ERR_S("Unauthorized Request while starting session on "
                          << docBroker->getDocKey() << " for socket #" << fd
                          << ". Terminating connection. Error: " << exc.what());
            }
            catch (const StorageConnectionException& exc)
            {
                LOG_ERR_S("Storage error while starting session on "
                          << docBroker->getDocKey() << " for socket #" << fd
                          << ". Terminating connection. Error: " << exc.what());
            }
            catch (const std::exception& exc)
            {
                LOG_ERR_S("Error while starting session on "
                          << docBroker->getDocKey() << " for socket #" << fd
                          << ". Terminating connection. Error: " << exc.what());
            }
            // badness occurred:
            HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, streamSocket);
        });
    return false; // async
}
#endif

bool ClientRequestDispatcher::handleClientWsUpgrade(const Poco::Net::HTTPRequest& request,
                                                    const RequestDetails& requestDetails,
                                                    SocketDisposition& disposition,
                                                    const std::shared_ptr<StreamSocket>& socket,
                                                    unsigned mobileAppDocId,
                                                    const std::string& originalDocUrl)
{
    const std::string url = requestDetails.getDocumentURI();
    assert(socket && "Must have a valid socket");

    // must be trace for anonymization
    LOG_TRC("Client WS request: " << requestDetails.getURI() << ", url: " << url << ", socket #"
                                  << socket->getFD());

    // First Upgrade.
    const bool allowed = allowedOrigin(request, requestDetails);
    if (!allowed)
    {
        LOG_ERR("Rejecting WebSocket upgrade due to disallowed origin for request: " << request);
        HttpHelper::sendErrorAndShutdown(http::StatusCode::Forbidden, socket);
        return true; // Handled.
    }

    auto ws = std::make_shared<WebSocketHandler>(socket, request, allowed);

    ws->closeOnPongTimeout();

    // Response to clients beyond this point is done via WebSocket.
    try
    {
        if (COOLWSD::NumConnections >= COOLWSD::MaxConnections)
        {
            LOG_INF("Limit on maximum number of connections of " << COOLWSD::MaxConnections
                                                                 << " reached.");
            if constexpr (ConfigUtil::isSupportKeyEnabled())
            {
#if ENABLE_SUPPORT_KEY
                shutdownLimitReached(ws);
#endif
                return true;
            }
        }

        const std::string requestKey = requestDetails.getRequestKey();
        if (!requestKey.empty())
        {
            auto it = RequestVettingStations.find(requestKey);
            if (it != RequestVettingStations.end())
            {
                LOG_TRC("Found RVS under key: " << requestKey);
                _rvs = it->second;
                RequestVettingStations.erase(it);
            }
        }

        if (!_rvs)
        {
            LOG_TRC("Creating RVS for key: " << requestKey);
            _rvs = std::make_shared<RequestVettingStation>(COOLWSD::getWebServerPoll(),
                                                           requestDetails);
        }

        // Indicate to the client that document broker is searching.
        static constexpr std::string_view status = R"(progress: { "id":"find" })";
        LOG_TRC("Sending to Client [" << status << ']');
        ws->sendTextMessage(status);

        // We have the client's WS and we either got the proactive CheckFileInfo
        // results, which we can use, or we need to issue a new async CheckFileInfo.
        _rvs->handleRequest(_id, requestDetails, ws, socket, mobileAppDocId, originalDocUrl,
                            disposition);
        return false; // async keep alive
    }
    catch (const std::exception& exc)
    {
        LOG_ERR("Error while handling Client WS Request: " << exc.what());
        static constexpr std::string_view msg = "error: cmd=internal kind=load";
        ws->sendTextMessage(msg);
        ws->shutdown(WebSocketHandler::StatusCodes::ENDPOINT_GOING_AWAY, msg);
        socket->ignoreInput();
        return true;
    }
}

/// Lookup cached file content.
const std::string& ClientRequestDispatcher::getFileContent(const std::string& filename)
{
    const auto it = StaticFileContentCache.find(filename);
    if (it == StaticFileContentCache.end())
    {
        throw Poco::FileAccessDeniedException("Invalid or forbidden file path: [" + filename + ']');
    }

    return it->second;
}

#if !MOBILEAPP
namespace
{
/// Adds an app with view and edit actions for the extensions that only the file plugin opens, and
/// that the discovery in docXML does not have yet.
void addFilePluginApp(Poco::XML::Document& docXML)
{
    const std::vector<std::string> extensions = FilePlugin::documentExtensions();
    if (extensions.empty())
        return;

    std::set<std::string> known;
    Poco::AutoPtr<Poco::XML::NodeList> actions = docXML.getElementsByTagName("action");
    for (unsigned long i = 0; i < actions->length(); ++i)
        known.insert(static_cast<Poco::XML::Element*>(actions->item(i))->getAttribute("ext"));

    Poco::AutoPtr<Poco::XML::Element> app = docXML.createElement("app");
    app->setAttribute("name", "file-plugin");
    app->setAttribute("favIconUrl", "images/x-office-document.svg");
    for (const std::string& extension : extensions)
    {
        if (!known.insert(extension).second)
        {
            LOG_WRN("Discovery lists the file plugin's extension [" << extension << "] already");
            continue;
        }

        Poco::AutoPtr<Poco::XML::Element> edit = docXML.createElement("action");
        edit->setAttribute("name", "edit");
        edit->setAttribute("default", "true");
        edit->setAttribute("ext", extension);
        app->appendChild(edit);

        Poco::AutoPtr<Poco::XML::Element> view = docXML.createElement("action");
        view->setAttribute("name", "view");
        view->setAttribute("ext", extension);
        app->appendChild(view);
    }

    Poco::AutoPtr<Poco::XML::NodeList> zones = docXML.getElementsByTagName("net-zone");
    if (app->hasChildNodes() && zones->length() > 0)
        zones->item(0)->appendChild(app);
}
} // namespace
#endif // !MOBILEAPP

/// Process the discovery.xml file and return as string.
std::string ClientRequestDispatcher::getDiscoveryXML()
{
#if MOBILEAPP
    // not needed for mobile
    return std::string();
#else
    std::string discoveryPath = Poco::Path(Util::getApplicationPath(), "discovery.xml").toString();
    if (!Poco::File(discoveryPath).exists())
    {
        // http://server/hosting/discovery.xml
        discoveryPath = COOLWSD::FileServerRoot + "/discovery.xml";
    }

    const std::string action = "action";
    const std::string favIconUrl = "favIconUrl";
    const std::string urlsrc = "urlsrc";

    const std::string rootUriValue = "%SRV_URI%";
    const std::string uriBaseValue = rootUriValue + "/browser/" + Util::getCoolVersionHash() + '/';
    const std::string uriValue = uriBaseValue
        + (COOLWSD::WASMEnabled ? "wasm/" : "")
        + "cool.html?";
    const std::string viewUriValue = uriValue + "permission=readonly&";
    const std::string previewUriValue = uriBaseValue
        + (COOLWSD::WASMEnabled ? "wasm/" : "")
        + "cool-preview.html?";

    LOG_DBG_S("Processing discovery.xml from " << discoveryPath);
    Poco::XML::InputSource inputSrc(discoveryPath);
    Poco::XML::DOMParser parser;
    Poco::AutoPtr<Poco::XML::Document> docXML = parser.parse(&inputSrc);
    addFilePluginApp(*docXML);
    Poco::AutoPtr<Poco::XML::NodeList> listNodes = docXML->getElementsByTagName(action);

    for (unsigned long it = 0; it < listNodes->length(); ++it)
    {
        Poco::XML::Element* elem = static_cast<Poco::XML::Element*>(listNodes->item(it));
        Poco::XML::Element* parent =
            elem->parentNode() ? static_cast<Poco::XML::Element*>(elem->parentNode()) : nullptr;
        if (parent && parent->getAttribute("name") == "Capabilities")
        {
            elem->setAttribute(urlsrc, rootUriValue + CAPABILITIES_END_POINT);
        }
        else if (parent && parent->getAttribute("name") == "Settings")
        {
            elem->setAttribute(urlsrc, uriBaseValue + SETTING_IFRAME_END_POINT);
        }
        else
        {
            if (elem->getAttribute("name") == "interactivepreview") {
                elem->setAttribute(urlsrc, previewUriValue);
            } else if (elem->getAttribute("name") == "view") {
                elem->setAttribute(urlsrc, viewUriValue);
            } else {
                elem->setAttribute(urlsrc, uriValue);
            }
        }

        // Set the View extensions cache as well.
        if (elem->getAttribute("name") == "edit")
        {
            const std::string ext = elem->getAttribute("ext");
            if (COOLWSD::EditFileExtensions.insert(ext).second) // Skip duplicates.
                LOG_DBG_S("Enabling editing of [" << ext << "] extension files");
        }
        else if (elem->getAttribute("name") == "view_comment")
        {
            // We don't seem to treat this list differently.
            // The assumption seems to be that if a file is not editable,
            // then it's view-only. And if it's view-only, it supports comments.
        }
    }

    // turn "images/img.svg" into "http://server.tld/browser/12345abcd/images/img.svg"
    listNodes = docXML->getElementsByTagName("app");
    for (unsigned long it = 0; it < listNodes->length(); ++it)
    {
        Poco::XML::Element* elem = static_cast<Poco::XML::Element*>(listNodes->item(it));

        if (elem->hasAttribute(favIconUrl))
        {
            elem->setAttribute(favIconUrl, uriBaseValue + elem->getAttribute(favIconUrl));
        }
    }

    const auto& proofAttribs = GetProofKeyAttributes();
    if (!proofAttribs.empty())
    {
        // Add proof-key element to wopi-discovery root
        Poco::AutoPtr<Poco::XML::Element> keyElem = docXML->createElement("proof-key");
        for (const auto& attrib : proofAttribs)
            keyElem->setAttribute(attrib.first, attrib.second);
        docXML->documentElement()->appendChild(keyElem);
    }

    std::ostringstream ostrXML;
    Poco::XML::DOMWriter writer;
    writer.writeNode(ostrXML, docXML);
    return ostrXML.str();
#endif
}

void ClientRequestDispatcher::DropRequestVettingStations(const std::string& docKey)
{
    const std::size_t dropped = std::erase_if(RequestVettingStations, [&docKey](const auto& pair)
                                              { return pair.second->docKey() == docKey; });
    if (dropped)
        LOG_DBG_S("Dropped " << dropped << " RequestVettingStations of a document");
}

void ClientRequestDispatcher::CleanupRequestVettingStations()
{
    if (RequestVettingStations.size() >= NextRvsCleanupSize)
    {
        LOG_DBG("Cleaning up RequestVettingStations ("
                << RequestVettingStations.size()
                << ") with NextRvsCleanupSize: " << NextRvsCleanupSize);

        const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
        std::erase_if(RequestVettingStations,
                      [now](const auto& pair) { return pair.second->aged(RvsMaxAge, now); });

        // Clean up next when we grow by 10%.
        NextRvsCleanupSize =
            std::min(RvsHighWatermark - 1,
                     std::max(RvsLowWatermark + 1,
                              static_cast<std::size_t>(RequestVettingStations.size() * 1.1)));

        LOG_DBG("Cleaned up RequestVettingStations ("
                << RequestVettingStations.size()
                << ") with NextRvsCleanupSize: " << NextRvsCleanupSize);
    }
}

#if !MOBILEAPP

std::string getCapabilitiesJson(bool convertToAvailable)
{
    // Can the convert-to be used?
    Poco::JSON::Object::Ptr convert_to = new Poco::JSON::Object;
    Poco::Dynamic::Var available(convertToAvailable);
    convert_to->set("available", available);
    if (available)
        convert_to->set("endpoint", "/cool/convert-to");

    Poco::JSON::Object::Ptr capabilities = new Poco::JSON::Object;
    capabilities->set("convert-to", convert_to);

    // Supports the TemplateSaveAs in CheckFileInfo?
    // TemplateSaveAs is broken by design, disable it everywhere (and
    // remove at some stage too)
    capabilities->set("hasTemplateSaveAs", false);

    // Supports the TemplateSource in CheckFileInfo?
    capabilities->set("hasTemplateSource", true);

    // Supports the ThumbnailSizes in CheckFileInfo?
    capabilities->set("hasThumbnailSizes", true);

    // Hint to encourage use on mobile devices
    capabilities->set("hasMobileSupport", true);

    // Set the product name
    capabilities->set("productName", ConfigUtil::getString("product_name", APP_NAME));

    // Set the Server ID
    capabilities->set("serverId", Util::getProcessIdentifier());

    // Set the product version
    capabilities->set("productVersion", Util::getCoolVersion());

    // Set the product version hash
    capabilities->set("productVersionHash", Util::getCoolVersionHash());

    // Set the kit version and its hash
    const std::shared_ptr<const COOLWSD::KitVersion> kitVersion = COOLWSD::getKitVersion();
    capabilities->set("productKitVersion", kitVersion->number);
    capabilities->set("productKitVersionHash", kitVersion->hash);

    // Set that this is a proxy.php-enabled instance
    capabilities->set("hasProxyPrefix", COOLWSD::IsProxyPrefixEnabled);

    // Set if this instance supports Setting Iframe
    capabilities->set("hasSettingIframeSupport", true);

    // Set if this instance supports Zotero
    capabilities->set("hasZoteroSupport", ConfigUtil::getBool("zotero.enable", true));

    // Set if this instance supports WASM.
    capabilities->set("hasWASMSupport",
                      COOLWSD::WASMEnabled);

    // Set if this instance lets clients load documents through /cool/collab:
    capabilities->set("hasClientDocumentLoadingSupport", COOLWSD::ClientDocumentLoadingEnabled);

    // Set if this instance supports document signing.
    capabilities->set("hasDocumentSigningSupport",
                      ConfigUtil::getBool("document_signing.enable", true));

    // Advertise wopiAccessCheck endpoint availability
    capabilities->set("hasWopiAccessCheck", true);

    // Set if this instance supports importing slides from another presentation.
    // That builds on the live links between documents, so it follows the same
    // remote_links switch in the configuration.
    capabilities->set("hasSlideImportSupport", RemoteDocumentBroker::isEnabled());

    // Set if this instance answers /cool/preview with the slides of a presentation. The
    // endpoint serves the slide import, so it follows the same switch.
    capabilities->set("hasPreviewEndpoint", RemoteDocumentBroker::isEnabled());

    const std::string serverName = ConfigUtil::getString("indirection_endpoint.server_name", "");
    if (const char* podName = std::getenv("POD_NAME"))
        capabilities->set("podName", podName);
    else if (!serverName.empty())
        capabilities->set("podName", serverName);

    std::ostringstream ostrJSON;
    capabilities->stringify(ostrJSON);
    return ostrJSON.str();
}

namespace
{

/// Send the /hosting/capabilities JSON to socket
void sendCapabilities(bool convertToAvailable, bool closeConnection,
                      const std::weak_ptr<StreamSocket>& socketWeak)
{
    std::shared_ptr<StreamSocket> socket = socketWeak.lock();
    if (!socket)
    {
        LOG_ERR("Invalid socket while sending capabilities");
        return;
    }

    http::Response httpResponse(http::StatusCode::OK);
    FileServerRequestHandler::hstsHeaders(httpResponse);
    httpResponse.set("Last-Modified", Util::getHttpTimeNow());
    httpResponse.setBody(getCapabilitiesJson(convertToAvailable), "application/json");
    httpResponse.set("X-Content-Type-Options", "nosniff");
    // Prevent caching proxies from serving stale capabilities
    httpResponse.set("Cache-Control", "no-cache");
    if( closeConnection )
        socket->sendAndShutdown(httpResponse);
    else
        socket->send(httpResponse);
    LOG_INF("Sent capabilities.json successfully.");
}

} // namespace

bool ClientRequestDispatcher::handleCapabilitiesRequest(const Poco::Net::HTTPRequest& request,
                                                        const std::shared_ptr<StreamSocket>& socket)
{
    assert(socket && "Must have a valid socket");

    LOG_DBG("Wopi capabilities request: " << request.getURI());
    const bool closeConnection = !request.getKeepAlive();
    std::weak_ptr<StreamSocket> socketWeak(socket);

    AsyncFn convertToAllowedCb = [socketWeak, closeConnection](bool allowedConvert)
    {
        COOLWSD::getWebServerPoll()->addCallback(
            [socketWeak, allowedConvert, closeConnection]()
            { sendCapabilities(allowedConvert, closeConnection, socketWeak); });
    };

    allowConvertTo(socket->clientAddress(), request, true, std::move(convertToAllowedCb));
    return false;
}

#endif // !MOBILEAPP

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
