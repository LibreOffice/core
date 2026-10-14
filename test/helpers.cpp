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

#include <config.h>

#include <test/helpers.hpp>

#include <common/JsonUtil.hpp>

#include <zstd.h>

#include <thread>

namespace helpers
{

namespace
{
/// Class to delete files when the process ends.
class FileDeleter
{
    std::vector<std::string> _filesToDelete;
    std::mutex _lock;
public:
    FileDeleter() {}
    ~FileDeleter()
    {
        std::unique_lock<std::mutex> guard(_lock);
        for (const std::string& file: _filesToDelete)
            std::filesystem::remove(file);
    }

    void registerForDeletion(const std::string& file)
    {
        std::unique_lock<std::mutex> guard(_lock);
        _filesToDelete.push_back(file);
    }
};
}

void MultipartFormBody::addFile(const std::string& name, const std::string& filePath,
                                const std::string& contentType)
{
    std::ifstream ifs(filePath, std::ios::binary);
    std::string content((std::istreambuf_iterator<char>(ifs)),
                        std::istreambuf_iterator<char>());
    std::string filename = filePath;
    const auto pos = filePath.find_last_of('/');
    if (pos != std::string::npos)
        filename = filePath.substr(pos + 1);
    _parts.emplace_back(Part{ name, std::move(content), std::move(filename), contentType });
}

void MultipartFormBody::applyTo(http::Request& request) const
{
    std::string body;
    for (const auto& part : _parts)
    {
        body += "--" + _boundary + "\r\n";
        if (part.filename.empty())
        {
            body += "Content-Disposition: form-data; name=\"" + part.name + "\"\r\n";
        }
        else
        {
            body += "Content-Disposition: form-data; name=\"" + part.name +
                    "\"; filename=\"" + part.filename + "\"\r\n";
            if (!part.contentType.empty())
                body += "Content-Type: " + part.contentType + "\r\n";
        }
        body += "\r\n";
        body += part.value;
        body += "\r\n";
    }
    body += "--" + _boundary + "--\r\n";

    request.setBody(std::move(body), "multipart/form-data; boundary=" + _boundary);
}

bool waitForFlag(const std::atomic<bool>& flag, std::chrono::milliseconds timeout)
{
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (!flag && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    return flag;
}

std::vector<char> genRandomData(const size_t size)
{
    std::vector<char> v(size);
    v.resize(size);
    char* data = v.data();
    for (size_t i = 0; i < size; ++i)
    {
        data[i] = static_cast<char>(Util::rng::getNext());
    }

    return v;
}

std::string genRandomString(const size_t size)
{
    std::string text;
    text.reserve(size);
    while (text.size() < size)
    {
        // Sensible characters only, avoiding 0x7f DEL
        const char c = static_cast<char>('!' + Util::rng::getNext() % 94);

        // remove markdown-indicators for now
        switch (c)
        {
            // headings
            case '#':
            // ordered list
            case '.':
            // unordered list
            case '-':
            case '*':
            // links
            case '[':
            case ']':
            // code
            case '`':
            // italic
            // bold
            case '_':
            // strikethrough
            case '~':
            // block quote
            case '>':
            // table
            case '|':
                break;
            default:
                text += c;
        }
    }

    return text;
}

std::vector<char> readDataFromFile(const std::string& filename)
{
    std::ifstream ifs(Poco::Path(TDOC, filename).toString(), std::ios::binary);

    // Apparently std::ios::binary is not good
    // enough to stop eating new-line chars!
    ifs.unsetf(std::ios::skipws);

    std::istream_iterator<char> start(ifs);
    std::istream_iterator<char> end;
    return std::vector<char>(start, end);
}

std::string readFileAsString(const std::string& filename)
{
    const std::vector<char> data = readDataFromFile(filename);
    return std::string(data.data(), data.size());
}

std::pair<int, int> getPngSize(std::string_view png, std::string_view testname)
{
    // The eight signature bytes, then the IHDR chunk with the width and the height as
    // big-endian integers at offsets 16 and 20.
    LOK_ASSERT_MESSAGE("Not a PNG image",
                       png.size() >= 24 && png.substr(0, 8) == "\x89PNG\r\n\x1a\n");
    const auto readInt = [png](std::size_t offset)
    {
        int value = 0;
        for (std::size_t i = 0; i < 4; ++i)
            value = (value << 8) | static_cast<unsigned char>(png[offset + i]);
        return value;
    };

    return { readInt(16), readInt(20) };
}

void assertThumbnailShape(std::string_view png, int boxWidth, int boxHeight, ThumbnailShape shape,
                          std::string_view testname)
{
    const auto [width, height] = getPngSize(png, testname);
    TST_LOG("The thumbnail for the " << boxWidth << 'x' << boxHeight << " box is " << width << 'x'
                                     << height);

    // The image fits in the box and fills it along at least one side.
    LOK_ASSERT(width >= 1 && width <= boxWidth);
    LOK_ASSERT(height >= 1 && height <= boxHeight);
    LOK_ASSERT(width == boxWidth || height == boxHeight);

    switch (shape)
    {
        case ThumbnailShape::Portrait:
            LOK_ASSERT(width < height);
            break;
        case ThumbnailShape::Landscape:
            LOK_ASSERT(width > height);
            break;
        case ThumbnailShape::Filled:
            LOK_ASSERT_EQUAL(boxWidth, width);
            LOK_ASSERT_EQUAL(boxHeight, height);
            break;
    }
}

std::vector<char> readDataFromFile(std::unique_ptr<std::fstream>& file)
{
    file->seekg(0, std::ios_base::end);
    const std::streamsize size = file->tellg();

    std::vector<char> v;
    v.resize(size);

    file->seekg(0, std::ios_base::beg);
    file->read(v.data(), size);

    return v;
}

std::string getTempFileCopyPath(const std::string& srcDir, const std::string& srcFilename,
                                const std::string& dstFilenamePrefix)
{
    const std::string srcPath = srcDir + '/' + srcFilename;
    std::string dstPath;

    bool retry;
    do {
        std::string dstFilename = dstFilenamePrefix + HexUtil::encodeId(Util::rng::getNext()) + '_' + srcFilename;

        retry = false;
        dstPath = std::filesystem::temp_directory_path() / dstFilename;
        try {
            std::filesystem::copy(srcPath, dstPath);
        }
        catch (const std::filesystem::filesystem_error& ex)
        {
            if (ex.code() == std::errc::file_exists)
            {
                LOG_DBG("Failed to copy temp file and will retry: " << ex.what());
                retry = true;
                continue;
            }

            LOG_SYS("ERROR: " << ex.what());

            // Permanent failure.
            if (ex.code() == std::errc::no_such_file_or_directory ||
                ex.code() == std::errc::filename_too_long ||
                ex.code() == std::errc::invalid_argument)
            {
                throw;
            }
        }
        catch (const std::exception& ex)
        {
            LOG_SYS("ERROR: unexpected conflict creating file: " << ex.what());
            retry = true;
        }
    } while (retry);

    static FileDeleter fileDeleter;
    fileDeleter.registerForDeletion(dstPath);

    return dstPath;
}

std::string getTempFileCopyPath(const std::string& srcDir, const std::string& srcFilename)
{
    return getTempFileCopyPath(srcDir, srcFilename, std::string());
}

void getDocumentPathAndURL(const std::string& docFilename, std::string& documentPath,
                           std::string& documentURL, std::string prefix)
{
    const std::string testname = prefix;

    std::replace(prefix.begin(), prefix.end(), ' ', '_');
    documentPath = getTempFileCopyPath(TDOC, docFilename, prefix);
    std::string encodedUri;
    Poco::URI::encode("file://" + Poco::Path(documentPath).makeAbsolute().toString(), ":/?",
                      encodedUri);
    documentURL = "cool/" + encodedUri + "/ws";
    TST_LOG("Test file: " << documentPath);
}

void sendTextFrame(COOLWebSocket& socket, const std::string_view string,
                   const std::string_view testname)
{
    TST_LOG("Sending " << string.size()
                       << " bytes: " << COOLProtocol::getAbbreviatedMessage(string));
    socket.sendFrame(string.data(), string.size());
}

void sendTextFrame(const std::shared_ptr<COOLWebSocket>& socket, const std::string_view string,
                   const std::string_view testname)
{
    sendTextFrame(*socket, string, testname);
}

void sendTextFrame(const std::shared_ptr<http::WebSocketSession>& ws, const std::string_view string,
                   const std::string_view testname)
{
    TST_LOG("Sending " << string.size()
                       << " bytes: " << COOLProtocol::getAbbreviatedMessage(string));
    ws->sendMessage(string);
}

std::unique_ptr<Poco::Net::HTTPClientSession> createSession(const Poco::URI& uri)
{
#if ENABLE_SSL
    if (uri.getScheme() == "https" || uri.getScheme() == "wss")
        return std::make_unique<Poco::Net::HTTPSClientSession>(uri.getHost(), uri.getPort());
#endif

    return std::make_unique<Poco::Net::HTTPClientSession>(uri.getHost(), uri.getPort());
}

std::shared_ptr<const http::Response> httpGet(const std::string& uri)
{
    LOG_INF("httpGet: " << uri);
    auto httpSession = http::Session::create(uri);
    if (!httpSession)
    {
        LOG_ERR("Failed to create http::Session for [" << uri << "]");
        return nullptr;
    }

    const std::string path(net::parseUrl(uri));
    return httpSession->syncRequest(http::Request(path.empty() ? "/" : path));
}

std::shared_ptr<const http::Response> httpGetRetry(const std::string& uri, int retry,
                                                   std::chrono::milliseconds delayMs)
{
    for (int attempt = 1; attempt <= retry; ++attempt)
    {
        try
        {
            LOG_INF("httpGet #" << attempt << ": " << uri);
            auto res = httpGet(uri);
            if (!res || res->statusCode() == http::StatusCode::None)
            {
                throw std::runtime_error("Server unavailable");
            }

            return res;
        }
        catch (const std::exception& ex)
        {
            LOG_ERR("httpGet #" << attempt << " failed for [" << uri << "]: " << ex.what());
            if (attempt == retry)
                throw;

            std::this_thread::sleep_for(delayMs);
        }
    }

    return nullptr;
}

bool haveSsl()
{
#if ENABLE_SSL
    return ssl::Manager::isClientContextInitialized();
#else
    return false;
#endif
}

std::string const& getTestServerURI(const std::string& proto)
{
    static std::string serverURI(
        proto + ((haveSsl() && ConfigUtil::isSslEnabled()) ? "s://127.0.0.1:" : "://127.0.0.1:") +
        std::to_string(ClientPortNumber));

    return serverURI;
}

std::vector<char> getResponseMessage(COOLWebSocket& ws, const std::string_view prefix,
                                     const std::string_view testname,
                                     const std::chrono::milliseconds timeoutMs)
{
    try
    {
        int flags = 0;
        std::vector<char> response;

        auto endTime = std::chrono::steady_clock::now() + timeoutMs;

        ws.setReceiveTimeout(0);
        do
        {
            auto now = std::chrono::steady_clock::now();
            if (now > endTime) // timedout
            {
                TST_LOG("Timeout waiting for [" << prefix << "] after " << timeoutMs);
                break;
            }
            long waitTimeUs = std::chrono::duration_cast<std::chrono::microseconds>(endTime - now).count();
            if (ws.poll(Poco::Timespan(waitTimeUs), Poco::Net::Socket::SELECT_READ))
            {
                response.resize(READ_BUFFER_SIZE * 8);
                const int bytes = ws.receiveFrame(response.data(), response.size(), flags, testname);
                response.resize(std::max(bytes, 0));
                const auto message = COOLProtocol::getFirstLine(response);
                if (bytes > 0 && (flags & Poco::Net::WebSocket::FRAME_OP_BITMASK) != Poco::Net::WebSocket::FRAME_OP_CLOSE)
                {
                    if (COOLProtocol::matchPrefix(prefix, message))
                    {
                        TST_LOG('[' << prefix << "] Matched "
                                    << COOLWebSocket::getAbbreviatedFrameDump(response.data(),
                                                                              bytes, flags));
                        return response;
                    }
                }
                else
                {
                    response.resize(0);
                }

                if (bytes <= 0)
                {
                    // Try again, timeout will be handled above.
                    continue;
                }

                if ((flags & Poco::Net::WebSocket::FRAME_OP_BITMASK) != Poco::Net::WebSocket::FRAME_OP_CLOSE)
                {
                    // Don't ignore errors.
                    if (COOLProtocol::matchPrefix("error:", message))
                    {
                        throw std::runtime_error(message);
                    }

                    TST_LOG('[' << prefix << "] Ignored "
                                << COOLWebSocket::getAbbreviatedFrameDump(response.data(), bytes,
                                                                          flags));
                }
            }
        }
        while ((flags & Poco::Net::WebSocket::FRAME_OP_BITMASK) != Poco::Net::WebSocket::FRAME_OP_CLOSE);
    }
    catch (const Poco::Net::WebSocketException& exc)
    {
        TST_LOG('[' << prefix << "] ERROR in helpers::getResponseMessage: " << exc.message());
    }

    return std::vector<char>();
}

std::vector<char> getResponseMessage(const std::shared_ptr<http::WebSocketSession>& ws,
                                     const std::string_view prefix, const std::string_view testname,
                                     const std::chrono::milliseconds timeoutMs)
{
    return ws->waitForMessage(prefix, timeoutMs, testname);
}

std::shared_ptr<TileDesc> getResponseDesc(const std::shared_ptr<http::WebSocketSession>& ws,
                                          const std::string_view prefix,
                                          const std::string_view testname,
                                          const std::chrono::milliseconds timeoutMs)
{
    std::vector<char> tile = getResponseMessage(ws, prefix, testname, timeoutMs);

    if (tile.empty())
        return std::shared_ptr<TileDesc>();

    return std::make_shared<TileDesc>(
        TileDesc::parse(StringVector::tokenize(tile.data(), tile.size())));
}

std::string getResponseString(const std::shared_ptr<http::WebSocketSession>& ws,
                              const std::string_view prefix, const std::string_view testname,
                              const std::chrono::milliseconds timeoutMs)
{
    const std::vector<char> response = ws->waitForMessage(prefix, timeoutMs, testname);

    return std::string(response.data(), response.size());
}

std::string getResponseStringAny(const std::shared_ptr<http::WebSocketSession>& ws,
                                 const std::vector<std::string_view>& prefixes,
                                 const std::string_view testname,
                                 const std::chrono::milliseconds timeoutMs)
{
    const std::vector<char> response = ws->waitForMessageAny(prefixes, timeoutMs, testname);

    return std::string(response.data(), response.size());
}

std::vector<std::string> getAllResponsesTimed(const std::shared_ptr<http::WebSocketSession>& ws,
                                              const std::string_view prefix,
                                              const std::string_view testname,
                                              const std::chrono::milliseconds timeoutMs)
{
    std::vector<std::string> responses;

    auto endTime = std::chrono::steady_clock::now() + timeoutMs;
    std::chrono::steady_clock::time_point now;
    while ((now = std::chrono::steady_clock::now()) < endTime)
    {
        auto response = helpers::getResponseString(ws, prefix, testname,
                                                   std::chrono::duration_cast<std::chrono::milliseconds>(endTime - now));
        if (response.length() > 0)
            responses.push_back(response);
    }

    return responses;
}

std::string assertResponseString(const std::shared_ptr<http::WebSocketSession>& ws,
                                 const std::string_view prefix, const std::string_view testname,
                                 const std::chrono::milliseconds timeoutMs)
{
    auto res = getResponseString(ws, prefix, testname, timeoutMs);
    LOK_ASSERT_EQUAL_STR(prefix, res.substr(0, prefix.length()));
    return res;
}

int countMessages(const std::shared_ptr<http::WebSocketSession>& ws, const std::string_view prefix,
                  const std::string_view testname, const std::chrono::milliseconds timeoutMs)
{
    int count = 0;
    while (!getResponseMessage(ws, prefix, testname, timeoutMs).empty())
        ++count;

    return count;
}

Poco::JSON::Object::Ptr parseJsonReply(const std::string& reply, const std::string& prefix)
{
    if (reply.empty())
        throw Poco::JSON::JSONException("did not receive a " + prefix + " reply as expected");

    Poco::JSON::Parser parser;
    return parser.parse(reply.substr(prefix.size() + 1)).extract<Poco::JSON::Object::Ptr>();
}

Poco::JSON::Object::Ptr readVectorThumbnail(const std::string_view frame)
{
    const unsigned long long size = ZSTD_getFrameContentSize(frame.data(), frame.size());
    if (size == ZSTD_CONTENTSIZE_ERROR || size == ZSTD_CONTENTSIZE_UNKNOWN)
        return nullptr;

    std::string json(size, '\0');
    const std::size_t written =
        ZSTD_decompress(json.data(), json.size(), frame.data(), frame.size());
    if (ZSTD_isError(written))
        return nullptr;
    json.resize(written);

    Poco::JSON::Object::Ptr thumbnail;
    if (!JsonUtil::parseJSON(json, thumbnail) ||
        thumbnail->optValue<std::string>("type", std::string()) != "vectorthumbnail")
        return nullptr;
    return thumbnail;
}

void assertErrorReply(const std::shared_ptr<http::WebSocketSession>& ws, const std::string& command,
                      const std::string& expectedCommand, const std::string& expectedKind,
                      const std::string& testname, const std::string& named)
{
    sendTextFrame(ws, command, testname);
    const std::string error = getResponseString(ws, "error:", testname);
    LOK_ASSERT_EQUAL("error: cmd=" + expectedCommand + " kind=" + expectedKind + named, error);
}

std::shared_ptr<const http::Response> postToInsertFile(const std::string& documentURL,
                                                       const std::string& credentialField,
                                                       const std::string& credential,
                                                       const std::string& content)
{
    // documentURL is "cool/<encoded document URI>/ws"; the upload goes to
    // the sibling insertfile endpoint of the same document.
    std::string path = '/' + documentURL;
    path.replace(path.rfind("/ws"), 3, "/insertfile");

    auto httpSession = http::Session::create(getTestServerURI());
    http::Request request(std::move(path), http::Request::VERB_POST);
    MultipartFormBody form;
    if (!credential.empty())
        form.addField(credentialField, credential);
    form.addStringPart("file", content, "application/octet-stream", "upload");
    form.applyTo(request);

    const std::shared_ptr<const http::Response> response = httpSession->syncRequest(request);
    if (!response || response->state() == http::Response::State::Timeout)
        throw Poco::TimeoutException("no response from the insertfile endpoint");

    return response;
}

bool getProgressWithIdValue(const std::string_view msg, const std::string_view idValue)
{
    static constexpr std::string_view prefix = "progress:";
    if (!COOLProtocol::matchPrefix(prefix, msg))
        return false;

    Poco::JSON::Object::Ptr obj;
    if (!JsonUtil::parseJSON(msg, obj))
        return false;

    std::string jsonId = JsonUtil::getJSONValue<std::string>(obj, "id");
    return jsonId == idValue;
}

bool isDocumentLoaded(const std::shared_ptr<http::WebSocketSession>& ws,
                      const std::string_view testname, bool isView,
                      const std::chrono::milliseconds timeout)
{
    bool success = false;

    if (isView) // 2nd connection - someone else did the load
    {
        const std::string message = getResponseString(ws, "status:", testname, timeout);
        success = COOLProtocol::matchPrefix("status:", message);
    }
    else
    {
        static constexpr std::string_view prefix = "progress:";
        while (true)
        {
            const std::string message = getResponseString(ws, prefix, testname, timeout);
            if (!COOLProtocol::matchPrefix(prefix, message))
                break; // timeout
            if (getProgressWithIdValue(message, "finish"))
            {
                success = true;
                break;
            }
        }
    }

    return success;
}

std::shared_ptr<http::WebSocketSession> connectLOKit(const std::shared_ptr<SocketPoll>& socketPoll,
                                                     const Poco::URI& uri, const std::string& url,
                                                     const std::string_view testname)
{
    TST_LOG("Connecting to " << uri.toString() << " with URL: " << url);
    constexpr int max_retries = 11;
    int retries = max_retries - 1;
    do
    {
        try
        {
            // Load a document and get its status.
            auto ws = http::WebSocketSession::create(uri.toString());

            TST_LOG("Connection to " << uri.toString() << " is "
                                     << (ws->secure() ? "secure" : "plain")
                                     << ", requesting: " << url);

            http::Request req(url);
            ws->asyncRequest(req, socketPoll);

            TST_LOG("Requested " << url << " from " << uri.toString()
                                 << ", waiting for progress: id:find response");
            std::string msg;
            if (!(msg = getResponseString(ws, "progress:", testname)).empty() &&
                COOLProtocol::matchPrefix("progress:", msg) &&
                getProgressWithIdValue(msg, "find"))
            {
                return ws;
            }

            if (SigUtil::getShutdownRequestFlag())
            {
                TST_LOG("Shutdown requested, giving up connectLOKit");
                break;
            }

            if (UnitBase::get().isFinished())
            {
                TST_LOG("The test has finished, giving up connectLOKit");
                break;
            }

            TST_LOG("ERROR: Reconnecting (retry #" << (max_retries - retries) << ") to "
                                                   << uri.toString());
        }
        catch (const std::exception& ex)
        {
            TST_LOG("ERROR: Failed to connect to " << uri.toString() << ": " << ex.what());
        }

        std::this_thread::sleep_for(std::chrono::microseconds(POLL_TIMEOUT_MICRO_S));
    } while (retries-- && !SigUtil::getShutdownRequestFlag());

    TST_LOG("ERROR: Giving up connecting to " << uri.toString());
    throw std::runtime_error("Cannot connect to [" + uri.toString() + "].");
}

std::shared_ptr<http::WebSocketSession>
loadDocAndGetSession(const std::shared_ptr<SocketPoll>& socketPoll, const Poco::URI& uri,
                     const std::string& documentURL, const std::string_view testname, bool isView,
                     bool isAssert, const std::string& loadParams,
                     const std::chrono::milliseconds timeout)
{
    try
    {
        // Load a document and get its status.
        auto ws = http::WebSocketSession::create(uri.toString());
        http::Request req(documentURL);
        ws->asyncRequest(req, socketPoll);

        sendTextFrame(ws, "load url=" + documentURL + loadParams, testname);
        const bool isLoaded = isDocumentLoaded(ws, testname, isView, timeout);
        if (!isLoaded && !isAssert)
        {
            return nullptr;
        }

        LOK_ASSERT_MESSAGE("Failed to load the document " + documentURL, isLoaded);

        TST_LOG("Loaded document [" << documentURL << "].");
        return ws;
    }
    catch (const Poco::Exception& ex)
    {
        LOK_ASSERT_FAIL(ex.displayText());
    }
    catch (const std::exception& ex)
    {
        LOK_ASSERT_FAIL(ex.what());
    }

    // Really can't reach here, but the compiler doesn't know better.
    return nullptr;
}

std::shared_ptr<http::WebSocketSession>
loadDocAndGetSession(const std::shared_ptr<SocketPoll>& socketPoll, const std::string& docFilename,
                     const Poco::URI& uri, const std::string& testname, bool isView, bool isAssert)
{
    try
    {
        std::string documentPath, documentURL;
        getDocumentPathAndURL(docFilename, documentPath, documentURL, testname);
        return loadDocAndGetSession(socketPoll, uri, documentURL, testname, isView, isAssert);
    }
    catch (const std::exception& ex)
    {
        LOK_ASSERT_FAIL(ex.what());
    }

    // Really couldn't reach here, but the compiler doesn't know any better.
    return nullptr;
}

void SocketProcessor(const std::string& testname, const std::shared_ptr<http::WebSocketSession>& ws,
                     const std::function<bool(const std::string& msg)>& handler,
                     const std::chrono::milliseconds timeout)
{
    ws->poll(
        [&](const std::vector<char>& message) {
            return !handler(std::string(message.data(), message.size()));
        },
        timeout, testname);
}

void parseDocSize(const std::string& message, const std::string& type, std::string& part,
                  int& parts, int& width, int& height, int& viewid, const std::string& testname)
{
    Poco::JSON::Parser parser;
    Poco::Dynamic::Var statusJsonVar = parser.parse(message);
    const Poco::SharedPtr<Poco::JSON::Object>& statusJsonObject = statusJsonVar.extract<Poco::JSON::Object::Ptr>();

    const std::string text = statusJsonObject->get("type").toString();
    parts = NumUtil::stoi(statusJsonObject->get("partscount").toString());
    part = statusJsonObject->get("selectedpart").toString();
    width = NumUtil::stoi(statusJsonObject->get("width").toString());
    height = NumUtil::stoi(statusJsonObject->get("height").toString());
    viewid = NumUtil::stoi(statusJsonObject->get("viewid").toString());
    LOK_ASSERT_EQUAL(type, text);
    LOK_ASSERT(parts > 0);
    LOK_ASSERT(!part.empty());
    LOK_ASSERT(width > 0);
    LOK_ASSERT(height > 0);
    LOK_ASSERT(viewid >= 0);
}

std::vector<char> getTileMessage(const std::shared_ptr<http::WebSocketSession>& ws,
                                 const std::string& testname)
{
    return getResponseMessage(ws, "tile", testname);
}

std::vector<std::string> parsePartUniqueIds(const std::string& message)
{
    Poco::JSON::Parser parser;
    Poco::Dynamic::Var statusJsonVar = parser.parse(message);
    const Poco::SharedPtr<Poco::JSON::Object>& statusJsonObject =
        statusJsonVar.extract<Poco::JSON::Object::Ptr>();

    std::vector<std::string> ids;
    const Poco::JSON::Array::Ptr parts = statusJsonObject->getArray("parts");
    if (parts)
    {
        for (std::size_t i = 0; i < parts->size(); ++i)
        {
            const Poco::JSON::Object::Ptr part = JsonUtil::getObject(parts, i);
            if (part && part->has("part"))
                ids.push_back(part->get("part").toString());
        }
    }
    return ids;
}

int getCharChar(char ch, SpecialKey specialKeys)
{
    // Some primitive code just suitable to basic needs of specific test.
    // TODO: improve as appropriate.
    if (specialKeys & (skCtrl | skAlt))
        return 0;

    switch (ch)
    {
        case '\x0a': // Enter
            return 13;
        default:
            return ch;
    }
}

int getCharKey(char ch, SpecialKey specialKeys)
{
    // Some primitive code just suitable to basic needs of specific test.
    // TODO: improve as appropriate.
    int result;
    switch (ch)
    {
        case '\x0a': // Enter
            result = 1280;
            break;
        default:
            result = ch;
    }
    return result | specialKeys;
}

void sendKeyEvent(std::shared_ptr<http::WebSocketSession>& socket, const char* type, int chr,
                  int key, const std::string& testname)
{
    std::ostringstream ssIn;
    ssIn << "key type=" << type << " char=" << chr << " key=" << key;
    sendTextFrame(socket, ssIn.str(), testname);
}

void sendKeyPress(std::shared_ptr<http::WebSocketSession>& socket, int chr, int key,
                  const std::string& testname)
{
    sendKeyEvent(socket, "input", chr, key, testname);
    sendKeyEvent(socket, "up", chr, key, testname);
}

void sendChar(std::shared_ptr<http::WebSocketSession>& socket, char ch, SpecialKey specialKeys,
              const std::string& testname)
{
    sendKeyPress(socket, getCharChar(ch, specialKeys), getCharKey(ch, specialKeys), testname);
}

void sendText(std::shared_ptr<http::WebSocketSession>& socket, const std::string& text,
              const std::string& testname)
{
    for (char ch : text)
    {
        sendChar(socket, ch, skNone, testname);
    }
}

void saveTileAs(const std::vector<char>& tileResponse, const std::string& filename,
                const std::string& testname)
{
    const std::string firstLine = COOLProtocol::getFirstLine(tileResponse);
    std::vector<char> res(tileResponse.begin() + firstLine.size() + 1, tileResponse.end());
    std::stringstream streamRes;
    std::copy(res.begin(), res.end(), std::ostream_iterator<char>(streamRes));
    std::fstream outStream(filename, std::ios::out);
    outStream.write(res.data(), res.size());
    outStream.close();
    TST_LOG("Saved [" << firstLine << "] to [" << filename << ']');
}

bool svgMatch(const std::string& testname, const std::vector<char>& response,
              const char* templateFile)
{
    const std::vector<char> expectedSVG = helpers::readDataFromFile(templateFile);
    if (expectedSVG != response)
    {
        std::ostringstream oss;
        oss << "Svg mismatch: response is\n";
        if(response.empty())
            oss << "<empty>";
        else
            oss << std::string(response.data(), response.size());
        oss << "\nvs. expected (from '" << templateFile << "' :\n";
        oss << std::string(expectedSVG.data(), expectedSVG.size());
        std::string newName = templateFile;
        newName += ".new";
        oss << "Updated template writing to: " << newName << '\n';
        TST_LOG(oss.str());

        FILE *of = fopen(Poco::Path(TDOC, newName).toString().c_str(), "w");
        LOK_ASSERT(of != nullptr);
        LOK_ASSERT(fwrite(response.data(), 1, response.size(), of) == response.size());
        fclose(of);
        return false;
    }
    return true;
}

bool sendAndWait(const std::shared_ptr<http::WebSocketSession>& ws, const std::string_view testname,
                 const std::string_view command, const std::string_view response,
                 std::chrono::milliseconds timeoutPerAttempt, int repeat)
{
    for (int i = 1; i <= repeat; ++i)
    {
        TST_LOG("Sending [" << command << "], waiting for [" << response << "], attempt #" << i);
        sendTextFrame(ws, command, testname);
        if (!getResponseString(ws, response, testname, timeoutPerAttempt).empty())
            return true;
    }

    return false;
}

void drain(const std::shared_ptr<http::WebSocketSession>& ws, const std::string& testname,
           std::chrono::milliseconds timeoutDrain)
{
    TST_LOG("Draining events");

    while (!getResponseString(ws, "", testname, timeoutDrain).empty())
        ; // Skip.
}

std::size_t getPartCount(const std::shared_ptr<http::WebSocketSession>& ws,
                         const std::string& testname)
{
    drain(ws, testname);
    sendTextFrame(ws, "status", testname);
    const std::string response = getResponseString(ws, "status:", testname);
    return parseJsonReply(response, "status:")->getArray("parts")->size();
}

bool sendAndDrain(const std::shared_ptr<http::WebSocketSession>& ws, const std::string& testname,
                  const std::string& command, const std::string& response,
                  std::chrono::milliseconds timeoutResponse, std::chrono::milliseconds timeoutDrain)
{
    TST_LOG("Sending [" << command << "], waiting for [" << response
                        << "], and draining the events.");
    sendTextFrame(ws, command, testname);
    const std::string res = getResponseString(ws, response, testname, timeoutResponse);
    if (res.empty())
    {
        TST_LOG("Timed-out waiting for [" << response << "] after sending [" << command << "].");
        return false;
    }

    while (!getResponseString(ws, response, testname, timeoutDrain).empty())
        ; // Skip.

    return true;
}

int64_t getMetric(const std::string& name, const std::string_view testname)
{
    std::shared_ptr<http::Session> session = http::Session::create(getTestServerURI());
    http::Request request("/cool/getMetrics");
    request.setBasicAuth("admin", "admin");
    const std::shared_ptr<const http::Response> response = session->syncRequest(request);
    LOK_ASSERT_EQUAL(http::StatusCode::OK, response->statusCode());

    std::istringstream body(response->getBody());
    std::string line;
    while (std::getline(body, line))
    {
        if (line.size() > name.size() && line.starts_with(name) && line[name.size()] == ' ')
            return NumUtil::i64FromString(std::string_view(line).substr(name.size() + 1), -1);
    }
    return -1;
}

bool selectAll(const std::shared_ptr<http::WebSocketSession>& ws, const std::string_view testname,
               std::chrono::milliseconds timeoutPerAttempt, int retry)
{
    return sendAndWait(ws, testname, "uno .uno:SelectAll", "textselection:", timeoutPerAttempt,
                       retry);
}

bool deleteAll(const std::shared_ptr<http::WebSocketSession>& ws, const std::string_view testname,
               std::chrono::milliseconds timeoutPerAttempt, int retry)
{
    for (int i = 1; i <= retry; ++i)
    {
        selectAll(ws, testname, timeoutPerAttempt, retry);

        if (sendAndWait(ws, testname, "uno .uno:Delete", "textselection:", timeoutPerAttempt, 1))
            return true;
    }

    return false;
}

std::string getAllText(const std::shared_ptr<http::WebSocketSession>& socket,
                       const std::string_view testname, const std::string_view expected, int retry)
{
    static constexpr std::string_view prefix = "textselectioncontent: ";
    const std::string match = std::string(prefix) + std::string(expected);

    for (int i = 1; i <= retry; ++i)
    {
        TST_LOG("getAllText attempt #" << i);

        selectAll(socket, testname);

        sendTextFrame(socket, "gettextselection mimetype=text/plain;charset=utf-8", testname);
        const std::string text = getResponseString(socket, prefix, testname);
        if (!text.empty())
        {
            if (expected.empty())
                return text;
            else if (match == text)
                return text;
            else
                LOG_DBG("text selection mismatch text received: '" << text <<
                        "' is not what is expected: '" << prefix << expected << "'");
        }
    }

    return std::string();
}

} // namespace helpers

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
