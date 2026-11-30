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

#include <common/TilePrioritizer.hpp>
#include <wsd/TileDesc.hpp>

#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <tuple>
#include <vector>

/// Queue for handling the Kit's messaging needs
class KitQueue final
{
    friend class KitQueueTests;

    const TilePrioritizer &_prio;
public:
    using Payload = std::vector<char>;

    explicit KitQueue(const TilePrioritizer& prio)
        : _prio(prio)
        , _lastServicedPosY(-1)
    {
    }

    KitQueue(const KitQueue&) = delete;
    KitQueue& operator=(const KitQueue&) = delete;

    /// insert the message.
    void put(const Payload& value);
    void put(const std::string& value)
    {
        put(Payload(value.data(), value.data() + value.size()));
    }

    struct Callback {
        int _view; // -1 for all
        COKitCallbackType _type;
        std::string _payload;
        std::string _viewId; // of a view cursor callback, else empty
        std::uint64_t _seq = 0; // order of queuing, increasing from the front of the queue

        Callback() : _view(-1), _type(COKitCallbackType::INVALIDATE_TILES) { }
        Callback(const Callback&) = default;
        Callback(Callback&&) = default;
        Callback& operator=(const Callback&) = default;
        Callback& operator=(Callback&&) = default;
        Callback(int view, COKitCallbackType type, std::string payload,
                 std::string viewId = std::string())
            : _view(view)
            , _type(type)
            , _payload(std::move(payload))
            , _viewId(std::move(viewId))
        {
        }

        static std::string toString(int view, COKitCallbackType type, const std::string& payload);
    };

    /// Queue a COKit callback for later emission
    void putCallback(int view, COKitCallbackType type, const std::string &message);

    /// Work back over the queue to simplify & return false if we should not queue.
    bool elideDuplicateCallback(int view, COKitCallbackType type, const std::string &message,
                                const std::string& viewId);

    /// Obtain the next message.
    /// timeoutMs can be 0 to signify infinity.
    /// Returns an empty payload on timeout.
    Payload pop();
    Payload get() { return pop(); }

    /// Tiles are special manage separate queues of them
    void clearTileQueue() { _tileQueues.clear(); }
    void pushTileQueue(const Payload &value);
    void pushTileCombineRequest(const Payload &value);
    /// Restamps the tiles queued under one canonical view id with another, for a
    /// session whose canonical view id changed while it had tiles outstanding.
    /// Only safe once no session is left holding the id being moved away from.
    void reassignTileQueue(CanonicalViewId from, CanonicalViewId to);
    /// Pops the highest priority TileCombined from the
    /// render queue, with it's priority.
    TileCombined popTileQueue(TilePrioritizer::Priority& priority);
    size_t getTileQueueSize() const;
    [[nodiscard]] bool isTileQueueEmpty() const
    {
        for (const auto& queue : _tileQueues)
        {
            if (!queue.second.empty())
                return false;
        }
        return true;
    }

    /// Obtain the next callback
    [[nodiscard]] Callback getCallback();

    [[nodiscard]] bool getCallback(Callback& callback);

    /// Anything in the queue ?
    bool isEmpty()
    {
        return _queue.empty();
    }

    size_t size() const
    {
        return _queue.size();
    }

    size_t callbackSize() const
    {
        return _callbacks.size();
    }

    /// Removal of all the pending messages.
    void clear()
    {
        _queue.clear();
        _callbacks.clear();
        _viewCursorSeqs.clear();
    }

    void dumpState(std::ostream& oss);

private:
    /// Search the queue for a previous textinput message and if found, remove it and combine its
    /// input with that in the current textinput message. We check that there aren't any interesting
    /// messages inbetween that would make it wrong to merge the textinput messages.
    ///
    /// @return New message to put into the queue. If empty, use what we got.
    std::string combineTextInput(const StringVector& tokens);

    /// Search the queue for a previous removetextcontext message (which actually means "remove text
    /// content", the word "context" is because of some misunderstanding lost in history) and if
    /// found, remove it and combine its input with that in the current removetextcontext message.
    /// We check that there aren't any interesting messages inbetween that would make it wrong to
    /// merge the removetextcontext messages.
    ///
    /// @return New message to put into the queue. If empty, use what we got.
    std::string combineRemoveText(const StringVector& tokens);

    /// Overwrite the newest queued message of the session with value, when that message is a
    /// clientvisiblearea too. Only the last visible area of a run of them is worth applying.
    ///
    /// @return Whether value took the place of a queued message.
    bool replaceQueuedVisibleArea(const Payload& value, const std::string& session);

    /// Search the queue for a duplicate callback and remove it (if present).
    ///
    /// This removes also callbacks that are made invalid by the current
    /// message, like the new cursor position invalidates the old one etc.
    ///
    /// @return New message to put into the queue.  If empty, use what was in callbackMsg.
    std::string removeCallbackDuplicate(const std::string& callbackMsg);

    void appendCallback(int view, COKitCallbackType type, std::string payload, std::string viewId);

    void forgetViewCursor(const Callback& callback);

    std::vector<TileDesc>& ensureTileQueue(CanonicalViewId viewid);
    TileCombined popTileQueue(std::vector<TileDesc>& tileQueue, TilePrioritizer::Priority &priority);

private:
    /// Queue of incoming messages from coolwsd
    std::deque<Payload> _queue;

    /// Queues of incoming tile requests from coolwsd
    using viewTileQueue = std::pair<CanonicalViewId, std::vector<TileDesc>>;
    std::deque<viewTileQueue> _tileQueues;

    /// Tile y-position last picked for rendering; popTileQueue resumes below it.
    int _lastServicedPosY;

    /// Queue of callbacks from Kit to send out to coolwsd
    std::deque<Callback> _callbacks;

    std::uint64_t _nextCallbackSeq = 0;

    /// Sequence number of the queued view cursor callback for each view, type and viewId.
    using ViewCursorKey = std::tuple<int, COKitCallbackType, std::string>;
    std::map<ViewCursorKey, std::uint64_t> _viewCursorSeqs;
};

inline std::ostream& operator<<(std::ostream& os, const KitQueue::Callback &c)
{
    os << KitQueue::Callback::toString(c._view, c._type, c._payload);
    return os;
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
