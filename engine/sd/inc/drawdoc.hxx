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

#include <com/sun/star/text/WritingMode.hpp>
#include <rtl/string.hxx>
#include <svl/style.hxx>
#include <svx/fmmodel.hxx>
#include <unotools/charclass.hxx>
#include <vcl/prntypes.hxx>
#include <xmloff/autolayout.hxx>

#include <vector>
#include <memory>
#include <optional>
#include <string_view>
#include <map>
#include <utility>

#include "sddllapi.h"
#include "pres.hxx"
#include "stlpool.hxx"
#include "sdpage.hxx"

namespace com::sun::star::xml::dom { class XNode; }
namespace editeng { class SvxFieldItemUpdater; }
namespace vcl { class Font; }
namespace com::sun::star::presentation { class XPresentation; }
class SdOutliner;
class Timer;
class SfxObjectShell;
class SdPage;
class SdAnimationInfo;
class SdSoundLink;
class SdStyleSheetPool;
class SfxMedium;
class SvxSearchItem;
class EditStatus;
class Point;
class SdTransferable;
class SdCustomShowList;
class SdUndoGroup;
class SdrObject;
struct SvxDocumentBullet;
class SdStyleSheetBulletWatcher;
class Idle;
class Outliner;
class SdrOutliner;
class SdrPage;
class SdrPageObj;
class SdrTextObj;
namespace tools { class Rectangle; }
class SfxItemPool;
class Size;
class SdXImpressDocument;
enum class COKitCallbackType;

namespace sd
{
class DrawDocShell;
#ifndef SV_DECL_DRAW_DOC_SHELL_DEFINED
#define SV_DECL_DRAW_DOC_SHELL_DEFINED
typedef rtl::Reference<DrawDocShell> DrawDocShellRef;
#endif
class UndoManager;
class ShapeList;
class FrameView;
class SlideLinkManager;
class SlideSectionManager;
class SlideShow;
}

class ImpDrawPageListWatcher;
class ImpMasterPageListWatcher;

struct StyleReplaceData
{
    SfxStyleFamily  nFamily;
    SfxStyleFamily  nNewFamily;
    OUString        aName;
    OUString        aNewName;
};

enum class DocCreationMode
{
    New,
    Loaded
};

namespace sd
{
    struct PresentationSettings
    {
        OUString maPresPage;
        bool mbAll;
        bool mbEndless;
        bool mbCustomShow;
        bool mbManual;
        bool mbMouseVisible;
        bool mbMouseAsPen;
        bool mbLockedPages;
        bool mbAlwaysOnTop;
        bool mbFullScreen;
        bool mbAnimationAllowed;
        sal_Int32 mnPauseTimeout;
        bool mbShowPauseLogo;
        bool mbInteractive;

        PresentationSettings();
    };
}

/**
 * Type aliases for commonly used data structures
 */
typedef std::vector<OUString> PageNameList;            // List of page/bookmark names
typedef std::vector<OUString> SlideLayoutNameList;     // List of slide layout names
typedef std::map<OUString, sal_Int32> SlideLayoutMap;  // Map of slide layout names to indices
typedef std::map<OUString, std::shared_ptr<model::Theme>> ThemeMap; // Map of theme names to theme objects

/**
 * Context for style sheet transfers during page operations
 *
 * This structure contains all data required for transferring styles (graphic, cell, table)
 * between documents or pages. It maintains collections of styles that need to be
 * transferred and manages pointers to source and destination style sheet pools.
 */
struct StyleTransferContext
{
    // Style collections to be transferred
    StyleSheetCopyResultVector aGraphicStyles;  // Graphic styles to be transferred
    StyleSheetCopyResultVector aCellStyles;     // Cell styles to be transferred
    XStyleVector aTableStyles;                  // Table styles to be transferred
    OUString aRenameString;                     // String for style renaming operations
    // The graphic styles of the source that came over under another name, because the style of
    // their name here gives an object another look: the name in the source and the name here.
    std::map<OUString, OUString> aRenamedGraphicStyles;

    // Layout information
    SlideLayoutMap aSlideLayouts;               // Layouts to be transferred
    ThemeMap aThemes;                           // Themes to be transferred

    // Style sheet pools (optional, set by the caller)
    SdStyleSheetPool* pSourceStyleSheetPool;    // Source style sheet pool
    SdStyleSheetPool* pDestStyleSheetPool;      // Destination style sheet pool

    StyleTransferContext()
        : pSourceStyleSheetPool(nullptr)
        , pDestStyleSheetPool(nullptr)
    {}

    // Constructor with style sheet pools
    StyleTransferContext(SdStyleSheetPool* pSource, SdStyleSheetPool* pDest)
        : pSourceStyleSheetPool(pSource)
        , pDestStyleSheetPool(pDest)
    {}

};

/**
 * Options for inserting bookmarks as pages
 *
 * This structure defines all parameters for controlling how pages/bookmarks
 * are inserted into documents. It covers operations like linking, replacing,
 * and various flags to control the behavior during page insertion.
 */
struct InsertBookmarkOptions
{
    bool bLink;               // Insert bookmarks as links
    bool bReplace;            // Replace pages instead of inserting
    bool bNoDialogs;          // No dialogs allowed
    bool bCopy;               // Copy source document
    bool bMergeMasterPages;   // Merge master pages
    bool bMergeMasterPagesOnly; // Only merge master pages
    bool bPreservePageNames;  // Preserve page names
    bool bIsFileDocument;     // Operation involves a file document
    bool bAdoptTargetDesign;  // Inserted pages take the design of the destination document
    // The inserted objects keep the look the graphic styles of the source give them. A style of
    // the source whose name here holds another look comes over under a new name, with what the
    // source resolves it to, and the objects that used it point to that copy.
    bool bKeepSourceObjectStyles;
    // The position in the list of master pages where the inserted masters go, each followed by its
    // notes master. SDRPAGE_NOTFOUND puts them at the end of the list.
    sal_uInt16 nMasterInsertPos;

    InsertBookmarkOptions()
        : bLink(false), bReplace(false), bNoDialogs(false),
          bCopy(true), bMergeMasterPages(true), bMergeMasterPagesOnly(false),
          bPreservePageNames(false),
          bIsFileDocument(false), bAdoptTargetDesign(false),
          bKeepSourceObjectStyles(false), nMasterInsertPos(SDRPAGE_NOTFOUND)
    {}

    // Preset for paste operation
    static InsertBookmarkOptions ForPaste(bool bMergeMasterPages, bool bMergeMasterPagesOnly = false) {
        InsertBookmarkOptions options;
        options.bMergeMasterPages = bMergeMasterPages;
        options.bMergeMasterPagesOnly = bMergeMasterPagesOnly;
        // All defaults are fine for paste
        return options;
    }

    // Preset for file insert operation
    static InsertBookmarkOptions ForFileInsert(bool bLinkPages) {
        InsertBookmarkOptions options;
        options.bLink = bLinkPages;
        options.bMergeMasterPagesOnly = false;
        return options;
    }

    // Preset for inserting pages picked from another presentation file.
    // With bKeepDesign the source master pages come along and the objects keep the look of
    // their styles; without it the inserted pages are bound to the destination document's
    // design instead.
    static InsertBookmarkOptions ForSlideImport(bool bKeepDesign) {
        InsertBookmarkOptions options;
        options.bNoDialogs = true;
        options.bIsFileDocument = true;
        options.bMergeMasterPagesOnly = false;
        options.bMergeMasterPages = bKeepDesign;
        options.bAdoptTargetDesign = !bKeepDesign;
        options.bKeepSourceObjectStyles = bKeepDesign;
        return options;
    }

    // Preset for drag and drop operation
    static InsertBookmarkOptions ForDragDrop(bool bMergeMasterPages, bool bMergeMasterPagesOnly = false) {
        InsertBookmarkOptions options;
        options.bNoDialogs = true;
        options.bMergeMasterPages = bMergeMasterPages;
        options.bMergeMasterPagesOnly = bMergeMasterPagesOnly;
        return options;
    }

    // Preset for page link resolution
    static InsertBookmarkOptions ForPageLinks(bool bCopySource, bool bNoDialogs) {
        InsertBookmarkOptions options;
        options.bLink = true;
        options.bReplace = true;
        options.bPreservePageNames = true;
        options.bCopy = bCopySource;
        options.bNoDialogs = bNoDialogs;
        options.bMergeMasterPagesOnly = false;
        return options;
    }

    // Preset for internal document operations
    static InsertBookmarkOptions ForInternalOps(bool bPreserveNames, bool bMergeMasterPagesOnly = false) {
        InsertBookmarkOptions options;
        options.bNoDialogs = true;
        options.bMergeMasterPages = false;
        options.bPreservePageNames = bPreserveNames;
        options.bMergeMasterPagesOnly = bMergeMasterPagesOnly;
        return options;
    }

    // Preset for document import operations
    static InsertBookmarkOptions ForDocumentImport(bool bMergeMasterPagesOnly = false) {
        InsertBookmarkOptions options;
        options.bLink = false;            // No linking for document import
        options.bReplace = true;          // Replace pages when importing document
        options.bNoDialogs = true;        // No dialogs for document import
        options.bCopy = true;             // Always copy when importing document
        options.bMergeMasterPages = true; // Always merge master pages
        options.bPreservePageNames = false; // Don't preserve page names
        options.bMergeMasterPagesOnly = bMergeMasterPagesOnly;// Only merge master pages
        return options;
    }
};

/**
 * Properties of a document page, used for page insertion and scaling operations
 *
 * This structure stores the geometric properties of a page including size, margins,
 * orientation, and a pointer to the page object itself. Used primarily during
 * page insertion and scaling operations.
 */
struct PageProperties
{
    Size         size;        // Page size dimensions
    sal_Int32    left;        // Left margin
    sal_Int32    right;       // Right margin
    sal_Int32    upper;       // Upper (top) margin
    sal_Int32    lower;       // Lower (bottom) margin
    Orientation  orientation; // Page orientation (portrait/landscape)
    SdPage*      pPage;       // Pointer to the page object
};

/**
 * Document page count information
 *
 * Tracks counts of different page types during document operations,
 * particularly useful during page insertion and master page handling.
 */
struct DocumentPageCounts
{
    sal_uInt16 nDestPageCount;     // Count of standard pages in destination document
    sal_uInt16 nSourcePageCount;   // Count of standard pages in source document
    sal_uInt16 nMasterPageCount;   // Count of master pages in destination document
    sal_uInt16 nNewMPageCount;     // Count of new master pages after processing

    DocumentPageCounts(sal_uInt16 destCount, sal_uInt16 sourceCount, sal_uInt16 masterCount, sal_uInt16 newmasterCount)
        : nDestPageCount(destCount)
        , nSourcePageCount(sourceCount)
        , nMasterPageCount(masterCount)
        , nNewMPageCount(newmasterCount)
    {}

    // Check if all counts are valid (non-zero)
    bool areValid() const {
        return !(nDestPageCount == 0 || nSourcePageCount == 0 || nMasterPageCount == 0);
    }
};

/**
 * Parameters related to page insertion operations
 *
 * Collects all parameters needed for page insertion operations including
 * insertion position, bookmark name, replacement count, undo status, scaling options,
 * and property information for both main and notes pages.
 */
struct PageInsertionParams
{
    sal_uInt16 nInsertPos;           // Position where to insert pages
    OUString aBookmarkName;          // Name of the bookmark for insertion
    sal_uInt16 nReplacedStandardPages; // Number of replaced standard pages
    bool bUndo;                      // Whether undo is enabled
    bool bScaleObjects;              // Whether to scale objects
    PageNameList* pExchangeList;     // List of pages for exchange operations
    SdDrawDocument* pBookmarkDoc;    // Source document for page insertion
    PageProperties mainProps;        // Properties of main pages (size, borders, etc.)
    PageProperties notesProps;       // Properties of notes pages (size, borders, etc.)

    PageInsertionParams(sal_uInt16 a_nInsertPos, PageNameList* a_pExchangeList = nullptr, SdDrawDocument* a_pBookmarkDoc = nullptr)
        : nInsertPos(a_nInsertPos)
        , aBookmarkName(OUString())
        , nReplacedStandardPages(0)
        , bUndo(true)
        , bScaleObjects(false)
        , pExchangeList(a_pExchangeList)
        , pBookmarkDoc(a_pBookmarkDoc)
        // mainProps and notesProps are default-initialized
    {}
};


// SdDrawDocument
class SD_DLLPUBLIC SdDrawDocument final : public FmFormModel
{
public:
    SAL_DLLPRIVATE void setDocAccTitle( const OUString& rTitle ) { msDocAccTitle = rTitle; }
    SAL_DLLPRIVATE const OUString& getDocAccTitle() const { return msDocAccTitle; }
    SAL_DLLPRIVATE bool getDocReadOnly() const { return m_bReadOnly; }
private:
    OUString            msDocAccTitle;
    std::unique_ptr<SdOutliner>
                        mpOutliner;          ///< local outliner for outline mode
    std::unique_ptr<SdOutliner>
                        mpInternalOutliner;  ///< internal outliner for creation of text objects
    std::unique_ptr<Timer> mpWorkStartupTimer;
    std::unique_ptr<Idle>
                        mpOnlineSpellingIdle;
    std::unique_ptr<Idle>
                        mpPlaceholderSwitchIdle;
    std::unique_ptr<sd::ShapeList>
                        mpOnlineSpellingList;
    std::unique_ptr<SvxSearchItem>
                        mpOnlineSearchItem;
    std::vector<std::unique_ptr<sd::FrameView>>
                        maFrameViewList;
    std::unique_ptr<SdCustomShowList>   mpCustomShowList;
    std::unique_ptr<sd::SlideSectionManager> mpSectionManager;
    std::unique_ptr<sd::SlideLinkManager> mpSlideLinkManager;
    bool                mbInternalPageMove = false;
    ::sd::DrawDocShell* mpDocSh;
    SdTransferable *    mpCreatingTransferable;
    bool                mbHasOnlineSpellErrors;
    bool                mbInitialOnlineSpellingEnabled;
    OUString            maBookmarkFile;
    ::sd::DrawDocShellRef   mxBookmarkDocShRef;

    /// How many page operations of the document are running now, see KeepPageLinks.
    sal_Int32 mnPageLinksKept = 0;

    sd::PresentationSettings maPresentationSettings;

    /// The bullets the slides and the master slides use, as the last walk over them found
    /// them. Empty until something asks for them, and dropped whenever the document changes.
    /// A style sheet change leaves it alone, since a style sheet is no part of the walk.
    mutable std::optional<std::vector<SvxDocumentBullet>> moUsedBullets;
    /// How many times the walk behind moUsedBullets has run.
    mutable sal_uInt32 mnUsedBulletWalks = 0;
    /// The bullets the style sheets define. Empty until something asks for them, and dropped
    /// whenever a style sheet changes.
    mutable std::optional<std::vector<SvxDocumentBullet>> moStyleSheetBullets;
    /// How many times the style sheets have been read for their bullets.
    mutable sal_uInt32 mnStyleSheetBulletWalks = 0;
    /// Listens for a style sheet change.
    mutable std::unique_ptr<SdStyleSheetBulletWatcher> mpStyleSheetBulletWatcher;

    rtl::Reference< sd::SlideShow > mxPresentation;

    bool                mbNewOrLoadCompleted;

    bool                mbDestroying = false;

    /// true when the document may hold an animation effect sound whose source
    /// is a file outside the document package
    bool                mbMaybeHasAnimationSoundLinks = false;

    bool                mbOnlineSpell;
    bool                mbSummationOfParagraphs;
    sal_uInt16          mnStartWithPresentation; ///< 1-based starting slide# when presenting via command line parameter --show
    LanguageType        meLanguage;
    LanguageType        meLanguageCJK;
    LanguageType        meLanguageCTL;
    SvxNumType          mePageNumType;
    ::sd::DrawDocShellRef   mxAllocedDocShRef;   // => AllocModel()
    bool                mbAllocDocSh;       // => AllocModel()
    DocumentType        meDocType;
    std::optional<CharClass>
                        moCharClass;

    ::std::unique_ptr<ImpDrawPageListWatcher> mpDrawPageListWatcher;
    ::std::unique_ptr<ImpMasterPageListWatcher> mpMasterPageListWatcher;
    /// The last, still alive SdDrawDocument instance, for debugging.
    static SdDrawDocument* s_pLast;

    SAL_DLLPRIVATE void                UpdatePageObjectsInNotes(sal_uInt16 nStartPos);
    SAL_DLLPRIVATE void                UpdatePageRelativeURLs(SdPage const * pPage, sal_uInt16 nPos, sal_Int32 nIncrement);
    SAL_DLLPRIVATE sal_Int32           GetStandardPageIndex(SdPage const * pPage) const;
    SAL_DLLPRIVATE void                FillOnlineSpellingList(SdPage const * pPage);
    SAL_DLLPRIVATE void                SpellObject(SdrTextObj* pObj);

                        DECL_DLLPRIVATE_LINK(WorkStartupHdl, Timer *, void);
                        DECL_DLLPRIVATE_LINK(OnlineSpellingHdl, Timer *, void);
                        DECL_DLLPRIVATE_LINK(OnlineSpellEventHdl, EditStatus&, void);

    std::vector< OUString > maAnnotationAuthors;
    std::vector<cpo::uno::Reference< css::xml::dom::XNode> > maLayoutInfo;

    std::vector<cpo::uno::Reference< css::xml::dom::XNode> > maPresObjectInfo;

    bool mbEmbedFonts : 1;
    bool mbEmbedUsedFontsOnly : 1;
    bool mbEmbedFontScriptLatin : 1;
    bool mbEmbedFontScriptAsian : 1;
    bool mbEmbedFontScriptComplex : 1;

    bool mbResizeAllPages = true;

    sal_Int32 mnImagePreferredDPI;

    rtl::Reference<SdPage> mpCanvasPage;
    /// The layout of the master page of a canvas page that was just removed, while the notes page
    /// of the canvas page, the next page to remove, still uses the notes master page of that layout.
    /// Any next RemovePage call clears it.
    OUString maCanvasNotesMasterLayout;
    /// The view settings said that the document has a canvas page while it was being loaded.
    bool mbCanvasPageImportPending = false;
    /// The view settings no longer decide whether the document has a canvas page, as they were
    /// used already or the document has had one. Each view reads the view settings stored with the
    /// document, by the loading or the last save, which say nothing about the pages since.
    bool mbCanvasPageSettingUsed = false;

    bool mbSkipCanvasPreviewUpdates = false;

    SAL_DLLPRIVATE virtual cpo::uno::Reference< css::frame::XModel > createUnoModel() override;

public:

    /** STATE_CHANGED payload carrying whether the document has an overview page. */
    static OString GetHasOverviewPagePayload(bool bHasOverviewPage);

    /** Send the overview-page flag to the document's current view. */
    void NotifyKitHasOverviewPage(bool bHasOverviewPage);

    /**
     * Initialize the bookmark document for page/object operations
     */
    bool initBookmarkDoc(::sd::DrawDocShell* pBookmarkDocSh, SdDrawDocument*& pBookmarkDoc, OUString& aBookmarkName);

    /**
     * Get page properties from the first standard and notes pages
     */
    void getPageProperties(PageProperties& mainProps, PageProperties& notesProps, sal_uInt16 nSdPageCount);

    // --- Page insertion and document handling operations ---

    /**
     * Insert specific pages selected from the bookmark list
     */
    void insertSelectedPages(const PageNameList& rBookmarkList,
        PageInsertionParams& rParams,
        InsertBookmarkOptions rOptions);

    /**
     * Insert all pages from the source document
     */
    void insertAllPages(PageInsertionParams& rParams,
        const InsertBookmarkOptions& rOptions,
        const DocumentPageCounts& rPageCounts);

    /**
     * Determine whether objects should be scaled during insertion
     */
    bool determineScaleObjects(bool bNoDialogs,
        const PageNameList& rBookmarkList,
        PageInsertionParams& rParams);

    /**
     * Collect layouts that need to be transferred from source document
     */
    void collectLayoutsToTransfer(const PageNameList& rBookmarkList,
        SdDrawDocument* pBookmarkDoc,
        SlideLayoutNameList& rLayoutsToTransfer,
        const DocumentPageCounts& rPageCounts,
        const InsertBookmarkOptions& rOptions);

    /**
     * Transfer layout styles from source document to destination
     */
    void transferLayoutStyles(const SlideLayoutNameList& layoutsToTransfer,
        SdDrawDocument* pBookmarkDoc,
        SfxUndoManager* pUndoMgr,
        StyleTransferContext& rStyleContext);

    /**
     * Copy styles between documents with options for replacement and dialog suppression
     */
    static void copyStyles(const InsertBookmarkOptions& rOptions,
        StyleTransferContext& rStyleContext);

    /**
     * Remove duplicate master pages after insertion
     */
    void removeDuplicateMasterPages(PageInsertionParams& rParams,
        DocumentPageCounts& rPageCounts);

    /**
     * Update pages after insertion with proper styles and properties
     */
    void updateInsertedPages(PageInsertionParams& rParams,
        const InsertBookmarkOptions& rOptions,
        const DocumentPageCounts& rPageCounts,
        StyleTransferContext& rStyleContext);

    /**
     * Rename object styles if needed after page insertion
     */
    void renameObjectStylesIfNeeded(sal_uInt32 nInsertPos,
        StyleTransferContext& rStyleContext,
        sal_uInt32 nBMSdPageCount);

    /**
     * Point the objects of the inserted pages and of the master pages that came with them at the
     * copies of their graphic styles that keep the look of the source
     */
    void pointInsertedObjectsAtCopiedStyles(const PageInsertionParams& rParams,
        const DocumentPageCounts& rPageCounts,
        const SlideLayoutNameList& rLayoutsToTransfer,
        const StyleTransferContext& rStyleContext);

    /**
     * Clean up unused styles after page insertion
     */
    void cleanupStyles(SfxUndoManager* pUndoMgr,
        StyleTransferContext& rStyleContext);

    /**
     * Begin an undoable action for page operations
     */
    SfxUndoManager* beginUndoAction();

    /**
     * Begin an undoable action for page operations, reported under rComment
     */
    SfxUndoManager* beginUndoAction(const OUString& rComment);

    /**
     * End an undoable action for page operations
     */
    void endUndoAction(bool bUndo, SfxUndoManager* pUndoMgr);

    SAL_DLLPRIVATE SdDrawDocument(DocumentType eType, SfxObjectShell* pDocSh);
    SAL_DLLPRIVATE virtual ~SdDrawDocument() override;

    // Adapt to given Size and Borders scaling all contained data, maybe
    // including PresObj's in higher derivations
    virtual void adaptSizeAndBorderForAllPages(
        const Size& rNewSize,
        tools::Long nLeft = 0,
        tools::Long nRight = 0,
        tools::Long nUpper = 0,
        tools::Long nLower = 0) override;

    bool ShouldResizeAllPages() const { return mbResizeAllPages; }
    void SetResizeAllPages(bool bValue) { mbResizeAllPages = bValue; }

    // Allows to have pages with different sizes in a document
    void ResizeCurrentPage(
        SdPage* pPage,
        const Size& rNewSize,
        PageKind ePageKind,
        SdUndoGroup* pUndoGroup = nullptr,
        tools::Long nLeft = 0,
        tools::Long nRight = 0,
        tools::Long nUpper = 0,
        tools::Long nLower = 0,
        bool bScaleAll = false,
        Orientation eOrientation = Orientation::Landscape,
        sal_uInt16 nPaperBin = 0,
        bool bBackgroundFullSize = false);

    // Set Borders to left/right/upper/lower, ScaleAll, Orientation,
    // PaperBin and BackgroundFullSize. Create Undo-Actions when
    // a SdUndoGroup is given (then used from the View probably)
    void AdaptPageSize(
        SdPage* pPage,
        const Size& rNewSize,
        SdUndoGroup* pUndoGroup = nullptr,
        tools::Long nLeft = 0,
        tools::Long nRight = 0,
        tools::Long nUpper = 0,
        tools::Long nLower = 0,
        bool bScaleAll = false,
        Orientation eOrientation = Orientation::Landscape,
        sal_uInt16 nPaperBin = 0,
        bool bBackgroundFullSize = false);

    // Adapt PageSize for all Pages of PageKind ePageKind.
    void AdaptPageSizeForAllPages(
        const Size& rNewSize,
        PageKind ePageKind,
        SdUndoGroup* pUndoGroup = nullptr,
        tools::Long nLeft = 0,
        tools::Long nRight = 0,
        tools::Long nUpper = 0,
        tools::Long nLower = 0,
        bool bScaleAll = false,
        Orientation eOrientation = Orientation::Landscape,
        sal_uInt16 nPaperBin = 0,
        bool bBackgroundFullSize = false);

    SAL_DLLPRIVATE SdDrawDocument*     AllocSdDrawDocument() const;
    SAL_DLLPRIVATE virtual SdrModel*   AllocModel() const override; //forwards to AllocSdDrawDocument

    SAL_DLLPRIVATE rtl::Reference<SdPage>          AllocSdPage(bool bMasterPage);
    SAL_DLLPRIVATE virtual rtl::Reference<SdrPage> AllocPage(bool bMasterPage) override; //forwards to AllocSdPage

    // Override SfxBaseModel::getUnoModel and return a more concrete type
    SdXImpressDocument* getUnoModel();

    SAL_DLLPRIVATE virtual bool        IsReadOnly() const override;
    SAL_DLLPRIVATE virtual void        SetChanged(bool bFlag = true) override;

    SAL_DLLPRIVATE SfxItemPool&        GetPool() { return( *m_pItemPool ); }

    SAL_DLLPRIVATE SdOutliner* GetOutliner(bool bCreateOutliner=true);
    SdOutliner* GetInternalOutliner(bool bCreateOutliner=true);

    SAL_DLLPRIVATE ::sd::DrawDocShell*     GetDocSh() const { return mpDocSh; }

    SAL_DLLPRIVATE LanguageType        GetLanguage( const sal_uInt16 nId ) const;
    SAL_DLLPRIVATE void                SetLanguage( const LanguageType eLang, const sal_uInt16 nId );

    SAL_DLLPRIVATE SvxNumType          GetPageNumType() const override;
    SAL_DLLPRIVATE void                SetPageNumType(SvxNumType eType) { mePageNumType = eType; }
    OUString CreatePageNumValue(sal_uInt16 nNum) const;

    SAL_DLLPRIVATE DocumentType        GetDocumentType() const { return meDocType; }

    SAL_DLLPRIVATE void                SetAllocDocSh(bool bAlloc);

    SAL_DLLPRIVATE void                CreatingDataObj( SdTransferable* pTransferable ) { mpCreatingTransferable = pTransferable; }
    SAL_DLLPRIVATE virtual bool        IsCreatingDataObj() const override { return mpCreatingTransferable != nullptr; }

    /** if the document does not contain at least one handout, one slide and one notes page with
        at least one master each this methods creates them.
        If a reference document is given, the sizes and border settings of that document are used
        for newly created slides.
    */
    void   CreateFirstPages( SdDrawDocument const * pRefDocument = nullptr );
    bool                CreateMissingNotesAndHandoutPages();

    SAL_DLLPRIVATE void                MovePage(sal_uInt16 nPgNum, sal_uInt16 nNewPos) override;
    SAL_DLLPRIVATE void                InsertPage(SdrPage* pPage, sal_uInt16 nPos=0xFFFF) override;
    SAL_DLLPRIVATE void                DeletePage(sal_uInt16 nPgNum) override;
    rtl::Reference<SdrPage> RemovePage(sal_uInt16 nPgNum) override; // export for unit test

    SAL_DLLPRIVATE virtual void     InsertMasterPage(SdrPage* pPage, sal_uInt16 nPos=0xFFFF) override;
    SAL_DLLPRIVATE virtual rtl::Reference<SdrPage> RemoveMasterPage(sal_uInt16 nPgNum) override;

    SAL_DLLPRIVATE void                RemoveUnnecessaryMasterPages( SdPage* pMaster=nullptr, bool bOnlyDuplicatePages=false, bool bUndo=true );
    void   SetMasterPage(sal_uInt16 nSdPageNum, std::u16string_view rLayoutName,
                                      SdDrawDocument* pSourceDoc, bool bMaster, bool bCheckMasters);

    /** Opens rBookmarkFile as the document pages are inserted from, and keeps it open until
        CloseBookmarkDoc.

        With bNoDialogs the file is read without any interaction, and a file that cannot be read is
        reported by an empty result alone.
    */
    SdDrawDocument* OpenBookmarkDoc(const OUString& rBookmarkFile, bool bNoDialogs = false);
    SAL_DLLPRIVATE SdDrawDocument* OpenBookmarkDoc(SfxMedium* pMedium, bool bNoDialogs = false);

    /** Load an external drawing or presentation file into a fresh document
     * shell.
     *
     * Guesses the filter when the medium does not carry one, accepts only
     * drawing and presentation documents, and creates the matching shell
     * type. Takes ownership of the medium: a successful load hands it to the
     * shell, any other outcome frees it.
     *
     * @param pMedium the file to load
     * @return the loaded shell, or an empty reference when the file has no
     *         usable filter, is neither a drawing nor a presentation, or
     *         fails to load
     */
    static ::sd::DrawDocShellRef LoadExternalDrawDoc(SfxMedium* pMedium);

    SAL_DLLPRIVATE void InsertBookmark(const std::vector<OUString> &rBookmarkList,
                            std::vector<OUString> &rExchangeList, bool bLink,
                            sal_uInt16 nPgPos,
                            ::sd::DrawDocShell* pBookmarkDocSh,
                            Point const * pObjPos);

    SAL_DLLPRIVATE sal_uInt16 GetStartWithPresentation() const { return mnStartWithPresentation; }
    SAL_DLLPRIVATE void SetStartWithPresentation(sal_uInt16 nStartingSlide);

    /// load xml-based impress layout definitions into document
    SAL_DLLPRIVATE void InitLayoutVector();
    /// return reference to vector of Impress layout definitions
    SAL_DLLPRIVATE const std::vector<cpo::uno::Reference< css::xml::dom::XNode> >& GetLayoutVector() const
    { return maLayoutInfo; }

   /// load xml-based impress master presentation object definitions into document
    SAL_DLLPRIVATE void InitObjectVector();
    /// return reference to vector of master presentation object definitions
    SAL_DLLPRIVATE const std::vector<cpo::uno::Reference<css::xml::dom::XNode> >& GetObjectVector() const { return maPresObjectInfo; }


    /**
     * Paste pages from clipboard - handles regular paste operations
     *
     * This method is called when the user performs a paste operation from the clipboard.
     * It handles the insertion of pages that were previously copied or cut to the clipboard.
     *
     * @param rBookmarkList List of page names to be pasted
     * @param nInsertPos Position where pages should be inserted
     * @param pBookmarkDocSh Source document shell
     * @param bMergeMasterPages Whether to merge master pages from source
     * @param bMergeMasterPagesOnly Whether to only merge master pages (not content pages)
     * @param nMasterInsertPos Position in the list of master pages where the masters go when
     *                         only master pages are merged; SDRPAGE_NOTFOUND puts them at the end
     * @return true if operation was successful
     */
    bool PasteBookmarkAsPage(
        const PageNameList &rBookmarkList,
        sal_uInt16 nInsertPos,
        ::sd::DrawDocShell* pBookmarkDocSh,
        bool bMergeMasterPages,
        bool bMergeMasterPagesOnly = false,
        sal_uInt16 nMasterInsertPos = SDRPAGE_NOTFOUND);

    /**
     * Insert pages from external files
     *
     * This method is called when inserting pages from external files, either through
     * the Insert > Page from File menu command or when handling file links.
     * It manages the transfer of pages from an external document to the current one.
     *
     * @param rBookmarkList List of page names to be inserted
     * @param pExchangeList Optional list of names to use for the inserted pages
     * @param bLink Whether to link to the source pages instead of copying
     * @param nInsertPos Position where pages should be inserted
     * @param pBookmarkDocSh Source document shell
     * @return true if operation was successful
     */
    bool InsertFileAsPage(
        const PageNameList &rBookmarkList,
        PageNameList *pExchangeList,
        bool bLink,
        sal_uInt16 nInsertPos,
        ::sd::DrawDocShell* pBookmarkDocSh,
        std::optional<bool> oScaleObjects = std::nullopt);

    /**
     * Insert pages from external files with explicit insertion options
     *
     * Behaves like the boolean-flag overload but lets the caller choose the
     * full set of insertion options, including whether the inserted pages
     * keep the source document's design or are bound to the design of the
     * destination document.
     *
     * @param rBookmarkList List of page names to be inserted
     * @param pExchangeList Optional list of names to use for the inserted pages
     * @param rOptions Options controlling the insertion
     * @param nInsertPos Position where pages should be inserted
     * @param pBookmarkDocSh Source document shell
     * @param oScaleObjects Whether inserted objects scale to the page size;
     *                      unset asks interactively when dialogs are allowed
     * @return true if operation was successful
     */
    bool InsertFileAsPage(
        const PageNameList &rBookmarkList,
        PageNameList *pExchangeList,
        const InsertBookmarkOptions& rOptions,
        sal_uInt16 nInsertPos,
        ::sd::DrawDocShell* pBookmarkDocSh,
        std::optional<bool> oScaleObjects = std::nullopt);

    /**
     * Handle drag and drop operations
     *
     * This method is called when pages are dragged and dropped, either within
     * the same document or from another document. It processes the dropped pages
     * and inserts them at the specified position.
     *
     * @param rBookmarkList List of page names to be dropped
     * @param nInsertPos Position where pages should be inserted
     * @param pBookmarkDocSh Source document shell
     * @param bMergeMasterPages Whether to merge master pages from source
     * @return true if operation was successful
     */
    bool DropBookmarkAsPage(
        const PageNameList &rBookmarkList,
        sal_uInt16 nInsertPos,
        ::sd::DrawDocShell* pBookmarkDocSh,
        bool bMergeMasterPages);

    /**
     * Resolve page links
     *
     * This method is called when linked pages need to be resolved, typically
     * when a document with linked pages is opened or when the user chooses
     * to update or break links to external pages.
     *
     * @param rBookmarkList List of page names to resolve links for
     * @param nInsertPos Position where resolved pages should be inserted
     * @param bNoDialogs Whether to suppress dialogs during operation
     * @param bCopy Whether to copy the linked pages
     * @return true if operation was successful
     */
    bool ResolvePageLinks(
        const PageNameList &rBookmarkList,
        sal_uInt16 nInsertPos,
        bool bNoDialogs,
        bool bCopy);

    /**
     * Copy or move pages within the same document
     *
     * This method is called for internal page operations such as duplicating pages
     * or moving pages within the same document. It handles the copying or moving
     * of pages while maintaining proper references and styles.
     *
     * @param rBookmarkList List of page names to be copied or moved
     * @param nInsertPos Position where pages should be inserted
     * @param bPreservePageNames Whether to preserve original page names
     * @return true if operation was successful
     */
    bool CopyOrMovePagesWithinDocument(
        const PageNameList &rBookmarkList,
        sal_uInt16 nInsertPos,
        bool bPreservePageNames);

    /**
     * Import a whole document
     *
     * This method is called when importing an entire document, such as when
     * using Insert > Document or when merging presentations. It handles the
     * transfer of all pages and associated resources from the source document.
     *
     * @param rBookmarkList List of page names to be imported (empty for all pages)
     * @param nInsertPos Position where imported pages should be inserted
     * @param pBookmarkDocSh Source document shell
     * @param bMergeMasterPagesOnly Whether to only merge master pages (not content pages)
     * @return true if operation was successful
     */
    bool ImportDocumentPages(
        const PageNameList &rBookmarkList,
        sal_uInt16 nInsertPos,
        ::sd::DrawDocShell* pBookmarkDocSh,
        bool bMergeMasterPagesOnly = false);

    SAL_DLLPRIVATE bool InsertBookmarkAsObject(const PageNameList &rBookmarkList,
                                    const PageNameList &rExchangeList,
                                    ::sd::DrawDocShell* pBookmarkDocSh,
                                    Point const * pObjPos, bool bCalcObjCount);

    void   CloseBookmarkDoc();

    /** Whether a page operation of the document is running now, see KeepPageLinks. */
    bool ArePageLinksKept() const { return mnPageLinksKept > 0; }

    /** Marks a page operation of the document, one that reads pages into it or moves them about.

        While one of these is alive the pages of the document keep the source documents they record,
        whatever else changes about them. Such an operation writes that record itself and then goes
        on to change the page it wrote.
    */
    class KeepPageLinks
    {
    public:
        explicit KeepPageLinks(SdDrawDocument& rDoc)
            : mrDoc(rDoc)
        {
            ++mrDoc.mnPageLinksKept;
        }

        ~KeepPageLinks() { --mrDoc.mnPageLinksKept; }

        KeepPageLinks(const KeepPageLinks&) = delete;
        KeepPageLinks& operator=(const KeepPageLinks&) = delete;

    private:
        SdDrawDocument& mrDoc;
    };

    SAL_DLLPRIVATE SdrObject*          GetObj(std::u16string_view rObjName) const;

    /** Return the first page that has the given name.  Regular pages and
        notes pages are searched first.  When not found then the master
        pages are searched.
        @param rPgName
            Name of the page to return.
        @param rbIsMasterPage
            Is set by the method to indicate whether the returned index
            belongs to a master page (<TRUE/>) or a regular or notes page
            (<FALSE/>). The given value is ignored.
        @return
            Returns the index of the page with the given name or
            SDRPAGE_NOTFOUND (=0xffff) when such a page does not exist.
    */
    SAL_DLLPRIVATE sal_uInt16 GetPageByName(std::u16string_view rPgName, bool& rbIsMasterPage ) const;
    /** checks, if the given name is a *unique* name for an *existing* slide

        @param rPageName the name of an existing slide

        @return true, if the name is unique and the slide exists
    */
    bool IsPageNameUnique( std::u16string_view rPageName ) const;
    SdPage*GetSdPage(sal_uInt16 nPgNum, PageKind ePgKind) const;
    sal_uInt16 GetSdPageCount(PageKind ePgKind) const;

    /** returns the page or master page holding the given globally unique identifier, or
        nullptr when no page of this document holds it */
    SdPage* GetPageByGuid(const tools::Guid& rGuid);

    /** gives the page a freshly generated globally unique identifier when another page of
        this document already holds the page's current one */
    SAL_DLLPRIVATE void EnsureUniquePageGuid(SdPage& rPage);

    SAL_DLLPRIVATE void                SetSelected(SdPage* pPage, bool bSelect);
    SAL_DLLPRIVATE void                UnselectAllPages();
    SAL_DLLPRIVATE bool                MoveSelectedPages(sal_uInt16 nTargetPage);
    SAL_DLLPRIVATE bool MovePages(sal_uInt16 nTargetPage, const std::vector<SdPage*>& rSelectedPages);

    SdPage*GetMasterSdPage(sal_uInt16 nPgNum, PageKind ePgKind);
    sal_uInt16 GetMasterSdPageCount(PageKind ePgKind) const;

    sal_uInt16 GetActiveSdPageCount() const;

    SAL_DLLPRIVATE sal_uInt16              GetMasterPageUserCount(SdrPage const * pMaster) const;
    /// Removes the notes master page of the layout rLayoutName when no page uses it. Returns
    /// false when a page still uses it.
    SAL_DLLPRIVATE bool RemoveUnusedNotesMasterPage(std::u16string_view rLayoutName);

    SAL_DLLPRIVATE const sd::PresentationSettings& getPresentationSettings() const { return maPresentationSettings; }
    SAL_DLLPRIVATE sd::PresentationSettings& getPresentationSettings() { return maPresentationSettings; }

    SAL_DLLPRIVATE const rtl::Reference< sd::SlideShow >& getSlideShow() const;

    SAL_DLLPRIVATE void                SetSummationOfParagraphs( bool bOn = true ) { mbSummationOfParagraphs = bOn; }
    SAL_DLLPRIVATE bool            IsSummationOfParagraphs() const { return mbSummationOfParagraphs; }

    /** Set the mode that controls whether (and later how) the formatting of the document
        depends on the current printer metrics.
        @param nMode
            Use <const
            scope="css::document::PrinterIndependentLayout">ENABLED</const>
            to make formatting printer-independent and <const
            scope="css::document::PrinterIndependentLayout">DISABLED</const>
            to make formatting depend on the current printer metrics.
    */
    SAL_DLLPRIVATE void SetPrinterIndependentLayout (sal_Int32 nMode);

    /** Get the flag that controls whether the formatting of the document
        depends on the current printer metrics.
        @return
            Use <const
            scope="css::document::PrinterIndependentLayout">ENABLED</const>
            when formatting is printer-independent and <const
            scope="css::document::PrinterIndependentLayout">DISABLED</const>
            when formatting depends on the current printer metrics.
    */
    SAL_DLLPRIVATE sal_Int32 GetPrinterIndependentLayout() const { return mnPrinterIndependentLayout;}

    SAL_DLLPRIVATE void                SetOnlineSpell( bool bIn );
    SAL_DLLPRIVATE bool                GetOnlineSpell() const { return mbOnlineSpell; }
    SAL_DLLPRIVATE void                StopOnlineSpelling();
    SAL_DLLPRIVATE void                StartOnlineSpelling(bool bForceSpelling=true);
    /// Whether a pass of background spell checking over the text objects is under way.
    bool                               IsOnlineSpellingRunning() const;

    SAL_DLLPRIVATE void                InsertObject(SdrObject* pObj);
    SAL_DLLPRIVATE void                RemoveObject(SdrObject* pObj);

    SAL_DLLPRIVATE sal_uLong           GetLinkCount() const;

    SAL_DLLPRIVATE std::vector<std::unique_ptr<sd::FrameView>>& GetFrameViewList() { return maFrameViewList; }
    SdCustomShowList* GetCustomShowList(bool bCreate = false);
    sd::SlideSectionManager& GetSectionManager();
    sd::SlideLinkManager& GetSlideLinkManager();
    /// Sends rPayload as a callback of type eType to every view of this document, shown or not.
    void NotifyViews(COKitCallbackType eType, const OString& rPayload) const;

    SAL_DLLPRIVATE void                NbcSetChanged(bool bFlag);

    SAL_DLLPRIVATE void                SetTextDefaults() const;

    SAL_DLLPRIVATE void                CreateLayoutTemplates();
    void                               RenameLayoutTemplate(const OUString& rOldLayoutName, const OUString& rNewName);

    SAL_DLLPRIVATE void                CreateDefaultCellStyles();

    void   StopWorkStartupDelay();

    SAL_DLLPRIVATE void                NewOrLoadCompleted(DocCreationMode eMode);
    SAL_DLLPRIVATE void                NewOrLoadCompleted( SdPage* pPage, SdStyleSheetPool* pSPool );

    /** Lets every placeholder that a file states as holding text be represented by an outliner
        object, which is what makes that text behave as text. Run after a file has been read. */
    SAL_DLLPRIVATE void                SwitchPlaceholdersHoldingText();

    /** Asks for that pass once the operation in hand is over, for text that reached a
        placeholder by
        another route than a file or the text edit. */
    SAL_DLLPRIVATE void                ArmPlaceholderSwitch();
    DECL_DLLPRIVATE_LINK(PlaceholderSwitchHdl, Timer*, void);
    SAL_DLLPRIVATE bool                IsNewOrLoadCompleted() const {return mbNewOrLoadCompleted; }

    SAL_DLLPRIVATE ::sd::FrameView* GetFrameView(sal_uLong nPos) {
        return nPos < maFrameViewList.size() ? maFrameViewList[nPos].get() : nullptr; }

    /** deprecated*/
    SAL_DLLPRIVATE static SdAnimationInfo* GetAnimationInfo(SdrObject* pObject);

    static     SdAnimationInfo* GetShapeUserData(SdrObject& rObject, bool bCreate = false );

    SAL_DLLPRIVATE const std::optional<CharClass>& GetCharClass() const { return moCharClass; }

    SAL_DLLPRIVATE void                UpdateAllLinks();

    /// set whether the document may hold an animation effect sound whose source
    /// is a file outside the document package
    SAL_DLLPRIVATE void                SetMaybeHasAnimationSoundLinks(bool bSet) { mbMaybeHasAnimationSoundLinks = bSet; }
    SAL_DLLPRIVATE bool                MaybeHasAnimationSoundLinks() const { return mbMaybeHasAnimationSoundLinks; }

    /// register the slide-transition sound of rPage as a link bound to the
    /// page, so allowing it marks the sound on the page allowed
    SAL_DLLPRIVATE void                RegisterPageSoundLink(SdPage& rPage);

    /// register an external click-action sound on rObject as a link bound to the
    /// shape, so allowing it marks the sound on that shape allowed; does nothing
    /// when the shape has no external click-action sound
    SAL_DLLPRIVATE void                RegisterShapeSoundLink(SdrObject& rObject);

    /// register the external animation-effect sounds on rPage as links bound to
    /// their audio nodes, so allowing one marks that node's source allowed;
    /// returns true when rPage has any such sound
    SAL_DLLPRIVATE bool                RegisterAnimationSoundLinks(SdPage& rPage);

    SAL_DLLPRIVATE void                CheckMasterPages();

    SAL_DLLPRIVATE void                Merge(SdrModel& rSourceModel,
                                sal_uInt16 nFirstPageNum, sal_uInt16 nLastPageNum,
                                sal_uInt16 nDestPos,
                                bool bMergeMasterPages, bool bAllMasterPages,
                                bool bUndo = true, bool bTreadSourceAsConst = false) override;

    css::text::WritingMode GetDefaultWritingMode() const;
    SAL_DLLPRIVATE void SetDefaultWritingMode( css::text::WritingMode eMode );

    /** replacespOldPage from all custom shows with pNewPage or removes pOldPage from
        all custom shows if pNewPage is 0.
    */
    SAL_DLLPRIVATE void ReplacePageInCustomShows( const SdPage* pOldPage, const SdPage* pNewPage );

public:

    /// static to prevent recursions while resolving links
    SAL_DLLPRIVATE static SdDrawDocument* s_pDocLockedInsertingLinks;

    /** Create and insert a set of two new pages: a standard (draw) page and
        the associated notes page.  The new pages are inserted directly
        after the specified page set.
        @param pCurrentPage
            This page is used to retrieve the layout for the page to
            create.
        @param ePageKind
            This specifies whether <argument>pCurrentPage</argument> is a
            standard (draw) page or a notes page.
        @param sStandardPageName
            Name of the standard page.  An empty string leads to using an
            automatically created name.
        @param sNotesPageName
            Name of the standard page.  An empty string leads to using an
            automatically created name.
        @param eStandardLayout
            Layout to use for the new standard page.  Note that this layout
            is not used when the given <argument>pCurrentPage</argument> is
            not a standard page.  In this case the layout is taken from the
            standard page associated with <argument>pCurrentPage</argument>.
        @param eNotesLayout
            Layout to use for the new notes page.  Note that this layout
            is not used when the given <argument>pCurrentPage</argument> is
            not a notes page.  In this case the layout is taken from the
            notes page associated with <argument>pCurrentPage</argument>.
        @param bIsPageBack
            This flag indicates whether to show the background shape.
        @param bIsPageObj
            This flag indicates whether to show the shapes on the master page.
        @param nInsertPosition
            Position where to insert the standard page.  When -1 then the
            new page set is inserted after the current page.

        @return
            Returns an index of the inserted pages that can be used with the
            <member>GetSdPage()</member> method.
    */
    SAL_DLLPRIVATE sal_uInt16 CreatePage (
        SdPage* pCurrentPage,
        PageKind ePageKind,
        const OUString& sStandardPageName,
        const OUString& sNotesPageName,
        AutoLayout eStandardLayout,
        AutoLayout eNotesLayout,
        bool bIsPageBack,
        bool bIsPageObj,
        const sal_Int32 nInsertPosition);

    /** This method acts as a simplified front end for the more complex
        <member>DuplicatePage()</member> method.
        @param nPageNum
            The page number as passed to the <member>GetSdPage()</member>
            method for which the standard page and the notes page are to be
            copied.
        @return
            Returns an index of the inserted pages that can be used with the
            <member>GetSdPage()</member> method.
    */
    SAL_DLLPRIVATE sal_uInt16 DuplicatePage (sal_uInt16 nPageNum);

    /** Create and insert a set of two new pages that are copies of the
        given <argument>pCurrentPage</argument> and its associated notes
        resp. standard page.  The copies are inserted directly after the
        specified page set.
        @param pCurrentPage
            This page and its associated notes/standard page is copied.
        @param ePageKind
            This specifies whether <argument>pCurrentPage</argument> is a
            standard (draw) page or a notes page.
        @param sStandardPageName
            Name of the standard page.  An empty string leads to using an
            automatically created name.
        @param sNotesPageName
            Name of the standard page.  An empty string leads to using an
            automatically created name.
        @param bIsPageBack
            This flag indicates whether to show the background shape.
        @param bIsPageObj
            This flag indicates whether to show the shapes on the master page.
        @param nInsertPosition
            Position where to insert the standard page.  When -1 then the
            new page set is inserted after the current page.

        @return
            Returns an index of the inserted pages that can be used with the
            <member>GetSdPage()</member> method.
    */
    SAL_DLLPRIVATE sal_uInt16 DuplicatePage (
        SdPage* pCurrentPage,
        PageKind ePageKind,
        const OUString& sStandardPageName,
        const OUString& sNotesPageName,
        bool bIsPageBack,
        bool bIsPageObj,
        const sal_Int32 nInsertPosition);

    SAL_DLLPRIVATE bool HasCanvasPage() const { return mpCanvasPage.is(); }

    /** The overview page carrying the slide previews, or nullptr while the document has none. */
    SAL_DLLPRIVATE SdPage* GetCanvasPage() const { return mpCanvasPage.get(); }

    /** Whether rPage is the only slide besides the canvas page, which RemovePage() keeps. */
    SAL_DLLPRIVATE bool IsOnlySlideBesidesCanvasPage(const SdPage& rPage) const;

    /// Marks the canvas page of a document whose view settings say it has one, the first time they
    /// say so, unless the document has had a canvas page since it was loaded. A document that is
    /// still being loaded reads its view settings before its pages, so the canvas page is marked
    /// once the pages are loaded, by FinishCanvasPageImport.
    SAL_DLLPRIVATE void ImportCanvasPage();
    /// Ends the loading for the canvas page: marks the canvas page whose marking ImportCanvasPage
    /// left for the end of the loading, if bLoaded says that the document was loaded.
    SAL_DLLPRIVATE void FinishCanvasPageImport(bool bLoaded);
    SAL_DLLPRIVATE bool ValidateCanvasPage(const SdPage* pPage) const;
    /// Marks the first page as the canvas page, and gives it a master page of its own when it
    /// shares one.
    SAL_DLLPRIVATE void ImportLoadedCanvasPage();

    SAL_DLLPRIVATE sal_uInt16 GetOrInsertCanvasPage ();

    /** The canvas-page preview object whose referenced page is the standard page with the given
        part number, or nullptr when there is none. */
    SdrPageObj* GetCanvasPreviewForPart(sal_uInt16 nPart) const;

    /** STATE_CHANGED payload listing every preview on the canvas page: for each preview the
        part number of the slide it shows and its snap rectangle in twips. */
    OString GetCanvasPreviewRectanglesPayload() const;

    /** Send the preview rectangle list to every view. */
    void NotifyKitCanvasPreviewRectangles();

    /** Map a point in canvas-page coordinates to the coordinate space of the slide a preview
        shows. The preview's snap rectangle spans the whole slide, so the mapping is a linear
        scale plus offset. */
    static Point ConvertCanvasPointToSlide(const Point& rCanvasPoint, const SdrPageObj& rPreview);
    static ::tools::Rectangle
    ConvertCanvasRectangleToSlide(const ::tools::Rectangle& rCanvasRectangle,
                                  const SdrPageObj& rPreview);
    static ::tools::Rectangle
    ConvertSlideRectangleToCanvas(const ::tools::Rectangle& rSlideRectangle,
                                  const SdrPageObj& rPreview);

    /** Move a shape from its current page onto rTargetPage, giving it rNewRectangle as its
        new logic rectangle. The removal, the geometry change and the insertion form a single
        undo action. */
    void MoveShapeBetweenPages(SdrObject& rObject, SdPage& rTargetPage,
                                const ::tools::Rectangle& rNewRectangle);

    /** return the document fonts for latin, cjk and ctl according to the current
        languages set at this document */
    SAL_DLLPRIVATE void getDefaultFonts( vcl::Font& rLatinFont, vcl::Font& rCJKFont, vcl::Font& rCTLFont );

    sd::UndoManager* GetUndoManager() const;

    /** converts the given western font height to a corresponding ctl font height, depending on the system language */
    SAL_DLLPRIVATE static sal_uInt32 convertFontHeightToCTL( sal_uInt32 nWesternFontHeight );

    /** Get the style sheet pool if it was a SdStyleSheetPool.
     */
    SdStyleSheetPool* GetSdStyleSheetPool() const;

    /** The bullet characters and bullet images that this document uses, gathered from its style
        sheets, its slides and its master slides, each one listed once. Text under edit lives in
        an outliner of its own until the edit ends, so pActiveOutliner names the outliner holding
        such text, or is null when no text is being edited.
     */
    std::vector<SvxDocumentBullet> GetUsedBullets(const SdrOutliner* pActiveOutliner
                                                  = nullptr) const;

    /** Drops the bullets remembered from the slides, so the next caller walks them again.
     */
    SAL_DLLPRIVATE void ForgetUsedBullets();

    /** Drops the bullets remembered from the style sheets.
     */
    SAL_DLLPRIVATE void ForgetStyleSheetBullets() const;

    /** Listens to the style sheet pool for the changes that bring a bullet in or take one away,
        and drops the bullets remembered from the style sheets when the pool holds other sheets
        than the ones already listened to.
     */
    SAL_DLLPRIVATE void WatchStyleSheetsForBulletChanges() const;

    /** Every bullet the slides and the master slides use, once each.
     */
    SAL_DLLPRIVATE std::vector<SvxDocumentBullet> WalkPagesForUsedBullets() const;

    /** Every bullet the style sheets define, once each.
     */
    SAL_DLLPRIVATE std::vector<SvxDocumentBullet> WalkStyleSheetsForUsedBullets() const;

    /** How many times the presentation has been walked for its bullets since it was opened.
     */
    SAL_DLLPRIVATE sal_uInt32 GetUsedBulletWalkCount() const { return mnUsedBulletWalks; }

    /** How many times the style sheets have been walked for their bullets since the
        presentation was opened.
     */
    SAL_DLLPRIVATE sal_uInt32 GetStyleSheetBulletWalkCount() const
    {
        return mnStyleSheetBulletWalks;
    }

    SAL_DLLPRIVATE void UpdatePageRelativeURLs(
        std::u16string_view aOldName, std::u16string_view aNewName);

    SAL_DLLPRIVATE static void SetCalcFieldValueHdl( ::Outliner* pOutliner);

    /** Extract the base layout name from a layout name by removing the separator and anything after it
     * @param rLayoutName The full layout name that may include a separator and suffix
     * @return The base layout name without separator and suffix
     */
    static OUString GetBaseLayoutName(std::u16string_view rLayoutName);

    /** Generate a new layout name based on the original name by appending a number to it
     * @param aOriginalName The original layout name
     * @return A new layout name that is unique and based on the original name
     */
    static OUString GenerateNewLayoutName(std::u16string_view rOriginalName);

    // True when no master page of rDoc carries the layout name rCandidate and no presentation
    // style sheet is named after it.
    static bool IsLayoutNameUnused(const SdDrawDocument& rDoc, std::u16string_view rCandidate);

    // Gives back a layout name that neither document uses and that rAlsoTaken does not
    // list, counting up from rWanted. Passing null for pOtherDoc asks about rDoc alone.
    static OUString GetUnusedLayoutName(const SdDrawDocument& rDoc,
                                        const SdDrawDocument* pOtherDoc,
                                        const std::vector<OUString>& rAlsoTaken,
                                        const OUString& rWanted);

    SAL_DLLPRIVATE sal_uInt16 GetAnnotationAuthorIndex( const OUString& rAuthor );

    SAL_DLLPRIVATE bool IsEmbedFonts() const { return mbEmbedFonts; }
    SAL_DLLPRIVATE bool IsEmbedUsedFontsOnly() const { return mbEmbedUsedFontsOnly; }
    SAL_DLLPRIVATE bool IsEmbedFontScriptLatin() const { return mbEmbedFontScriptLatin; }
    SAL_DLLPRIVATE bool IsEmbedFontScriptAsian() const { return mbEmbedFontScriptAsian; }
    SAL_DLLPRIVATE bool IsEmbedFontScriptComplex() const { return mbEmbedFontScriptComplex; }

    SAL_DLLPRIVATE void SetEmbedFonts(bool bUse) { mbEmbedFonts = bUse; }
    SAL_DLLPRIVATE void SetEmbedUsedFontsOnly(bool bUse) { mbEmbedUsedFontsOnly = bUse; }
    SAL_DLLPRIVATE void SetEmbedFontScriptLatin(bool bUse) { mbEmbedFontScriptLatin = bUse; }
    SAL_DLLPRIVATE void SetEmbedFontScriptAsian(bool bUse) { mbEmbedFontScriptAsian = bUse; }
    SAL_DLLPRIVATE void SetEmbedFontScriptComplex(bool bUse) { mbEmbedFontScriptComplex = bUse; }

    sal_Int32 getImagePreferredDPI() const override { return mnImagePreferredDPI; }
    void setImagePreferredDPI(sal_Int32 nValue) { mnImagePreferredDPI = nValue; }

    void dumpAsXml(xmlTextWriterPtr pWriter) const override;

    /** Create a new master page based on an existing master page.
     *  This function is useful for copy/paste operations of master pages.
     *
     *  @param pSourceMasterPage The master page to copy from.
     *  @param pBookmarkDoc The document containing the source master page. If null, assumes this document.
     *  @param bUndo Whether to support undo for this operation.
     *  @param sNewName Optional new name for the master page. If empty, a new name will be generated.
     *  @param nInsertPos Position in the list of master pages for the new master, with its notes
     *                    master after it. SDRPAGE_NOTFOUND puts them at the end of the list.
     *  @return The newly created master page.
     */
    SdPage* AddNewMasterPageFromExisting(
        const SdPage* pSourceMasterPage,
        SdDrawDocument* pBookmarkDoc = nullptr,
        bool bUndo = true,
        const OUString& sNewName = OUString(),
        sal_uInt16 nInsertPos = SDRPAGE_NOTFOUND);

    void StoreCanvasPage(SdPage* pPage)
    {
        mpCanvasPage = pPage;
        if (pPage)
            mbCanvasPageSettingUsed = true;
    }

private:

    void UpdatePageRelativeURLsImpl(const std::function<void(const SvxFieldItem & rFieldItem, editeng::SvxFieldItemUpdater& rFieldItemUpdater)>& rItemCallback);

    /** This member stores the printer independent layout mode.  Please
        refer to <member>SetPrinterIndependentLayout()</member> for its
        values.
    */
    sal_Int32 mnPrinterIndependentLayout;

    /** Insert a given set of standard and notes page after the given <argument>pCurrentPage</argument>.
        @param pCurrentPage
            This page and its associated notes/standard page is copied.
        @param ePageKind
            This specifies whether <argument>pCurrentPage</argument> is a
            standard (draw) page or a notes page.
        @param sStandardPageName
            Name of the standard page.  An empty string leads to using an
            automatically created name.
        @param sNotesPageName
            Name of the standard page.  An empty string leads to using an
            automatically created name.
        @param bIsPageBack
            This flag indicates whether to show the background shape.
        @param bIsPageObj
            This flag indicates whether to show the shapes on the master page.
        @param pStandardPage
            The standard page to insert.
        @param pNotesPage
            The notes page to insert.
        @param nInsertPosition
            Position where to insert the standard page.  When -1 then the
            new page set is inserted after the current page.

        @return
            Returns an index of the inserted pages that can be used with the
            <member>GetSdPage()</member> method.
    */
    SAL_DLLPRIVATE sal_uInt16 InsertPageSet (
        SdPage* pCurrentPage,
        PageKind ePageKind,
        const OUString& sStandardPageName,
        const OUString& sNotesPageName,
        bool bIsPageBack,
        bool bIsPageObj,
        SdPage* pStandardPage,
        SdPage* pNotesPage,
        sal_Int32 nInsertPosition);

    /** Set up a newly created page and insert it into the list of pages.
        @param pPreviousPage
            A page to take the size and border geometry from.
        @param pPage
            This is the page to set up and insert.
        @param sPageName
            The name of the new page.
        @param nInsertionPoint
            Index of the page before which the new page will be inserted.
        @param bIsPageBack
            This flag indicates whether to show the background shape.
        @param bIsPageObj
            This flag indicates whether to show the shapes on the master
            page.
    */
    SAL_DLLPRIVATE void SetupNewPage (
        SdPage const * pPreviousPage,
        SdPage* pPage,
        const OUString& sPageName,
        sal_uInt16 nInsertionPoint,
        bool bIsPageBack,
        bool bIsPageObj);

    SAL_DLLPRIVATE void populatePagePreviewsGrid();
    SAL_DLLPRIVATE void updatePagePreviewsGrid(const SdPage* pPage);
    SAL_DLLPRIVATE void connectPagePreviews();

    SAL_DLLPRIVATE virtual void PageListChanged() override;
    SAL_DLLPRIVATE virtual void MasterPageListChanged() override;
};

namespace sd
{

/**an instance of this guard disables modification of a document
 during its lifetime*/
class ModifyGuard
{
public:
    ModifyGuard( SdDrawDocument* pDoc );
    ~ModifyGuard();

private:
    void init();

    DrawDocShell* mpDocShell;
    SdDrawDocument* mpDoc;
    bool mbIsEnableSetModified;
    bool mbIsDocumentChanged;
};

}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
