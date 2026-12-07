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

#pragma once

#include <tools/json_writer.hxx>
#include <vcl/toolkit/treelistbox.hxx>
#include <vcl/image.hxx>

class IconView final : public SvTreeListBox
{
private:
    short m_nFixedColumnCount = -1;
    short m_nColumnCount;
    // Tells the current filling of the view from every other filling of an icon view. It
    // changes whenever the entries are cleared.
    sal_uInt32 m_nImageGeneration;

public:
    IconView(vcl::Window* pParent, WinBits nBits);

    Size GetEntrySize(const SvTreeListEntry&) const;
    short GetColumnCount() const { return m_nColumnCount; }
    void SetFixedColumnCount(short nColumnCount);

    virtual Size GetOptimalSize() const override;
    virtual void Resize() override;

    virtual tools::Rectangle GetFocusRect(const SvTreeListEntry*, tools::Long) override;

    void PaintEntry(SvTreeListEntry&, tools::Long nX, tools::Long nY,
                    vcl::RenderContext& rRenderContext);

    virtual FactoryFunction GetUITestFactory() const override;
    virtual void DumpAsPropertyTree(tools::JsonWriter& rJsonWriter) override;
    virtual void ModelNotification(SvListAction nActionId, SvTreeListEntry* pEntry1,
                                   SvTreeListEntry* pEntry2, sal_uInt32 nPos) override;
    typedef std::tuple<OUString&, SvTreeListEntry*, int> encoded_image_query;

    void SetDumpImageHdl(const Link<const encoded_image_query&, bool>& rLink)
    {
        maDumpImageHdl = rLink;
    }

    /// Called with the last entry of the top row when the user scrolls. Online asks the
    /// client to report its scrolls only while this is set.
    void SetTopRowScrolledHdl(const Link<const SvTreeListEntry&, void>& rLink)
    {
        maTopRowScrolledHdl = rLink;
    }
    void TopRowScrolled(const SvTreeListEntry& rLastInRow) { maTopRowScrolledHdl.Call(rLastInRow); }

    /// returns string with encoded image for an entry
    OUString renderEntry(int pos, int dpiscale) const;

    /// Update entry size based on the given entry's image size and text
    void UpdateEntrySize(const SvTreeListEntry& rEntry);

protected:
    virtual void CalcEntryHeight(SvTreeListEntry const* pEntry) override;

private:
    Link<const encoded_image_query&, bool> maDumpImageHdl;
    Link<const SvTreeListEntry&, void> maTopRowScrolledHdl;
    void DumpEntryAndSiblings(tools::JsonWriter& rJsonWriter, SvTreeListEntry* pEntry);

    bool HasSeparatorEntry() const;
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
