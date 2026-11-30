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

#ifndef INCLUDED_SW_SOURCE_CORE_INC_DOCUMENTLINKSADMINISTRATIONMANAGER_HXX
#define INCLUDED_SW_SOURCE_CORE_INC_DOCUMENTLINKSADMINISTRATIONMANAGER_HXX

#include <IDocumentLinksAdministration.hxx>

#include <rtl/ustring.hxx>

#include <memory>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace sfx2 { class LinkManager; }
namespace sfx2 { class SvBaseLink; }
class SwDoc;
class SwContentNode;
class SwFormat;
class SwPaM;
class SwNodeRange;

namespace sw
{
class FillBitmapLinkTracker;

class DocumentLinksAdministrationManager final : public IDocumentLinksAdministration
{
public:

    DocumentLinksAdministrationManager( SwDoc& i_rSwdoc );

    bool IsVisibleLinks() const override;

    void SetVisibleLinks(bool bFlag) override;

    sfx2::LinkManager& GetLinkManager() override;

    const sfx2::LinkManager& GetLinkManager() const override;

    void UpdateLinks() override;

    bool GetData(const OUString& rItem, const OUString& rMimeType, cpo::uno::Any& rValue) const override;

    void SetData(const OUString& rItem) override;

    ::sfx2::SvLinkSource* CreateLinkSource(const OUString& rItem) override;

    bool EmbedAllLinks() override;

    void SetLinksUpdated(const bool bNewLinksUpdated) override;

    bool LinksUpdated() const override;

    void onFillBitmapURLChanged(SwFormat& rFormat, std::u16string_view rNewURL) override;
    void onFillBitmapURLChanged(SwContentNode& rNode, std::u16string_view rNewURL) override;

    /// What a load does with the links of the document: Never leaves them alone, Off keeps them
    /// from updating, Ask offers them to the user, and Update updates them.
    enum class LinkUpdateOnLoad { Never, Off, Ask, Update };
    LinkUpdateOnLoad GetLinkUpdateOnLoad() const;

    void SetChosenLinks(std::vector<sfx2::SvBaseLink const *> & links);

    void ResetChosenLinks();

    // Records link as one whose file the user chose, while the user chooses such files, and returns
    // whether it did:
    bool AddChosenLink(sfx2::SvBaseLink const * link);

    /// The time the storage said the file a link URL names was last modified, for the copy the
    /// link reads in its place (sfx2::LinkManager::SetLinkReadURL). A section takes it once it
    /// read that copy. An empty time forgets it.
    void SetLinkReadModifiedTime(const OUString& rLinkURL, const OUString& rTime);
    OUString GetLinkReadModifiedTime(const OUString& rLinkURL) const;

    //Non-Interface method
    bool SelectServerObj( std::u16string_view rStr, SwPaM*& rpPam, std::optional<SwNodeRange>& rpRange ) const;

    virtual ~DocumentLinksAdministrationManager() override;

private:

    DocumentLinksAdministrationManager(DocumentLinksAdministrationManager const&) = delete;
    DocumentLinksAdministrationManager& operator=(DocumentLinksAdministrationManager const&) = delete;

    bool mbVisibleLinks; //< TRUE: Links are inserted visibly.
    bool mbLinksUpdated; //< #i38810# flag indicating, that the links have been updated.
    std::unique_ptr<sfx2::LinkManager> m_pLinkMgr; //< List of linked stuff (graphics/DDE/OLE).
    // Tracker owns SvBaseLinks held by m_pLinkMgr and removes them on its
    // own destruction, so it must be destroyed before the LinkManager.
    std::unique_ptr<FillBitmapLinkTracker> m_pFillBitmapLinkTracker;
    std::unordered_map<OUString, OUString> m_aLinkReadModifiedTimes;

    SwDoc& m_rDoc;

    // The links whose files the user chose (e.g., in the "Insert Section" dialog), which are read
    // even while the links of the document are not allowed to be updated (or null while the user
    // chooses no such file):
    std::vector<sfx2::SvBaseLink const *> * m_chosenLinks;
};

}

#endif

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
