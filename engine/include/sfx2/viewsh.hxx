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
#ifndef INCLUDED_SFX2_VIEWSH_HXX
#define INCLUDED_SFX2_VIEWSH_HXX

#include <sal/config.h>
#include <memory>
#include <optional>
#include <sfx2/dllapi.h>
#include <sal/types.h>
#include <cpo/uno/Reference.h>
#include <svl/lstner.hxx>
#include <sfx2/shell.hxx>
#include <i18nlangtag/languagetag.hxx>
#include <vcl/IDialogRenderable.hxx>
#include <comphelper/errcode.hxx>
#include <o3tl/typed_flags_set.hxx>
#include <tools/link.hxx>
#include <vcl/vclptr.hxx>
#include <editeng/outliner.hxx>
#include <functional>
#include <unordered_set>
#include <unordered_map>
#include <vector>

#include <COKit/COKitTypesFwd.hxx>

class SfxTabPage;
class SfxBaseController;
namespace weld {
    class Container;
    class DialogController;
    class Window;
}
class KeyEvent;
class SvBorder;
class SdrView;
class SfxModule;
class SfxViewFrame;
class Printer;
class SfxPrinter;
class NotifyEvent;
class SfxInPlaceClient;
class CoKitCallbackInterface;
class KitDocumentFocusListener;
class SfxStoringHelper;
class Timer;
class VCLXPopupMenu;
class CalendarWrapper;
namespace rtl { class OStringBuffer; }
namespace vcl { class PrinterController; }

namespace com::sun::star::accessibility
{
class XAccessibleContext;
class XAccessibleText;
}
namespace com::sun::star::beans { struct PropertyValue; }
namespace com::sun::star::datatransfer::clipboard { class XClipboardListener; }
namespace com::sun::star::datatransfer::clipboard { class XClipboardNotifier; }
namespace com::sun::star::embed { class XEmbeddedObject; }
namespace com::sun::star::frame { class XController; }
namespace com::sun::star::frame { class XModel; }
namespace com::sun::star::ui { class XContextMenuInterceptor; }
namespace com::sun::star::ui { struct ContextMenuExecuteEvent; }
namespace com::sun::star::view { class XRenderable; }
namespace cpo::security { class XCertificate; }
namespace svtools { enum ColorConfigEntry : int; }
namespace svl::crypto { class CertificateOrName; }

enum class SfxPrinterChangeFlags
{
    NONE             = 0,
    PRINTER          = 1,  // without JOB SETUP => Temporary
    JOBSETUP         = 2,
    OPTIONS          = 4,
    CHG_ORIENTATION  = 8,
    CHG_SIZE         = 16
};
namespace o3tl
{
    template<> struct typed_flags<SfxPrinterChangeFlags> : is_typed_flags<SfxPrinterChangeFlags, 31> {};
}
#define SFX_PRINTER_ALL             (SfxPrinterChangeFlags::PRINTER | SfxPrinterChangeFlags::JOBSETUP | SfxPrinterChangeFlags::OPTIONS | SfxPrinterChangeFlags::CHG_ORIENTATION | SfxPrinterChangeFlags::CHG_SIZE)

#define SFX_PRINTERROR_BUSY          1

// "Verified" using www.apple.com and Netscape 3.01
#define DEFAULT_MARGIN_WIDTH 8
#define DEFAULT_MARGIN_HEIGHT 12


//  @[SfxViewShell-Flags]

enum class SfxViewShellFlags
{
    NONE              = 0x0000,
    HAS_PRINTOPTIONS  = 0x0010, /* Options-Button and Options-Dialog in PrintDialog */
    NO_NEWWINDOW      = 0x0100, /* Allow N View */
};
namespace o3tl
{
    template<> struct typed_flags<SfxViewShellFlags> : is_typed_flags<SfxViewShellFlags, 0x0110> {};
}

/*  [Description]

    The SfxViewShell flags control the behavior of SfxViewShell for the
    duration of its lifetime. They are defined in the constructor of
    <SfxViewShell>.
*/

enum class KitDeviceFormFactor
{
    UNKNOWN     = 0,
    DESKTOP     = 1,
    TABLET      = 2,
    MOBILE      = 3
};

class SfxViewFactory;
#define SFX_DECL_VIEWFACTORY(Class) \
private: \
    static std::unique_ptr<SfxViewFactory> s_pFactory; \
public: \
    static SfxViewShell  *CreateInstance(SfxViewFrame& rFrame, SfxViewShell *pOldView); \
    static void           RegisterFactory( SfxInterfaceId nPrio ); \
    static SfxViewFactory*Factory() { return s_pFactory.get(); } \
    static void           InitFactory()

#define SFX_IMPL_NAMED_VIEWFACTORY(Class, AsciiViewName) \
    std::unique_ptr<SfxViewFactory> Class::s_pFactory; \
    SfxViewShell* Class::CreateInstance(SfxViewFrame& rFrame, SfxViewShell *pOldView) \
    { return new Class(rFrame, pOldView); } \
    void Class::RegisterFactory( SfxInterfaceId nPrio ) \
    { \
        assert(!s_pFactory && "initialising this twice will leak memory"); \
        s_pFactory = std::make_unique<SfxViewFactory>(&CreateInstance,nPrio,AsciiViewName); \
        InitFactory(); \
    } \
    void Class::InitFactory()

#define SFX_VIEW_REGISTRATION(DocClass) \
            DocClass::Factory().RegisterViewFactory( *Factory() )

template<class T> bool checkSfxViewShell(const SfxViewShell& pShell)
{
    return dynamic_cast<const T*>(&pShell) != nullptr;
}

typedef std::unordered_map<OUString, std::pair<Color, int>> StylesSpotlightColorMap;

/// The part of a page holding a paragraph
enum class SfxParagraphArea
{
    Body,
    Header,
    Footer,
    Footnote,
    Endnote
};

/// A comment on a paragraph, by its range in the accessible text of the paragraph
struct SfxParagraphComment
{
    sal_Int32 nStart;
    sal_Int32 nEnd;
    sal_uInt32 nId;
    OUString aAuthor;
    OUString aText;

    bool operator==(const SfxParagraphComment&) const = default;
};

/// A content control, as the client of the Kit reads it
struct SfxContentControl
{
    OUString aType; // e.g. "checkbox", see SwAccessibleParagraph::GetContentControls()
    OUString aAlias;
    bool bChecked;
    bool bPlaceholder; // the content is the placeholder text

    bool operator==(const SfxContentControl&) const = default;
};

/// A content control in a paragraph, by the range of its content in the accessible text of the
/// paragraph
struct SfxParagraphContentControl : SfxContentControl
{
    sal_Int32 nStart;
    sal_Int32 nEnd;

    bool operator==(const SfxParagraphContentControl&) const = default;
};

/// An object anchored to a paragraph or to one of its characters, not as a character, by the
/// position of its anchor in the accessible text of the paragraph
struct SfxParagraphObject
{
    sal_Int32 nPosition;
    cpo::uno::Reference<css::accessibility::XAccessibleContext> xContext;
    // its own name, as .uno:JumpToMark takes it, not the title in its accessible name
    OUString aObjectName;
};

/// A cell of a sheet, by its column and row index
struct SfxCellPosition
{
    sal_Int32 nCol = 0;
    sal_Int32 nRow = 0;
};

/**
 * One SfxViewShell more or less represents one edit window for a document, there can be multiple
 * ones for a single opened document (SfxObjectShell).
 */
class SFX2_DLLPUBLIC SfxViewShell: public SfxShell, public SfxListener, public OutlinerViewShell, public vcl::ICOKitNotifier
{
friend class SfxViewFrame;
friend class SfxBaseController;
friend class SfxPrinterController;

    std::unique_ptr<struct SfxViewShell_Impl>   pImpl;
    SfxViewFrame&               rFrame;
    VclPtr<vcl::Window>         pWindow;
    bool                        bNoNewWindow;
    bool                        mbPrinterSettingsModified;
    LanguageTag                 maKitLanguageTag;
    LanguageTag                 maKitLocale;
    std::unique_ptr<CalendarWrapper> mpCalendar;
    KitDeviceFormFactor         maKitDeviceFormFactor;
    bool                        mbLOKAccessibilityEnabled;
    rtl::Reference<KitDocumentFocusListener>   mpKitDocumentFocusListener;
    std::unordered_set<OUString>    mvLOKBlockedCommandList;
    OUString maKitTimezone;
    OUString maKitAuthor;
    ::Color maKitFocusRingColor;
    bool maKitIsTimezoneSet;
    bool                        mbLOKColorPreviewEnabled;

    /// Used for async export
    std::shared_ptr<SfxStoringHelper> m_xHelper;

    StylesSpotlightColorMap ParaStylesSpotlightColorMap;
    StylesSpotlightColorMap CharStylesSpotlightColorMap;

protected:
    virtual void                Activate(bool IsMDIActivate) override;
    virtual void                Deactivate(bool IsMDIActivate) override;

    virtual void                InnerResizePixel( const Point &rOfs, const Size &rSize, bool inplaceEditModeChange );
    virtual void                OuterResizePixel( const Point &rOfs, const Size &rSize );
    virtual void                SetZoomFactor( double fZoomX, double fZoomY );

    virtual void                Move();

    virtual void                Notify( SfxBroadcaster& rBC, const SfxHint& rHint ) override;

public:
    // Iteration
    SAL_RET_MAYBENULL static SfxViewShell* GetFirst( bool bOnlyVisible = true, const std::function<bool ( const SfxViewShell& )>& isViewShell = nullptr );
    SAL_RET_MAYBENULL static SfxViewShell* GetNext( const SfxViewShell& rPrev,
                   bool bOnlyVisible = true,
                   const std::function<bool ( const SfxViewShell& )>& isViewShell = nullptr );
    SAL_RET_MAYBENULL static SfxViewShell* Current();
    [[nodiscard]] static bool IsCurrentKitViewReadOnly();
    [[nodiscard]] static bool IsCurrentKitMobilePhone();

    SAL_RET_MAYBENULL static SfxViewShell* Get( const cpo::uno::Reference< css::frame::XController>& i_rController );

    // Initialize Constructors/Destructors
                                SFX_DECL_INTERFACE(SFX_INTERFACE_SFXVIEWSH)

private:
    /// SfxInterface initializer.
    static void InitInterface_Impl();

    KitDocumentFocusListener& GetKitDocumentFocusListener();
    const KitDocumentFocusListener& GetKitDocumentFocusListener() const;
    DECL_DLLPRIVATE_LINK(KitLayoutFinishedHdl, Timer*, void);
    bool kitReadOnlyView : 1 = false; // When true, this is a COKit readonly view
    bool allowChangeComments : 1 = false; // Allow editing comments in readonly view mode
    bool allowManageRedlines : 1 = false; // Allow accepting/rejecting changes in readonly view mode
    bool mbDying : 1 = false; // When true, this view shell is about to be deleted

public:

                                SfxViewShell( SfxViewFrame& rFrame, SfxViewShellFlags nFlags );
    virtual                     ~SfxViewShell() override;

    /// Informs the view shell that it'll be deleted before the main loop processes the next user
    /// input.
    void SetDying() { mbDying = true; }
    /// True once the view shell is marked for deletion.
    bool IsDying() const { return mbDying; }

    SfxInPlaceClient*           GetIPClient() const;
    SfxInPlaceClient*           GetUIActiveClient() const;
    SfxInPlaceClient*           FindIPClient( const cpo::uno::Reference < css::embed::XEmbeddedObject >&  xObj, vcl::Window *pObjParentWin ) const;

    virtual ErrCode             DoVerb(sal_Int32 nVerb);

    void                        OutplaceActivated( bool bActive );
    virtual void                UIActivating( SfxInPlaceClient* pClient );
    virtual void                UIDeactivated( SfxInPlaceClient* pClient );

    void                        JumpToMark( const OUString& rMark );
    void                        VisAreaChanged();

    void                        SetKitReadOnlyView(bool readOnlyView) { kitReadOnlyView = readOnlyView; };
    bool                        IsKitReadOnlyView() const { return kitReadOnlyView; };
    /// Called after the COKit read-only state of this view changed.
    virtual void                KitReadOnlyViewChanged() {}
    void                        SetAllowChangeComments(bool allow) { allowChangeComments = allow; }
    bool                        IsAllowChangeComments() const { return allowChangeComments; }
    void                        SetAllowManageRedlines(bool allow) { allowManageRedlines = allow; }
    bool                        IsAllowManageRedlines() const { return allowManageRedlines; }

    // Misc

    /**
     * Initialize is called after the frame has been loaded and the controller
     * has been set.  By the time this is called the document has been fully
     * imported.
     * @param bOnlyASample used by some dialogs to avoid constructing monster strings e.g. in calc
     */
    virtual bool                PrepareClose( bool bUI = true );
    virtual OUString            GetSelectionText( bool bCompleteWords = false, bool bOnlyASample = false );
    virtual bool HasSelection(bool bMustHaveText) const;
    virtual SdrView*            GetDrawView() const;

    void                        AddSubShell( SfxShell& rShell );
    void                        RemoveSubShell( SfxShell *pShell=nullptr );
    SfxShell*                   GetSubShell( sal_uInt16 );

    virtual       SfxShell*     GetFormShell()       { return nullptr; };
    virtual const SfxShell*     GetFormShell() const { return nullptr; };

    // ICOKitNotifier
    virtual void                notifyWindow(vcl::KitWindowId nKitWindowId, const OUString& rAction, const std::vector<vcl::KitPayloadItem>& rPayload = std::vector<vcl::KitPayloadItem>()) const override;
    virtual OString             dumpNotifyState() const override;

    // Focus, KeyInput, Cursor
    virtual void                ShowCursor( bool bOn = true );
    virtual bool                KeyInput( const KeyEvent &rKeyEvent );
    bool                        Escape();

    // Viewing Interface
    vcl::Window*                GetWindow() const { return pWindow; }
    weld::Window*               GetFrameWeld() const;
    void                        SetWindow( vcl::Window *pViewPort );
    const SvBorder&             GetBorderPixel() const;
    void                        SetBorderPixel( const SvBorder &rBorder );
    void                        InvalidateBorder();

    /*  [Description]

        This method returns a reference to the <SfxViewFrame> Instance in which
        this SfxViewShell is displayed. This is the instance that was passed
        on in the constructor. It is guaranteed that the returned reference
        is a valid SfxViewFrame instance.

        [Cross-reference]

        <SfxShell::GetFrame()const>
    */
    SfxViewFrame& GetViewFrame() const
    {
        return rFrame;
    }

    // Printing Interface
    virtual SfxPrinter*         GetPrinter( bool bCreate = false );
    virtual sal_uInt16          SetPrinter( SfxPrinter *pNewPrinter, SfxPrinterChangeFlags nDiffFlags = SFX_PRINTER_ALL );
    virtual bool                HasPrintOptionsPage() const;
    virtual std::unique_ptr<SfxTabPage>  CreatePrintOptionsPage(weld::Container* pPage, weld::DialogController* pController, const SfxItemSet &rOptions);
    Printer*                    GetActivePrinter() const;

    // Working set
    virtual void                WriteUserData( OUString&, bool bBrowse = false );
    virtual void                ReadUserData( const OUString&, bool bBrowse = false );
    virtual void                WriteUserDataSequence ( cpo::uno::Sequence < css::beans::PropertyValue >& );
    virtual void                ReadUserDataSequence ( const cpo::uno::Sequence < css::beans::PropertyValue >& );
    virtual void                QueryObjAreaPixel( tools::Rectangle& rRect ) const;

    virtual SfxObjectShell*     GetObjectShell() override;

    /** retrieves the document which shall be considered the "current document" when the frame is active

        The default implementation simply returns the XModel of the associated SfxObjectShell. You will rarely
        need to overwrite this behavior.
    */
    virtual cpo::uno::Reference< css::frame::XModel >
                                GetCurrentDocument() const;

    /** forwards the current document, as returned by ->GetCurrentDocument, to SfxObjectShell::SetWorkingDocument
    */
    void                        SetCurrentDocument() const;

    /** get an XRenderable instance that can render this document
    */
    virtual cpo::uno::Reference< css::view::XRenderable > GetRenderable();


    virtual void                MarginChanged();
    const Size&                 GetMargin() const;
    void                        SetMargin( const Size& );
    void                        DisconnectAllClients();
    bool                        NewWindowAllowed() const            { return !bNoNewWindow; }
    void                        SetNewWindowAllowed( bool bSet )    { bNoNewWindow = !bSet; }

    void                        SetController( SfxBaseController* pController );
    cpo::uno::Reference<css::frame::XController> GetController() const;

    bool                        TryContextMenuInterception(const rtl::Reference<VCLXPopupMenu>& rIn,
                                                           const OUString& rMenuIdentifier,
                                                           rtl::Reference<VCLXPopupMenu>& rOut,
                                                           css::ui::ContextMenuExecuteEvent aEvent);
    bool                        TryContextMenuInterception(const rtl::Reference<VCLXPopupMenu>&,
                                                           const OUString& rMenuIdentifier,
                                                           css::ui::ContextMenuExecuteEvent aEvent);

    void                        ExecPrint( const cpo::uno::Sequence < css::beans::PropertyValue >&, bool, bool );
    // Like ExecPrint(), but only sets up for printing. Use Printer::ExecutePrintJob() and Printer::FinishPrintJob() afterwards.
    void                        StartPrint( const cpo::uno::Sequence < css::beans::PropertyValue >&, bool, bool );
    const std::shared_ptr< vcl::PrinterController >& GetPrinterController() const;

    void                        AddRemoveClipboardListener( const cpo::uno::Reference < css::datatransfer::clipboard::XClipboardListener>&, bool );
    cpo::uno::Reference< css::datatransfer::clipboard::XClipboardNotifier > GetClipboardNotifier() const;

    SAL_DLLPRIVATE SfxInPlaceClient* GetUIActiveIPClient_Impl() const;
    SAL_DLLPRIVATE void AddContextMenuInterceptor_Impl( const cpo::uno::Reference < css::ui::XContextMenuInterceptor >& xInterceptor );
    SAL_DLLPRIVATE void RemoveContextMenuInterceptor_Impl( const cpo::uno::Reference < css::ui::XContextMenuInterceptor >& xInterceptor );
    SAL_DLLPRIVATE bool GlobalKeyInput_Impl( const KeyEvent &rKeyEvent );

    SAL_DLLPRIVATE void NewIPClient_Impl( SfxInPlaceClient *pIPClient );
    SAL_DLLPRIVATE void IPClientGone_Impl( SfxInPlaceClient const *pIPClient );
    SAL_DLLPRIVATE void ResetAllClients_Impl( SfxInPlaceClient const *pIP );

    SAL_DLLPRIVATE void SetPrinter_Impl( VclPtr<SfxPrinter>& pNewPrinter );

    SAL_DLLPRIVATE SfxBaseController*   GetBaseController_Impl() const;

    // Shell Interface
    SAL_DLLPRIVATE void ExecPrint_Impl(SfxRequest &);
    SAL_DLLPRIVATE void ExecMisc_Impl(SfxRequest &);
    SAL_DLLPRIVATE void GetState_Impl(SfxItemSet&);
    SAL_DLLPRIVATE void CheckIPClient_Impl(SfxInPlaceClient const *, const tools::Rectangle&);
    SAL_DLLPRIVATE void PushSubShells_Impl( bool bPush=true );
    SAL_DLLPRIVATE void PopSubShells_Impl() { PushSubShells_Impl( false ); }
    SAL_DLLPRIVATE bool ExecKey_Impl(const KeyEvent& aKey);

    /// Set up a more efficient internal callback instead of COKitCallback.
    void setCOKitViewCallback(CoKitCallbackInterface* pCallback);
    CoKitCallbackInterface* getCOKitViewCallback() const;
    /// dump view state for diagnostics
    void dumpCOKitViewState(rtl::OStringBuffer &rState);
    /// Invokes the registered callback, if there are any.
    virtual void viewCallback(COKitCallbackType eType, const OString& pPayload) const override;
    virtual void viewCallbackWithViewId(COKitCallbackType eType, const OString& pPayload, int nViewId) const override;
    /// Sends rPayload as a clicked hyperlink, unless rURL has an exotic protocol.
    void sendHyperlinkClicked(const OUString& rURL, const OString& rPayload) const;
    /// Sends rURL as a clicked hyperlink, unless it has an exotic protocol.
    void sendHyperlinkClicked(const OUString& rURL) const;
    virtual void viewInvalidateTilesCallback(const tools::Rectangle* pRect, int nPart, int nMode) const override;
    virtual void viewUpdatedCallback(COKitCallbackType eType) const override;
    virtual void viewUpdatedCallbackPerViewId(COKitCallbackType eType, int nViewId, int nSourceViewId) const override;
    // Tells the view's callback handler that the vector content of the part with the given
    // id changed, in the page list the mode names. The id is the page GUID.
    void viewVectorPartChanged(const OString& rPartId, int nMode) const;
    /// A text edit running in this view shows something other than it did, which is every
    /// keystroke. Only what the edit shows changed, not the shapes around it. The default
    /// does nothing, so a document type that mirrors no edit needs no override.
    virtual void textEditContentChanged() {}
    // Performs any pending calls to viewInvalidateTilesCallback() as necessary.
    virtual void flushPendingKitInvalidateTiles();
    virtual void viewAddPendingInvalidateTiles() override;
    // Returns current payload for nType, after viewUpdatedCallback() or
    // viewUpdatedCallbackPerViewId() were called. If no payload should
    // be generated, the ignore flag should be set.
    virtual std::optional<OString> getKitPayload(COKitCallbackType eType, int nViewId) const;

    /// Set if we are doing tiled searching.
    void setTiledSearching(bool bTiledSearching);
    /// The 0-based index of the part the view sits on.
    virtual int getPart() const;
    /// The identifier of the part the view sits on: the page's GUID as a braced string for a
    /// presentation or drawing document, the part's index in decimal form otherwise.
    virtual OString getPartId() const;
    /// See COKitDocument::getEditMode().
    virtual int getEditMode() const;
    virtual void dumpAsXml(xmlTextWriterPtr pWriter) const;
    /// See OutlinerViewShell::GetViewShellId().
    ViewShellId GetViewShellId() const override;

    /// Get the DocId used by Mobile COKit to load multiple documents.
    ViewShellDocId GetDocId() const override;

    /// ICOKitNotifier.
    virtual bool hasKitClient() const override;
    /// ICOKitNotifier.
    virtual ViewShellDocId getKitDocId() const override;
    /// ICOKitNotifier.
    virtual bool acceptsViewCallback(COKitCallbackType eType) const override;

    /** Says whether the client of this view wants payloads of the given kind.
     *
     * A kind the client does not want is dropped before it is built, whichever of the callbacks
     * would have carried it.
     */
    void setCallbackWanted(COKitCallbackType eType, bool bWanted);

    /** Says that the client of this view draws the document from the objects it holds, rather
     * than from the bitmap tiles the view paints.
     */
    void setDrawsFromObjects(bool bDrawsFromObjects);
    /// See setDrawsFromObjects().
    bool drawsFromObjects() const;

    /** Says that the client of this view moves the cell cursor and selects cells by itself.
     */
    void setKitLocalCellCursor(bool bLocal);
    /// See setKitLocalCellCursor().
    bool isKitLocalCellCursor() const;
    /// ICOKitNotifier. Emits a COKitCallbackType::INVALIDATE_TILES.
    virtual void notifyInvalidation(tools::Rectangle const *) const override;
    /// ICOKitNotifier.
    virtual void notifyCursorInvalidation(tools::Rectangle const *, bool bControlEvent, int windowID) const override;

    /// See OutlinerViewShell::NotifyOtherViews().
    void NotifyOtherViews(COKitCallbackType eType, const OString& rKey, const OString& rPayload) override;
    /// See OutlinerViewShell::NotifyOtherView().
    void NotifyOtherView(OutlinerViewShell* pOtherShell, COKitCallbackType eType, const OString& rKey, const OString& rPayload) override;
    /// Ask this view to send its cursor position to pViewShell.
    virtual void NotifyCursor(SfxViewShell* /*pViewShell*/) const;
    /// Context names of the structures that enclose the current selection,
    /// ordered from innermost to outermost. An empty list means the current
    /// selection sits directly in the document body.
    virtual std::vector<OUString> GetParentContextNames() const { return {}; }
    /// Where a new view can perform some update/initialization soon after the callback has been registered.
    virtual void afterCallbackRegistered();
    /// See OutlinerViewShell::GetEditWindowForActiveOLEObj().
    virtual vcl::Window* GetEditWindowForActiveOLEObj() const override;
    /// See OutlinerViewShell::GetActiveOLEObjBoundingBox().
    virtual tools::Rectangle GetActiveOLEObjBoundingBox() const override;
    /// Get a color config color from this view
    virtual ::Color GetColorConfigColor(svtools::ColorConfigEntry nColorType) const;

    /// Set the COKit language of this view.
    void SetKitLanguageTag(const OUString& rBcp47LanguageTag);
    /// Get the COKit language of this view.
    const LanguageTag& GetKitLanguageTag() const { return maKitLanguageTag; }
    /// Enable/Disable COKit AT support for this view.
    void SetKitAccessibilityState(bool bEnabled);
    /// Get COKit AT support state for this view.
    bool GetKitAccessibilityState() const { return mbLOKAccessibilityEnabled; }
    /// Set COKit color preview state for this view.
    void SetKitColorPreviewState(bool bEnabled);
    /// Return COKit color preview state for this view.
    bool IsKitColorPreviewEnabled() const { return mbLOKColorPreviewEnabled; }

    /// Get the COKit timezone of this view. See @SetKitTimezone.
    std::pair<bool, OUString> GetKitTimezone() const
    {
        return { maKitIsTimezoneSet, maKitTimezone };
    }

    /// Set the COKit timezone of this view.
    /// @isSet true to use @rTimezone, even if it's empty. Otherwise, no timezone.
    /// @rTimezone the value to set (which could be empty).
    void SetKitTimezone(bool isSet, const OUString& rTimezone)
    {
        maKitIsTimezoneSet = isSet;
        maKitTimezone = rTimezone;
    }

    /// The server-provided author name supplied by the client when this view
    /// was initialized. Empty when the client supplied none.
    const OUString& GetKitAuthor() const { return maKitAuthor; }
    /// Set the server-provided author name of this view.
    void SetKitAuthor(const OUString& rAuthor) { maKitAuthor = rAuthor; }

    /// COL_AUTO when the client of this view named no colour.
    const ::Color& GetKitFocusRingColor() const { return maKitFocusRingColor; }
    void SetKitFocusRingColor(const ::Color& rColor) { maKitFocusRingColor = rColor; }

    /// Set the COKit locale of this view.
    void SetKitLocale(const OUString& rBcp47LanguageTag);
    /// Get the COKit locale of this view.
    const LanguageTag& GetKitLocale() const { return maKitLocale; }
    /// Get the COKit calendar of this view.
    CalendarWrapper& GetKitCalendar();
    /// Check if the Kit client is running on a desktop machine.
    bool isKitDesktop() const { return maKitDeviceFormFactor == KitDeviceFormFactor::DESKTOP; }
    /// Check if the Kit client is running on a tablet.
    bool isKitTablet() const  { return maKitDeviceFormFactor == KitDeviceFormFactor::TABLET; }
    /// Check if the Kit client is running on a mobile device.
    bool isKitMobilePhone() const { return maKitDeviceFormFactor == KitDeviceFormFactor::MOBILE; }

    virtual tools::Rectangle getKitVisibleArea() const { return tools::Rectangle(); }
    /** Set the cell cursor of this view, or with an anchor, select the cells
        from it to that cell. */
    virtual void setKitCellCursor(sal_Int32 /*nPart*/, const SfxCellPosition& /*rCell*/,
                                  const SfxCellPosition* /*pAnchor*/)
    {
    }
    /// The comments on an accessible paragraph of this view, which the accessibility API lacks
    virtual std::vector<SfxParagraphComment>
    getKitParagraphComments(const cpo::uno::Reference<css::accessibility::XAccessibleText>&) const
    {
        return {};
    }
    /// The part of the page holding an accessible paragraph of this view, which the accessibility
    /// tree lacks for a paragraph in a text frame
    virtual SfxParagraphArea
    getKitParagraphArea(const cpo::uno::Reference<css::accessibility::XAccessibleText>&) const
    {
        return SfxParagraphArea::Body;
    }
    /// Whether an accessible paragraph of this view is laid out. The accessible text of a
    /// paragraph that is not laid out is empty.
    virtual bool
    isKitParagraphLaidOut(const cpo::uno::Reference<css::accessibility::XAccessibleText>&) const
    {
        return true;
    }
    /// The content controls in an accessible paragraph of this view, which the accessibility API
    /// lacks
    virtual std::vector<SfxParagraphContentControl> getKitParagraphContentControls(
        const cpo::uno::Reference<css::accessibility::XAccessibleText>&) const
    {
        return {};
    }
    /// The objects anchored to an accessible paragraph of this view or to its characters, which
    /// the accessibility tree has as children of the document, not of the paragraph
    virtual std::vector<SfxParagraphObject> getKitParagraphAnchoredObjects(
        const cpo::uno::Reference<css::accessibility::XAccessibleText>&) const
    {
        return {};
    }
    /// The content control holding an accessible object of this view, e.g. a picture control
    /// holding an image
    virtual std::optional<SfxContentControl> getKitObjectContentControl(
        const cpo::uno::Reference<css::accessibility::XAccessibleContext>&) const
    {
        return {};
    }
    /// The name of an accessible object of this view, which .uno:JumpToMark selects it by
    virtual OUString
    getKitObjectName(const cpo::uno::Reference<css::accessibility::XAccessibleContext>&) const
    {
        return {};
    }

    // Blocked Command view settings
    void setBlockedCommandList(const char* blockedCommandList);
    /// Takes the settings that a COKit client gives a view from rViewShell: the language, the
    /// locale, the timezone, read-only, whether comments and tracked changes may be changed, and
    /// the blocked commands.
    void TakeKitViewSettings(const SfxViewShell& rViewShell);
    bool isBlockedCommand(const OUString & command) const;
    /// Returns the blocked list entry that blocks the command, or an empty string. A listed
    /// command name blocks the command with any arguments after '?', and a listed command with
    /// arguments blocks that exact form.
    OUString getBlockedCommand(const OUString& rCommand) const;

    void SetStoringHelper(const std::shared_ptr<SfxStoringHelper>& xHelper) { m_xHelper = xHelper; }

    StylesSpotlightColorMap& GetStylesSpotlightParaColorMap() { return ParaStylesSpotlightColorMap; }
    StylesSpotlightColorMap& GetStylesSpotlightCharColorMap() { return CharStylesSpotlightColorMap; }

    std::string getA11yFocusedParagraph();
    int getA11yCaretPosition() const;
    bool setA11yCaretInTableCell(sal_Int32 nRow, sal_Int32 nCol, bool bEnd);
    void SetSigningCertificate(const svl::crypto::CertificateOrName& rCertificateOrName);
    const svl::crypto::CertificateOrName & GetSigningCertificate() const;

    // These are used for visual signing: SetSignPDFCertificate() is called when the signature
    // line is inserted, and GetSignPDFCertificate() is used by the signing code to get the already
    // selected certificate.
    void SetSignPDFCertificate(const svl::crypto::CertificateOrName& rCertificateOrName);
    svl::crypto::CertificateOrName GetSignPDFCertificate() const;
};

#endif // INCLUDED_SFX2_VIEWSH_HXX

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
