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
 * Measures the stages a user waits for when slides of another presentation are inserted as links
 * and then updated, through the server the way a browser drives them: opening the source,
 * reading its slide list, painting its slide previews, writing the slides out and staging them,
 * inserting them and painting the previews of the document. A second user then changes some
 * slides of the source, and the update is measured: reading the content hashes of the source,
 * writing out the slides whose hash changed, refreshing the links and painting the previews of
 * the slides that were replaced.
 *
 * Each stage is reported as a line "SLIDE_LINK_BENCHMARK,<label>,<metric>,<value>" in the test
 * log, and appended to the file SLIDE_LINK_BENCHMARK_OUTPUT names. Three more variables shape a
 * run:
 *
 *   SLIDE_LINK_BENCHMARK_SOURCE  the path of the source presentation. The default is the
 *                                presentation of ten slides in the test data.
 *   SLIDE_LINK_BENCHMARK_SLIDES  how many slides of the source are inserted, from the first
 *                                one on. The default is every slide.
 *   SLIDE_LINK_BENCHMARK_CHANGED how many of the inserted slides are changed in the source
 *                                before the update. The default is 1, and 0 changes none.
 *   SLIDE_LINK_BENCHMARK_LABEL   the label of the reported lines. The default is "wsd".
 */

#include <config.h>

#include <common/JsonUtil.hpp>
#include <common/Uri.hpp>
#include <common/Util.hpp>
#include <helpers.hpp>
#include <lokassert.hpp>

#include <RemoteLinkHelpers.hpp>
#include <WopiTestServer.hpp>

#include <net/HttpRequest.hpp>

#include <Poco/JSON/Array.h>
#include <Poco/JSON/Object.h>
#include <Poco/JSON/Parser.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

class UnitSlideLinkBenchmark : public WopiTestServer
{
    /// Where the test stands. There are more steps than a state enumeration with names takes.
    enum class Phase
    {
        Load,
        WaitLoadStatus,
        WaitConnected,
        WaitSourceInfo,
        WaitSourcePreviews,
        WaitExport,
        WaitInsert,
        WaitInfoAfterInsert,
        WaitPreviewsAfterInsert,
        WaitLinkList,
        LoadEditor,
        WaitEditorLoaded,
        WaitSourceEdited,
        WaitSourceSaved,
        WaitUpdateHashes,
        WaitUpdateExport,
        WaitUpdate,
        WaitInfoAfterUpdate,
        WaitPreviewsAfterUpdate,
        Done,
    };
    Phase _phase;

    /// The persistent link the remote link is bound to, which is how the view names the source.
    static constexpr auto SourceLink = "storage:benchmark-source";
    /// The size a slide preview is painted at, in pixels.
    static constexpr int PreviewWidth = 256;
    static constexpr int PreviewHeight = 144;

    std::string _targetContent;
    std::string _sourceContent;
    std::string _label;
    /// How many slides of the source are inserted. Zero for every slide.
    std::size_t _wantedSlides = 0;
    /// How many of the inserted slides are changed in the source before the update.
    std::size_t _changedSlides = 1;
    /// A second user, who changes slides of the source.
    std::unique_ptr<UnitWebSocket> _editorWs;
    /// The content hash each link of the document recorded, by the identifier of its source slide.
    std::map<std::string, std::string> _linkHashes;

    std::chrono::steady_clock::time_point _stageStart;
    /// The slide size and the part identifier of each slide, of the source and of the document.
    int _sourceWidth = 0;
    int _sourceHeight = 0;
    std::vector<std::string> _sourceParts;
    std::vector<std::string> _targetParts;
    /// The previews still to arrive in the phase that waits for previews.
    std::size_t _previewsAwaited = 0;
    /// The kit processes that have started. The document, the source and each export of the
    /// source take one, and the test starts once they are all there, so that no stage waits for
    /// a process to start.
    std::atomic<int> _kitsStarted{ 0 };
    static constexpr int KitsNeeded = 3;

    std::string remoteWopiSrc() const { return getWopiHostURI() + "/wopi/files/2"; }

    static std::string encodedSourceLink() { return Uri::encode(SourceLink); }

    static bool isSourceFile(const Poco::URI& uri)
    {
        // The path names the file alone for its information and with "/contents" for its bytes.
        const std::string path = uri.getPath();
        return path.ends_with("/wopi/files/2") || path.ends_with("/wopi/files/2/contents");
    }

    std::string readSource() const
    {
        const char* path = std::getenv("SLIDE_LINK_BENCHMARK_SOURCE");
        if (!path || !*path)
            return helpers::readFileAsString("slide-link-source.odp");

        std::ifstream file(path, std::ios::binary);
        std::ostringstream content;
        content << file.rdbuf();
        LOK_ASSERT_MESSAGE(std::string("cannot read the source presentation [") + path + ']',
                           file.good() && !content.str().empty());
        return content.str();
    }

    void report(const std::string& metric, double value)
    {
        const std::string line =
            "SLIDE_LINK_BENCHMARK," + _label + ',' + metric + ',' + std::to_string(value);
        TST_LOG(line);
        if (const char* output = std::getenv("SLIDE_LINK_BENCHMARK_OUTPUT"))
            std::ofstream(output, std::ios::app) << line << std::endl;
    }

    /// Reports the time since the last stage ended under the given name, and starts the next.
    void endStage(const std::string& stage)
    {
        const auto now = std::chrono::steady_clock::now();
        report(stage + "_milliseconds",
               std::chrono::duration<double, std::milli>(now - _stageStart).count());
        _stageStart = now;
    }

    void sendToSource(const std::string& command)
    {
        WSD_CMD("remotedoccommand source=" + encodedSourceLink() + ' ' + command);
    }

    static std::string previewCommand(const std::string& part, int docWidth, int docHeight,
                                      std::size_t id)
    {
        return "tile nviewid=0 part=" + part + " mode=0 width=" + std::to_string(PreviewWidth) +
               " height=" + std::to_string(PreviewHeight) +
               " tileposx=0 tileposy=0 tilewidth=" + std::to_string(docWidth) +
               " tileheight=" + std::to_string(docHeight) + " id=" + std::to_string(id);
    }

    /// Reads the slide size and the part of each slide out of a presentationinfo answer.
    static void parsePresentationInfo(std::string_view json, int& docWidth, int& docHeight,
                                      std::vector<std::string>& parts)
    {
        Poco::JSON::Parser parser;
        const auto info = parser.parse(std::string(json)).extract<Poco::JSON::Object::Ptr>();
        docWidth = info->getValue<int>("docWidth");
        docHeight = info->getValue<int>("docHeight");
        parts.clear();
        const Poco::JSON::Array::Ptr slides = info->getArray("slides");
        for (std::size_t i = 0; slides && i < slides->size(); ++i)
            parts.push_back(JsonUtil::getObject(slides, i)->getValue<std::string>("part"));
    }

    /// The slides of the source that are inserted, by their parts.
    std::vector<std::string> insertedSourceParts() const
    {
        std::vector<std::string> parts = _sourceParts;
        if (_wantedSlides > 0 && _wantedSlides < parts.size())
            parts.resize(_wantedSlides);
        return parts;
    }

    void askSourceForSlides()
    {
        // Every slide is asked for by naming none, the way a whole presentation is.
        std::string command = "exportslides";
        if (_wantedSlides > 0 && _wantedSlides < _sourceParts.size())
        {
            command += " slides=";
            const std::vector<std::string> parts = insertedSourceParts();
            for (std::size_t i = 0; i < parts.size(); ++i)
                command += (i > 0 ? "," : "") + parts[i];
        }
        sendToSource(command);
    }

    /// The name a source's slides were staged under, out of the answer to exportslides, or
    /// nothing when the slides were not staged. The test fails then, with the answer as the
    /// reason, which is "toolarge" for slides over the size one export carries.
    std::string stagedName(std::string_view answer)
    {
        Poco::JSON::Parser parser;
        const auto status = parser.parse(std::string(answer)).extract<Poco::JSON::Object::Ptr>();
        if (status->optValue<std::string>("status", std::string()) != "staged")
        {
            report("export_failed", 1);
            failTest("The source did not write its slides: " + std::string(answer));
            return std::string();
        }
        return status->getValue<std::string>("name");
    }

    /// Reads the content hash each slide link of the document recorded out of a slidelinks list.
    void parseLinkHashes(std::string_view json)
    {
        Poco::JSON::Parser parser;
        const auto list = parser.parse(std::string(json)).extract<Poco::JSON::Object::Ptr>();
        const Poco::JSON::Array::Ptr links = list->getArray("links");
        _linkHashes.clear();
        for (std::size_t i = 0; links && i < links->size(); ++i)
        {
            const Poco::JSON::Object::Ptr link = JsonUtil::getObject(links, i);
            if (link->optValue<std::string>("unit", std::string()) == "slide")
                _linkHashes[link->getValue<std::string>("sourceId")] =
                    link->optValue<std::string>("sourceHash", std::string());
        }
    }

    /// The identifiers of the linked source slides whose hash in a slidecontenthashes answer is
    /// another one than the link recorded.
    std::vector<std::string> changedSourceSlides(std::string_view json) const
    {
        Poco::JSON::Parser parser;
        const auto answer = parser.parse(std::string(json)).extract<Poco::JSON::Object::Ptr>();
        const Poco::JSON::Array::Ptr slides = answer->getArray("slides");
        std::vector<std::string> changed;
        for (std::size_t i = 0; slides && i < slides->size(); ++i)
        {
            const Poco::JSON::Object::Ptr slide = JsonUtil::getObject(slides, i);
            const auto link = _linkHashes.find(slide->getValue<std::string>("guid"));
            if (link != _linkHashes.end() &&
                link->second != slide->getValue<std::string>("hash"))
                changed.push_back(link->first);
        }
        return changed;
    }

    /// Has the second user move every shape of some of the inserted slides in the source, evenly
    /// spread, and then ask for something that is answered once the moves are done.
    void changeSourceSlides()
    {
        const std::vector<std::string> parts = insertedSourceParts();
        const std::size_t count = std::min(_changedSlides, parts.size());
        for (std::size_t i = 0; i < count; ++i)
        {
            const std::string& part = parts[i * parts.size() / count];
            for (const char* command :
                 { "uno .uno:SelectAll", "key type=input char=0 key=1027",
                   "key type=up char=0 key=1027" })
            {
                if (command == std::string_view("uno .uno:SelectAll"))
                    helpers::sendTextFrame(_editorWs->getWebSocket(), "setclientpart part=" + part,
                                           getTestname());
                helpers::sendTextFrame(_editorWs->getWebSocket(), command, getTestname());
            }
        }
        helpers::sendTextFrame(_editorWs->getWebSocket(), "getslidesections", getTestname());
    }

    /// Handles one answer of the source, with the header of the remote link taken off.
    void onSourceAnswer(std::string_view answer)
    {
        if (answer.starts_with("presentationinfo: ") && _phase == Phase::WaitSourceInfo)
        {
            parsePresentationInfo(answer.substr(sizeof("presentationinfo: ") - 1), _sourceWidth,
                                  _sourceHeight, _sourceParts);
            LOK_ASSERT_MESSAGE("the source holds no slide", !_sourceParts.empty());
            report("source_slides", _sourceParts.size());
            report("inserted_slides", insertedSourceParts().size());
            endStage("source_slide_list");

            // The import pane shows a preview of every slide of the source.
            _phase = Phase::WaitSourcePreviews;
            _previewsAwaited = _sourceParts.size();
            for (std::size_t i = 0; i < _sourceParts.size(); ++i)
                sendToSource(previewCommand(_sourceParts[i], _sourceWidth, _sourceHeight, i));
        }
        else if ((answer.starts_with("tile:") || answer.starts_with("zstdvectorthumbnail:")) &&
                 _phase == Phase::WaitSourcePreviews)
        {
            if (--_previewsAwaited == 0)
            {
                endStage("source_previews");
                _phase = Phase::WaitExport;
                askSourceForSlides();
            }
        }
        else if (answer.starts_with("slidecontenthashes: ") &&
                 _phase == Phase::WaitUpdateHashes)
        {
            // The update asks the source only for the slides whose hash is another one than
            // the link recorded, the way a browser does.
            const std::vector<std::string> changed =
                changedSourceSlides(answer.substr(sizeof("slidecontenthashes: ") - 1));
            report("update_slides_changed_in_source", changed.size());
            endStage("update_source_hashes");
            if (changed.empty())
            {
                _phase = Phase::Done;
                passTest("Every slide is up to date");
                return;
            }

            _phase = Phase::WaitUpdateExport;
            std::string command = "exportslides guids=";
            for (std::size_t i = 0; i < changed.size(); ++i)
                command += (i > 0 ? "," : "") + changed[i];
            sendToSource(command);
        }
        else if (answer.starts_with("exportslides: ") &&
                 (_phase == Phase::WaitExport || _phase == Phase::WaitUpdateExport))
        {
            const std::string staged = stagedName(answer.substr(sizeof("exportslides: ") - 1));
            if (staged.empty())
                return;

            if (_phase == Phase::WaitExport)
            {
                endStage("export_and_stage");
                _phase = Phase::WaitInsert;
                WSD_CMD("slideimport insert file=" + Uri::encode(staged) +
                        " source=" + encodedSourceLink() +
                        " keepdesign=1 link=1 time=2026-11-01T09:00:00Z");
            }
            else
            {
                endStage("update_export_and_stage");
                _phase = Phase::WaitUpdate;
                WSD_CMD("slidelink update source=" + encodedSourceLink() +
                        " file=" + Uri::encode(staged) + " time=2026-11-02T09:00:00Z");
            }
        }
    }

    /// Handles the slide list of the document, which is asked for after its slides changed.
    void onDocumentInfo(std::string_view json)
    {
        const std::vector<std::string> before = _targetParts;
        int width = 0;
        int height = 0;
        parsePresentationInfo(json, width, height, _targetParts);

        // A view paints the previews of the slides it has none for: every slide after the
        // insert, and after an update the slides that were replaced, which hold a new part.
        std::vector<std::string> wanted;
        for (const std::string& part : _targetParts)
            if (std::find(before.begin(), before.end(), part) == before.end())
                wanted.push_back(part);

        if (_phase == Phase::WaitInfoAfterInsert)
        {
            endStage("document_slide_list");
            _phase = Phase::WaitPreviewsAfterInsert;
        }
        else
        {
            report("update_slides_replaced", wanted.size());
            endStage("update_document_slide_list");
            _phase = Phase::WaitPreviewsAfterUpdate;
        }

        _previewsAwaited = wanted.size();
        for (std::size_t i = 0; i < wanted.size(); ++i)
            WSD_CMD(previewCommand(wanted[i], _sourceWidth, _sourceHeight, i));
    }

public:
    UnitSlideLinkBenchmark()
        : WopiTestServer("UnitSlideLinkBenchmark")
        , _phase(Phase::Load)
        , _targetContent(helpers::readFileAsString("empty.odp"))
        , _sourceContent(readSource())
    {
        const char* label = std::getenv("SLIDE_LINK_BENCHMARK_LABEL");
        _label = label && *label ? label : "wsd";
        if (const char* slides = std::getenv("SLIDE_LINK_BENCHMARK_SLIDES"))
            _wantedSlides = std::max(0, std::atoi(slides));
        if (const char* changed = std::getenv("SLIDE_LINK_BENCHMARK_CHANGED"))
            _changedSlides = std::max(0, std::atoi(changed));

        // A source of hundreds of megabytes takes minutes to open.
        setTimeout(std::chrono::minutes(30));
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);
        config.setBool("remote_links.enable", true);
        config.setInt("num_prespawn_children", KitsNeeded);
    }

    void newChild(const std::shared_ptr<ChildProcess>& /*child*/) override { ++_kitsStarted; }

    std::string getFilename(const Poco::URI& uri) const override
    {
        return isSourceFile(uri) ? "source.odp" : "document.odp";
    }

    void configCheckFileInfo(const Poco::Net::HTTPRequest& request,
                             Poco::JSON::Object::Ptr& fileInfo) override
    {
        const Poco::URI uri(request.getURI());
        fileInfo->set("Size", isSourceFile(uri) ? _sourceContent.size() : _targetContent.size());
    }

    bool handleGetFileRequest(const Poco::Net::HTTPRequest& request,
                              const std::shared_ptr<StreamSocket>& socket) override
    {
        const Poco::URI uri(request.getURI());
        http::Response response(http::StatusCode::OK);
        response.set("Last-Modified", Util::getHttpTime(getFileLastModifiedTime()));
        response.setBody(isSourceFile(uri) ? _sourceContent : _targetContent,
                         "application/octet-stream");
        socket->sendAndShutdown(response);
        return true;
    }

    bool onDocumentLoaded(const std::string& /*message*/) override
    {
        if (_phase == Phase::WaitLoadStatus)
        {
            report("source_bytes", _sourceContent.size());
            endStage("document_load");

            // The storage registers the source for the user, and the view then asks for it.
            _phase = Phase::WaitConnected;
            helpers::registerRemoteLink(
                socketPoll(), getWopiHostURI() + "/wopi/files/1", "anything", remoteWopiSrc(),
                "remotetoken",
                [this](unsigned status)
                {
                    LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::OK), status);
                    WSD_CMD("remotedocsubscribe source=" + encodedSourceLink());
                },
                std::string(), SourceLink);
        }

        return true;
    }

    std::unique_ptr<http::Response>
    assertPutFileRequest(const Poco::Net::HTTPRequest& request) override
    {
        // The source reached its storage, so the update starts.
        if (_phase == Phase::WaitSourceSaved &&
            request.getURI().find("/wopi/files/2") != std::string::npos)
        {
            _phase = Phase::WaitUpdateHashes;
            startUpdate();
        }
        return nullptr;
    }

    bool onViewLoaded(const std::string& /*message*/) override
    {
        // The second user joins a source that is loaded already, as one more view of it.
        if (_phase == Phase::WaitEditorLoaded)
        {
            _phase = Phase::WaitSourceEdited;
            changeSourceSlides();
        }
        return false;
    }

    void onDocBrokerRemoteDocumentEvent(const std::string& /*docKey*/,
                                        const std::string& message) override
    {
        if (message.find("event=connected") != std::string::npos &&
            _phase == Phase::WaitConnected)
        {
            // The source is open in a process of its own once it reports itself connected.
            endStage("source_open");
            _phase = Phase::WaitSourceInfo;
            sendToSource("getpresentationinfo");
        }
        else if (message.find("event=error") != std::string::npos)
        {
            failTest("The source reported an error: " + message);
        }
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        if (message.starts_with("remotedoccommandresult:"))
        {
            const std::size_t headerEnd = message.find('\n');
            if (headerEnd != std::string_view::npos)
                onSourceAnswer(message.substr(headerEnd + 1));
        }
        else if (message.starts_with("error: cmd=slideimport") ||
                 message.starts_with("error: cmd=slidelink") ||
                 message.starts_with("error: cmd=exportslides"))
        {
            failTest("The server refused a step: " + std::string(message));
        }
        else if (message.starts_with("slideimport: ") && _phase == Phase::WaitInsert)
        {
            LOK_ASSERT_MESSAGE("the slides were not inserted: " + std::string(message),
                               message.find("\"inserted\"") != std::string_view::npos);
            endStage("insert");
            _phase = Phase::WaitInfoAfterInsert;
            WSD_CMD("getpresentationinfo");
        }
        else if (message.starts_with("slidelink: ") && _phase == Phase::WaitUpdate)
        {
            LOK_ASSERT_MESSAGE("the links were not updated: " + std::string(message),
                               message.find("\"updated\"") != std::string_view::npos);
            endStage("update");
            _phase = Phase::WaitInfoAfterUpdate;
            WSD_CMD("getpresentationinfo");
        }
        else if (message.starts_with("slidelinks: ") && _phase == Phase::WaitLinkList)
        {
            parseLinkHashes(message.substr(sizeof("slidelinks: ") - 1));
            // The second user is connected from the test's own thread.
            _phase = _changedSlides > 0 ? Phase::LoadEditor : Phase::WaitUpdateHashes;
            if (_changedSlides == 0)
                startUpdate();
        }
        else if (message.starts_with("slidesections: ") && _phase == Phase::WaitSourceEdited)
        {
            // A slide reports the hash of what it held when the source was last saved, so the
            // second user saves the source before the update.
            _phase = Phase::WaitSourceSaved;
            helpers::sendTextFrame(_editorWs->getWebSocket(),
                                   "save dontTerminateEdit=0 dontSaveIfUnmodified=0",
                                   getTestname());
        }
        else if (message.starts_with("presentationinfo: ") &&
                 (_phase == Phase::WaitInfoAfterInsert || _phase == Phase::WaitInfoAfterUpdate))
        {
            onDocumentInfo(message.substr(sizeof("presentationinfo: ") - 1));
        }
        else if (message.starts_with("tile:") && _previewsAwaited > 0 &&
                 (_phase == Phase::WaitPreviewsAfterInsert ||
                  _phase == Phase::WaitPreviewsAfterUpdate))
        {
            if (--_previewsAwaited > 0)
                return false;

            if (_phase == Phase::WaitPreviewsAfterInsert)
            {
                endStage("document_previews");
                _phase = Phase::WaitLinkList;
                WSD_CMD("slidelink list");
            }
            else
            {
                endStage("update_document_previews");
                _phase = Phase::Done;
                passTest("Every stage was measured");
            }
        }

        return false;
    }

    /// Starts the update, which a user waits for from here on.
    void startUpdate()
    {
        _stageStart = std::chrono::steady_clock::now();
        sendToSource("getslidecontenthashes");
    }

    void invokeWSDTest() override
    {
        if (_phase == Phase::LoadEditor)
        {
            _phase = Phase::WaitEditorLoaded;
            const std::string editorWopiSrc = Uri::encode(remoteWopiSrc() + "?access_token=editor");
            _editorWs = std::make_unique<UnitWebSocket>(socketPoll(),
                                                        "/cool/" + editorWopiSrc + "/ws",
                                                        getTestname());
            helpers::sendTextFrame(_editorWs->getWebSocket(), "load url=" + editorWopiSrc,
                                   getTestname());
            return;
        }

        if (_phase != Phase::Load || _kitsStarted < KitsNeeded)
            return;

        _phase = Phase::WaitLoadStatus;
        _stageStart = std::chrono::steady_clock::now();
        initWebsocket("/wopi/files/1?access_token=anything");
        WSD_CMD("load url=" + getWopiSrc());
    }
};

UnitBase* unit_create_wsd(void) { return new UnitSlideLinkBenchmark(); }

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
