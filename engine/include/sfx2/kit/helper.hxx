/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#ifndef INCLUDED_SFX2_LOKHELPER_HXX
#define INCLUDED_SFX2_LOKHELPER_HXX

#include <com/sun/star/ui/XAcceleratorConfiguration.hpp>
#include <cpo/security/XCertificate.hpp>
#include <com/sun/star/xml/crypto/XCertificateCreator.hpp>

#include <COKit/COKitTypes.hxx>
#include <vcl/IDialogRenderable.hxx>
#include <vcl/ITiledRenderable.hxx>
#include <vcl/event.hxx>
#include <vcl/vclptr.hxx>
#include <vcl/window.hxx>
#include <sfx2/dllapi.h>
#include <sfx2/viewsh.hxx>
#include <tools/gen.hxx>
#include <cstddef>
#include <functional>
#include <rtl/strbuf.hxx>
#include <rtl/string.hxx>
#include <sal/log.hxx>
#include <list>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <boost/property_tree/ptree_fwd.hpp>

#define KIT_NOTIFY_LOG_TO_CLIENT 1

// A message goes to the client only if the log selector enables it
#define KIT_LOG_STREAM(level, salLevel, area, stream)                                              \
    do                                                                                             \
    {                                                                                              \
        if (sal_detail_log_report(salLevel, area) == SAL_DETAIL_LOG_ACTION_IGNORE)                 \
            break;                                                                                 \
        ::std::ostringstream kit_detail_stream;                                                    \
        kit_detail_stream << level << ':';                                                         \
        if (std::strcmp(level, "debug") != 0)                                                      \
            kit_detail_stream << area << ':';                                                      \
        const char* const where = SAL_WHERE;                                                       \
        kit_detail_stream << where << stream;                                                      \
        KitHelper::notifyLog(kit_detail_stream);                                                   \
    } while (false)

#if KIT_NOTIFY_LOG_TO_CLIENT > 0
#define KIT_INFO(area, stream) KIT_LOG_STREAM("info", SAL_DETAIL_LOG_LEVEL_INFO, area, stream)

#define KIT_WARN(area, stream) KIT_LOG_STREAM("warn", SAL_DETAIL_LOG_LEVEL_WARN, area, stream)

#else
#define KIT_INFO(area, stream) \
    SAL_INFO(area, stream) \

#define KIT_WARN(area, stream) \
    SAL_WARN(area, stream)

#endif

struct SFX2_DLLPUBLIC KitMouseEventData
{
    COKitMouseEventType meType;
    Point maPosition;
    int mnCount;
    MouseEventModifiers meModifiers;
    int mnButtons;
    int mnModifier;
    std::optional<Point> maLogicPosition;
    /// Whether the event can start or continue a drag-and-drop of the window's selection.
    bool mbKitDrag = false;

    KitMouseEventData(COKitMouseEventType eType, Point aPosition, int nCount, MouseEventModifiers eModifiers, int nButtons, int nModifier)
        : meType(eType)
        , maPosition(aPosition)
        , mnCount(nCount)
        , meModifiers(eModifiers)
        , mnButtons(nButtons)
        , mnModifier(nModifier)
    {}
};

/// Where a caret lies in text: the text frame or drawing object that holds it, the paragraph in
/// that, and the offset of the caret in the text of the paragraph.
struct KitCaretTextPosition
{
    sal_Int64 mnObject;
    sal_Int32 mnParagraph;
    sal_Int32 mnIndex;
    /// The offset of the other end of the selection in the same paragraph, or none when no text
    /// is selected there.
    std::optional<sal_Int32> moAnchorIndex = std::nullopt;
};

namespace com::sun::star::ui { struct ContextChangeEventObject; };
namespace tools { class JsonWriter; }
namespace com::sun::star::beans { struct PropertyValue; };

class SFX2_DLLPUBLIC KitHelper
{
public:
    /// Cap on the body text returned for extract_document_structure filter=text.
    /// Shared by the Writer and Calc extractors so both truncate at the same
    /// size. Must stay below the online MAX_AI_MESSAGE_LENGTH guard (100 KiB) so
    /// the result fits in one tool-loop message with room for the conversation.
    static constexpr sal_Int32 AIBodyTextMaxChars = 60 * 1024;

    /// Gets the short cut accelerators.
    static std::unordered_map<OUString, cpo::uno::Reference<css::ui::XAcceleratorConfiguration>>& getAcceleratorConfs();
    /// Create a new view shell from the current view frame.
    /// This assumes a single document is ever loaded.
    static int createView();
    /// Create a new view shell for the given DocId, for multi-document support.
    static int createView(int nDocId);
    /// Destroy a view shell from the global shell list.
    static void destroyView(int nId);
    /// Set a view shell as current one.
    static void setView(int nId);
    /// Determines if a call to setView() is in progress or not.
    static bool isSettingView();
    /// Set the edit mode for a document with callbacks disabled.
    static void setEditMode(int nMode, vcl::ITiledRenderable* pDoc);
    /// Get view shell with id
    static SfxViewShell* getViewOfId(int nId);
    /// Get view id of view shell
    static int getView(const SfxViewShell& rViewShell);
    /// Get the currently active view shell id
    static int getCurrentView();
    /// Get the number of views of the current DocId.
    static std::size_t getViewsCount(int nDocId);
    /// Get the number of docs
    static std::size_t getDocsCount();
    /// Get the most recently active viewId of the DocId.
    static int getViewId(int nDocId);
    /// Get viewIds of views of the DocId.
    static bool getViewIds(int nDocId, std::vector<int>& rIds);
    /// Set View Blocked for some uno commands
    static void setBlockedCommandList(int nViewId, const char* blockedCommandList);
    /// Get the document id for a view
    static int getDocumentIdOfView(int nViewId);
    /// Get the default language that should be used for views
    static const LanguageTag & getDefaultLanguage();
    /// Set language of the given view.
    static void setViewLanguage(int nId, const OUString& rBcp47LanguageTag);
    /// Set the default language for views.
    static void setDefaultLanguage(const OUString& rBcp47LanguageTag);
    /// Enable/Disable AT support for the given view.
    static void setAccessibilityState(int nId, bool nEnabled);
    // Set the readonly state of the view.
    static void setViewReadOnly(int nId, bool readOnly);
    // In readonly view, can user add / modify comments or not.
    static void setAllowChangeComments(int nId, bool allow);
    // In readonly view, can user accept / reject tracked changes or not.
    static void setAllowManageRedlines(int nId, bool allow);
    /// Get the language used by the loading view (used for all save operations).
    static const LanguageTag & getLoadLanguage();
    /// Set the locale for the given view.
    static void setViewLocale(int nId, const OUString& rBcp47LanguageTag);
    /// Get the device form factor that should be used for a new view.
    static KitDeviceFormFactor getDeviceFormFactor();
    /// Set the device form factor that should be used for a new view.
    static void setDeviceFormFactor(std::u16string_view rDeviceFormFactor);
    /// Set color preview state for the given view.
    static void setColorPreviewState(int nId, bool nEnabled);

    /// Set timezone of the given view.
    /// @isSet true to use @rTimezone, even if it's empty. Otherwise, no timezone.
    /// @rTimezone the value to set (which could be empty).
    static void setDefaultTimezone(bool isSet, const OUString& rTimezone);
    /// Get timezone of the given view. See @setDefaultTimezone.
    static std::pair<bool, OUString> getDefaultTimezone();
    /// Set the timezone of the given view.
    static void setViewTimezone(int nId, bool isSet, const OUString& rTimezone);
    /// Get the timezone of the given view.
    static std::pair<bool, OUString> getViewTimezone(int nId);

    /// Iterate over any view shell, except pThisViewShell, passing it to the f function.
    template<typename ViewShellType, typename FunctionType>
    static void forEachOtherView(ViewShellType* pThisViewShell, FunctionType f);

    /// Invoke the Kit callback of all other views showing the same document as pThisView, with a payload of rKey-rPayload.
    static void notifyOtherViews(const SfxViewShell* pThisView, COKitCallbackType eType, std::string_view rKey,
                                 const OString& rPayload);
    /// Invoke the Kit callback of all views except pThisView, with a JSON payload created from the given property tree.
    static void notifyOtherViews(const SfxViewShell* pThisView, COKitCallbackType eType,
                                 const boost::property_tree::ptree& rTree);
    /// Same as notifyOtherViews(), but works on a selected "other" view, not on all of them.
    static void notifyOtherView(const SfxViewShell& rThisView, SfxViewShell const* pOtherView,
                                COKitCallbackType eType, std::string_view rKey, const OString& rPayload);
    /// Same as notifyOtherViews(), the property-tree version, but works on a selected "other" view, not on all of them.
    static void notifyOtherView(const SfxViewShell& rThisView, SfxViewShell const* pOtherView,
                                COKitCallbackType eType, const boost::property_tree::ptree& rTree);
    /// Invoke the Kit callback of all views except pThisView, with a JSON payload that has the
    /// viewId, part and mode of pThisView, followed by the members that rFillPayload puts.
    static void notifyOtherViews(const SfxViewShell* pThisView, COKitCallbackType eType,
                                 const std::function<void(tools::JsonWriter&)>& rFillPayload);
    /// Same as notifyOtherViews(), the JsonWriter version, but works on a selected "other" view.
    static void notifyOtherView(const SfxViewShell& rThisView, SfxViewShell const* pOtherView,
                                COKitCallbackType eType,
                                const std::function<void(tools::JsonWriter&)>& rFillPayload);

    /// Emits a COKitCallbackType::STATE_CHANGED
    static void sendUnoStatus(const SfxViewShell* pShell, const SfxPoolItem* pItem);
    /**
     * Emits a COKitCallbackType::STATE_CHANGED to rOtherView: rOtherView and rThisView both want
     * to edit the text of one shape. The payload is
     *
     * { "commandName": ".uno:TextEditLocked",
     *   "state": { "viewId": ..., "part": "...", "mode": ..., "reason": "...", "event": ... } }
     *
     * - viewId, part and mode are those of rThisView, as in COKitCallbackType::VIEW_LOCK.
     * - reason is one of these:
     *   - "refused": rOtherView tried to edit the text of the shape, but rThisView edits it.
     *   - "takenover": rThisView took the text edit of the shape from rOtherView.
     *   - "requested": rThisView asks rOtherView to leave the text of the shape it edits.
     *   - "rejected": rThisView, which edits the text of the shape, goes on with it after
     *     rOtherView asked for it.
     *   - "returned": rThisView gave back the text edit of the shape that it took from
     *     rOtherView, and rOtherView edits the text again.
     * - event is a number that is different in each of these payloads.
     */
    static void notifyTextEditLocked(const SfxViewShell& rThisView, const SfxViewShell& rOtherView,
                                     std::string_view rReason);
    /// Emits a COKitCallbackType::WINDOW
    static void notifyWindow(const SfxViewShell* pThisView,
                             vcl::KitWindowId nWindowId,
                             std::u16string_view rAction,
                             const std::vector<vcl::KitPayloadItem>& rPayload = std::vector<vcl::KitPayloadItem>());
    /// Emits a COKitCallbackType::DOCUMENT_SIZE_CHANGED - if @bInvalidateAllParts - first invalidates all parts
    static void notifyDocumentSizeChanged(SfxViewShell const* pThisView, const OString& rPayload, vcl::ITiledRenderable* pDoc, bool bInvalidateAllParts = true);
    /// Emits a COKitCallbackType::DOCUMENT_SIZE_CHANGED for all views of the same document - if @bInvalidateAllParts - first invalidates all parts
    static void notifyDocumentSizeChangedAllViews(vcl::ITiledRenderable* pDoc, bool bInvalidateAllParts = true);
    /// Emits a COKitCallbackType::STATE_CHANGED for all views of the same document - with payload ".uno:CurrentPageResize"
    static void notifyCurrentPageSizeChangedAllViews(const vcl::ITiledRenderable* pDoc);
    /// Emits a COKitCallbackType::DOCUMENT_SIZE_CHANGED for all views of the same document with the same part
    static void notifyPartSizeChangedAllViews(vcl::ITiledRenderable* pDoc, int nPart);
    /// Tells every view of pDocShell that the vector content of the part with the id rPartId, in
    /// the page list nMode names, changed.
    static void notifyVectorPartChanged(const SfxObjectShell* pDocShell, const OString& rPartId,
                                        int nMode);
    /// Emits a COKitCallbackType::VECTOR_PART_IDS with rPayload for every view of pDocShell.
    static void notifyVectorPartIdsChanged(const SfxObjectShell* pDocShell,
                                           const OString& rPayload);
    /// Emits a COKitCallbackType::INVALIDATE_TILES for the given part on the views of
    /// the document. A null rectangle invalidates the whole part. When
    /// bSkipViewShowingPart is true the views currently showing that part are
    /// left out, because a view invalidates the part it displays through the
    /// normal paint path; pass false when the caller did not paint that part on
    /// the view showing it (for example an undo that repaints only the base
    /// sheet), so the view showing the part still gets invalidated.
    static void notifyInvalidationAllViews(vcl::ITiledRenderable* pDoc, int nPart,
                                           tools::Rectangle const* pRect,
                                           bool bSkipViewShowingPart = true);
    /// Emits a COKitCallbackType::INVALIDATE_TILES for the given part and rectangle on the
    /// views of the document whose current edit mode is nMode. A null rectangle invalidates
    /// the whole part. When bSkipViewShowingPart is true the views currently showing that part
    /// are left out.
    static void notifyInvalidationViewsInMode(vcl::ITiledRenderable* pDoc, int nPart, int nMode,
                                              tools::Rectangle const* pRect,
                                              bool bSkipViewShowingPart = false);
    /// Emits a COKitCallbackType::INVALIDATE_VISIBLE_CURSOR
    static void notifyCursorInvalidation(SfxViewShell const* pThisView, tools::Rectangle const * pRect, bool bControlEvent, int windowID);
    /// Emits a COKitCallbackType::INVALIDATE_TILES, but tweaks it according to setOptionalFeatures() if needed.
    static void notifyInvalidation(SfxViewShell const* pThisView, int nPart, tools::Rectangle const *);
    /// Emits a COKitCallbackType::INVALIDATE_TILES, but tweaks it according to setOptionalFeatures() if needed
    /// uses the Part reported by pThisView
    static void notifyInvalidation(SfxViewShell const* pThisView, tools::Rectangle const *);
    /// Notifies all views with the given type and payload.
    static void notifyAllViews(COKitCallbackType eType, const OString& rPayload);

    /// Builds the ".uno:ModifiedStatus=true" or "...=false" state-change payload.
    static OString makeModifiedStatusPayload(bool bModified);

    /// Notify about the editing context change.
    static void notifyContextChange(const css::ui::ContextChangeEventObject& rEvent);

    /// Emits an COKitCallbackType::VIEW_RENDER_STATE
    static void notifyViewRenderState(SfxViewShell const* pViewShell, vcl::ITiledRenderable* pDoc);

    // Notify about the given type needing an update.
    static void notifyUpdate(SfxViewShell const* pViewShell, COKitCallbackType eType);
    // Notify about the given type needing a per-viewid update.
    static void notifyUpdatePerViewId(SfxViewShell const& rViewShell, COKitCallbackType eType);
    /// Same as notifyUpdatePerViewId(), pTargetShell will be notified, relevant viewId in pViewShell,
    /// pSourceView->getKitPayload() will be called to get the data.
    static void notifyUpdatePerViewId(SfxViewShell const& rTargetShell, SfxViewShell const* pViewShell,
        SfxViewShell const& rSourceShell, COKitCallbackType eType);
    // Notify other views about the given type needing a per-viewid update.
    static void notifyOtherViewsUpdatePerViewId(SfxViewShell const* pViewShell, COKitCallbackType eType);

    static OString makePayloadJSON(const SfxViewShell* pThisView, int nViewId, std::string_view rKey, const OString& rPayload);
    /// Makes a COKitCallbackType::INVALIDATE_VISIBLE_CURSOR payload. bDropPosition is true when the
    /// cursor marks where a dragged selection would be dropped. roTextPosition adds the "object",
    /// "paragraph" and "index" of the caret, and "anchorParagraph" and "anchorIndex" when text is
    /// selected.
    static OString makeVisCursorInvalidation(int nViewId, std::string_view rRectangle,
                                             bool bMispelledWord = false, const OString& rHyperlink = ""_ostr,
                                             int nEditorViewId = -1, bool bDropPosition = false,
                                             const std::optional<KitCaretTextPosition>& roTextPosition
                                                 = std::nullopt);

    static OString makeViewCursorInvalidation(const SfxViewShell* pThisView, int nViewId,
                                              std::string_view rRectangle, int nEditorViewId = -1);

    /// Helper for posting async key event
    static void postKeyEventAsync(const VclPtr<vcl::Window> &xWindow,
                                  COKitKeyEventType eType, int nCharCode, int nKeyCode,
                                  int nRepeat = 0);

    /// Helper for posting input event
    static void postExtTextEventAsync(const VclPtr<vcl::Window> &xWindow,
                                      COKitExtTextInputType eType, const OUString &rText);

    /// Helper for posting async mouse event
    static void postMouseEventAsync(const VclPtr<vcl::Window> &xWindow, KitMouseEventData const & rKitMouseEventData);

    /// A special value to signify 'infinity'.
    /// This value is chosen such that sal_Int32 will not overflow when manipulated.
    static const tools::Long MaxTwips = 1e9;

    /// Helper for diagnosing run-time problems
    static void dumpState(rtl::OStringBuffer &rState);

    /// Process the mouse event in the currently active in-place component (if any).
    /// Returns true if the event has been processed, and no further processing is necessary.
    static bool testInPlaceComponentMouseEventHit(SfxViewShell* pViewShell,
                                                  COKitMouseEventType eType, int nX,
                                                  int nY, int nCount, int nButtons, int nModifier,
                                                  double fScaleX, double fScaleY,
                                                  bool bNegativeX = false);

    static VclPtr<vcl::Window> getInPlaceDocWindow(SfxViewShell* pViewShell);

    /// Sends Network Access error to Kit. rHost is the host that is not an allowed data source.
    static void sendNetworkAccessError(std::string_view rAction, const OUString& rHost);

    static void notifyLog(const std::ostringstream& stream);

    /// Extracts base64 data inside begin/end markers.
    static std::string_view extractCertificate(std::string_view rCert);
    /// Takes a single CA certificate to add them to the list of trusted certificates.
    static cpo::uno::Reference<cpo::security::XCertificate> addCertificate(const cpo::uno::Reference<css::xml::crypto::XCertificateCreator>& xCertificateCreator, const cpo::uno::Sequence<sal_Int8>& rCert);
    /// Takes a CA chain (multiple certificates in base64 from inside begin/end markers)
    /// to add them to the list of trusted certificates.
    static void addCertificates(std::string_view rCerts);
    /// Parses a private key + certificate pair.
    static cpo::uno::Reference<cpo::security::XCertificate> getSigningCertificate(std::string_view rCert, std::string_view rKey);
    /// Ensure Author is that of pViewShell for a rCommand that need the current Author name
    static void ensureCommandAuthor(const SfxViewShell* pViewShell, std::u16string_view rCommand,
                                    std::vector<css::beans::PropertyValue>& rArguments);
    /// Decides if it's OK to call getCommandValues(rCommand).
    static bool supportsCommand(const KitParsedCommand& rCommand);
    /// Returns information about a given command in JSON format.
    static void getCommandValues(tools::JsonWriter& rJsonWriter, const KitParsedCommand& rCommand);
    /// Parses key-value parameters of rCommand.
    static std::map<OUString, OUString> parseCommandParameters(std::u16string_view rCommand);
    /// Registers function pointers in comphelper/ to set/get of the current COKit view.
    static void registerViewCallbacks();

    /// Dispatches the command a transform names, as {"name": ".uno:Name", "arguments": {...}}.
    /// Returns false when the command is not on the list the kit allows, and true once it has
    /// been dispatched.
    static bool dispatchUnoCommand(const boost::property_tree::ptree& tree);

private:
    static int createView(SfxViewFrame& rViewFrame, ViewShellDocId docId);
};

template<typename ViewShellType, typename FunctionType>
void KitHelper::forEachOtherView(ViewShellType* pThisViewShell, FunctionType f)
{
    SfxViewShell* pViewShell = SfxViewShell::GetFirst();
    while (pViewShell)
    {
        auto pOtherViewShell = dynamic_cast<ViewShellType*>(pViewShell);
        if (pOtherViewShell != nullptr && pOtherViewShell != pThisViewShell && pOtherViewShell->GetDocId() == pThisViewShell->GetDocId())
        {
            f(pOtherViewShell);
        }
        pViewShell = SfxViewShell::GetNext(*pViewShell);
    }
}

/// If Kit is active, switch to the language/locale of the provided shell and back on delete.
class SFX2_DLLPUBLIC SfxKitLanguageGuard
{
    bool m_bSetLanguage;
    const SfxViewShell* m_pOldShell;

public:
    SfxKitLanguageGuard(const SfxViewShell* pNewShell);
    ~SfxKitLanguageGuard();
};

/// If Kit is active, switch to the timezone of the current view and back to the default one on
/// delete. Work done inside the guard reads the clock the way the user of that view reads it.
class SFX2_DLLPUBLIC SfxKitTimezoneGuard
{
    bool m_bSetTimezone;

public:
    SfxKitTimezoneGuard();
    ~SfxKitTimezoneGuard();
};

typedef std::list<SfxViewShell*> ViewShellList;

/// Used to keep track of the last N views that text edited a document through an EditView
class SFX2_DLLPUBLIC KitEditViewHistory
{
public:
    typedef std::list<SfxViewShell*> ViewShellList;
    typedef std::unordered_map<int, ViewShellList> EditViewHistoryMap;

    static void Update(bool bRemove = false);
    static ViewShellList GetHistoryForDoc(ViewShellDocId aDocId);
    static ViewShellList GetSortedViewsForDoc(ViewShellDocId aDocId);
private:
    static EditViewHistoryMap maEditViewHistory;
};

#endif

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
