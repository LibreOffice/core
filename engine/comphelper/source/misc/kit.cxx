/* -*- Mode: C; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <comphelper/kit.hxx>

#include <map>
#include <mutex>
#include <set>

#include <com/sun/star/awt/Rectangle.hpp>
#include <com/sun/star/configuration/Update.hpp>

#include <comphelper/processfactory.hxx>
#include <comphelper/diagnose_ex.hxx>
#include <o3tl/string_view.hxx>
#include <rtl/bootstrap.hxx>

#include <osl/process.h>
#include <osl/time.h>
#include <i18nlangtag/languagetag.hxx>
#include <sal/log.hxx>
#ifdef _WIN32
#include <tools/UnixWrappers.h>
#else
#include <limits.h>
#endif
#include <vcl/task.hxx>

#include <iostream>

using namespace com::sun::star;

namespace comphelper::COKit
{

#if !KIT_ALWAYS_ACTIVE
static bool g_bActive(false);
#endif

static bool g_bForkedChild(false);

// How the users of the views stand to the per-user settings, and whether one of
// them has been the owner.
static std::mutex g_aUserSettingsPersistenceMutex;
static std::map<int, UserSettingsRole> g_aUserSettingsRoles;
static bool g_bUserSettingsPersistenceAvailable = false;

static std::mutex g_aUserConfigDirMutex;
static OUString g_aUserConfigDir;

static std::mutex g_aSharedPresetsDirMutex;
static OUString g_aSharedPresetsDir;

static ViewShellDocId g_nTiledPaintingDocId(NoDocId);

/// The documents whose dialogs are suppressed, and the one loading now.
static std::set<ViewShellDocId> g_aDialogsSuppressedDocIds;
static ViewShellDocId g_nDialogsSuppressedLoadDocId(NoDocId);

/// The documents whose client draws them from vector primitives.
static std::set<ViewShellDocId> g_aDrawnFromVectorsDocIds;

/// The documents whose embedder allows each new security label before it applies.
static std::set<ViewShellDocId> g_aLabelApprovalDocIds;

static bool g_bIdleLayouting(false);

static bool g_bDialogPainting(false);

static bool g_bRangeHeaders(false);

static bool g_bSlideshowRendering(false);

static bool g_bVectorRendering(false);

static Compat g_eCompatFlags(Compat::none);

/// Used to set the DocId at ViewShell construction time.
static ViewShellDocId g_nCurrentDocId;

static std::function<bool(void*, int)> g_pAnyInputCallback;
static void* g_pAnyInputCallbackData;
static std::function<int()> g_pMostUrgentPriorityGetter;

static std::function<void(const char*, char*, size_t)> g_pFileSaveDialogCallback;

static std::function<void(const char*)> g_pRevealInFileManagerCallback;

// Maps an engine working document URL to the original (user-visible) one for
// embedders that load a working copy (e.g. macOS loads into a temp dir). Keyed
// by the fully decoded URL so encoding differences between how the embedder and
// the engine spell the same file don't cause a miss.
static std::map<OUString, OUString> g_aOriginalDocumentUrls;

static std::function<void(int)> g_pViewSetter;
static std::function<int()> g_pViewGetter;

/// Visible area of the first view during document load.
static awt::Rectangle g_aInitialClientVisibleArea;

namespace
{

class LanguageAndLocale
{
private:
    LanguageTag maLanguageTag;
    LanguageTag maLocaleLanguageTag;
    LanguageTag maLoadLanguageTag;

public:

    LanguageAndLocale()
        : maLanguageTag(LANGUAGE_NONE)
        , maLocaleLanguageTag(LANGUAGE_NONE)
        , maLoadLanguageTag(LANGUAGE_NONE)
    {}

    const LanguageTag& getLanguage() const
    {
        return maLanguageTag;
    }

    void setLanguage(const LanguageTag& rLanguageTag)
    {
        if (maLanguageTag != rLanguageTag)
        {
            SAL_INFO("comphelper.kit", "Setting language from " << maLanguageTag.getBcp47() << " to " << rLanguageTag.getBcp47());
            maLanguageTag = rLanguageTag;
        }
    }

    const LanguageTag& getLoadLanguage() const
    {
        return maLoadLanguageTag;
    }

    void setLoadLanguage(const LanguageTag& rLanguageTag)
    {
        maLoadLanguageTag = rLanguageTag;
    }

    const LanguageTag& getLocale() const
    {
        return maLocaleLanguageTag;
    }

    void setLocale(const LanguageTag& rLocaleLanguageTag)
    {
        if (maLocaleLanguageTag != rLocaleLanguageTag)
        {
            SAL_INFO("comphelper.kit", "Setting locale from " << maLocaleLanguageTag.getBcp47() << " to " << rLocaleLanguageTag.getBcp47());
            maLocaleLanguageTag = rLocaleLanguageTag;
        }
    }

};

}

static LanguageAndLocale g_aLanguageAndLocale;

/// Scaling of the cairo canvas painting for hi-dpi
static double g_fDPIScale(1.0);

#if !KIT_ALWAYS_ACTIVE
void setActive(bool bActive)
{
    g_bActive = bActive;
}

bool isActive()
{
    return g_bActive;
}
#endif

void setForkedChild(bool bIsChild)
{
    g_bForkedChild = bIsChild;
}

bool isForkedChild()
{
    return g_bForkedChild;
}

void setUserSettingsRole(int nViewId, UserSettingsRole eRole)
{
    std::lock_guard<std::mutex> aGuard(g_aUserSettingsPersistenceMutex);
    if (eRole == UserSettingsRole::Guest)
        g_aUserSettingsRoles.erase(nViewId);
    else
        g_aUserSettingsRoles[nViewId] = eRole;
    if (eRole == UserSettingsRole::Owner)
        g_bUserSettingsPersistenceAvailable = true;
}

UserSettingsRole getUserSettingsRole()
{
    if (!isActive())
        return UserSettingsRole::Owner;

    const int nViewId = getView();
    std::lock_guard<std::mutex> aGuard(g_aUserSettingsPersistenceMutex);
    std::map<int, UserSettingsRole>::const_iterator it = g_aUserSettingsRoles.find(nViewId);
    return it == g_aUserSettingsRoles.end() ? UserSettingsRole::Guest : it->second;
}

bool isUserSettingsOwner()
{
    return getUserSettingsRole() == UserSettingsRole::Owner;
}

bool isUserSettingsPersistenceAvailable()
{
    if (!isActive())
        return true;

    std::lock_guard<std::mutex> aGuard(g_aUserSettingsPersistenceMutex);
    return g_bUserSettingsPersistenceAvailable;
}

bool mayChangeUserSettings()
{
    return isUserSettingsOwner() || !isUserSettingsPersistenceAvailable();
}

void resetUserSettingsRoles()
{
    std::lock_guard<std::mutex> aGuard(g_aUserSettingsPersistenceMutex);
    g_aUserSettingsRoles.clear();
    g_bUserSettingsPersistenceAvailable = false;
}

void setUserConfigDir(const OUString& rUrl)
{
    std::lock_guard<std::mutex> aGuard(g_aUserConfigDirMutex);
    g_aUserConfigDir = rUrl;
}

OUString getUserConfigDir()
{
    std::lock_guard<std::mutex> aGuard(g_aUserConfigDirMutex);
    return g_aUserConfigDir;
}

static void (*pUserSettingsPersistedCallback)(void* data)(nullptr);
static void* pUserSettingsPersistedCallbackData(nullptr);

void setUserSettingsPersistedCallback(void (*callback)(void* data), void* data)
{
    pUserSettingsPersistedCallback = callback;
    pUserSettingsPersistedCallbackData = data;
}

/// Whether CONFIGURATION_LAYERS ends in a writable user layer, so that configmgr
/// persists every committed change itself. The apps run with one; the server
/// keeps the kit's configuration in memory.
static bool configurationHasWritableUserLayer()
{
    static const bool bWritable = []
    {
        OUString aLayers(u"${CONFIGURATION_LAYERS}"_ustr);
        rtl::Bootstrap::expandMacros(aLayers);
        for (sal_Int32 nIndex = 0; nIndex >= 0;)
        {
            std::u16string_view aUrl;
            if (o3tl::starts_with(o3tl::getToken(aLayers, 0, u' ', nIndex), u"user:", &aUrl))
            {
                // "!" is writable, "*" read-only, and no prefix means writable for
                // backwards compatibility (configmgr/source/components.cxx).
                return !o3tl::starts_with(aUrl, u"*");
            }
        }
        return false;
    }();
    return bWritable;
}

bool persistUserSettings()
{
    if (!isActive() || !isUserSettingsPersistenceAvailable())
        return false;

    // configmgr writes the user layer itself; a second copy under the user config
    // tree would be re-applied at the next start over whatever the user layer has
    // by then.
    if (configurationHasWritableUserLayer())
        return true;

    OUString aConfigDir = getUserConfigDir();
    if (aConfigDir.isEmpty())
    {
        SAL_WARN("comphelper", "No user config dir; cannot persist settings");
        return false;
    }

    if (!aConfigDir.endsWith("/"))
        aConfigDir += "/";

    try
    {
        css::configuration::Update::get(getProcessComponentContext())
            ->writeModifications(aConfigDir + "xcu/registrymodifications.xcu");
    }
    catch (const cpo::uno::Exception&)
    {
        TOOLS_WARN_EXCEPTION("comphelper", "failed to persist user settings");
        return false;
    }

    if (pUserSettingsPersistedCallback)
        pUserSettingsPersistedCallback(pUserSettingsPersistedCallbackData);
    return true;
}

void setSharedPresetsDir(const OUString& rUrl)
{
    std::lock_guard<std::mutex> aGuard(g_aSharedPresetsDirMutex);
    g_aSharedPresetsDir = rUrl;
}

OUString getSharedPresetsDir()
{
    std::lock_guard<std::mutex> aGuard(g_aSharedPresetsDirMutex);
    return g_aSharedPresetsDir;
}

bool isTiledPainting()
{
    return g_nTiledPaintingDocId != NoDocId;
}

bool isTiledPaintingOf(ViewShellDocId nDocId)
{
    return g_nTiledPaintingDocId != NoDocId && g_nTiledPaintingDocId == nDocId;
}

TiledPaintingGuard::TiledPaintingGuard(ViewShellDocId nDocId, bool bTiledPainting)
    : m_nPrevDocId(g_nTiledPaintingDocId)
{
    if (bTiledPainting)
        g_nTiledPaintingDocId = nDocId;
}

TiledPaintingGuard::~TiledPaintingGuard() { g_nTiledPaintingDocId = m_nPrevDocId; }

bool areDialogsSuppressed(ViewShellDocId nDocId)
{
    if (g_nDialogsSuppressedLoadDocId != NoDocId
        && (nDocId == NoDocId || nDocId == g_nDialogsSuppressedLoadDocId))
        return true;

    return g_aDialogsSuppressedDocIds.find(nDocId) != g_aDialogsSuppressedDocIds.end();
}

void setDialogsSuppressed(ViewShellDocId nDocId) { g_aDialogsSuppressedDocIds.insert(nDocId); }

void clearDialogsSuppressed(ViewShellDocId nDocId) { g_aDialogsSuppressedDocIds.erase(nDocId); }

SuppressDialogsLoadGuard::SuppressDialogsLoadGuard(ViewShellDocId nDocId)
    : m_nPrevDocId(g_nDialogsSuppressedLoadDocId)
{
    g_nDialogsSuppressedLoadDocId = nDocId;
}

SuppressDialogsLoadGuard::~SuppressDialogsLoadGuard()
{
    g_nDialogsSuppressedLoadDocId = m_nPrevDocId;
}

bool isDrawnFromVectors(ViewShellDocId nDocId)
{
    return g_aDrawnFromVectorsDocIds.find(nDocId) != g_aDrawnFromVectorsDocIds.end();
}

void setDrawnFromVectors(ViewShellDocId nDocId) { g_aDrawnFromVectorsDocIds.insert(nDocId); }

void clearDrawnFromVectors(ViewShellDocId nDocId) { g_aDrawnFromVectorsDocIds.erase(nDocId); }

bool isLabelApprovalRequired(ViewShellDocId nDocId)
{
    return g_aLabelApprovalDocIds.find(nDocId) != g_aLabelApprovalDocIds.end();
}

void setLabelApprovalRequired(ViewShellDocId nDocId) { g_aLabelApprovalDocIds.insert(nDocId); }

void clearLabelApprovalRequired(ViewShellDocId nDocId) { g_aLabelApprovalDocIds.erase(nDocId); }

void setIdleLayouting(bool bIdleLayouting)
{
    g_bIdleLayouting = bIdleLayouting;
}

void setDialogPainting(bool bDialogPainting)
{
    g_bDialogPainting = bDialogPainting;
}

bool isDialogPainting()
{
    return g_bDialogPainting;
}

void setDPIScale(double fDPIScale)
{
    g_fDPIScale = fDPIScale;
}

double getDPIScale()
{
    return g_fDPIScale;
}

void setRangeHeaders(bool bRangeHeaders)
{
    g_bRangeHeaders = bRangeHeaders;
}

bool isRangeHeaders()
{
    return g_bRangeHeaders;
}

void setSlideshowRendering(bool bSlideshowRendering)
{
    g_bSlideshowRendering = bSlideshowRendering;
}

bool isSlideshowRendering()
{
    return g_bSlideshowRendering;
}

void setVectorRendering(bool bVectorRendering)
{
    g_bVectorRendering = bVectorRendering;
}

bool isVectorRendering()
{
    return g_bVectorRendering;
}

void setCompatFlag(Compat flag) { g_eCompatFlags = static_cast<Compat>(g_eCompatFlags | flag); }

bool isCompatFlagSet(Compat flag) { return (g_eCompatFlags & flag) == flag; }

void resetCompatFlag() { g_eCompatFlags = Compat::none; }

void setLocale(const LanguageTag& rLanguageTag)
{
    g_aLanguageAndLocale.setLocale(rLanguageTag);
}

const LanguageTag& getLocale()
{
    const LanguageTag& rLocale = g_aLanguageAndLocale.getLocale();
    SAL_INFO_IF(rLocale.getLanguageType() == LANGUAGE_NONE, "comphelper.kit", "Locale not set");
    return rLocale;
}

void setLanguageTag(const LanguageTag& rLanguageTag)
{
    g_aLanguageAndLocale.setLanguage(rLanguageTag);
}

const LanguageTag& getLanguageTag()
{
    const LanguageTag& rLanguage = g_aLanguageAndLocale.getLanguage();
    SAL_INFO_IF(rLanguage.getLanguageType() == LANGUAGE_NONE, "comphelper.kit", "Language not set");
    return rLanguage;
}

void setLoadLanguageTag(const LanguageTag& rLanguageTag)
{
    g_aLanguageAndLocale.setLoadLanguage(rLanguageTag);
}

const LanguageTag& getLoadLanguageTag()
{
    return g_aLanguageAndLocale.getLoadLanguage();
}

bool isAllowlistedLanguage(const OUString& lang)
{
    if (!isActive())
        return true;

#if defined ANDROID || defined IOS
    (void) lang;
    return true;
#else
    static const std::vector<OUString> aAllowlist = [] {
        std::vector<OUString> aList;
        // coverity[tainted_data] - we trust the contents of this variable
        const char* pAllowlist = getenv("KIT_ALLOWLIST_LANGUAGES");
        if (pAllowlist)
        {
            std::stringstream stream(pAllowlist);
            std::string s;

            std::cerr << "Allowlisted languages: ";
            while (getline(stream, s, ' ')) {
                if (s.length() == 0)
                    continue;

                std::cerr << s << " ";
                aList.emplace_back(OStringToOUString(s, RTL_TEXTENCODING_UTF8));
            }
            std::cerr << std::endl;
        }
        else
        {
            aList.emplace_back("*"); // KIT_ALLOWLIST_LANGUAGES not defined, allow all
        }

        if (aList.empty())
            std::cerr << "No language allowlisted, turning off the language support." << std::endl;

        return aList;
    }();

    if (aAllowlist.empty())
        return false;

    if (aAllowlist.size() == 1 && aAllowlist[0] == "*")
        return true;

    for (const auto& entry : aAllowlist)
    {
        if (lang.startsWith(entry))
            return true;
        if (lang.startsWith(entry.replace('_', '-')))
            return true;
    }

    return false;
#endif
}

void setTimezone(bool isSet, std::u16string_view rTimezone)
{
    if (isSet)
    {
        // Set the given timezone, even if empty.
        OString aTZ = OUStringToOString(rTimezone, RTL_TEXTENCODING_UTF8);
        osl_setTimezone(aTZ.getStr());
    }
    else
    {
        // Unset and empty aren't the same.
        // When unset, it means default to the system configured timezone.
        osl_resetTimezone();
    }
}

static void (*pStatusIndicatorCallback)(void *data, statusIndicatorCallbackType type, int percent, const char* pText)(nullptr);
static void *pStatusIndicatorCallbackData(nullptr);

void setStatusIndicatorCallback(void (*callback)(void *data, statusIndicatorCallbackType type, int percent, const char* pText), void *data)
{
    pStatusIndicatorCallback = callback;
    pStatusIndicatorCallbackData = data;
}

void statusIndicatorStart(const OUString& sText)
{
    if (pStatusIndicatorCallback)
        pStatusIndicatorCallback(pStatusIndicatorCallbackData, statusIndicatorCallbackType::Start, 0, sText.toUtf8().getStr());
}

void statusIndicatorSetValue(int percent)
{
    if (pStatusIndicatorCallback)
        pStatusIndicatorCallback(pStatusIndicatorCallbackData, statusIndicatorCallbackType::SetValue, percent, nullptr);
}

void statusIndicatorFinish()
{
    if (pStatusIndicatorCallback)
        pStatusIndicatorCallback(pStatusIndicatorCallbackData, statusIndicatorCallbackType::Finish, 0, nullptr);
}

void setAnyInputCallback(const std::function<bool(void*, int)>& pAnyInputCallback, void* pData,
                         const std::function<int()>& pMostUrgentPriorityGetter)
{
    g_pAnyInputCallback = pAnyInputCallback;
    g_pAnyInputCallbackData = pData;
    g_pMostUrgentPriorityGetter = pMostUrgentPriorityGetter;
}

bool anyInput()
{
    bool bRet = false;

    // Ignore input events during background save.
    if (!g_bForkedChild && g_pAnyInputCallback && g_pAnyInputCallbackData)
    {
        int nMostUrgentPriority;
        if (g_bIdleLayouting)
        {
            // Report idle priority instead of querying the scheduler.  Various unrelated tasks
            // (timers, paint idles) may be queued at high priority, which would cause the COKit
            // client to not interrupt, preventing the idle layout from stopping.
            nMostUrgentPriority = static_cast<int>(TaskPriority::DEFAULT_IDLE);
        }
        else
        {
            nMostUrgentPriority = g_pMostUrgentPriorityGetter();
        }
        bRet = g_pAnyInputCallback(g_pAnyInputCallbackData, nMostUrgentPriority);
    }

    return bRet;
}

void setFileSaveDialogCallback(const std::function<void(const char*, char*, size_t)>& pFileSaveDialogCallback)
{
    g_pFileSaveDialogCallback = pFileSaveDialogCallback;
}

bool fileSaveDialog(const OUString& rSuggested, OUString& rResult)
{
    if (!g_pFileSaveDialogCallback)
    {
        return false;
    }

    OString aSuggested = rSuggested.toUtf8();
    char aResult[PATH_MAX];
    g_pFileSaveDialogCallback(aSuggested.getStr(), aResult, PATH_MAX);
    rResult = OUString::fromUtf8(aResult);
    return true;
}

void setRevealInFileManagerCallback(const std::function<void(const char*)>& pRevealInFileManagerCallback)
{
    g_pRevealInFileManagerCallback = pRevealInFileManagerCallback;
}

bool canRevealInFileManager()
{
    return static_cast<bool>(g_pRevealInFileManagerCallback);
}

void revealInFileManager(const OUString& rURI)
{
    if (!g_pRevealInFileManagerCallback)
        return;

    OString aURI = rURI.toUtf8();
    g_pRevealInFileManagerCallback(aURI.getStr());
}

// The key is a document URL; callers pass a canonical main URL (this library is
// below tools, so it can't normalize URLs itself - see the header).
void setOriginalDocumentUrl(const OUString& rWorkingUrl, const OUString& rOriginalUrl)
{
    g_aOriginalDocumentUrls[rWorkingUrl] = rOriginalUrl;
}

void clearOriginalDocumentUrl(const OUString& rWorkingUrl)
{
    g_aOriginalDocumentUrls.erase(rWorkingUrl);
}

OUString getOriginalDocumentUrl(const OUString& rWorkingUrl)
{
    std::map<OUString, OUString>::const_iterator it = g_aOriginalDocumentUrls.find(rWorkingUrl);
    return it == g_aOriginalDocumentUrls.end() ? OUString() : it->second;
}

void setViewSetter(const std::function<void(int)>& pViewSetter)
{
    g_pViewSetter = pViewSetter;
}

void setView(int nView)
{
    if (!g_pViewSetter)
    {
        return;
    }

    g_pViewSetter(nView);
}

void setViewGetter(const std::function<int()>& pViewGetter)
{
    g_pViewGetter = pViewGetter;
}

int getView()
{
    if (!g_pViewGetter)
    {
        return -1;
    }

    return g_pViewGetter();
}

ViewShellDocId getDocId()
{
    return g_nCurrentDocId;
}

void setDocId(ViewShellDocId nDocId)
{
    g_nCurrentDocId = nDocId;
}

void setInitialClientVisibleArea(const awt::Rectangle& rClientVisibleArea)
{
    g_aInitialClientVisibleArea = rClientVisibleArea;
}

const awt::Rectangle & getInitialClientVisibleArea() { return g_aInitialClientVisibleArea; }

} // namespace

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
