/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "kitclipboard.hxx"
#include <algorithm>
#include <cstdlib>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <comphelper/kit.hxx>
#include <comphelper/sequence.hxx>
#include <tools/lazydelete.hxx>
#include <vcl/remoteclipboard.hxx>
#include <vcl/svapp.hxx>
#include <sfx2/kit/helper.hxx>
#include <sfx2/objsh.hxx>
#include <sfx2/viewsh.hxx>
#include <COKit/COKit.hxx>
#include <sal/log.hxx>
#include <cppuhelper/supportsservice.hxx>
#include <comphelper/storagehelper.hxx>
#include <sot/exchange.hxx>
#include <sot/formats.hxx>
#include <svtools/htmltokn.h>
#include <svtools/parhtml.hxx>
#include <tools/ref.hxx>
#include <tools/stream.hxx>
#include <unotools/streamwrap.hxx>
#include <vcl/transfer.hxx>
#include <comphelper/diagnose_ex.hxx>
#include <comphelper/base64.hxx>
#include <comphelper/classids.hxx>
#include <cpo/uno/XComponentContext.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/embed/XStorage.hpp>
#include <com/sun/star/io/XInputStream.hpp>
#include <desktop/kitclipboard.hxx>

using namespace css;
using namespace ::cpo;
using namespace ::cpo::uno;

/* static */ osl::Mutex KitClipboardFactory::gMutex;
/* static */ bool KitClipboardFactory::gHasGlobalProvider = false;
namespace
{
using KitClipboardMap = std::unordered_map<int, rtl::Reference<KitClipboard>>;

// The registry is reached through a pointer with static storage duration and
// no destructor of its own, because it is asked for a clipboard while the
// process is exiting: SwDLL::~SwDLL runs from an exit handler and creates the
// system clipboard to drop its contents, see sw/source/uibase/app/swdll.cxx.
// An object that destroys itself would already be gone by then, and reading
// it would be undefined. The map is emptied on VCL deinit and can be freed
// explicitly; nothing recreates it during exit, so that late caller still
// finds the answer it expects.
tools::DeleteOnDeinit<KitClipboardMap>* gpClipboards = nullptr;

// The COKit ID of the current view's document if that document refuses link updates, else -1:
int currentRemoteDocumentId() {
    auto const view = SfxViewShell::Current();
    if (view == nullptr) {
        return -1;
    }
    auto const shell = view->GetObjectShell();
    if (shell == nullptr || !shell->LinkUpdatesRefused()) {
        return -1;
    }
    return view->GetDocId().get();
}
}

/* static */ KitClipboardMap* KitClipboardFactory::getClipboards()
{
    // gMutex is recursive, so callers that hold it already are fine.
    osl::MutexGuard aGuard(gMutex);

    if (!gpClipboards)
        gpClipboards = new tools::DeleteOnDeinit<KitClipboardMap>;

    // DeleteOnDeinit empties the map on VCL deinit and answers nullptr from
    // then on, which is what a caller during shutdown gets.
    return gpClipboards->get();
}

/* static */ void KitClipboardFactory::freeClipboards()
{
    osl::MutexGuard aGuard(gMutex);

    delete gpClipboards;
    gpClipboards = nullptr;
}

/* static */ void KitClipboardFactory::clearAllContentsAndFree()
{
    osl::MutexGuard aGuard(gMutex);

    // Deliberately does not build a registry only to free it again.
    if (gpClipboards)
    {
        if (KitClipboardMap* pClipboards = gpClipboards->get())
        {
            for (const auto& rPair : *pClipboards)
                rPair.second->setContents(nullptr, nullptr);
        }
        freeClipboards();
    }
}

rtl::Reference<KitClipboard> KitClipboardFactory::getClipboardForCurView()
{
    // (Read before taking gMutex, as it reads the current view:)
    int const remoteDocId = currentRemoteDocumentId();

    {
        osl::MutexGuard aGuard(gMutex);

        // The registry is gone once the kit has been destroyed, and empty once VCL has been
        // deinitialised. Answer with nothing, which creating the service turns into the
        // DeploymentException that such a caller already expects from a UNO on its way out.
        KitClipboardMap* pClipboards = getClipboards();
        if (!pClipboards)
            return {};

        if (gHasGlobalProvider)
        {
            if (remoteDocId != -1) {
                return getClipboardForDocument(remoteDocId, true);
            }

            // One clipboard for every view and document (the desktop app).
            return getSharedClipboard(*pClipboards);
        }
    }

    int nViewId = KitHelper::getCurrentView(); // currently active.

    osl::MutexGuard aGuard(gMutex);

    KitClipboardMap* pClipboards = getClipboards();
    if (!pClipboards)
        return {};

    auto it = pClipboards->find(nViewId);
    if (it != pClipboards->end())
    {
        SAL_INFO("kit", "Got clip: " << it->second.get() << " from " << nViewId);
        return it->second;
    }
    rtl::Reference<KitClipboard> xClip(new KitClipboard());
    xClip->setDocId(KitHelper::getDocumentIdOfView(nViewId));
    (*pClipboards)[nViewId] = xClip;
    SAL_INFO("kit", "Created clip: " << xClip.get() << " for viewId " << nViewId);
    return xClip;
}

rtl::Reference<KitClipboard> KitClipboardFactory::getSharedClipboard(
    std::unordered_map<int, rtl::Reference<KitClipboard>> & clipboards)
{
    auto it = clipboards.find(SHARED_VIEW_KEY);
    if (it != clipboards.end())
        return it->second;
    rtl::Reference<KitClipboard> xClip(new KitClipboard());
    clipboards[SHARED_VIEW_KEY] = xClip;
    SAL_INFO("kit", "Created shared clipboard " << xClip.get());
    return xClip;
}

rtl::Reference<KitClipboard> KitClipboardFactory::getGlobalClipboard() {
    {
        osl::MutexGuard const guard(gMutex);
        if (gHasGlobalProvider) {
            auto const clipboards = getClipboards();
            if (clipboards == nullptr) {
                return {};
            }
            return getSharedClipboard(*clipboards);
        }
    }
    return getClipboardForCurView();
}

rtl::Reference<KitClipboard> KitClipboardFactory::getClipboardForDocument(
    int docId, bool refusesLinkUpdates)
{
    {
        osl::MutexGuard const guard(gMutex);
        if (gHasGlobalProvider) {
            auto const clipboards = getClipboards();
            if (clipboards == nullptr) {
                return {};
            }
            auto const shared = getSharedClipboard(*clipboards);
            if (!refusesLinkUpdates) {
                return shared;
            }
            // (Keyed below every view ID, as those are not negative:)
            auto & clipboard = (*clipboards)[SHARED_VIEW_KEY + 1 + docId];
            if (!clipboard.is()) {
                clipboard = new KitClipboard(shared);
                clipboard->setDocId(docId);
                SAL_INFO(
                    "kit", "Created clipboard " << clipboard.get() << " of document " << docId);
            }
            return clipboard;
        }
    }
    return getClipboardForCurView();
}

void KitClipboardFactory::allowPlatformPaste(int docId) {
    rtl::Reference<KitClipboard> clipboard;
    {
        osl::MutexGuard const guard(gMutex);
        auto const clipboards = getClipboards();
        if (clipboards == nullptr) {
            return;
        }
        auto const i = clipboards->find(SHARED_VIEW_KEY + 1 + docId);
        if (i == clipboards->end()) {
            return;
        }
        clipboard = i->second;
    }
    clipboard->allowPlatformPaste();
}

rtl::Reference<KitClipboard> KitClipboardFactory::getExistingClipboardForView(int nViewId)
{
    osl::MutexGuard aGuard(gMutex);

    KitClipboardMap* pClipboards = getClipboards();
    if (!pClipboards)
        return {};
    auto it = pClipboards->find(nViewId);
    if (it != pClipboards->end())
        return it->second;
    return {};
}

void KitClipboardFactory::releaseClipboardForView(int nViewId)
{
    osl::MutexGuard aGuard(gMutex);

    if (gHasGlobalProvider)
        return; // the shared clipboard is process-global, not per-view

    KitClipboardMap* pClipboards = getClipboards();
    if (!pClipboards)
        return;

    auto it = pClipboards->find(nViewId);
    if (it != pClipboards->end())
    {
        SAL_INFO("kit", "Releasing clip: " << it->second.get() << " for destroyed " << nViewId);
        pClipboards->erase(it);
    }
}

void KitClipboardFactory::releaseClipboardsForDocument(int nDocId)
{
    osl::MutexGuard aGuard(gMutex);

    KitClipboardMap* pClipboards = getClipboards();
    if (!pClipboards)
        return;

    std::erase_if(*pClipboards,
                  [nDocId](const auto& rPair) { return rPair.second->getDocId() == nDocId; });
    SAL_INFO("kit", "Released clipboards for destroyed document " << nDocId);
}

void KitClipboardFactory::installGlobalProvider(const COKitClipboardProvider* pProvider)
{
    osl::MutexGuard aGuard(gMutex);

    KitClipboardMap* pClipboards = getClipboards();
    if (!pClipboards)
        return;

    if (pProvider)
    {
        gHasGlobalProvider = true;
        auto& xShared = (*pClipboards)[SHARED_VIEW_KEY];
        if (!xShared.is())
            xShared = new KitClipboard();
        xShared->setProvider(pProvider);
        SAL_INFO("kit", "Installed global clipboard provider; shared clipboard " << xShared.get());
    }
    else
    {
        if (pClipboards)
        {
            auto it = pClipboards->find(SHARED_VIEW_KEY);
            if (it != pClipboards->end())
            {
                it->second->setProvider(nullptr);
                pClipboards->erase(it);
            }
        }
        gHasGlobalProvider = false;
        SAL_INFO("kit", "Removed global clipboard provider; back to per-view clipboards");
    }
}

void KitClipboardFactory::flushSharedClipboard()
{
    rtl::Reference<KitClipboard> xShared;
    {
        osl::MutexGuard aGuard(gMutex);
        if (!gHasGlobalProvider)
            return;
        if (KitClipboardMap* pClipboards = getClipboards())
        {
            auto it = pClipboards->find(SHARED_VIEW_KEY);
            if (it != pClipboards->end())
                xShared = it->second;
        }
    }
    if (xShared.is())
        xShared->flushContents();
}

uno::Reference<cpo::uno::XInterface>
    KitClipboardFactory::createInstanceWithArguments(const Sequence<Any>& /* rArgs */)
{
    return { static_cast<cppu::OWeakObject*>(getClipboardForCurView().get()) };
}

void clearAllKitClipboardsContents()
{
    // Drops the references the clipboards hold and then the registry itself, so
    // that a test leaves nothing behind. A later request builds a new one.
    KitClipboardFactory::clearAllContentsAndFree();
}

KitClipboard::KitClipboard()
    : cppu::WeakComponentImplHelper<css::datatransfer::clipboard::XSystemClipboard,
                                    css::lang::XServiceInfo>(m_aMutex)
{
    // Encourage 'paste' menu items to always show up.
    uno::Reference<datatransfer::XTransferable> xTransferable(new KitTransferable());
    setContents(xTransferable, uno::Reference<datatransfer::clipboard::XClipboardOwner>());
}

KitClipboard::KitClipboard(rtl::Reference<KitClipboard> shared):
    cppu::WeakComponentImplHelper<css::datatransfer::clipboard::XSystemClipboard,
                                  css::lang::XServiceInfo>(m_aMutex),
    m_shared(std::move(shared))
{}

KitClipboard::~KitClipboard() { setProvider(nullptr); }

void KitClipboard::setProvider(const COKitClipboardProvider* pProvider)
{
    osl::MutexGuard aGuard(m_aMutex);
    if (pProvider)
        m_oProvider = *pProvider;
    else
        m_oProvider.reset();
}

void KitClipboard::flushContents()
{
    Reference<css::datatransfer::XTransferable> xTrans;
    {
        osl::MutexGuard aGuard(m_aMutex);
        xTrans = m_xTransferable;
    }
    if (!xTrans.is())
        return;

    // Pull every format once. For a lazy transferable (Writer, Impress) this
    // builds its own clip document, so it keeps working after its source
    // document is gone; a self-contained one (Calc) is unaffected.
    try
    {
        const auto aFlavors = xTrans->getTransferDataFlavors();
        for (const auto& rFlavor : aFlavors)
        {
            try
            {
                xTrans->getTransferData(rFlavor);
            }
            catch (const cpo::uno::Exception&)
            {
            }
        }
    }
    catch (const cpo::uno::Exception&)
    {
    }
}

Sequence<OUString> KitClipboard::getSupportedServiceNames_static()
{
    Sequence<OUString> aRet{ u"com.sun.star.datatransfer.clipboard.KitClipboard"_ustr };
    return aRet;
}

OUString KitClipboard::getImplementationName()
{
    return u"com.sun.star.datatransfer.KitClipboard"_ustr;
}

Sequence<OUString> KitClipboard::getSupportedServiceNames()
{
    return getSupportedServiceNames_static();
}

bool KitClipboard::supportsService(const OUString& ServiceName)
{
    return cppu::supportsService(this, ServiceName);
}

void KitClipboard::startPaste(Reference<css::datatransfer::XTransferable> const & transferable) {
    if (m_shared.is()) {
        osl::MutexGuard const guard(m_aMutex);
        m_pasted = transferable;
    } else {
        setContents(transferable, {});
    }
}

void KitClipboard::endPaste() {
    if (m_shared.is()) {
        osl::MutexGuard const guard(m_aMutex);
        m_pasted.clear();
    }
}

void KitClipboard::allowPlatformPaste() {
    // (Two seconds leave time for the paste command to travel from the page through the kit to
    // the dispatch, also when the engine is busy:)
    osl::MutexGuard const guard(m_aMutex);
    m_platformPasteEnd = std::chrono::steady_clock::now() + std::chrono::seconds(2);
}

bool KitClipboard::holdsAsLatestCopy(
    Reference<css::datatransfer::XTransferable> const & transferable)
{
    std::optional<COKitClipboardProvider> provider;
    {
        osl::MutexGuard const guard(m_aMutex);
        if (!transferable.is() || transferable != m_xTransferable) {
            return false;
        }
        provider = m_oProvider;
    }
    return !provider || (provider->ownsClipboard && provider->ownsClipboard());
}

Reference<css::datatransfer::XTransferable> KitClipboard::getPasteContents() {
    Reference<css::datatransfer::XTransferable> own;
    bool platform;
    {
        osl::MutexGuard const guard(m_aMutex);
        if (m_pasted.is()) {
            return m_pasted;
        }
        own = m_xTransferable;
        platform = std::chrono::steady_clock::now() < m_platformPasteEnd;
    }
    if (platform) {
        return m_shared->getContents();
    }
    // Only a copy made in this document, while it is the latest copy (so that a later copy
    // elsewhere is not pasted over by an older one from here), never what the platform holds:
    if (m_shared->holdsAsLatestCopy(own)) {
        return own;
    } else {
        return {};
    }
}

bool KitClipboard::hasContents() {
    auto const contents = m_shared.is() ? getPasteContents() : getContents();
    return contents.is() && contents->getTransferDataFlavors().hasElements();
}

Reference<css::datatransfer::XTransferable> KitClipboard::getContents()
{
    if (m_shared.is()) {
        // When there is nothing to paste, a placeholder that offers an empty text (so that the
        // documents, which cache whether there is anything to paste, keep pasting enabled for a
        // later paste key):
        auto const contents = getPasteContents();
        if (contents.is()) {
            return contents;
        } else {
            return new KitTransferable();
        }
    }

    // With a provider whose platform clipboard is no longer ours, paste from the
    // platform: the engine picks one format from the flavor list and pulls only
    // that one. When the platform still holds our own copy, fall through to the
    // in-memory transferable for full fidelity.
    if (m_oProvider && m_oProvider->getMimeTypes && m_oProvider->getDataForMimeType)
    {
        const bool bOurs = m_oProvider->ownsClipboard && m_oProvider->ownsClipboard();
        if (!bOurs)
            return new KitProviderTransferable(*m_oProvider);
    }
    return m_xTransferable;
}

void KitClipboard::setContents(
    const Reference<css::datatransfer::XTransferable>& xTrans,
    const Reference<css::datatransfer::clipboard::XClipboardOwner>& xClipboardOwner)
{
    osl::ClearableMutexGuard aGuard(m_aMutex);
    Reference<datatransfer::clipboard::XClipboardOwner> xOldOwner(m_aOwner);
    Reference<datatransfer::XTransferable> xOldContents(m_xTransferable);
    m_xTransferable = xTrans;
    // (The clipboard of a document that refuses link updates leaves the owner to the shared
    // clipboard, which tells it when it loses the ownership:)
    m_aOwner = m_shared.is()
        ? Reference<datatransfer::clipboard::XClipboardOwner>()
        : xClipboardOwner;

    std::vector<Reference<datatransfer::clipboard::XClipboardListener>> aListeners(m_aListeners);
    datatransfer::clipboard::ClipboardEvent aEv;
    aEv.Contents = m_xTransferable;
    SAL_INFO("kit", "Clip: " << this << " set contents to " << m_xTransferable);

    aGuard.clear();

    if (xOldOwner.is() && xOldOwner != xClipboardOwner)
        xOldOwner->lostOwnership(this, xOldContents);
    for (auto const& listener : aListeners)
    {
        listener->changedContents(aEv);
    }

    // A copy in a document that refuses link updates goes on to the shared clipboard (and so to
    // the platform), and this clipboard keeps it only to tell it apart from other copies there:
    if (m_shared.is()) {
        m_shared->setContents(xTrans, xClipboardOwner);
        return;
    }

    // Advertise here rather than from SfxClipboardChangeListener: the listener
    // can attach to the pre-Kit default clipboard before the per-view Kit
    // clipboard lands on the window frame, and then miss every real copy.
    if (!xTrans.is() || !comphelper::COKit::isActive() || !m_oProvider
        || !m_oProvider->advertiseToPlatform)
        return;

    std::vector<OString> aMimeTypes;
    bool bHasImagePng = false;
    bool bHasTextHtml = false;
    try
    {
        const auto aFlavors = xTrans->getTransferDataFlavors();
        aMimeTypes.reserve(aFlavors.getLength());
        for (const auto& rFlavor : aFlavors)
        {
            OString aMime = OUStringToOString(rFlavor.MimeType, RTL_TEXTENCODING_UTF8);
            // Match doc_getClipboard() behaviour: advertise UTF-8 not UTF-16
            if (aMime.startsWith("text/plain"))
                aMime = "text/plain;charset=utf-8"_ostr;
            if (aMime == "image/png")
                bHasImagePng = true;
            else if (aMime == "text/html")
                bHasTextHtml = true;
            aMimeTypes.push_back(aMime);
        }
    }
    catch (const cpo::uno::Exception&)
    {
        return;
    }

    if (aMimeTypes.empty())
        return;

    // A shape selection advertises PNG, but not HTML: advertise a wrapper.
    if (bHasImagePng && !bHasTextHtml)
        aMimeTypes.push_back("text/html"_ostr);

    std::vector<const char*> aPtrs;
    aPtrs.reserve(aMimeTypes.size() + 1);
    for (const auto& rMime : aMimeTypes)
        aPtrs.push_back(rMime.getStr());
    aPtrs.push_back(nullptr);
    m_oProvider->advertiseToPlatform(aPtrs.data());
}

void KitClipboard::addClipboardListener(
    const Reference<datatransfer::clipboard::XClipboardListener>& listener)
{
    osl::ClearableMutexGuard aGuard(m_aMutex);
    m_aListeners.push_back(listener);
}

void KitClipboard::removeClipboardListener(
    const Reference<datatransfer::clipboard::XClipboardListener>& listener)
{
    osl::ClearableMutexGuard aGuard(m_aMutex);
    std::erase(m_aListeners, listener);
}

namespace
{
/// Gets the MIME type of the ODF package in rPackage.
OUString ReadODFPackageMediaType(const cpo::uno::Sequence<sal_Int8>& rPackage)
{
    SvMemoryStream aStream(const_cast<sal_Int8*>(rPackage.getConstArray()), rPackage.getLength(),
                           StreamMode::READ);
    cpo::uno::Reference<css::io::XInputStream> xInput(
        new utl::OSeekableInputStreamWrapper(aStream));
    try
    {
        cpo::uno::Reference<css::embed::XStorage> xStorage(
            comphelper::OStorageHelper::GetStorageFromInputStream(xInput));
        cpo::uno::Reference<css::beans::XPropertySet> xProps(xStorage, cpo::uno::UNO_QUERY_THROW);
        OUString aMediaType;
        xProps->getPropertyValue(u"MediaType"_ustr) >>= aMediaType;
        return aMediaType;
    }
    catch (const cpo::uno::Exception&)
    {
        TOOLS_WARN_EXCEPTION("sw.docx", "ReadODFPackageMediaType");
        return {};
    }
}

/// Describes an ODF package: the SvGlobalName / type-name pair.
struct OdfDocInfo
{
    SvGlobalName aClassName;
    OUString aTypeName;
};


std::optional<OdfDocInfo> OdfMediaTypeToDocInfo(std::u16string_view aMediaType)
{
    if (aMediaType == u"application/vnd.oasis.opendocument.presentation")
        return OdfDocInfo{ SvGlobalName(SO3_SIMPRESS_CLASSID_60), u"StarImpress 8"_ustr };
    if (aMediaType == u"application/vnd.oasis.opendocument.text")
        return OdfDocInfo{ SvGlobalName(SO3_SW_CLASSID_60), u"StarWriter 8"_ustr };
    if (aMediaType == u"application/vnd.oasis.opendocument.spreadsheet")
        return OdfDocInfo{ SvGlobalName(SO3_SC_CLASSID_60), u"StarCalc 8"_ustr };
    if (aMediaType == u"application/vnd.oasis.opendocument.graphics")
        return OdfDocInfo{ SvGlobalName(SO3_SDRAW_CLASSID_60), u"StarDraw 8"_ustr };
    return std::nullopt;
}

/// Reads the data-coolxml attribute off the first <img> tag of an HTML input.
class CoolXmlHtmlReader final : public HTMLParser
{
public:
    CoolXmlHtmlReader(SvStream& rIn)
        : HTMLParser(rIn)
    {
        SetSrcEncoding(RTL_TEXTENCODING_UTF8);
    }

    const OUString& GetCoolXml() const { return m_aCoolXml; }

    void NextToken(HtmlTokenId nToken) override
    {
        if (nToken != HtmlTokenId::IMAGE || !m_aCoolXml.isEmpty())
            return;
        for (const HTMLOption& rOpt : GetOptions())
        {
            if (rOpt.GetToken() == HtmlOptionId::UNKNOWN
                && rOpt.GetTokenString().equalsIgnoreAsciiCase(u"data-coolxml"))
            {
                m_aCoolXml = rOpt.GetString();
                return;
            }
        }
    }

private:
    OUString m_aCoolXml;
};
}

KitTransferable::KitTransferable(const OUString& sMimeType,
                                 const cpo::uno::Sequence<sal_Int8>& aSequence)
{
    m_aContent.reserve(1);
    m_aFlavors = cpo::uno::Sequence<css::datatransfer::DataFlavor>(1);
    initFlavourFromMime(m_aFlavors.getArray()[0], sMimeType);

    cpo::uno::Any aContent;
    if (m_aFlavors[0].DataType == cppu::UnoType<OUString>::get())
    {
        auto pText = reinterpret_cast<const char*>(aSequence.getConstArray());
        aContent <<= OUString(pText, aSequence.getLength(), RTL_TEXTENCODING_UTF8);
    }
    else
        aContent <<= aSequence;
    m_aContent.push_back(aContent);
}

/// Use to ensure we have some dummy content on the clipboard to allow a 1st 'paste'
KitTransferable::KitTransferable()
{
    m_aContent.reserve(1);
    m_aFlavors = cpo::uno::Sequence<css::datatransfer::DataFlavor>(1);
    initFlavourFromMime(m_aFlavors.getArray()[0], u"text/plain"_ustr);
    cpo::uno::Any aContent;
    aContent <<= OUString();
    m_aContent.push_back(aContent);
}

void KitTransferable::initFlavourFromMime(css::datatransfer::DataFlavor& rFlavor,
                                          OUString aMimeType)
{
    vcl::remoteclipboard::initFlavourFromMime(rFlavor, std::move(aMimeType));
}

KitTransferable::KitTransferable(std::span<const COKitClipboardItem> aItems,
                                 bool bSynthesizeMarkdown)
{
    const size_t nInCount = aItems.size();
    m_aContent.reserve(nInCount);
    m_aFlavors = cpo::uno::Sequence<css::datatransfer::DataFlavor>(nInCount);
    auto p_aFlavors = m_aFlavors.getArray();
    std::optional<size_t> oPlainIdx;
    std::optional<size_t> oHtmlIdx;
    bool bHasMarkdown = false;
    for (size_t i = 0; i < nInCount; ++i)
    {
        const COKitClipboardItem& rItem = aItems[i];
        initFlavourFromMime(p_aFlavors[i], OUString::fromUtf8(rItem.aMimeType));

        cpo::uno::Any aContent;
        if (m_aFlavors[i].DataType == cppu::UnoType<OUString>::get())
            aContent <<= OUString(rItem.aData.data(), rItem.aData.size(), RTL_TEXTENCODING_UTF8);
        else
            aContent <<= cpo::uno::Sequence<sal_Int8>(
                reinterpret_cast<const sal_Int8*>(rItem.aData.data()), rItem.aData.size());
        m_aContent.push_back(aContent);

        if (!oPlainIdx && m_aFlavors[i].MimeType == "text/plain;charset=utf-16")
            oPlainIdx = i;
        else if (m_aFlavors[i].MimeType == "text/markdown")
            bHasMarkdown = true;
        else if (!oHtmlIdx && m_aFlavors[i].MimeType == "text/html")
            oHtmlIdx = i;
    }

    if (bSynthesizeMarkdown && oPlainIdx && !bHasMarkdown)
    {
        // We have plain text data, offer the possibility to parse it as markdown.
        sal_Int32 nFlavorsSize = m_aFlavors.getLength();
        m_aFlavors.realloc(nFlavorsSize + 1);
        datatransfer::DataFlavor& rFlavors = m_aFlavors.getArray()[nFlavorsSize];
        rFlavors.MimeType = u"text/markdown"_ustr;
        rFlavors.HumanPresentableName = u"text/markdown"_ustr;
        rFlavors.DataType = cppu::UnoType<OUString>::get();
        m_aContent.push_back(m_aContent[*oPlainIdx]);
    }

    // If we have HTML, see if we also have ODF inside it.
    if (!oHtmlIdx)
    {
        return;
    }

    const std::vector<char>& rHtml = aItems[*oHtmlIdx].aData;
    SvMemoryStream aStream(const_cast<char*>(rHtml.data()), rHtml.size(), StreamMode::READ);
    tools::SvRef<CoolXmlHtmlReader> xReader(new CoolXmlHtmlReader(aStream));
    xReader->CallParser();
    const OUString aCoolXml = xReader->GetCoolXml();
    if (aCoolXml.isEmpty())
    {
        return;
    }

    cpo::uno::Sequence<sal_Int8> aDecoded;
    comphelper::Base64::decode(aDecoded, aCoolXml);
    if (!aDecoded.hasElements())
    {
        return;
    }

    // We have ODF, offer it as well.
    const OUString aEmbedMime
        = SotExchange::GetFormatMimeType(SotClipboardFormatId::EMBED_SOURCE);
    const sal_Int32 nFlavorsSize = m_aFlavors.getLength();
    m_aFlavors.realloc(nFlavorsSize + 1);
    initFlavourFromMime(m_aFlavors.getArray()[nFlavorsSize], aEmbedMime);
    cpo::uno::Any aAny;
    aAny <<= aDecoded;
    m_aContent.push_back(aAny);


    // Also generate the matching object descriptor to specifies the component.
    const OUString aMediaType = ReadODFPackageMediaType(aDecoded);
    const std::optional<OdfDocInfo> oInfo = OdfMediaTypeToDocInfo(aMediaType);
    if (!oInfo)
        return;

    TransferableObjectDescriptor aObjDesc;
    aObjDesc.maClassName = oInfo->aClassName;
    aObjDesc.maTypeName = oInfo->aTypeName;
    SvMemoryStream aObjDescStm(1024, 1024);
    WriteTransferableObjectDescriptor(aObjDescStm, aObjDesc);
    cpo::uno::Sequence<sal_Int8> aObjDescBytes(
        static_cast<const sal_Int8*>(aObjDescStm.GetData()),
        static_cast<sal_Int32>(aObjDescStm.Tell()));
    const OUString aObjDescMime
        = SotExchange::GetFormatMimeType(SotClipboardFormatId::OBJECTDESCRIPTOR)
          + ";classname=\"" + oInfo->aClassName.GetHexName()
          + "\";typename=\"" + oInfo->aTypeName + "\"";
    const sal_Int32 nFlavorsSize2 = m_aFlavors.getLength();
    m_aFlavors.realloc(nFlavorsSize2 + 1);
    initFlavourFromMime(m_aFlavors.getArray()[nFlavorsSize2], aObjDescMime);
    cpo::uno::Any aObjDescAny;
    aObjDescAny <<= aObjDescBytes;
    m_aContent.push_back(aObjDescAny);
}

cpo::uno::Any KitTransferable::getTransferData(const datatransfer::DataFlavor& rFlavor)
{
    assert(m_aContent.size() == static_cast<size_t>(m_aFlavors.getLength()));
    for (size_t i = 0; i < m_aContent.size(); ++i)
    {
        if (m_aFlavors[i].MimeType == rFlavor.MimeType)
        {
            if (m_aFlavors[i].DataType != rFlavor.DataType)
                SAL_WARN("kit", "Horror type mismatch!");
            return m_aContent[i];
        }
    }
    return {};
}

cpo::uno::Sequence<datatransfer::DataFlavor> KitTransferable::getTransferDataFlavors()
{
    return m_aFlavors;
}

bool KitTransferable::isDataFlavorSupported(const datatransfer::DataFlavor& rFlavor)
{
    return std::find_if(std::cbegin(m_aFlavors), std::cend(m_aFlavors),
                        [&rFlavor](const datatransfer::DataFlavor& i) {
                            return i.MimeType == rFlavor.MimeType && i.DataType == rFlavor.DataType;
                        })
           != std::cend(m_aFlavors);
}

KitProviderTransferable::KitProviderTransferable(const COKitClipboardProvider& rProvider)
    : m_aProvider(rProvider)
{
    std::vector<datatransfer::DataFlavor> aFlavors;
    if (m_aProvider.getMimeTypes)
    {
        std::vector<std::string> aMimeTypes = m_aProvider.getMimeTypes();
        for (size_t i = 0; i < aMimeTypes.size(); ++i)
        {
            datatransfer::DataFlavor aFlavor;
            KitTransferable::initFlavourFromMime(aFlavor, OUString::fromUtf8(aMimeTypes[i]));

            // Several platform types can map to one flavor (the plain-text
            // variants); keep the first.
            const bool bSeen = std::any_of(aFlavors.begin(), aFlavors.end(),
                                           [&aFlavor](const datatransfer::DataFlavor& r)
                                           { return r.MimeType == aFlavor.MimeType; });
            if (!bSeen)
                aFlavors.push_back(aFlavor);
        }
    }
    m_aFlavors = comphelper::containerToSequence(aFlavors);
}

cpo::uno::Any KitProviderTransferable::getTransferData(const datatransfer::DataFlavor& rFlavor)
{
    auto itCache = m_aCache.find(rFlavor.MimeType);
    if (itCache != m_aCache.end())
        return itCache->second;

    if (!m_aProvider.getDataForMimeType)
        return {};

    // The provider speaks the wire MIME; the engine flavor for text carries the
    // UTF-16 variant, so ask for UTF-8 back.
    const bool bText = rFlavor.DataType == cppu::UnoType<OUString>::get();
    OString aWireMime = OUStringToOString(rFlavor.MimeType, RTL_TEXTENCODING_UTF8);
    if (aWireMime.startsWith("text/plain"))
        aWireMime = "text/plain;charset=utf-8"_ostr;

    // Reading the platform clipboard can re-enter the source document (its own
    // advertise pulls a format through getClipboard, which makes its view
    // current). Restore the current view afterwards so the running paste stays
    // on its own view.
    const int nSavedView = KitHelper::getCurrentView();

    std::vector<char> aData;
    const bool bOk = m_aProvider.getDataForMimeType(aWireMime.getStr(), &aData);

    if (nSavedView >= 0 && KitHelper::getCurrentView() != nSavedView)
        KitHelper::setView(nSavedView);

    cpo::uno::Any aRet;
    if (bOk)
    {
        if (bText)
            aRet <<= OUString(aData.data(), aData.size(), RTL_TEXTENCODING_UTF8);
        else
            aRet <<= cpo::uno::Sequence<sal_Int8>(reinterpret_cast<const sal_Int8*>(aData.data()), aData.size());
    }

    m_aCache.emplace(rFlavor.MimeType, aRet);
    return aRet;
}

cpo::uno::Sequence<datatransfer::DataFlavor> KitProviderTransferable::getTransferDataFlavors()
{
    return m_aFlavors;
}

bool
KitProviderTransferable::isDataFlavorSupported(const datatransfer::DataFlavor& rFlavor)
{
    return std::any_of(std::cbegin(m_aFlavors), std::cend(m_aFlavors),
                       [&rFlavor](const datatransfer::DataFlavor& i)
                       { return i.MimeType == rFlavor.MimeType && i.DataType == rFlavor.DataType; });
}

extern "C" SAL_DLLPUBLIC_EXPORT cpo::uno::XInterface*
desktop_KitClipboard_get_implementation(cpo::uno::XComponentContext*,
                                        cpo::uno::Sequence<cpo::uno::Any> const& /*args*/)
{
    SolarMutexGuard aGuard;

    rtl::Reference<KitClipboard> xClipboard = KitClipboardFactory::getClipboardForCurView();
    if (xClipboard.is())
        xClipboard->acquire();
    return static_cast<cppu::OWeakObject*>(xClipboard.get());
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
