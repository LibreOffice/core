/* -*- Mode: C; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#ifndef INCLUDED_COMPHELPER_KIT_HXX
#define INCLUDED_COMPHELPER_KIT_HXX

#include <functional>
#include <string>

#include <config_features.h>
#include <comphelper/comphelperdllapi.h>
#include <o3tl/strong_int.hxx>
#include <rtl/ustring.hxx>

typedef o3tl::strong_int<int, struct ViewShellDocIdTag> ViewShellDocId;

class LanguageTag;
namespace com::sun::star::awt
{
struct Rectangle;
}

// Interface between the COKit implementation called by COKit clients and other
// LibreOffice code.

namespace comphelper::COKit
{
/// interface for allowing threads to be transiently shutdown.
class COMPHELPER_DLLPUBLIC SAL_LOPLUGIN_ANNOTATE("crosscast") ThreadJoinable
{
public:
    /// shutdown and join threads, @returns true on success
    virtual bool joinThreads() = 0;
    /// restart any required threads, usually are demand-restarted
    virtual void startThreads() {}
};

// Functions to be called only from the COKit implementation in desktop, not from other
// places in LibreOffice code.

#if KIT_ALWAYS_ACTIVE
inline void setActive(bool bActive = true) { (void)bActive; }
#else
COMPHELPER_DLLPUBLIC void setActive(bool bActive = true);
#endif

COMPHELPER_DLLPUBLIC void setForkedChild(bool bIsChild = true);

enum class statusIndicatorCallbackType
{
    Start,
    SetValue,
    Finish
};

COMPHELPER_DLLPUBLIC void setStatusIndicatorCallback(
    void (*callback)(void* data, statusIndicatorCallbackType type, int percent, const char* pText),
    void* data);

/// Called after persistUserSettings() wrote the per-user config tree, so that
/// the host can pick up the files from there while the document is open.
COMPHELPER_DLLPUBLIC void setUserSettingsPersistedCallback(void (*callback)(void* data),
                                                           void* data);

// Functions that can be called from arbitrary places in LibreOffice.

// Check whether the code is running as invoked through COKit.
#if KIT_ALWAYS_ACTIVE
constexpr bool isActive() { return true; }
#else
COMPHELPER_DLLPUBLIC bool isActive();
#endif

/// Is this a transient forked child process, that shares many
/// eg. file-system resources with its parent process?
COMPHELPER_DLLPUBLIC bool isForkedChild();

/// How the user of a view stands to the per-user settings the kit runs with:
/// the configuration, the AutoCorrect lists and the dictionaries, which all
/// views share. Where they have an owner, only the owner may change them;
/// changes made anywhere else would end up in the owner's settings.
enum class UserSettingsRole
{
    /// The user has no settings of their own, as a guest.
    Guest,
    /// The host keeps settings for the user, and those are the kit's.
    Owner,
    /// The user has settings of their own, but the kit runs with another user's.
    OtherUser,
    /// The kit runs with nobody's settings, so anyone may change them, for as
    /// long as it runs.
    NoOwner
};

/// A view is a guest's until set.
COMPHELPER_DLLPUBLIC void setUserSettingsRole(int nViewId, UserSettingsRole eRole);
/// Asks about the current view; always the owner outside the kit.
COMPHELPER_DLLPUBLIC UserSettingsRole getUserSettingsRole();
/// Whether the current view's user is the owner (see getUserSettingsRole).
COMPHELPER_DLLPUBLIC bool isUserSettingsOwner();
/// Whether the per-user settings the kit runs with outlive it: some view has
/// been the owner's (see setUserSettingsRole). As only the owner changes them,
/// whatever writes them, from whichever view and also once the owner's views
/// are gone, writes the owner's. Always true outside the kit.
COMPHELPER_DLLPUBLIC bool isUserSettingsPersistenceAvailable();
/// Whether the current view may change those settings: it is the owner's, or
/// they have no owner (see isUserSettingsPersistenceAvailable), and a change
/// then lasts only as long as the kit, in nobody's settings.
COMPHELPER_DLLPUBLIC bool mayChangeUserSettings();
/// Forget the roles of all views, and that any was the owner's. For tests,
/// which load documents of different hosts one after the other.
COMPHELPER_DLLPUBLIC void resetUserSettingsRoles();

/// Directory URL (file://...) of the per-user config tree; empty when unknown.
COMPHELPER_DLLPUBLIC void setUserConfigDir(const OUString& rUrl);
COMPHELPER_DLLPUBLIC OUString getUserConfigDir();

/// Write the configuration changes made so far into the per-user config tree,
/// so that they outlive the kit. A no-op, returning false, when the kit is not
/// active, the settings do not outlive it (see
/// isUserSettingsPersistenceAvailable), or the host gave us nowhere to write.
/// Returns true without writing when CONFIGURATION_LAYERS has a writable user
/// layer, as in the apps: configmgr then persists every change itself.
/// Call it once a dialog that changes persistent settings is accepted; files
/// the engine wrote into the user profile itself (the AutoCorrect lists, the
/// user's dictionaries) are announced to the host along with the configuration.
COMPHELPER_DLLPUBLIC bool persistUserSettings();

/// Directory URL (file://...) of the read-only, admin-provisioned shared presets
/// tree; empty when the client did not provide one. Recorded from
/// "addsharedpresetpaths", whose groups the paths above are registered from, for
/// the consumers that dir-scan their own group at <sharedPresetsDir>/<group>/
/// instead of going through a configured path.
COMPHELPER_DLLPUBLIC void setSharedPresetsDir(const OUString& rUrl);
COMPHELPER_DLLPUBLIC OUString getSharedPresetsDir();

/// Used by SlideshowLayerRenderer for signaling that a slide rendering is occurring.
COMPHELPER_DLLPUBLIC void setSlideshowRendering(bool bSlideshowRendering);
COMPHELPER_DLLPUBLIC bool isSlideshowRendering();

/// True while the engine is serializing a slide to vector primitives.
COMPHELPER_DLLPUBLIC void setVectorRendering(bool bVectorRendering);
COMPHELPER_DLLPUBLIC bool isVectorRendering();

/// The ViewShellDocId of no document at all.
constexpr ViewShellDocId NoDocId(-1);

/// Check if we are doing tiled painting, for code only reachable from within it.
COMPHELPER_DLLPUBLIC bool isTiledPainting();
/// Check if the tiled painting in progress is this document's, for code that can
/// be reached on behalf of a document other than the one being painted.
COMPHELPER_DLLPUBLIC bool isTiledPaintingOf(ViewShellDocId nDocId);

/// Marks a document as the one being tile painted for as long as it lives, and
/// puts back the document that was marked before. Pass bTiledPainting false to
/// keep the current marking instead of taking it over.
class COMPHELPER_DLLPUBLIC TiledPaintingGuard
{
    const ViewShellDocId m_nPrevDocId;

public:
    explicit TiledPaintingGuard(ViewShellDocId nDocId, bool bTiledPainting = true);
    ~TiledPaintingGuard();

    TiledPaintingGuard(const TiledPaintingGuard&) = delete;
    TiledPaintingGuard& operator=(const TiledPaintingGuard&) = delete;
};

/// Whether the document's dialogs are suppressed, because there is nobody to answer them. True
/// for a document marked below and for the one loading now. Pass NoDocId for a dialog that
/// belongs to no document, which answers for the load in progress.
COMPHELPER_DLLPUBLIC bool areDialogsSuppressed(ViewShellDocId nDocId);
/// Suppresses the document's dialogs for as long as it is open.
COMPHELPER_DLLPUBLIC void setDialogsSuppressed(ViewShellDocId nDocId);
/// Stops suppressing them, for a document that is going away.
COMPHELPER_DLLPUBLIC void clearDialogsSuppressed(ViewShellDocId nDocId);

/// Suppresses the dialogs of the document that is loading, and puts back the document that was
/// suppressed before. A document has no view while it loads, so the dialogs raised then are
/// answered for through this rather than through the document's own marking.
class COMPHELPER_DLLPUBLIC SuppressDialogsLoadGuard
{
    const ViewShellDocId m_nPrevDocId;

public:
    explicit SuppressDialogsLoadGuard(ViewShellDocId nDocId);
    ~SuppressDialogsLoadGuard();

    SuppressDialogsLoadGuard(const SuppressDialogsLoadGuard&) = delete;
    SuppressDialogsLoadGuard& operator=(const SuppressDialogsLoadGuard&) = delete;
};

/// Whether the client draws the slides of the document from vector primitives, which carry the
/// encoded bytes of each image instead of its pixels.
COMPHELPER_DLLPUBLIC bool isDrawnFromVectors(ViewShellDocId nDocId);
/// Marks the document as drawn from vector primitives for as long as it is open.
COMPHELPER_DLLPUBLIC void setDrawnFromVectors(ViewShellDocId nDocId);
/// Clears the marking of the document.
COMPHELPER_DLLPUBLIC void clearDrawnFromVectors(ViewShellDocId nDocId);

/// Whether a new security label of the document waits for the embedder to allow it.
COMPHELPER_DLLPUBLIC bool isLabelApprovalRequired(ViewShellDocId nDocId);
/// Makes a new security label of the document wait for the embedder, for as long as it is open.
COMPHELPER_DLLPUBLIC void setLabelApprovalRequired(ViewShellDocId nDocId);
/// Stops the waiting, for a document that is going away.
COMPHELPER_DLLPUBLIC void clearLabelApprovalRequired(ViewShellDocId nDocId);

/// Set if we are doing idle layout.
COMPHELPER_DLLPUBLIC void setIdleLayouting(bool bIdleLayouting);
/// Check if we are painting the dialog.
COMPHELPER_DLLPUBLIC bool isDialogPainting();
/// Set if we are painting the dialog.
COMPHELPER_DLLPUBLIC void setDialogPainting(bool bDialogPainting);
/// Set the DPI scale for rendering for HiDPI displays.
COMPHELPER_DLLPUBLIC void setDPIScale(double fDPIScale);
/// Get the DPI scale for rendering for HiDPI displays.
COMPHELPER_DLLPUBLIC double getDPIScale();
/// Set if we want range based header data
COMPHELPER_DLLPUBLIC void setRangeHeaders(bool bRangeHeaders);
/// Check if range based header data is enabled
COMPHELPER_DLLPUBLIC bool isRangeHeaders();

enum Compat : sal_uInt32
{
    none = 0,
    scNoGridBackground = 1,
    scPrintTwipsMsgs = 2,
};
/// Set compatibility flags
COMPHELPER_DLLPUBLIC void setCompatFlag(Compat flag);
/// Get compatibility flags
COMPHELPER_DLLPUBLIC bool isCompatFlagSet(Compat flag);
/// Reset compatibility flags
COMPHELPER_DLLPUBLIC void resetCompatFlag();

/// Update the current Kit's locale.
COMPHELPER_DLLPUBLIC void setLocale(const LanguageTag& languageTag);
/// Get the current Kit's locale.
COMPHELPER_DLLPUBLIC const LanguageTag& getLocale();

/// Update the current Kit's language.
COMPHELPER_DLLPUBLIC void setLanguageTag(const LanguageTag& languageTag);
/// Get the current Kit's language.
COMPHELPER_DLLPUBLIC const LanguageTag& getLanguageTag();
/// Set the language the current document was requested to load with
COMPHELPER_DLLPUBLIC void setLoadLanguageTag(const LanguageTag& languageTag);
/// Get the requested load language
COMPHELPER_DLLPUBLIC const LanguageTag& getLoadLanguageTag();
/// If the language name should be used for this Kit instance.
COMPHELPER_DLLPUBLIC bool isAllowlistedLanguage(const OUString& lang);

/// Update the current Kit's timezone.
COMPHELPER_DLLPUBLIC void setTimezone(bool isSet, std::u16string_view rTimezone);

// Status indicator handling. Even if in theory there could be several status indicators active at
// the same time, in practice there is only one at a time, so we don't handle any identification of
// status indicator in this API.
COMPHELPER_DLLPUBLIC void statusIndicatorStart(const OUString& sText);
COMPHELPER_DLLPUBLIC void statusIndicatorSetValue(int percent);
COMPHELPER_DLLPUBLIC void statusIndicatorFinish();

COMPHELPER_DLLPUBLIC void setBlockedCommandList(const char* blockedCommandList);

COMPHELPER_DLLPUBLIC void
setAnyInputCallback(const std::function<bool(void*, int)>& pAnyInputCallback, void* pData,
                    const std::function<int()>& pMostUrgentPriorityGetter);
COMPHELPER_DLLPUBLIC bool anyInput();

COMPHELPER_DLLPUBLIC void setFileSaveDialogCallback(
    const std::function<std::string(const char*)>& pFileSaveDialogCallback);
COMPHELPER_DLLPUBLIC bool fileSaveDialog(const OUString& rSuggested, OUString& rResult);

// Reveal (and select) a document in the native file manager. Only desktop apps
// register the callback; its presence means a real file manager is available.
COMPHELPER_DLLPUBLIC void setRevealInFileManagerCallback(
    const std::function<void(const char*)>& pRevealInFileManagerCallback);
COMPHELPER_DLLPUBLIC bool canRevealInFileManager();
COMPHELPER_DLLPUBLIC void revealInFileManager(const OUString& rURI);

// Map the engine's working document URL back to the original (user-visible) one.
// Embedders that load a working copy (e.g. macOS loads into a temp dir) record the
// mapping when a document loads and drop it when it closes. Others record nothing,
// so getOriginalDocumentUrl returns an empty string and callers fall back to the
// working URL (which is already the original). The working URL is the lookup key;
// pass a canonical main URL (this library is below tools and can't normalize URLs
// itself), so set and get agree on the key.
COMPHELPER_DLLPUBLIC void setOriginalDocumentUrl(const OUString& rWorkingUrl,
                                                 const OUString& rOriginalUrl);
COMPHELPER_DLLPUBLIC void clearOriginalDocumentUrl(const OUString& rWorkingUrl);
COMPHELPER_DLLPUBLIC OUString getOriginalDocumentUrl(const OUString& rWorkingUrl);

// These allow setting callbacks, so that set/get of a view is possible even in code that is
// below sfx2.
COMPHELPER_DLLPUBLIC void setViewSetter(const std::function<void(int)>& pViewSetter);
COMPHELPER_DLLPUBLIC void setView(int nView);
COMPHELPER_DLLPUBLIC void setViewGetter(const std::function<int()>& pViewGetter);
COMPHELPER_DLLPUBLIC int getView();

/// Set the current DocId, which is used by Mobile COKit to
/// load multiple documents and yet identify the views of each.
/// There are events that are fired while creating a new view,
/// and if we don't have a DocId, we can't know which other views
/// within the same document (if any) should get those events.
/// By setting this static value, we are able to set the DocId
/// of each SfxViewShell at construction time.
COMPHELPER_DLLPUBLIC void setDocId(ViewShellDocId nDocId);
COMPHELPER_DLLPUBLIC ViewShellDocId getDocId();

COMPHELPER_DLLPUBLIC void
setInitialClientVisibleArea(const css::awt::Rectangle& rClientVisibleArea);
COMPHELPER_DLLPUBLIC const css::awt::Rectangle& getInitialClientVisibleArea();
}

#endif // INCLUDED_COMPHELPER_KIT_HXX

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
