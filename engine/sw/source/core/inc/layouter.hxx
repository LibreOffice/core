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
#ifndef INCLUDED_SW_SOURCE_CORE_INC_LAYOUTER_HXX
#define INCLUDED_SW_SOURCE_CORE_INC_LAYOUTER_HXX

#include <swtypes.hxx>
#include <unordered_map>
#include <memory>

class SwEndnoter;
class SwDoc;
class SwSectionFrame;
class SwFootnoteFrame;
class SwPageFrame;
class SwLooping;

class SwMovedFwdFramesByObjPos;
class SwTextFrame;
class SwRowFrame;
class SwObjsMarkedAsTmpConsiderWrapInfluence;
class SwAnchoredObject;
class SwFlowFrame;
class SwLayoutFrame;


class SwLayouter
{
    std::unique_ptr<SwEndnoter> mpEndnoter;
    std::unique_ptr<SwLooping> mpLooping;
    void CollectEndnotes_( SwSectionFrame* pSect );
    bool StartLooping( SwPageFrame const * pPage );

    // --> #i28701#
    std::unique_ptr<SwMovedFwdFramesByObjPos> mpMovedFwdFrames;
    // --> #i35911#
    std::unique_ptr<SwObjsMarkedAsTmpConsiderWrapInfluence> mpObjsTmpConsiderWrapInfl;

public:
    // --> #i65250#
    // - data structure to collect layout loop information
    struct tLayoutLoopInfoKey
    {
        // ID of layout frame
        sal_uInt32 mnFrameId;
        // position in frame rectangle
        SwTwips mnPosX;
        SwTwips mnPosY;
        // size of frame rectangle
        SwTwips mnWidth;
        SwTwips mnHeight;
        // free space associated with the layout attempt
        SwTwips mnFreeSpace;
    };
private:
    struct fLayoutLoopInfoKeyHash
    {
        size_t operator()(const tLayoutLoopInfoKey& p_key) const { return p_key.mnFrameId; }
    };
    struct fLayoutLoopInfoKeyEq
    {
        bool operator()(const tLayoutLoopInfoKey& p_key1, const tLayoutLoopInfoKey& p_key2) const
        {
            return p_key1.mnFrameId == p_key2.mnFrameId && p_key1.mnPosX == p_key2.mnPosX
                   && p_key1.mnPosY == p_key2.mnPosY && p_key1.mnWidth == p_key2.mnWidth
                   && p_key1.mnHeight == p_key2.mnHeight
                   && p_key1.mnFreeSpace == p_key2.mnFreeSpace;
        }
    };
    std::unordered_map<tLayoutLoopInfoKey, sal_uInt16, fLayoutLoopInfoKeyHash, fLayoutLoopInfoKeyEq>
        maMoveBwdLayoutInfo;

    std::unordered_map<tLayoutLoopInfoKey, sal_uInt16, fLayoutLoopInfoKeyHash, fLayoutLoopInfoKeyEq>
        maRowSplitLayoutInfo;

public:
    SwLayouter();
    ~SwLayouter();
    void InsertEndnotes( SwSectionFrame const * pSect );
    void CollectEndnote( SwFootnoteFrame* pFootnote );
    bool HasEndnotes() const;

    void LoopControl( SwPageFrame* pPage );
    void EndLoopControl();
    SW_DLLPUBLIC static int GetLastLoopControlStage();
    void LoopingLouieLight( const SwDoc& rDoc, const SwTextFrame& rFrame );

    static void CollectEndnotes( SwDoc& rDoc, SwSectionFrame* pSect );
    static bool Collecting( SwDoc& rDoc, SwSectionFrame const * pSect, SwFootnoteFrame* pFootnote );
    static bool StartLoopControl( SwDoc& rDoc, SwPageFrame const *pPage );

    // --> #i28701#
    static void ClearMovedFwdFrames( const SwDoc& _rDoc );
    static void InsertMovedFwdFrame( const SwDoc& _rDoc,
                                   const SwTextFrame& _rMovedFwdFrameByObjPos,
                                   const sal_uInt32 _nToPageNum );
    static bool FrameMovedFwdByObjPos( const SwDoc& _rDoc,
                                     const SwTextFrame& _rTextFrame,
                                     sal_uInt32& _ornToPageNum );
    static size_t GetMovedFwdFramesCount(const SwDoc& _rDoc);
    static void InvalidateMovedFwdFrames(const SwDoc& _rDoc);
    // --> #i40155# - unmark given frame as to be moved forward.
    static void RemoveMovedFwdFrame( const SwDoc& _rDoc,
                                   const SwTextFrame& _rTextFrame );
    // --> #i26945#
    static bool DoesRowContainMovedFwdFrame( const SwDoc& _rDoc,
                                           const SwRowFrame& _rRowFrame );

    // --> #i35911#
    static void ClearObjsTmpConsiderWrapInfluence( const SwDoc& _rDoc );
    static void InsertObjForTmpConsiderWrapInfluence(
                                        const SwDoc& _rDoc,
                                        SwAnchoredObject& _rAnchoredObj );
    static void RemoveObjForTmpConsiderWrapInfluence(
                                        const SwDoc& _rDoc,
                                        SwAnchoredObject& _rAnchoredObj );

    // --> #i65250#
    static bool MoveBwdSuppressed( const SwDoc& p_rDoc,
                                   const SwFlowFrame& p_rFlowFrame,
                                   const SwLayoutFrame& p_rNewUpperFrame );
    static void ClearMoveBwdLayoutInfo( const SwDoc& p_rDoc );
    static bool RowSplitSuppressed(const SwDoc& rDoc, sal_uInt32 nRowFrameId, SwTwips nRowPosX,
                                   SwTwips nRowPosY, SwTwips nRowWidth, SwTwips nRowHeight,
                                   SwTwips nRemainingSpace);
    static void ClearRowSplitLayoutInfo(const SwDoc& rDoc);
};

extern void LOOPING_LOUIE_LIGHT( bool bCondition, const SwTextFrame& rTextFrame );

#endif // INCLUDED_SW_SOURCE_CORE_INC_LAYOUTER_HXX

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
