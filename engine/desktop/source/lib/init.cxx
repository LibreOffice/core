/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <sfx2/kit/helper.hxx>
#include <sfx2/kit/ParsedCommand.hxx>
#include <sfx2/notebookbar/SfxNotebookBar.hxx>
#include <sal/types.h>
#include <svx/sdr/contact/viewcontact.hxx>
#include <svx/svdpage.hxx>
#include <svx/svdoashp.hxx>
#include <svx/svdograf.hxx>
#include <svx/svdoole2.hxx>
#include <svx/svdglue.hxx>
#include <svx/svdomeas.hxx>
#include <svx/svdopath.hxx>
#include <tools/UniqueID.hxx>
#include <svx/VectorObjectContent.hxx>
#include <svx/VectorPart.hxx>
#include <cmath>

#include <basegfx/matrix/b2dhommatrixtools.hxx>
#include <basegfx/range/b2drange.hxx>
#include <basegfx/numeric/ftools.hxx>
#include <basegfx/polygon/b2dpolygon.hxx>
#include <basegfx/polygon/b2dpolypolygontools.hxx>
#include <svx/svdpagv.hxx>
#include <svx/svdouno.hxx>
#include <svx/svdotable.hxx>
#include <svx/sdr/table/tablecontroller.hxx>
#include <svx/sdrpagewindow.hxx>
#include <svx/sdrpaintwindow.hxx>
#include <com/sun/star/awt/XCheckBox.hpp>
#include <com/sun/star/awt/XRadioButton.hpp>
#include <com/sun/star/awt/XListBox.hpp>
#include <com/sun/star/awt/XScrollBar.hpp>
#include <com/sun/star/awt/XSpinField.hpp>
#include <com/sun/star/awt/XDateField.hpp>
#include <com/sun/star/awt/XTimeField.hpp>
#include <com/sun/star/awt/MouseButton.hpp>
#include <com/sun/star/form/FormComponentType.hpp>
#include <com/sun/star/awt/XMouseListener.hpp>
#include <com/sun/star/graphic/XGraphic.hpp>
#include <com/sun/star/util/Date.hpp>
#include <com/sun/star/awt/XTextComponent.hpp>
#include <com/sun/star/accessibility/XAccessibleAction.hpp>
#include <comphelper/OAccessible.hxx>
#include <toolkit/helper/vclunohelper.hxx>
#include <svx/svdogrp.hxx>
#include <svx/svdtrans.hxx>
#include <svx/diagram/DiagramHelper_svx.hxx>
#include <config_buildconfig.h>
#include <config_cairo_rgba.h>
#include <config_features.h>
#include <config_vclplug.h>
#include <editeng/unolingu.hxx>
#include <boost/property_tree/ptree_fwd.hpp>

#if HAVE_FEATURE_QUICKJS
#include <jsuno/jsuno.hxx>
#include <prelude.hxx>
#endif

#include <stdio.h>

#ifdef IOS
#include <sys/mman.h>
#include <sys/stat.h>
#include <unicode/udata.h>
#include <unicode/ucnv.h>
#include <premac.h>
#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#include <postmac.h>
#endif

#undef HAVE_MALLOC_TRIM

#ifdef UNX
#  include <fcntl.h>
#endif
#ifdef LINUX
#if defined __GLIBC__
#  include <malloc.h>
#  define HAVE_MALLOC_TRIM
#endif
#endif

#ifdef ANDROID
#include <osl/detail/android-bootstrap.h>
#endif

#ifdef __EMSCRIPTEN__
#include <osl/detail/emscripten-bootstrap.h>
#endif

#include <cassert>
#include <algorithm>
#include <limits>
#include <memory>
#include <vector>
#include <chrono>
#include <optional>
#include <set>
#include <functional>
#include <map>
#include <iostream>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>

#include <boost/property_tree/json_parser.hpp>
#include <boost/algorithm/string.hpp>

#include <COKit/COKit.hxx>

#include <sal/log.hxx>
#include <sot/exchange.hxx>
#include <sot/formats.hxx>
#include <utility>
#include <vcl/commandinfoprovider.hxx>
#include <vcl/dropcache.hxx>
#include <vcl/errinf.hxx>
#include <vcl/idletask.hxx>
#include <vcl/kit.hxx>
#include <o3tl/any.hxx>
#include <o3tl/safeint.hxx>
#include <o3tl/sorted_vector.hxx>
#include <o3tl/unit_conversion.hxx>
#include <o3tl/string_view.hxx>
#include <config_folders.h>

#include <osl/file.hxx>
#include <osl/process.h>
#include <osl/thread.h>
#include <rtl/bootstrap.hxx>
#include <rtl/strbuf.hxx>
#include <rtl/ustrbuf.hxx>
#include <rtl/uri.hxx>
#include <svl/cryptosign.hxx>
#include <linguistic/misc.hxx>
#include <salhelper/timer.hxx>
#include <drawinglayer/primitive2d/BufferedDecompositionFlusher.hxx>
#include <cppuhelper/bootstrap.hxx>
#include <comphelper/DirectoryHelper.hxx>
#include <comphelper/random.hxx>
#include <comphelper/base64.hxx>
#include <comphelper/dispatchcommand.hxx>
#include <comphelper/docpasswordhelper.hxx>
#include <comphelper/embeddedobjectcontainer.hxx>
#include <comphelper/kit.hxx>
#include <comphelper/legacyunoapinotice.hxx>
#include <comphelper/processfactory.hxx>
#include <comphelper/string.hxx>
#include <comphelper/profilezone.hxx>
#include <comphelper/propertysequence.hxx>
#include <comphelper/propertyvalue.hxx>
#include <comphelper/scopeguard.hxx>
#include <comphelper/threadpool.hxx>
#include <comphelper/types.hxx>
#include <comphelper/sequenceashashmap.hxx>
#include <comphelper/xmlencode.hxx>

#include <cpo/connection/XConnection.hpp>
#include <com/sun/star/document/MacroExecMode.hpp>
#include <com/sun/star/beans/NamedValue.hpp>
#include <com/sun/star/beans/XPropertyAccess.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/beans/XPropertySetInfo.hpp>
#include <com/sun/star/container/XNameAccess.hpp>
#include <com/sun/star/document/XTypeDetection.hpp>
#include <com/sun/star/frame/Desktop.hpp>
#include <com/sun/star/frame/DispatchResultEvent.hpp>
#include <com/sun/star/frame/DispatchResultState.hpp>
#include <com/sun/star/frame/ModuleManager.hpp>
#include <com/sun/star/frame/XDispatchProvider.hpp>
#include <com/sun/star/frame/XDispatchResultListener.hpp>
#include <com/sun/star/frame/XSynchronousDispatch.hpp>
#include <com/sun/star/frame/XStorable.hpp>
#include <com/sun/star/lang/Locale.hpp>
#include <com/sun/star/lang/XComponent.hpp>
#include <com/sun/star/lang/XMultiServiceFactory.hpp>
#include <com/sun/star/style/XStyleFamiliesSupplier.hpp>
#include <com/sun/star/util/thePathSettings.hpp>
#include <com/sun/star/util/PathSubstitution.hpp>
#include <com/sun/star/util/URLTransformer.hpp>
#include <com/sun/star/util/XFlushable.hpp>
#include <com/sun/star/configuration/theDefaultProvider.hpp>
#include <com/sun/star/container/XHierarchicalNameAccess.hpp>
#include <com/sun/star/configuration/Update.hpp>
#include <com/sun/star/datatransfer/clipboard/XClipboard.hpp>
#include <com/sun/star/datatransfer/UnsupportedFlavorException.hpp>
#include <com/sun/star/datatransfer/XTransferable2.hpp>
#include <com/sun/star/text/TextContentAnchorType.hpp>
#include <com/sun/star/document/XRedlinesSupplier.hpp>
#include <cpo/ui/GlobalAcceleratorConfiguration.hpp>
#include <cpo/ui/theModuleUIConfigurationManagerSupplier.hpp>
#include <cpo/bridge/BridgeFactory.hpp>
#include <cpo/bridge/XBridgeFactory.hpp>
#include <cpo/bridge/XBridge.hpp>
#include <cpo/uno/XNamingService.hpp>

#include <cpo/xml/crypto/SEInitializer.hpp>
#include <cpo/xml/crypto/XSEInitializer.hpp>
#include <cpo/xml/crypto/XSecurityEnvironment.hpp>
#include <cpo/xml/crypto/XCertificateCreator.hpp>
#include <cpo/security/XCertificate.hpp>

#include <com/sun/star/linguistic2/DictionaryList.hpp>
#include <com/sun/star/linguistic2/DictionaryType.hpp>
#include <com/sun/star/linguistic2/XDictionaryEntry.hpp>
#include <com/sun/star/linguistic2/LinguServiceManager.hpp>
#include <com/sun/star/linguistic2/XSpellChecker.hpp>
#include <com/sun/star/linguistic2/XProofreader.hpp>
#include <com/sun/star/i18n/LocaleCalendar.hpp>
#include <com/sun/star/i18n/ScriptType.hpp>
#include <com/sun/star/i18n/BreakIterator.hpp>
#include <com/sun/star/lang/DisposedException.hpp>
#include <com/sun/star/drawing/XShape.hpp>
#include <com/sun/star/util/XModifiable.hpp>
#include <cpo/view/XSelectionSupplier.hpp>

#include <editeng/acorrcfg.hxx>
#include <editeng/flstitem.hxx>
#ifdef IOS
#include <sfx2/app.hxx>
#endif
#include <sfx2/cokitfilepicker.hxx>
#if HAVE_FEATURE_AVMEDIA
#include <avmedia/mediawindow.hxx>
#endif
#include <sfx2/objsh.hxx>
#include <sfx2/docfilt.hxx>
#include <sfx2/fcontnr.hxx>
#include <sfx2/docfile.hxx>
#include <sfx2/frame.hxx>
#include <sfx2/sfxsids.hrc>
#include <sfx2/ipclient.hxx>
#include <svl/stritem.hxx>
#include <vcl/filter/PDFiumLibrary.hxx>
#include <vcl/pdf/HybridPDF.hxx>
#include <sfx2/viewsh.hxx>
#include <sfx2/viewfrm.hxx>
#include <sfx2/bindings.hxx>
#include <sfx2/msgpool.hxx>
#include <sfx2/dispatch.hxx>
#include <sfx2/shell.hxx>
#include <sfx2/kit/componenthelpers.hxx>
#include <sfx2/DocumentSigner.hxx>
#include <sfx2/sidebar/Sidebar.hxx>
#include <sfx2/kit/unocommandlist.hxx>
#include <svl/numformat.hxx>
#include <svx/dialmgr.hxx>
#include <svx/strings.hrc>
#include <svx/svdmodel.hxx>
#include <svx/svdoutl.hxx>
#include <svx/svdview.hxx>
#include <svx/svddrag.hxx>
#include <svx/svdhdl.hxx>
#include <svx/svdundo.hxx>
#include <svx/e3dsceneupdater.hxx>
#include <svx/e3dundo.hxx>
#include <svx/obj3d.hxx>
#include <svx/scene3d.hxx>
#include <svx/svditer.hxx>
#include <svx/svxids.hrc>
#include <svx/ucsubset.hxx>
#include <svx/PaletteManager.hxx>
#include <vcl/vclevent.hxx>
#include <vcl/event.hxx>
#include <vcl/GestureEventPan.hxx>
#include <vcl/svapp.hxx>
#include <unotools/resmgr.hxx>
#include <tools/date.hxx>
#include <tools/debug.hxx>
#include <tools/fract.hxx>
#include <tools/json_writer.hxx>
#include <tools/urlobj.hxx>
#include <tools/wldcrd.hxx>
#include <svtools/ctrltool.hxx>
#include <svtools/langtab.hxx>
#include <vcl/fontcharmap.hxx>
#ifdef IOS
#include <vcl/sysdata.hxx>
#endif
#include <vcl/virdev.hxx>
#include <vcl/ImageTree.hxx>
#include <vcl/ITiledRenderable.hxx>
#include <vcl/IVectorParts.hxx>
#include <vcl/dialoghelper.hxx>
#if defined(_WIN32) && !USE_HEADLESS_CODE
#include <vcl/BitmapTools.hxx>
#endif
#include <unicode/uchar.h>
#include <unotools/securityoptions.hxx>
#include <unotools/confignode.hxx>
#include <unotools/syslocaleoptions.hxx>
#include <unotools/mediadescriptor.hxx>
#include <unotools/pathoptions.hxx>
#include <unotools/tempfile.hxx>
#include <unotools/streamwrap.hxx>
#include <osl/module.hxx>
#include <comphelper/sequence.hxx>
#include <sfx2/sfxbasemodel.hxx>
#include <svl/undo.hxx>
#include <unotools/datetime.hxx>
#include <unotools/fontdefs.hxx>
#include <i18nlangtag/mslangid.hxx>
#include <i18nlangtag/languagetag.hxx>
#include <vcl/abstdlg.hxx>
#include <comphelper/diagnose_ex.hxx>
#include <vcl/uitest/uiobject.hxx>
#include <vcl/jsdialog/executor.hxx>
#include <vcl/scheduler.hxx>

// Needed for getUndoManager()
#include <com/sun/star/document/XUndoManager.hpp>
#include <com/sun/star/document/XUndoManagerSupplier.hpp>
#include <com/sun/star/document/XLinkTargetSupplier.hpp>
#include <editeng/sizeitem.hxx>
#include <svx/rulritem.hxx>
#include <svx/pageitem.hxx>

#include <app.hxx>
#include <sal/main.h>

#include "../app/cmdlineargs.hxx"
// We also need to hackily be able to start the main libreoffice thread:
#include "../app/sofficemain.h"
#include "../app/officeipcthread.hxx"
#include <lib/init.hxx>
#include <lib/CallbackFlushHandler.hxx>
#include <lib/l10ntranslate.hxx>

#include "kitinteractionhandler.hxx"
#include "kitclipboard.hxx"
#include "kitproofreader.hxx"
#include "kitremotechecker.hxx"
#include "kittranslation.hxx"
#include "kitcommand.hxx"
#include <officecfg/Office/Common.hxx>
#include <officecfg/Office/Draw.hxx>
#include <officecfg/Office/Impress.hxx>
#include <officecfg/Office/Linguistic.hxx>
#include <officecfg/Office/UI/ToolbarMode.hxx>
#include <unotools/optionsdlg.hxx>
#include <svl/ctloptions.hxx>
#include <svtools/colorcfg.hxx>
#include <svtools/miscopt.hxx>
#include <unotools/cmdoptions.hxx>
#include <unotools/lingucfg.hxx>
#include <unotools/moduleoptions.hxx>
#include <unotools/searchopt.hxx>
#include <unotools/useroptions.hxx>
#include <vcl/settings.hxx>

#include <officecfg/Setup.hxx>
#include <cpo/ui/XAcceleratorConfiguration.hpp>
#include <svtools/acceleratorexecute.hxx>

#include <tools/hostfilter.hxx>

using namespace css;
using namespace vcl;
using namespace desktop;
using namespace utl;
using namespace ::cpo::bridge;
using namespace ::cpo;
using namespace ::cpo::uno;
using namespace lang;

#ifdef UNX

static int urandom = -1;

extern "C" {
    int SAL_JNI_EXPORT kit_open_urandom()
    {
        return dup(urandom);
    }
};

#endif



static COKitImpl *gImpl = nullptr;
static bool cok_preinit_2_called = false;
static bool gUseCompactFonts = false;
static bool bInitialized = false;

void desktop::SetLastExceptionMsg(const OUString& s)
{
    SAL_WARN_IF(!s.isEmpty(), "kit", "kit exception '" + s + "'");
    if (gImpl)
        gImpl->maLastExceptionMsg = s;
}

namespace {

struct ExtensionMap
{
    std::string_view extn;
    OUString filterName;
};

class TraceEventDumper : public AutoTimer
{
    static const int dumpTimeoutMS = 5000;

public:
    TraceEventDumper() : AutoTimer( "Trace Event dumper" )
    {
        SetTimeout(dumpTimeoutMS);
        Start();
    }

    virtual void Invoke() override
    {
        flushRecordings();
    }

    static void flushRecordings()
    {
        const cpo::uno::Sequence<OUString> aEvents =
            comphelper::TraceEvent::getRecordingAndClear();
        OStringBuffer aOutput;
        for (const auto &s : aEvents)
        {
            aOutput.append(OUStringToOString(s, RTL_TEXTENCODING_UTF8)
                + "\n");
        }
        if (aOutput.getLength() > 0)
        {
            OString aChunk = aOutput.makeStringAndClear();
            if (gImpl && gImpl->mpCallback)
                gImpl->mpCallback(COKitCallbackType::PROFILE_FRAME, aChunk.getStr(), gImpl->mpCallbackData);
        }
    }
};

TraceEventDumper *traceEventDumper = nullptr;

constexpr ExtensionMap aWriterExtensionMap[] =
{
    { "doc",   u"MS Word 97"_ustr },
    { "docm",  u"Office Open XML Text VBA"_ustr },
    { "docx",  u"Office Open XML Text"_ustr },
    { "fodt",  u"OpenDocument Text Flat XML"_ustr },
    { "html",  u"HTML (StarWriter)"_ustr },
    { "odt",   u"writer8"_ustr },
    { "ott",   u"writer8_template"_ustr },
    { "pdf",   u"writer_pdf_Export"_ustr },
    { "epub",  u"EPUB"_ustr },
    { "rtf",   u"Rich Text Format"_ustr },
    { "txt",   u"Text"_ustr },
    { "xhtml", u"XHTML Writer File"_ustr },
    { "png",   u"writer_png_Export"_ustr },
    { "xml",   u"writer_indexing_export"_ustr },
    { "md",    u"Markdown"_ustr },
};

// a master document has its own filters; all but odm and otm write one document that holds the
// content of its linked sections
constexpr ExtensionMap aWriterGlobalExtensionMap[] =
{
    { "doc",   u"writerglobal8_MS_Word_97"_ustr },
    { "docx",  u"writerglobal8_OOXML"_ustr },
    { "epub",  u"writerglobal8_EPUB"_ustr },
    { "html",  u"writerglobal8_HTML"_ustr },
    { "md",    u"writerglobal8_Markdown"_ustr },
    { "odm",   u"writerglobal8"_ustr },
    { "odt",   u"writerglobal8_writer"_ustr },
    { "otm",   u"writerglobal8_template"_ustr },
    { "pdf",   u"writer_globaldocument_pdf_Export"_ustr },
    { "rtf",   u"writerglobal8_RTF"_ustr },
};

constexpr ExtensionMap aCalcExtensionMap[] =
{
    { "csv",   u"Text - txt - csv (StarCalc)"_ustr },
    { "fods",  u"OpenDocument Spreadsheet Flat XML"_ustr },
    { "html",  u"HTML (StarCalc)"_ustr },
    { "ods",   u"calc8"_ustr },
    { "ots",   u"calc8_template"_ustr },
    { "pdf",   u"calc_pdf_Export"_ustr },
    { "xhtml", u"XHTML Calc File"_ustr },
    { "xls",   u"MS Excel 97"_ustr },
    { "xlsm",  u"Calc Office Open XML VBA"_ustr },
    { "xlsx",  u"Calc Office Open XML"_ustr },
    { "png",   u"calc_png_Export"_ustr },
};

constexpr ExtensionMap aImpressExtensionMap[] =
{
    { "fodp",  u"OpenDocument Presentation Flat XML"_ustr },
    { "html",  u"impress_html_Export"_ustr },
    { "odg",   u"impress8_draw"_ustr },
    { "odp",   u"impress8"_ustr },
    { "otp",   u"impress8_template"_ustr },
    { "pdf",   u"impress_pdf_Export"_ustr },
    { "potm",  u"Impress MS PowerPoint 2007 XML Template"_ustr },
    { "potx",  u"Impress MS PowerPoint 2007 XML Template"_ustr },
    { "pot",   u"MS PowerPoint 97 Vorlage"_ustr },
    { "pptm",  u"Impress MS PowerPoint 2007 XML VBA"_ustr },
    { "ppsx",  u"Impress MS PowerPoint 2007 XML AutoPlay"_ustr },
    { "pptx",  u"Impress MS PowerPoint 2007 XML"_ustr },
    { "pps",   u"MS PowerPoint 97 AutoPlay"_ustr },
    { "ppt",   u"MS PowerPoint 97"_ustr },
    { "svg",   u"impress_svg_Export"_ustr },
    { "xhtml", u"XHTML Impress File"_ustr },
    { "png",   u"impress_png_Export"_ustr },
    { "bmp",   u"impress_bmp_Export"_ustr },
    { "gif",   u"impress_gif_Export"_ustr },
    { "tif",   u"impress_tif_Export"_ustr },
    { "tiff",  u"impress_tif_Export"_ustr }, // tif and tiff are the same format: see https://developer.mozilla.org/en-US/docs/Web/Media/Formats/Image_types#tiff_tagged_image_file_format
};

constexpr ExtensionMap aDrawExtensionMap[] =
{
    { "fodg",  u"OpenDocument Drawing Flat XML"_ustr },
    { "html",  u"draw_html_Export"_ustr },
    { "odg",   u"draw8"_ustr },
    { "pdf",   u"draw_pdf_Export"_ustr },
    { "svg",   u"draw_svg_Export"_ustr },
    { "xhtml", u"XHTML Draw File"_ustr },
    { "png",   u"draw_png_Export"_ustr },
};

OUString getUString(const char* pString)
{
    if (pString == nullptr)
        return OUString();

    return OStringToOUString(pString, RTL_TEXTENCODING_UTF8);
}

std::string_view asStringView(std::span<const unsigned char> aBytes)
{
    return std::string_view(reinterpret_cast<const char*>(aBytes.data()), aBytes.size());
}

// The length is carried over, so a string with an embedded \0 survives the copy.
std::string convertOStringToStdString(const OString &rStr)
{
    return std::string(rStr);
}

std::string convertOUStringToStdString(std::u16string_view aStr)
{
    return convertOStringToStdString(OUStringToOString(aStr, RTL_TEXTENCODING_UTF8));
}

/// Try to convert a relative URL to an absolute one, unless it already looks like a URL.
OUString getAbsoluteURL(const char* pURL)
{
    OUString aURL(getUString(pURL));
    if (aURL.isEmpty())
        return aURL;

    // convert relative paths to absolute ones
    OUString aWorkingDir;
    osl_getProcessWorkingDir(&aWorkingDir.pData);
    if (!aWorkingDir.endsWith("/"))
        aWorkingDir += "/";

    try
    {
        return rtl::Uri::convertRelToAbs(aWorkingDir, aURL);
    }
    catch (const rtl::MalformedUriException &)
    {
    }

    return OUString();
}

} // unnamed namespace

std::vector<beans::PropertyValue> desktop::jsonToPropertyValuesVector(const char* pJSON)
{
    std::vector<beans::PropertyValue> aArguments;
    if (pJSON && pJSON[0] != '\0')
    {
        aArguments = comphelper::JsonToPropertyValues(pJSON);
    }
    return aArguments;
}

static void extractLinks(const uno::Reference< container::XNameAccess >& xLinks, bool subcontent, tools::JsonWriter& aJson)
{
    for (const OUString& aLink : xLinks->getElementNames())
    {
        cpo::uno::Any aAny;

        try
        {
            aAny = xLinks->getByName( aLink );
        }
        catch(const cpo::uno::Exception&)
        {
            // if the name of the target was invalid (like empty headings)
            // no object can be provided
            continue;
        }

        uno::Reference< beans::XPropertySet > xTarget;
        if( aAny >>= xTarget )
        {
            try
            {
                // get name to display
                aAny = xTarget->getPropertyValue(u"LinkDisplayName"_ustr);
                OUString aStrDisplayname;
                aAny >>= aStrDisplayname;

                if (subcontent)
                {
                    aJson.put(aStrDisplayname, aLink);
                }
                else
                {
                    uno::Reference<lang::XServiceInfo> xSI(xTarget, uno::UNO_QUERY_THROW);
                    if (xSI->supportsService(u"com.sun.star.document.LinkTarget"_ustr))
                    {
                        aJson.put(aStrDisplayname, aLink);
                        continue;
                    }
                    else
                    {
                        auto aNode = aJson.startNode(
                            OUStringToOString(aStrDisplayname, RTL_TEXTENCODING_UTF8));

                        uno::Reference< document::XLinkTargetSupplier > xLTS( xTarget, uno::UNO_QUERY );
                        if( xLTS.is() )
                            extractLinks(xLTS->getLinks(), true, aJson);
                    }
                }
            }
            catch(...)
            {
                SAL_WARN("kit", "extractLinks: Exception");
            }
        }
    }
}

static void unoAnyToJson(tools::JsonWriter& rJson, std::string_view pNodeName, const cpo::uno::Any& anyItem)
{
    auto aNode = rJson.startNode(pNodeName);
    OUString aType = anyItem.getValueTypeName();
    rJson.put("type", aType);

    if (aType == "string")
        rJson.put("value", anyItem.get<OUString>());
    else if (aType == "unsigned long")
        rJson.put("value", OString::number(anyItem.get<sal_uInt32>()));
    else if (aType == "long")
        rJson.put("value", OString::number(anyItem.get<sal_Int32>()));
    else if (aType == "[]any")
    {
        cpo::uno::Sequence<cpo::uno::Any> aSeq;
        if (anyItem >>= aSeq)
        {
            auto valueNode = rJson.startNode("value");

            for (auto i = 0; i < aSeq.getLength(); ++i)
            {
                unoAnyToJson(rJson, OString::number(i), aSeq[i]);
            }
        }
    }
}

namespace desktop {

RectangleAndPart RectangleAndPart::Create(const OString& rPayload)
{
    RectangleAndPart aRet;
    if (rPayload.startsWith("EMPTY")) // payload starts with "EMPTY"
    {
        aRet.m_aRectangle = tools::Rectangle(0, 0, KitHelper::MaxTwips, KitHelper::MaxTwips);

        int nSeparatorPos = rPayload.indexOf(',', 6);
        bool bHasMode = nSeparatorPos > 0;
        if (bHasMode)
        {
            aRet.m_aPart = OString(o3tl::trim(rPayload.subView(6, nSeparatorPos - 6)));
            assert(rPayload.getLength() > nSeparatorPos);
            aRet.m_nMode = o3tl::toInt32(rPayload.subView(nSeparatorPos + 1));
        }
        else
        {
            aRet.m_aPart = OString(o3tl::trim(rPayload.subView(6)));
            aRet.m_nMode = 0;
        }

        return aRet;
    }

    // Read '<left>, <top>, <width>, <height>[, <part>, <mode>]'. C++ streams are simpler but slower.
    const char* pos = rPayload.getStr();
    const char* end = rPayload.getStr() + rPayload.getLength();
    tools::Long nLeft = rtl_str_toInt64_WithLength(pos, 10, end - pos);
    while (pos < end && *pos != ',')
        ++pos;
    if (pos < end)
        ++pos;
    assert(pos < end);
    tools::Long nTop = rtl_str_toInt64_WithLength(pos, 10, end - pos);
    while (pos < end && *pos != ',')
        ++pos;
    if (pos < end)
        ++pos;
    assert(pos < end);
    tools::Long nWidth = rtl_str_toInt64_WithLength(pos, 10, end - pos);
    while (pos < end && *pos != ',')
        ++pos;
    if (pos < end)
        ++pos;
    assert(pos < end);
    tools::Long nHeight = rtl_str_toInt64_WithLength(pos, 10, end - pos);
    tools::Long nMode = 0;

    while (pos < end && *pos != ',')
        ++pos;
    if (pos < end)
        ++pos;
    assert(pos < end);
    const char* pPartStart = pos;
    while (pos < end && *pos != ',')
        ++pos;
    OString aPart(o3tl::trim(std::string_view(pPartStart, pos - pPartStart)));

    if (pos < end)
    {
        ++pos;
        assert(pos < end);
        nMode = rtl_str_toInt64_WithLength(pos, 10, end - pos);
    }

    aRet.m_aRectangle = SanitizedRectangle(nLeft, nTop, nWidth, nHeight);
    aRet.m_aPart = std::move(aPart);
    aRet.m_nMode = nMode;
    return aRet;
}

tools::Rectangle RectangleAndPart::SanitizedRectangle(tools::Long nLeft, tools::Long nTop, tools::Long nWidth, tools::Long nHeight)
{
    if (nWidth <= 0 || nHeight <= 0)
        return tools::Rectangle();

    // The top-left corner starts at (0, 0).
    // Anything negative is invalid.
    if (nLeft < 0)
    {
        nWidth += nLeft;
        nLeft = 0;
    }

    if (nTop < 0)
    {
        nHeight += nTop;
        nTop = 0;
    }

    if (nWidth > 0 && nHeight > 0)
        return tools::Rectangle(nLeft, nTop, nLeft + nWidth, nTop + nHeight);
    // Else set empty rect.
    return tools::Rectangle();
}

tools::Rectangle RectangleAndPart::SanitizedRectangle(const tools::Rectangle& rect)
{
    return SanitizedRectangle(rect.Left(), rect.Top(), rect.getOpenWidth(), rect.getOpenHeight());
}

} // namespace desktop

// Wonder global state ...
static uno::Reference<cpo::uno::XComponentContext> xContext;
static uno::Reference<css::lang::XMultiServiceFactory> xSFactory;
static uno::Reference<css::lang::XMultiComponentFactory> xFactory;

namespace {

OUString lcl_getCurrentDocumentMimeType(const COKitDocumentImpl* pDocument)
{
    SfxBaseModel* pBaseModel = dynamic_cast<SfxBaseModel*>(pDocument->mxComponent.get());
    if (!pBaseModel)
        return u""_ustr;

    SfxObjectShell* pObjectShell = pBaseModel->GetObjectShell();
    if (!pObjectShell)
        return u""_ustr;

    SfxMedium* pMedium = pObjectShell->GetMedium();
    if (!pMedium)
        return u""_ustr;

    auto pFilter = pMedium->GetFilter();
    if (!pFilter)
        return u""_ustr;

    return pFilter->GetMimeType();
}

// Gets an undo manager to enter and exit undo context. Needed by ToggleOrientation
cpo::uno::Reference< css::document::XUndoManager > getUndoManager( const cpo::uno::Reference< css::frame::XFrame >& rxFrame )
{
    const cpo::uno::Reference< css::frame::XController > xController = rxFrame->getController();
    if ( xController.is() )
    {
        const cpo::uno::Reference< css::frame::XModel > xModel = xController->getModel();
        if ( xModel.is() )
        {
            const cpo::uno::Reference< css::document::XUndoManagerSupplier > xSuppUndo( xModel, cpo::uno::UNO_QUERY_THROW );
            return cpo::uno::Reference< css::document::XUndoManager >( xSuppUndo->getUndoManager(), cpo::uno::UNO_SET_THROW );
        }
    }

    return cpo::uno::Reference< css::document::XUndoManager > ();
}

// Adjusts page margins for Writer doc. Needed by ToggleOrientation
void ExecuteMarginLRChange(
    const tools::Long nPageLeftMargin,
    const tools::Long nPageRightMargin,
    SvxLongLRSpaceItem* pPageLRMarginItem)
{
    pPageLRMarginItem->SetLeft( nPageLeftMargin );
    pPageLRMarginItem->SetRight( nPageRightMargin );
    SfxViewShell* pViewSh = SfxViewShell::Current();
    if (!pViewSh)
        return;
    pViewSh->GetDispatcher()->ExecuteList(SID_ATTR_PAGE_LRSPACE,
            SfxCallMode::SLOT, { pPageLRMarginItem });
}

// Adjusts page margins for Writer doc. Needed by ToggleOrientation
void ExecuteMarginULChange(
        const tools::Long nPageTopMargin,
        const tools::Long nPageBottomMargin,
        SvxLongULSpaceItem* pPageULMarginItem)
{
    pPageULMarginItem->SetUpper( nPageTopMargin );
    pPageULMarginItem->SetLower( nPageBottomMargin );
    SfxViewShell* pViewSh = SfxViewShell::Current();
    if (!pViewSh)
        return;
    pViewSh->GetDispatcher()->ExecuteList(SID_ATTR_PAGE_ULSPACE,
            SfxCallMode::SLOT, { pPageULMarginItem });
}

// Main function which toggles page orientation of the Writer doc. Needed by ToggleOrientation
void ExecuteOrientationChange()
{
    SfxViewFrame* pViewFrm = SfxViewFrame::Current();
    if (!pViewFrm)
        return;

    std::unique_ptr<SvxPageItem> pPageItem(new SvxPageItem(SID_ATTR_PAGE));

    // 1mm in twips rounded
    // This should be in sync with MINBODY in sw/source/uibase/sidebar/PageMarginControl.hxx
    constexpr tools::Long MINBODY = o3tl::toTwips(1, o3tl::Length::mm);

    cpo::uno::Reference< css::document::XUndoManager > mxUndoManager(
                getUndoManager( pViewFrm->GetFrame().GetFrameInterface() ) );

    if ( mxUndoManager.is() )
        mxUndoManager->enterUndoContext( u""_ustr );

    SfxPoolItemHolder aResult;
    pViewFrm->GetBindings().GetDispatcher()->QueryState(SID_ATTR_PAGE_SIZE, aResult);
    std::unique_ptr<SvxSizeItem> pPageSizeItem(static_cast<const SvxSizeItem*>(aResult.getItem())->Clone());

    pViewFrm->GetBindings().GetDispatcher()->QueryState(SID_ATTR_PAGE_LRSPACE, aResult);
    std::unique_ptr<SvxLongLRSpaceItem> pPageLRMarginItem(static_cast<const SvxLongLRSpaceItem*>(aResult.getItem())->Clone());

    pViewFrm->GetBindings().GetDispatcher()->QueryState(SID_ATTR_PAGE_ULSPACE, aResult);
    std::unique_ptr<SvxLongULSpaceItem> pPageULMarginItem(static_cast<const SvxLongULSpaceItem*>(aResult.getItem())->Clone());

    {
        bool bIsLandscape = false;
        if ( pPageSizeItem->GetSize().Width() > pPageSizeItem->GetSize().Height())
            bIsLandscape = true;

        // toggle page orientation
        pPageItem->SetLandscape(!bIsLandscape);


        // swap the width and height of the page size
        const tools::Long nRotatedWidth = pPageSizeItem->GetSize().Height();
        const tools::Long nRotatedHeight = pPageSizeItem->GetSize().Width();
        pPageSizeItem->SetSize(Size(nRotatedWidth, nRotatedHeight));


        // apply changed attributes
        if (SfxViewShell* pCurrent = SfxViewShell::Current())
        {
            pCurrent->GetDispatcher()->ExecuteList(SID_ATTR_PAGE_SIZE,
                SfxCallMode::SLOT, { pPageSizeItem.get(), pPageItem.get() });
        }
    }


    // check, if margin values still fit to the changed page size.
    // if not, adjust margin values
    {
        const tools::Long nML = pPageLRMarginItem->GetLeft();
        const tools::Long nMR = pPageLRMarginItem->GetRight();
        const tools::Long nTmpPW = nML + nMR + MINBODY;

        const tools::Long nPW  = pPageSizeItem->GetSize().Width();

        if ( nTmpPW > nPW )
        {
            if ( nML <= nMR )
            {
                ExecuteMarginLRChange( pPageLRMarginItem->GetLeft(), nMR - (nTmpPW - nPW ), pPageLRMarginItem.get() );
            }
            else
            {
                ExecuteMarginLRChange( nML - (nTmpPW - nPW ), pPageLRMarginItem->GetRight(), pPageLRMarginItem.get() );
            }
        }

        const tools::Long nMT = pPageULMarginItem->GetUpper();
        const tools::Long nMB = pPageULMarginItem->GetLower();
        const tools::Long nTmpPH = nMT + nMB + MINBODY;

        const tools::Long nPH  = pPageSizeItem->GetSize().Height();

        if ( nTmpPH > nPH )
        {
            if ( nMT <= nMB )
            {
                ExecuteMarginULChange( pPageULMarginItem->GetUpper(), nMB - ( nTmpPH - nPH ), pPageULMarginItem.get() );
            }
            else
            {
                ExecuteMarginULChange( nMT - ( nTmpPH - nPH ), pPageULMarginItem->GetLower(), pPageULMarginItem.get() );
            }
        }
    }

    if ( mxUndoManager.is() )
        mxUndoManager->leaveUndoContext();
}

void hideSidebar()
{
    SfxViewShell* pViewShell = SfxViewShell::Current();
    SfxViewFrame* pViewFrame = pViewShell ? &pViewShell->GetViewFrame() : nullptr;
    if (pViewFrame)
        pViewFrame->SetChildWindow(SID_SIDEBAR, false , false );
    else
        SetLastExceptionMsg(u"No view shell or sidebar"_ustr);
}

}  // end anonymous namespace

namespace
{
/// Returns the family part of a font name of the form "Family" or "Family/Style".
std::u16string_view fontFamilyOf(std::u16string_view rName)
{
    return o3tl::trim(rName.substr(0, rName.find(u'/')));
}

/// Returns true for the generic font families of CSS. Any installed font of that kind satisfies
/// such a family.
bool isGenericFontFamily(std::u16string_view rFamily)
{
    for (std::u16string_view aGeneric :
         { u"serif", u"sans-serif", u"monospace", u"cursive", u"fantasy", u"system-ui" })
        if (o3tl::equalsIgnoreAsciiCase(rFamily, aGeneric))
            return true;
    return false;
}

/// Returns true when rUsedFamily is a free font with the same metrics as the proprietary font
/// rRequestedFamily. The list covers only some well-known pairs. Symbol and OpenSymbol are not
/// metric-compatible, but OpenSymbol has the glyphs that documents take from Symbol.
bool isMetricCompatible(std::u16string_view rRequestedFamily, std::u16string_view rUsedFamily)
{
    static constexpr std::pair<std::u16string_view, std::u16string_view> aPairs[] = {
        { u"Arial", u"Liberation Sans" },
        { u"Times New Roman", u"Liberation Serif" },
        { u"Courier New", u"Liberation Mono" },
        { u"Arial Narrow", u"Liberation Sans Narrow" },
        { u"Cambria", u"Caladea" },
        { u"Calibri", u"Carlito" },
        { u"Palatino Linotype", u"P052" },
        { u"Symbol", u"OpenSymbol" },
    };
    for (const auto& [aRequested, aUsed] : aPairs)
        if (o3tl::equalsIgnoreAsciiCase(rRequestedFamily, aRequested)
            && o3tl::equalsIgnoreAsciiCase(rUsedFamily, aUsed))
            return true;
    return false;
}
}

bool desktop::isFontPresent(std::u16string_view rOriginalFont,
                            const std::vector<OUString>& rUsedFonts)
{
    // The requested name can be a list of families separated by ";" or ",", as in a CSS
    // font-family value. The text uses the first family of the list that is installed, so the
    // font counts as present when any family of the list matches a font that was used. Families
    // are compared without their style, because the style of the requested font and the style
    // of the used face are often named differently, or one of them is empty.
    sal_Int32 nIndex = 0;
    do
    {
        std::u16string_view aToken = o3tl::trim(GetNextFontToken(rOriginalFont, nIndex));
        if (aToken.size() >= 2 && (aToken.front() == '"' || aToken.front() == '\'')
            && aToken.back() == aToken.front())
            aToken = aToken.substr(1, aToken.size() - 2);

        std::u16string_view aFamily = fontFamilyOf(aToken);
        if (aFamily.empty())
            continue;
        if (isGenericFontFamily(aFamily))
            return true;

        for (const OUString& rUsedFont : rUsedFonts)
        {
            std::u16string_view aUsedFamily = fontFamilyOf(rUsedFont);
            if (o3tl::equalsIgnoreAsciiCase(aFamily, aUsedFamily)
                || isMetricCompatible(aFamily, aUsedFamily))
                return true;
        }
    } while (nIndex != -1);

    return false;
}

// Could be anonymous in principle, but for the unit testing purposes, we
// declare it in init.hxx.
OUString desktop::extractParameter(OUString& rOptions, std::u16string_view rName)
{
    OUString aValue;

    OUString aNameEquals(OUString::Concat(rName) + "=");
    OUString aCommaNameEquals(OUString::Concat(",") + rName + "=");

    int nIndex = -1;
    if (rOptions.startsWith(aNameEquals))
    {
        size_t nLen = aNameEquals.getLength();
        int nComma = rOptions.indexOf(",", nLen);
        if (nComma >= 0)
        {
            aValue = rOptions.copy(nLen, nComma - nLen);
            rOptions = rOptions.copy(nComma + 1);
        }
        else
        {
            aValue = rOptions.copy(nLen);
            rOptions.clear();
        }
    }
    else if ((nIndex = rOptions.indexOf(aCommaNameEquals)) >= 0)
    {
        size_t nLen = aCommaNameEquals.getLength();
        int nComma = rOptions.indexOf(",", nIndex + nLen);
        if (nComma >= 0)
        {
            aValue = rOptions.copy(nIndex + nLen, nComma - nIndex - nLen);
            rOptions = OUString::Concat(rOptions.subView(0, nIndex)) + rOptions.subView(nComma);
        }
        else
        {
            aValue = rOptions.copy(nIndex + nLen);
            rOptions = rOptions.copy(0, nIndex);
        }
    }

    return aValue;
}

static bool doc_saveAs(COKitDocument* pThis, const char* pUrl, const char* pFormat,
                       const char* pFilterOptions, const char* pArguments);
static COKitDocumentType doc_getDocumentType(COKitDocument* pThis);
static void doc_paintTile(COKitDocument* pThis,
                          std::span<unsigned char> aBuffer,
                          const int nCanvasWidth, const int nCanvasHeight,
                          const int nTilePosX, const int nTilePosY,
                          const int nTileWidth, const int nTileHeight);
static void doc_paintPartTile(COKitDocument* pThis,
                              std::span<unsigned char> aBuffer,
                              const OString& rPart,
                              const int nMode,
                              const int nCanvasWidth, const int nCanvasHeight,
                              const int nTilePosX, const int nTilePosY,
                              const int nTileWidth, const int nTileHeight,
                              bool bIsPreview = false);
static int doc_createViewWithOptions(COKitDocument* pThis, const char* pOptions);
static void doc_setView(COKitDocument* pThis, int nId);
static int doc_getView(COKitDocument* pThis);
static int doc_getViewsCount(COKitDocument* pThis);
static std::vector<int> doc_getViewIds(COKitDocument* pThis);
static COKitBitmap doc_renderFontOrientation(COKitDocument* pThis,
                          const char *pFontName,
                          const char *pChar,
                          int nRequestedWidth,
                          int nRequestedHeight,
                          int nOrientation);

static void doc_paintWindowDPI(COKitDocument* pThis, unsigned nKitWindowId,
                               std::span<unsigned char> aBuffer,
                               const int nX, const int nY,
                               const int nWidth, const int nHeight,
                               const double fDPIScale);

static void doc_paintWindowForView(COKitDocument* pThis, unsigned nKitWindowId,
                                   std::span<unsigned char> aBuffer,
                                   const int nX, const int nY,
                                   const int nWidth, const int nHeight,
                                   const double fDPIScale, int viewId);

static void doc_postWindow(COKitDocument* pThis, unsigned nKitWindowId,
                           COKitWindowAction eAction, const char* pData);

static int doc_getSignatureState(COKitDocument* pThis);


ITiledRenderable* desktop::getTiledRenderable(COKitDocument* pThis)
{
    COKitDocumentImpl* pDocument = static_cast<COKitDocumentImpl*>(pThis);
    return dynamic_cast<ITiledRenderable*>(pDocument->mxComponent.get());
}

namespace {
// The identifier of the document's current part.
OString currentPartId(ITiledRenderable* pDoc)
{
    return pDoc->getPartId(pDoc->getPart(), pDoc->getEditMode());
}

rtl::Reference<KitClipboard> getClipboardForDocument(COKitDocumentImpl const & document) {
    auto const shell = SfxObjectShell::GetShellFromComponent(document.mxComponent);
    return KitClipboardFactory::getClipboardForDocument(
        document.mnDocumentId, shell != nullptr && shell->LinkUpdatesRefused());
}

} // anonymous namespace

/*
 * Unfortunately clipboard creation using UNO is insanely baroque.
 * we also need to ensure that this works for the first view which
 * has no clear 'createView' called for it (unfortunately).
 */
rtl::Reference<KitClipboard> desktop::forceSetClipboardForCurrentView(COKitDocument *pThis)
{
    ITiledRenderable* pDoc = getTiledRenderable(pThis);
    rtl::Reference<KitClipboard> xClip(
        getClipboardForDocument(*static_cast<COKitDocumentImpl*>(pThis)));
    if (!pDoc || !xClip.is())
    {
        return xClip;
    }

    SAL_INFO("kit", "Set to clipboard for view " << xClip.get());
    // FIXME: using a hammer here - should not be necessary if all tests used createView.
    pDoc->setClipboard(uno::Reference<datatransfer::clipboard::XClipboard>(xClip->getXI(), UNO_QUERY));

    return xClip;
}

namespace {

const vcl::Font* FindFont(std::u16string_view rFontName)
{
    SfxObjectShell* pDocSh = SfxObjectShell::Current();
    if (!pDocSh)
        return nullptr;
    const SvxFontListItem* pFonts = pDocSh->GetItem(SID_ATTR_CHAR_FONTLIST);
    const FontList* pList = pFonts ? pFonts->GetFontList() : nullptr;
    if (pList && !rFontName.empty())
        if (sal_Handle hMetric = pList->GetFirstFontMetric(rFontName))
            return &FontList::GetFontMetric(hMetric);
    return nullptr;
}

vcl::Font FindFont_FallbackToDefault(std::u16string_view rFontName)
{
    if (auto pFound = FindFont(rFontName))
        return *pFound;

    return OutputDevice::GetDefaultFont(DefaultFontType::SANS_UNICODE, LANGUAGE_NONE,
                                        GetDefaultFontFlags::NONE);
}

COKitDocumentType lcl_getDocumentType (COKitDocument* pThis)
{
    SetLastExceptionMsg();

    COKitDocumentImpl* pDocument = static_cast<COKitDocumentImpl*>(pThis);

    try
    {
        uno::Reference<lang::XServiceInfo> xDocument(pDocument->mxComponent, uno::UNO_QUERY_THROW);

        if (xDocument->supportsService(u"com.sun.star.sheet.SpreadsheetDocument"_ustr))
        {
            return COKitDocumentType::SPREADSHEET;
        }
        else if (xDocument->supportsService(u"com.sun.star.presentation.PresentationDocument"_ustr))
        {
            return COKitDocumentType::PRESENTATION;
        }
        else if (xDocument->supportsService(u"com.sun.star.drawing.DrawingDocument"_ustr))
        {
            return COKitDocumentType::DRAWING;
        }
        else if (xDocument->supportsService(u"com.sun.star.text.GenericTextDocument"_ustr))
        {
            // text, web and master documents
            return COKitDocumentType::TEXT;
        }
        else
        {
            SetLastExceptionMsg(u"unknown document type"_ustr);
        }
    }
    catch (const cpo::uno::Exception& exception)
    {
        SetLastExceptionMsg("exception: " + exception.Message);
    }
    return COKitDocumentType::OTHER;
}

} // anonymous namespace

WaitUntilIdle::WaitUntilIdle()
    : maIdle{"COKitDocumentImpl IdleTask"}
{
    maIdle.SetPriority(TaskPriority::TOOLKIT_DEBUG);
    maIdle.SetInvokeHandler(LINK(this, WaitUntilIdle, IdleHdl));
}

IMPL_LINK_NOARG(WaitUntilIdle, IdleHdl, Timer*, void)
{
    if (!mbFirstPass)
    {
        tools::JsonWriter aJson;
        aJson.put("commandName", ".uno:ReportWhenIdle");
        aJson.put("idleID", msIdleId);
        mpCallbackFlushHandler->queue(COKitCallbackType::UNO_COMMAND_RESULT,
                                      aJson.finishAndGetAsOString());
        mpCallbackFlushHandler.reset();
        msIdleId.clear();
        mnViewId = -1;
        return;
    }

    // SfxBindings defers slot updates via an AutoTimer with
    // TIMEOUT_FIRST=300ms (DEFAULT_IDLE priority).  The vcl::Idle
    // backing this handler runs at TOOLKIT_DEBUG and is ready
    // immediately, so without this drain we report "idle" while the
    // 300ms timer is still pending and a later wave of sidebar
    // updates arrives after the reply.  Drain the bindings of every
    // view frame belonging to the originating view's document - using
    // SfxViewFrame::Current() would pick the globally active frame,
    // which need not be the one that armed this idle in multi-view /
    // multi-doc kit processes.
    const int nViewId = mnViewId;
    SfxViewShell* pOriginShell = SfxViewShell::GetFirst(false,
        [nViewId](const SfxViewShell& shell) { return shell.GetViewShellId().get() == nViewId; });
    if (pOriginShell)
    {
        SfxObjectShell* pDocShell = pOriginShell->GetObjectShell();
        for (SfxViewFrame* pFrame = SfxViewFrame::GetFirst(pDocShell);
             pFrame;
             pFrame = SfxViewFrame::GetNext(*pFrame, pDocShell))
        {
            pFrame->GetBindings().Update();
        }
    }

    // The widget updates that the drain caused go out from JSDialog idles, which run at a higher
    // priority than this one, so reply from a second pass that runs after them.
    mbFirstPass = false;
    maIdle.Start();
}

COKitDocumentImpl::COKitDocumentImpl(uno::Reference <css::lang::XComponent> xComponent, int nDocumentId)
    : mxComponent(std::move(xComponent))
    , mnDocumentId(nDocumentId)
    , meDocumentType(lcl_getDocumentType(this))
{
    assert(nDocumentId != -1 && "Cannot set mnDocumentId to -1");

    forceSetClipboardForCurrentView(this);
}

std::optional<HostFilter::Scope> COKitDocumentImpl::createRemoteDocumentScope() const {
    if (auto const shell = SfxObjectShell::GetShellFromComponent(mxComponent)) {
        return shell->CreateRemoteDocumentScope();
    } else {
        return {};
    }
}

bool COKitDocumentImpl::saveAs(const char* pUrl, const char* pFormat, const char* pFilterOptions,
                               const char* pArguments)
{
    auto const scope = createRemoteDocumentScope();
    return doc_saveAs(this, pUrl, pFormat, pFilterOptions, pArguments);
}

COKitDocumentType COKitDocumentImpl::getDocumentType()
{
    return doc_getDocumentType(this);
}

void COKitDocumentImpl::paintTile(std::span<unsigned char> aBuffer, const int nCanvasWidth,
                                  const int nCanvasHeight, const int nTilePosX,
                                  const int nTilePosY, const int nTileWidth, const int nTileHeight)
{
    auto const scope = createRemoteDocumentScope();
    doc_paintTile(this, aBuffer, nCanvasWidth, nCanvasHeight, nTilePosX, nTilePosY, nTileWidth,
                  nTileHeight);
}

void COKitDocumentImpl::setView(int nId)
{
    auto const scope = createRemoteDocumentScope();
    doc_setView(this, nId);
}

int COKitDocumentImpl::getView()
{
    auto const scope = createRemoteDocumentScope();
    return doc_getView(this);
}

int COKitDocumentImpl::getViewsCount()
{
    auto const scope = createRemoteDocumentScope();
    return doc_getViewsCount(this);
}

void COKitDocumentImpl::paintPartTile(std::span<unsigned char> aBuffer, const char* pPart,
                                      const int nMode, const int nCanvasWidth,
                                      const int nCanvasHeight, const int nTilePosX,
                                      const int nTilePosY, const int nTileWidth,
                                      const int nTileHeight, bool bIsPreview)
{
    auto const scope = createRemoteDocumentScope();
    doc_paintPartTile(this, aBuffer, pPart ? OString(pPart) : OString(), nMode, nCanvasWidth,
                      nCanvasHeight, nTilePosX, nTilePosY, nTileWidth, nTileHeight, bIsPreview);
}

std::vector<int> COKitDocumentImpl::getViewIds()
{
    auto const scope = createRemoteDocumentScope();
    return doc_getViewIds(this);
}

void COKitDocumentImpl::postWindow(unsigned nWindowId, COKitWindowAction eAction,
                                    const char* pData)
{
    auto const scope = createRemoteDocumentScope();
    doc_postWindow(this, nWindowId, eAction, pData);
}

void COKitDocumentImpl::paintWindowDPI(unsigned nWindowId, std::span<unsigned char> aBuffer,
                                       const int x, const int y, const int width, const int height,
                                       const double dpiscale)
{
    auto const scope = createRemoteDocumentScope();
    doc_paintWindowDPI(this, nWindowId, aBuffer, x, y, width, height, dpiscale);
}

int COKitDocumentImpl::getSignatureState()
{
    auto const scope = createRemoteDocumentScope();
    return doc_getSignatureState(this);
}

int COKitDocumentImpl::createViewWithOptions(const char* pOptions)
{
    auto const scope = createRemoteDocumentScope();
    return doc_createViewWithOptions(this, pOptions);
}

COKitBitmap COKitDocumentImpl::renderFontOrientation(const char* pFontName, const char* pChar,
                                                     int nRequestedWidth, int nRequestedHeight,
                                                     int nOrientation)
{
    auto const scope = createRemoteDocumentScope();
    return doc_renderFontOrientation(this, pFontName, pChar, nRequestedWidth, nRequestedHeight, nOrientation);
}

void COKitDocumentImpl::paintWindowForView(unsigned nWindowId, std::span<unsigned char> aBuffer,
                                           const int x, const int y, const int width,
                                           const int height, const double dpiscale, int viewId)
{
    auto const scope = createRemoteDocumentScope();
    doc_paintWindowForView(this, nWindowId, aBuffer, x, y, width, height, dpiscale, viewId);
}

COKitDocumentImpl::~COKitDocumentImpl()
{
    comphelper::ProfileZone aZone("~COKitDocumentImpl");

    SolarMutexGuard aGuard;

#ifndef IOS
    KitClipboardFactory::releaseClipboardsForDocument(mnDocumentId);
#endif

    // Drop any original-document-URL mapping recorded for this document at load.
    // Clear it by the key we captured then, not via xModel->getURL(): the model
    // may already be disposed by the time we get here, and getURL() on a disposed
    // model throws DisposedException, which would escape the destructor and call
    // std::terminate().
    if (!maOriginalDocumentUrlKey.isEmpty())
        comphelper::COKit::clearOriginalDocumentUrl(maOriginalDocumentUrlKey);

    comphelper::COKit::clearDialogsSuppressed(ViewShellDocId(mnDocumentId));
    comphelper::COKit::clearDrawnFromVectors(ViewShellDocId(mnDocumentId));
    comphelper::COKit::clearLabelApprovalRequired(ViewShellDocId(mnDocumentId));

    if (comphelper::COKit::isForkedChild())
    {
        // Touch the least memory possible, while trying to avoid leaking files.
        SfxBaseModel* pBaseModel = dynamic_cast<SfxBaseModel*>(mxComponent.get());
        if (pBaseModel)
        {
            SfxObjectShell* pObjectShell = pBaseModel->GetObjectShell();
            if (pObjectShell)
                pObjectShell->InternalCloseAndRemoveFiles();
        }
        // The document is left without a medium, so a model method or a layout
        // idle reading from it would throw or crash. The child only finishes
        // sending its result and exits.
        Scheduler::Halt();
        return;
    }

    try
    {
        mxComponent->dispose();
    }
    catch (const css::lang::DisposedException&)
    {
        TOOLS_WARN_EXCEPTION("kit", "failed to dispose document");
    }
}

static OUString getGenerator()
{
    OUString sGenerator(
        Translate::ExpandVariables(u"%PRODUCTNAME %PRODUCTVERSION%PRODUCTEXTENSION (%1)"_ustr));
    OUString os(u"$_OS"_ustr);
    ::rtl::Bootstrap::expandMacros(os);
    return sGenerator.replaceFirst("%1", os);
}

static int                     lo_initialize    (COKit* pThis, const char* pInstallPath, const char* pUserProfilePath);
static COKitDocument* lo_documentLoadWithOptions  (COKit* pThis,
                                                           const char* pURL,
                                                           const char* pOptions);
static void*
lo_startURP(COKit* pThis, void* pReceiveURPFromEngineContext, void* pSendURPToEngineContext,
            int (*fnReceiveURPFromEngine)(void* pContext, const signed char* pBuffer, int nLen),
            int (*fnSendURPToEngine)(void* pContext, signed char* pBuffer, int nLen));

COKitImpl::COKitImpl()
    : maThread(nullptr)
    , mpCallback(nullptr)
    , mpCallbackData(nullptr)
{
}

COKitDocument* COKitImpl::documentLoadWithOptions(const char* pURL, const char* pOptions)
{
    return lo_documentLoadWithOptions(this, pURL, pOptions);
}

void* COKitImpl::startURP(
    void* pReceiveURPFromEngineContext, void* pSendURPToEngineContext,
    int (*fnReceiveURPFromEngine)(void* pContext, const signed char* pBuffer, int nLen),
    int (*fnSendURPToEngine)(void* pContext, signed char* pBuffer, int nLen))
{
    return lo_startURP(this, pReceiveURPFromEngineContext, pSendURPToEngineContext, fnReceiveURPFromEngine,
                       fnSendURPToEngine);
}

COKitImpl::~COKitImpl()
{
    SolarMutexClearableGuard aGuard;

    gImpl = nullptr;

    SAL_INFO("kit", "COKitImpl dtor");

    comphelper::COKit::setStatusIndicatorCallback(nullptr, nullptr);
    comphelper::COKit::setUserSettingsPersistedCallback(nullptr, nullptr);
    uno::Reference <frame::XDesktop> xDesktop = frame::Desktop::create ( ::comphelper::getProcessComponentContext() );
    bool bSuccess = xDesktop.is() && xDesktop->terminate();

    if (!bSuccess)
    {
        bSuccess = GetpApp() && GetpApp()->QueryExit();
    }

    if (!bSuccess)
    {
        Application::Quit();
    }

    aGuard.clear();

    osl_joinWithThread(maThread);
    osl_destroyThread(maThread);

    bInitialized = false;
    SAL_INFO("kit", "COKitImpl dtor done");
}

namespace
{

void setLanguageAndLocale(OUString const & aLangISO)
{
    SvtSysLocaleOptions aLocalOptions;
    aLocalOptions.SetLocaleConfigString(aLangISO);
    aLocalOptions.SetUILocaleConfigString(aLangISO);
    aLocalOptions.Commit();
    // A bare language tag such as "hu" has no language ID of its own and
    // would be registered as a nameless on-the-fly ID, which the language
    // table cannot name and the dictionaries do not match. Resolve it to its
    // fallback locale ("hu-HU") so new documents get LANGUAGE_HUNGARIAN.
    LanguageTag aTag(aLangISO);
    aTag.makeFallback();
    MsLangId::setConfiguredSystemUILanguage(aTag.getLanguageType(false));
    LanguageTag::setConfiguredSystemLanguage(aTag.getLanguageType(false));
}

void setFormatSpecificFilterData(std::u16string_view sFormat, comphelper::SequenceAsHashMap & rFilterDataMap)
{
    if (sFormat == u"pdf")
    {
        // always export bookmarks, which is needed for annotations
        rFilterDataMap[u"ExportBookmarks"_ustr] <<= true;
    }
}

} // anonymous namespace

COKitDocument* COKitImpl::documentLoad(const char* pURL)
{
    return lo_documentLoadWithOptions(this, pURL, nullptr);
}

static COKitDocument* lo_documentLoadWithOptions(COKit* pThis, const char* pURL, const char* pOptions)
{
    comphelper::ProfileZone aZone("lo_documentLoadWithOptions");

    SolarMutexGuard aGuard;

    static int nDocumentIdCounter = 0;

    COKitImpl* pLib = static_cast<COKitImpl*>(pThis);
    pLib->maLastExceptionMsg.clear();

    const OUString aURL(getAbsoluteURL(pURL));
    if (aURL.isEmpty())
    {
        pLib->maLastExceptionMsg = u"Filename to load was not provided."_ustr;
        SAL_INFO("kit", "URL for load is empty");
        return nullptr;
    }

    pLib->maLastExceptionMsg.clear();

    if (!xContext.is())
    {
        pLib->maLastExceptionMsg = u"ComponentContext is not available"_ustr;
        SAL_INFO("kit", "ComponentContext is not available");
        return nullptr;
    }

    uno::Reference<frame::XDesktop> xComponentLoader = frame::Desktop::create(xContext);

    if (!xComponentLoader.is())
    {
        pLib->maLastExceptionMsg = u"ComponentLoader is not available"_ustr;
        SAL_INFO("kit", "ComponentLoader is not available");
        return nullptr;
    }

    try
    {
        // 'Language=...' is an option that COKit consumes by itself, and does
        // not pass it as a parameter to the filter
        OUString aOptions = getUString(pOptions);
        const OUString aLanguage = extractParameter(aOptions, u"Language");

        if (!aLanguage.isEmpty() && LanguageTag::isValidBcp47(aLanguage, nullptr))
        {
            KitHelper::setDefaultLanguage(aLanguage);
            // Set the COKit language tag, used for dialog tunneling.
            comphelper::COKit::setLanguageTag(LanguageTag(aLanguage));
            comphelper::COKit::setLocale(LanguageTag(aLanguage).makeFallback());
            comphelper::COKit::setLoadLanguageTag(LanguageTag(aLanguage));

            SAL_INFO("kit", "Set document language to " << aLanguage);
            // use with care - it sets it for the entire core, not just the
            // document
            setLanguageAndLocale(aLanguage);
            // Need to reset the static initialized values
            SvNumberFormatter::resetTheCurrencyTable();
        }

        // Set the timezone, if not empty.
        const OUString aTimezone = extractParameter(aOptions, u"Timezone");
        if (!aTimezone.isEmpty())
        {
            KitHelper::setDefaultTimezone(true, aTimezone);
        }
        else
        {
            // Default to the TZ envar, if set.
            const char* tz = ::getenv("TZ");
            if (tz)
            {
                KitHelper::setDefaultTimezone(true,
                                                 OStringToOUString(tz, RTL_TEXTENCODING_UTF8));
            }
            else
            {
                KitHelper::setDefaultTimezone(false, OUString());
            }
        }

        const OUString aDeviceFormFactor = extractParameter(aOptions, u"DeviceFormFactor");
        KitHelper::setDeviceFormFactor(aDeviceFormFactor);

        // VectorRendering=true names a document whose client draws slides from vector primitives.
        const bool bDrawnFromVectors = extractParameter(aOptions, u"VectorRendering") == "true";

        // Batch names a document that is loaded with nobody to answer a dialog. The document is
        // marked below, once it has an id. Until then the load itself carries the suppression,
        // because a document has no view to belong to while it loads.
        const OUString aBatch = extractParameter(aOptions, u"Batch");
        const bool bSuppressDialogs = !aBatch.isEmpty();

        // SecurityLabelApproval=true names a document whose embedder decides whether a user may
        // set a new security label, so the label dialog asks it before it applies the label.
        const bool bLabelApproval = extractParameter(aOptions, u"SecurityLabelApproval") == "true";

        bool const remoteDocument = extractParameter(aOptions, u"RemoteDocument") == "true";
        OUString const remoteOrigin = extractParameter(aOptions, u"RemoteOrigin");

        rtl::Reference<KitInteractionHandler> const pInteraction(
            new KitInteractionHandler("load"_ostr, pLib));
        // Take over the interaction handler entry for this URL. A successful
        // load keeps its entry past the load (the scope guard is dismissed
        // below) so a view-to-edit reload can still get the password. Once that
        // document is gone the entry is stale, so a fresh load of the same URL
        // overwrites it instead of tripping over the leftover.
        const OString aInteractionKey(aURL.toUtf8());
        pLib->mInteractionMap[aInteractionKey] = pInteraction;
        comphelper::ScopeGuard g(
            [&]()
            {
                // The load failed: drop our handler, unless a later load of the
                // same URL has already replaced it with its own.
                auto const it = pLib->mInteractionMap.find(aInteractionKey);
                if (it != pLib->mInteractionMap.end() && it->second == pInteraction)
                    pLib->mInteractionMap.erase(it);
            });

        int nMacroSecurityLevel = 1;
        const OUString aMacroSecurityLevel = extractParameter(aOptions, u"MacroSecurityLevel");
        if (!aMacroSecurityLevel.isEmpty()
            && comphelper::string::isdigitAsciiString(aMacroSecurityLevel))
            nMacroSecurityLevel = aMacroSecurityLevel.toInt32();

        OUString aClientVisibleArea = extractParameter(aOptions, u"ClientVisibleArea");
        if (!aClientVisibleArea.isEmpty())
        {
            std::vector<OUString> aTokens = comphelper::string::split(aClientVisibleArea, ';');
            if (aTokens.size() >= 4)
            {
                awt::Rectangle aRectangle;
                aRectangle.X = aTokens[0].toInt32();
                aRectangle.Y = aTokens[1].toInt32();
                aRectangle.Width = aTokens[2].toInt32();
                aRectangle.Height = aTokens[3].toInt32();
                comphelper::COKit::setInitialClientVisibleArea(aRectangle);
            }
        }

        // The embedder may load a working copy under a different URL than the file
        // the user opened (the macOS app loads from a temp dir). When it tells us
        // the original URL, remember it against this working URL so the Properties
        // dialog can show and reveal the real location. The value was percent-escaped
        // for the comma-separated options string, so decode it back.
        OUString aOriginalDocumentUrlKey;
        OUString aOriginalDocumentUrl = extractParameter(aOptions, u"OriginalDocumentUrl");
        if (!aOriginalDocumentUrl.isEmpty())
        {
            aOriginalDocumentUrl = rtl::Uri::decode(aOriginalDocumentUrl, rtl_UriDecodeWithCharset,
                                                    RTL_TEXTENCODING_UTF8);
            // Key by the canonical main URL, matching how the Properties dialog
            // looks it up (INetURLObject::GetMainURL with no decoding). Remember
            // the key so the destructor can clear the mapping without dereferencing
            // the (possibly already disposed) model.
            aOriginalDocumentUrlKey
                = INetURLObject(aURL).GetMainURL(INetURLObject::DecodeMechanism::NONE);
            comphelper::COKit::setOriginalDocumentUrl(aOriginalDocumentUrlKey, aOriginalDocumentUrl);
        }

        // A document recovered after a crash loads from the copy of the emergency save, as the
        // document at aURL with unsaved changes. The value is escaped like OriginalDocumentUrl.
        OUString aRecoveredFrom;
        if (desktop::Desktop::IsEmergencySaveEnabled())
            aRecoveredFrom = extractParameter(aOptions, u"RecoveredFrom");
        if (!aRecoveredFrom.isEmpty())
            aRecoveredFrom = rtl::Uri::decode(aRecoveredFrom, rtl_UriDecodeWithCharset,
                                              RTL_TEXTENCODING_UTF8);

#ifdef ANDROID
        sal_Int16 nMacroExecMode = document::MacroExecMode::USE_CONFIG;
#else
        const OUString aEnableMacrosExecution = extractParameter(aOptions, u"EnableMacrosExecution");
        sal_Int16 nMacroExecMode;
        if (aEnableMacrosExecution == "true")
        {
            nMacroExecMode = document::MacroExecMode::USE_CONFIG;
        }
        else
        {
            nMacroExecMode = document::MacroExecMode::NEVER_EXECUTE;
            // also set the global flag so IsMacroDisabled() returns true,
            // blocking share-location scripts that bypass the per-document
            // MacroExecutionMode check. Affects this per-document process instance,
            // may require re-visiting when/if CODA gets macro support.
            std::shared_ptr<comphelper::ConfigurationChanges> xChanges =
                comphelper::ConfigurationChanges::create();
            officecfg::Office::Common::Security::Scripting::DisableMacrosExecution::set(
                true, xChanges);
            xChanges->commit();
        }
#endif
        // With macros disabled the requested level is ignored and the default level applies.
        if (nMacroExecMode == document::MacroExecMode::NEVER_EXECUTE)
            nMacroSecurityLevel = 1;
        SvtSecurityOptions::SetMacroSecurityLevel(nMacroSecurityLevel);

        // set AsTemplate explicitly false to be able to load template files
        // as regular files, otherwise we cannot save them; it will try
        // to bring saveas dialog which cannot work with COKit case
        cpo::uno::Sequence<css::beans::PropertyValue> aFilterOptions{
            comphelper::makePropertyValue(u"FilterOptions"_ustr, aOptions),
            comphelper::makePropertyValue(u"InteractionHandler"_ustr, uno::Reference<task::XInteractionHandler2>(pInteraction)),
            comphelper::makePropertyValue(u"MacroExecutionMode"_ustr, nMacroExecMode),
            comphelper::makePropertyValue(u"AsTemplate"_ustr, false),
            comphelper::makePropertyValue(u"Silent"_ustr, !aBatch.isEmpty()),
            comphelper::makePropertyValue(u"RemoteDocument"_ustr, remoteDocument),
            comphelper::makePropertyValue(u"RemoteOrigin"_ustr, remoteOrigin)
        };
        if (!aRecoveredFrom.isEmpty())
        {
            aFilterOptions.realloc(aFilterOptions.getLength() + 1);
            aFilterOptions.getArray()[aFilterOptions.getLength() - 1]
                = comphelper::makePropertyValue(u"SalvagedFile"_ustr, aURL);
        }

        /* TODO
        sal_Int16 nUpdateDoc = document::UpdateDocMode::ACCORDING_TO_CONFIG;
        aFilterOptions[3].Name = "UpdateDocMode";
        aFilterOptions[3].Value <<= nUpdateDoc;
        */

        OutputDevice::StartTrackingFontMappingUse();

        if (const char* pExemptVerifyHost = ::getenv("KIT_EXEMPT_VERIFY_HOST"))
            HostFilter::setExemptVerifyHost(OUString(pExemptVerifyHost, strlen(pExemptVerifyHost), RTL_TEXTENCODING_UTF8));

        if (const char* pDocumentHost = ::getenv("KIT_DOCUMENT_HOST"))
            HostFilter::setDocumentHost(OUString::fromUtf8(pDocumentHost));

        const int nThisDocumentId = nDocumentIdCounter++;
        comphelper::COKit::setDocId(ViewShellDocId(nThisDocumentId));
        std::optional<comphelper::COKit::SuppressDialogsLoadGuard> oSuppressDialogsGuard;
        if (bSuppressDialogs)
            oSuppressDialogsGuard.emplace(ViewShellDocId(nThisDocumentId));

        // The document is marked before it loads, because the load already shows its first page.
        // A load that fails clears the marking.
        if (bDrawnFromVectors)
            comphelper::COKit::setDrawnFromVectors(ViewShellDocId(nThisDocumentId));
        comphelper::ScopeGuard aDrawnFromVectorsGuard(
            [nThisDocumentId]
            { comphelper::COKit::clearDrawnFromVectors(ViewShellDocId(nThisDocumentId)); });

        // The whole load of a document from a remote server runs in its HostFilter scope (also the
        // steps after the model has loaded, such as creating the view):
        std::optional<HostFilter::Scope> remoteDocumentScope;
        if (remoteDocument) {
            remoteDocumentScope.emplace(remoteOrigin);
        }

        uno::Reference<lang::XComponent> xComponent = xComponentLoader->loadComponentFromURL(
                                            aRecoveredFrom.isEmpty() ? aURL : aRecoveredFrom,
                                            u"_blank"_ustr, 0, aFilterOptions);

        if (!xComponent.is())
        {
            pLib->maLastExceptionMsg = u"loadComponentFromURL returned an empty reference"_ustr;
            SAL_INFO("kit", "Document can't be loaded - " << pLib->maLastExceptionMsg);
            return nullptr;
        }

        assert(comphelper::COKit::getDocId() == ViewShellDocId(nThisDocumentId) && "incorrect docid set on document");

        COKitDocumentImpl* pDocument = new COKitDocumentImpl(xComponent, nThisDocumentId);
        aDrawnFromVectorsGuard.dismiss();

        // VectorRendering names the client of a presentation. A document of another type is drawn
        // from vectors once one of its views asks for primitives.
        if (bDrawnFromVectors && pDocument->getDocumentType() != COKitDocumentType::PRESENTATION)
            comphelper::COKit::clearDrawnFromVectors(ViewShellDocId(nThisDocumentId));
        pDocument->maOriginalDocumentUrlKey = aOriginalDocumentUrlKey;

        // The kit asks the remote checkers' servers itself: the forkit's
        // answers may not hold in the jail. The local spell checker steps
        // aside in Writer's text for a server the kit reaches, and takes back
        // what it left to one the kit does not.
        desktop::remotechecker::leaveLanguagesToRemoteCheckers();

        if (bSuppressDialogs)
            comphelper::COKit::setDialogsSuppressed(ViewShellDocId(nThisDocumentId));

        if (bLabelApproval)
            comphelper::COKit::setLabelApprovalRequired(ViewShellDocId(nThisDocumentId));

        // Type detection can resolve a load to a template-format filter for a
        // file whose own name does not have one of that filter's extensions,
        // for example when the file at aURL is a .potx or .dotx saved under
        // a .pptx or .docx name (online does this when a document is created
        // from a template). Leaving the document tied to that filter would
        // make a later plain save write out content whose declared type
        // disagrees with the file's own extension. Retarget the document's
        // own storage to the matching non-template filter for aURL now, so
        // a later save is consistent with the file's name from the start.
        if (SfxBaseModel* pLoadedModel = dynamic_cast<SfxBaseModel*>(xComponent.get()))
        {
            if (SfxObjectShell* pLoadedShell = pLoadedModel->GetObjectShell())
            {
                SfxMedium* pLoadedMedium = pLoadedShell->GetMedium();
                std::shared_ptr<const SfxFilter> pLoadedFilter
                    = pLoadedMedium ? pLoadedMedium->GetFilter() : nullptr;
                if (pLoadedFilter && pLoadedFilter->IsOwnTemplateFormat()
                    && !pLoadedFilter->GetWildcard().Matches(aURL))
                {
                    OString aURLUtf8 = OUStringToOString(aURL, RTL_TEXTENCODING_UTF8);
                    doc_saveAs(pDocument, aURLUtf8.getStr(), nullptr, nullptr,
                               R"({"TakeOwnership":{"type":"boolean","value":"true"},)"
                               R"("FromTemplate":{"type":"boolean","value":"true"}})");
                }
            }
        }

        // After loading the document, its initial view is the "current" view.
        if (!aLanguage.isEmpty() && LanguageTag::isValidBcp47(aLanguage, nullptr))
        {
            if (const SfxViewShell* pInitialViewShell = SfxViewShell::Current())
            {
                // Store the language and locale on this view too, so that switching
                // back to it later restores its own language instead of whichever
                // other view's language was set most recently.
                const int nInitialViewId = KitHelper::getView(*pInitialViewShell);
                KitHelper::setViewLanguage(nInitialViewId, aLanguage);
                KitHelper::setViewLocale(nInitialViewId, aLanguage);
            }
        }

        if (pLib->mpCallback)
        {
            int nState = doc_getSignatureState(pDocument);
            pLib->mpCallback(COKitCallbackType::SIGNATURE_STATUS, OString::number(nState).getStr(), pLib->mpCallbackData);
        }

        auto aFontMappingUseData = OutputDevice::FinishTrackingFontMappingUse();

        if (aFontMappingUseData.size() > 0)
        {
            SAL_INFO("kit.fontsubst", "================ Original substitutions:");
            for (const auto &i : aFontMappingUseData)
            {
                SAL_INFO("kit.fontsubst", i.mOriginalFont);
                for (const auto &j : i.mUsedFonts)
                    SAL_INFO("kit.fontsubst", "    " << j);
            }
        }

        // Drop the requested fonts that are actually present, so that only the missing ones are
        // left.
        std::erase_if(aFontMappingUseData,
                      [](const OutputDevice::FontMappingUseItem& rItem)
                      { return desktop::isFontPresent(rItem.mOriginalFont, rItem.mUsedFonts); });

        if (aFontMappingUseData.size() > 0)
        {
            SAL_INFO("kit.fontsubst", "================ Pruned substitutions:");
            for (const auto &i : aFontMappingUseData)
            {
                SAL_INFO("kit.fontsubst", i.mOriginalFont);
                for (const auto &j : i.mUsedFonts)
                    SAL_INFO("kit.fontsubst", "    " << j);
            }
        }

        for (std::size_t i = 0; i < aFontMappingUseData.size(); ++i)
        {
            pDocument->maFontsMissing.insert(
                OUString(fontFamilyOf(aFontMappingUseData[i].mOriginalFont)));
        }

        SAL_INFO("kit", "lo_documentLoadWithOptions: finished @ " << osl_getGlobalTimer());
        // Load succeeded: keep the interaction handler in mInteractionMap so a
        // later reload (view to edit) can still deliver the password.
        g.dismiss();
        return pDocument;
    }
    catch (const cpo::uno::Exception& exception)
    {
        pLib->maLastExceptionMsg = exception.Message;
        TOOLS_INFO_EXCEPTION("kit", "Document can't be loaded");
    }

    return nullptr;
}

bool COKitImpl::runMacro(const char *pURL)
{
    comphelper::ProfileZone aZone("COKitImpl::runMacro");

    SolarMutexGuard aGuard;

    maLastExceptionMsg.clear();

    OUString sURL( pURL, strlen(pURL), RTL_TEXTENCODING_UTF8 );
    if (sURL.isEmpty())
    {
        maLastExceptionMsg = u"Macro to run was not provided."_ustr;
        SAL_INFO("kit", "Macro URL is empty");
        return false;
    }

    if (!sURL.startsWith("macro://"))
    {
        maLastExceptionMsg = u"This doesn't look like macro URL"_ustr;
        SAL_INFO("kit", "Macro URL is invalid");
        return false;
    }

    maLastExceptionMsg.clear();

    if (!xContext.is())
    {
        maLastExceptionMsg = u"ComponentContext is not available"_ustr;
        SAL_INFO("kit", "ComponentContext is not available");
        return false;
    }

    util::URL aURL;
    aURL.Complete = sURL;

    uno::Reference < util::XURLTransformer > xParser( util::URLTransformer::create( xContext ) );

    if( xParser.is() )
        xParser->parseStrict( aURL );

    uno::Reference<frame::XDesktop> xComponentLoader = frame::Desktop::create(xContext);

    if (!xComponentLoader.is())
    {
        maLastExceptionMsg = u"ComponentLoader is not available"_ustr;
        SAL_INFO("kit", "ComponentLoader is not available");
        return false;
    }

    xFactory = xContext->getServiceManager();

    if (!xFactory)
        return false;

    uno::Reference<frame::XDispatchProvider> xDP;
    xSFactory.set(xFactory, uno::UNO_QUERY_THROW);
    xDP.set( xSFactory->createInstance(u"com.sun.star.comp.sfx2.SfxMacroLoader"_ustr), uno::UNO_QUERY );
    uno::Reference<frame::XDispatch> xD = xDP->queryDispatch( aURL, OUString(), 0);

    if (!xD.is())
    {
        maLastExceptionMsg = u"Macro loader is not available"_ustr;
        SAL_INFO("kit", "Macro loader is not available");
        return false;
    }

    uno::Reference < frame::XSynchronousDispatch > xSyncDisp( xD, uno::UNO_QUERY_THROW );
    cpo::uno::Sequence<css::beans::PropertyValue> aEmpty;
    css::beans::PropertyValue aErr;
    cpo::uno::Any aRet = xSyncDisp->dispatchWithReturnValue( aURL, aEmpty );
    aRet >>= aErr;

    if (aErr.Name == "ErrorCode")
    {
        sal_uInt32 nErrCode = 0; // ERRCODE_NONE
        aErr.Value >>= nErrCode;

        maLastExceptionMsg = "An error occurred running macro (error code: " + OUString::number( nErrCode ) + ")";
        SAL_INFO("kit", "Macro execution terminated with error code " << nErrCode);

        return false;
    }

    return true;
}

bool COKitImpl::signDocument(const char* pURL, std::span<const unsigned char> aCertificateBinary,
                             std::span<const unsigned char> aPrivateKeyBinary)
{
    comphelper::ProfileZone aZone("COKitImpl::signDocument");

    OUString aURL(getAbsoluteURL(pURL));
    if (aURL.isEmpty())
       return false;

    if (!xContext.is())
        return false;

    uno::Reference<security::XCertificate> xCertificate = KitHelper::getSigningCertificate(
        asStringView(aCertificateBinary), asStringView(aPrivateKeyBinary));

    if (!xCertificate.is())
        return false;

    sfx2::DocumentSigner aDocumentSigner(aURL);
    if (!aDocumentSigner.signDocument(xCertificate))
        return false;

    return true;
}


COKitTranslateResult COKitImpl::translateDocument(const char* pInputPath, const char* pOutputPath,
                                                  const char* pBCP47Language)
{
    SetLastExceptionMsg();
    if (!pInputPath || !pOutputPath || !pBCP47Language)
    {
        SetLastExceptionMsg(u"translateDocument: null argument"_ustr);
        return COKitTranslateResult::FAILED;
    }

    desktop::l10n::TranslateResult eResult = desktop::l10n::TranslateResult::Error;
    try
    {
        eResult = desktop::l10n::translateDocument(
            OUString(pInputPath, strlen(pInputPath), RTL_TEXTENCODING_UTF8),
            OUString(pOutputPath, strlen(pOutputPath), RTL_TEXTENCODING_UTF8),
            OUString(pBCP47Language, strlen(pBCP47Language), RTL_TEXTENCODING_UTF8));
    }
    catch (const std::exception& e)
    {
        SAL_WARN("kit", "COKitImpl::translateDocument: " << e.what());
    }
    switch (eResult)
    {
        case desktop::l10n::TranslateResult::Translated:
            return COKitTranslateResult::TRANSLATED;
        case desktop::l10n::TranslateResult::CopiedUntranslated:
            return COKitTranslateResult::COPIED_UNTRANSLATED;
        case desktop::l10n::TranslateResult::ReadOnly:
            return COKitTranslateResult::READ_ONLY;
        default:
            SetLastExceptionMsg(u"translateDocument: failed"_ustr);
            return COKitTranslateResult::FAILED;
    }
}

std::string COKitImpl::extractRequest(const char* pFilePath)
{
    SolarMutexGuard aGuard;

    uno::Reference<frame::XDesktop> xComponentLoader = frame::Desktop::create(xContext);
    uno::Reference< css::lang::XComponent > xComp;
    OUString aURL(getAbsoluteURL(pFilePath));
    if (!aURL.isEmpty())
    {
        if (xComponentLoader.is())
        {
            try
            {
                cpo::uno::Sequence<css::beans::PropertyValue> aFilterOptions(comphelper::InitPropertySequence(
                {
                    {u"Hidden"_ustr, cpo::uno::Any(true)},
                    {u"ReadOnly"_ustr, cpo::uno::Any(true)}
                }));
                xComp = xComponentLoader->loadComponentFromURL( aURL, u"_blank"_ustr, 0, aFilterOptions );
            }
            catch ( const lang::IllegalArgumentException& ex )
            {
                SAL_WARN("kit", "COKitImpl::extractRequest: IllegalArgumentException: "
                                << ex.Message);
            }
            catch (...)
            {
                SAL_WARN("kit", "COKitImpl::extractRequest: Exception on loadComponentFromURL,"
                                " url= " << aURL);
            }

            if (xComp.is())
            {
                // The document is loaded only to read it, so it is closed again on the way out.
                comphelper::ScopeGuard aDisposeGuard([&xComp] { xComp->dispose(); });

                uno::Reference< document::XLinkTargetSupplier > xLTS( xComp, uno::UNO_QUERY );

                if( xLTS.is() )
                {
                    tools::JsonWriter aJson;
                    {
                        auto aNode = aJson.startNode("Targets");
                        extractLinks(xLTS->getLinks(), false, aJson);
                    }
                    return aJson.finishAndGetAsStdString();
                }
            }
        }
    }
    return "{ }";
}

std::string COKitImpl::extractDocumentStructureRequest(const char* pFilePath, const char* pFilter)
{
    SolarMutexGuard aGuard;

    uno::Reference<frame::XDesktop> xComponentLoader = frame::Desktop::create(xContext);
    uno::Reference< css::lang::XComponent > xComp;
    OUString aURL(getAbsoluteURL(pFilePath));
    if (!aURL.isEmpty())
    {
        if (xComponentLoader.is())
        {
            try
            {
                cpo::uno::Sequence<css::beans::PropertyValue> aFilterOptions(comphelper::InitPropertySequence(
                {
                    {u"Hidden"_ustr, cpo::uno::Any(true)},
                    {u"ReadOnly"_ustr, cpo::uno::Any(true)}
                }));
                xComp = xComponentLoader->loadComponentFromURL( aURL, u"_blank"_ustr, 0, aFilterOptions );
            }
            catch ( const lang::IllegalArgumentException& ex )
            {
                SAL_WARN("kit", "COKitImpl::extractDocumentStructureRequest:"
                                " IllegalArgumentException: " << ex.Message);
            }
            catch (...)
            {
                SAL_WARN("kit", "COKitImpl::extractDocumentStructureRequest: Exception on"
                                " loadComponentFromURL, url= " << aURL);
            }

            if (xComp.is())
            {
                // The document is loaded only to read it, so it is closed again on the way out.
                comphelper::ScopeGuard aDisposeGuard([&xComp] { xComp->dispose(); });

                ITiledRenderable* pDoc = dynamic_cast<ITiledRenderable*>(xComp.get());
                if (!pDoc)
                    return {};

                auto pBaseModel = dynamic_cast<SfxBaseModel*>(xComp.get());
                if (!pBaseModel)
                    return {};

                SfxObjectShell* pObjectShell = pBaseModel->GetObjectShell();
                if (!pObjectShell)
                    return {};

                //if it is a writer document..
                uno::Reference<lang::XServiceInfo> xDocument(xComp, uno::UNO_QUERY_THROW);
                if (xDocument->supportsService(u"com.sun.star.text.GenericTextDocument"_ustr)
                    || xDocument->supportsService(u"com.sun.star.presentation.PresentationDocument"_ustr))
                {
                    tools::JsonWriter aJson;
                    {
                        OString aCommand = ".uno:ExtractDocumentStructure"_ostr;
                        if (pFilter && pFilter[0])
                        {
                            aCommand
                                = OString::Concat(aCommand) + "?filter="_ostr + pFilter;
                        }

                        pDoc->getCommandValues(aJson, KitParsedCommand::parse(aCommand));
                    }
                    return aJson.finishAndGetAsStdString();
                }
            }
        }
    }
    return "{ }";
}

namespace {

enum class JoinThreads
{
    ALL,
    RESTARTS_ON_DEMAND
};

}

static bool lcl_joinThreads(JoinThreads eCategory);

static void flushBufferedVOCs()
{
    SolarMutexGuard aGuard;
    // Flush all buffered VOC primitives from the pages.
    SfxViewShell* pViewShell = SfxViewShell::Current();
    if (!pViewShell)
        return;
    const SdrView* pView = pViewShell->GetDrawView();
    if (!pView)
        return;
    SdrPageView* pPageView = pView->GetSdrPageView();
    if (!pPageView)
        return;
    SdrPage* pCurPage = pPageView->GetPage();
    if (!pCurPage)
        return;
    SdrModel& sdrModel = pCurPage->getSdrModelFromSdrPage();
    for (sal_uInt16 i = 0; i < sdrModel.GetPageCount(); ++i)
    {
        SdrPage* pPage = sdrModel.GetPage(i);
        if (pPage)
            pPage->GetViewContact().flushViewObjectContacts();
    }
}

void COKitImpl::trimMemory(int nTarget)
{
    vcl::kit::trimMemory(nTarget);

    if (nTarget > 2000)
    {
        flushBufferedVOCs();

        // When more aggressively reclaiming memory then shutdown threads which
        // will restart on demand.
        // The SolarMutex should not be held when calling lcl_joinThreads() to avoid
        // deadlock.
        lcl_joinThreads(JoinThreads::RESTARTS_ON_DEMAND);
    }

    if (nTarget > 1000)
    {
#ifdef HAVE_MALLOC_TRIM
        malloc_trim(0);
#endif
    }
}

namespace
{
class FunctionBasedURPInstanceProvider
    : public ::cppu::WeakImplHelper<cpo::bridge::XInstanceProvider>
{
private:
    cpo::uno::Reference<cpo::uno::XComponentContext> m_rContext;

public:
    FunctionBasedURPInstanceProvider(
        const cpo::uno::Reference<cpo::uno::XComponentContext>& rxContext);

    // XInstanceProvider
    virtual cpo::uno::Reference<cpo::uno::XInterface>
        getInstance(const OUString& aName) override;
};

// InstanceProvider
FunctionBasedURPInstanceProvider::FunctionBasedURPInstanceProvider(
    const Reference<XComponentContext>& rxContext)
    : m_rContext(rxContext)
{
}

Reference<XInterface> FunctionBasedURPInstanceProvider::getInstance(const OUString& aName)
{
    Reference<XInterface> rInstance;

    if (aName == "StarOffice.ServiceManager")
    {
        rInstance.set(m_rContext->getServiceManager());
    }
    else if (aName == "StarOffice.ComponentContext")
    {
        rInstance = m_rContext;
    }
    else if (aName == "StarOffice.NamingService")
    {
        Reference<XNamingService> rNamingService(
            m_rContext->getServiceManager()->createInstanceWithContext(
                u"cpo.uno.NamingService"_ustr, m_rContext),
            UNO_QUERY);
        if (rNamingService.is())
        {
            rNamingService->registerObject(u"StarOffice.ServiceManager"_ustr,
                                           m_rContext->getServiceManager());
            rNamingService->registerObject(u"StarOffice.ComponentContext"_ustr, m_rContext);
            rInstance = rNamingService;
        }
    }
    return rInstance;
}

class FunctionBasedURPConnection : public cppu::WeakImplHelper<cpo::connection::XConnection>
{
public:
    explicit FunctionBasedURPConnection(void*, int (*)(void* pContext, const signed char* pBuffer, int nLen),
                                        void*, int (*)(void* pContext, signed char* pBuffer, int nLen));
    ~FunctionBasedURPConnection();

    // These overridden member functions use "read" and "write" from the point of view of engine,
    // i.e. the opposite to how startURP() uses them.
    virtual sal_Int32 read(Sequence<sal_Int8>& rReadBytes,
                                    sal_Int32 nBytesToRead) override;
    virtual void write(const Sequence<sal_Int8>& aData) override;
    virtual void flush() override;
    virtual void close() override;
    virtual OUString getDescription() override;
    void setBridge(const Reference<XBridge>&);
    void* getContext();
    inline static int g_connectionCount = 0;

private:
    void* m_pRecieveFromEngineContext;
    void* m_pSendURPToEngineContext;
    int (*m_fnReceiveURPFromEngine)(void* pContext, const signed char* pBuffer, int nLen);
    int (*m_fnSendURPToEngine)(void* pContext, signed char* pBuffer, int nLen);
    Reference<XBridge> m_URPBridge;
};

FunctionBasedURPConnection::FunctionBasedURPConnection(
    void* pRecieveFromEngineContext,
    int (*fnReceiveURPFromEngine)(void* pContext, const signed char* pBuffer, int nLen),
    void* pSendURPToEngineContext,
    int (*fnSendURPToEngine)(void* pContext, signed char* pBuffer, int nLen))
    : m_pRecieveFromEngineContext(pRecieveFromEngineContext)
    , m_pSendURPToEngineContext(pSendURPToEngineContext)
    , m_fnReceiveURPFromEngine(fnReceiveURPFromEngine)
    , m_fnSendURPToEngine(fnSendURPToEngine)
{
    g_connectionCount++;
}

FunctionBasedURPConnection::~FunctionBasedURPConnection()
{
    Reference<XComponent> xComp(m_URPBridge, UNO_QUERY_THROW);
    xComp->dispose(); // TODO: check this doesn't deadlock
}

void* FunctionBasedURPConnection::getContext() { return this; }

sal_Int32 FunctionBasedURPConnection::read(Sequence<sal_Int8>& rReadBytes, sal_Int32 nBytesToRead)
{
    if (nBytesToRead < 0)
        return 0;

    if (rReadBytes.getLength() != nBytesToRead)
        rReadBytes.realloc(nBytesToRead);

    // As with osl::StreamPipe, we must always read nBytesToRead...
    return m_fnSendURPToEngine(m_pSendURPToEngineContext, rReadBytes.getArray(), nBytesToRead);
}

void FunctionBasedURPConnection::write(const Sequence<sal_Int8>& rData)
{
    m_fnReceiveURPFromEngine(m_pRecieveFromEngineContext, rData.getConstArray(), rData.getLength());
}

void FunctionBasedURPConnection::flush() {}

void FunctionBasedURPConnection::close()
{
    SAL_INFO("kit.urp", "Requested to close FunctionBasedURPConnection");
}

OUString FunctionBasedURPConnection::getDescription() { return u""_ustr; }

void FunctionBasedURPConnection::setBridge(const Reference<XBridge>& xBridge) { m_URPBridge = xBridge; }
}

static void*
lo_startURP(COKit* /* pThis */, void* pRecieveFromEngineContext, void* pSendToEngineContext,
            int (*fnReceiveURPFromEngine)(void* pContext, const signed char* pBuffer, int nLen),
            int (*fnSendURPToEngine)(void* pContext, signed char* pBuffer, int nLen))
{
    // Here we will roughly do what desktop CO does when one passes a command-line switch like
    // --accept=socket,port=nnnn;urp;StarOffice.ServiceManager. Except that no listening socket will
    // be created. The communication to the URP will be through the nReceiveURPFromEngine and nSendURPToEngine
    // functions.

    rtl::Reference<FunctionBasedURPConnection> connection(
        new FunctionBasedURPConnection(pRecieveFromEngineContext, fnReceiveURPFromEngine,
                                       pSendToEngineContext, fnSendURPToEngine));

    Reference<XBridgeFactory> xBridgeFactory = cpo::bridge::BridgeFactory::create(xContext);

    Reference<XInstanceProvider> xInstanceProvider(new FunctionBasedURPInstanceProvider(xContext));

    Reference<XBridge> xBridge(xBridgeFactory->createBridge(
        "functionurp" + OUString::number(FunctionBasedURPConnection::g_connectionCount), u"kit.urp"_ustr,
        connection, xInstanceProvider));

    connection->setBridge(std::move(xBridge));

    return connection->getContext();
}

/**
 * Stop a function based URP connection that you started with lo_startURP above
 *
 * @param pSendToEngineContext a pointer to the context returned by lo_startURP */
void COKitImpl::stopURP(void* pFunctionBasedURPConnection/* FunctionBasedURPConnection* */)
{
    static_cast<FunctionBasedURPConnection*>(pFunctionBasedURPConnection)->close();
}

static bool lcl_joinThreads(JoinThreads eCategory)
{
    DBG_TESTNOTSOLARMUTEX();

    comphelper::ThreadPool &pool = comphelper::ThreadPool::getSharedOptimalPool();
    if (!pool.joinThreadsIfIdle())
        return false;

    // Grammar checker thread
    cpo::uno::Reference<css::linguistic2::XLinguServiceManager2> xLangSrv =
        css::linguistic2::LinguServiceManager::create(xContext);

    auto joinable = dynamic_cast<comphelper::COKit::ThreadJoinable *>(xLangSrv.get());
    if (joinable && !joinable->joinThreads())
        return false;

    if (eCategory == JoinThreads::ALL)
    {
        auto ucpWebdav = xContext->getServiceManager()->createInstanceWithContext(
            u"com.sun.star.ucb.WebDAVManager"_ustr, xContext);
        joinable = dynamic_cast<comphelper::COKit::ThreadJoinable *>(ucpWebdav.get());
        if (joinable && !joinable->joinThreads())
            return false;

        auto progressThread = xContext->getServiceManager()->createInstanceWithContext(
            u"cpo.task.StatusIndicatorFactory"_ustr, xContext);
        joinable = dynamic_cast<comphelper::COKit::ThreadJoinable *>(progressThread.get());
        if (joinable && !joinable->joinThreads())
            return false;
    }

    // Ensure configmgr's write thread is down
    cpo::uno::Reference< css::util::XFlushable >(
        css::configuration::theDefaultProvider::get(
            comphelper::getProcessComponentContext()),
        cpo::uno::UNO_QUERY_THROW)->flush();

    drawinglayer::primitive2d::BufferedDecompositionFlusher::shutdown();

    if (eCategory == JoinThreads::ALL)
        salhelper::Timer::joinThread();

    return true;
}

bool COKitImpl::joinThreads()
{
    return lcl_joinThreads(JoinThreads::ALL);
}

void COKitImpl::startThreads()
{
    salhelper::Timer::startThread();

    auto ucpWebdav = xContext->getServiceManager()->createInstanceWithContext(
        u"com.sun.star.ucb.WebDAVManager"_ustr, xContext);
    auto joinable = dynamic_cast<comphelper::COKit::ThreadJoinable *>(ucpWebdav.get());
    if (joinable)
        joinable->startThreads();

    auto progressThread = xContext->getServiceManager()->createInstanceWithContext(
        u"cpo.task.StatusIndicatorFactory"_ustr, xContext);
    joinable = dynamic_cast<comphelper::COKit::ThreadJoinable *>(progressThread.get());
    if (joinable)
        joinable->startThreads();
}

void COKitImpl::setForkedChild(bool bIsChild)
{
    comphelper::COKit::setForkedChild(bIsChild);
    if (!bIsChild)
        return;

    Application::UpdateMainThread();

    // A forked process starts with a copy of the work posted to run later, and of the messages
    // that each dialog and each view had queued. The parent process runs and sends those itself,
    // so the forked process drops its copies and runs and sends only what it starts.
    SolarMutexGuard aGuard;
    Application::DropPendingUserEvents();
    jsdialog::DiscardQueuedMessages();
    // Each view also forgets the flush it had posted, so it posts a new one for its next message.
    for (SfxViewShell* pViewShell = SfxViewShell::GetFirst(false); pViewShell;
         pViewShell = SfxViewShell::GetNext(*pViewShell, false))
    {
        // A registered view holds its handler as its callback, so this reaches the handler of
        // every registered view, and every message queued for one.
        if (CallbackFlushHandler* pHandler
            = dynamic_cast<CallbackFlushHandler*>(pViewShell->getCOKitViewCallback()))
            pHandler->discardQueued();
    }
}

static void lo_user_settings_persisted_callback(void* data)
{
    COKitImpl* pLib = static_cast<COKitImpl*>(data);

    if (pLib->mpCallback)
        pLib->mpCallback(COKitCallbackType::USER_SETTINGS_PERSISTED, nullptr, pLib->mpCallbackData);
}

void COKitImpl::registerCallback(COKitCallback pCallback, void* pData)
{
    SolarMutexGuard aGuard;

    Application* pApp = GetpApp();
    assert(pApp);

    maLastExceptionMsg.clear();

    pApp->m_pCallback = mpCallback = pCallback;
    pApp->m_pCallbackData = mpCallbackData = pData;

    // The settings dialogs announce through this callback that they wrote
    // the per-user settings out.
    if (pCallback)
        comphelper::COKit::setUserSettingsPersistedCallback(lo_user_settings_persisted_callback,
                                                             this);
    else
        comphelper::COKit::setUserSettingsPersistedCallback(nullptr, nullptr);
}

static SfxObjectShell* getSfxObjectShell(COKitDocument* pThis)
{
    COKitDocumentImpl* pDocument = static_cast<COKitDocumentImpl*>(pThis);
    if (!pDocument)
        return nullptr;

    SfxBaseModel* pBaseModel = dynamic_cast<SfxBaseModel*>(pDocument->mxComponent.get());
    if (!pBaseModel)
        return nullptr;

    return pBaseModel->GetObjectShell();
}

/// True when the document was loaded from a hybrid PDF, that is a PDF that carries the ODF document
/// it was exported from. The import filters for these end with "_pdf_addstream_import".
static bool isHybridPDF(const SfxObjectShell* pObjectShell)
{
    if (!pObjectShell)
        return false;

    const SfxMedium* pMedium = pObjectShell->GetMedium();
    if (!pMedium)
        return false;

    const std::shared_ptr<const SfxFilter>& pFilter = pMedium->GetFilter();
    return pFilter && pFilter->GetFilterName().endsWith("_pdf_addstream_import");
}

/// True when the document was loaded from a PDF that a save cannot write back as it was: the
/// permissions of the PDF deny something that a saved PDF allows, or the PDF carries the document
/// it was made from and that document did not load. A PDF that cannot be read again counts as one.
static bool isViewOnlyPDF(COKitDocumentImpl* pDocument)
{
    if (pDocument->moViewOnlyPDF)
        return *pDocument->moViewOnlyPDF;

    const SfxObjectShell* pObjectShell = getSfxObjectShell(pDocument);
    const SfxMedium* pMedium = pObjectShell ? pObjectShell->GetMedium() : nullptr;
    if (!pMedium || !pMedium->GetFilter()
        || pMedium->GetFilter()->GetTypeName() != "pdf_Portable_Document_Format")
    {
        pDocument->moViewOnlyPDF = false;
        return false;
    }

    pDocument->moViewOnlyPDF = true;
    const std::shared_ptr<vcl::pdf::PDFium>& pPdfium = vcl::pdf::PDFiumLibrary::get();
    if (!pPdfium)
        return true;

    oslFileHandle pFile = nullptr;
    if (osl_openFile(pMedium->GetName().pData, &pFile, osl_File_OpenFlag_Read) != osl_File_E_None)
        return true;
    comphelper::ScopeGuard aClose([pFile]() { osl_closeFile(pFile); });
    sal_uInt64 nSize = 0;
    void* pData = nullptr;
    if (osl_getFileSize(pFile, &nSize) != osl_File_E_None
        || osl_mapFile(pFile, &pData, nSize, 0, osl_File_MapFlag_RandomAccess) != osl_File_E_None)
        return true;
    comphelper::ScopeGuard aUnmap([pFile, pData, nSize]() {
        osl_unmapMappedFile(pFile, pData, nSize);
    });

    OString aPassword;
    if (const SfxStringItem* pPassword = pMedium->GetItemSet().GetItem(SID_PASSWORD, false))
        aPassword = OUStringToOString(pPassword->GetValue(), RTL_TEXTENCODING_ISO_8859_1);
    std::unique_ptr<vcl::pdf::PDFiumDocument> pPdfDocument
        = pPdfium->openDocument(pData, nSize, aPassword);
    if (!pPdfDocument)
        return true;

    if (!vcl::pdf::isSavedWithSamePermissions(pPdfDocument->getUserPermissions()))
        return true;

    // A hybrid PDF carries one embedded file, the document it was made from.
    if (!isHybridPDF(pObjectShell) && pPdfDocument->getAttachmentCount() == 1)
    {
        std::unique_ptr<vcl::pdf::PDFiumAttachment> pAttachment = pPdfDocument->getAttachment(0);
        const OUString aName = pAttachment ? pAttachment->getName() : OUString();
        for (const vcl::pdf::HybridPDFDocument& rDocument : vcl::pdf::aHybridPDFDocuments)
        {
            if (rDocument.maFileName == aName)
                return true;
        }
    }

    pDocument->moViewOnlyPDF = false;
    return false;
}

/// The encryption data the document was opened with, when it is saved again with the filter it
/// was opened with. Empty otherwise.
static uno::Any getEncryptionDataForFilter(const SfxObjectShell* pObjectShell,
                                           std::u16string_view rFilterName)
{
    const SfxMedium* pMedium = pObjectShell ? pObjectShell->GetMedium() : nullptr;
    if (!pMedium || !pMedium->GetFilter() || pMedium->GetFilter()->GetFilterName() != rFilterName)
        return uno::Any();

    const SfxUnoAnyItem* pEncryptionData
        = pMedium->GetItemSet().GetItem<SfxUnoAnyItem>(SID_ENCRYPTIONDATA, false);
    return pEncryptionData ? pEncryptionData->GetValue() : uno::Any();
}

/// True when the document is a master document, a text document that links its chapters.
static bool isMasterDocument(COKitDocument* pThis)
{
    COKitDocumentImpl* pDocument = static_cast<COKitDocumentImpl*>(pThis);
    uno::Reference<lang::XServiceInfo> xDocument(pDocument->mxComponent, uno::UNO_QUERY);
    return xDocument && xDocument->supportsService(u"com.sun.star.text.GlobalDocument"_ustr);
}

/// The filter that writes this document out in the given format, empty when the document
/// type has no filter for it.
static OUString getFilterNameForFormat(COKitDocument* pThis, std::u16string_view rFormat)
{
    std::span<const ExtensionMap> pMap;

    switch (doc_getDocumentType(pThis))
    {
        case COKitDocumentType::SPREADSHEET:
            pMap = aCalcExtensionMap;
            break;
        case COKitDocumentType::PRESENTATION:
            pMap = aImpressExtensionMap;
            break;
        case COKitDocumentType::DRAWING:
            pMap = aDrawExtensionMap;
            break;
        case COKitDocumentType::TEXT:
            if (isMasterDocument(pThis))
                pMap = aWriterGlobalExtensionMap;
            else
                pMap = aWriterExtensionMap;
            break;
        case COKitDocumentType::OTHER:
        default:
            return {};
    }

    for (const auto& item : pMap)
    {
        if (o3tl::equalsIgnoreAsciiCase(rFormat, item.extn))
            return item.filterName;
    }

    return {};
}

/// Returns the SelectPdfVersion value for a PDF version name, or 0 for an unknown name.
static sal_Int32 getPdfVersion(std::u16string_view sPdfVer)
{
    if (o3tl::equalsIgnoreAsciiCase(sPdfVer, u"PDF/A-1b"))
        return 1;
    if (o3tl::equalsIgnoreAsciiCase(sPdfVer, u"PDF/A-2b"))
        return 2;
    if (o3tl::equalsIgnoreAsciiCase(sPdfVer, u"PDF/A-3b"))
        return 3;
    if (o3tl::equalsIgnoreAsciiCase(sPdfVer, u"PDF/A-4"))
        return 4;
    if (o3tl::equalsIgnoreAsciiCase(sPdfVer, u"PDF-1.5"))
        return 15;
    if (o3tl::equalsIgnoreAsciiCase(sPdfVer, u"PDF-1.6"))
        return 16;
    if (o3tl::equalsIgnoreAsciiCase(sPdfVer, u"PDF-1.7"))
        return 17;
    if (o3tl::equalsIgnoreAsciiCase(sPdfVer, u"PDF-2.0"))
        return 20;
    return 0;
}

static bool isTrue(const uno::Any& rValue)
{
    bool bValue = false;
    return (rValue >>= bValue) && bValue;
}

static bool doc_saveAs(COKitDocument* pThis, const char* sUrl, const char* pFormat,
                       const char* pFilterOptions, const char* pArguments)
{
    comphelper::ProfileZone aZone("doc_saveAs");

    SolarMutexGuard aGuard;
    SetLastExceptionMsg();

    COKitDocumentImpl* pDocument = static_cast<COKitDocumentImpl*>(pThis);

    OUString sFormat = getUString(pFormat);
    OUString aURL(getAbsoluteURL(sUrl));

    uno::Reference<frame::XStorable> xStorable(pDocument->mxComponent, uno::UNO_QUERY_THROW);

    if (aURL.isEmpty())
    {
        SetLastExceptionMsg(u"Filename to save to was not provided."_ustr);
        SAL_INFO("kit", "URL for save is empty");
        return false;
    }

    try
    {
        if (pFormat == nullptr)
        {
            // sniff from the extension
            sal_Int32 idx = aURL.lastIndexOf(".");
            if( idx > 0 )
            {
                sFormat = aURL.copy( idx + 1 );
            }
            else
            {
                SetLastExceptionMsg("input URL '" + aURL + "' lacks a suffix");
                return false;
            }
        }
        sFormat = sFormat.toAsciiLowerCase();

        // A PDF whose passwords or permissions a save would not keep is written only as a
        // picture of its page, such as a thumbnail.
        if (sFormat != "png" && sFormat != "jpg" && sFormat != "jpeg" && sFormat != "webp"
            && isViewOnlyPDF(pDocument))
        {
            SetLastExceptionMsg(u"The PDF can only be viewed."_ustr);
            return false;
        }

        const OUString aFilterName = getFilterNameForFormat(pThis, sFormat);
        if (aFilterName.isEmpty())
        {
            SetLastExceptionMsg(u"no output filter found for provided suffix"_ustr);
            return false;
        }

        const OUString aFilterOptions = getUString(pFilterOptions);

        bool bTakeOwnership = false;
        bool bCreateFromTemplate = false;
        bool bAddStream = false;
        bool bFullSheetPreview = false;
        OUString watermarkText;
        OUString filePassword;
        OUString filePasswordToModify;
        sal_Int32 pdfVer = 0;
        comphelper::SequenceAsHashMap aSaveMediaDescriptor;
        for (const beans::PropertyValue& rArgument : jsonToPropertyValuesVector(pArguments))
        {
            if (rArgument.Name == "TakeOwnership")
                bTakeOwnership = isTrue(rArgument.Value);
            else if (rArgument.Name == "FromTemplate")
                bCreateFromTemplate = isTrue(rArgument.Value);
            else if (rArgument.Name == "AddStream")
                bAddStream = isTrue(rArgument.Value);
            else if (rArgument.Name == "Watermark")
                rArgument.Value >>= watermarkText;
            else if (rArgument.Name == "Password")
                rArgument.Value >>= filePassword;
            else if (rArgument.Name == "PasswordToModify")
                rArgument.Value >>= filePasswordToModify;
            else if (rArgument.Name == "PDFVer")
            {
                OUString sPdfVer;
                rArgument.Value >>= sPdfVer;
                pdfVer = getPdfVersion(sPdfVer);
                if (!pdfVer)
                {
                    SetLastExceptionMsg(u"wrong PDF version"_ustr);
                    return false;
                }
            }
            else if (rArgument.Name == "FullSheetPreview")
                bFullSheetPreview = isTrue(rArgument.Value);
        }

        if (bCreateFromTemplate && bTakeOwnership)
        {
            if (SfxObjectShell* pObjectShell = getSfxObjectShell(pThis))
            {
                DateTime now( ::DateTime::SYSTEM );
                pObjectShell->getDocProperties()->setCreationDate(now.GetUNODateTime());
            }
        }

        aSaveMediaDescriptor[u"Overwrite"_ustr] <<= true;
        aSaveMediaDescriptor[u"FilterName"_ustr] <<= aFilterName;

        aSaveMediaDescriptor[MediaDescriptor::PROP_FILTEROPTIONS] <<= aFilterOptions;

        comphelper::SequenceAsHashMap aFilterDataMap;

        const bool bJsonFilterOptions = aFilterOptions.startsWith("{");
        if (!bJsonFilterOptions)
            setFormatSpecificFilterData(sFormat, aFilterDataMap);

        if (sFormat == u"pdf")
            aFilterDataMap[u"IsAddStream"_ustr] <<= bAddStream;

        if (!watermarkText.isEmpty())
        {
            // The PDF export draws a non-empty Watermark in place of the TiledWatermark.
            aFilterDataMap[u"Watermark"_ustr] <<= OUString();
            aFilterDataMap[u"TiledWatermark"_ustr] <<= watermarkText;
        }

        if (bFullSheetPreview)
            aFilterDataMap[u"SinglePageSheets"_ustr] <<= true;

        if (pdfVer)
            aFilterDataMap[u"SelectPdfVersion"_ustr] <<= pdfVer;

        // The PDF and image export filters read JSON filter options only when they get no filter
        // data, so the options go in here, and the settings of the save win over the same keys.
        if (bJsonFilterOptions && !aFilterDataMap.empty())
        {
            try
            {
                comphelper::SequenceAsHashMap aOptionsMap(comphelper::containerToSequence(
                    comphelper::JsonToPropertyValues(aFilterOptions.toUtf8())));
                aOptionsMap.update(aFilterDataMap);
                aFilterDataMap = std::move(aOptionsMap);
            }
            catch (const boost::property_tree::json_parser::json_parser_error& rError)
            {
                SAL_WARN("kit", "error parsing FilterOptions: " << rError.message());
            }
        }

        if (!aFilterDataMap.empty())
        {
            aSaveMediaDescriptor[u"FilterData"_ustr] <<= aFilterDataMap.getAsConstPropertyValueList();
        }
        if (!filePassword.isEmpty())
            aSaveMediaDescriptor[u"Password"_ustr] <<= filePassword;
        else if (uno::Any aEncryptionData
                 = getEncryptionDataForFilter(getSfxObjectShell(pThis), aFilterName);
                 aEncryptionData.hasValue())
            aSaveMediaDescriptor[u"EncryptionData"_ustr] = aEncryptionData;
        if (!filePasswordToModify.isEmpty())
            aSaveMediaDescriptor[u"PasswordToModify"_ustr] <<= filePasswordToModify;

        // add interaction handler too
        if (gImpl)
        {
            // gImpl does not have to exist when running from a unit test
            rtl::Reference<KitInteractionHandler> const pInteraction(
                    new KitInteractionHandler("saveas"_ostr, gImpl, pDocument));

            aSaveMediaDescriptor[MediaDescriptor::PROP_INTERACTIONHANDLER] <<= uno::Reference<task::XInteractionHandler2>(pInteraction);
        }

        if (bTakeOwnership)
            xStorable->storeAsURL(aURL, aSaveMediaDescriptor.getAsConstPropertyValueList());
        else
            xStorable->storeToURL(aURL, aSaveMediaDescriptor.getAsConstPropertyValueList());

        return true;
    }
    catch (const cpo::uno::Exception& exception)
    {
        SetLastExceptionMsg("exception: " + exception.Message);
    }
    return false;
}

/**
 * Initialize UNO commands, in the sense that from now on, the COKit client gets updates for status
 * changes of these commands. This is necessary, because (unlike in the desktop case) there are no
 * toolbars hosting widgets these UNO commands, so no such status updates would be sent to the
 * headless COKit clients out of the box.
 */
static void doc_iniUnoCommands ()
{
    SolarMutexGuard aGuard;
    SetLastExceptionMsg();

    SfxViewShell* pViewShell = SfxViewShell::Current();
    SfxViewFrame* pViewFrame = pViewShell ? &pViewShell->GetViewFrame() : nullptr;

    // check if Frame-Controller were created.
    if (!pViewFrame)
    {
        SAL_WARN("kit", "iniUnoCommands: No Frame-Controller created.");
        return;
    }

    if (!xContext.is())
        xContext = comphelper::getProcessComponentContext();
    if (!xContext.is())
    {
        SAL_WARN("kit", "iniUnoCommands: Component context is not available");
        return;
    }

#if !defined IOS && !defined ANDROID && !defined __EMSCRIPTEN__
    uno::Reference<xml::crypto::XSEInitializer> xSEInitializer = xml::crypto::SEInitializer::create(xContext);
    if (!xSEInitializer.is())
    {
        SAL_WARN("kit", "iniUnoCommands: XSEInitializer is not available");
        return;
    }

    uno::Reference<xml::crypto::XXMLSecurityContext> xSecurityContext =
        xSEInitializer->createSecurityContext(OUString());
    if (!xSecurityContext.is())
    {
        SAL_WARN("kit", "iniUnoCommands: failed to create security context");
    }
#endif

    InitializeKitStatusUpdates(*pViewFrame);
}

static COKitDocumentType doc_getDocumentType (COKitDocument* pThis)
{
    comphelper::ProfileZone aZone("doc_getDocumentType");

    return static_cast<COKitDocumentImpl*>(pThis)->meDocumentType;
}

int COKitDocumentImpl::getParts()
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::getParts");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return 0;
    }

    return pDoc->getParts();
}

std::string COKitDocumentImpl::getPart()
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::getPart");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return "0";
    }

    const OString aPartId = currentPartId(pDoc);
    return std::string(aPartId);
}

static void doc_setPartIndexImpl(COKitDocument* pThis, int nPartIndex, bool bAllowChangeFocus = true)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::setPart");

    SolarMutexGuard aGuard;
    SetLastExceptionMsg();

    ITiledRenderable* pDoc = getTiledRenderable(pThis);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return;
    }

    pDoc->setPart( nPartIndex, bAllowChangeFocus );
}

static void doc_setPartImpl(COKitDocument* pThis, std::string_view rPart,
                            bool bAllowChangeFocus = true)
{
    SolarMutexGuard aGuard;

    ITiledRenderable* pDoc = getTiledRenderable(pThis);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return;
    }

    // The identifier of a part that is gone, or a malformed identifier, selects nothing.
    const int nIndex = pDoc->getPartIndex(rPart, pDoc->getEditMode());
    if (nIndex < 0)
    {
        SAL_INFO("kit", "setPart names the gone part " << rPart);
        return;
    }

    doc_setPartIndexImpl(pThis, nIndex, bAllowChangeFocus);
}

void COKitDocumentImpl::setPart(const char* pPart)
{
    auto const scope = createRemoteDocumentScope();
    doc_setPartImpl(this, pPart ? std::string_view(pPart) : std::string_view(), true);
}

std::string COKitDocumentImpl::getPartInfo(int nPart)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::getPartInfo");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return {};
    }

    return pDoc->getPartInfo(nPart);
}

std::string COKitDocumentImpl::getPartId(int nPart, int nMode)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::getPartId");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return std::string();
    }

    const OString aPartId = pDoc->getPartId(nPart, nMode);
    return std::string(aPartId);
}

int COKitDocumentImpl::getPartIndex(const char* pPart, int nMode)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::getPartIndex");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc || !pPart)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return -1;
    }

    return pDoc->getPartIndex(pPart, nMode);
}

void COKitDocumentImpl::selectPart(const char* pPart, int nSelect)
{
    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc || !pPart)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return;
    }

    // The identifier of a part that is gone, or a malformed identifier, selects nothing.
    const int nIndex = pDoc->getPartIndex(pPart, pDoc->getEditMode());
    if (nIndex < 0)
    {
        SAL_INFO("kit", "selectPart names the gone part " << pPart);
        return;
    }

    pDoc->selectPart( nIndex, nSelect );
}

void COKitDocumentImpl::moveSelectedParts(int nPosition, bool bDuplicate, int nIntoSection)
{
    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    if (SfxViewShell::IsCurrentKitViewReadOnly())
        return;

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return;
    }

    pDoc->moveSelectedParts(nPosition, bDuplicate, nIntoSection);
}

std::string COKitDocumentImpl::getWriterPageRectangles()
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::getWriterPageRectangles");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return {};
    }

    return pDoc->getWriterPageRectangles();
}

std::string COKitDocumentImpl::getA11yFocusedParagraph()
{
    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return {};
    }

    if (SfxViewShell* pViewShell = SfxViewShell::Current())
    {
        return pViewShell->getA11yFocusedParagraph();

    }
    return {};
}

int COKitDocumentImpl::getA11yCaretPosition()
{
    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return -1;
    }
    if (SfxViewShell* pViewShell = SfxViewShell::Current())
    {
        return pViewShell->getA11yCaretPosition();

    }
    return -1;

}

bool COKitDocumentImpl::setA11yCaretInTableCell(int nRow, int nCol, bool bEnd)
{
    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    if (SfxViewShell* pViewShell = SfxViewShell::Current())
        return pViewShell->setA11yCaretInTableCell(nRow, nCol, bEnd);
    return false;
}

std::string COKitDocumentImpl::getPartName(int nPart)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::getPartName");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return {};
    }

    return convertOUStringToStdString(pDoc->getPartName(nPart));
}

void COKitDocumentImpl::setPartMode(COKitPartMode eMode)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::setPartMode");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return;
    }


    int nCurrentPart = pDoc->getPart();

    pDoc->setPartMode(eMode);

    // We need to make sure the internal state is updated, just changing the mode
    // might not update the relevant shells (i.e. impress will keep rendering the
    // previous mode unless we do this).
    // TODO: we might want to do this within the relevant components rather than
    // here, but that's also dependent on how we implement embedded object
    // rendering I guess?
    // TODO: we could be clever and e.g. set to 0 when we change to/from
    // embedded object mode, and not when changing between slide/notes/combined
    // modes?
    // TODO: Also now see ViewShellBase::setEditMode for a similar case
    if ( nCurrentPart < pDoc->getParts() )
    {
        pDoc->setPart( nCurrentPart );
    }
    else
    {
        pDoc->setPart( 0 );
    }
}

int COKitDocumentImpl::getEditMode()
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::getEditMode");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return 0;
    }

    return pDoc->getEditMode();
}

static void doc_paintTile(COKitDocument* pThis,
                          std::span<unsigned char> aBuffer,
                          const int nCanvasWidth, const int nCanvasHeight,
                          const int nTilePosX, const int nTilePosY,
                          const int nTileWidth, const int nTileHeight)
{
    comphelper::ProfileZone aZone("doc_paintTile");

    SolarMutexGuard aGuard;
    SetLastExceptionMsg();

    SAL_INFO( "kit.tiledrendering", "paintTile: painting [" << nTileWidth << "x" << nTileHeight <<
              "]@(" << nTilePosX << ", " << nTilePosY << ") to [" <<
              nCanvasWidth << "x" << nCanvasHeight << "]px" );

    ITiledRenderable* pDoc = getTiledRenderable(pThis);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return;
    }

#if defined(UNX) || defined(_WIN32)

    // Painting of zoomed or HiDPI spreadsheets is special, we actually draw everything at 100%,
    // and only set cairo's (or CoreGraphic's, in the iOS case) scale factor accordingly, so that
    // everything is painted bigger or smaller. This is different to what Calc's internal scaling
    // would do - because that one is trying to fit the lines between cells to integer multiples of
    // pixels.
    comphelper::ScopeGuard dpiScaleGuard([]() { comphelper::COKit::setDPIScale(1.0); });

#if defined(IOS)
    double fDPIScale = 1.0;

    // Online uses COKitTileMode::RGBA by default so flip the normal flags
    // to kCGImageAlphaPremultipliedLast | kCGImageByteOrder32Big
    CGContextRef pCGContext = CGBitmapContextCreate(aBuffer.data(), nCanvasWidth, nCanvasHeight, 8,
                                                    nCanvasWidth * 4, CGColorSpaceCreateDeviceRGB(),
                                                    uint32_t(kCGImageAlphaPremultipliedLast) | uint32_t(kCGImageByteOrder32Big));

    CGContextTranslateCTM(pCGContext, 0, nCanvasHeight);
    CGContextScaleCTM(pCGContext, fDPIScale, -fDPIScale);

    SAL_INFO( "kit.tiledrendering", "doc_paintTile: painting [" << nTileWidth << "x" << nTileHeight <<
              "]@(" << nTilePosX << ", " << nTilePosY << ") to [" <<
              nCanvasWidth << "x" << nCanvasHeight << "]px" );

    Size aCanvasSize(nCanvasWidth, nCanvasHeight);

    SystemGraphicsData aData;
    aData.rCGContext = reinterpret_cast<CGContextRef>(pCGContext);

    ScopedVclPtrInstance<VirtualDevice> pDevice(aData, Size(1, 1), DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetBackground(Wallpaper(COL_TRANSPARENT));
    pDevice->SetOutputSizePixel(aCanvasSize);
    pDoc->paintTile(*pDevice, aCanvasSize.Width(), aCanvasSize.Height(),
                    nTilePosX, nTilePosY, nTileWidth, nTileHeight);

    CGContextRelease(pCGContext);
#else
    ScopedVclPtrInstance< VirtualDevice > pDevice(DeviceFormat::WITHOUT_ALPHA);

    // Set background to transparent by default.
    pDevice->SetBackground(Wallpaper(COL_TRANSPARENT));

    pDevice->SetOutputSizePixelScaleOffsetAndKitBuffer(
                Size(nCanvasWidth, nCanvasHeight), 1.0, Point(),
                aBuffer.data());

    pDoc->paintTile(*pDevice, nCanvasWidth, nCanvasHeight,
                    nTilePosX, nTilePosY, nTileWidth, nTileHeight);

    static bool bDebug = getenv("KIT_DEBUG_TILES") != nullptr;
    if (bDebug)
    {
        // Draw a small red rectangle in the top left corner so that it's easy to see where a new tile begins.
        tools::Rectangle aRect(0, 0, 5, 5);
        aRect = pDevice->PixelToLogic(aRect);
        auto popIt = pDevice->ScopedPush(PushFlags::FILLCOLOR | PushFlags::LINECOLOR);
        pDevice->SetFillColor(COL_LIGHTRED);
        pDevice->SetLineColor();
        pDevice->DrawRect(aRect);
    }

#if defined(_WIN32) && !USE_HEADLESS_CODE
    // aBuffer was not used there
    pDevice->EnableMapMode(false);
    Bitmap aBmp(pDevice->GetBitmap({ 0, 0 }, { nCanvasWidth, nCanvasHeight }));
    vcl::bitmap::fillWithData(aBuffer.data(), aBmp);
#endif
#endif

#else
    (void) aBuffer;
#endif

    // Inform all views with the same view render state about the paint, so they know if makes sense
    // to invalidate those areas later.
    COKitDocumentImpl* pDocument = static_cast<COKitDocumentImpl*>(pThis);
    int nOrigViewId = doc_getView(pThis);
    // The painted-tile bookkeeping is keyed by the part identifier the boundary names the
    // current part by.
    const OString aPart = currentPartId(pDoc);
    int nMode = pDoc->getEditMode();
    tools::Rectangle aRectangle{Point(nTilePosX, nTilePosY), Size(nTileWidth, nTileHeight)};
    pDocument->updateViewsForPaintedTile(nOrigViewId, aPart, nMode, aRectangle);
}

inline static ITiledRenderable* getDocumentPointer(COKitDocument* pThis)
{
    ITiledRenderable* pDoc = getTiledRenderable(pThis);

    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return nullptr;
    }
    return pDoc;
}

inline static void writeInfoLog(const OString& rPart, const int nMode,
    const int nTileWidth, const int nTileHeight, const int nTilePosX, const int nTilePosY,
    const int nCanvasWidth, const int nCanvasHeight)
{
    SAL_INFO( "kit.tiledrendering", "paintPartTile: painting @ " << rPart << " : " << nMode << " ["
               << nTileWidth << "x" << nTileHeight << "]@("
               << nTilePosX << ", " << nTilePosY << ") to ["
               << nCanvasWidth << "x" << nCanvasHeight << "]px" );
}

inline static int getFirstViewIdAsFallback(COKitDocument* pThis)
{
    // tile painting always needs a SfxViewShell::Current(), but actually
    // it does not really matter which one - all of them should paint the
    // same thing. It's important to get a view for the correct document,
    // though.
    // doc_getViewsCount() returns the count of views for the document in the current view.
    int viewCount = doc_getViewsCount(pThis);

    if (viewCount == 0) return -1;

    const std::vector<int> viewIds = doc_getViewIds(pThis);

    int result = viewIds[0];
    doc_setView(pThis, result);

    SAL_WARN("kit.tiledrendering", "Why is this happening? A call to paint without setting a view?");

    return result;
}

inline static void disableViewCallbacks(COKitDocumentImpl* pDocument, const int viewId)
{
    const auto handlerIt = pDocument->mpCallbackFlushHandlers.find(viewId);
    if (handlerIt != pDocument->mpCallbackFlushHandlers.end())
        handlerIt->second->disableCallbacks();
}

inline static void enableViewCallbacks(COKitDocumentImpl* pDocument, const int viewId)
{
    const auto handlerIt = pDocument->mpCallbackFlushHandlers.find(viewId);
    if (handlerIt != pDocument->mpCallbackFlushHandlers.end())
        handlerIt->second->enableCallbacks();
}

inline static int getAlternativeViewForPaint(COKitDocument* pThis, ITiledRenderable* pDoc, const SfxViewShell* pCurrentViewShell,
    const std::string_view &sCurrentViewRenderState, const int nPartIndex, const int nMode)
{
    // The painted tile belongs to a single document. When several documents
    // live in one process, other documents may have a view sitting on the
    // requested part, so the candidate view must belong to this document.
    const ViewShellDocId aThisDocId(static_cast<COKitDocumentImpl*>(pThis)->mnDocumentId);

    SfxViewShell* pViewShell = SfxViewShell::GetFirst();
    while (pViewShell)
    {
        bool bIsInEdit = pViewShell->GetDrawView() && pViewShell->GetDrawView()->GetTextEditOutliner();

        if (!bIsInEdit && pViewShell != pCurrentViewShell && pViewShell->GetDocId() == aThisDocId)
        {
            if (pViewShell->getPart() == nPartIndex && pViewShell->getEditMode() == nMode)
            {
                OString sNewRenderState = pDoc->getViewRenderState(pViewShell);

                if (sCurrentViewRenderState == sNewRenderState)
                {
                    const int nViewId = pViewShell->GetViewShellId().get();
                    doc_setView(pThis, nViewId);
                    return nViewId;
                }
            }
        }

        pViewShell = SfxViewShell::GetNext(*pViewShell);
    }

    return -1;
}

static void doc_paintPartTile(COKitDocument* pThis,
                              std::span<unsigned char> aBuffer,
                              const OString& rPart,
                              const int nMode,
                              const int nCanvasWidth, const int nCanvasHeight,
                              const int nTilePosX, const int nTilePosY,
                              const int nTileWidth, const int nTileHeight,
                              bool bIsPreview)
{
    static bool bFirst = true;
    if (bFirst)
    {
        bFirst = false;
        SAL_INFO("kit", "doc_paintPartTile: first tile @ " << osl_getGlobalTimer());
    }
    comphelper::ProfileZone aZone("doc_paintPartTile");

    SolarMutexGuard aGuard;
    SetLastExceptionMsg();

    writeInfoLog(rPart, nMode, nTileWidth, nTileHeight, nTilePosX, nTilePosY, nCanvasWidth, nCanvasHeight);

    ITiledRenderable* pDoc = getDocumentPointer(pThis);
    if (!pDoc)
        return;

    // Resolve the requested part identifier to the index the page holds when it paints, so
    // the pixels are of the requested page even if the pages were renumbered after the
    // request was sent; the solar mutex is held for the whole call, so the index stays valid
    // throughout. A part that is gone has nothing to paint, and so does a malformed
    // identifier.
    const int nPartIndex = pDoc->getPartIndex(rPart, nMode);
    if (nPartIndex < 0)
    {
        SAL_INFO("kit", "paintPartTile names the gone part " << rPart);
        return;
    }

    COKitDocumentImpl* pDocument = static_cast<COKitDocumentImpl*>(pThis);

    int nOrigViewId = doc_getView(pThis);

    if (nOrigViewId < 0)
        nOrigViewId = getFirstViewIdAsFallback(pThis);

    if (nOrigViewId == -1)
        return;

    // Data validity checks end here.

    // Disable callbacks while we are painting.
    disableViewCallbacks(pDocument, nOrigViewId);

    try
    {
        // Text documents have a single coordinate system; don't change part.
        int nOrigPart = 0;
        const COKitDocumentType aType = doc_getDocumentType(pThis);
        const bool isText = (aType == COKitDocumentType::TEXT);
        int nOrigEditMode = 0;
        bool bPaintTextEdit = true;
        int nViewId = nOrigViewId;
        SfxViewShell* pCurrentViewShell = SfxViewShell::Current();
        const OString sCurrentViewRenderState = pDoc->getViewRenderState(pCurrentViewShell);

        // When rendering another part's tile we switch the view page, this
        // clears the current selections (marked objects).
        // Remember the selections here and restore it after switching back.
        std::vector<SdrObject*> aSavedMarkedObjects;

        // The grid is a per-view display setting, not a per-page one, so a
        // preview painted through this view would otherwise carry the grid
        // along, even one of the page the view is already editing. Remember
        // it here and hide it for the duration of a preview render.
        bool bGridWasVisible = false;

        // Check if just switching to another view is enough, that has less side-effects.
        // Render state is sometimes empty, don't risk it.
        if ((nPartIndex != pDoc->getPart() || nMode != pDoc->getEditMode()) && !sCurrentViewRenderState.isEmpty())
        {
            nViewId = getAlternativeViewForPaint(pThis, pDoc, pCurrentViewShell, sCurrentViewRenderState, nPartIndex, nMode);

            if (nViewId == -1)
                nViewId = nOrigViewId; // Couldn't find an alternative view.
            // else -> We found an alternative view and already switched to that.
        }

        // Disable callbacks while we are painting - after setting the view
        if (nViewId != nOrigViewId)
            disableViewCallbacks(pDocument, nViewId);
        else
        {
            // If we are here, we couldn't find an alternative view. We need to check the part and mode.
            nOrigEditMode = pDoc->getEditMode();

            if (!isText)
            {
                nOrigPart = pDoc->getPart();

                // A preview reuses this view even when it already sits on the
                // requested part, so hide the grid for the render whether or
                // not the part below actually needs to change.
                if (bIsPreview)
                {
                    if (SdrView* pPreviewView = pCurrentViewShell ? pCurrentViewShell->GetDrawView() : nullptr)
                    {
                        bGridWasVisible = pPreviewView->IsGridVisible();
                        pPreviewView->SetGridVisible(false);
                    }
                }

                if (nPartIndex != nOrigPart || nMode != nOrigEditMode)
                {
                    if (SdrView* pSaveView = pCurrentViewShell ? pCurrentViewShell->GetDrawView() : nullptr)
                    {
                        const SdrMarkList& rMarks = pSaveView->GetMarkedObjectList();
                        for (size_t i = 0; i < rMarks.GetMarkCount(); ++i)
                            aSavedMarkedObjects.push_back(rMarks.GetMark(i)->GetMarkedSdrObj());
                    }
                }
            }

            // The mode comes first: each mode addresses its own page list, so setting it lands the
            // view on a page of the new list, and the part that follows names a page of that same
            // list. The restore below takes the two back in the same order.
            if (nOrigEditMode != nMode)
                KitHelper::setEditMode(nMode, pDoc);

            if (!isText && (nPartIndex != nOrigPart || nMode != nOrigEditMode))
                doc_setPartIndexImpl(pThis, nPartIndex, false);
        }

        if (!isText)
        {
            bPaintTextEdit = (nPartIndex == nOrigPart && nMode == nOrigEditMode);
            pDoc->setPaintTextEdit(bPaintTextEdit);
        }

        doc_paintTile(pThis, aBuffer, nCanvasWidth, nCanvasHeight, nTilePosX, nTilePosY,
                      nTileWidth, nTileHeight);

        if (!isText)
        {
            pDoc->setPaintTextEdit(true);
        }

        if (nViewId == nOrigViewId)
        {
            // We didn't find an alternative view, set the part and mode back to their initial values if needed.
            if (nMode != nOrigEditMode)
                KitHelper::setEditMode(nOrigEditMode, pDoc);

            if (!isText)
            {
                if (nPartIndex != nOrigPart || nMode != nOrigEditMode)
                {
                    doc_setPartIndexImpl(pThis, nOrigPart, false);

                    // Re-apply the selections cleared during the view page switching.
                    if (!aSavedMarkedObjects.empty())
                    {
                        if (SdrView* pRestoreView = pCurrentViewShell ? pCurrentViewShell->GetDrawView() : nullptr)
                        {
                            if (SdrPageView* pPageView = pRestoreView->GetSdrPageView())
                            {
                                for (SdrObject* pObj : aSavedMarkedObjects)
                                {
                                    if (pObj)
                                        pRestoreView->MarkObj(pObj, pPageView);
                                }
                            }
                        }
                    }
                }

                if (bIsPreview)
                {
                    if (SdrView* pRestoreView = pCurrentViewShell ? pCurrentViewShell->GetDrawView() : nullptr)
                        pRestoreView->SetGridVisible(bGridWasVisible);
                }
            }
        }
        else
        {
            // We found an alternative view and used it. Enable its callbacks again and turn back to our original view.
            enableViewCallbacks(pDocument, nViewId);
            doc_setView(pThis, nOrigViewId);
        }
    }
    catch (const std::exception&)
    {
        // Nothing to do but restore the PartTilePainting flag.
    }

    enableViewCallbacks(pDocument, nOrigViewId);

    // Inform all views with the same view render state about the paint, so they know if makes sense
    // to invalidate those areas later.
    tools::Rectangle aRectangle{Point(nTilePosX, nTilePosY), Size(nTileWidth, nTileHeight)};
    pDocument->updateViewsForPaintedTile(nOrigViewId, rPart, nMode, aRectangle);
}

void COKitDocumentImpl::updateViewsForPaintedTile(int nOrigViewId, const OString& rPart, int nMode,
                                                  const tools::Rectangle& rRectangle)
{
    auto it = mpCallbackFlushHandlers.find(nOrigViewId);
    if (it == mpCallbackFlushHandlers.end())
    {
        return;
    }

    // Update info about painted tiles in other views that have the same CanonicalViewId.
    const OString& rViewRenderState = it->second->getViewRenderState();
    for (const auto& rHandler : mpCallbackFlushHandlers)
    {
        if (rHandler.second->getViewRenderState() != rViewRenderState)
        {
            continue;
        }
        rHandler.second->tilePainted(rPart, nMode, rRectangle);
    }
}

COKitTileMode COKitDocumentImpl::getTileMode()
{
    SetLastExceptionMsg();
#if ENABLE_CAIRO_RGBA || defined IOS
    return COKitTileMode::RGBA;
#else
    return COKitTileMode::BGRA;
#endif
}

COKitSize COKitDocumentImpl::getDocumentSize()
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::getDocumentSize");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return {};
    }

    const Size aDocumentSize = pDoc->getDocumentSize();
    return { aDocumentSize.Width(), aDocumentSize.Height() };
}

COKitDataArea COKitDocumentImpl::getDataArea(long nTab)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::getDataArea");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return {};
    }

    const Size aDataArea = pDoc->getDataArea(nTab);
    return { aDataArea.Width(), aDataArea.Height() };
}

void COKitDocumentImpl::initializeForRendering(const char* pArguments)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::initializeForRendering");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (pDoc)
    {
        doc_iniUnoCommands();
        std::vector<beans::PropertyValue> aArgs = jsonToPropertyValuesVector(pArguments);
        OString aSignatureCert;
        OString aSignatureKey;
        for (const auto& rArg : aArgs)
        {
            if (rArg.Name == ".uno:SignatureCert" && rArg.Value.has<OUString>())
            {
                aSignatureCert = rArg.Value.get<OUString>().toUtf8();
            }
            else if (rArg.Name == ".uno:SignatureKey" && rArg.Value.has<OUString>())
            {
                aSignatureKey = rArg.Value.get<OUString>().toUtf8();
            }
            else if (rArg.Name == ".uno:SignatureCa" && rArg.Value.has<OUString>())
            {
                OString aSignatureCa(rArg.Value.get<OUString>().toUtf8());
                KitHelper::addCertificates(aSignatureCa);
            }
        }
        if (!aSignatureCert.isEmpty() && !aSignatureKey.isEmpty())
        {
            if (SfxViewShell* pViewShell = SfxViewShell::Current())
            {
                svl::crypto::CertificateOrName aCertificateOrName;
                aCertificateOrName.m_xCertificate = KitHelper::getSigningCertificate(aSignatureCert, aSignatureKey);
                pViewShell->SetSigningCertificate(aCertificateOrName);
            }
        }

        pDoc->initializeForTiledRendering(comphelper::containerToSequence(aArgs));
    }
}

void COKitDocumentImpl::registerCallback(COKitCallback pCallback, void* pData)
{
    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    const int nView = KitHelper::getViewId(mnDocumentId);
    SfxViewShell* pViewShell = KitHelper::getViewOfId(nView);
    if (!pViewShell)
        return;
    assert(nView == pViewShell->GetViewShellId().get() && "otherwise we couldn't have found it");

    const size_t nId = nView;
    if (pCallback != nullptr)
    {
        for (auto& pair : mpCallbackFlushHandlers)
        {
            if (pair.first == nId)
                continue;

            pair.second->addViewStates(nView);
        }
    }
    else
    {
        for (auto& pair : mpCallbackFlushHandlers)
        {
            if (pair.first == nId)
                continue;

            pair.second->removeViewStates(nView);
        }

        auto* viewShellCallback = pViewShell->getCOKitViewCallback();
        for (auto* pShell = SfxViewShell::GetFirst(); pShell != nullptr;
             pShell = SfxViewShell::GetNext(*pShell))
        {
            if (pShell->getCOKitViewCallback() == viewShellCallback)
            {
                pShell->setCOKitViewCallback(nullptr);
            }
        }

        const auto it = mpCallbackFlushHandlers.find(nView);
        if (it != mpCallbackFlushHandlers.end())
        {
            const auto& pHandler = it->second;

            // The view is going, so add the area it painted to what the document holds.
            // Add rather than replace. An EMPTY invalidation clears a view's area, so
            // this one can hold less than the document already has.
            auto& rTarget = maPaintedAreaByRenderState[pHandler->getViewRenderState()];
            for (const auto& [rPartId, rAreaByPartMode] : pHandler->getPaintedTiles())
            {
                for (const auto& [nPartMode, rArea] : rAreaByPartMode)
                    rTarget[rPartId][nPartMode].Union(rArea);
            }

            pHandler->setViewId(-1);
            mpCallbackFlushHandlers.erase(it);
        }

        // With the last such reader gone there is nothing to broadcast for.
        const bool bAnyDrawsFromModel = std::any_of(
            mpCallbackFlushHandlers.begin(), mpCallbackFlushHandlers.end(),
            [](const auto& rEntry) { return rEntry.second && rEntry.second->isVectorRendering(); });
        if (!bAnyDrawsFromModel)
        {
            if (ITiledRenderable* pDoc = getTiledRenderable(this))
                pDoc->setDrawnFromModel(false);
        }
        return;
    }

    std::shared_ptr<CallbackFlushHandler> pOldCallbackFlushHandler;
    if (auto it = mpCallbackFlushHandlers.find(nView); it != mpCallbackFlushHandlers.end())
        pOldCallbackFlushHandler = it->second;

    auto pCallbackFlushHandler = std::make_shared<CallbackFlushHandler>(this, pCallback, pData);
    mpCallbackFlushHandlers[nView] = pCallbackFlushHandler;

    if (pOldCallbackFlushHandler)
    {
        CoKitCallbackInterface* pNewCallback = pCallback ? pCallbackFlushHandler.get() : nullptr;
        for (SfxViewShell* pOther = SfxViewShell::GetFirst(false); pOther;
             pOther = SfxViewShell::GetNext(*pOther, false))
        {
            if (pOther != pViewShell
                && pOther->getCOKitViewCallback() == pOldCallbackFlushHandler.get())
                pOther->setCOKitViewCallback(pNewCallback);
        }
    }

    if (pCallback != nullptr)
    {
        for (const auto& pair : mpCallbackFlushHandlers)
        {
            if (pair.first == nId)
                continue;

            mpCallbackFlushHandlers[nView]->addViewStates(pair.first);
        }

        mpCallbackFlushHandlers[nView]->setViewId(nView);
        pViewShell->setCOKitViewCallback(mpCallbackFlushHandlers[nView].get());

        // The context broadcast that fires while the document's starting cursor
        // position is set up runs before this callback exists, so a document whose
        // cursor starts inside a context-specific area (a table, for example) never
        // reaches this view until the user leaves and re-enters that area. Resend it
        // now that a callback is here to receive it, but only for a shell more specific
        // than the view's own base shell: the base shell's own starting context needs
        // no resend, and resending it anyway was found to race with the view's other
        // startup notifications and leave the notebookbar stuck without its styles.
        if (SfxDispatcher* pDispatcher = pViewShell->GetViewFrame().GetDispatcher())
        {
            SfxShell* pShell = pDispatcher->GetShell(0);
            if (pShell && pShell != static_cast<SfxShell*>(pViewShell))
                pShell->BroadcastContextForActivation(/*bIsActivated=*/true);
        }

        if (!maFontsMissing.empty())
        {
            tools::JsonWriter aJson;
            {
                auto aFonts = aJson.startArray("fontsmissing");
                for (const auto& rFont : maFontsMissing)
                    aJson.putSimpleValue(rFont);
            }
            pCallback(COKitCallbackType::FONTS_MISSING, aJson.finishAndGetAsOString().getStr(),
                      pData);
            maFontsMissing.clear();
        }

        // Try to take info about already painted tiles from another view that has the same
        // CanonicalViewId.
        const OString& rViewRenderState = pCallbackFlushHandler->getViewRenderState();
        bool bFoundLiveView = false;
        for (const auto& rHandler : mpCallbackFlushHandlers)
        {
            if (rHandler.second->getViewRenderState() == rViewRenderState && rHandler.first != nId)
            {
                pCallbackFlushHandler->setPaintedTiles(rHandler.second->getPaintedTiles());
                bFoundLiveView = true;
                break;
            }
        }

        // No live view to copy from, so this document was loaded with none. Take
        // what it kept instead. A view with no painted area gets no invalidations
        // at all, not even for its own edits.
        if (!bFoundLiveView)
        {
            const auto it = maPaintedAreaByRenderState.find(rViewRenderState);
            if (it != maPaintedAreaByRenderState.end())
                pCallbackFlushHandler->setPaintedTiles(it->second);
        }
    }
}

/// Returns the JSON representation of all the comments in the document
static std::string getPostIts(COKitDocument* pThis)
{
    SetLastExceptionMsg();
    ITiledRenderable* pDoc = getTiledRenderable(pThis);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return {};
    }
    tools::JsonWriter aJsonWriter;
    pDoc->getPostIts(aJsonWriter);
    return aJsonWriter.finishAndGetAsStdString();
}

/// Returns the JSON representation of the positions of all the comments in the document
static std::string getPostItsPos(COKitDocument* pThis)
{
    SetLastExceptionMsg();
    ITiledRenderable* pDoc = getTiledRenderable(pThis);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return {};
    }
    tools::JsonWriter aJsonWriter;
    pDoc->getPostItsPos(aJsonWriter);
    return aJsonWriter.finishAndGetAsStdString();
}

static std::string getRulerState(COKitDocument* pThis)
{
    SetLastExceptionMsg();
    ITiledRenderable* pDoc = getTiledRenderable(pThis);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return {};
    }
    tools::JsonWriter aJsonWriter;
    pDoc->getRulerState(aJsonWriter);
    return aJsonWriter.finishAndGetAsStdString();
}

static std::string getAllPartSize(COKitDocument* pThis)
{
    SetLastExceptionMsg();
    ITiledRenderable* pDoc = getTiledRenderable(pThis);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return {};
    }
    tools::JsonWriter aJsonWriter;
    pDoc->getAllPartSize(aJsonWriter);
    return aJsonWriter.finishAndGetAsStdString();
}

void COKitDocumentImpl::postKeyEvent(COKitKeyEventType eType, int nCharCode, int nKeyCode)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::postKeyEvent");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return;
    }

    try
    {
        pDoc->postKeyEvent(eType, nCharCode, nKeyCode);
    }
    catch (const cpo::uno::Exception& exception)
    {
        SetLastExceptionMsg(exception.Message);
        SAL_INFO("kit", "Failed to postKeyEvent " << exception.Message);
    }
}

void COKitDocumentImpl::setBlockedCommandList(int nViewId, const char* blockedCommandList)
{
    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    KitHelper::setBlockedCommandList(nViewId, blockedCommandList);
}

/// The container view of rViewShell when it is an inplace active spreadsheet or formula, otherwise
/// rViewShell itself.
static const SfxViewShell& lcl_getContainerViewShell(const SfxViewShell& rViewShell)
{
    if (const SfxViewShell* pContainer = KitCalcHelper::FindContainerViewShell(rViewShell))
        return *pContainer;
    if (const SfxViewShell* pContainer = KitStarMathHelper::FindContainerViewShell(&rViewShell))
        return *pContainer;
    return rViewShell;
}

/// Whether rWindow belongs to pViewShell. A window that belongs to the application belongs to every
/// view.
static bool lcl_isKitWindowOfView(vcl::Window& rWindow, const SfxViewShell* pViewShell)
{
    VclPtr<vcl::Window> pNotifierWindow = rWindow.GetParentWithKitNotifier();
    if (!pNotifierWindow)
        return false;
    const vcl::ICOKitNotifier* pNotifier = pNotifierWindow->GetKitNotifier();
    if (pNotifier == GetpApp())
        return true;
    if (!pViewShell)
        return false;
    if (pNotifier == pViewShell)
        return true;
    const SfxViewShell* pOwnerViewShell = dynamic_cast<const SfxViewShell*>(pNotifier);
    return pOwnerViewShell
           && &lcl_getContainerViewShell(*pOwnerViewShell)
                  == &lcl_getContainerViewShell(*pViewShell);
}

static VclPtr<vcl::Window> lcl_findKitWindowOfCurrentView(vcl::KitWindowId nKitWindowId)
{
    VclPtr<vcl::Window> pWindow = vcl::Window::FindKitWindow(nKitWindowId);
    if (pWindow && !lcl_isKitWindowOfView(*pWindow, SfxViewShell::Current()))
        return nullptr;
    return pWindow;
}

void COKitDocumentImpl::postWindowExtTextInputEvent(unsigned nWindowId,
                                                    COKitExtTextInputType eType, const char* pText)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::postWindowExtTextInputEvent");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    VclPtr<vcl::Window> pWindow;
    if (nWindowId == 0)
    {
        ITiledRenderable* pDoc = getTiledRenderable(this);
        if (!pDoc)
        {
            SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
            return;
        }
        pWindow = pDoc->getDocWindow();
    }
    else
    {
        pWindow = lcl_findKitWindowOfCurrentView(nWindowId);
    }

    if (!pWindow)
    {
        SetLastExceptionMsg("No window found for window id: " + OUString::number(nWindowId));
        return;
    }

    KitHelper::postExtTextEventAsync(pWindow, eType,
                                     OUString::fromUtf8(std::string_view(pText, strlen(pText))));
}

void COKitDocumentImpl::removeTextContext(unsigned nKitWindowId, int nCharBefore, int nCharAfter)
{
    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();

    if (SfxViewShell::IsCurrentKitViewReadOnly())
        return;

    VclPtr<vcl::Window> pWindow;
    if (nKitWindowId == 0)
    {
        ITiledRenderable* pDoc = getTiledRenderable(this);
        if (!pDoc)
        {
            SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
            return;
        }
        pWindow = pDoc->getDocWindow();
    }
    else
    {
        pWindow = lcl_findKitWindowOfCurrentView(nKitWindowId);
    }

    if (!pWindow)
    {
        SetLastExceptionMsg("No window found for window id: " + OUString::number(nKitWindowId));
        return;
    }

    // Annoyingly - backspace and delete are handled in the apps via an accelerator
    // which are PostMessage'd by SfxViewShell::ExecKey_Impl so to stay in the same
    // order we do this synchronously here, unless we're in a dialog.
    // A spreadsheet active in place edits its cells in its own view.
    KitCalcHelper::ViewGuard aViewGuard(nKitWindowId == 0 ? pWindow.get() : nullptr);
    if (nCharBefore > 0)
    {
        // backspace
        if (nKitWindowId == 0)
        {
            KeyEvent aEvt(8, KEY_BACKSPACE);
            for (int i = 0; i < nCharBefore; ++i)
                pWindow->KeyInput(aEvt);
        }
        else
            KitHelper::postKeyEventAsync(pWindow, COKitKeyEventType::DOWN, 8, KEY_BACKSPACE, nCharBefore - 1);
    }

    if (nCharAfter > 0)
    {
        // delete (forward)
        if (nKitWindowId == 0)
        {
            KeyEvent aEvt(46, KEY_DELETE);
            for (int i = 0; i < nCharAfter; ++i)
                pWindow->KeyInput(aEvt);
        }
        else
            KitHelper::postKeyEventAsync(pWindow, COKitKeyEventType::DOWN, 46, KEY_DELETE, nCharAfter - 1);
    }
}

void COKitDocumentImpl::postWindowKeyEvent(unsigned nKitWindowId, COKitKeyEventType eType,
                                           int nCharCode, int nKeyCode)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::postWindowKeyEvent");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    VclPtr<Window> pWindow = lcl_findKitWindowOfCurrentView(nKitWindowId);
    if (!pWindow)
    {
        SetLastExceptionMsg(u"Document doesn't support dialog rendering, or window not found."_ustr);
        return;
    }

    KeyEvent aEvent(nCharCode, nKeyCode, 0);

    switch (eType)
    {
        case COKitKeyEventType::DOWN:
            Application::PostKeyEvent(VclEventId::WindowKeyInput, pWindow, &aEvent);
            break;
        case COKitKeyEventType::UP:
            Application::PostKeyEvent(VclEventId::WindowKeyUp, pWindow, &aEvent);
            break;
        default:
            assert(false);
            break;
    }
}

// To be an exportable selection, there must be something selected and that
// selection can't be "ScCellObj" which doesn't can't provide a svg.
//
// Typically a problem arises when double clicking a shape in calc. The 1st
// click selects the shape, triggering generation of a preview, but the second
// shape enters into edit mode before doc_renderShapeSelection has a chance to
// fire, at which point the shape is no longer selected. Rather than generate
// an error just return a 0 length result if there is no shape selected, so we
// continue to generate an error if a shape is selected, but could not provide
// an svg.
static bool doc_hasShapeSelection(const cpo::uno::Reference<css::lang::XComponent>& rComponent)
{
    uno::Reference<frame::XModel> xModel(rComponent, uno::UNO_QUERY);
    if (!xModel.is())
        return false;

    uno::Reference<frame::XController> xController(xModel->getCurrentController());
    if (!xController.is())
        return false;

    uno::Reference<view::XSelectionSupplier> xSelectionSupplier(xController, uno::UNO_QUERY);
    if (!xSelectionSupplier.is())
        return false;

    Any selection = xSelectionSupplier->getSelection();
    uno::Reference<lang::XServiceInfo> xSelection;
    selection >>= xSelection;

    return xSelection && xSelection->getImplementationName() != "ScCellObj";
}

std::vector<char> COKitDocumentImpl::renderShapeSelection()
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::renderShapeSelection");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    // In Calc and Impress, double-clicking a shape leaves the shape in edit
    // mode while the parent doc's selection becomes invalid (Calc selects
    // the cell, Impress drops the shape selection).  Bail out to avoid
    // rendering during that transition.  Writer's chart wizard differs: it
    // inserts the chart and enters edit mode immediately, but the chart
    // frame remains selected at the Writer level as a TextEmbeddedObject,
    // and writer_svg_Export's embedded-object path can render the
    // replacement graphic even while the chart is still in edit mode.
    if (doc_getDocumentType(this) != COKitDocumentType::TEXT)
    {
        KitChartHelper aChartHelper(SfxViewShell::Current());
        if (aChartHelper.GetWindow())
            return {};
    }

    try
    {

        if (!doc_hasShapeSelection(mxComponent))
            return {};

        uno::Reference<frame::XStorable> xStorable(mxComponent, uno::UNO_QUERY_THROW);

        SvMemoryStream aOutStream;
        uno::Reference<io::XOutputStream> xOut = new utl::OOutputStreamWrapper(aOutStream);

        comphelper::SequenceAsHashMap aMediaDescriptor;
        switch (doc_getDocumentType(this))
        {
            case COKitDocumentType::PRESENTATION:
                aMediaDescriptor[u"FilterName"_ustr] <<= u"impress_svg_Export"_ustr;
                break;
            case COKitDocumentType::DRAWING:
                aMediaDescriptor[u"FilterName"_ustr] <<= u"draw_svg_Export"_ustr;
                break;
            case COKitDocumentType::TEXT:
                aMediaDescriptor[u"FilterName"_ustr] <<= u"writer_svg_Export"_ustr;
                break;
            case COKitDocumentType::SPREADSHEET:
                aMediaDescriptor[u"FilterName"_ustr] <<= u"calc_svg_Export"_ustr;
                break;
            default:
                SAL_WARN("kit", "Failed to render shape selection: Document type is not supported");
        }
        aMediaDescriptor[u"SelectionOnly"_ustr] <<= true;
        aMediaDescriptor[u"OutputStream"_ustr] <<= xOut;
        aMediaDescriptor[u"IsPreview"_ustr] <<= true; // will down-scale graphics

        // Pin the shared draw outliner's background to the requesting
        // view's DOCCOLOR so automatic font colors resolve against the
        // user's per-view theme.  Otherwise multi-user dark/light setups
        // produce inverse-mode auto color text in the SVG drag preview.
        SdrOutliner* pPinnedOutliner = nullptr;
        Color aSavedOutlinerBg(COL_AUTO);
        if (SfxViewShell* pViewShell = SfxViewShell::Current())
        {
            if (SdrView* pDrawView = pViewShell->GetDrawView())
            {
                pPinnedOutliner = &pDrawView->GetModel().GetDrawOutliner();
                aSavedOutlinerBg = pPinnedOutliner->GetBackgroundColor();
                pPinnedOutliner->SetBackgroundColor(
                    pViewShell->GetColorConfigColor(svtools::DOCCOLOR));
            }
        }
        comphelper::ScopeGuard aRestoreOutlinerBg([&]() {
            if (pPinnedOutliner)
                pPinnedOutliner->SetBackgroundColor(aSavedOutlinerBg);
        });

        xStorable->storeToURL(u"private:stream"_ustr, aMediaDescriptor.getAsConstPropertyValueList());

        const size_t nOutputSize = aOutStream.GetEndOfData();
        const char* pSrc = static_cast<const char*>(aOutStream.GetData());
        return std::vector<char>(pSrc, pSrc + nOutputSize);
    }
    catch (const cpo::uno::Exception& exception)
    {
        cpo::uno::Any exAny( cppu::getCaughtException() );
        SetLastExceptionMsg(exception.Message);
        SAL_WARN("kit", "Failed to render shape selection: " << exceptionToString(exAny));
    }

    return {};
}

namespace {

/** Class to react on finishing of a dispatched command.

    This will call a KIT_COMMAND_FINISHED callback when postUnoCommand was
    called with the parameter requesting the notification.

    @see COKitCallbackType::COKitCallbackType::UNO_COMMAND_RESULT.
*/
class DispatchResultListener : public cppu::WeakImplHelper<css::frame::XDispatchResultListener>
{
    const OString maCommand; ///< Command for which this is the result.
    const std::shared_ptr<CallbackFlushHandler> mpCallback; ///< Callback to call.
    const std::chrono::steady_clock::time_point mSaveTime; //< The time we started saving.
    const bool mbWasModified; //< Whether or not the document was modified before saving.
    const cpo::uno::Reference<css::lang::XComponent> mxComponent; //< The document the command ran on.
    bool mbFinished = false; //< Whether the result was given.

public:
    DispatchResultListener(const char* pCommand, std::shared_ptr<CallbackFlushHandler> pCallback,
                           bool bWasModified, cpo::uno::Reference<css::lang::XComponent> xComponent)
        : maCommand(pCommand)
        , mpCallback(std::move(pCallback))
        , mSaveTime(std::chrono::steady_clock::now())
        , mbWasModified(bWasModified)
        , mxComponent(std::move(xComponent))
    {
        assert(mpCallback);
    }

    /// Whether dispatchFinished() was called.
    bool hasFinished() const { return mbFinished; }

    virtual void dispatchFinished(const css::frame::DispatchResultEvent& rEvent) override
    {
        mbFinished = true;
        tools::JsonWriter aJson;
        aJson.put("commandName", maCommand);

        if (rEvent.State != frame::DispatchResultState::DONTKNOW)
        {
            bool bSuccess = (rEvent.State == frame::DispatchResultState::SUCCESS);
            aJson.put("success", bSuccess);
        }

        // A failed save comes back with a void result, so the reason the store gave would be lost.
        // The store recorded its reason on the document shell as it failed, so carry that as the
        // result instead.
        OUString aStoreError;
        if (SfxObjectShell* pShell = SfxObjectShell::GetShellFromComponent(mxComponent))
            aStoreError = pShell->GetLastStoreErrorMessage();
        if (maCommand == ".uno:Save" && rEvent.State == frame::DispatchResultState::FAILURE
            && !rEvent.Result.hasValue() && !aStoreError.isEmpty())
        {
            auto resultNode = aJson.startNode("result");
            aJson.put("type", "string");
            aJson.put("value", aStoreError);
        }
        else
            unoAnyToJson(aJson, "result", rEvent.Result);
        aJson.put("wasModified", mbWasModified);
        aJson.put("startUnixTimeMics",
                  std::chrono::time_point_cast<std::chrono::microseconds>(mSaveTime)
                      .time_since_epoch()
                      .count());
        aJson.put("saveDurationMics", std::chrono::duration_cast<std::chrono::microseconds>(
                                          std::chrono::steady_clock::now() - mSaveTime)
                                          .count());
        mpCallback->queue(COKitCallbackType::UNO_COMMAND_RESULT, aJson.finishAndGetAsOString());
    }

    virtual void disposing(const css::lang::EventObject&) override {}
};

} // anonymous namespace


/// pViewShell is the view of the client that sends the event, or null for a client with no view.
static void lcl_sendDialogEvent(unsigned long long int nWindowId, const char* pArguments,
                                const SfxViewShell* pViewShell)
{
    SolarMutexGuard aGuard;

    const StringMap aMap(jsdialog::jsonToStringMap(pArguments));
    auto aIdIter = aMap.find(u"id"_ustr);

    if (aIdIter == aMap.end() || aIdIter->second.isEmpty())
    {
        SAL_WARN("kit", "sendDialogEvent: no widget id set");
        assert(false);
        return;
    }

    const sal_uInt64 nCurrentShellId = reinterpret_cast<sal_uInt64>(pViewShell);

    try
    {
        const OUString sControlId = aIdIter->second;
        OUString sWindowId = OUString::number(nWindowId);
        const OUString sCurrentShellId = OUString::number(nCurrentShellId);

        // special values for window id
        if (nWindowId == static_cast<unsigned long long int>(-1))
            sWindowId = sCurrentShellId + "sidebar";
        if (nWindowId == static_cast<unsigned long long int>(-2))
            sWindowId = sCurrentShellId + "notebookbar";
        if (nWindowId == static_cast<unsigned long long int>(-3))
            sWindowId = sCurrentShellId + "formulabar";
        if (nWindowId == static_cast<unsigned long long int>(-4))
            sWindowId = sCurrentShellId + "addressinputfield";
        if (nWindowId == static_cast<unsigned long long int>(-5))
            sWindowId = sCurrentShellId + "quickfind";
        if (nWindowId == static_cast<unsigned long long int>(-6))
            sWindowId = sCurrentShellId + "notespanel";

        VclPtr<vcl::Window> pWindow = vcl::Window::FindKitWindow(nWindowId);
        if (pWindow && !lcl_isKitWindowOfView(*pWindow, pViewShell))
        {
            SAL_WARN("kit", "sendDialogEvent: window " << nWindowId << " is not of this view");
            return;
        }

        // dialogs send own id but notebookbar and sidebar controls are remembered by SfxViewShell id
        if (jsdialog::ExecuteAction(sWindowId, sControlId, aMap))
            return;

        // Menus are keyed by the view's notifier, a different pointer from the SfxViewShell one.
        const sal_uInt64 nCurrentNotifierId = reinterpret_cast<sal_uInt64>(
            static_cast<const vcl::ICOKitNotifier*>(SfxViewShell::Current()));
        if (jsdialog::ExecuteAction(OUString::number(nCurrentNotifierId) + "menu", sControlId, aMap))
            return;

        if (jsdialog::ExecuteAction(sCurrentShellId + "sidebar", sControlId, aMap))
            return;
        if (jsdialog::ExecuteAction(sCurrentShellId + "navigator", sControlId, aMap))
            return;
        if (jsdialog::ExecuteAction(sCurrentShellId + "quickfind", sControlId, aMap))
            return;
        if (jsdialog::ExecuteAction(sCurrentShellId + "notebookbar", sControlId, aMap))
            return;
        if (jsdialog::ExecuteAction(sCurrentShellId + "formulabar", sControlId, aMap))
            return;
        if (jsdialog::ExecuteAction(sCurrentShellId + "addressinputfield", sControlId, aMap))
            return;
        if (jsdialog::ExecuteAction(sCurrentShellId + "notespanel", sControlId, aMap))
            return;
        // this is needed for dialogs shown before document is loaded: MacroWarning dialog, etc...
        // these dialogs are created with WindowId "0"
        if (!pViewShell && jsdialog::ExecuteAction(u"0"_ustr, sControlId, aMap))
            return;

        SAL_WARN(
            "kit",
            "sendDialogEvent: no widget for id '" << sControlId << "' on shell "
                << sCurrentShellId << " or window " << sWindowId);
    }
    catch (std::out_of_range& e)
    {
        SAL_WARN("kit", "jsdialog::ExecuteAction syntax error - field not found in '" << e.what() << "'");
        assert(false);
    }
    catch (...) {}

}


void COKitDocumentImpl::sendDialogEvent(unsigned long long int nWindowId, const char* pArguments)
{
    auto const scope = createRemoteDocumentScope();
    lcl_sendDialogEvent(nWindowId, pArguments, SfxViewShell::Current());
}

void COKitImpl::sendDialogEvent(unsigned long long int nWindowId, const char* pArguments)
{
    lcl_sendDialogEvent(nWindowId, pArguments, nullptr);
}

static void reInitDictionaryList()
{
    uno::Reference<css::linguistic2::XSearchableDictionaryList> xDicList
        = LinguMgr::GetDictionaryList();
    if (xDicList.is())
    {
        uno::Reference<lang::XInitialization> xReInitDictionaryList(xDicList, uno::UNO_QUERY_THROW);
        xReInitDictionaryList->initialize({});
    }
};

/// Whether the OrganizationPaths of a named path already hold a directory.
static bool organizationPathHolds(const OUString& rPathName, std::u16string_view rDirectoryUrl)
{
    try
    {
        const cpo::uno::Reference<css::container::XHierarchicalNameAccess> xPaths(
            css::configuration::theDefaultProvider::get(comphelper::getProcessComponentContext())
                ->createInstanceWithArguments(
                    u"com.sun.star.configuration.ConfigurationAccess"_ustr,
                    { cpo::uno::Any(css::beans::NamedValue(
                        u"nodepath"_ustr, cpo::uno::Any(u"/org.openoffice.Office.Paths/Paths"_ustr))) }),
            cpo::uno::UNO_QUERY_THROW);

        const cpo::uno::Reference<css::beans::XPropertySet> xPath(xPaths->getByHierarchicalName(rPathName),
                                                                 cpo::uno::UNO_QUERY_THROW);
        cpo::uno::Sequence<OUString> aPaths;
        xPath->getPropertyValue(u"OrganizationPaths"_ustr) >>= aPaths;
        return std::find(aPaths.begin(), aPaths.end(), rDirectoryUrl) != aPaths.end();
    }
    catch (const cpo::uno::Exception&)
    {
        TOOLS_WARN_EXCEPTION("kit", "Failed to read back the " << rPathName << " path");
        return false;
    }
}

/// Adds one directory to the OrganizationPaths of a named path of org.openoffice.Office.Paths.
/// The shared extension layer holds the entry, so it ranks above the shipped defaults and below
/// the settings of the individual user.
static void addOrganizationPath(const OUString& rPathName, const OUString& rDirectoryUrl)
{
    OUString aXcuUrl;
    oslFileHandle aHandle = nullptr;
    if (osl::FileBase::createTempFile(nullptr, &aHandle, &aXcuUrl) != osl::FileBase::E_None)
    {
        SAL_WARN("kit", "Failed to create a file for the " << rPathName << " path entry");
        return;
    }

    const OUString aContent
        = OUString::Concat(R"(<?xml version="1.0" encoding="UTF-8"?>)"
                           R"(<oor:component-data xmlns:oor="http://openoffice.org/2001/registry")"
                           R"( oor:name="Paths" oor:package="org.openoffice.Office">)"
                           R"(<node oor:name="Paths"><node oor:name=")")
          + comphelper::string::encodeForXml(rPathName)
          + R"(" oor:op="fuse"><prop oor:name="OrganizationPaths")"
            R"( oor:type="oor:string-list"><value>)"
          + comphelper::string::encodeForXml(rDirectoryUrl)
          + R"(</value></prop></node></node></oor:component-data>)";

    const OString aXcu = OUStringToOString(aContent, RTL_TEXTENCODING_UTF8);

    sal_uInt64 nWritten = 0;
    const bool bWritten
        = osl_writeFile(aHandle, aXcu.getStr(), aXcu.getLength(), &nWritten) == osl_File_E_None
          && nWritten == static_cast<sal_uInt64>(aXcu.getLength());
    osl_closeFile(aHandle);

    if (!bWritten)
    {
        SAL_WARN("kit", "Failed to write the " << rPathName << " path entry to " << aXcuUrl);
        osl::File::remove(aXcuUrl);
        return;
    }

    // The file stays for the life of the process. The configuration holds the layer under the
    // URL it was read from.
    try
    {
        css::configuration::Update::get(comphelper::getProcessComponentContext())
            ->insertExtensionXcuFile(aXcuUrl);
    }
    catch (const cpo::uno::Exception&)
    {
        TOOLS_WARN_EXCEPTION("kit", "Failed to add " << rDirectoryUrl << " to the " << rPathName
                                                    << " path");
        return;
    }

    // Read it back rather than trust the write. The layer this goes into is named in the
    // environment, so a change there takes the entry away without any error: the insert
    // above reports a layer that was never declared, but a layer that is declared in the
    // wrong place simply loses to the shipped defaults.
    if (!organizationPathHolds(rPathName, rDirectoryUrl))
    {
        SAL_WARN("kit", "The " << rPathName << " path did not take " << rDirectoryUrl
                               << ": the shared configuration layer is missing from "
                                  "CONFIGURATION_LAYERS or ranks below the defaults");
        return;
    }

    SAL_INFO("kit", "Added " << rDirectoryUrl << " to the " << rPathName << " path");
}

/// Creates the second folder if needed, and copies into it each dictionary file of the first one
/// that it does not have yet. False when that fails. Nothing is copied when the first folder does
/// not exist.
static bool copyDictionaryFiles(const OUString& rFromUrl, const OUString& rToUrl)
{
    const osl::FileBase::RC eCreated = osl::Directory::createPath(rToUrl);
    if (eCreated != osl::FileBase::E_None && eCreated != osl::FileBase::E_EXIST)
        return false;
    osl::Directory aFrom(rFromUrl);
    if (aFrom.open() != osl::FileBase::E_None)
        return true;

    osl::DirectoryItem aItem;
    while (aFrom.getNextItem(aItem) == osl::FileBase::E_None)
    {
        osl::FileStatus aStatus(osl_FileStatus_Mask_Type | osl_FileStatus_Mask_FileName
                                | osl_FileStatus_Mask_FileURL);
        if (aItem.getFileStatus(aStatus) != osl::FileBase::E_None || !aStatus.isRegular()
            || !aStatus.getFileName().endsWithIgnoreAsciiCase(".dic"))
            continue;
        const OUString aTargetUrl = rToUrl + "/" + aStatus.getFileName();
        if (comphelper::DirectoryHelper::fileExists(aTargetUrl))
            continue;
        if (osl::File::copy(aStatus.getFileURL(), aTargetUrl) != osl::FileBase::E_None)
            return false;
    }
    return true;
}

/// Makes a folder the one that the user's own dictionaries are kept in, where a new word goes. When
/// the folder takes over from another one, it gets a copy of each dictionary there that it does not
/// have yet, which keeps the words the user added before.
static void setUserDictionaryFolder(const OUString& rFolderUrl)
{
    // The URL is written the way the file system functions write it, as are the URLs of the
    // dictionaries found in the folder.
    OUString aSystemPath;
    OUString aFolderUrl;
    if (osl::FileBase::getSystemPathFromFileURL(rFolderUrl, aSystemPath) != osl::FileBase::E_None
        || osl::FileBase::getFileURLFromSystemPath(aSystemPath, aFolderUrl)
               != osl::FileBase::E_None)
    {
        SAL_WARN("kit", "Not a folder URL: " << rFolderUrl);
        return;
    }
    if (aFolderUrl.endsWith("/"))
        aFolderUrl = aFolderUrl.copy(0, aFolderUrl.getLength() - 1);

    try
    {
        const cpo::uno::Reference<css::util::XPathSettings> xPathSettings
            = css::util::thePathSettings::get(comphelper::getProcessComponentContext());
        OUString aWritePath;
        xPathSettings->getPropertyValue(u"Dictionary_writable"_ustr) >>= aWritePath;
        if (aWritePath == aFolderUrl)
            return;

        if (!copyDictionaryFiles(aWritePath, aFolderUrl))
        {
            SAL_WARN("kit", "Could not copy the dictionaries of " << aWritePath << " to "
                                                                  << aFolderUrl);
            return;
        }

        xPathSettings->setPropertyValue(u"Dictionary_writable"_ustr, cpo::uno::Any(aFolderUrl));
    }
    catch (const cpo::uno::Exception&)
    {
        TOOLS_WARN_EXCEPTION("kit", "Failed to make " << aFolderUrl << " the dictionary folder");
        return;
    }

    SAL_INFO("kit", "The user's dictionaries are in " << aFolderUrl);
    reInitDictionaryList();
}

/// Registers the preset groups of one configuration as organization paths. The directory is the
/// one the presets are readable at now, which is not always where they are staged.
static void addSharedPresetPaths(std::u16string_view rPresetsUrl)
{
    // Not every group is a configured path: the ones whose consumers dir-scan the group
    // themselves (SPIF security-label policies) need the root, so record it.
    comphelper::COKit::setSharedPresetsDir(OUString(rPresetsUrl));

    addOrganizationPath(u"AutoText"_ustr, OUString::Concat(rPresetsUrl) + "/autotext");
    addOrganizationPath(u"Dictionary"_ustr, OUString::Concat(rPresetsUrl) + "/wordbook");
    // The templates sit in a group subdirectory of this directory, so this is the root.
    addOrganizationPath(u"Template"_ustr, OUString::Concat(rPresetsUrl) + "/template");
    addOrganizationPath(u"DocumentTheme"_ustr, OUString::Concat(rPresetsUrl) + "/themes");

    // The dictionary list is a scan of the Dictionary path, so it has to be taken again now
    // that the path has one more root.
    reInitDictionaryList();
}

static void updateConfig(const OUString& rConfigPath)
{
    osl::Directory aScanRootDir(rConfigPath);
    if (aScanRootDir.open() != osl::Directory::E_None)
    {
        SAL_WARN("kit", "Failed to open config URL: " << rConfigPath);
        return;
    }
    bool bReadDictionaries = false;
    osl::DirectoryItem item;
    while (aScanRootDir.getNextItem(item) == ::osl::File::E_None)
    {
        osl::FileStatus stat(osl_FileStatus_Mask_FileName | osl_FileStatus_Mask_FileURL);
        if (item.getFileStatus(stat) != osl::FileBase::E_None)
        {
            SAL_WARN("kit", "Failed to get directory item info");
            continue;
        }

        OUString sFileName = stat.getFileName();
        if (sFileName == "xcu")
        {
            osl::Directory aXCURootDir(stat.getFileURL());
            if (aXCURootDir.open() != osl::Directory::E_None)
            {
                SAL_WARN("kit", "Failed to open XCU URL: " << stat.getFileURL());
                continue;
            }

            auto xUpdate(css::configuration::Update::get(comphelper::getProcessComponentContext()));

            // registrymodifications.xcu is what the engine wrote out of its own
            // configuration, so it also carries a copy of what the other files
            // set. Apply it first, so that a file the settings dialog wrote later
            // wins over that copy; the rest go in name order.
            std::vector<std::pair<OUString, OUString>> aXcuFiles;
            osl::DirectoryItem xcu;
            while (aXCURootDir.getNextItem(xcu) == ::osl::File::E_None)
            {
                osl::FileStatus xcustat(osl_FileStatus_Mask_FileName | osl_FileStatus_Mask_FileURL);
                if (xcu.getFileStatus(xcustat) != osl::FileBase::E_None)
                {
                    SAL_WARN("kit", "Failed to get xcu item info");
                    continue;
                }
                aXcuFiles.emplace_back(xcustat.getFileName(), xcustat.getFileURL());
            }
            std::sort(aXcuFiles.begin(), aXcuFiles.end(),
                      [](const std::pair<OUString, OUString>& rLeft,
                         const std::pair<OUString, OUString>& rRight)
                      {
                          const bool bLeftEngine = rLeft.first == "registrymodifications.xcu";
                          const bool bRightEngine = rRight.first == "registrymodifications.xcu";
                          if (bLeftEngine != bRightEngine)
                              return bLeftEngine;
                          return rLeft.first < rRight.first;
                      });

            for (const std::pair<OUString, OUString>& rXcuFile : aXcuFiles)
            {
                SAL_INFO("kit", "Installing XCU Item: " << rXcuFile.first);
                // Filter xcu to a subset of options to allow (apply side of
                // the COOL officecfg round-trip).
                //
                // getUploadableXcuPaths() in online's wsd/DocumentBroker.cpp
                // (the upload side) lists the part of these that the engine
                // saves itself, which goes back to the host. No shared symbol
                // exists across the kit<->wsd boundary, so a root the engine
                // starts to save needs the edit there too.
                std::vector<OUString> aAllowedSubset{
                    u"/org.openoffice.Office.Calc/Grid"_ustr,
                    u"/org.openoffice.Office.Calc/Print"_ustr,
                    u"/org.openoffice.Office.Calc/Content/Display/ObjectGraphic"_ustr,
                    u"/org.openoffice.Office.Calc/Content/Display/FormulaMark"_ustr,

                    u"/org.openoffice.Office.Draw/Grid"_ustr,
                    u"/org.openoffice.Office.Draw/Print"_ustr,

                    u"/org.openoffice.Office.Impress/Grid"_ustr,
                    u"/org.openoffice.Office.Impress/Print"_ustr,

                    u"/org.openoffice.Office.Writer/Grid"_ustr,
                    u"/org.openoffice.Office.Writer/Print"_ustr,
                    u"/org.openoffice.Office.Writer/Content/Display/GraphicObject"_ustr,
                    u"/org.openoffice.Office.Writer/Content/Display/ShowBoundaries"_ustr,
                    u"/org.openoffice.Office.Writer/Content/NonprintingCharacter"_ustr,
                    u"/org.openoffice.Office.Common/AutoCorrect"_ustr,
                    u"/org.openoffice.Office.Writer/AutoFunction"_ustr,
                    u"/org.openoffice.Office.Common/BulletsNumbering"_ustr,
                    u"/org.openoffice.Office.Common/I18N/CTL"_ustr,

                    u"/org.openoffice.Office.Linguistic/GrammarChecking/SentenceChecking"_ustr,
                    // Which of the dictionaries of the installation check the spelling.
                    u"/org.openoffice.Office.Linguistic/General/DictionaryList/ActiveDictionaries"_ustr,
                    // What a user asks a remote checker to look for is
                    // theirs to choose; the checker's server, account and
                    // key are not, unless the server allows it below.
                    // None of these go back to the host: the upload side
                    // stops at SentenceChecking.
                    u"/org.openoffice.Office.Linguistic/GrammarChecking/Grammalecte/Options"_ustr,
                    u"/org.openoffice.Office.Linguistic/GrammarChecking/Duden/Style"_ustr,
                };
                // The kit is shared by everyone on the document, so one user
                // may point a checker at a server of their own only where
                // the server allows it.
                if (desktop::remotechecker::allowsUserSettings("LANGUAGETOOL"))
                    aAllowedSubset.push_back(u"/org.openoffice.Office.Linguistic/GrammarChecking/LanguageTool"_ustr);
                if (desktop::remotechecker::allowsUserSettings("DUDEN"))
                    aAllowedSubset.push_back(u"/org.openoffice.Office.Linguistic/GrammarChecking/Duden"_ustr);
                if (desktop::remotechecker::allowsUserSettings("GRAMMALECTE"))
                    aAllowedSubset.push_back(u"/org.openoffice.Office.Linguistic/GrammarChecking/Grammalecte"_ustr);
                // Which provider translates is the user's choice among the
                // ones that are set up; a provider's server and key are the
                // server's, unless it allows otherwise. These do not go back
                // to the host either.
                aAllowedSubset.push_back(u"/org.openoffice.Office.Linguistic/Translation/Provider"_ustr);
                if (desktop::translation::allowsUserSettings("DEEPL"))
                    aAllowedSubset.push_back(u"/org.openoffice.Office.Linguistic/Translation/Deepl"_ustr);
                if (desktop::translation::allowsUserSettings("LIBRETRANSLATE"))
                    aAllowedSubset.push_back(u"/org.openoffice.Office.Linguistic/Translation/LibreTranslate"_ustr);
                xUpdate->insertModificationXcuFile(rXcuFile.second,
                                                   comphelper::containerToSequence(aAllowedSubset), {});
            }
            // The settings choose which dictionaries are active.
            bReadDictionaries = true;
        }
        else if (sFileName == "wordbook")
        {
            bReadDictionaries = true;
        }
        else if (sFileName == "autocorr")
        {
            // The host's acor_<lang>.dat files land in the user AutoCorrect
            // directory. Forget which languages had a user file, so that a list
            // looked up before they arrived is read again from them.
            SvxAutoCorrCfg::Get().ReloadPaths();
        }
    }
    if (bReadDictionaries)
        reInitDictionaryList();
}

void COKitImpl::setOption(const char *pOption, const char* pValue)
{
    // Called on the main thread, as every option touches what it owns.
    SolarMutexGuard aGuard;
    static char* pCurrentSalLogOverride = nullptr;

    if (strcmp(pOption, "traceeventrecording") == 0)
    {
        if (strcmp(pValue, "start") == 0)
        {
            comphelper::TraceEvent::setBufferSizeAndCallback(100, TraceEventDumper::flushRecordings);
            comphelper::TraceEvent::startRecording();
            if (traceEventDumper == nullptr)
                traceEventDumper = new TraceEventDumper();
        }
        else if (strcmp(pValue, "stop") == 0)
            comphelper::TraceEvent::stopRecording();
    }
    else if (strcmp(pOption, "sallogoverride") == 0)
    {
        if (pCurrentSalLogOverride != nullptr)
            free(pCurrentSalLogOverride);
        if (pValue == nullptr)
            pCurrentSalLogOverride = nullptr;
        else
            pCurrentSalLogOverride = strdup(pValue);

        if (pCurrentSalLogOverride == nullptr || pCurrentSalLogOverride[0] == '\0')
            sal_detail_set_log_selector(nullptr);
        else
            sal_detail_set_log_selector(pCurrentSalLogOverride);
    }
    else if (strcmp(pOption, "originaldocumenturl") == 0)
    {
        // An embedder that works on a copy of the file the user opened saves it as another file
        // the user chose: the links of the document are relative to that file from now on.
        if (SfxObjectShell* pDocSh = SfxObjectShell::Current())
        {
            if (SfxMedium* pMedium = pDocSh->GetTopShell().GetMedium())
                comphelper::COKit::setOriginalDocumentUrl(
                    pMedium->GetURLObject().GetMainURL(INetURLObject::DecodeMechanism::NONE),
                    OUString::fromUtf8(pValue));
        }
    }
    else if (strcmp(pOption, "allowlinkupdate") == 0)
    {
        // An object being edited in place is the current shell, and its outer document is the one
        // the user sees.
        if (SfxObjectShell* pDocSh = SfxObjectShell::Current())
            pDocSh->GetTopShell().AllowLinkUpdate();
    }
    else if (strcmp(pOption, "addconfig") == 0 || strcmp(pOption, "resetconfig") == 0)
    {
        const OUString aConfigPath(pValue, strlen(pValue), RTL_TEXTENCODING_UTF8);
        // With "resetconfig" the server's settings come first, so that a
        // setting the user has dropped from their own is the server's again,
        // and theirs on top. A view joining a shared document only lays its
        // own over what is in force.
        if (strcmp(pOption, "resetconfig") == 0)
        {
            desktop::remotechecker::setRemoteCheckerConfig();
            desktop::translation::setTranslationConfig();
        }
        updateConfig(aConfigPath);
        // The per-session call (the per-user tree) arrives last and wins.
        comphelper::COKit::setUserConfigDir(aConfigPath);
        // A translation provider may have been set up or taken away: every
        // view is told anew whether there is one to translate with, as the
        // client shows the command only while there is.
        for (SfxViewShell* pShell = SfxViewShell::GetFirst(false); pShell;
             pShell = SfxViewShell::GetNext(*pShell, false))
            pShell->GetViewFrame().GetBindings().Invalidate(SID_FM_TRANSLATE);
    }
    else if (strcmp(pOption, "addsharedpresetpaths") == 0)
    {
        const OUString aPresetsUrl(pValue, strlen(pValue), RTL_TEXTENCODING_UTF8);
        addSharedPresetPaths(aPresetsUrl);
    }
    else if (strcmp(pOption, "userdictionaryfolder") == 0)
    {
        setUserDictionaryFolder(OUString(pValue, strlen(pValue), RTL_TEXTENCODING_UTF8));
    }
    else if (strcmp(pOption, "flushconfig") == 0)
    {
        // Write the pending configuration changes out now. With a writable user
        // layer configmgr writes them itself, a second after the change and from
        // its own thread; an app that is about to exit without destroying
        // anything asks for the write first.
        cpo::uno::Reference<css::util::XFlushable>(
            css::configuration::theDefaultProvider::get(comphelper::getProcessComponentContext()),
            cpo::uno::UNO_QUERY_THROW)->flush();
    }
#ifdef LINUX
    else if (strcmp(pOption, "addfont") == 0)
    {
        if (memcmp(pValue, "file://", 7) == 0)
            pValue += 7;

        int fd = open(pValue, O_RDONLY);
        if (fd == -1)
        {
            std::cerr << "Could not open font file '" << pValue << "': " << strerror(errno) << std::endl;
            return;
        }

        OUString sMagicFileName = "file:///:FD:/" + OUString::number(fd);

        OutputDevice *pDevice = Application::GetDefaultDevice();
        OutputDevice::ImplClearAllFontData(true);
        const bool bAdded = pDevice->AddTempDevFont(sMagicFileName, u""_ustr);
        OutputDevice::ImplRefreshAllFontData(true);
        if (!bAdded)
            std::cerr << "Could not read a font from font file '" << pValue
                      << "', so it is not in the font list" << std::endl;
    }
#endif
}

std::string COKitImpl::dumpState(std::string_view /* aOptions */)
{
    // NB. no SolarMutexGuard since this may be caused in some extremis / deadlock
    SetLastExceptionMsg();

    OStringBuffer aState(4096*256);


    dumpState(aState);

    return convertOStringToStdString(aState.makeStringAndClear());
}

void COKitImpl::dumpState(rtl::OStringBuffer &rState)
{
    rState.append("COKit state:"
                  "\n\tLastExceptionMsg:\t");
    rState.append(rtl::OUStringToOString(maLastExceptionMsg, RTL_TEXTENCODING_UTF8));
    rState.append("\n\tUnipoll:\t");
    rState.append(vcl::kit::isUnipoll() ? "yes" : "no: events on thread");
    rState.append("\n\tDocumentPassword:\t");
    rState.append(mOptionalFeatures.bDocumentPassword ? "yes" : "no");
    rState.append("\n\tDocumentPasswordToModify:\t");
    rState.append(mOptionalFeatures.bDocumentPasswordToModify ? "yes" : "no");
    rState.append("\n\tRangeHeaders:\t");
    rState.append(mOptionalFeatures.bRangeHeaders ? "yes" : "no");
    rState.append("\n\tCallbackData:\t0x");
    rState.append(reinterpret_cast<sal_Int64>(mpCallback), 16);
    rState.append("\n\tIsModified:\t");
    if (const SfxObjectShell* pObjSh = SfxObjectShell::Current())
        rState.append(pObjSh->IsModified() ? "modified" : "unmodified");
    else
        rState.append("noshell");
    // TODO: dump mInteractionMap
    KitHelper::dumpState(rState);
    vcl::kit::dumpState(rState);
}

// The command without its arguments, which follow a '?'.
static std::u16string_view getCommandName(std::u16string_view command)
{
    return command.substr(0, command.find('?'));
}

// We have special handling for some uno commands and it seems we need to check for readonly state.
static bool isCommandAllowed(std::u16string_view command)
{
    // The freeze position of a sheet is shared by every view, so a read-only view is told where the
    // sheet is frozen but cannot move it.
    static constexpr std::u16string_view denyList[]
        = { u".uno:FreezePanesColumn", u".uno:FreezePanesRow", u".uno:SidebarShow",
            u".uno:SidebarHide" };

    SfxViewShell* pViewShell = SfxViewShell::Current();
    if (!pViewShell || !pViewShell->IsKitReadOnlyView())
        return true;

    const std::u16string_view name = getCommandName(command);

    if (name == u".uno:Save")
    {
        return pViewShell->IsAllowChangeComments() || pViewShell->IsAllowManageRedlines();
    }

    if (name == u".uno:TransformDialog")
    {
        // If the just added signature line shape is selected, allow moving it.
        return pViewShell->GetSignPDFCertificate().Is();
    }

    return std::find(std::begin(denyList), std::end(denyList), name) == std::end(denyList);
}

static void lcl_reportSaveResult(COKitDocumentImpl* pDocument, int nView, const OString& rResult)
{
    // Report result to the provided view
    auto handlerIt = pDocument->mpCallbackFlushHandlers.find(nView);
    if (handlerIt != pDocument->mpCallbackFlushHandlers.end() && handlerIt->second)
    {
        handlerIt->second->queue(COKitCallbackType::UNO_COMMAND_RESULT, rResult);
        return;
    }

    // Fallback to reporting to at least some view, if possible, of the result
    for (const auto& rPair : pDocument->mpCallbackFlushHandlers)
    {
        if (rPair.second)
        {
            rPair.second->queue(COKitCallbackType::UNO_COMMAND_RESULT, rResult);
            return;
        }
    }

    SAL_WARN("kit", "Could not report .uno:Save result: no callback handler");
}

/// Whether the document carries a separate password required to modify it.
static bool hasPasswordToModify(const SfxObjectShell* pObjectShell)
{
    return pObjectShell->GetModifyPasswordHash() // binary DOC/XLS/PPT formats
           || pObjectShell->GetModifyPasswordInfo().hasElements(); // ODF/OOXML
}

/// Whether the document has a password to modify that has not been entered yet.
static bool hasPendingPasswordToModify(const SfxObjectShell* pObjectShell)
{
    return hasPasswordToModify(pObjectShell) && !pObjectShell->IsModifyPasswordEntered();
}

/// Removes the DontSaveIfUnmodified argument from the save arguments and returns its value.
static bool extractDontSaveIfUnmodified(std::vector<beans::PropertyValue>& rArguments)
{
    bool bDontSaveIfUnmodified = false;
    std::erase_if(rArguments, [&bDontSaveIfUnmodified](const beans::PropertyValue& rItem) {
        if (rItem.Name == "DontSaveIfUnmodified")
        {
            bDontSaveIfUnmodified = rItem.Value.get<bool>();
            return true;
        }
        return false;
    });
    return bDontSaveIfUnmodified;
}

namespace
{
/// Give a failed result with rMessage to xListener, unless it has a result already.
void giveFailedResult(const rtl::Reference<DispatchResultListener>& xListener,
                      const OUString& rMessage)
{
    if (xListener.is() && !xListener->hasFinished())
    {
        css::frame::DispatchResultEvent aEvent;
        aEvent.State = frame::DispatchResultState::FAILURE;
        aEvent.Result <<= rMessage;
        xListener->dispatchFinished(aEvent);
    }
}

/// Log the exception that dispatching rCommand threw, and give a failed result to xListener,
/// unless it has a result already.
void reportDispatchException(const rtl::Reference<DispatchResultListener>& xListener,
                             const OUString& rCommand, const OUString& rMessage)
{
    SAL_WARN("kit", "Dispatching " << rCommand << " threw: " << rMessage);
    SetLastExceptionMsg("Failed to dispatch " + rCommand + ": " + rMessage);
    giveFailedResult(xListener, rMessage);
}
} // anonymous namespace

void COKitDocumentImpl::postUnoCommand(const char* pCommand, const char* pArguments,
                                       bool bNotifyWhenFinished)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::postUnoCommand");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    OUString aCommand(pCommand, strlen(pCommand), RTL_TEXTENCODING_UTF8);

    if (!isCommandAllowed(aCommand))
    {
        if (getCommandName(aCommand) == u".uno:Save")
        {
            tools::JsonWriter aJson;
            aJson.put("commandName", pCommand);
            aJson.put("success", false);

            std::vector<beans::PropertyValue> aSaveArguments(
                jsonToPropertyValuesVector(pArguments));
            SfxViewShell* pViewShell = SfxViewShell::Current();
            const SfxObjectShell* pObjectShell = pViewShell ? pViewShell->GetObjectShell() : nullptr;
            // A save that may skip an unchanged document gets the same answer the skip gives:
            // unmodified.
            if (extractDontSaveIfUnmodified(aSaveArguments) && pObjectShell
                && !pObjectShell->IsModified())
            {
                auto resultNode = aJson.startNode("result");
                aJson.put("type", "string");
                aJson.put("value", "unmodified");
            }

            lcl_reportSaveResult(this,
                                 KitHelper::getViewId(mnDocumentId),
                                 aJson.finishAndGetAsOString());
        }

        return;
    }

    if (gImpl && aCommand == ".uno:None")
        return;

    // Forgetting a part drops the state the document keeps of it and changes no view, so the
    // command is not dispatched, and nothing is answered.
    if (svx::vector::partCommandOf(pCommand) == svx::vector::PartCommand::ForgetPart)
    {
        ITiledRenderable* pDoc = getTiledRenderable(this);
        vcl::IVectorParts* pVectorParts = pDoc ? pDoc->getVectorPartsInterface() : nullptr;
        const std::map<OUString, OUString> aParameters = KitHelper::parseCommandParameters(aCommand);
        const auto itPartId = aParameters.find(u"partid"_ustr);
        if (pVectorParts && itPartId != aParameters.end() && !itPartId->second.isEmpty())
            pVectorParts->forgetVectorPart(itPartId->second.toUtf8());
        return;
    }

    std::vector<beans::PropertyValue> aPropertyValuesVector(jsonToPropertyValuesVector(pArguments));

    if (!vcl::kit::isUnipoll())
    {
        beans::PropertyValue aSynchronMode;
        aSynchronMode.Name = u"SynchronMode"_ustr;
        aSynchronMode.Value <<= false;
        aPropertyValuesVector.push_back(aSynchronMode);
    }

    const int nView = KitHelper::getViewId(mnDocumentId);
    SfxViewShell* pViewShell = KitHelper::getViewOfId(nView);
    if (!pViewShell)
    {
        if (aCommand == ".uno:Save")
        {
            tools::JsonWriter aJson;
            aJson.put("commandName", pCommand);
            aJson.put("success", false);
            lcl_reportSaveResult(this, nView, aJson.finishAndGetAsOString());
        }
        return;
    }
    assert(nView == pViewShell->GetViewShellId().get() && "otherwise we couldn't have found it");
    SfxObjectShell* pDocSh = pViewShell->GetObjectShell();

    KitHelper::ensureCommandAuthor(pViewShell, aCommand, aPropertyValuesVector);

    if (gImpl && aCommand == ".uno:ToggleOrientation")
    {
        ExecuteOrientationChange();
        return;
    }

    if (aCommand.startsWith(".uno:SetTextCursor?"))
    {
        // The client shows the caret where it asked for it. When the caret cannot go there, the
        // view sends where its caret is, also when that did not change.
        if (!kitcommand::setTextCursor(*pViewShell, getTiledRenderable(this), aCommand))
        {
            const auto aHandler = mpCallbackFlushHandlers.find(pViewShell->GetViewShellId().get());
            if (aHandler != mpCallbackFlushHandlers.end() && aHandler->second)
                aHandler->second->resendVisibleCursor();
            // A presentation or spreadsheet view does not give its caret as an update. A running
            // text edit of a drawing object already showed its caret again, in Writer too, where
            // the cursor of the text would come after it and take its place. Without a text edit,
            // only Writer has a caret to report. The text edit is checked after setTextCursor, as
            // Writer may have ended it there.
            if (doc_getDocumentType(this) == COKitDocumentType::TEXT
                && !kitcommand::isTextEdit(*pViewShell))
                KitHelper::notifyUpdatePerViewId(*pViewShell,
                                                 COKitCallbackType::INVALIDATE_VISIBLE_CURSOR);
        }
        return;
    }

    if (aCommand.startsWith(".uno:SetCellCursor?"))
    {
        kitcommand::setCellCursor(*pViewShell, aCommand);
        return;
    }

    // handle potential interaction
    if (gImpl && aCommand == ".uno:Save")
    {
        // Drop any message left by an earlier store so a success does not report a stale one.
        if (pDocSh)
            pDocSh->SetLastStoreErrorMessage(OUString());

        const bool bDontSaveIfUnmodified = extractDontSaveIfUnmodified(aPropertyValuesVector);

        // Check if saving a PDF file
        OUString aMimeType = lcl_getCurrentDocumentMimeType(this);
        const bool bModified = pDocSh && pDocSh->IsModified();
        const bool bHybridPDF = isHybridPDF(pDocSh);
        if (aMimeType == "application/pdf" && isViewOnlyPDF(this))
        {
            // The PDF stays as it is on the storage, with all its passwords and permissions.
            tools::JsonWriter aJson;
            aJson.put("commandName", pCommand);
            aJson.put("success", false);
            lcl_reportSaveResult(this, nView, aJson.finishAndGetAsOString());
            return;
        }
        if (aMimeType == "application/pdf"
            && (bModified || (bHybridPDF && !bDontSaveIfUnmodified)))
        {
            // If we have a PDF file (for saving annotations for example), we need
            // to run save-as to the same file as the opened document. Plain save
            // doesn't work as the PDF is not a "native" format. A hybrid PDF is
            // written as a hybrid PDF again, so it keeps carrying its ODF document.
            uno::Reference<frame::XStorable> xStorable(mxComponent, uno::UNO_QUERY_THROW);
            OUString aURL = xStorable->getLocation();
            OString aURLUtf8 = OUStringToOString(aURL, RTL_TEXTENCODING_UTF8);
            bool bResult = doc_saveAs(
                this, aURLUtf8.getStr(), "pdf", nullptr,
                bHybridPDF ? R"({"AddStream":{"type":"boolean","value":"true"}})" : nullptr);

            // The hybrid PDF now holds the document as it is, the same as after a save in an
            // own format.
            if (bResult && bHybridPDF)
                pDocSh->SetModified(false);

            // Send the result of save
            tools::JsonWriter aJson;
            aJson.put("commandName", pCommand);
            aJson.put("success", bResult);
            lcl_reportSaveResult(this, nView, aJson.finishAndGetAsOString());
            return;
        }


        rtl::Reference<KitInteractionHandler> const pInteraction(
            new KitInteractionHandler("save"_ostr, gImpl, this));

        beans::PropertyValue aValue;
        aValue.Name = u"InteractionHandler"_ustr;
        aValue.Value <<= uno::Reference<task::XInteractionHandler2>(pInteraction);
        aPropertyValuesVector.push_back(aValue);

        // skip saving and tell the result via UNO_COMMAND_RESULT
        if (bDontSaveIfUnmodified && (!pDocSh || !pDocSh->IsModified()))
        {
            tools::JsonWriter aJson;
            aJson.put("commandName", pCommand);
            aJson.put("success", false);
            // Add the reason for not saving
            {
                auto resultNode = aJson.startNode("result");
                aJson.put("type", "string");
                aJson.put("value", "unmodified");
            }
            lcl_reportSaveResult(this, nView, aJson.finishAndGetAsOString());
            return;
        }
    }
    else if (gImpl && aCommand == ".uno:TransformDialog")
    {
        bool bNeedConversion = false;
        KitChartHelper aChartHelper(pViewShell);

        if (aChartHelper.GetWindow() )
        {
            bNeedConversion = true;
        }
        else if (const SdrView* pView = pViewShell->GetDrawView())
        {
            if (OutputDevice* pOutputDevice = pView->GetFirstOutputDevice())
            {
                bNeedConversion = (pOutputDevice->GetMapMode().GetMapUnit() == MapUnit::Map100thMM);
            }
        }

        if (bNeedConversion)
        {
            sal_Int32 value;
            for (beans::PropertyValue& rPropValue: aPropertyValuesVector)
            {
                if (rPropValue.Name == "TransformPosX"
                        || rPropValue.Name == "TransformPosY"
                        || rPropValue.Name == "TransformWidth"
                        || rPropValue.Name == "TransformHeight"
                        || rPropValue.Name == "TransformRotationX"
                        || rPropValue.Name == "TransformRotationY")
                {
                    rPropValue.Value >>= value;
                    value = o3tl::convert(value, o3tl::Length::twip, o3tl::Length::mm100);
                    rPropValue.Value <<= value;
                }
            }
        }

        if (aChartHelper.GetWindow() && aPropertyValuesVector.size() > 0)
        {
            if (aPropertyValuesVector[0].Name != "Action")
            {
                // The position is in print twips.
                tools::Rectangle aChartBB = aChartHelper.GetChartBoundingBox(false);

                int nLeft = o3tl::convert(aChartBB.Left(), o3tl::Length::twip, o3tl::Length::mm100);
                int nTop = o3tl::convert(aChartBB.Top(), o3tl::Length::twip, o3tl::Length::mm100);

                for (beans::PropertyValue& rPropValue: aPropertyValuesVector)
                {
                    if (rPropValue.Name == "TransformPosX" || rPropValue.Name == "TransformRotationX")
                    {
                        auto const value = *o3tl::doAccess<sal_Int32>(rPropValue.Value);
                        rPropValue.Value <<= value - nLeft;
                    }
                    else if (rPropValue.Name == "TransformPosY" || rPropValue.Name == "TransformRotationY")
                    {
                        auto const value = *o3tl::doAccess<sal_Int32>(rPropValue.Value);
                        rPropValue.Value <<= value - nTop;
                    }
                }
            }
            aChartHelper.Dispatch(u".uno:KitTransform"_ustr,
                                  comphelper::containerToSequence(aPropertyValuesVector));
            return;
        }
    }
    else if (gImpl && aCommand == ".uno:InsertAnnotation")
    {
        // Online sends PositionX/PositionY/Width/Height in twips. The slot's
        // native unit matches the doc's map mode; convert twip -> mm/100 for
        // mm/100 docs (Draw/Impress) and leave the values as-is otherwise.
        bool bNeedConversion = false;
        if (const SdrView* pView = pViewShell->GetDrawView())
        {
            if (OutputDevice* pOutputDevice = pView->GetFirstOutputDevice())
            {
                bNeedConversion = (pOutputDevice->GetMapMode().GetMapUnit() == MapUnit::Map100thMM);
            }
        }

        if (bNeedConversion)
        {
            sal_Int32 value;
            for (beans::PropertyValue& rPropValue: aPropertyValuesVector)
            {
                if (rPropValue.Name == "PositionX" || rPropValue.Name == "PositionY"
                    || rPropValue.Name == "Width" || rPropValue.Name == "Height")
                {
                    rPropValue.Value >>= value;
                    value = o3tl::convert(value, o3tl::Length::twip, o3tl::Length::mm100);
                    rPropValue.Value <<= value;
                }
            }
        }
    }
    else if (gImpl && aCommand == ".uno:KitSidebarWriterPage")
    {
        if (!sfx2::sidebar::Sidebar::Setup(u"WriterPageDeck"))
        {
            SetLastExceptionMsg(u"failed to set up sidebar"_ustr);
        }
        return;
    }
    else if (gImpl && aCommand == ".uno:SidebarShow")
    {
        if (!sfx2::sidebar::Sidebar::Setup(u""))
        {
            SetLastExceptionMsg(u"failed to set up sidebar"_ustr);
        }
        return;
    }
    else if (gImpl && aCommand == ".uno:SidebarHide")
    {
        hideSidebar();
        return;
    }
    else if (gImpl && aCommand == ".uno:UICoverage")
    {
        bool report(true), linguisticDataAvailable(true);
        std::optional<bool> applyTracking;

        for (const beans::PropertyValue& rPropValue : aPropertyValuesVector)
        {
            if (rPropValue.Name == "Report")
                rPropValue.Value >>= report;
            else if (rPropValue.Name == "LinguisticDataAvailable")
                rPropValue.Value >>= linguisticDataAvailable;
            else if (rPropValue.Name == "Track")
            {
                bool track(false);
                rPropValue.Value >>= track;
                applyTracking = track;
            }
        }

        if (report)
        {
            tools::JsonWriter aJson;
            aJson.put("commandName", aCommand);
            aJson.put("success", true);
            Application::UICoverageReport(aJson, lcl_getDocumentType(this), linguisticDataAvailable);
            mpCallbackFlushHandlers[nView]->queue(COKitCallbackType::UNO_COMMAND_RESULT, aJson.finishAndGetAsOString());
        }

        if (applyTracking)
            Application::EnableUICoverage(*applyTracking);

        return;
    }
    else if (gImpl && aCommand == ".uno:ReportWhenIdle")
    {
        assert(maIdleHelper.msIdleId.isEmpty() && "idle id should be uset");
        maIdleHelper.mpCallbackFlushHandler = mpCallbackFlushHandlers[nView];
        maIdleHelper.mnViewId = nView;
        maIdleHelper.mbFirstPass = true;

        for (const beans::PropertyValue& rPropValue : aPropertyValuesVector)
        {
            if (rPropValue.Name == "idleID")
            {
                rPropValue.Value >>= maIdleHelper.msIdleId;
            }
        }

        assert(!maIdleHelper.msIdleId.isEmpty() && "idle id should be set");

        maIdleHelper.maIdle.Start();
        return;
    }

    if (aCommand != ".uno:Save")
    {
        if (KitChartHelper aChartHelper(SfxViewShell::Current()); aChartHelper.GetWindow())
        {
            // the chart tells when it is done where that is asked, as the document does
            rtl::Reference<DispatchResultListener> xChartListener;
            if (bNotifyWhenFinished && mpCallbackFlushHandlers.count(nView))
                xChartListener = new DispatchResultListener(
                    pCommand, mpCallbackFlushHandlers[nView], pDocSh && pDocSh->IsModified(),
                    mxComponent);
            if (!aChartHelper.Dispatch(
                    aCommand, comphelper::containerToSequence(aPropertyValuesVector),
                    cpo::uno::Reference<css::frame::XDispatchResultListener>(xChartListener)))
                giveFailedResult(xChartListener, "Failed to dispatch " + aCommand);
            return;
        }
        if (KitStarMathHelper aMathHelper(SfxViewShell::Current()); aMathHelper.GetGraphicWindow())
        {
            // the formula tells when it is done where that is asked, as the chart does
            rtl::Reference<DispatchResultListener> xMathListener;
            if (bNotifyWhenFinished && mpCallbackFlushHandlers.count(nView))
                xMathListener = new DispatchResultListener(
                    pCommand, mpCallbackFlushHandlers[nView], pDocSh && pDocSh->IsModified(),
                    mxComponent);
            if (!aMathHelper.Dispatch(
                    aCommand, comphelper::containerToSequence(aPropertyValuesVector),
                    cpo::uno::Reference<css::frame::XDispatchResultListener>(xMathListener)))
                giveFailedResult(xMathListener, "Failed to dispatch " + aCommand);
            return;
        }
        if (KitCalcHelper aCalcHelper(SfxViewShell::Current()); aCalcHelper.GetCalcViewShell())
        {
            // the spreadsheet tells when it is done where that is asked, as the formula does
            rtl::Reference<DispatchResultListener> xCalcListener;
            if (bNotifyWhenFinished && mpCallbackFlushHandlers.count(nView))
                xCalcListener = new DispatchResultListener(
                    pCommand, mpCallbackFlushHandlers[nView], pDocSh && pDocSh->IsModified(),
                    mxComponent);
            if (!aCalcHelper.Dispatch(
                    aCommand, comphelper::containerToSequence(aPropertyValuesVector),
                    cpo::uno::Reference<css::frame::XDispatchResultListener>(xCalcListener)))
                giveFailedResult(xCalcListener, "Failed to dispatch " + aCommand);
            return;
        }
    }
    bool bResult = false;
    rtl::Reference<DispatchResultListener> xListener;
    try
    {
        if (bNotifyWhenFinished && mpCallbackFlushHandlers.count(nView))
        {
            xListener = new DispatchResultListener(pCommand, mpCallbackFlushHandlers[nView],
                                                   pDocSh && pDocSh->IsModified(), mxComponent);
            bResult = comphelper::dispatchCommand(
                aCommand, comphelper::containerToSequence(aPropertyValuesVector),
                cpo::uno::Reference<css::frame::XDispatchResultListener>(xListener));
        }
        else
            bResult = comphelper::dispatchCommand(aCommand, comphelper::containerToSequence(aPropertyValuesVector));
    }
    catch (const std::exception& rException)
    {
        reportDispatchException(xListener, aCommand, OUString::fromUtf8(rException.what()));
        return;
    }
    catch (const cpo::uno::Exception& rException)
    {
        reportDispatchException(xListener, aCommand, rException.Message);
        return;
    }

    if (!bResult)
    {
        SetLastExceptionMsg("Failed to dispatch " + aCommand);
        giveFailedResult(xListener, "Failed to dispatch " + aCommand);
    }
}

void COKitDocumentImpl::postMouseEvent(COKitMouseEventType eType, int nX, int nY, int nCount,
                                       int nButtons, int nModifier)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::postMouseEvent");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return;
    }
    try
    {
        pDoc->postMouseEvent(eType, nX, nY, nCount, nButtons, nModifier);
    }
    catch (const cpo::uno::Exception& exception)
    {
        SetLastExceptionMsg(exception.Message);
        SAL_INFO("kit", "Failed to postMouseEvent " << exception.Message);
    }
}

void COKitDocumentImpl::postWindowMouseEvent(unsigned nKitWindowId, COKitMouseEventType eType,
                                             int nX, int nY, int nCount, int nButtons,
                                             int nModifier)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::postWindowMouseEvent");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    VclPtr<Window> pWindow = lcl_findKitWindowOfCurrentView(nKitWindowId);
    if (!pWindow)
    {
        SetLastExceptionMsg(u"Document doesn't support dialog rendering, or window not found."_ustr);
        return;
    }

    const Point aPos(nX, nY);

    MouseEvent aEvent(aPos, nCount, MouseEventModifiers::SIMPLECLICK, nButtons, nModifier);

    vcl::EnableDialogInput(pWindow);

    switch (eType)
    {
        case COKitMouseEventType::BUTTONDOWN:
            Application::PostMouseEvent(VclEventId::WindowMouseButtonDown, pWindow, &aEvent);
            break;
        case COKitMouseEventType::BUTTONUP:
            Application::PostMouseEvent(VclEventId::WindowMouseButtonUp, pWindow, &aEvent);
            break;
        case COKitMouseEventType::MOVE:
            Application::PostMouseEvent(VclEventId::WindowMouseMove, pWindow, &aEvent);
            break;
        default:
            assert(false);
            break;
    }
}

void COKitDocumentImpl::postWindowGestureEvent(unsigned nKitWindowId, const char* pType, int nX,
                                               int nY, int nOffset)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::postWindowGestureEvent");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    VclPtr<Window> pWindow = lcl_findKitWindowOfCurrentView(nKitWindowId);
    if (!pWindow)
    {
        SetLastExceptionMsg(u"Document doesn't support dialog rendering, or window not found."_ustr);
        return;
    }

    OString aType(pType);
    GestureEventPanType eEventType = GestureEventPanType::Update;

    if (aType == "panBegin")
        eEventType = GestureEventPanType::Begin;
    else if (aType == "panEnd")
        eEventType = GestureEventPanType::End;

    GestureEventPan aEvent {
        sal_Int32(nX),
        sal_Int32(nY),
        eEventType,
        sal_Int32(nOffset),
        PanningOrientation::Vertical,
    };

    vcl::EnableDialogInput(pWindow);

    Application::PostGestureEvent(VclEventId::WindowGestureEvent, pWindow, &aEvent);
}

void COKitDocumentImpl::setTextSelection(COKitSetTextSelectionType eType, int nX, int nY)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::setTextSelection");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return;
    }

    pDoc->setTextSelection(eType, nX, nY);
}

void COKitDocumentImpl::setWindowTextSelection(unsigned nKitWindowId, bool swap, int nX, int nY)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::setWindowTextSelection");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    VclPtr<Window> pWindow = lcl_findKitWindowOfCurrentView(nKitWindowId);
    if (!pWindow)
    {
        SetLastExceptionMsg(u"Document doesn't support dialog rendering, or window not found."_ustr);
        return;
    }


    Size aOffset(pWindow->GetOutOffXPixel(), pWindow->GetOutOffYPixel());
    Point aCursorPos(nX, nY);
    aCursorPos.Move(aOffset);
    sal_uInt16 nModifier = swap ? KEY_MOD1 + KEY_MOD2 : KEY_SHIFT;

    MouseEvent aCursorEvent(aCursorPos, 1, MouseEventModifiers::SIMPLECLICK, 0, nModifier);
    Application::PostMouseEvent(VclEventId::WindowMouseButtonDown, pWindow, &aCursorEvent);
    Application::PostMouseEvent(VclEventId::WindowMouseButtonUp, pWindow, &aCursorEvent);
}

std::string COKitDocumentImpl::getPresentationInfo()
{
    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return {};
    }

    bool bAllyState = false;
    const int nView = KitHelper::getViewId(mnDocumentId);
    SfxViewShell* pViewShell = KitHelper::getViewOfId(nView);
    if (pViewShell)
    {
        bAllyState = pViewShell->GetKitAccessibilityState();
    }

    return pDoc->getPresentationInfo(bAllyState);
}

std::optional<COKitPixelSize> COKitDocumentImpl::createSlideRenderer(const char* pSlideHash,
                                                                     int nSlideNumber,
                                                                     COKitPixelSize aMaximumSize,
                                                                     bool bRenderBackground,
                                                                     bool bRenderMasterPage)
{
    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return {};
    }

    OString sSlideHash(pSlideHash);
    sal_Int32 nViewWidth = aMaximumSize.nWidth;
    sal_Int32 nViewHeight = aMaximumSize.nHeight;
    if (!pDoc->createSlideRenderer(
                    sSlideHash,
                    nSlideNumber, nViewWidth, nViewHeight,
                    bRenderBackground, bRenderMasterPage))
        return {};

    return COKitPixelSize{ static_cast<unsigned>(nViewWidth),
                           static_cast<unsigned>(nViewHeight) };
}

void COKitDocumentImpl::postSlideshowCleanup()
{
    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return;
    }
}

COKitSlideLayer COKitDocumentImpl::renderNextSlideLayer(std::span<unsigned char> aBuffer,
                                                        double fScale)
{
    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    COKitSlideLayer aLayer;
    aLayer.fScale = fScale;

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        aLayer.bIsDone = true;
        return aLayer;
    }

    aLayer.bIsDone = pDoc->renderNextSlideLayer(aBuffer.data(), aLayer.bIsBitmapLayer,
                                                aLayer.fScale, aLayer.aJsonMessage);
    return aLayer;
}

void COKitDocumentImpl::selectObjects(const char* pObjectIds)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::selectObjects");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    SfxViewShell* pViewShell = SfxViewShell::Current();
    SdrView* pView = pViewShell ? pViewShell->GetDrawView() : nullptr;
    SdrPageView* pPageView = pView ? pView->GetSdrPageView() : nullptr;

    if (!pPageView)
    {
        SetLastExceptionMsg(u"The view shows no page to select objects on"_ustr);
        return;
    }

    const OString aObjectIds(pObjectIds ? pObjectIds : "");

    /*
        A part of a chart active in place is selected in the chart, which selects by the name it
        knows the part by and reports the selection itself. A chart selects one part at a time, so
        the first id names it.
    */
    if (SfxInPlaceClient* pClient = pViewShell->GetIPClient();
        pClient && pClient->IsObjectInPlaceActive() && !aObjectIds.isEmpty())
    {
        sal_Int32 nFirst = 0;
        const OString aId(aObjectIds.getToken(0, ',', nFirst));
        if (SdrObject* pPart = svx::vector::chartPartById(aId.toUInt64()))
        {
            KitChartHelper aChart(pViewShell);
            cpo::uno::Reference<cpo::view::XSelectionSupplier> xSelection(
                aChart.GetXController(), cpo::uno::UNO_QUERY);
            // a part the chart names is selected by its name, a shape added to the chart as shape
            const OUString aName(svx::vector::chartPartNameOf(*pPart));
            if (xSelection.is() && !aName.isEmpty())
                xSelection->select(cpo::uno::Any(aName));
            else if (xSelection.is())
                xSelection->select(cpo::uno::Any(pPart->getUnoShape()));
            return;
        }

        // anything else, the active object itself included, is selected on the page, so the
        // object stops being active in place first, as a press outside it ends it
        pClient->DeactivateObject();
    }

    /*
        A text edit of the view ends first, which unmarks everything. Ending it can delete an empty
        text, so the objects are looked up after it.
    */
    if (pView->IsTextEdit())
        if (ITiledRenderable* pDocument = getTiledRenderable(this))
            pDocument->resetSelection();

    // The objects to mark are gathered first, so that putting the marks on can report the change
    // once, at its last step, rather than once per object.
    const SdrObjList* pLevel = nullptr;
    std::vector<SdrObject*> aWanted;
    // The object of a diagram asked for, where the diagram itself is marked in its place.
    SdrObject* pSubSelected = nullptr;

    for (sal_Int32 nPosition = 0; nPosition >= 0;)
    {
        const OString aId(aObjectIds.getToken(0, ',', nPosition));
        if (aId.isEmpty())
            continue;

        const SdrPage* pPage = pPageView->GetPage();
        SdrObject* pObject = pPage ? pPage->FindObjectByUniqueID(aId.toUInt64()) : nullptr;
        if (!pObject || !pView->IsObjMarkable(pObject, pPageView))
        {
            SAL_WARN("kit", "selectObjects: nothing to mark for the id " << aId);
            continue;
        }

        /*
            An object of a diagram that is edited one object at a time is selected as the office
            does it: the diagram's root group is marked, and the object becomes the diagram's
            sub-selection, which the engine's edits of attributes, text and the like go by.
        */
        SdrObjGroup* pDiagram = nullptr;
        if (SdrObject::useAdvancedDiagramFeatures())
            for (SdrObject* pAbove = pObject->getParentSdrObjectFromSdrObject(); pAbove;
                 pAbove = pAbove->getParentSdrObjectFromSdrObject())
                if (pAbove->isDiagram())
                    pDiagram = dynamic_cast<SdrObjGroup*>(pAbove);

        if (pDiagram && pDiagram->getDiagramHelper())
        {
            pSubSelected = pObject;
            pObject = pDiagram;
        }

        // The objects of one selection sit at one level, so the first object says which level
        // that is and an object from anywhere else is left out.
        if (aWanted.empty())
            pLevel = pObject->getParentSdrObjListFromSdrObject();
        else if (pObject->getParentSdrObjListFromSdrObject() != pLevel)
        {
            SAL_WARN("kit", "selectObjects: the object " << aId << " sits at another level");
            continue;
        }

        aWanted.push_back(pObject);
    }

    /*
        The page view stands in the group whose members are selected, or on the page where nothing
        is selected or the page holds them, so what the engine does with the view next - its own
        double click, Enter Group and Leave Group and their states - starts from where the client
        stands. The group is set directly and the marks are left to the lines below, which put on
        exactly the ones asked for. A diagram is not entered, as EnterGroup does not enter one.
    */
    SdrObject* pGroup
        = aWanted.empty() ? nullptr : aWanted.front()->getParentSdrObjectFromSdrObject();
    bool bInADiagram(false);
    for (const SdrObject* pAbove = pGroup; pAbove && !bInADiagram;
         pAbove = pAbove->getParentSdrObjectFromSdrObject())
        bInADiagram = pAbove->isDiagram();

    if (!bInADiagram && pPageView->GetCurrentGroup() != pGroup)
    {
        SdrObjList* pList = pGroup ? pGroup->GetSubList() : pPageView->GetPage();
        pPageView->SetCurrentGroupAndList(pGroup, pList);
    }

    const SdrMarkList& rMarkList = pView->GetMarkedObjectList();
    std::vector<SdrObject*> aMarked;
    for (size_t nMark = 0; nMark < rMarkList.GetMarkCount(); ++nMark)
        aMarked.push_back(rMarkList.GetMark(nMark)->GetMarkedSdrObj());

    // The diagram takes the object asked for as its sub-selection before the marks report.
    bool bSubSelectionChanged(false);
    if (pSubSelected && aWanted.size() == 1)
    {
        auto pDiagram = static_cast<SdrObjGroup*>(aWanted.front());
        const SdrObject* pBefore = pDiagram->getDiagramSubSelection();
        pDiagram->getDiagramHelper()->markDirectDiagramSubSelection(*pSubSelected);
        bSubSelectionChanged = pDiagram->getDiagramSubSelection() != pBefore;
    }

    /*
        The objects asked for are the ones already marked, so the selection stands as it is and
        nothing is reported - unless only the object the diagram works on changed. Then the
        diagram is marked afresh below, as the office does after a press changed its
        sub-selection: the mark is taken off without a word and put on again, so the view stands
        as after any new selection and the one report shows the object.
    */
    if (aMarked == aWanted && !bSubSelectionChanged)
        return;

    if (aWanted.empty())
    {
        // Unmarking reports the empty selection itself.
        pView->UnmarkAllObj(pPageView);
        return;
    }

    // The marks that go are taken off without a word, and the last mark that arrives reports what
    // the selection is now, so one change is one message.
    for (SdrObject* pMarked : aMarked)
        pView->MarkObj(pMarked, pPageView, /*bUnmark*/ true, /*bDoNoSetMarkHdl*/ true);

    for (size_t nObject = 0; nObject < aWanted.size(); ++nObject)
        pView->MarkObj(aWanted[nObject], pPageView, /*bUnmark*/ false,
                       /*bDoNoSetMarkHdl*/ nObject + 1 < aWanted.size());
}

/*
    Whether a command that names an object reaches it from this view, as a press on it would: the
    object is one the view can mark, so one on a locked or a hidden layer, or held against being
    marked, is left as it is. Sets the message for a command that does not reach it.
*/
/*
    Has the document send the objects of the ids it collects again when it goes out of scope, as
    they stand then. A client that laid a change on them before the document answered sees how
    they really stand that way, also where a command left them as they were, which brings no
    change of its own to send. It is made after the solar mutex is taken, so it is done while the
    mutex is still held.
*/
namespace
{
class AnswerForTheObjects
{
public:
    explicit AnswerForTheObjects(COKitDocument* pDocument)
        : mpDocument(pDocument)
    {
    }

    AnswerForTheObjects(COKitDocument* pDocument, sal_uInt64 nObjectId)
        : mpDocument(pDocument)
        , maObjectIds{ nObjectId }
    {
    }

    void add(sal_uInt64 nObjectId) { maObjectIds.push_back(nObjectId); }

    ~AnswerForTheObjects()
    {
        if (maObjectIds.empty())
            return;
        ITiledRenderable* pRenderable = getTiledRenderable(mpDocument);
        if (vcl::IVectorParts* pParts
            = pRenderable ? pRenderable->getVectorPartsInterface() : nullptr)
            pParts->resendVectorObjects(maObjectIds);
    }

private:
    COKitDocument* mpDocument;
    std::vector<sal_uInt64> maObjectIds;
};
}

static bool lcl_viewReaches(const SdrPageView& rPageView, const SdrObject& rObject)
{
    if (rPageView.IsObjMarkable(&rObject))
        return true;

    SetLastExceptionMsg(u"The object is not one this view changes"_ustr);
    return false;
}

/// The ids of a comma separated list, leaving out the empty entries.
static std::vector<sal_uInt64> lcl_idsOf(const char* pObjectIds)
{
    std::vector<sal_uInt64> aIds;
    const OString aObjectIds(pObjectIds ? pObjectIds : "");
    for (sal_Int32 nAt = 0; nAt >= 0;)
    {
        const OString aId(aObjectIds.getToken(0, ',', nAt));
        if (!aId.isEmpty())
            aIds.push_back(aId.toUInt64());
    }
    return aIds;
}

/// Whether the object has one of those ids, or sits inside a group that has one. False for none.
static bool lcl_isOrIsInOneOf(const SdrObject* pObject, const std::vector<sal_uInt64>& rIds)
{
    for (const SdrObject* pAbove = pObject; pAbove;
         pAbove = pAbove->getParentSdrObjectFromSdrObject())
    {
        if (std::find(rIds.begin(), rIds.end(), pAbove->GetUniqueID()) != rIds.end())
            return true;
    }
    return false;
}

/*
    The objects of those ids on the page of the view, in that order. Answers false and sets the
    message for an id that names no object on the page, for an object the view does not reach,
    for a placeholder that the layout places, and for objects that do not all sit at the same
    level: directly on the page, or in one and the same group.
*/
static bool lcl_objectsToChange(const SdrPageView& rPageView, const std::vector<sal_uInt64>& rIds,
                                std::vector<SdrObject*>& rObjects)
{
    const SdrPage* pPage = rPageView.GetPage();
    for (const sal_uInt64 nId : rIds)
    {
        SdrObject* pObject = pPage->FindObjectByUniqueID(nId);
        if (!pObject)
        {
            SetLastExceptionMsg(u"No object of that id is on the page"_ustr);
            return false;
        }

        if (!lcl_viewReaches(rPageView, *pObject))
            return false;

        if (pPage->IsPlacedByTheLayout(*pObject))
        {
            SetLastExceptionMsg(u"The layout of the page places the object"_ustr);
            return false;
        }

        if (!rObjects.empty()
            && pObject->getParentSdrObjListFromSdrObject()
                   != rObjects.front()->getParentSdrObjListFromSdrObject())
        {
            SetLastExceptionMsg(u"The objects do not sit at the same level"_ustr);
            return false;
        }

        rObjects.push_back(pObject);
    }
    return true;
}

/*
    Converts the objects of those ids, on the page the view shows, as one undo step. "curve" makes
    curves of them, "polygon" polygons with straight edges, "contour" the outline of the area that
    each one and its line cover, and "editable" paths whose straight edges are lines and whose
    curved edges stay curves. A group is not converted, its members are. Each new object keeps the
    id of the object it replaces.

    Nothing changes for a read-only view, for another name, for an id that names no object on the
    page, for an object the view does not reach, for a placeholder that the layout places, and for
    objects that do not all sit at the same level.
*/
void COKitDocumentImpl::convertObjects(const char* pObjectIds, const char* pTo)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::convertObjects");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    if (SfxViewShell::IsCurrentKitViewReadOnly())
        return;

    const std::string_view aTo(pTo ? pTo : "");
    if (aTo != "curve" && aTo != "polygon" && aTo != "contour" && aTo != "editable")
    {
        SetLastExceptionMsg(u"The objects are converted to nothing of that name"_ustr);
        return;
    }

    SfxViewShell* pViewShell = SfxViewShell::Current();
    SdrView* pView = pViewShell ? pViewShell->GetDrawView() : nullptr;
    SdrPageView* pPageView = pView ? pView->GetSdrPageView() : nullptr;
    const SdrPage* pPage = pPageView ? pPageView->GetPage() : nullptr;

    if (!pPage)
    {
        SetLastExceptionMsg(u"The view shows no page to convert objects on"_ustr);
        return;
    }

    const std::vector<sal_uInt64> aIds(lcl_idsOf(pObjectIds));

    // A text typed into one of the objects goes into the model first, so it is converted too.
    // Ending the edit deletes a text frame left empty, so the objects are looked up after it.
    if (lcl_isOrIsInOneOf(pView->GetTextEditObject(), aIds))
        pView->SdrEndTextEdit();

    std::vector<SdrObject*> aObjects;
    if (!lcl_objectsToChange(*pPageView, aIds, aObjects) || aObjects.empty())
        return;

    pView->ConvertObjects(aObjects, aTo != "polygon", aTo == "contour", aTo == "editable");
}

/*
    Deletes the objects of those ids, on the page the view shows, as one undo step, the way the
    desktop deletes the selected objects: a group or a 3D scene that is left empty goes with them.
    The selection of the view loses the objects that go and keeps the others. A view that edits
    the text of one of the objects, or of an object inside one of them, ends that edit first. A
    text frame that ending the edit deletes, because it was new and is empty, counts as deleted.

    Answers false and changes nothing for a document that is not a presentation or a drawing, for
    a read-only view, for an id that names no object on the page, for an object the view does not
    reach, for a placeholder that the layout places, for a comment, for an object inside a
    diagram, and for objects that do not all sit at the same level. A diagram as a whole goes.
*/
bool COKitDocumentImpl::deleteObjects(const char* pObjectIds)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::deleteObjects");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    const COKitDocumentType eType(getDocumentType());
    if (eType != COKitDocumentType::PRESENTATION && eType != COKitDocumentType::DRAWING)
    {
        SetLastExceptionMsg(u"Objects are deleted by their ids only on a slide or a page"_ustr);
        return false;
    }

    if (SfxViewShell::IsCurrentKitViewReadOnly())
        return false;

    SfxViewShell* pViewShell = SfxViewShell::Current();
    SdrView* pView = pViewShell ? pViewShell->GetDrawView() : nullptr;
    SdrPageView* pPageView = pView ? pView->GetSdrPageView() : nullptr;
    if (!pPageView || !pPageView->GetPage())
    {
        SetLastExceptionMsg(u"The view shows no page to delete objects on"_ustr);
        return false;
    }

    const std::vector<sal_uInt64> aIds(lcl_idsOf(pObjectIds));

    std::vector<SdrObject*> aObjects;
    if (!lcl_objectsToChange(*pPageView, aIds, aObjects))
        return false;

    for (const SdrObject* pObject : aObjects)
    {
        // A comment goes with its annotation, and an object inside a diagram with the diagram's
        // data.
        if (pObject->isAnnotationObject())
        {
            SetLastExceptionMsg(u"A comment is not deleted as an object"_ustr);
            return false;
        }

        for (const SdrObject* pAbove = pObject->getParentSdrObjectFromSdrObject(); pAbove;
             pAbove = pAbove->getParentSdrObjectFromSdrObject())
        {
            if (pAbove->isDiagram())
            {
                SetLastExceptionMsg(u"An object inside a diagram is not deleted as an object"_ustr);
                return false;
            }
        }
    }

    // A view that edits the text of an object that goes ends that edit. Ending it deletes a text
    // frame that was new and is empty, so the objects are looked up again after it, and an object
    // that is no longer on the page went then.
    pView->GetModel().ForAllListeners(
        [&aIds](SfxListener* pListener)
        {
            SdrObjEditView* pEditView = dynamic_cast<SdrObjEditView*>(pListener);
            if (pEditView && pEditView->IsTextEdit()
                && lcl_isOrIsInOneOf(pEditView->GetTextEditObject(), aIds))
                pEditView->SdrEndTextEdit();
            return false;
        });

    aObjects.clear();
    for (const sal_uInt64 nId : aIds)
    {
        if (SdrObject* pObject = pPageView->GetPage()->FindObjectByUniqueID(nId))
            aObjects.push_back(pObject);
    }

    pView->DeleteObjects(aObjects);
    return true;
}

/*
    The object of that id drawn along a path, on the page the current view shows, where this view
    may change its points. Answers nothing for a read-only view, for an id that names no such
    object, for an object the view does not reach and for one held against being resized, and sets
    the message for the last three.
*/
static SdrPathObj* lcl_pathToChange(unsigned long long nObjectId)
{
    if (SfxViewShell::IsCurrentKitViewReadOnly())
        return nullptr;

    SfxViewShell* pViewShell = SfxViewShell::Current();
    SdrView* pView = pViewShell ? pViewShell->GetDrawView() : nullptr;
    SdrPageView* pPageView = pView ? pView->GetSdrPageView() : nullptr;
    const SdrPage* pPage = pPageView ? pPageView->GetPage() : nullptr;

    if (!pPage)
    {
        SetLastExceptionMsg(u"The view shows no page to change a point on"_ustr);
        return nullptr;
    }

    SdrPathObj* pPathObject = dynamic_cast<SdrPathObj*>(pPage->FindObjectByUniqueID(nObjectId));

    if (!pPathObject)
    {
        SetLastExceptionMsg(u"No object of that id is drawn along a path"_ustr);
        return nullptr;
    }

    if (!lcl_viewReaches(*pPageView, *pPathObject))
        return nullptr;

    // Moving a point changes the size of the object. The desktop view applies the same rule.
    if (pPathObject->IsResizeProtect())
    {
        SetLastExceptionMsg(u"The object is held against being changed"_ustr);
        return nullptr;
    }

    return pPathObject;
}

/*
    Turns a polygon index and a point index into the index of the point across all polygons of
    the path, which is how SdrPathObj numbers points. Returns false when the path has no such
    point.
*/
static bool lcl_placeAmongAllPoints(const basegfx::B2DPolyPolygon& rPath, sal_Int32 nPolygon,
                                    sal_Int32 nPoint, sal_uInt32& rPlace)
{
    if (nPolygon < 0 || nPoint < 0 || o3tl::make_unsigned(nPolygon) >= rPath.count())
        return false;

    if (o3tl::make_unsigned(nPoint) >= rPath.getB2DPolygon(nPolygon).count())
        return false;

    rPlace = nPoint;
    for (sal_Int32 nBefore = 0; nBefore < nPolygon; ++nBefore)
        rPlace += rPath.getB2DPolygon(nBefore).count();

    // SdrPathObj numbers the points of a path with sal_uInt16.
    return rPlace <= SAL_MAX_UINT16;
}

/// The continuity for a number: 1 is smooth, 2 is symmetric, and any other number is a corner.
static basegfx::B2VectorContinuity lcl_continuityOf(sal_Int32 nContinuity)
{
    if (1 == nContinuity)
        return basegfx::B2VectorContinuity::C1;
    if (2 == nContinuity)
        return basegfx::B2VectorContinuity::C2;
    return basegfx::B2VectorContinuity::NONE;
}

/// Sets the path of the object as one undo step, with that description.
static void lcl_changePath(SdrPathObj& rPathObject, TranslateId aDescription,
                           const basegfx::B2DPolyPolygon& rPath)
{
    SdrModel& rModel(rPathObject.getSdrModelFromSdrObject());
    rModel.BegUndo(SvxResId(aDescription).replaceFirst("%1", rPathObject.TakeObjNameSingul()));
    rModel.AddUndo(rModel.GetSdrUndoFactory().CreateUndoGeoObject(rPathObject));
    rPathObject.SetPathPoly(rPath);
    rModel.EndUndo();
}

/*
    Adds a point with no weights to the path, from an item "polygon,point,x,y" in twips. The new
    point takes the index point in that polygon, which can be one past its last point. Returns
    false and leaves the path as it is for an item that is not four numbers, for a polygon or an
    index the path does not have, for a place that is not a finite number, and for a path that
    already has as many points as SdrPathObj can number with sal_uInt16.
*/
static bool lcl_addPoint(basegfx::B2DPolyPolygon& rPath, std::string_view aItem, double fToModel)
{
    sal_Int32 nField = 0;
    const sal_uInt32 nPolygon(o3tl::toUInt32(o3tl::getToken(aItem, 0, ',', nField)));
    if (nField < 0 || nPolygon >= rPath.count())
        return false;

    const sal_uInt32 nPoint(o3tl::toUInt32(o3tl::getToken(aItem, 0, ',', nField)));
    if (nField < 0)
        return false;

    const double fX(o3tl::toDouble(o3tl::getToken(aItem, 0, ',', nField)) * fToModel);
    if (nField < 0)
        return false;

    const double fY(o3tl::toDouble(o3tl::getToken(aItem, 0, ',', nField)) * fToModel);
    if (nField >= 0 || !std::isfinite(fX) || !std::isfinite(fY))
        return false;

    sal_uInt32 nAllPoints = 0;
    for (sal_uInt32 nEach = 0; nEach < rPath.count(); ++nEach)
        nAllPoints += rPath.getB2DPolygon(nEach).count();
    if (nAllPoints >= SAL_MAX_UINT16)
        return false;

    basegfx::B2DPolygon aPolygon(rPath.getB2DPolygon(nPolygon));
    if (nPoint > aPolygon.count())
        return false;

    aPolygon.insert(nPoint, basegfx::B2DPoint(fX, fY));
    rPath.setB2DPolygon(nPolygon, aPolygon);
    return true;
}

/*
    Reads a removal "polygon,point,part" without its minus sign. Returns false for an item that is
    not three numbers.
*/
static bool lcl_readRemoval(std::string_view aItem, sal_uInt32& rPolygon, sal_uInt32& rPoint,
                            sal_Int32& rPart)
{
    sal_Int32 nField = 0;
    rPolygon = o3tl::toUInt32(o3tl::getToken(aItem, 0, ',', nField));
    if (nField < 0)
        return false;

    rPoint = o3tl::toUInt32(o3tl::getToken(aItem, 0, ',', nField));
    if (nField < 0)
        return false;

    rPart = o3tl::toInt32(o3tl::getToken(aItem, 0, ',', nField));
    return nField < 0;
}

/*
    Removes a point of the path with its weights, and adds its polygon to rTouched. The points
    after it in its polygon count one less. Returns false and leaves the path as it is for a
    polygon or a point the path does not have.
*/
static bool lcl_removePoint(basegfx::B2DPolyPolygon& rPath, sal_uInt32 nPolygon,
                            sal_uInt32 nPoint, o3tl::sorted_vector<sal_uInt32>& rTouched)
{
    if (nPolygon >= rPath.count())
        return false;

    basegfx::B2DPolygon aPolygon(rPath.getB2DPolygon(nPolygon));
    if (nPoint >= aPolygon.count())
        return false;

    aPolygon.remove(nPoint);
    rPath.setB2DPolygon(nPolygon, aPolygon);
    rTouched.insert(nPolygon);
    return true;
}

/*
    Removes one weight of a point of the path, from an item "polygon,point,part": part 1 is the
    incoming weight and part 2 the outgoing one. The edge on that side is then bent only by the
    weight at its other end, and it is a straight line when that end has none either. Leaves the
    path as it is for an item that is not three numbers, for a part that is not 1 or 2, and for a
    polygon or a point the path does not have.
*/
static void lcl_removeWeight(basegfx::B2DPolyPolygon& rPath, std::string_view aItem)
{
    sal_uInt32 nPolygon = 0;
    sal_uInt32 nPoint = 0;
    sal_Int32 nPart = -1;
    if (!lcl_readRemoval(aItem, nPolygon, nPoint, nPart) || (1 != nPart && 2 != nPart)
        || nPolygon >= rPath.count())
        return;

    basegfx::B2DPolygon aPolygon(rPath.getB2DPolygon(nPolygon));
    if (nPoint >= aPolygon.count())
        return;

    if (1 == nPart)
        aPolygon.resetPrevControlPoint(nPoint);
    else
        aPolygon.resetNextControlPoint(nPoint);
    rPath.setB2DPolygon(nPolygon, aPolygon);
}

/*
    The description of the undo step for a change of the points of a path, by the name of the
    step: "move", "add", "delete", "continuity", "curve", "line" or "simplify". Answers nothing for
    any other name.
*/
static std::optional<TranslateId> lcl_stepOf(std::string_view aStep)
{
    if (aStep == "move")
        return STR_DragMethMove;
    if (aStep == "add")
        return STR_DragInsertPoint;
    if (aStep == "delete")
        return STR_EditDeletePoint;
    if (aStep == "continuity")
        return STR_EditSetPointsSmooth;
    if (aStep == "curve" || aStep == "line")
        return STR_EditSetSegmentsKind;
    if (aStep == "simplify")
        return STR_EditSimplifyPath;
    return std::nullopt;
}

/*
    Changes points of the path of an object. The client sends only the points that changed, so a
    large path is not sent in full, and points that were not touched cannot change.

    Changes are separated by ";" and apply in the order they come. A move is
    "polygon,point,part,x,y,continuity" in twips. The part is 0 for the point itself, 1 for its
    incoming weight and 2 for its outgoing weight. The continuity is 0 for a corner, 1 for smooth
    and 2 for symmetric. An addition is "+polygon,point,x,y" in twips: a new point with no weights
    at that index, so the points after it count one more in the changes that follow. If an
    addition cannot be made, nothing changes, because the indices after it would name other
    points. A removal is "-polygon,point,part". Part 0 removes the point with its weights, so the
    points after it count one less in the changes that follow. If that point cannot be removed,
    nothing changes. Part 1 or 2 removes the incoming or the outgoing weight of a point. A move or
    a removal of a weight that is not written so, or that names a part the path does not have,
    is left out.

    A polygon that points were removed from keeps two points at least, and goes when it has none
    left. The path keeps one polygon at least. A change that leaves less changes nothing.

    The step names the change in the undo list: "move", "add", "delete", "continuity", "curve",
    "line" or "simplify". An addition belongs to the step "add", a removal of a point to the steps
    "delete" and "simplify", and a removal of a weight to any step but "move" and "delete". The
    step "delete" has nothing but removals of points, and the step "simplify" has nothing but
    removals. A change with any other step, or with an item that does not belong to its step,
    changes nothing.
*/
void COKitDocumentImpl::setObjectPoints(unsigned long long nObjectId, const char* pChanges,
                                        const char* pStep)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::setObjectPoints");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    AnswerForTheObjects aAnswer(this, nObjectId);
    SetLastExceptionMsg();

    const std::string_view aStep(pStep ? pStep : "");
    const std::optional<TranslateId> oDescription(lcl_stepOf(aStep));
    if (!oDescription)
    {
        SetLastExceptionMsg(u"The change of the points names no step to undo"_ustr);
        return;
    }

    SdrPathObj* pPathObject = lcl_pathToChange(nObjectId);
    if (!pPathObject)
        return;

    // The changes arrive in twips and the model holds the path in its own unit.
    const double fToModel(o3tl::convert(1.0, o3tl::Length::twip, o3tl::Length::mm100));
    basegfx::B2DPolyPolygon aPath(pPathObject->GetPathPoly());

    // The polygons that points were removed from.
    o3tl::sorted_vector<sal_uInt32> aTouched;

    const OString aChanges(pChanges ? pChanges : "");
    for (sal_Int32 nAt = 0; nAt >= 0;)
    {
        const OString aChange(aChanges.getToken(0, ';', nAt));
        if (aChange.isEmpty())
            continue;

        sal_uInt32 nRemovedPolygon = 0;
        sal_uInt32 nRemovedPoint = 0;
        sal_Int32 nRemovedPart = -1;
        const bool bPointRemoval(
            aChange.startsWith("-")
            && lcl_readRemoval(aChange.subView(1), nRemovedPolygon, nRemovedPoint, nRemovedPart)
            && 0 == nRemovedPart);

        bool bOfItsStep = true;
        if (bPointRemoval)
            bOfItsStep = aStep == "delete" || aStep == "simplify";
        else if (aStep == "delete")
            bOfItsStep = false;
        else if (aChange.startsWith("+"))
            bOfItsStep = aStep == "add";
        else if (aChange.startsWith("-"))
            bOfItsStep = aStep != "move";
        else
            bOfItsStep = aStep != "simplify";

        if (!bOfItsStep)
        {
            SetLastExceptionMsg(u"The change of the points has an item of another step"_ustr);
            return;
        }

        if (bPointRemoval)
        {
            if (!lcl_removePoint(aPath, nRemovedPolygon, nRemovedPoint, aTouched))
            {
                SetLastExceptionMsg(u"The path has no such point to remove"_ustr);
                return;
            }
            continue;
        }

        if (aChange.startsWith("+"))
        {
            if (!lcl_addPoint(aPath, aChange.subView(1), fToModel))
            {
                SetLastExceptionMsg(u"The path has no place for the point to add"_ustr);
                return;
            }
            continue;
        }

        if (aChange.startsWith("-"))
        {
            lcl_removeWeight(aPath, aChange.subView(1));
            continue;
        }

        // A move is six numbers, its part is 0, 1 or 2 and its place is finite.
        sal_Int32 nField = 0;
        const sal_uInt32 nPolygon(o3tl::toUInt32(o3tl::getToken(aChange, 0, ',', nField)));
        const sal_uInt32 nPoint(
            nField < 0 ? 0 : o3tl::toUInt32(o3tl::getToken(aChange, 0, ',', nField)));
        const sal_Int32 nPart(nField < 0 ? -1
                                         : o3tl::toInt32(o3tl::getToken(aChange, 0, ',', nField)));
        const double fX(
            nField < 0 ? 0.0 : o3tl::toDouble(o3tl::getToken(aChange, 0, ',', nField)) * fToModel);
        const double fY(
            nField < 0 ? 0.0 : o3tl::toDouble(o3tl::getToken(aChange, 0, ',', nField)) * fToModel);
        const bool bSixNumbers(nField >= 0);
        const sal_Int32 nContinuity(
            nField < 0 ? 0 : o3tl::toInt32(o3tl::getToken(aChange, 0, ',', nField)));

        if (!bSixNumbers || nField >= 0 || nPart < 0 || nPart > 2 || !std::isfinite(fX)
            || !std::isfinite(fY) || nPolygon >= aPath.count())
            continue;

        basegfx::B2DPolygon aPolygon(aPath.getB2DPolygon(nPolygon));
        if (nPoint >= aPolygon.count())
            continue;

        const basegfx::B2DPoint aWhereTo(fX, fY);

        // The client draws the curve at the point the way it says here, and that is the way the
        // model is made to hold it.
        const basegfx::B2VectorContinuity eWanted(lcl_continuityOf(nContinuity));

        if (0 == nPart)
        {
            // A weight is held as the way from its point to it, so both of them travel with the
            // point as it moves.
            aPolygon.setB2DPoint(nPoint, aWhereTo);
        }
        else
        {
            const bool bComingIn(1 == nPart);

            if (bComingIn)
                aPolygon.setPrevControlPoint(nPoint, aWhereTo);
            else
                aPolygon.setNextControlPoint(nPoint, aWhereTo);

            svx::vector::makeTheCurveRunThatWay(aPolygon, nPoint, eWanted, bComingIn);
        }

        aPath.setB2DPolygon(nPolygon, aPolygon);
    }

    // The last polygon first, so the indices of the ones still to look at stay.
    for (auto it = aTouched.rbegin(); it != aTouched.rend(); ++it)
    {
        const sal_uInt32 nPolygon(*it);
        const sal_uInt32 nLeft(aPath.getB2DPolygon(nPolygon).count());
        if (1 == nLeft)
        {
            SetLastExceptionMsg(u"A polygon of the path keeps two points at least"_ustr);
            return;
        }
        if (0 == nLeft)
            aPath.remove(nPolygon);
    }

    if (!aPath.count())
    {
        SetLastExceptionMsg(u"The path keeps one polygon at least"_ustr);
        return;
    }

    // A change that leaves every point where it was is no step to undo.
    if (aPath != pPathObject->GetPathPoly())
        lcl_changePath(*pPathObject, *oDescription, aPath);
}

/*
    Splits the open path of an object into two objects that meet at one of its points, so the
    point cannot be one of its ends. Only a path of one polygon with three points or more can be
    split. The second object takes nNewId, where it is not 0, and an id of its own otherwise.
*/
void COKitDocumentImpl::splitObjectPath(unsigned long long nObjectId, int nPolygon, int nPoint,
                                        unsigned long long nNewId)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::splitObjectPath");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    AnswerForTheObjects aAnswer(this, nObjectId);
    SetLastExceptionMsg();

    SdrPathObj* pPathObject = lcl_pathToChange(nObjectId);
    sal_uInt32 nPlace = 0;
    if (!pPathObject
        || !lcl_placeAmongAllPoints(pPathObject->GetPathPoly(), nPolygon, nPoint, nPlace))
        return;

    const basegfx::B2DPolyPolygon& rPath(pPathObject->GetPathPoly());
    const sal_uInt32 nCount(rPath.getB2DPolygon(0).count());
    if (rPath.count() != 1 || nCount < 3 || pPathObject->IsClosed() || nPlace == 0
        || nPlace + 1 >= nCount)
    {
        SetLastExceptionMsg(u"The path is not split at that point"_ustr);
        return;
    }

    const SdrPage* pPage = pPathObject->getSdrPageFromSdrObject();
    if (nNewId && pPage && pPage->FindObjectByUniqueID(nNewId))
    {
        SetLastExceptionMsg(u"Another object has the id the new one is to take"_ustr);
        return;
    }

    SdrObjList* pList = pPathObject->getParentSdrObjListFromSdrObject();
    if (!pList)
        return;

    SdrModel& rModel(pPathObject->getSdrModelFromSdrObject());
    rModel.BegUndo(SvxResId(STR_EditRipUp).replaceFirst("%1", pPathObject->TakeObjNameSingul()));
    rModel.AddUndo(rModel.GetSdrUndoFactory().CreateUndoGeoObject(*pPathObject));

    // The second object is the one object that splitting makes, so it takes the id given next.
    sal_uInt32 nNewStart = 0;
    UniqueID::giveNext(nNewId);
    rtl::Reference<SdrPathObj> pSecond = pPathObject->RipPoint(nPlace, nNewStart);
    UniqueID::giveNext(0);
    if (pSecond)
    {
        pList->InsertObject(pSecond.get(), pPathObject->GetOrdNum() + 1);
        rModel.AddUndo(SdrUndoFactory::CreateUndoNewObject(*pSecond));
    }

    rModel.EndUndo();
}

/*
    Closes the path of an object by adding an edge from its last point to its first, or opens it
    by removing that edge. A path can be closed only when one of its polygons has at least three
    points. Any closed path can be opened. A closed path of one polygon with three points or more
    can also be opened at the point nAtPoint of the polygon nAtPolygon, which becomes both of its
    ends, so no edge is lost.
*/
void COKitDocumentImpl::setObjectPathClosed(unsigned long long nObjectId, bool bClosed,
                                            int nAtPolygon, int nAtPoint)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::setObjectPathClosed");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    AnswerForTheObjects aAnswer(this, nObjectId);
    SetLastExceptionMsg();

    SdrPathObj* pPathObject = lcl_pathToChange(nObjectId);
    if (!pPathObject)
        return;

    if (nAtPolygon >= 0 || nAtPoint >= 0)
    {
        const basegfx::B2DPolyPolygon& rPath(pPathObject->GetPathPoly());
        sal_uInt32 nPlace = 0;
        if (bClosed || !pPathObject->IsClosed() || rPath.count() != 1
            || rPath.getB2DPolygon(0).count() < 3
            || !lcl_placeAmongAllPoints(rPath, nAtPolygon, nAtPoint, nPlace))
        {
            SetLastExceptionMsg(u"The path is not opened at that point"_ustr);
            return;
        }

        SdrModel& rModel(pPathObject->getSdrModelFromSdrObject());
        rModel.BegUndo(
            SvxResId(STR_EditRipUp).replaceFirst("%1", pPathObject->TakeObjNameSingul()));
        rModel.AddUndo(rModel.GetSdrUndoFactory().CreateUndoGeoObject(*pPathObject));
        // A closed path is opened at the point and makes no second object.
        sal_uInt32 nNewStart = 0;
        pPathObject->RipPoint(nPlace, nNewStart);
        rModel.EndUndo();
        return;
    }

    if (pPathObject->IsClosed() == bClosed)
        return;

    const basegfx::B2DPolyPolygon& rPath(pPathObject->GetPathPoly());
    bool bLongEnough = !bClosed;
    for (sal_uInt32 nPolygon = 0; nPolygon < rPath.count() && !bLongEnough; ++nPolygon)
    {
        // Points at the end that equal the first point do not count, because closing removes them.
        const basegfx::B2DPolygon& rPolygon(rPath.getB2DPolygon(nPolygon));
        sal_uInt32 nPoints(rPolygon.count());
        while (nPoints > 1 && rPolygon.getB2DPoint(nPoints - 1) == rPolygon.getB2DPoint(0))
            --nPoints;
        bLongEnough = nPoints >= 3;
    }

    if (!bLongEnough)
    {
        SetLastExceptionMsg(u"The path has too few points to be closed"_ustr);
        return;
    }

    SdrModel& rModel(pPathObject->getSdrModelFromSdrObject());
    rModel.BegUndo(SvxResId(bClosed ? STR_EditClosePath : STR_EditOpenPath)
                       .replaceFirst("%1", pPathObject->TakeObjNameSingul()));
    rModel.AddUndo(rModel.GetSdrUndoFactory().CreateUndoGeoObject(*pPathObject));
    pPathObject->ToggleClosed();
    rModel.EndUndo();
}

/*
    The mapping an object is described by to the client, which is the one it is given back as. For
    most objects that is what TRGetBaseGeometry answers. A measurement answers the upright box
    around its two points there, and reads a mapping it is given as the unit line onto the measured
    line, so it is described by that line mapping. Answers whether the object carries an outline of
    its own beside the mapping, as TRGetBaseGeometry does.
*/
static bool lcl_mappingOf(const SdrObject& rObject, basegfx::B2DHomMatrix& rMapping,
                          basegfx::B2DPolyPolygon& rOutline)
{
    if (const auto* pMeasurement = dynamic_cast<const SdrMeasureObj*>(&rObject))
    {
        rMapping = pMeasurement->GetLineMapping();
        return true;
    }

    return rObject.TRGetBaseGeometry(rMapping, rOutline);
}

/*
    A part of a chart active in place is moved and resized by the chart, as its own drag does it.
    The chart gets the box the part has on the chart's page and the box the mapping wanted gives
    it there, and changes what it marks for the part by the same move and resize. A change of
    size of less than one unit comes from the way there and back and is no resize. A pie segment
    is given the offset out of its pie instead.
*/
static void lcl_changeChartPart(SfxViewShell& rViewShell, const SdrObject& rPart,
                                const basegfx::B2DHomMatrix& rWanted)
{
    const std::optional<basegfx::B2DHomMatrix> oMapping(svx::vector::chartMappingOf(rPart));
    if (!oMapping)
        return;

    basegfx::B2DHomMatrix aOfThePart;
    basegfx::B2DPolyPolygon aOutline;
    lcl_mappingOf(rPart, aOfThePart, aOutline);
    basegfx::B2DHomMatrix aBack(*oMapping);
    aBack.invert();

    basegfx::B2DRange aFrom(0.0, 0.0, 1.0, 1.0);
    aFrom.transform(aOfThePart);
    basegfx::B2DRange aTo(0.0, 0.0, 1.0, 1.0);
    aTo.transform(aBack * rWanted);

    const sal_Int32 nFromWidth(basegfx::fround(aFrom.getWidth()));
    const sal_Int32 nFromHeight(basegfx::fround(aFrom.getHeight()));
    sal_Int32 nToWidth(basegfx::fround(aTo.getWidth()));
    sal_Int32 nToHeight(basegfx::fround(aTo.getHeight()));
    if (std::abs(nToWidth - nFromWidth) <= 1 && std::abs(nToHeight - nFromHeight) <= 1)
    {
        nToWidth = nFromWidth;
        nToHeight = nFromHeight;
    }

    KitChartHelper aChart(&rViewShell);
    if (!aChart.GetWindow())
        return;

    // a pie segment goes out of its pie along its own line: the move of its box is laid onto
    // that line, and the chart is given what that changes of the offset, as a share of the whole
    // way; the chart adds it to the offset it holds
    if (const auto oLine = svx::vector::chartDragLineOf(rPart))
    {
        const basegfx::B2DVector aWay(oLine->mfX, oLine->mfY);
        const double fWayLength(aWay.scalar(aWay));
        if (fWayLength <= 0.0)
            return;
        const basegfx::B2DVector aMoved(aTo.getCenter() - aFrom.getCenter());
        const double fOffsetBy(aWay.scalar(aMoved) / fWayLength);
        if (fOffsetBy == 0.0)
            return;
        aChart.Dispatch(u".uno:KitTransform"_ustr,
                        comphelper::InitPropertySequence(
                            { { u"Action"_ustr, cpo::uno::Any(u"PieSegmentDragging"_ustr) },
                              { u"OffsetBy"_ustr, cpo::uno::Any(fOffsetBy) } }));
        return;
    }

    aChart.Dispatch(
        u".uno:KitTransform"_ustr,
        comphelper::InitPropertySequence({
            { u"PartFromX"_ustr, cpo::uno::Any(sal_Int32(basegfx::fround(aFrom.getMinX()))) },
            { u"PartFromY"_ustr, cpo::uno::Any(sal_Int32(basegfx::fround(aFrom.getMinY()))) },
            { u"PartFromWidth"_ustr, cpo::uno::Any(nFromWidth) },
            { u"PartFromHeight"_ustr, cpo::uno::Any(nFromHeight) },
            { u"PartToX"_ustr, cpo::uno::Any(sal_Int32(basegfx::fround(aTo.getMinX()))) },
            { u"PartToY"_ustr, cpo::uno::Any(sal_Int32(basegfx::fround(aTo.getMinY()))) },
            { u"PartToWidth"_ustr, cpo::uno::Any(nToWidth) },
            { u"PartToHeight"_ustr, cpo::uno::Any(nToHeight) },
        }));
}

/*
    The points the object of that id on the page the view shows holds for a connector to tie
    itself to, and that object. Null where the view does not edit, where it shows no page, where
    no object there has that id, where the object is not one the view can mark, or where the
    object holds no such points, as a connector does not. The last error then says which of these
    it was, but for a view that does not edit.
*/
static SdrGluePointList* lcl_gluePointsOf(unsigned long long nObjectId, SdrObject*& rpObject)
{
    if (SfxViewShell::IsCurrentKitViewReadOnly())
        return nullptr;

    SfxViewShell* pViewShell = SfxViewShell::Current();
    SdrView* pView = pViewShell ? pViewShell->GetDrawView() : nullptr;
    SdrPageView* pPageView = pView ? pView->GetSdrPageView() : nullptr;
    const SdrPage* pPage = pPageView ? pPageView->GetPage() : nullptr;

    if (!pPage)
    {
        SetLastExceptionMsg(u"The view shows no page to change a point on"_ustr);
        return nullptr;
    }

    rpObject = pPage->FindObjectByUniqueID(nObjectId);
    if (rpObject && !lcl_viewReaches(*pPageView, *rpObject))
        return nullptr;

    SdrGluePointList* pGluePoints = rpObject ? rpObject->ForceGluePointList() : nullptr;
    if (!pGluePoints)
        SetLastExceptionMsg(u"No object of that id holds points for a connector"_ustr);

    return pGluePoints;
}

/*
    The point of that glue id of the object of that id, and that object. A glue id is the number a
    point keeps on its object, the one the render geometry reports. Null where there is no such
    point, or where the shape makes the point from its own geometry. A point the shape makes is
    laid out again with the shape, so only a point someone added can be changed. The last error
    then says which of these it was.
*/
static SdrGluePoint* lcl_addedGluePoint(unsigned long long nObjectId, int nGlueId,
                                        SdrObject*& rpObject)
{
    SdrGluePointList* pGluePoints = lcl_gluePointsOf(nObjectId, rpObject);
    if (!pGluePoints)
        return nullptr;

    const sal_uInt16 nPlace(nGlueId < 0 || nGlueId > SAL_MAX_UINT16
                                ? SDRGLUEPOINT_NOTFOUND
                                : pGluePoints->FindGluePoint(static_cast<sal_uInt16>(nGlueId)));
    if (nPlace == SDRGLUEPOINT_NOTFOUND)
    {
        SetLastExceptionMsg(u"No object of that id has a point of that glue id"_ustr);
        return nullptr;
    }

    SdrGluePoint& rGluePoint = (*pGluePoints)[nPlace];
    if (!rGluePoint.IsUserDefined())
    {
        SetLastExceptionMsg(
            u"That point comes from the shape's geometry and cannot be changed"_ustr);
        return nullptr;
    }

    return &rGluePoint;
}

/// The place on the page of a place given on the object, 0 and 0 being its upper left corner and
/// 1 and 1 its lower right one, through the object's own mapping.
static Point lcl_onThePage(const SdrObject& rObject, double fX, double fY)
{
    basegfx::B2DHomMatrix aOfTheObject;
    basegfx::B2DPolyPolygon aOutline;
    lcl_mappingOf(rObject, aOfTheObject, aOutline);

    const basegfx::B2DPoint aOnThePage(aOfTheObject * basegfx::B2DPoint(fX, fY));
    return Point(basegfx::fround<tools::Long>(aOnThePage.getX()),
                 basegfx::fround<tools::Long>(aOnThePage.getY()));
}

/*
    Changes the point of that glue id of the object of that id, as one step to undo. The
    description of the step names the object where it holds %1. A point the shape makes from its
    own geometry stays as it is.
*/
static void lcl_changeAddedGluePoint(
    unsigned long long nObjectId, int nGlueId, TranslateId pUndo,
    const std::function<void(SdrGluePoint& rGluePoint, const SdrObject& rObject)>& rChange)
{
    SdrObject* pObject = nullptr;
    SdrGluePoint* pGluePoint = lcl_addedGluePoint(nObjectId, nGlueId, pObject);
    if (!pGluePoint)
        return;

    SdrModel& rModel(pObject->getSdrModelFromSdrObject());
    rModel.BegUndo(SvxResId(pUndo).replaceFirst("%1", pObject->TakeObjNameSingul()));
    rModel.AddUndo(rModel.GetSdrUndoFactory().CreateUndoGeoObject(*pObject));
    rChange(*pGluePoint, *pObject);
    pObject->SetChanged();
    pObject->BroadcastObjectChange();
    rModel.EndUndo();
}

/*
    Moves one of the points a drawing object was given for a connector to tie itself to. The place
    is given on the object, 0 and 0 being its upper left corner and 1 and 1 its lower right one,
    which is how such a point travels to the client. The object holds it either as a share of its
    own size or as a distance of its own, and it keeps the way it holds it.
*/
void COKitDocumentImpl::setObjectGluePoint(unsigned long long nObjectId, int nGlueId,
                                           double fX, double fY)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::setObjectGluePoint");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    AnswerForTheObjects aAnswer(this, nObjectId);
    SetLastExceptionMsg();

    lcl_changeAddedGluePoint(nObjectId, nGlueId, STR_DragMethMove,
                             [fX, fY](SdrGluePoint& rGluePoint, const SdrObject& rObject) {
                                 rGluePoint.SetAbsolutePos(lcl_onThePage(rObject, fX, fY),
                                                           rObject);
                             });
}

/*
    Gives a drawing object a new point for a connector to tie itself to, with that glue id, at a
    place given on the object as for setObjectGluePoint. The new point is held as a share of the
    size of the object and lets a connector leave it whichever way suits the connector. A glue id
    from 1 to 65534 that no other point of the object has is the new point's. Any other one
    changes nothing. The list gives a point it is not told the id of the one after its highest
    id, so the highest one stays free for that.
*/
void COKitDocumentImpl::insertObjectGluePoint(unsigned long long nObjectId, int nGlueId,
                                              double fX, double fY)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::insertObjectGluePoint");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    AnswerForTheObjects aAnswer(this, nObjectId);
    SetLastExceptionMsg();

    SdrObject* pObject = nullptr;
    SdrGluePointList* pGluePoints = lcl_gluePointsOf(nObjectId, pObject);
    if (!pGluePoints)
        return;

    if (nGlueId < 1 || nGlueId >= SAL_MAX_UINT16
        || pGluePoints->FindGluePoint(static_cast<sal_uInt16>(nGlueId)) != SDRGLUEPOINT_NOTFOUND)
    {
        SetLastExceptionMsg(u"The object cannot give a new point that glue id"_ustr);
        return;
    }

    SdrModel& rModel(pObject->getSdrModelFromSdrObject());
    rModel.BegUndo(SvxResId(STR_DragInsertGluePoint).replaceFirst("%1",
                                                                  pObject->TakeObjNameSingul()));
    rModel.AddUndo(rModel.GetSdrUndoFactory().CreateUndoGeoObject(*pObject));
    // The list keeps a glue id that no point has, and it puts the point in the order of the ids.
    SdrGluePoint aNew;
    aNew.SetId(static_cast<sal_uInt16>(nGlueId));
    const sal_uInt16 nPlace = pGluePoints->Insert(aNew);
    (*pGluePoints)[nPlace].SetAbsolutePos(lcl_onThePage(*pObject, fX, fY), *pObject);
    pObject->SetChanged();
    pObject->BroadcastObjectChange();
    rModel.EndUndo();
}

/// Takes the point of that glue id that a drawing object was given for a connector away.
void COKitDocumentImpl::deleteObjectGluePoint(unsigned long long nObjectId, int nGlueId)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::deleteObjectGluePoint");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    AnswerForTheObjects aAnswer(this, nObjectId);
    SetLastExceptionMsg();

    SdrObject* pObject = nullptr;
    if (!lcl_addedGluePoint(nObjectId, nGlueId, pObject))
        return;
    // A shape that makes points from its own geometry lays its list out again each time it is
    // asked for it, so the point is found again in the list it is taken out of.
    SdrGluePointList* pGluePoints = pObject->ForceGluePointList();
    const sal_uInt16 nPlace(pGluePoints->FindGluePoint(static_cast<sal_uInt16>(nGlueId)));

    SdrModel& rModel(pObject->getSdrModelFromSdrObject());
    rModel.BegUndo(SvxResId(STR_EditDelete).replaceFirst("%1", pObject->TakeObjNameSingul()));
    rModel.AddUndo(rModel.GetSdrUndoFactory().CreateUndoGeoObject(*pObject));
    pGluePoints->Delete(nPlace);
    pObject->SetChanged();
    pObject->BroadcastObjectChange();
    rModel.EndUndo();
}

/*
    Sets the way a connector leaves a drawing object at one of the points the object was given.
    The names are the ones the render geometry reports a way out by, and "smart" lets the
    connector leave whichever way suits it.
*/
void COKitDocumentImpl::setObjectGluePointWayOut(unsigned long long nObjectId, int nGlueId,
                                                 const char* pWayOut)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::setObjectGluePointWayOut");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    AnswerForTheObjects aAnswer(this, nObjectId);
    SetLastExceptionMsg();

    static const std::map<std::string_view, SdrEscapeDirection> aWaysOut{
        { "smart", SdrEscapeDirection::SMART },
        { "left", SdrEscapeDirection::LEFT },
        { "right", SdrEscapeDirection::RIGHT },
        { "top", SdrEscapeDirection::TOP },
        { "bottom", SdrEscapeDirection::BOTTOM },
        { "horizontal", SdrEscapeDirection::HORZ },
        { "vertical", SdrEscapeDirection::VERT },
    };

    const auto aWayOut = aWaysOut.find(pWayOut ? std::string_view(pWayOut) : std::string_view());
    if (aWayOut == aWaysOut.end())
    {
        SetLastExceptionMsg(u"A point has no way out of that name"_ustr);
        return;
    }

    const SdrEscapeDirection eWayOut = aWayOut->second;
    lcl_changeAddedGluePoint(nObjectId, nGlueId, STR_EditSetGlueEscDir,
                             [eWayOut](SdrGluePoint& rGluePoint, const SdrObject&) {
                                 rGluePoint.SetEscDir(eWayOut);
                             });
}

/*
    Sets what one of the points a drawing object was given is anchored to. "none" makes the point
    keep its share of the size of the object. The other names are the nine of the align attribute
    of ODF: the point keeps its distance from that corner, the middle of that side, or the middle
    of the object when the object changes size. A point that keeps its share is measured from the
    middle, which is how a document holds it. The point stays where it is on the page.
*/
void COKitDocumentImpl::setObjectGluePointAnchor(unsigned long long nObjectId, int nGlueId,
                                                 const char* pAnchor)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::setObjectGluePointAnchor");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    AnswerForTheObjects aAnswer(this, nObjectId);
    SetLastExceptionMsg();

    struct Anchor
    {
        bool mbShareOfTheSize;
        SdrAlign meAcross;
        SdrAlign meDown;
    };
    static const std::map<std::string_view, Anchor> aAnchors{
        { "none", { true, SdrAlign::HORZ_CENTER, SdrAlign::VERT_CENTER } },
        { "top-left", { false, SdrAlign::HORZ_LEFT, SdrAlign::VERT_TOP } },
        { "top", { false, SdrAlign::HORZ_CENTER, SdrAlign::VERT_TOP } },
        { "top-right", { false, SdrAlign::HORZ_RIGHT, SdrAlign::VERT_TOP } },
        { "left", { false, SdrAlign::HORZ_LEFT, SdrAlign::VERT_CENTER } },
        { "center", { false, SdrAlign::HORZ_CENTER, SdrAlign::VERT_CENTER } },
        { "right", { false, SdrAlign::HORZ_RIGHT, SdrAlign::VERT_CENTER } },
        { "bottom-left", { false, SdrAlign::HORZ_LEFT, SdrAlign::VERT_BOTTOM } },
        { "bottom", { false, SdrAlign::HORZ_CENTER, SdrAlign::VERT_BOTTOM } },
        { "bottom-right", { false, SdrAlign::HORZ_RIGHT, SdrAlign::VERT_BOTTOM } },
    };

    const auto aAnchor = aAnchors.find(pAnchor ? std::string_view(pAnchor) : std::string_view());
    if (aAnchor == aAnchors.end())
    {
        SetLastExceptionMsg(u"A point has no anchor of that name"_ustr);
        return;
    }

    const Anchor aTo = aAnchor->second;
    lcl_changeAddedGluePoint(nObjectId, nGlueId,
                             aTo.mbShareOfTheSize ? STR_EditSetGluePercent : STR_EditSetGlueAlign,
                             [aTo](SdrGluePoint& rGluePoint, const SdrObject& rObject) {
                                 const Point aOnThePage(rGluePoint.GetAbsolutePos(rObject));
                                 rGluePoint.SetPercent(aTo.mbShareOfTheSize);
                                 rGluePoint.SetHorzAlign(aTo.meAcross);
                                 rGluePoint.SetVertAlign(aTo.meDown);
                                 rGluePoint.SetAbsolutePos(aOnThePage, rObject);
                             });
}

/*
    The same mapping with its shear turned over. The base geometry of an object holds the shear
    one way and the object lays itself out with it the other way round, so whoever crosses between
    the two goes through here. A mapping without shear comes back as it went in.
*/
static basegfx::B2DHomMatrix lcl_turnTheShearOver(const basegfx::B2DHomMatrix& rMatrix)
{
    basegfx::B2DTuple aScale;
    basegfx::B2DTuple aTranslate;
    double fRotate(0.0);
    double fShearX(0.0);
    rMatrix.decompose(aScale, aTranslate, fRotate, fShearX);

    if (basegfx::fTools::equalZero(fShearX))
        return rMatrix;

    return basegfx::utils::createScaleShearXRotateTranslateB2DHomMatrix(aScale, -fShearX, fRotate,
                                                                        aTranslate);
}

/*
    Lays a change over drawing objects: the client works out what a drag does and hands over the
    change itself, rather than asking for a handle to be moved. Every object keeps what it is and
    only its place, its size, its turn and its shear follow the change, all of it in one step to
    undo.
*/
/*
    A turn in 3D: per object its id and its new 3D transform, sixteen numbers row by row as the
    records write it. As when the office's own 3D turn ends, all of them change in one step to
    undo, and the root scene takes its 2D size again from what it holds after each change.
    That size moves every 3D object of the scene on the slide, so all of them are answered for.
*/
/// The 3D object that stands at the same place in the copy a drag of the client runs on, where
/// the view holds a copy of the root scene of the object; else null.
static E3dObject* lcl_copyIn3D(const SdrView& rView, const E3dObject& rObject)
{
    const E3dScene* pRoot = rObject.getRootE3dSceneFromE3dObject();
    SdrObject* pCopy = pRoot ? rView.GetInteractionClone(pRoot->GetUniqueID()) : nullptr;
    if (!pCopy)
        return nullptr;

    // the places from the object up to the root scene, which the copy holds the same way
    std::vector<size_t> aPlaces;
    for (const SdrObject* pAt = &rObject; pAt != pRoot;
         pAt = pAt->getParentSdrObjectFromSdrObject())
    {
        if (!pAt)
            return nullptr;
        aPlaces.push_back(pAt->GetOrdNum());
    }
    for (auto aPlace = aPlaces.rbegin(); aPlace != aPlaces.rend(); ++aPlace)
    {
        const SdrObjList* pList = pCopy->GetSubList();
        if (!pList || *aPlace >= pList->GetObjCount())
            return nullptr;
        pCopy = pList->GetObj(*aPlace);
    }
    return DynCastE3dObject(pCopy);
}

static void lcl_turnIn3D(const SdrPage& rPage, const SdrPageView& rPageView, const SdrView& rView,
                         std::string_view aMappings, AnswerForTheObjects& rAnswer)
{
    SdrModel* pModel = nullptr;
    std::vector<const E3dScene*> aScenes;

    for (sal_Int32 nAt = 0; nAt >= 0;)
    {
        const std::string_view aOne(o3tl::getToken(aMappings, 0, ';', nAt));
        if (aOne.empty())
            continue;

        sal_Int32 nField = 0;
        const OString aId(o3tl::getToken(aOne, 0, ',', nField));
        basegfx::B3DHomMatrix aTransform;
        bool bWhole = true;
        for (sal_uInt16 nRow = 0; nRow < 4 && bWhole; ++nRow)
            for (sal_uInt16 nColumn = 0; nColumn < 4 && bWhole; ++nColumn)
            {
                bWhole = nField >= 0;
                if (bWhole)
                    aTransform.set(nRow, nColumn,
                                   o3tl::toDouble(o3tl::getToken(aOne, 0, ',', nField)));
            }

        E3dObject* pObject = bWhole ? DynCastE3dObject(rPage.FindObjectByUniqueID(aId.toUInt64()))
                                    : nullptr;
        // a place held fast is not turned either, as with a 2D turn
        if (!pObject || !lcl_viewReaches(rPageView, *pObject) || pObject->IsMoveProtect())
            continue;

        // while a drag of the client runs on a copy of the scene, the change goes to the copy,
        // which no undo, no answer and no other view knows of
        if (E3dObject* pCopy = lcl_copyIn3D(rView, *pObject))
        {
            {
                E3DModifySceneSnapRectUpdater aUpdater(pCopy);
                pCopy->SetTransform(aTransform);
            }
            if (E3dScene* pScene = pCopy->getRootE3dSceneFromE3dObject())
            {
                pScene->SetBoundAndSnapRectsDirty();
                pScene->ActionChanged();
            }
            continue;
        }

        if (!pModel)
        {
            pModel = &pObject->getSdrModelFromSdrObject();
            pModel->BegUndo(SvxResId(RID_SVX_3D_UNDO_ROTATE));
        }

        const basegfx::B3DHomMatrix aWas(pObject->GetTransform());
        {
            E3DModifySceneSnapRectUpdater aUpdater(pObject);
            pObject->SetTransform(aTransform);
        }
        if (pModel->IsUndoEnabled())
            pModel->AddUndo(std::make_unique<E3dRotateUndoAction>(*pObject, aWas, aTransform));

        if (const E3dScene* pScene = pObject->getRootE3dSceneFromE3dObject();
            pScene && std::find(aScenes.begin(), aScenes.end(), pScene) == aScenes.end())
            aScenes.push_back(pScene);
    }

    if (pModel)
        pModel->EndUndo();

    for (const E3dScene* pScene : aScenes)
    {
        rAnswer.add(pScene->GetUniqueID());
        if (const SdrObjList* pList = pScene->GetSubList())
            for (SdrObjListIter aIter(pList, SdrIterMode::DeepWithGroups); aIter.IsMore();)
                rAnswer.add(aIter.Next()->GetUniqueID());
    }
}

/// The object is laid out again: a copy a drag runs on is drawn anew, and whoever holds an object
/// of the model is told that it changed.
static void lcl_tellItChanged(SdrObject& rObject, bool bACopy)
{
    if (bACopy)
    {
        rObject.SetBoundAndSnapRectsDirty();
        rObject.ActionChanged();
        return;
    }
    rObject.SetChanged();
    rObject.BroadcastObjectChange();
}

void COKitDocumentImpl::setObjectTransform(const char* pMappings,
                                           const char* pWhat)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::setObjectTransform");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    AnswerForTheObjects aAnswer(this);
    SetLastExceptionMsg();

    if (SfxViewShell::IsCurrentKitViewReadOnly())
        return;

    SfxViewShell* pViewShell = SfxViewShell::Current();
    SdrView* pView = pViewShell ? pViewShell->GetDrawView() : nullptr;
    SdrPageView* pPageView = pView ? pView->GetSdrPageView() : nullptr;
    const SdrPage* pPage = pPageView ? pPageView->GetPage() : nullptr;

    if (!pPage)
    {
        SetLastExceptionMsg(u"The view shows no page to change an object on"_ustr);
        return;
    }

    // a drag that ended with Ctrl held is named "<kind>+copy": the objects are copied first and
    // the copies are changed, as the office's drag with copy does
    // only where the option "copy when moving" of Impress or Draw is on, as in the office
    OString aWhat(pWhat ? pWhat : "");
    if (aWhat == "turn3d")
    {
        lcl_turnIn3D(*pPage, *pPageView, *pView, pMappings ? pMappings : "", aAnswer);
        return;
    }

    // while an object is active in place, what is changed are its parts, which are not copied
    SfxInPlaceClient* pInPlace(pViewShell->GetIPClient());
    const bool bInPlace(pInPlace && pInPlace->IsObjectInPlaceActive());
    const bool bCopy(aWhat.endsWith("+copy"_ostr, &aWhat) && !bInPlace
                     && (getDocumentType() == COKitDocumentType::DRAWING
                             ? officecfg::Office::Draw::Misc::CopyWhileMoving::get()
                             : officecfg::Office::Impress::Misc::CopyWhileMoving::get()));
    const TranslateId aStep(aWhat == "turn"    ? STR_DragMethRotate
                            : aWhat == "scale" ? STR_DragMethResize
                            : aWhat == "shear" ? STR_DragMethShear
                                               : STR_DragMethMove);

    // The mappings arrive in twips and the model holds the page in its own unit. A mapping takes
    // the object's own square, which has no unit of its own, so all six numbers are lengths.
    const double fToModel(o3tl::convert(1.0, o3tl::Length::twip, o3tl::Length::mm100));

    SdrModel* pModel = nullptr;
    bool bBegun = false;
    // a part of an object active in place, which that object changes itself
    bool bPartChanged = false;
    // a mapping went to a copy a drag of the client runs on
    bool bOnCopies = false;
    // a shape added to an object active in place, changed here
    const SdrObject* pChanged = nullptr;

    /*
        The objects marked are the ones the client has selected. They are copied the way the office
        copies them, connectors tied to them included, and the copies come marked in the same order
        as the objects they copy. Each object is paired with its copy, the members of a group with
        the members of the copy, so that the mapping named for an object goes to its copy.
    */
    std::unordered_map<const SdrObject*, SdrObject*> aCopyOf;
    if (bCopy)
    {
        const SdrMarkList& rMarked(pView->GetMarkedObjectList());
        rMarked.ForceSort();
        std::vector<SdrObject*> aOriginals;
        for (size_t nMark = 0; nMark < rMarked.GetMarkCount(); ++nMark)
            aOriginals.push_back(rMarked.GetMark(nMark)->GetMarkedSdrObj());

        if (aOriginals.empty())
        {
            SetLastExceptionMsg(u"Nothing is marked to copy"_ustr);
            return;
        }

        pModel = &aOriginals.front()->getSdrModelFromSdrObject();
        pModel->BegUndo(SvxResId(aStep) + " " + SvxResId(STR_EditWithCopy));
        bBegun = true;

        pView->CopyMarkedObj();

        const SdrMarkList& rCopies(pView->GetMarkedObjectList());
        rCopies.ForceSort();
        const auto pairUp = [&aCopyOf](const auto& rSelf, const SdrObject* pFrom, SdrObject* pTo) -> void
        {
            aCopyOf[pFrom] = pTo;
            const SdrObjList* pFromList(pFrom->GetSubList());
            const SdrObjList* pToList(pTo->GetSubList());
            if (!pFromList || !pToList)
                return;
            const size_t nCount(std::min(pFromList->GetObjCount(), pToList->GetObjCount()));
            for (size_t nAt = 0; nAt < nCount; ++nAt)
                rSelf(rSelf, pFromList->GetObj(nAt), pToList->GetObj(nAt));
        };
        const size_t nPairs(std::min(aOriginals.size(), rCopies.GetMarkCount()));
        for (size_t nAt = 0; nAt < nPairs; ++nAt)
            pairUp(pairUp, aOriginals[nAt], rCopies.GetMark(nAt)->GetMarkedSdrObj());
    }

    const OString aAll(pMappings ? pMappings : "");
    for (sal_Int32 nAt = 0; nAt >= 0;)
    {
        const OString aOne(aAll.getToken(0, ';', nAt));
        if (aOne.isEmpty())
            continue;

        sal_Int32 nField = 0;
        const OString aId(aOne.getToken(0, ',', nField));
        double aNumber[6] = { 1.0, 0.0, 0.0, 1.0, 0.0, 0.0 };
        bool bWholeMapping = true;

        for (double& rNumber : aNumber)
        {
            if (nField < 0)
            {
                bWholeMapping = false;
                break;
            }

            rNumber = o3tl::toDouble(o3tl::getToken(aOne, 0, ',', nField)) * fToModel;
        }

        /*
            A part the chart names is changed by the chart. A shape someone added to it is a
            drawing object on the chart's page, changed here as one on the slide, with the
            mapping taken back from the chart's window onto that page.
        */
        SdrObject* pAdded = nullptr;
        basegfx::B2DHomMatrix aOntoTheChart;
        if (bWholeMapping && bInPlace)
        {
            if (SdrObject* pPart = svx::vector::chartPartById(aId.toUInt64()))
            {
                const std::optional<basegfx::B2DHomMatrix> oMapping(
                    svx::vector::chartMappingOf(*pPart));
                if (svx::vector::chartPartNameOf(*pPart).isEmpty() && oMapping)
                {
                    pAdded = pPart;
                    aOntoTheChart = *oMapping;
                    aOntoTheChart.invert();
                }
                else
                {
                    bPartChanged = true;
                    lcl_changeChartPart(*pViewShell, *pPart,
                                        basegfx::B2DHomMatrix(aNumber[0], aNumber[2], aNumber[4],
                                                              aNumber[1], aNumber[3], aNumber[5]));
                    continue;
                }
            }
        }

        SdrObject* pObject = pAdded;
        if (!pObject && bWholeMapping)
        {
            pObject = pPage->FindObjectByUniqueID(aId.toUInt64());
            if (pObject && !lcl_viewReaches(*pPageView, *pObject))
                continue;
        }
        // while a drag of the client runs on copies, the mapping goes to the copy, which no undo,
        // no answer and no other view knows of
        SdrObject* pDragCopy = pObject ? pView->GetInteractionClone(aId.toUInt64()) : nullptr;
        const bool bOnACopy(pDragCopy != nullptr);
        if (bOnACopy)
        {
            pObject = pDragCopy;
            bOnCopies = true;
        }
        if (pObject && bCopy && !bOnACopy)
        {
            // an object without a copy, a connector tied to what is copied for one, is laid out
            // by the copies it is tied to
            const auto aCopy(aCopyOf.find(pObject));
            pObject = aCopy == aCopyOf.end() ? nullptr : aCopy->second;
        }
        if (!pObject)
            continue;
        if (!bOnACopy)
            aAnswer.add(pObject->GetUniqueID());

        const basegfx::B2DHomMatrix aWanted(
            aOntoTheChart
            * basegfx::B2DHomMatrix(aNumber[0], aNumber[2], aNumber[4], aNumber[1], aNumber[3],
                                    aNumber[5]));
        if (pAdded)
            pChanged = pAdded;

        basegfx::B2DHomMatrix aOfTheObject;
        basegfx::B2DPolyPolygon aOutline;
        const bool bCarriesItsOwnOutline(lcl_mappingOf(*pObject, aOfTheObject, aOutline));

        /*
            An object holds the shear the other way round from the way it is drawn, and the
            mapping arrives in the way it is drawn, so it is turned over before the object is
            given it.
        */
        basegfx::B2DHomMatrix aReached(lcl_turnTheShearOver(aWanted));

        /*
            What the object allows is asked before anything is done to it, as the office's own
            view asks before a drag: a move where its place is held fast, a resize where its size
            is held fast or where it allows none, a resize with two different factors where it
            allows a resize in ratio only, a turn or a mirror where it says it cannot be turned or
            its place is held fast, and a shear where it cannot be sheared or its size is held
            fast, are refused, but for a scale past the other side, see below. The client keeps
            to the same rules while a drag runs, so a mapping refused here is one that was not
            meant.
        */
        {
            /*
                A member of a diagram is held fast by the diagram, as bookkeeping of its own, so
                that its layout alone places the member. A change of the diagram names all its
                members, so what the diagram allows is what counts for each of them, as the
                office's own view asks the diagram it marks.
            */
            const SdrObject* pAsked(pObject);
            for (const SdrObject* pAbove = pObject->getParentSdrObjectFromSdrObject(); pAbove;
                 pAbove = pAbove->getParentSdrObjectFromSdrObject())
            {
                if (pAbove->isDiagram())
                    pAsked = pAbove;
            }

            SdrObjTransformInfoRec aAllows;
            pAsked->TakeObjInfo(aAllows);

            basegfx::B2DTuple aScaleWas;
            basegfx::B2DTuple aScaleBecomes;
            basegfx::B2DTuple aTranslateWas;
            basegfx::B2DTuple aTranslateBecomes;
            double fRotateWas(0.0);
            double fRotateBecomes(0.0);
            double fShearWas(0.0);
            double fShearBecomes(0.0);
            aOfTheObject.decompose(aScaleWas, aTranslateWas, fRotateWas, fShearWas);
            aReached.decompose(aScaleBecomes, aTranslateBecomes, fRotateBecomes, fShearBecomes);

            bool bTurns(!basegfx::fTools::equal(
                basegfx::normalizeToRange(fRotateWas, 2.0 * M_PI),
                basegfx::normalizeToRange(fRotateBecomes, 2.0 * M_PI), 0.0001));
            // A mapping that turns the object over has a determinant below zero.
            const auto determinantOf = [](const basegfx::B2DHomMatrix& rMatrix) {
                return rMatrix.get(0, 0) * rMatrix.get(1, 1)
                       - rMatrix.get(0, 1) * rMatrix.get(1, 0);
            };
            bool bTurnsOver((determinantOf(aOfTheObject) < 0.0)
                            != (determinantOf(aReached) < 0.0));
            bool bShears(!basegfx::fTools::equal(fShearWas, fShearBecomes, 0.0001));

            const bool bPlaceHeldFast(pAsked->IsMoveProtect());
            const bool bSizeHeldFast(pAsked->IsResizeProtect());

            // a scale may take an object past its other side, as the office's resize does. an
            // upright one that cannot be mirrored is laid out upright over the same place then
            if (aWhat == "scale" && (bTurnsOver || bTurns) && !aAllows.bMirrorFreeAllowed
                && basegfx::fTools::equalZero(fRotateWas) && basegfx::fTools::equalZero(fShearWas))
            {
                basegfx::B2DRange aPlace(0.0, 0.0, 1.0, 1.0);
                aPlace.transform(aReached);
                aReached = basegfx::utils::createScaleTranslateB2DHomMatrix(
                    aPlace.getWidth(), aPlace.getHeight(), aPlace.getMinX(), aPlace.getMinY());
                bTurns = false;
                bTurnsOver = false;
                bShears = false;
                aReached.decompose(aScaleBecomes, aTranslateBecomes, fRotateBecomes, fShearBecomes);
            }

            /*
                The size is the length of the object's two sides: the side across and the side
                down, as the mapping lays them on the page. A shear that keeps both sides as long
                as they were keeps the size, although the height at a right angle to the side
                across becomes smaller. A length has no sign, so a mirror keeps the size too.
            */
            const auto lengthOfTheSide
                = [](const basegfx::B2DHomMatrix& rMatrix, sal_uInt16 nSide) {
                      return std::hypot(rMatrix.get(0, nSide), rMatrix.get(1, nSide));
                  };
            const double fAcrossWas(lengthOfTheSide(aOfTheObject, 0));
            const double fDownWas(lengthOfTheSide(aOfTheObject, 1));
            const double fAcrossBecomes(lengthOfTheSide(aReached, 0));
            const double fDownBecomes(lengthOfTheSide(aReached, 1));
            const bool bResizes(!basegfx::fTools::equal(fAcrossWas, fAcrossBecomes, 0.5)
                                || !basegfx::fTools::equal(fDownWas, fDownBecomes, 0.5));
            // A resize in ratio keeps the two factors the same, where the size allows it.
            const bool bResizesInRatio(
                bResizes
                && (basegfx::fTools::equalZero(fAcrossWas) || basegfx::fTools::equalZero(fDownWas)
                    || basegfx::fTools::equal(fAcrossBecomes / fAcrossWas,
                                              fDownBecomes / fDownWas, 0.001)));
            const bool bMoves(
                !basegfx::fTools::equal(aTranslateWas.getX(), aTranslateBecomes.getX(), 0.5)
                || !basegfx::fTools::equal(aTranslateWas.getY(), aTranslateBecomes.getY(), 0.5));

            // A resize moves the corner the object is placed by as well, so only a mapping that
            // moves the object and changes nothing else counts as a move here, as the office's
            // own view lets a resize move the corner of an object whose place is held fast.
            if (bMoves && !bResizes && !bTurns && !bShears
                && (!aAllows.bMoveAllowed || bPlaceHeldFast))
            {
                SetLastExceptionMsg(u"The object cannot be moved"_ustr);
                SAL_WARN("sd", "setobjecttransform left the object alone: it cannot be moved");
                continue;
            }
            if (bResizes
                && (bSizeHeldFast || !aAllows.bResizePropAllowed
                    || (!bResizesInRatio && !aAllows.bResizeFreeAllowed)))
            {
                SetLastExceptionMsg(u"The object cannot be resized"_ustr);
                SAL_WARN("sd", "setobjecttransform left the object alone: it cannot be resized");
                continue;
            }
            if (bTurns && (!aAllows.bRotateFreeAllowed || bPlaceHeldFast))
            {
                SetLastExceptionMsg(u"The object cannot be turned"_ustr);
                SAL_WARN("sd", "setobjecttransform left the object alone: it cannot be turned");
                continue;
            }
            if (bTurnsOver && (!aAllows.bMirrorFreeAllowed || bPlaceHeldFast))
            {
                SetLastExceptionMsg(u"The object cannot be turned over"_ustr);
                SAL_WARN("sd",
                         "setobjecttransform left the object alone: it cannot be turned over");
                continue;
            }
            // A mapping that brings a shear in is refused by an object that cannot hold one. A
            // resize of such an object in its own frame has none and passes, whatever the
            // factors. A resize of a group it stands turned in brings one, and is refused.
            if (bShears && (!aAllows.bShearAllowed || bSizeHeldFast))
            {
                SetLastExceptionMsg(u"The object cannot be sheared"_ustr);
                SAL_WARN("sd", "setobjecttransform left the object alone: it cannot be sheared");
                continue;
            }
        }

        /*
            An object that carries an outline of its own is given that outline at the size it is
            to have: the size in the mapping is not read for such an object, the outline is what
            says how large it is. So the outline is made larger or smaller by as much as the
            mapping grew.
        */
        if (bCarriesItsOwnOutline)
        {
            basegfx::B2DTuple aWas;
            basegfx::B2DTuple aBecomes;
            basegfx::B2DTuple aTranslate;
            double fRotate(0.0);
            double fShearX(0.0);
            aOfTheObject.decompose(aWas, aTranslate, fRotate, fShearX);
            aReached.decompose(aBecomes, aTranslate, fRotate, fShearX);

            /*
                How much larger the object became, without the sign: an object that is turned
                over has a size that counts backwards, and the mirroring is done by the object
                itself when it is given the mapping, so doing it to the outline as well would
                turn it over twice.
            */
            const double fAcross(basegfx::fTools::equalZero(aWas.getX())
                                     ? 1.0
                                     : std::abs(aBecomes.getX() / aWas.getX()));
            const double fDown(basegfx::fTools::equalZero(aWas.getY())
                                   ? 1.0
                                   : std::abs(aBecomes.getY() / aWas.getY()));

            if (!basegfx::fTools::equal(fAcross, 1.0) || !basegfx::fTools::equal(fDown, 1.0))
                aOutline.transform(basegfx::utils::createScaleB2DHomMatrix(fAcross, fDown));
        }

        if (!bOnACopy)
        {
            if (!bBegun)
            {
                pModel = &pObject->getSdrModelFromSdrObject();
                pModel->BegUndo(SvxResId(aStep));
                bBegun = true;
            }

            pModel->AddUndo(pModel->GetSdrUndoFactory().CreateUndoGeoObject(*pObject));

            // The way a shape says it faces is kept among its attributes rather than in its
            // geometry, so putting it back takes an undo of its own.
            if (nullptr != dynamic_cast<const SdrObjCustomShape*>(pObject))
                pModel->AddUndo(pModel->GetSdrUndoFactory().CreateUndoAttrObject(*pObject));
        }

        /*
            A shape keeps the way it faces apart from its mapping, and being given a mapping does
            not reliably take that off again. It is taken off here, so that the mapping is read
            as the whole of where the shape stands rather than on top of the way it already
            faced: the shape is turned back about its own middle, and then told that it faces
            the plain way, whichever of the two the turning back left behind.

            The points to tie a connector to are turned along with the shape, and the mapping
            that follows turns them a second time, about a line of its own. The shape wants both
            turns and the points want neither, so they are put back as they stood and left to
            the mapping alone.
        */
        if (auto* pFacingShape = dynamic_cast<SdrObjCustomShape*>(pObject))
        {
            if (pFacingShape->IsMirroredX() || pFacingShape->IsMirroredY())
            {
                std::optional<SdrGluePointList> aPointsAsTheyStood;
                if (const SdrGluePointList* pPoints = pFacingShape->GetGluePointList())
                    aPointsAsTheyStood = *pPoints;

                const Point aMiddle(pFacingShape->GetSnapRect().Center());

                if (pFacingShape->IsMirroredX())
                {
                    pFacingShape->NbcMirror(aMiddle, Point(aMiddle.X(), aMiddle.Y() + 1000));
                    pFacingShape->SetMirroredX(false);
                }

                if (pFacingShape->IsMirroredY())
                {
                    pFacingShape->NbcMirror(aMiddle, Point(aMiddle.X() + 1000, aMiddle.Y()));
                    pFacingShape->SetMirroredY(false);
                }

                if (aPointsAsTheyStood)
                {
                    if (SdrGluePointList* pPoints = pFacingShape->ForceGluePointList())
                        *pPoints = *aPointsAsTheyStood;
                }
            }
        }

        /*
            A connector that holds on to an object with an end keeps that end where the object
            is, whatever mapping arrives for it: the mapping moves its free ends, and the run is
            laid out anew between them. The mapping arrives as the whole new place of the
            connector's box, so what moved is read against the box as it stood.
        */
        if (auto* pConnector = dynamic_cast<SdrEdgeObj*>(pObject))
        {
            const bool bTiedAtStart(nullptr != pConnector->GetConnectedNode(true));
            const bool bTiedAtEnd(nullptr != pConnector->GetConnectedNode(false));
            basegfx::B2DHomMatrix aBack(aOfTheObject);

            if ((bTiedAtStart || bTiedAtEnd) && aBack.invert())
            {
                const basegfx::B2DHomMatrix aChange(aReached * aBack);

                for (sal_uInt32 nEnd = 0; nEnd < 2; ++nEnd)
                {
                    if (0 == nEnd ? bTiedAtStart : bTiedAtEnd)
                        continue;

                    const Point aWas(pConnector->GetPoint(nEnd));
                    const basegfx::B2DPoint aMoved(aChange
                                                   * basegfx::B2DPoint(aWas.X(), aWas.Y()));
                    pConnector->NbcSetPoint(Point(basegfx::fround<tools::Long>(aMoved.getX()),
                                                  basegfx::fround<tools::Long>(aMoved.getY())),
                                            nEnd);
                }

                // Moving an end lays the run out anew, as the drag of an end does in the
                // office, so a run that was set from outside is let go of here as well.
                pConnector->ForgetUserDefinedEdgeTrack();
                pConnector->SetEdgeTrackDirty();

                lcl_tellItChanged(*pObject, bOnACopy);
                continue;
            }
        }

        /*
            A 3D scene keeps its box upright and turns what it shows instead, about the axis
            towards the viewer, as the office's own turn of a scene does; the box then grows to
            hold it. So a mapping that turns a scene moves its box to the middle the mapping
            wants and turns it about that middle, and the rest of the mapping is not read.
        */
        if (E3dScene* pScene = DynCastE3dScene(pObject))
        {
            basegfx::B2DTuple aScale;
            basegfx::B2DTuple aTranslate;
            double fRotateWas(0.0);
            double fRotateBecomes(0.0);
            double fShear(0.0);
            aOfTheObject.decompose(aScale, aTranslate, fRotateWas, fShear);
            aReached.decompose(aScale, aTranslate, fRotateBecomes, fShear);
            const Degree100 nAngle(NormAngle36000(
                Degree100(basegfx::fround(-basegfx::rad2deg<100>(fRotateBecomes - fRotateWas)))));

            if (nAngle != 0_deg100)
            {
                const basegfx::B2DPoint aWantedMiddle(aWanted * basegfx::B2DPoint(0.5, 0.5));
                const Point aMiddle(basegfx::fround<tools::Long>(aWantedMiddle.getX()),
                                    basegfx::fround<tools::Long>(aWantedMiddle.getY()));
                const Point aMiddleWas(pScene->GetSnapRect().Center());
                const Size aBy(aMiddle.X() - aMiddleWas.X(), aMiddle.Y() - aMiddleWas.Y());
                const double fRadians(toRadians(nAngle));
                {
                    // the box is fitted to the turned content when this goes, as the office's
                    // turn does it; without it the content is squeezed into the box as it stood
                    const E3DModifySceneSnapRectUpdater aFitTheBox(pScene);

                    if (bOnACopy)
                        pScene->NbcMove(aBy);
                    else
                        pScene->Move(aBy);

                    // the office turns the content about the 3D origin, which leaves it far
                    // off where a shape made 3D kept its place on the page as its 3D place;
                    // we turn it about the middle of the content, so it stays where it is
                    const basegfx::B3DPoint aCenter(pScene->GetTransform()
                                                    * pScene->GetBoundVolume().getCenter());
                    basegfx::B3DHomMatrix aTurn;
                    aTurn.translate(-aCenter.getX(), -aCenter.getY(), -aCenter.getZ());
                    aTurn.rotate(0.0, 0.0, fRadians);
                    aTurn.translate(aCenter.getX(), aCenter.getY(), aCenter.getZ());
                    const basegfx::B3DHomMatrix aTurned(aTurn * pScene->GetTransform());

                    if (bOnACopy)
                        pScene->NbcSetTransform(aTurned);
                    else
                        pScene->SetTransform(aTurned);
                }

                lcl_tellItChanged(*pObject, bOnACopy);
                continue;
            }
        }

        pObject->TRSetBaseGeometry(aReached, aOutline);

        /*
            A mapping that turns the object over can be read in two ways - as mirrored across the
            one axis, or as mirrored across the other and turned half way round - and the object
            is rebuilt from a rectangle at the corner, so the two do not put it in the same place.
            Which of the two is chosen is not ours to say, so the object is asked where it ended
            up and moved by what is missing. The middle is what is compared, since it is the one
            place that does not depend on which corner the mapping starts from.
        */
        basegfx::B2DHomMatrix aEnded;
        basegfx::B2DPolyPolygon aEndedOutline;
        lcl_mappingOf(*pObject, aEnded, aEndedOutline);

        const basegfx::B2DPoint aWantedMiddle(aWanted * basegfx::B2DPoint(0.5, 0.5));
        const basegfx::B2DPoint aEndedMiddle(lcl_turnTheShearOver(aEnded)
                                             * basegfx::B2DPoint(0.5, 0.5));
        const basegfx::B2DVector aMissing(aWantedMiddle - aEndedMiddle);

        if (!aMissing.equalZero())
        {
            const Size aBy(basegfx::fround<tools::Long>(aMissing.getX()),
                           basegfx::fround<tools::Long>(aMissing.getY()));
            if (bOnACopy)
                pObject->NbcMove(aBy);
            else
                pObject->Move(aBy);
        }

        lcl_tellItChanged(*pObject, bOnACopy);
    }

    if (bBegun)
        pModel->EndUndo();
    else if (!bPartChanged && !bOnCopies)
        SetLastExceptionMsg(u"No object of those ids is on the page"_ustr);

    // A text edit lays its text out in the new box of the edited object when the view's come-back
    // idle runs. Running it now puts the text of the edit where the object went before the answer
    // is written.
    if (pView->IsTextEdit())
        pView->FlushComeBackTimer();

    // the object that holds a shape changed here is told it changed, so it is kept and its parts
    // are sent anew
    if (const auto* pHolder
        = dynamic_cast<const SdrOle2Obj*>(pChanged ? svx::vector::holderOf(*pChanged) : nullptr))
    {
        const cpo::uno::Reference<css::util::XModifiable> xModifiable(pHolder->getXModel(),
                                                                      cpo::uno::UNO_QUERY);
        if (xModifiable.is())
            xModifiable->setModified(true);
    }
}

/*
    Moves one of the points a custom shape is shaped by. The shape reads such a point as the value
    it shapes itself from, and holds it to whatever that value may be, so the place asked for here
    is a wish and the shape says what comes of it.
*/
void COKitDocumentImpl::setObjectControlPoint(unsigned long long nObjectId,
                                              int nAt, int nX, int nY, bool bWithTheShape)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::setObjectControlPoint");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    if (SfxViewShell::IsCurrentKitViewReadOnly())
        return;

    SfxViewShell* pViewShell = SfxViewShell::Current();
    SdrView* pView = pViewShell ? pViewShell->GetDrawView() : nullptr;

    // while a drag of the client runs on copies, the point moves on the copy and the object stays
    // as it is; the client asks for the copy itself
    if (SdrObject* pClone = pView ? pView->GetInteractionClone(nObjectId) : nullptr)
    {
        auto* pCloneShape = dynamic_cast<SdrObjCustomShape*>(pClone);
        if (!pCloneShape || nAt < 0)
            return;
        const Point aCloneTo(
            o3tl::convert(tools::Long(nX), o3tl::Length::twip, o3tl::Length::mm100),
            o3tl::convert(tools::Long(nY), o3tl::Length::twip, o3tl::Length::mm100));
        pCloneShape->DragMoveCustomShapeHdl(aCloneTo, static_cast<sal_uInt16>(nAt), bWithTheShape);
        pCloneShape->SetBoundAndSnapRectsDirty();
        pCloneShape->InvalidateRenderGeometry();
        pCloneShape->ActionChanged();
        return;
    }

    AnswerForTheObjects aAnswer(this, nObjectId);
    SdrPageView* pPageView = pView ? pView->GetSdrPageView() : nullptr;
    const SdrPage* pPage = pPageView ? pPageView->GetPage() : nullptr;

    if (!pPage)
    {
        SetLastExceptionMsg(u"The view shows no page to shape an object on"_ustr);
        return;
    }

    SdrObjCustomShape* pShape
        = dynamic_cast<SdrObjCustomShape*>(pPage->FindObjectByUniqueID(nObjectId));

    if (!pShape || nAt < 0)
    {
        SetLastExceptionMsg(u"No object of that id is a shape with points to shape it by"_ustr);
        return;
    }

    if (!lcl_viewReaches(*pPageView, *pShape))
        return;

    // A point moved reshapes the object, which the office's own view holds to the same rule as a
    // resize.
    if (pShape->IsResizeProtect())
    {
        SetLastExceptionMsg(u"The object is held against being changed"_ustr);
        return;
    }

    // The place arrives in twips and the model holds the page in its own unit.
    const Point aWhereTo(o3tl::convert(tools::Long(nX), o3tl::Length::twip, o3tl::Length::mm100),
                         o3tl::convert(tools::Long(nY), o3tl::Length::twip, o3tl::Length::mm100));

    SdrModel& rModel(pShape->getSdrModelFromSdrObject());
    rModel.BegUndo(SvxResId(STR_DragMethMove));
    rModel.AddUndo(rModel.GetSdrUndoFactory().CreateUndoAttrObject(*pShape));
    rModel.AddUndo(rModel.GetSdrUndoFactory().CreateUndoGeoObject(*pShape));

    pShape->DragMoveCustomShapeHdl(aWhereTo, static_cast<sal_uInt16>(nAt), bWithTheShape);
    pShape->SetBoundAndSnapRectsDirty();
    pShape->InvalidateRenderGeometry();
    pShape->SetChanged();
    pShape->BroadcastObjectChange();

    rModel.EndUndo();
}

/*
    Crops a picture by naming it and the window it is to show, by the window's upper left and
    lower right corners in twips on the page. The picture works the crop out itself in its
    graphic's own units, and the window moves with it, so the graphic stays where it was on the
    page.
*/
void COKitDocumentImpl::cropObject(unsigned long long nObjectId, int nUpperLeftX,
                                   int nUpperLeftY, int nLowerRightX, int nLowerRightY)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::cropObject");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    AnswerForTheObjects aAnswer(this, nObjectId);
    SetLastExceptionMsg();

    if (SfxViewShell::IsCurrentKitViewReadOnly())
        return;

    SfxViewShell* pViewShell = SfxViewShell::Current();
    SdrView* pView = pViewShell ? pViewShell->GetDrawView() : nullptr;
    SdrPageView* pPageView = pView ? pView->GetSdrPageView() : nullptr;
    const SdrPage* pPage = pPageView ? pPageView->GetPage() : nullptr;

    if (!pPage)
    {
        SetLastExceptionMsg(u"The view shows no page to crop a picture on"_ustr);
        return;
    }

    SdrGrafObj* pPicture = dynamic_cast<SdrGrafObj*>(pPage->FindObjectByUniqueID(nObjectId));

    if (!pPicture)
    {
        SetLastExceptionMsg(u"No picture of that id is on the page"_ustr);
        return;
    }

    if (!lcl_viewReaches(*pPageView, *pPicture))
        return;

    if (pPicture->IsResizeProtect())
    {
        SetLastExceptionMsg(u"The picture is held against being changed"_ustr);
        return;
    }

    // The corners arrive in twips and the model holds the page in its own unit.
    const auto inModelUnit = [](int nX, int nY) {
        return basegfx::B2DPoint(
            o3tl::convert(tools::Long(nX), o3tl::Length::twip, o3tl::Length::mm100),
            o3tl::convert(tools::Long(nY), o3tl::Length::twip, o3tl::Length::mm100));
    };

    SdrGrafCropChange aChange;
    if (!pPicture->cropChangeForWindow(inModelUnit(nUpperLeftX, nUpperLeftY),
                                       inModelUnit(nLowerRightX, nLowerRightY), aChange))
    {
        SetLastExceptionMsg(
            u"The window has no width or no height"_ustr);
        return;
    }

    // A crop changes the geometry and the crop values both, so both are put back by an undo.
    SdrModel& rModel(pPicture->getSdrModelFromSdrObject());
    rModel.BegUndo(SvxResId(STR_DragMethCrop));
    rModel.AddUndo(rModel.GetSdrUndoFactory().CreateUndoGeoObject(*pPicture));
    rModel.AddUndo(rModel.GetSdrUndoFactory().CreateUndoAttrObject(*pPicture));

    const bool bCropped(pPicture->applyCropChange(aChange));

    rModel.EndUndo();

    if (bCropped)
    {
        pPicture->SetChanged();
        pPicture->BroadcastObjectChange();
    }
}

void COKitDocumentImpl::formControlAction(unsigned long long nObjectId, const char* pAction,
                                          const char* pValue)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::formControlAction");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    if (SfxViewShell::IsCurrentKitViewReadOnly())
    {
        SAL_WARN("kit", "formControlAction: the view is read-only");
        return;
    }

    SfxViewShell* pViewShell = SfxViewShell::Current();
    SdrView* pView = pViewShell ? pViewShell->GetDrawView() : nullptr;
    SdrPageView* pPageView = pView ? pView->GetSdrPageView() : nullptr;
    const SdrPage* pPage = pPageView ? pPageView->GetPage() : nullptr;

    if (!pPage)
    {
        SAL_WARN("kit", "formControlAction: the view shows no page");
        SetLastExceptionMsg(u"The view shows no page with a form control"_ustr);
        return;
    }

    // in design mode a form control is an object to edit, not a control to use
    if (pView->IsDesignMode())
    {
        SAL_WARN("kit", "formControlAction: the view is in design mode");
        SetLastExceptionMsg(u"The form controls of the view are in design mode"_ustr);
        return;
    }

    const SdrUnoObj* pUnoObject
        = dynamic_cast<const SdrUnoObj*>(pPage->FindObjectByUniqueID(nObjectId));
    if (!pUnoObject)
    {
        SAL_WARN("kit", "formControlAction: no form control " << nObjectId << " on the page");
        SetLastExceptionMsg(u"No form control of that id is on the page"_ustr);
        return;
    }

    // the view holds its controls for the window it paints into
    cpo::uno::Reference<css::awt::XControl> xControl;
    for (sal_uInt32 nWindow = 0; nWindow < pPageView->PageWindowCount() && !xControl.is();
         ++nWindow)
    {
        const OutputDevice& rDevice
            = pPageView->GetPageWindow(nWindow)->GetPaintWindow().GetOutputDevice();
        if (rDevice.GetOutDevType() == OUTDEV_WINDOW)
            xControl = pUnoObject->GetUnoControl(*pView, rDevice);
    }

    cpo::uno::Reference<css::awt::XWindowPeer> xPeer(xControl.is() ? xControl->getPeer()
                                                                   : nullptr);
    if (!xPeer.is())
    {
        SAL_WARN("kit", "formControlAction: the view holds no working control for " << nObjectId);
        SetLastExceptionMsg(u"The view holds no working control for the object"_ustr);
        return;
    }

    const std::string_view aAction(pAction ? pAction : "");
    const std::string_view aValue(pValue ? pValue : "");

    // The number the digits at that place of the value write, or -1 where the value is too short
    // or holds another character there.
    const auto numberAt = [&aValue](size_t nStart, size_t nLength) -> sal_Int32 {
        if (aValue.size() < nStart + nLength)
            return -1;
        const std::string_view aDigits(aValue.substr(nStart, nLength));
        if (!std::all_of(aDigits.begin(), aDigits.end(),
                         [](char cDigit) { return cDigit >= '0' && cDigit <= '9'; }))
            return -1;
        return o3tl::toInt32(aDigits);
    };

    try
    {
        // a control that is read-only or disabled shows its value and takes no change of it
        cpo::uno::Reference<css::beans::XPropertySet> xControlModel(xControl->getModel(),
                                                                    cpo::uno::UNO_QUERY);
        cpo::uno::Reference<css::beans::XPropertySetInfo> xControlInfo(
            xControlModel.is() ? xControlModel->getPropertySetInfo() : nullptr);
        bool bReadOnly(false);
        bool bEnabled(true);
        if (xControlInfo.is() && xControlInfo->hasPropertyByName(u"ReadOnly"_ustr))
            xControlModel->getPropertyValue(u"ReadOnly"_ustr) >>= bReadOnly;
        if (xControlInfo.is() && xControlInfo->hasPropertyByName(u"Enabled"_ustr))
            xControlModel->getPropertyValue(u"Enabled"_ustr) >>= bEnabled;
        if (bReadOnly || !bEnabled)
        {
            SAL_WARN("kit", "formControlAction: the control " << nObjectId
                                                               << " takes no change");
            SetLastExceptionMsg(u"The control is read-only or disabled"_ustr);
            return;
        }

        if (aAction == "press")
        {
            // the action of the accessible part of a button's window is its click, a toggle
            // button toggles
            VclPtr<vcl::Window> pWindow = VCLUnoHelper::GetWindow(xPeer);
            rtl::Reference<comphelper::OAccessible> pAccessible(
                pWindow ? pWindow->GetAccessible() : nullptr);
            cpo::uno::Reference<css::accessibility::XAccessibleAction> xAccessibleAction(
                pAccessible.is() ? pAccessible->getAccessibleContext() : nullptr,
                cpo::uno::UNO_QUERY);
            if (xAccessibleAction.is() && xAccessibleAction->getAccessibleActionCount() > 0)
                xAccessibleAction->doAccessibleAction(0);
            else
            {
                SAL_WARN("kit", "formControlAction: the control " << nObjectId
                                                                   << " cannot be pressed");
                SetLastExceptionMsg(u"The control cannot be pressed"_ustr);
            }
        }
        else if (aAction == "state")
        {
            cpo::uno::Reference<css::awt::XCheckBox> xCheckBox(xPeer, cpo::uno::UNO_QUERY);
            if (xCheckBox.is())
                xCheckBox->setState(o3tl::toInt32(aValue));
            else
                SetLastExceptionMsg(u"The control is no check box"_ustr);
        }
        else if (aAction == "text")
        {
            // The field takes the text as typed, then formats it as it does when the focus leaves
            // it, so it shows and holds a value of its kind. A number field keeps its last number
            // when the text holds none.
            cpo::uno::Reference<css::awt::XTextComponent> xText(xPeer, cpo::uno::UNO_QUERY);
            VclPtr<vcl::Window> pWindow = VCLUnoHelper::GetWindow(xPeer);
            if (xText.is() && pWindow)
            {
                xText->setText(OUString::fromUtf8(aValue));
                const OUString aTyped(xText->getText());
                NotifyEvent aLoseFocus(NotifyEventType::LOSEFOCUS, pWindow);
                pWindow->EventNotify(aLoseFocus);
                // A formatted field reports its formatted text to its control. The other fields
                // format their text without a report, and setting the text again reports it.
                if (pWindow->GetType() != WindowType::FORMATTEDFIELD
                    && xText->getText() != aTyped)
                    xText->setText(xText->getText());
            }
            else
                SetLastExceptionMsg(u"The control holds no text"_ustr);
        }
        else if (aAction == "select")
        {
            // the places of the entries the list is to have selected, separated by commas; the
            // others are no longer selected
            cpo::uno::Reference<css::awt::XListBox> xList(xPeer, cpo::uno::UNO_QUERY);
            if (xList.is())
            {
                std::vector<sal_Int16> aWanted;
                for (sal_Int32 nIndex = 0; nIndex >= 0;)
                {
                    const std::string_view aPlace(o3tl::getToken(aValue, 0, ',', nIndex));
                    if (!aPlace.empty())
                        aWanted.push_back(o3tl::toInt32(aPlace));
                }

                std::vector<sal_Int16> aDropped;
                for (sal_Int16 nPlace : xList->getSelectedItemsPos())
                    if (std::find(aWanted.begin(), aWanted.end(), nPlace) == aWanted.end())
                        aDropped.push_back(nPlace);

                if (!aDropped.empty())
                    xList->selectItemsPos(comphelper::containerToSequence(aDropped), false);
                if (!aWanted.empty())
                    xList->selectItemsPos(comphelper::containerToSequence(aWanted), true);
            }
            else
                SetLastExceptionMsg(u"The control is no list"_ustr);
        }
        else if (aAction == "value")
        {
            // a scroll bar scrolls there as after a move of its thumb, which calls its listeners;
            // a spin button takes its value from the model, as it calls none for a value set
            cpo::uno::Reference<css::awt::XScrollBar> xScrollBar(xPeer, cpo::uno::UNO_QUERY);
            if (xScrollBar.is())
                xScrollBar->setValue(o3tl::toInt32(aValue));
            else if (xControlInfo.is() && xControlInfo->hasPropertyByName(u"SpinValue"_ustr))
            {
                // the value stays between the button's minimum and maximum
                sal_Int32 nValue(o3tl::toInt32(aValue));
                sal_Int32 nLimit(0);
                if (xControlModel->getPropertyValue(u"SpinValueMin"_ustr) >>= nLimit)
                    nValue = std::max(nValue, nLimit);
                if (xControlModel->getPropertyValue(u"SpinValueMax"_ustr) >>= nLimit)
                    nValue = std::min(nValue, nLimit);
                xControlModel->setPropertyValue(u"SpinValue"_ustr, cpo::uno::Any(nValue));
            }
            else
                SetLastExceptionMsg(u"The control holds no value"_ustr);
        }
        else if (aAction == "spin")
        {
            // the spin buttons of a field, which step its value as its format says
            cpo::uno::Reference<css::awt::XSpinField> xSpin(xPeer, cpo::uno::UNO_QUERY);
            if (!xSpin.is())
                SetLastExceptionMsg(u"The control has no spin buttons"_ustr);
            else if (aValue == "up")
                xSpin->up();
            else
                xSpin->down();
        }
        else if (aAction == "date")
        {
            // the date picked in the calendar of a date field, as YYYY-MM-DD
            cpo::uno::Reference<css::awt::XDateField> xDateField(xPeer, cpo::uno::UNO_QUERY);
            const sal_Int32 nYear(numberAt(0, 4));
            const sal_Int32 nMonth(numberAt(5, 2));
            const sal_Int32 nDay(numberAt(8, 2));
            if (xDateField.is() && aValue.size() == 10 && aValue[4] == '-' && aValue[7] == '-'
                && nYear >= 0 && nMonth >= 0 && nDay >= 0
                && ::Date(nDay, nMonth, nYear).IsValidDate())
                xDateField->setDate(css::util::Date(nDay, nMonth, nYear));
            else
                SetLastExceptionMsg(u"The control takes no such date"_ustr);
        }
        else if (aAction == "time")
        {
            // the time picked in the picker of a time field, as HH:MM:SS
            cpo::uno::Reference<css::awt::XTimeField> xTimeField(xPeer, cpo::uno::UNO_QUERY);
            const sal_Int32 nHours(numberAt(0, 2));
            const sal_Int32 nMinutes(numberAt(3, 2));
            const sal_Int32 nSeconds(numberAt(6, 2));
            if (xTimeField.is() && aValue.size() == 8 && aValue[2] == ':' && aValue[5] == ':'
                && nHours >= 0 && nHours < 24 && nMinutes >= 0 && nMinutes < 60
                && nSeconds >= 0 && nSeconds < 60)
                xTimeField->setTime(css::util::Time(0, nSeconds, nMinutes, nHours, false));
            else
                SetLastExceptionMsg(u"The control takes no such time"_ustr);
        }
        else if (aAction == "check")
        {
            cpo::uno::Reference<css::awt::XRadioButton> xRadioButton(xPeer, cpo::uno::UNO_QUERY);
            if (xRadioButton.is())
                xRadioButton->setState(true);
            else
                SetLastExceptionMsg(u"The control is no option button"_ustr);
        }
        else if (aAction == "image")
        {
            // "pick" asks for a picture file as a double click on the control does, and "clear"
            // takes the picture away
            cpo::uno::Reference<css::awt::XMouseListener> xMouseListener(xControl,
                                                                         cpo::uno::UNO_QUERY);
            sal_Int16 nClassId(0);
            if (xControlInfo.is() && xControlInfo->hasPropertyByName(u"ClassId"_ustr))
                xControlModel->getPropertyValue(u"ClassId"_ustr) >>= nClassId;
            if (!xMouseListener.is() || nClassId != css::form::FormComponentType::IMAGECONTROL)
                SetLastExceptionMsg(u"The control is no image control"_ustr);
            else if (aValue == "pick")
            {
                css::awt::MouseEvent aDoubleClick;
                aDoubleClick.Source = xControl;
                aDoubleClick.Buttons = css::awt::MouseButton::LEFT;
                aDoubleClick.ClickCount = 2;
                xMouseListener->mousePressed(aDoubleClick);
            }
            else if (aValue == "clear")
                xControlModel->setPropertyValue(
                    u"Graphic"_ustr,
                    cpo::uno::Any(cpo::uno::Reference<css::graphic::XGraphic>()));
            else
                SetLastExceptionMsg(u"The control takes no such picture action"_ustr);
        }
        else
            SetLastExceptionMsg(u"Unknown action for a form control"_ustr);
    }
    catch (const cpo::uno::Exception&)
    {
        TOOLS_WARN_EXCEPTION("kit", "formControlAction");
    }
}

void COKitDocumentImpl::selectTableCells(unsigned long long nObjectId, int nFirstColumn,
                                         int nFirstRow, int nLastColumn, int nLastRow)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::selectTableCells");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    SfxViewShell* pViewShell = SfxViewShell::Current();
    SdrView* pView = pViewShell ? pViewShell->GetDrawView() : nullptr;
    SdrPageView* pPageView = pView ? pView->GetSdrPageView() : nullptr;
    const SdrPage* pPage = pPageView ? pPageView->GetPage() : nullptr;
    if (!pPage)
    {
        SAL_WARN("kit", "selectTableCells: the view shows no page");
        SetLastExceptionMsg(u"The view shows no page with a table"_ustr);
        return;
    }

    sdr::table::SdrTableObj* pTable
        = dynamic_cast<sdr::table::SdrTableObj*>(pPage->FindObjectByUniqueID(nObjectId));
    if (!pTable)
    {
        SAL_WARN("kit", "selectTableCells: no table " << nObjectId << " on the page");
        SetLastExceptionMsg(u"No table of that id is on the page"_ustr);
        return;
    }

    // the cells are selected through the controller of the selected table
    if (!pView->IsObjMarked(pTable))
    {
        pView->UnmarkAllObj(pPageView);
        pView->MarkObj(pTable, pPageView);
    }
    rtl::Reference<sdr::table::SvxTableController> xController(
        dynamic_cast<sdr::table::SvxTableController*>(pView->getSelectionController().get()));
    if (!xController.is())
    {
        SAL_WARN("kit", "selectTableCells: the table has no controller");
        SetLastExceptionMsg(u"The table has no controller"_ustr);
        return;
    }

    if (nFirstColumn < 0)
    {
        xController->clearSelection();
        return;
    }

    const auto within = [](int nAt, sal_Int32 nCount) {
        return std::clamp<sal_Int32>(nAt, 0, std::max<sal_Int32>(nCount - 1, 0));
    };
    const sal_Int32 nColumns(pTable->getColumnCount());
    const sal_Int32 nRows(pTable->getRowCount());
    xController->setSelectedCells(
        sdr::table::CellPos(within(nFirstColumn, nColumns), within(nFirstRow, nRows)),
        sdr::table::CellPos(within(nLastColumn, nColumns), within(nLastRow, nRows)));
}

/** Moves one handle of an object to where it was let go, by naming the object and the handle
    rather than by what a view has selected.

    The object reads such a move its own way - a corner radius, an angle, the offset of a
    measurement - and the drawing layer reaches all of that through the drag the object does
    itself. So that drag is run here, from the handle's own place to the place asked for, with
    nothing selected anywhere.
 */
void COKitDocumentImpl::setObjectHandle(unsigned long long nObjectId, int nKind,
                                        int nPolygon, int nPoint, int nAt, int nX, int nY,
                                        bool bOrtho)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::setObjectHandle");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    AnswerForTheObjects aAnswer(this);
    SetLastExceptionMsg();

    if (SfxViewShell::IsCurrentKitViewReadOnly())
        return;

    SfxViewShell* pViewShell = SfxViewShell::Current();
    SdrView* pView = pViewShell ? pViewShell->GetDrawView() : nullptr;
    SdrPageView* pPageView = pView ? pView->GetSdrPageView() : nullptr;
    const SdrPage* pPage = pPageView ? pPageView->GetPage() : nullptr;

    if (!pPage)
    {
        SetLastExceptionMsg(u"The view shows no page to move a handle on"_ustr);
        SAL_WARN("sd", "setobjecthandle did nothing: the view shows no page");
        return;
    }

    SdrObject* pObject = pPage->FindObjectByUniqueID(nObjectId);

    if (!pObject)
    {
        SetLastExceptionMsg(u"No object of that id is on the page"_ustr);
        SAL_WARN("sd", "setobjecthandle did nothing: no object of that id");
        return;
    }

    if (!lcl_viewReaches(*pPageView, *pObject))
    {
        SAL_WARN("sd", "setobjecthandle did nothing: the object is not one this view changes");
        return;
    }

    // while a drag of the client runs on copies, the handle moves on the copy, which no undo, no
    // answer and no other view knows of; the client asks for the copy itself
    SdrObject* pDragCopy = pView->GetInteractionClone(nObjectId);
    const bool bOnACopy(pDragCopy != nullptr);
    if (bOnACopy)
        pObject = pDragCopy;
    else
        aAnswer.add(nObjectId);

    // The object's handles as it makes them, so that the one named can be found again. They are
    // this list's own and go with it. The view has none of them.
    SdrHdlList aHandles(nullptr);
    pObject->AddToHdlList(aHandles);

    SdrHdl* pHandle = nullptr;
    for (size_t nHandle = 0; nHandle < aHandles.GetHdlCount(); ++nHandle)
    {
        SdrHdl* pOne = aHandles.GetHdl(nHandle);

        if (nullptr == pOne || static_cast<int>(pOne->GetKind()) != nKind)
            continue;
        if (static_cast<int>(pOne->GetPolyNum()) != nPolygon
            || static_cast<int>(pOne->GetPointNum()) != nPoint)
            continue;
        if (nAt >= 0 && static_cast<int>(pOne->GetObjHdlNum()) != nAt)
            continue;

        pHandle = pOne;

        // The view gives every handle it collects its object and its number in the object's
        // list, and a handle reads both when it is dragged: a connector's line handle asks its
        // connector which way the line runs, and answers for a handle without one as if the
        // line ran upright. The handle gets both here, once it is the one that is meant.
        pHandle->SetObj(pObject);
        pHandle->SetObjHdlNum(static_cast<sal_uInt32>(nHandle));
        break;
    }

    if (!pHandle)
    {
        SetLastExceptionMsg(u"The object has no handle of that name"_ustr);
        SAL_WARN("sd", "setobjecthandle did nothing: no handle of that name");
        return;
    }

    /*
        A point a custom shape is shaped by is not moved this way. The shape reads such a drag
        through the method that is driving it, to see whether a modifier is held down, and there
        is no such method here. It has a command of its own, which says that in the command
        instead of leaving it to be read off a drag.
    */
    if (SdrHdlKind::CustomShape1 == pHandle->GetKind())
    {
        SetLastExceptionMsg(
            u"A point a custom shape is shaped by is moved by setobjectcontrolpoint"_ustr);
        SAL_WARN("sd", "setobjecthandle did nothing: a custom shape point goes by "
                       "setobjectcontrolpoint");
        return;
    }

    if (pObject->IsResizeProtect())
    {
        SetLastExceptionMsg(u"The object is held against being changed"_ustr);
        SAL_WARN("sd", "setobjecthandle did nothing: the object is held against being changed");
        return;
    }

    // The place arrives in twips and the model holds the page in its own unit.
    const Point aWhereTo(o3tl::convert(tools::Long(nX), o3tl::Length::twip, o3tl::Length::mm100),
                         o3tl::convert(tools::Long(nY), o3tl::Length::twip, o3tl::Length::mm100));

    SdrDragStat aDrag;
    aDrag.Reset(pHandle->GetPos());
    aDrag.SetView(pView);
    aDrag.SetPageView(pPageView);
    aDrag.SetHdl(pHandle);
    aDrag.SetNoSnap();

    // The drag reads ortho from the view, as the office's own drag does while Shift is held, so
    // the view is set for this one drag and put back as it was afterwards.
    const bool bWasOrtho(pView->IsOrtho());
    pView->SetOrtho(bOrtho);
    comphelper::ScopeGuard aOrthoBack([pView, bWasOrtho]() { pView->SetOrtho(bWasOrtho); });

    if (!pObject->beginSpecialDrag(aDrag))
    {
        SetLastExceptionMsg(u"The object will not have that handle dragged"_ustr);
        SAL_WARN("sd", "setobjecthandle did nothing: the object will not have that handle dragged");
        return;
    }

    // The drag holds its points in a list, and a move replaces the last of them. With the one
    // point the reset left there, the start would move along and the drag would read no
    // distance, which is what a connector's line handle goes by. So a second point is opened
    // for the move, and the first stays where the handle was.
    aDrag.NextPoint();
    aDrag.NextMove(aWhereTo);

    if (bOnACopy)
    {
        if (pObject->applySpecialDrag(aDrag))
            lcl_tellItChanged(*pObject, true);
        return;
    }

    /*
        What has to be put back to undo the move is the object's own business as well: most of
        them change their geometry, while one that changes an attribute - the corner radius is
        kept among the attributes - says so on the drag. A connector says so only while its drag
        runs, which is after this, and its drag changes its run and its items both ways, so
        both are recorded for it.
    */
    SdrModel& rModel(pObject->getSdrModelFromSdrObject());
    SdrUndoFactory& rFactory(rModel.GetSdrUndoFactory());
    std::unique_ptr<SdrUndoAction> pAttributes;
    std::unique_ptr<SdrUndoAction> pGeometry;

    if (nullptr != dynamic_cast<const SdrEdgeObj*>(pObject))
    {
        pAttributes = rFactory.CreateUndoAttrObject(*pObject);
        pGeometry = rFactory.CreateUndoGeoObject(*pObject);
    }
    else if (aDrag.IsEndDragChangesAttributes())
    {
        pAttributes = rFactory.CreateUndoAttrObject(*pObject);

        if (aDrag.IsEndDragChangesGeoAndAttributes())
            pGeometry = rFactory.CreateUndoGeoObject(*pObject);
    }
    else
    {
        pGeometry = rFactory.CreateUndoGeoObject(*pObject);
    }

    rModel.BegUndo(pAttributes ? pAttributes->GetComment() : pGeometry->GetComment());

    if (pObject->applySpecialDrag(aDrag))
    {
        if (pAttributes)
            rModel.AddUndo(std::move(pAttributes));
        if (pGeometry)
            rModel.AddUndo(std::move(pGeometry));

        lcl_tellItChanged(*pObject, false);
    }

    rModel.EndUndo();
}

void COKitDocumentImpl::setConnectorEnd(unsigned long long nConnectorId, bool bStart, int nX,
                                        int nY, unsigned long long nTiedTo, int nGluePoint)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::setConnectorEnd");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    AnswerForTheObjects aAnswer(this, nConnectorId);
    SetLastExceptionMsg();

    if (SfxViewShell::IsCurrentKitViewReadOnly())
        return;

    SfxViewShell* pViewShell = SfxViewShell::Current();
    SdrView* pView = pViewShell ? pViewShell->GetDrawView() : nullptr;
    SdrPageView* pPageView = pView ? pView->GetSdrPageView() : nullptr;
    const SdrPage* pPage = pPageView ? pPageView->GetPage() : nullptr;
    auto* pConnector
        = pPage ? dynamic_cast<SdrEdgeObj*>(pPage->FindObjectByUniqueID(nConnectorId)) : nullptr;

    if (!pConnector)
    {
        SetLastExceptionMsg(u"No connector of that id is on the page the view shows"_ustr);
        SAL_WARN("sd", "setconnectorend did nothing: no connector of that id");
        return;
    }

    if (!lcl_viewReaches(*pPageView, *pConnector))
    {
        SAL_WARN("sd", "setconnectorend did nothing: the connector is not one this view changes");
        return;
    }

    // an end tied to nothing that is on the page is left free
    SdrObject* pNode = nTiedTo ? pPage->FindObjectByUniqueID(nTiedTo) : nullptr;

    // The place arrives in twips and the model holds the page in its own unit.
    const Point aWhereTo(o3tl::convert(tools::Long(nX), o3tl::Length::twip, o3tl::Length::mm100),
                         o3tl::convert(tools::Long(nY), o3tl::Length::twip, o3tl::Length::mm100));

    // the move changes the run and the items of the connector, as a drag of the end does
    SdrModel& rModel(pConnector->getSdrModelFromSdrObject());
    SdrUndoFactory& rFactory(rModel.GetSdrUndoFactory());
    rModel.BegUndo(SvxResId(STR_DragMethMove));
    rModel.AddUndo(rFactory.CreateUndoAttrObject(*pConnector));
    rModel.AddUndo(rFactory.CreateUndoGeoObject(*pConnector));

    pConnector->MoveEndTo(bStart, aWhereTo, pNode, nGluePoint);
    pConnector->SetChanged();
    pConnector->BroadcastObjectChange();

    rModel.EndUndo();
}

void COKitDocumentImpl::setViewOption(const char* pOption, const char* pValue)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::setViewOption");

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return;
    }

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    const OUString sOption = getUString(pOption);
    if (sOption == "mousepointer")
    {
        // A client that works out the pointer from what it holds says "off" and is sent none.
        if (SfxViewShell* pViewShell = SfxViewShell::Current())
            pViewShell->setCallbackWanted(COKitCallbackType::MOUSE_POINTER,
                                          getUString(pValue) != "off");
    }
    else if (sOption == "localcellcursor")
    {
        // A client that moves the cell cursor and selects cells by itself says "true".
        if (SfxViewShell* pViewShell = SfxViewShell::Current())
            pViewShell->setKitLocalCellCursor(getUString(pValue) == "true");
    }
    else if (sOption == "userpersistence")
    {
        // Wire contract: "true" (the owner), "otheruser" (the user has settings,
        // but the document runs with another user's), "noowner" (the document
        // runs with nobody's) or "false" (a guest); anything else (including
        // null) is treated as false - never promise persistence without an
        // explicit opt-in.
        const std::string_view aValue = pValue ? pValue : "";
        comphelper::COKit::UserSettingsRole eRole = comphelper::COKit::UserSettingsRole::Guest;
        if (aValue == "true")
            eRole = comphelper::COKit::UserSettingsRole::Owner;
        else if (aValue == "otheruser")
            eRole = comphelper::COKit::UserSettingsRole::OtherUser;
        else if (aValue == "noowner")
            eRole = comphelper::COKit::UserSettingsRole::NoOwner;
        comphelper::COKit::setUserSettingsRole(KitHelper::getCurrentView(), eRole);
    }
    else if (sOption == "movedlinkedfiles")
    {
        // The value is {"files":[{"id":"<id>","path":"<path>"},...]}: the files of the current
        // view that the storage said moved, by their getLinkedFiles ids, with where they are now.
        pDoc->setMovedLinkedFiles(getUString(pValue));
    }
    else if (sOption == "zoom")
    {
        const int nZoom = getUString(pValue).toInt32();

        if (nZoom)
        {
            pDoc->setExportZoom(nZoom);

            // Remember the current page zoom in Impress
            pDoc->setPageZoom(nZoom);
        }
    }
}

/// Whether the location is one of the schemes pages may be read from: a file of the caller's
/// own or a document of the web. Any other scheme is refused, so that the loader does not read
/// what a UNO or package location names.
static bool isReadablePagesUrl(const char* pUrl)
{
    if (!pUrl || !*pUrl)
        return false;

    const std::string_view aUrl(pUrl);
    return aUrl.starts_with("file://") || aUrl.starts_with("http://")
           || aUrl.starts_with("https://");
}

bool COKitDocumentImpl::insertPagesFromFile(const char* pUrl, const char* pJsonOptions)
{
    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    if (SfxViewShell::IsCurrentKitViewReadOnly())
        return false;

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return false;
    }

    if (!isReadablePagesUrl(pUrl))
    {
        SetLastExceptionMsg(
            u"Pages are read from a file or from the web and from nowhere else"_ustr);
        return false;
    }

    return pDoc->insertPagesFromFile(getUString(pUrl),
                                     pJsonOptions ? OString(pJsonOptions) : OString());
}

std::string COKitDocumentImpl::getSlideLinks()
{
    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return {};
    }

    tools::JsonWriter aJsonWriter;
    const bool bWritten = pDoc->getSlideLinks(aJsonWriter);
    // A JsonWriter checks at destruction that its data was extracted, so finish it even when
    // nothing was written; the partial data is discarded.
    OString aLinks = aJsonWriter.finishAndGetAsOString();
    if (!bWritten)
        return {};

    return convertOStringToStdString(aLinks);
}

namespace
{
/// The slides pNotUpdated reports, as a JSON array of their identifiers.
std::string makeNotUpdatedList(const std::vector<OString>& rNotUpdated)
{
    OStringBuffer aSlides("[");
    for (size_t nSlide = 0; nSlide < rNotUpdated.size(); ++nSlide)
    {
        if (nSlide)
            aSlides.append(',');
        aSlides.append("\"" + rNotUpdated[nSlide] + "\"");
    }
    aSlides.append(']');
    return convertOStringToStdString(aSlides.makeStringAndClear());
}
}

int COKitDocumentImpl::refreshSlideLink(const char* pUnit, const char* pId, const char* pSourceName,
                                        const char* pUrl, const char* pLastModifiedTime,
                                        const char* pName, std::string* pNotUpdated,
                                        bool bKeepUnits, const char* pKeepSlides)
{
    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    if (SfxViewShell::IsCurrentKitViewReadOnly())
        return -1;

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return -1;
    }

    // The slides are read from a file staged on this machine, so that a refresh needs no network.
    if (!pUrl || !std::string_view(pUrl).starts_with("file://"))
    {
        SetLastExceptionMsg(u"Slides are read from a file and from nowhere else"_ustr);
        return -1;
    }

    std::vector<OString> aNotUpdated;
    const sal_Int32 nRefreshed = pDoc->refreshSlideLink(
        getUString(pUnit), getUString(pId), getUString(pSourceName), getUString(pUrl),
        getUString(pLastModifiedTime), getUString(pName), &aNotUpdated, bKeepUnits,
        comphelper::string::split(getUString(pKeepSlides), ','));
    if (nRefreshed >= 0 && pNotUpdated)
        *pNotUpdated = makeNotUpdatedList(aNotUpdated);
    return nRefreshed;
}

int COKitDocumentImpl::refreshSlideLinks(const char* pSourceName, const char* pUrl,
                                         const char* pLastModifiedTime, std::string* pNotUpdated,
                                         bool bKeepUnits, const char* pKeepSlides)
{
    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    if (SfxViewShell::IsCurrentKitViewReadOnly())
        return -1;

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return -1;
    }

    if (!pUrl || !std::string_view(pUrl).starts_with("file://"))
    {
        SetLastExceptionMsg(u"Slides are read from a file and from nowhere else"_ustr);
        return -1;
    }

    std::vector<OString> aNotUpdated;
    const sal_Int32 nRefreshed = pDoc->refreshSlideLinks(
        getUString(pSourceName), getUString(pUrl), getUString(pLastModifiedTime), &aNotUpdated,
        bKeepUnits, comphelper::string::split(getUString(pKeepSlides), ','));
    if (nRefreshed >= 0 && pNotUpdated)
        *pNotUpdated = makeNotUpdatedList(aNotUpdated);
    return nRefreshed;
}

std::string COKitDocumentImpl::getLinkedFiles()
{
    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return {};
    }

    tools::JsonWriter aJsonWriter;
    const bool bWritten = pDoc->getLinkedFiles(aJsonWriter);
    // A JsonWriter checks at destruction that its data was extracted.
    OString aLinks = aJsonWriter.finishAndGetAsOString();
    if (!bWritten)
        return {};

    return convertOStringToStdString(aLinks);
}

int COKitDocumentImpl::setLinkedFileSource(const char* pId, const char* pUrl,
                                           const char* pOptions)
{
    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    if (SfxViewShell::IsCurrentKitViewReadOnly())
        return -1;

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return -1;
    }

    // The copy is a file on this machine, so that reading it needs no network.
    if (!pId || !pUrl || !std::string_view(pUrl).starts_with("file://"))
    {
        SetLastExceptionMsg(u"A linked file is read from a file and from nowhere else"_ustr);
        return -1;
    }

    return pDoc->setLinkedFileSource(getUString(pId), getUString(pUrl), getUString(pOptions));
}

bool COKitDocumentImpl::breakSlideLink(const char* pUnit, const char* pId, bool bDeep)
{
    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    if (SfxViewShell::IsCurrentKitViewReadOnly())
        return false;

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return false;
    }

    return pUnit && pId && pDoc->breakSlideLink(getUString(pUnit), getUString(pId), bDeep);
}

bool COKitDocumentImpl::addSlideLinkSource(const char* pSourceName, const char* pName)
{
    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    if (SfxViewShell::IsCurrentKitViewReadOnly())
        return false;

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return false;
    }

    return pSourceName
           && pDoc->addSlideLinkSource(getUString(pSourceName),
                                       pName ? getUString(pName) : OUString());
}

bool COKitDocumentImpl::removeSlideLinkSource(const char* pSourceName)
{
    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    if (SfxViewShell::IsCurrentKitViewReadOnly())
        return false;

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return false;
    }

    return pSourceName && pDoc->removeSlideLinkSource(getUString(pSourceName));
}

bool COKitDocumentImpl::exportPages(const char* pParts, const char* pUrl)
{
    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return false;
    }

    // The pages are written to a file of the caller's own and to nothing else, so that a UNO
    // or package location names nothing that can be written to.
    if (!pUrl || !std::string_view(pUrl).starts_with("file://"))
    {
        SetLastExceptionMsg(u"Pages are written to a file and to nowhere else"_ustr);
        return false;
    }

    // The pages are named the way the boundary names the parts of this document, which for a
    // presentation is the page identifier of each page, or the identifier a page keeps in ODF,
    // which is a braced GUID string. A token that names no page of the document names no page at
    // all.
    std::vector<sal_Int32> aPages;
    const std::string_view aParts(pParts ? pParts : "");
    sal_Int32 nTokenPos = aParts.empty() ? -1 : 0;
    bool bByGuid = false;
    while (nTokenPos >= 0)
    {
        const std::string_view aPart = o3tl::getToken(aParts, 0, ',', nTokenPos);

        if (!aPart.empty() && aPart.front() == '{')
        {
            bByGuid = true;
            const sal_Int32 nGuidIndex = pDoc->getSlideIndexOfGuid(
                OStringToOUString(aPart, RTL_TEXTENCODING_UTF8));
            if (nGuidIndex >= 0)
                aPages.push_back(nGuidIndex);

            continue;
        }

        const int nIndex = pDoc->getPartIndex(aPart, 0);
        if (nIndex < 0)
            return false;

        aPages.push_back(nIndex);
    }

    if (bByGuid && aPages.empty())
        return false;

    return pDoc->exportPages(aPages, getUString(pUrl));
}

static bool getFromTransferable(
    const cpo::uno::Reference<css::datatransfer::XTransferable> &xTransferable,
    std::string_view aInMimeType, OString &aRet);

static bool holdsSlides(const cpo::uno::Reference<css::datatransfer::XTransferable>& xTransferable);

static bool encodeImageAsHTML(
    const cpo::uno::Reference<css::datatransfer::XTransferable> &xTransferable,
    std::string_view aMimeType, OString &aRet)
{
    if (!getFromTransferable(xTransferable, aMimeType, aRet))
        return false;

    // Encode in base64.
    auto aSeq = Sequence<sal_Int8>(reinterpret_cast<const sal_Int8*>(aRet.getStr()),
                                   aRet.getLength());
    OStringBuffer aBase64Data;
    comphelper::Base64::encode(aBase64Data, aSeq);

    // If this image has an ODF equivalent as well, expose that in a data-coolxml attribute.
    OString aCoolXmlAttr;
    OString aEmbedData;
    const OString aEmbedMime
        = SotExchange::GetFormatMimeType(SotClipboardFormatId::EMBED_SOURCE).toUtf8();
    if (getFromTransferable(xTransferable, aEmbedMime, aEmbedData))
    {
        auto aEmbedSeq
            = Sequence<sal_Int8>(reinterpret_cast<const sal_Int8*>(aEmbedData.getStr()),
                                 aEmbedData.getLength());
        OStringBuffer aBase64Embed;
        comphelper::Base64::encode(aBase64Embed, aEmbedSeq);
        aCoolXmlAttr = " data-coolxml=\"" + aBase64Embed + "\"";
    }

    // Embed in HTML.
    aRet = "<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.0 Transitional//EN\">\n"
        "<html><head>"
        "<meta http-equiv=\"content-type\" content=\"text/html; charset=utf-8\"/><meta "
        "name=\"generator\" content=\""
        + getGenerator().toUtf8()
        + "\"/>"
        "</head><body><img src=\"data:" + aMimeType + ";base64,"
        + aBase64Data + "\"" + aCoolXmlAttr + "/></body></html>";

    return true;
}

static bool encodeTextAsHTML(
    const cpo::uno::Reference<css::datatransfer::XTransferable> &xTransferable,
    std::string_view aMimeType, OString &aRet)
{
    if (!getFromTransferable(xTransferable, aMimeType, aRet))
        return false;

    // Embed in HTML - FIXME: needs some escaping.
    aRet = "<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.0 Transitional//EN\">\n"
        "<html><head>"
        "<meta http-equiv=\"content-type\" content=\"text/html; charset=utf-8\"/><meta "
        "name=\"generator\" content=\""
        + getGenerator().toUtf8()
        + "\"/></head><body><pre>" + aRet + "</pre></body></html>";

    return true;
}

static bool getFromTransferable(
    const cpo::uno::Reference<css::datatransfer::XTransferable> &xTransferable,
    std::string_view aInMimeType, OString &aRet)
{
    OString aMimeType(aInMimeType);

    // Take care of UTF-8 text here.
    bool bConvert = false;
    sal_Int32 nIndex = 0;
    OString aBaseType(o3tl::getToken(aMimeType, 0, ';', nIndex));
    if (aBaseType == "text/plain")
    {
        if (o3tl::getToken(aMimeType, 0, ';', nIndex) == "charset=utf-8")
        {
            aMimeType = "text/plain;charset=utf-16"_ostr;
            bConvert = true;
        }
    }
    else if (aBaseType == "text/markdown")
    {
        aMimeType = "text/markdown"_ostr;
        bConvert = true;
    }
    else if (aBaseType == "application/x-libreoffice-markdown-annotated")
    {
        bConvert = true;
    }

    datatransfer::DataFlavor aFlavor;
    aFlavor.MimeType = OUString::fromUtf8(aMimeType);
    if (aMimeType == "text/plain;charset=utf-16" || aMimeType == "text/markdown"
        || aMimeType == "application/x-libreoffice-markdown-annotated")
        aFlavor.DataType = cppu::UnoType<OUString>::get();
    else
        aFlavor.DataType = cppu::UnoType< cpo::uno::Sequence<sal_Int8> >::get();

    if (!xTransferable->isDataFlavorSupported(aFlavor))
    {
        // Try harder for HTML it is our copy/paste meta-file format
        if (aInMimeType == "text/html")
        {
            // Desperate measures - convert text to HTML instead.
            if (encodeTextAsHTML(xTransferable, "text/plain;charset=utf-8"_ostr, aRet))
                return true;
            // If html is not supported, might be a graphic-selection,
            if (encodeImageAsHTML(xTransferable, "image/png"_ostr, aRet))
                return true;
            // Copied masters come without a picture. The HTML is still where the origin of the
            // copy is recorded, and a paste into another document fetches the masters from
            // there.
            if (holdsSlides(xTransferable))
            {
                aRet = "<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.0 Transitional//EN\">\n"
                       "<html><head>"
                       "<meta http-equiv=\"content-type\" content=\"text/html; charset=utf-8\"/><meta "
                       "name=\"generator\" content=\""
                       + getGenerator().toUtf8() + "\"/></head><body></body></html>";
                return true;
            }
        }

        SetLastExceptionMsg("Flavor " + aFlavor.MimeType + " is not supported");
        return false;
    }

    cpo::uno::Any aAny;
    try
    {
        aAny = xTransferable->getTransferData(aFlavor);
    }
    catch (const css::datatransfer::UnsupportedFlavorException& e)
    {
        SetLastExceptionMsg("Unsupported flavor " + aFlavor.MimeType + " exception " + e.Message);
        return false;
    }
    catch (const cpo::uno::Exception& e)
    {
        SetLastExceptionMsg("Exception getting " + aFlavor.MimeType + " exception " + e.Message);
        return false;
    }

    if (aFlavor.DataType == cppu::UnoType<OUString>::get())
    {
        OUString aString;
        aAny >>= aString;
        if (bConvert)
            aRet = OUStringToOString(aString, RTL_TEXTENCODING_UTF8);
        else
            aRet = OString(reinterpret_cast<const char *>(aString.getStr()), aString.getLength() * sizeof(sal_Unicode));
    }
    else
    {
        cpo::uno::Sequence<sal_Int8> aSequence;
        aAny >>= aSequence;
        aRet = OString(reinterpret_cast<const char*>(aSequence.getConstArray()), aSequence.getLength());
    }

    return true;
}

std::string COKitDocumentImpl::getTextSelection(std::string_view aMimeType)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::getTextSelection");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return {};
    }

    cpo::uno::Reference<css::datatransfer::XTransferable> xTransferable = pDoc->getSelection();
    if (!xTransferable)
    {
        SetLastExceptionMsg(u"No selection available"_ustr);
        return {};
    }

    OString aType
        = !aMimeType.empty() ? OString(aMimeType) : "text/plain;charset=utf-8"_ostr;

    OString aRet;
    bool bSuccess = getFromTransferable(xTransferable, aType, aRet);
    if (!bSuccess)
        return {};

    return std::string(aRet);
}

COKitSelectionType COKitDocumentImpl::getSelectionType()
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::getSelectionType");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return COKitSelectionType::NONE;
    }

    cpo::uno::Reference<css::datatransfer::XTransferable> xTransferable = pDoc->getSelection();
    if (!xTransferable)
    {
        SetLastExceptionMsg(u"No selection available"_ustr);
        return COKitSelectionType::NONE;
    }

    cpo::uno::Reference<css::datatransfer::XTransferable2> xTransferable2(xTransferable, cpo::uno::UNO_QUERY);
    if (xTransferable2.is() && xTransferable2->isComplex())
        return COKitSelectionType::COMPLEX;

    OString aRet;
    bool bSuccess = getFromTransferable(xTransferable, "text/plain;charset=utf-8"_ostr, aRet);
    if (!bSuccess)
        return COKitSelectionType::NONE;

    if (aRet.getLength() > 10000)
        return COKitSelectionType::COMPLEX;

    return !aRet.isEmpty() ? COKitSelectionType::TEXT : COKitSelectionType::NONE;
}

COKitSelection COKitDocumentImpl::getSelectionTypeAndText(const char* pMimeType)
{
    // The purpose of this function is to avoid double call to pDoc->getSelection(),
    // which may be expensive.
    comphelper::ProfileZone aZone("COKitDocumentImpl::getSelectionTypeAndText");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return {};
    }

    cpo::uno::Reference<css::datatransfer::XTransferable> xTransferable = pDoc->getSelection();
    if (!xTransferable)
    {
        SetLastExceptionMsg(u"No selection available"_ustr);
        return {};
    }

    cpo::uno::Reference<css::datatransfer::XTransferable2> xTransferable2(xTransferable, cpo::uno::UNO_QUERY);
    if (xTransferable2.is() && xTransferable2->isComplex())
        return { COKitSelectionType::COMPLEX, {} };

    OString aType
        = pMimeType && pMimeType[0] != '\0' ? OString(pMimeType) : "text/plain;charset=utf-8"_ostr;

    OString aRet;
    bool bSuccess = getFromTransferable(xTransferable, aType, aRet);
    if (!bSuccess)
        return {};

    if (aRet.getLength() > 10000)
        return { COKitSelectionType::COMPLEX, {} };

    if (aRet.isEmpty())
        return {};

    return { COKitSelectionType::TEXT, std::string(aRet) };
}

// True for the EMF, WMF and BMP renderings. Each one holds the same picture as the metafile or the
// bitmap it was made from, and only a native system clipboard reads them. They are also the
// slowest formats to produce, because each one draws the page once more.
static bool isDuplicateRendering(const css::datatransfer::DataFlavor& rFlavor)
{
    const SotClipboardFormatId eFormat = SotExchange::GetFormat(rFlavor);
    return eFormat == SotClipboardFormatId::EMF || eFormat == SotClipboardFormatId::WMF
           || eFormat == SotClipboardFormatId::BMP;
}

// True when the clipboard holds whole slides, copied as slides rather than as shapes.
static bool holdsSlides(const cpo::uno::Reference<css::datatransfer::XTransferable>& xTransferable)
{
    cpo::uno::Reference<css::lang::XServiceInfo> xInfo(xTransferable, cpo::uno::UNO_QUERY);
    return xInfo.is()
           && xInfo->supportsService(u"com.sun.star.presentation.SlideTransferable"_ustr);
}

// True for the GDIMetaFile and SVG renderings of slides. A pasted slide is rebuilt from the
// embedded document, and these two pictures carry every image of the slide in full, so a slide
// with a large photo makes tens of megabytes of them.
static bool isSlidePicture(const css::datatransfer::DataFlavor& rFlavor)
{
    const SotClipboardFormatId eFormat = SotExchange::GetFormat(rFlavor);
    return eFormat == SotClipboardFormatId::GDIMETAFILE || eFormat == SotClipboardFormatId::SVG;
}

// Serialize the contents of xClip into the out parameters. The
// caller holds the solar mutex and has already zeroed the out parameters. The
// clipboard is e.g. the per-view one on
// the collaborative server, or the single shared one in the desktop app.
// Returns true on success, false when there is nothing on the clipboard.
static std::vector<COKitClipboardItem> fetchClipboardContents(
    rtl::Reference<KitClipboard> const & xClip, std::span<const std::string> aRequestedMimeTypes,
    bool bSkipDuplicateRenderings = false)
{
    if (!xClip.is())
    {
        SetLastExceptionMsg(u"No clipboard available"_ustr);
        return {};
    }

    cpo::uno::Reference<css::datatransfer::XTransferable> xTransferable = xClip->getContents();
    SAL_INFO("kit", "Got from clip: " << xClip.get() << " transferable: " << xTransferable);
    if (!xTransferable)
    {
        SetLastExceptionMsg(u"No clipboard content available"_ustr);
        return {};
    }

    std::vector<OString> aMimeTypes;
    if (aRequestedMimeTypes.empty()) // everything
    {
        const cpo::uno::Sequence< css::datatransfer::DataFlavor > flavors = xTransferable->getTransferDataFlavors();
        if (!flavors.getLength())
        {
            SetLastExceptionMsg(u"Flavourless selection"_ustr);
            return {};
        }
        const bool bSkipSlidePictures = bSkipDuplicateRenderings && holdsSlides(xTransferable);
        for (const auto &it : flavors)
        {
            if (bSkipDuplicateRenderings && isDuplicateRendering(it))
                continue;
            if (bSkipSlidePictures && isSlidePicture(it))
                continue;
            aMimeTypes.push_back(OUStringToOString(it.MimeType, RTL_TEXTENCODING_UTF8));
        }
    }
    else
    {
        for (const std::string& rMimeType : aRequestedMimeTypes)
            aMimeTypes.push_back(OString(rMimeType.c_str()));
    }

    std::vector<COKitClipboardItem> aItems(aMimeTypes.size());
    for (size_t i = 0; i < aMimeTypes.size(); ++i)
    {
        if (aMimeTypes[i] == "text/plain;charset=utf-16")
            aItems[i].aMimeType = "text/plain;charset=utf-8";
        else
            aItems[i].aMimeType = aMimeTypes[i];

        OString aRet;
        bool bSuccess = getFromTransferable(xTransferable, aItems[i].aMimeType, aRet);
        if (bSuccess && aRet.getLength() >= 1)
            aItems[i].aData = std::vector<char>(aRet.getStr(), aRet.getStr() + aRet.getLength());
    }

    return aItems;
}

std::vector<COKitClipboardItem> COKitDocumentImpl::getClipboard(std::span<const std::string> aMimeTypes,
                                                                bool bSkipDuplicateRenderings)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::getClipboard");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return {};
    }

    return fetchClipboardContents(
        getClipboardForDocument(*this), aMimeTypes, bSkipDuplicateRenderings);
}

// Office-level clipboard read for the desktop app's one shared clipboard. It
// needs no document, because the shared clipboard is process-global. The
// per-document doc_getClipboard stays for the collaborative server, where the
// clipboard is per view.
std::vector<COKitClipboardItem> COKitImpl::getGlobalClipboard(std::span<const std::string> aMimeTypes)
{
    comphelper::ProfileZone aZone("COKitImpl::getGlobalClipboard");

    SolarMutexGuard aGuard;
    SetLastExceptionMsg();

    return fetchClipboardContents(KitClipboardFactory::getGlobalClipboard(), aMimeTypes);
}

bool COKitDocumentImpl::setClipboard(std::span<const COKitClipboardItem> aItems)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::setClipboard");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return false;
    }

    uno::Reference<datatransfer::XTransferable> xTransferable(new KitTransferable(aItems));

    auto xClip = forceSetClipboardForCurrentView(this);
    xClip->setContents(xTransferable, uno::Reference<datatransfer::clipboard::XClipboardOwner>());

    SAL_INFO("kit", "Set clip: " << xClip.get() << " to: " << xTransferable);

    if (!pDoc->isMimeTypeSupported())
    {
        SetLastExceptionMsg(u"Document doesn't support this mime type"_ustr);
        return false;
    }

    return true;
}

// Office-level: install one process-global provider and switch the kit to a
// single shared clipboard for every view and document (the desktop app).
void COKitImpl::installClipboardProvider(const COKitClipboardProvider* pProvider)
{
    SolarMutexGuard aGuard;
    SetLastExceptionMsg();

    KitClipboardFactory::installGlobalProvider(pProvider);
}

// Office-level: remember the desktop app's native file picker. A command that needs
// the user to pick a file then asks the app instead of opening a file dialog.
void COKitImpl::installFilePickerProvider(const COKitFilePickerProvider* pProvider)
{
    SolarMutexGuard aGuard;
    SetLastExceptionMsg();

    sfx2::COKitFilePicker::installProvider(pProvider);
}

namespace
{
std::set<OUString> mediaWildcards()
{
#if HAVE_FEATURE_AVMEDIA
    return avmedia::MediaWindow::getMediaWildcards();
#else
    return {};
#endif
}

bool isMediaUrl(const OUString& rUrl)
{
#if HAVE_FEATURE_AVMEDIA
    return avmedia::MediaWindow::isMediaURL(rUrl, u"", false);
#else
    (void)rUrl;
    return false;
#endif
}
}

std::string COKitImpl::getInsertableFileWildcards()
{
    SolarMutexGuard aGuard;
    SetLastExceptionMsg();

    // The merge keeps the format both tables have (.mov) once.
    std::set<OUString> aWildcards = sfx2::COKitFilePicker::graphicImportWildcards();
    aWildcards.merge(mediaWildcards());
    return std::string(sfx2::COKitFilePicker::joinWildcards(aWildcards).toUtf8());
}

// Renders the shared clipboard's formats now, so its contents survive the close
// of the document that produced them. Operates on the process-global shared
// clipboard, so the document argument only serves to reach this call.
void COKitDocumentImpl::flushClipboard()
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::flushClipboard");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    KitClipboardFactory::flushSharedClipboard();
}

void COKitDocumentImpl::allowPlatformPaste() {
    KitClipboardFactory::allowPlatformPaste(mnDocumentId);
}

bool COKitDocumentImpl::hasClipboardContents() {
    comphelper::ProfileZone const zone("COKitDocumentImpl::hasClipboardContents");
    SolarMutexGuard const guard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();
    auto const clipboard = getClipboardForDocument(*this);
    if (!clipboard.is()) {
        return false;
    }
    return clipboard->hasContents();
}

// See COKit's Document::transferClipboardFromView(); the caller must have
// already made the destination the current view.
void COKitDocumentImpl::transferClipboardFromView(int nSourceViewId)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::transferClipboardFromView");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    rtl::Reference<KitClipboard> xFrom
        = KitClipboardFactory::getExistingClipboardForView(nSourceViewId);
    if (!xFrom.is())
    {
        SAL_INFO("kit", "transferClipboardFromView: no clipboard for source view " << nSourceViewId);
        return;
    }
    uno::Reference<datatransfer::XTransferable> xContents = xFrom->getContents();
    if (!xContents.is())
    {
        SAL_INFO("kit", "transferClipboardFromView: source view " << nSourceViewId
                                                                  << " has an empty clipboard");
        return;
    }

    auto xClip = forceSetClipboardForCurrentView(this);
    xClip->setContents(xContents, uno::Reference<datatransfer::clipboard::XClipboardOwner>());

    SAL_INFO("kit", "Shared clipboard from view " << nSourceViewId
                                                  << " into current view by reference");
}

bool COKitDocumentImpl::paste(const char* pMimeType, std::span<const char> aData)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::paste");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();

    const COKitClipboardItem aItem{ pMimeType, std::vector<char>(aData.begin(), aData.end()) };

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return false;
    }

    uno::Reference<datatransfer::XTransferable> xTransferable(
        new KitTransferable(std::span(&aItem, 1), /*bSynthesizeMarkdown=*/false));

    rtl::Reference<KitClipboard> xClip = forceSetClipboardForCurrentView(this);
    xClip->startPaste(xTransferable);
    comphelper::ScopeGuard const endPaste([&xClip] { xClip->endPaste(); });

    if (!pDoc->isMimeTypeSupported())
    {
        SetLastExceptionMsg(u"Document doesn't support this mime type"_ustr);
        return false;
    }

    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues(comphelper::InitPropertySequence(
    {
        {u"AnchorType"_ustr, cpo::uno::Any(static_cast<sal_uInt16>(css::text::TextContentAnchorType_AS_CHARACTER))},
        {u"IgnoreComments"_ustr, cpo::uno::Any(true)},
        // The MIME type is specified explicitly, don't guess.
        {u"SkipDetection"_ustr, cpo::uno::Any(true)},
    }));
    if (!comphelper::dispatchCommand(u".uno:Paste"_ustr, aPropertyValues))
    {
        SetLastExceptionMsg(u"Failed to dispatch the .uno: command"_ustr);
        return false;
    }

    return true;
}

void COKitDocumentImpl::setGraphicSelection(COKitSetGraphicSelectionType eType, int nX, int nY)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::setGraphicSelection");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return;
    }

    pDoc->setGraphicSelection(eType, nX, nY);
}

void COKitDocumentImpl::setInPlaceObjectArea(int nX, int nY, int nWidth, int nHeight)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::setInPlaceObjectArea");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    SfxViewShell* pViewShell = SfxViewShell::Current();
    if (pViewShell && pViewShell->IsKitReadOnlyView())
        return;

    SfxInPlaceClient* pIPClient = pViewShell ? pViewShell->GetIPClient() : nullptr;

    // GetIPClient() also answers for an object activated out of place, which has no area
    // on the page to move.
    if (!pIPClient || !pIPClient->IsObjectInPlaceActive())
    {
        SetLastExceptionMsg(u"No object is active for in-place editing"_ustr);
        return;
    }

    // The area is reported with tools::Rectangle::toString(), whose width is right - left,
    // so take the edges from the width rather than going through a Size, which would knock
    // a unit off every request.
    pIPClient->RequestCOKitObjectArea(
        tools::Rectangle(nX, nY, nX + nWidth, nY + nHeight));
}

void COKitDocumentImpl::resetSelection()
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::resetSelection");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return;
    }

    pDoc->resetSelection();
}

std::size_t COKitDocumentImpl::insertFiles(const std::vector<std::string>& rUrls)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::insertFiles");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return 0;
    }

    // Media first: the graphic filter also claims a media format (.mov).
    const WildCard aGraphicWildcards(
        sfx2::COKitFilePicker::joinWildcards(sfx2::COKitFilePicker::graphicImportWildcards()), ';');
    std::vector<vcl::InsertFile> aFiles;
    aFiles.reserve(rUrls.size());
    for (const std::string& rUrl : rUrls)
    {
        const OUString aUrl = OUString::fromUtf8(rUrl);
        if (isMediaUrl(aUrl))
            aFiles.push_back({ aUrl, vcl::InsertFileKind::Media });
        else if (aGraphicWildcards.Matches(
                     INetURLObject(aUrl).GetLastName(INetURLObject::DecodeMechanism::WithCharset)
                         .toAsciiLowerCase()))
            aFiles.push_back({ aUrl, vcl::InsertFileKind::Graphic });
        else
        {
            SAL_INFO("desktop.lib", "insertFiles: " << aUrl << " is neither a picture nor media, inserting nothing");
            return 0;
        }
    }

    if (!aFiles.empty())
        pDoc->insertFiles(aFiles);
    return aFiles.size();
}

// The sentence checking rule packages that are installed, so the Options
// dialog can offer a panel for each of them and none for the rest. Each
// package's id is its rule file's name, which is also the name of its group
// in the configuration.
static std::string getSentenceCheckingPackages()
{
    // Which languages the checker will actually serve. It applies the kit's
    // language allowlist, so a package whose language is missing here is one
    // whose options would do nothing, and is not worth a panel.
    std::set<OUString> aLanguages;
    try
    {
        cpo::uno::Reference<linguistic2::XSupportedLocales> xChecker(
            comphelper::getProcessServiceFactory()->createInstance(
                u"cpo.lingu.Lightproof"_ustr),
            uno::UNO_QUERY);
        if (xChecker.is())
            for (const lang::Locale& rLocale : xChecker->getLocales())
                aLanguages.insert(rLocale.Language);
    }
    catch (const cpo::uno::Exception&)
    {
        TOOLS_WARN_EXCEPTION("kit", "cannot ask the sentence checker for its locales");
    }

    tools::JsonWriter aJson;
    aJson.put("commandName", ".uno:SentenceCheckingPackages");
    std::vector<OUString> aIds;

    OUString aDir(u"$BRAND_BASE_DIR/" LIBO_SHARE_FOLDER "/lightproof"_ustr);
    rtl::Bootstrap::expandMacros(aDir);

    osl::Directory aRules(aDir);
    if (aRules.open() == osl::FileBase::E_None)
    {
        osl::DirectoryItem aItem;
        while (aRules.getNextItem(aItem) == osl::FileBase::E_None)
        {
            osl::FileStatus aStatus(osl_FileStatus_Mask_FileName);
            if (aItem.getFileStatus(aStatus) != osl::FileBase::E_None)
                continue;
            const OUString aName = aStatus.getFileName();
            if (!aName.endsWithIgnoreAsciiCase(u".lpr"))
                continue;

            const OUString aId = aName.copy(0, aName.getLength() - 4);
            // The id is the package name, "en" or "pt_BR", so the part in
            // front of the underscore is the language it checks.
            const OUString aLanguage = aId.getToken(0, '_');
            if (aLanguages.find(aLanguage) == aLanguages.end())
                continue;

            aIds.push_back(aId);
        }
    }

    // A directory is read back in whatever order it happens to be in, so say
    // the same thing every time instead. The dialog puts its panels in the
    // order the reader's own language names sort in, which this is not, but a
    // stable answer is one less thing that differs between two machines.
    std::sort(aIds.begin(), aIds.end());

    {
        auto aPackages = aJson.startArray("commandValues");
        for (const OUString& rId : aIds)
        {
            auto aPackage = aJson.startStruct();
            aJson.put("id", rId);
        }
    }
    return aJson.finishAndGetAsStdString();
}

// The dictionaries that come with the installation and that the spelling check reads, each with
// its name, its language tag, or "<none>" for all languages, its type, "positive" for words that
// are accepted or "negative" for words that are not, whether it is active, and its words. A
// dictionary of the user with the same name is read in the place of one of the installation, so
// that one is left out.
static std::string getBuiltInDictionaries()
{
    tools::JsonWriter aJson;
    aJson.put("commandName", ".uno:BuiltInDictionaries");
    {
        auto aDictionaries = aJson.startArray("commandValues");
        const cpo::uno::Reference<linguistic2::XSearchableDictionaryList> xList
            = linguistic2::DictionaryList::create(comphelper::getProcessComponentContext());
        for (const cpo::uno::Reference<linguistic2::XDictionary>& xDictionary :
             xList->getDictionaries())
        {
            if (!linguistic::IsInstallationDictionary(xDictionary))
                continue;
            auto aDictionary = aJson.startStruct();
            aJson.put("name", xDictionary->getName());
            // A dictionary for all languages has the locale of no language, "zxx".
            const LanguageType nLanguage
                = linguistic::LinguLocaleToLanguage(xDictionary->getLocale());
            aJson.put("language", nLanguage == LANGUAGE_NONE ? u"<none>"_ustr
                                                             : LanguageTag(nLanguage).getBcp47());
            aJson.put("type", xDictionary->getDictionaryType()
                                      == linguistic2::DictionaryType_NEGATIVE
                                  ? "negative"
                                  : "positive");
            aJson.put("active", xDictionary->isActive());
            auto aWords = aJson.startArray("words");
            for (const cpo::uno::Reference<linguistic2::XDictionaryEntry>& xEntry :
                 xDictionary->getEntries())
                aJson.putSimpleValue(xEntry->getDictionaryWord());
        }
    }
    return aJson.finishAndGetAsStdString();
}

// The values of the commands whose answer is the same for every document, or no value for any
// other command.
static std::optional<std::string> getDocumentIndependentCommandValues(std::string_view aCommand)
{
    if (aCommand == ".uno:SentenceCheckingPackages")
        return getSentenceCheckingPackages();
    if (aCommand == ".uno:RemoteGrammarCheckers")
        return desktop::remotechecker::getRemoteGrammarCheckers();
    if (aCommand == ".uno:TranslationProviders")
        return desktop::translation::getTranslationProviders();
    if (aCommand == ".uno:BuiltInDictionaries")
        return getBuiltInDictionaries();
    return std::nullopt;
}

std::string COKitImpl::getGlobalCommandValues(const char* pCommand)
{
    SolarMutexGuard aGuard;
    SetLastExceptionMsg();

    if (!pCommand)
        return {};
    if (std::optional<std::string> oValues = getDocumentIndependentCommandValues(pCommand))
        return *oValues;

    SetLastExceptionMsg(OUString::fromUtf8(pCommand)
                        + u" : Not a command that needs no document, no values returned"_ustr);
    return {};
}

static std::string getDocReadOnly(COKitDocument* pThis)
{
    SfxObjectShell* pObjectShell = getSfxObjectShell(pThis);
    if (!pObjectShell)
        return {};

    bool bReadOnly = pObjectShell->IsLoadReadonly() || hasPendingPasswordToModify(pObjectShell);
    if (!bReadOnly && hasPasswordToModify(pObjectShell))
    {
        const SfxViewShell* pViewShell = SfxViewShell::Current();
        bReadOnly = pViewShell && pViewShell->IsKitReadOnlyView();
    }

    boost::property_tree::ptree aTree;
    aTree.put("commandName", ".uno:ReadOnly");
    aTree.put("success", bReadOnly);

    std::stringstream aStream;
    boost::property_tree::write_json(aStream, aTree, false /* pretty */);
    return aStream.str();
}

/// The default extension of the filter the document was loaded with, such as
/// "docx", lower case and without the "*." of the glob; empty without a filter.
static std::string getDocumentFormat(COKitDocument* pThis)
{
    SfxObjectShell* pObjectShell = getSfxObjectShell(pThis);
    if (!pObjectShell)
        return {};

    OUString aExtension;
    if (SfxMedium* pMedium = pObjectShell->GetMedium())
    {
        if (std::shared_ptr<const SfxFilter> pFilter = pMedium->GetFilter())
        {
            aExtension = pFilter->GetDefaultExtension();
            if (aExtension.startsWith("*."))
                aExtension = aExtension.copy(2);
            aExtension = aExtension.toAsciiLowerCase();
        }
    }

    boost::property_tree::ptree aTree;
    aTree.put("commandName", ".uno:DocumentFormat");
    aTree.put("commandValues", aExtension.toUtf8().getStr());

    std::stringstream aStream;
    boost::property_tree::write_json(aStream, aTree, false /* pretty */);
    return aStream.str();
}

/// The extensions of every filter, lower case and without the "*." of the
/// glob, as a sorted array: a name that ends in one of them names a format.
static std::string getFilterExtensions()
{
    std::set<OUString> aExtensions;
    const SfxFilterMatcher aMatcher;
    SfxFilterMatcherIter aIter(aMatcher);
    for (std::shared_ptr<const SfxFilter> pFilter = aIter.First(); pFilter; pFilter = aIter.Next())
    {
        const OUString& rGlob = pFilter->GetWildcard().getGlob();
        for (sal_Int32 nPos = 0; nPos >= 0;)
        {
            std::u16string_view aExtension = o3tl::trim(o3tl::getToken(rGlob, 0, ';', nPos));
            if (o3tl::starts_with(aExtension, u"*."))
                aExtension.remove_prefix(2);
            // A glob that is not one plain extension, such as "*", names none.
            if (!aExtension.empty() && aExtension.find_first_of(u"*.") == std::u16string_view::npos)
                aExtensions.insert(OUString(aExtension).toAsciiLowerCase());
        }
    }

    boost::property_tree::ptree aValues;
    for (const OUString& rExtension : aExtensions)
    {
        boost::property_tree::ptree aChild;
        aChild.put("", rExtension.toUtf8().getStr());
        aValues.push_back(std::make_pair("", aChild));
    }

    boost::property_tree::ptree aTree;
    aTree.put("commandName", ".uno:FilterExtensions");
    aTree.put_child("commandValues", aValues);

    std::stringstream aStream;
    boost::property_tree::write_json(aStream, aTree, false /* pretty */);
    return aStream.str();
}

static std::string getDocHasPasswordToModify(COKitDocument* pThis)
{
    SfxObjectShell* pObjectShell = getSfxObjectShell(pThis);
    if (!pObjectShell)
        return {};

    boost::property_tree::ptree aTree;
    aTree.put("commandName", ".uno:HasPasswordToModify");
    aTree.put("success", hasPendingPasswordToModify(pObjectShell));

    std::stringstream aStream;
    boost::property_tree::write_json(aStream, aTree, false /* pretty */);
    return aStream.str();
}

/// The file of an icon of the icon theme, for a client that has no icon of its own in the place of
/// the image that a widget names by that path. An SVG goes as its text, a bitmap as a PNG data
/// URI, and an icon that the theme does not have as the path alone.
static std::string getThemeIcon(const OUString& rPath)
{
    tools::JsonWriter aJson;
    aJson.put("commandName", ".uno:ThemeIcon");
    {
        tools::JsonWriter::ScopedJsonWriterNode<'}'> aValues = aJson.startNode("commandValues");
        aJson.put("path", rPath);

        const AllSettings& rSettings = Application::GetSettings();
        const std::shared_ptr<SvMemoryStream> pStream = ImageTree::get().getImageStream(
            rPath, rSettings.GetStyleSettings().DetermineIconTheme(),
            rSettings.GetUILanguageTag().getBcp47());
        if (pStream)
        {
            const std::string_view aData(static_cast<const char*>(pStream->GetData()),
                                         pStream->GetSize());
            static constexpr std::string_view aPngSignature = "\x89PNG";
            if (aData.starts_with(aPngSignature))
            {
                const cpo::uno::Sequence<sal_Int8> aSeq(
                    reinterpret_cast<const sal_Int8*>(aData.data()), aData.size());
                OStringBuffer aBuffer("data:image/png;base64,");
                comphelper::Base64::encode(aBuffer, aSeq);
                aJson.put("image", aBuffer);
            }
            else if (aData.find("<svg") != std::string_view::npos)
                aJson.put("svg", aData);
        }
    }
    return aJson.finishAndGetAsStdString();
}

static std::string getExportRaisesDialog(COKitDocument* pThis, std::u16string_view rFormat)
{
    ITiledRenderable* pDoc = getTiledRenderable(pThis);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return {};
    }

    const OUString aFilterName = getFilterNameForFormat(pThis, rFormat);

    boost::property_tree::ptree aTree;
    aTree.put("commandName", ".uno:ExportRaisesDialog");
    aTree.put("raisesDialog", !aFilterName.isEmpty() && pDoc->exportRaisesDialog(aFilterName));

    std::stringstream aStream;
    boost::property_tree::write_json(aStream, aTree, false /* pretty */);
    return aStream.str();
}

static std::string verifyDocPasswordToModify(COKitDocument* pThis, std::u16string_view rPassword)
{
    SfxObjectShell* pObjectShell = getSfxObjectShell(pThis);
    if (!pObjectShell)
        return {};

    const cpo::uno::Sequence<css::beans::PropertyValue> aInfo
        = pObjectShell->GetModifyPasswordInfo();

    bool bCorrect = false;
    if (aInfo.hasElements()) // ODF/OOXML
    {
        bCorrect = comphelper::DocPasswordHelper::IsModifyPasswordCorrect(rPassword, aInfo);
    }
    else if (pObjectShell->GetModifyPasswordHash()) // binary DOC/XLS/PPT formats
    {
        const SfxMedium* pMedium = pObjectShell->GetMedium();
        const std::shared_ptr<const SfxFilter> pFilter
            = pMedium ? pMedium->GetFilter() : nullptr;
        if (pFilter)
        {
            const bool bWriter = pFilter->GetServiceName() == "com.sun.star.text.TextDocument";
            bCorrect = SfxMedium::CreatePasswordToModifyHash(rPassword, bWriter)
                       == pObjectShell->GetModifyPasswordHash();
        }
    }

    boost::property_tree::ptree aTree;
    aTree.put("commandName", ".uno:VerifyPasswordToModify");
    aTree.put("success", bCorrect);

    std::stringstream aStream;
    boost::property_tree::write_json(aStream, aTree, false /* pretty */);
    return aStream.str();
}

static std::string getViewOnlyPDF(COKitDocument* pThis)
{
    boost::property_tree::ptree aTree;
    aTree.put("commandName", ".uno:ViewOnlyPDF");
    aTree.put("viewonlypdf", isViewOnlyPDF(static_cast<COKitDocumentImpl*>(pThis)));

    std::stringstream aStream;
    boost::property_tree::write_json(aStream, aTree, false /* pretty */);
    return aStream.str();
}

static std::string getHybridPDF(COKitDocument* pThis)
{
    SfxObjectShell* pObjectShell = getSfxObjectShell(pThis);
    if (!pObjectShell)
        return {};

    boost::property_tree::ptree aTree;
    aTree.put("commandName", ".uno:HybridPDF");
    aTree.put("hybridpdf", isHybridPDF(pObjectShell));

    std::stringstream aStream;
    boost::property_tree::write_json(aStream, aTree, false /* pretty */);
    return aStream.str();
}

static std::string getMasterDocument(COKitDocument* pThis)
{
    boost::property_tree::ptree aTree;
    aTree.put("commandName", ".uno:MasterDocument");
    aTree.put("masterdocument", isMasterDocument(pThis));

    std::stringstream aStream;
    boost::property_tree::write_json(aStream, aTree, false /* pretty */);
    return aStream.str();
}

static std::string getExternalLinksDisabled(COKitDocument* pThis)
{
    SfxObjectShell* pObjectShell = getSfxObjectShell(pThis);
    if (!pObjectShell)
        return {};

    // True when the document has external links currently held back because
    // link updates are not allowed for it yet.
    const bool bDisabled
        = !pObjectShell->getEmbeddedObjectContainer().getUserAllowsLinkUpdate()
          && (pObjectShell->HasUpdatableLinks() || pObjectShell->HasDeferredLinkLoads());

    boost::property_tree::ptree aTree;
    aTree.put("commandName", ".uno:ExternalLinksDisabled");
    aTree.put("disabled", bDisabled);

    std::stringstream aStream;
    boost::property_tree::write_json(aStream, aTree, false /* pretty */);
    return aStream.str();
}

static void addLocale(boost::property_tree::ptree& rValues, css::lang::Locale const & rLocale)
{
    boost::property_tree::ptree aChild;
    const LanguageTag aLanguageTag( rLocale );
    OUString sLanguage = SvtLanguageTable::GetLanguageString(aLanguageTag.getLanguageType());
    if (sLanguage.endsWith("}"))
        return;

    sLanguage += ";" + aLanguageTag.getBcp47(false);
    aChild.put("", sLanguage.toUtf8());
    rValues.push_back(std::make_pair("", aChild));
}

// Adds a locale to the list unless it is on it already.
static void addLocaleOnce(std::vector<css::lang::Locale>& rLocales, std::set<OUString>& rSeen,
                          const css::lang::Locale& rLocale)
{
    if (rSeen.insert(LanguageTag::convertToBcp47(rLocale, false)).second)
        rLocales.push_back(rLocale);
}

// The languages that have a spell checker: the local one's, and those of
// the remote checkers that spell check too. A language served by both is
// listed once.
static std::string getLanguages(const char* pCommand)
{
    std::vector<css::lang::Locale> aLocales;
    std::set<OUString> aSeen;

    if (xContext.is())
    {
        cpo::uno::Reference<css::linguistic2::XLinguServiceManager2> xLangSrv = css::linguistic2::LinguServiceManager::create(xContext);
        if (xLangSrv.is())
        {
            cpo::uno::Reference<css::linguistic2::XSpellChecker> xSpell = xLangSrv->getSpellChecker();
            if (xSpell.is())
                for (const css::lang::Locale& rLocale : xSpell->getLocales())
                    addLocaleOnce(aLocales, aSeen, rLocale);
        }

        for (const css::lang::Locale& rLocale : desktop::remotechecker::getRemoteSpellingLocales())
            addLocaleOnce(aLocales, aSeen, rLocale);
    }

    boost::property_tree::ptree aTree;
    aTree.put("commandName", pCommand);
    boost::property_tree::ptree aValues;
    for (css::lang::Locale const& rLocale : aLocales)
        addLocale(aValues, rLocale);
    aTree.add_child("commandValues", aValues);
    std::stringstream aStream;
    boost::property_tree::write_json(aStream, aTree, false /* pretty */);
    return aStream.str();
}

namespace
{
class FontListCache final : public CacheOwner
{
    std::unordered_map<OString, std::string> maCache;
    sal_uInt64 mnGeneration = 0;

public:
    const std::string* find(const OString& rKey)
    {
        const sal_uInt64 nGeneration = OutputDevice::GetFontDataGeneration();
        if (mnGeneration != nGeneration)
        {
            maCache.clear();
            mnGeneration = nGeneration;
        }
        const auto it = maCache.find(rKey);
        return it != maCache.end() ? &it->second : nullptr;
    }

    void store(const OString& rKey, const std::string& rValue) { maCache.emplace(rKey, rValue); }

    bool dropCaches() override
    {
        maCache.clear();
        return true;
    }

    void dumpState(rtl::OStringBuffer& rState) override
    {
        rState.append("\nFontListCache:\t");
        rState.append(static_cast<sal_Int32>(maCache.size()));
    }

    OUString getCacheName() const override { return u"FontListCache"_ustr; }
};
}

static std::string getFonts (const char* pCommand, const bool bBloatWithRepeatedSizes)
{
    DBG_TESTSOLARMUTEX();

    // Cache the serialised JSON per (pCommand, layout) and hand out a
    // fresh copy on a hit. getFonts runs only from doc_getCommandValues,
    // which holds the SolarMutex, so this static cache needs no lock of
    // its own. The font list is not immutable: it grows when a font is
    // added (addfont) or a document's embedded fonts are activated, both
    // of which advance OutputDevice's font-data generation under that
    // same mutex. Drop the cache whenever the generation moves so a stale
    // list is never served.
    static FontListCache aFontsCache;

    const OString aCacheKey = OString::Concat(pCommand) + (bBloatWithRepeatedSizes ? "|b" : "|c");
    if (const std::string* pHit = aFontsCache.find(aCacheKey))
        return *pHit;

    SfxObjectShell* pDocSh = SfxObjectShell::Current();
    if (!pDocSh)
        return {};
    const SvxFontListItem* pFonts = pDocSh->GetItem(SID_ATTR_CHAR_FONTLIST);
    const FontList* pList = pFonts ? pFonts->GetFontList() : nullptr;

    std::string aResult;
    if (!bBloatWithRepeatedSizes)
    {
        tools::JsonWriter aJson;
        aJson.put("commandName", pCommand);
        if (pList)
        {
            auto aFontNames = aJson.startArray("FontNames");

            sal_uInt16 nFontCount = pList->GetFontNameCount();
            for (sal_uInt16 i = 0; i < nFontCount; ++i)
                aJson.putSimpleValue(pList->GetFontName(i).GetFamilyName());
        }
        {
            auto aFontSizes = aJson.startArray("FontSizes");
            const int* pAry = FontList::GetStdSizeAry();
            for (sal_uInt16 i = 0; pAry[i]; ++i)
                aJson.putSimpleValue(OUString::number(static_cast<float>(pAry[i]) / 10));
        }
        aResult = aJson.finishAndGetAsStdString();
    }
    else // FIXME: remove nonsensical legacy version
    {
        tools::JsonWriter aJson;
        aJson.put("commandName", pCommand);
        {
            auto aValues = aJson.startNode("commandValues");
            if (pList)
            {
                // Each font lists the standard sizes in points as strings, such as "10" and
                // "10.5". The sizes are given in tenths of a point.
                std::vector<OUString> aSizes;
                for (const int* pSize = FontList::GetStdSizeAry(); *pSize; ++pSize)
                {
                    OUString aSize = OUString::number(*pSize / 10);
                    if (*pSize % 10)
                        aSize += "." + OUString::number(*pSize % 10);
                    aSizes.push_back(aSize);
                }

                sal_uInt16 nFontCount = pList->GetFontNameCount();
                for (sal_uInt16 i = 0; i < nFontCount; ++i)
                {
                    auto aFont = aJson.startArray(pList->GetFontName(i).GetFamilyName());
                    for (const OUString& rSize : aSizes)
                        aJson.putSimpleValue(rSize);
                }
            }
        }
        aResult = aJson.finishAndGetAsStdString();
    }

    aFontsCache.store(aCacheKey, aResult);
    return aResult;
}

static std::string getFontSubset (std::string_view aFontName)
{
    OUString aFoundFont(::rtl::Uri::decode(OStringToOUString(aFontName, RTL_TEXTENCODING_UTF8), rtl_UriDecodeStrict, RTL_TEXTENCODING_UTF8));

    boost::property_tree::ptree aTree;
    aTree.put("commandName", ".uno:FontSubset");
    boost::property_tree::ptree aValues;

    if (const vcl::Font* pFont = FindFont(aFoundFont))
    {
        FontCharMapRef xFontCharMap (new FontCharMap());
        ScopedVclPtrInstance<VirtualDevice> aDevice(DeviceFormat::WITHOUT_ALPHA);

        aDevice->SetFont(*pFont);
        aDevice->GetFontCharMap(xFontCharMap);
        SubsetMap aSubMap(xFontCharMap);

        for (auto const& subset : aSubMap.GetSubsetMap())
        {
            boost::property_tree::ptree aChild;
            aChild.put("", static_cast<int>(ublock_getCode(subset.GetRangeMin())));
            aValues.push_back(std::make_pair("", aChild));
        }
    }

    aTree.add_child("commandValues", aValues);
    std::stringstream aStream;
    boost::property_tree::write_json(aStream, aTree, false /* pretty */);
    return aStream.str();
}

// Could be anonymous in principle, but for the unit testing purposes, we
// declare it in init.hxx.
OUString desktop::getStyleDisplayName(const uno::Reference<beans::XPropertySet>& xStyle,
                                      const OUString& rName)
{
    if (!xStyle.is())
        return rName;

    // Some styles have no DisplayName, such as the cell styles of Writer, and reading a property
    // that a style does not have throws UnknownPropertyException.
    uno::Reference<beans::XPropertySetInfo> xInfo = xStyle->getPropertySetInfo();
    if (!xInfo.is() || !xInfo->hasPropertyByName(u"DisplayName"_ustr))
        return rName;

    OUString aName;
    if ((xStyle->getPropertyValue(u"DisplayName"_ustr) >>= aName) && !aName.isEmpty())
        return aName;
    return rName;
}

// Append one style to the command-values list as { text, id }, where text is the
// localized display name (so the client toolbar/notebookbar can show it directly
// without re-translating) and id is the programmatic name used to apply the style.
static void addStyleEntry(boost::property_tree::ptree& rChildren,
                          const uno::Reference<style::XStyleFamily>& xStyleFamily,
                          const OUString& rStyle)
{
    OUString aDisplayName = rStyle;
    try
    {
        uno::Reference<style::XStyle> xProperty(xStyleFamily->getStyleByName(rStyle));
        aDisplayName = desktop::getStyleDisplayName(xProperty, rStyle);
    }
    catch (const cpo::uno::Exception&)
    {
    }

    boost::property_tree::ptree aChild;
    aChild.put("text", aDisplayName.toUtf8());
    aChild.put("id", rStyle.toUtf8());
    rChildren.push_back(std::make_pair("", aChild));
}

// The style families of the .uno:StyleApply values: the paragraph styles of Writer and the cell
// styles of Calc, and no family in the other document types.
static bool isListedStyleFamily(COKitDocumentType docType, std::u16string_view rFamily)
{
    switch (docType)
    {
        case COKitDocumentType::TEXT:
            return rFamily == u"ParagraphStyles";
        case COKitDocumentType::SPREADSHEET:
            return rFamily == u"CellStyles";
        default:
            return false;
    }
}

// bAllFamilies lists every style family of the document instead.
static std::string getComponentStyles(const cpo::uno::Reference<css::lang::XComponent>& rComponent,
                                COKitDocumentType docType, const char* pCommand,
                                bool bAllFamilies = false)
{
    boost::property_tree::ptree aTree;
    aTree.put("commandName", pCommand);
    uno::Reference<css::style::XStyleFamiliesSupplier> xStyleFamiliesSupplier(rComponent, uno::UNO_QUERY);
    const uno::Reference<style::XStyleFamilies> xStyleFamilies = xStyleFamiliesSupplier->getStyleFamilies();
    if (!xStyleFamilies.is())
    {
        return {};
    }
    const cpo::uno::Sequence<OUString> aStyleFamilies = xStyleFamilies->getElementNames();

    static constexpr OUString aWriterStyles[] =
    {
        u"Text body"_ustr,
        u"Quotations"_ustr,
        u"Title"_ustr,
        u"Subtitle"_ustr,
        u"Heading 1"_ustr,
        u"Heading 2"_ustr,
        u"Heading 3"_ustr,
    };

    // We need to keep a list of the default style names
    // in order to filter these out later when processing
    // the full list of styles.
    std::set<OUString> aDefaultStyleNames;

    boost::property_tree::ptree aValues;
    for (OUString const & sStyleFam : aStyleFamilies)
    {
        if (!bAllFamilies && !isListedStyleFamily(docType, sStyleFam))
            continue;

        boost::property_tree::ptree aChildren;
        uno::Reference<style::XStyleFamily> xStyleFamily(xStyleFamilies->getStyleFamilyByName(sStyleFam));

        // Writer provides a huge number of styles, we have a list of 7 "default" styles which
        // should be shown in the normal dropdown, which we should add to the start of the list
        // to simplify their selection.
        if (sStyleFam == "ParagraphStyles"
            && docType == COKitDocumentType::TEXT)
        {
            for (const OUString& rStyle: aWriterStyles)
            {
                aDefaultStyleNames.insert( rStyle );
                addStyleEntry(aChildren, xStyleFamily, rStyle);
            }
        }

        const cpo::uno::Sequence<OUString> aStyles = xStyleFamily->getElementNames();
        for (const OUString& rStyle: aStyles )
        {
            // Filter out the default styles - they are already at the top
            // of the list
            if (aDefaultStyleNames.find(rStyle) == aDefaultStyleNames.end() ||
                (sStyleFam != "ParagraphStyles" || docType != COKitDocumentType::TEXT) )
            {
                addStyleEntry(aChildren, xStyleFamily, rStyle);
            }
        }

        // Swap into an empty child instead of `add_child(key, aChildren)`;
        // the latter deep-copies, which is O(n^2) for a large style family and
        // dominates load time for documents with thousands of cell styles.
        aValues.add_child(sStyleFam.toUtf8().getStr(), boost::property_tree::ptree())
            .swap(aChildren);
    }

    // Header & Footer Styles
    {
        boost::property_tree::ptree aChild;
        boost::property_tree::ptree aChildren;
        static constexpr OUString sPageStyles(u"PageStyles"_ustr);

        if (xStyleFamilies->hasByName(sPageStyles))
        {
            uno::Reference<style::XStyleFamily> xContainer
                = xStyleFamilies->getStyleFamilyByName(sPageStyles);
            const cpo::uno::Sequence<OUString> aSeqNames = xContainer->getElementNames();
            for (OUString const & sName : aSeqNames)
            {
                bool bIsPhysical;
                uno::Reference<style::XStyle> xProperty = xContainer->getStyleByName(sName);
                if (xProperty.is() && (xProperty->getPropertyValue(u"IsPhysical"_ustr) >>= bIsPhysical) && bIsPhysical)
                {
                    OUString displayName;
                    xProperty->getPropertyValue(u"DisplayName"_ustr) >>= displayName;
                    aChild.put("", displayName.toUtf8());
                    aChildren.push_back(std::make_pair("", aChild));
                }
            }
            aValues.add_child("HeaderFooter", boost::property_tree::ptree()).swap(aChildren);
        }
    }

    {
        boost::property_tree::ptree aCommandList;

        {
            boost::property_tree::ptree aChild;

            OUString sClearFormat = SvxResId(RID_SVXSTR_CLEARFORM);

            boost::property_tree::ptree aName;
            aName.put("", sClearFormat.toUtf8());
            aChild.push_back(std::make_pair("text", aName));

            boost::property_tree::ptree aCommand;
            aCommand.put("", ".uno:ResetAttributes");
            aChild.push_back(std::make_pair("id", aCommand));

            aCommandList.push_back(std::make_pair("", aChild));
        }

        aValues.add_child("Commands", boost::property_tree::ptree()).swap(aCommandList);
    }

    aTree.add_child("commandValues", boost::property_tree::ptree()).swap(aValues);
    std::stringstream aStream;
    boost::property_tree::write_json(aStream, aTree, false /* pretty */);
    return aStream.str();
}

static std::string getStyles(COKitDocument* pThis, const char* pCommand)
{
    COKitDocumentImpl* pDocument = static_cast<COKitDocumentImpl*>(pThis);
    return getComponentStyles(pDocument->mxComponent, doc_getDocumentType(pThis), pCommand);
}

namespace {

enum class UndoOrRedo
{
    UNDO,
    REDO
};

}

/// Returns the JSON representation of either an undo or a redo stack.
static std::string getUndoOrRedo(COKitDocument* pThis, UndoOrRedo eCommand)
{
    COKitDocumentImpl* pDocument = static_cast<COKitDocumentImpl*>(pThis);

    auto pBaseModel = dynamic_cast<SfxBaseModel*>(pDocument->mxComponent.get());
    if (!pBaseModel)
        return {};

    SfxObjectShell* pObjectShell = pBaseModel->GetObjectShell();
    if (!pObjectShell)
        return {};

    SfxUndoManager* pUndoManager = pObjectShell->GetUndoManager();
    if (!pUndoManager)
        return {};

    if (eCommand == UndoOrRedo::UNDO)
        return pUndoManager->GetUndoActionsInfo();
    else
        return pUndoManager->GetRedoActionsInfo();
}

/// Returns the JSON representation of print ranges in the document
static std::string getPrintRanges(COKitDocument* pThis)
{
    ITiledRenderable* pDoc = getTiledRenderable(pThis);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return {};
    }

    return pDoc->getPrintRanges();
}

/// Returns only the number of the undo or redo elements
static std::string getUndoOrRedoCount(COKitDocument* pThis, UndoOrRedo eCommand)
{
    COKitDocumentImpl* pDocument = static_cast<COKitDocumentImpl*>(pThis);

    auto pBaseModel = dynamic_cast<SfxBaseModel*>(pDocument->mxComponent.get());
    if (!pBaseModel)
        return {};

    SfxObjectShell* pObjectShell = pBaseModel->GetObjectShell();
    if (!pObjectShell)
        return {};

    SfxUndoManager* pUndoManager = pObjectShell->GetUndoManager();
    if (!pUndoManager)
        return {};

    sal_Int32 nCount;
    if (eCommand == UndoOrRedo::UNDO)
        nCount = pUndoManager->GetUndoActionCount();
    else
        nCount = pUndoManager->GetRedoActionCount();

    return std::string(OString::number(nCount));
}

/// Returns the JSON representation of the redline stack.
static std::string getTrackedChanges(COKitDocument* pThis)
{
    COKitDocumentImpl* pDocument = static_cast<COKitDocumentImpl*>(pThis);

    uno::Reference<document::XRedlinesSupplier> xRedlinesSupplier(pDocument->mxComponent, uno::UNO_QUERY);
    tools::JsonWriter aJson;
    // We want positions of the track changes also which is not possible from
    // UNO. Enable positioning information for text documents only for now, so
    // construct the tracked changes JSON from inside the sw/, not here using UNO
    if (doc_getDocumentType(pThis) != COKitDocumentType::TEXT && xRedlinesSupplier.is())
    {
        auto redlinesNode = aJson.startArray("redlines");
        uno::Reference<container::XEnumeration> xRedlines = xRedlinesSupplier->getRedlines()->createEnumeration();
        for (size_t nIndex = 0; xRedlines->hasMoreElements(); ++nIndex)
        {
            uno::Reference<beans::XPropertySet> xRedline(xRedlines->nextElement(), uno::UNO_QUERY);
            auto redlineNode = aJson.startStruct();
            aJson.put("index", static_cast<sal_Int32>(nIndex));

            OUString sAuthor;
            xRedline->getPropertyValue(u"RedlineAuthor"_ustr) >>= sAuthor;
            aJson.put("author", sAuthor);

            OUString sType;
            xRedline->getPropertyValue(u"RedlineType"_ustr) >>= sType;
            aJson.put("type", sType);

            OUString sComment;
            xRedline->getPropertyValue(u"RedlineComment"_ustr) >>= sComment;
            aJson.put("comment", sComment);

            OUString sDescription;
            xRedline->getPropertyValue(u"RedlineDescription"_ustr) >>= sDescription;
            aJson.put("description", sDescription);

            util::DateTime aDateTime;
            xRedline->getPropertyValue(u"RedlineDateTime"_ustr) >>= aDateTime;
            OUString sDateTime = utl::toISO8601(aDateTime);
            aJson.put("dateTime", sDateTime);
        }
    }
    else
    {
        ITiledRenderable* pDoc = getTiledRenderable(pThis);
        if (!pDoc)
        {
            SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
            return {};
        }
        pDoc->getTrackedChanges(aJson);
    }

    return aJson.finishAndGetAsStdString();
}


/// Returns the JSON representation of the redline author table.
static std::string getTrackedChangeAuthors(COKitDocument* pThis)
{
    ITiledRenderable* pDoc = getTiledRenderable(pThis);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return {};
    }
    tools::JsonWriter aJsonWriter;
    pDoc->getTrackedChangeAuthors(aJsonWriter);
    return aJsonWriter.finishAndGetAsStdString();
}

std::string COKitDocumentImpl::getCommandValues(const char* pCommand)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::getCommandValues");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    const std::string_view aCommand(pCommand);
    static constexpr std::string_view aViewRowColumnHeaders(".uno:ViewRowColumnHeaders");
    static constexpr std::string_view aSheetGeometryData(".uno:SheetGeometryData");
    static constexpr std::string_view aFontSubset(".uno:FontSubset&name=");

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return {};
    }

    // The view draws from bitmap tiles again: what asking for primitives recorded is taken back.
    if (aCommand == ".uno:DrawFromTiles")
    {
        if (SfxViewShell* pViewShell = SfxViewShell::Current())
        {
            auto it = mpCallbackFlushHandlers.find(pViewShell->GetViewShellId().get());
            if (it != mpCallbackFlushHandlers.end() && it->second)
                it->second->stopVectorRendering();

            pViewShell->setDrawsFromObjects(false);

            // The document is drawn from vectors for as long as one of its views draws from
            // objects.
            const ViewShellDocId nDocId = pViewShell->GetDocId();
            bool bDrawnFromVectors = false;
            for (SfxViewShell* pShell = SfxViewShell::GetFirst(false); pShell;
                 pShell = SfxViewShell::GetNext(*pShell, false))
            {
                if (pShell->GetDocId() == nDocId && pShell->drawsFromObjects())
                {
                    bDrawnFromVectors = true;
                    break;
                }
            }
            if (!bDrawnFromVectors)
                comphelper::COKit::clearDrawnFromVectors(nDocId);

            // The states such a view gave itself are the engine's again: all are sent anew.
            pViewShell->GetViewFrame().GetBindings().InvalidateAll(true);
        }
        return {};
    }

    // The whole name of the command decides whether it is one of the vector commands that ask for
    // a part, a graphic or a font. Such a command is answered by the vector parts of the
    // document.
    const svx::vector::PartCommand eVectorCommand = svx::vector::partCommandOf(aCommand);
    const bool bVectorRequest = eVectorCommand != svx::vector::PartCommand::None
                                && eVectorCommand != svx::vector::PartCommand::ForgetPart;
    vcl::IVectorParts* pVectorParts = bVectorRequest ? pDoc->getVectorPartsInterface() : nullptr;

    if (pVectorParts && eVectorCommand == svx::vector::PartCommand::Primitives)
    {
        // Record on the view's callback handler that it renders from vector
        // primitives, and in which mode. No mode named means the slides.
        const std::map<OUString, OUString> aParameters
            = KitHelper::parseCommandParameters(OUString::fromUtf8(aCommand));
        sal_Int32 nRequestedMode = 0;
        if (auto aModeIterator = aParameters.find(u"mode"_ustr); aModeIterator != aParameters.end())
            nRequestedMode = aModeIterator->second.toInt32();

        if (SfxViewShell* pViewShell = SfxViewShell::Current())
        {
            auto it = mpCallbackFlushHandlers.find(pViewShell->GetViewShellId().get());
            if (it != mpCallbackFlushHandlers.end() && it->second)
                it->second->setVectorRendering(nRequestedMode);

            // Draw, Impress and Calc views draw drawing objects from the objects they hold, which
            // among other things lays out the handles of a selection of several objects.
            const COKitDocumentType eType = getDocumentType();
            if (eType == COKitDocumentType::PRESENTATION || eType == COKitDocumentType::DRAWING
                || eType == COKitDocumentType::SPREADSHEET)
                pViewShell->setDrawsFromObjects(true);

            // A slide or a page that a view draws from primitives keeps its images encoded.
            if (eType == COKitDocumentType::PRESENTATION || eType == COKitDocumentType::DRAWING)
                comphelper::COKit::setDrawnFromVectors(pViewShell->GetDocId());

            // A view that draws from primitives paints no bitmap tiles, so the request for the
            // primitives is its first content.
            sfx2::SfxNotebookBar::CreateForViewWhenIdle(*pViewShell);

            /*
                How long a cursor stays shown and then hidden here, as the desktop of the person
                using it says. A client that draws something of its own that blinks - the handle
                the keyboard works on - reads it, so that everything on the page blinks together
                and at the speed that person set.
            */
            const sal_uInt64 nBlinkTime
                = Application::GetSettings().GetStyleSettings().GetCursorBlinkTime();
            if (nBlinkTime != STYLE_CURSOR_NOBLINKTIME)
            {
                pViewShell->viewCallback(COKitCallbackType::STATE_CHANGED,
                                         ".uno:CursorBlinkTime=" + OString::number(nBlinkTime));
            }
        }
    }

    if (pVectorParts)
    {
        // The bytes of the image or of the font file follow the JSON as they are.
        if (eVectorCommand == svx::vector::PartCommand::Graphic
            || eVectorCommand == svx::vector::PartCommand::Font)
            return pVectorParts->getVectorResource(aCommand);

        tools::JsonWriter aJsonWriter;
        pVectorParts->answerVectorCommand(aJsonWriter, aCommand);
        return aJsonWriter.finishAndGetAsStdString();
    }

    if (std::optional<std::string> oValues = getDocumentIndependentCommandValues(aCommand))
        return *oValues;

    if (aCommand == ".uno:ReadOnly")
    {
        return getDocReadOnly(this);
    }
    else if (aCommand == ".uno:HasPasswordToModify")
    {
        return getDocHasPasswordToModify(this);
    }
    else if (aCommand == ".uno:DocumentFormat")
    {
        return getDocumentFormat(this);
    }
    else if (aCommand == ".uno:FilterExtensions")
    {
        return getFilterExtensions();
    }
    else if (aCommand.starts_with(".uno:ExportRaisesDialog"))
    {
        static constexpr std::string_view aPrefix = ".uno:ExportRaisesDialog?format=";
        if (!aCommand.starts_with(aPrefix))
        {
            SetLastExceptionMsg(u"Missing format parameter for .uno:ExportRaisesDialog"_ustr);
            return {};
        }

        return getExportRaisesDialog(this, OUString::fromUtf8(aCommand.substr(aPrefix.size())));
    }
    else if (aCommand.starts_with(".uno:ThemeIcon"))
    {
        // The path parameter is URL-encoded.
        static constexpr std::string_view aPrefix = ".uno:ThemeIcon?path=";
        if (!aCommand.starts_with(aPrefix))
        {
            SetLastExceptionMsg(u"Missing path parameter for .uno:ThemeIcon"_ustr);
            return {};
        }

        const OUString sEncoded = OUString::fromUtf8(aCommand.substr(aPrefix.size()));
        return getThemeIcon(
            rtl::Uri::decode(sEncoded, rtl_UriDecodeWithCharset, RTL_TEXTENCODING_UTF8));
    }
    else if (aCommand.starts_with(".uno:VerifyPasswordToModify"))
    {
        // The password parameter is URL-encoded, so it can contain any character.
        static constexpr std::string_view aPrefix = ".uno:VerifyPasswordToModify?password=";
        if (!aCommand.starts_with(aPrefix))
        {
            SetLastExceptionMsg(u"Missing password parameter for .uno:VerifyPasswordToModify"_ustr);
            return {};
        }

        const OUString sEncoded = OUString::fromUtf8(aCommand.substr(aPrefix.size()));
        const OUString sPassword
            = rtl::Uri::decode(sEncoded, rtl_UriDecodeWithCharset, RTL_TEXTENCODING_UTF8);
        return verifyDocPasswordToModify(this, sPassword);
    }
    else if (aCommand == ".uno:ExternalLinksDisabled")
    {
        return getExternalLinksDisabled(this);
    }
    else if (aCommand == ".uno:HybridPDF")
    {
        return getHybridPDF(this);
    }
    else if (aCommand == ".uno:ViewOnlyPDF")
    {
        return getViewOnlyPDF(this);
    }
    else if (aCommand == ".uno:MasterDocument")
    {
        return getMasterDocument(this);
    }
    else if (aCommand == ".uno:LanguageStatus")
    {
        return getLanguages(pCommand);
    }
    else if (aCommand == ".uno:CharFontName")
    {
        return getFonts(pCommand, !gUseCompactFonts);
    }
    else if (aCommand == ".uno:StyleApply")
    {
        return getStyles(this, pCommand);
    }
    else if (aCommand == ".uno:Undo")
    {
        return getUndoOrRedo(this, UndoOrRedo::UNDO);
    }
    else if (aCommand == ".uno:Redo")
    {
        return getUndoOrRedo(this, UndoOrRedo::REDO);
    }
    else if (aCommand == ".uno:DefinePrintArea")
    {
        return getPrintRanges(this);
    }
    else if (aCommand == ".uno:UndoCount")
    {
        return getUndoOrRedoCount(this, UndoOrRedo::UNDO);
    }
    else if (aCommand == ".uno:RedoCount")
    {
        return getUndoOrRedoCount(this, UndoOrRedo::REDO);
    }
    else if (aCommand == ".uno:AcceptTrackedChanges")
    {
        return getTrackedChanges(this);
    }
    else if (aCommand == ".uno:TrackedChangeAuthors")
    {
        return getTrackedChangeAuthors(this);
    }
    else if (aCommand == ".uno:ViewAnnotations")
    {
        return getPostIts(this);
    }
    else if (aCommand == ".uno:ViewAnnotationsPosition")
    {
        return getPostItsPos(this);
    }
    else if (aCommand == ".uno:RulerState")
    {
        return getRulerState(this);
    }
    else if (aCommand == ".uno:ViewRenderState")
    {
        return convertOStringToStdString(pDoc->getViewRenderState());
    }
    else if (aCommand == ".uno:AllPageSize")
    {
        return getAllPartSize(this);
    }
    else if (aCommand == ".uno:VectorPartIds")
    {
        // The array is empty for a document that has no such ids.
        tools::JsonWriter aJsonWriter;
        {
            auto aIds = aJsonWriter.startArray("ids");
            if (vcl::IVectorParts* pPartsOfDocument = pDoc->getVectorPartsInterface())
            {
                for (const OString& rPartId : pPartsOfDocument->getVectorPartIds())
                    aJsonWriter.putSimpleValue(OUString::fromUtf8(rPartId));
            }
        }
        return aJsonWriter.finishAndGetAsStdString();
    }
    else if (aCommand.starts_with(aViewRowColumnHeaders))
    {
        tools::Rectangle aRectangle;
        if (aCommand.size() > aViewRowColumnHeaders.size())
        {
            // Command has parameters.
            int nX = 0;
            int nY = 0;
            int nWidth = 0;
            int nHeight = 0;
            std::string_view aArguments = aCommand.substr(aViewRowColumnHeaders.size() + 1);
            sal_Int32 nParamIndex = 0;
            do
            {
                std::string_view aParamToken = o3tl::getToken(aArguments, 0, '&', nParamIndex);
                sal_Int32 nIndex = 0;
                std::string_view aKey;
                std::string_view aValue;
                do
                {
                    std::string_view aToken = o3tl::getToken(aParamToken, 0, '=', nIndex);
                    if (aKey.empty())
                        aKey = aToken;
                    else
                        aValue = aToken;
                }
                while (nIndex >= 0);
                if (aKey == "x")
                    nX = o3tl::toInt32(aValue);
                else if (aKey == "y")
                    nY = o3tl::toInt32(aValue);
                else if (aKey == "width")
                    nWidth = o3tl::toInt32(aValue);
                else if (aKey == "height")
                    nHeight = o3tl::toInt32(aValue);
            }
            while (nParamIndex >= 0);

            aRectangle = tools::Rectangle(nX, nY, nX + nWidth, nY + nHeight);
        }

        tools::JsonWriter aJsonWriter;
        pDoc->getRowColumnHeaders(aRectangle, aJsonWriter);
        return aJsonWriter.finishAndGetAsStdString();
    }
    else if (aCommand.starts_with(aSheetGeometryData))
    {
        bool bColumns = true;
        bool bRows = true;
        bool bSizes = true;
        bool bHidden = true;
        bool bFiltered = true;
        bool bGroups = true;
        if (aCommand.size() > aSheetGeometryData.size())
        {
            bColumns = bRows = bSizes = bHidden = bFiltered = bGroups = false;

            std::string_view aArguments = aCommand.substr(aSheetGeometryData.size() + 1);
            sal_Int32 nParamIndex = 0;
            do
            {
                std::string_view aParamToken = o3tl::getToken(aArguments, 0, '&', nParamIndex);
                sal_Int32 nIndex = 0;
                std::string_view aKey;
                std::string_view aValue;
                do
                {
                    std::string_view aToken = o3tl::getToken(aParamToken, 0, '=', nIndex);
                    if (aKey.empty())
                        aKey = aToken;
                    else
                        aValue = aToken;

                } while (nIndex >= 0);

                bool bEnableFlag = aValue.empty() ||
                    o3tl::equalsIgnoreAsciiCase(aValue, "true") || o3tl::toInt32(aValue) > 0;
                if (!bEnableFlag)
                    continue;

                if (aKey == "columns")
                    bColumns = true;
                else if (aKey == "rows")
                    bRows = true;
                else if (aKey == "sizes")
                    bSizes = true;
                else if (aKey == "hidden")
                    bHidden = true;
                else if (aKey == "filtered")
                    bFiltered = true;
                else if (aKey == "groups")
                    bGroups = true;

            } while (nParamIndex >= 0);
        }

        return pDoc->getSheetGeometryData(bColumns, bRows, bSizes, bHidden, bFiltered, bGroups);
    }
    else if (aCommand == ".uno:CellCursor" || aCommand.starts_with(".uno:CellCursor?"))
    {
        // Ignore command's deprecated parameters.
        tools::JsonWriter aJsonWriter;
        pDoc->getCellCursor(aJsonWriter);
        return aJsonWriter.finishAndGetAsStdString();
    }
    else if (aCommand.starts_with(aFontSubset))
    {
        return getFontSubset(aCommand.substr(aFontSubset.size()));
    }
    else
    {
        const KitParsedCommand aParsed = KitParsedCommand::parse(aCommand);
        if (pDoc->supportsCommand(aParsed))
        {
            tools::JsonWriter aJsonWriter;
            pDoc->getCommandValues(aJsonWriter, aParsed);
            return aJsonWriter.finishAndGetAsStdString();
        }
        if (KitHelper::supportsCommand(aParsed))
        {
            tools::JsonWriter aJsonWriter;
            KitHelper::getCommandValues(aJsonWriter, aParsed);
            return aJsonWriter.finishAndGetAsStdString();
        }

        SetLastExceptionMsg(OUString::fromUtf8(aCommand) + u" : Unknown command, no values returned"_ustr);
        return {};
    }
}

void COKitDocumentImpl::setClientZoom(int nTilePixelWidth, int nTilePixelHeight,
                                      int nTileTwipWidth, int nTileTwipHeight)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::setClientZoom");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return;
    }

    pDoc->setClientZoom(nTilePixelWidth, nTilePixelHeight, nTileTwipWidth, nTileTwipHeight);
}

void COKitDocumentImpl::setClientVisibleArea(int nX, int nY, int nWidth, int nHeight)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::setClientVisibleArea");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return;
    }

    tools::Rectangle aRectangle(Point(nX, nY), Size(nWidth, nHeight));
    pDoc->setClientVisibleArea(aRectangle);
}

void COKitDocumentImpl::setOutlineState(bool bColumn, int nLevel, int nIndex, bool bHidden)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::setOutlineState");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    if (SfxViewShell::IsCurrentKitViewReadOnly())
        return;

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return;
    }

    pDoc->setOutlineState(bColumn, nLevel, nIndex, bHidden);
}

static int doc_createViewWithOptions(COKitDocument* pThis,
                                     const char* pOptions)
{
    comphelper::ProfileZone aZone("doc_createView");

    SolarMutexGuard aGuard;
    SetLastExceptionMsg();

    OUString aOptions = getUString(pOptions);
    const OUString aLanguage = extractParameter(aOptions, u"Language");

    const OUString aDeviceFormFactor = extractParameter(aOptions, u"DeviceFormFactor");
    KitHelper::setDeviceFormFactor(aDeviceFormFactor);

    COKitDocumentImpl* pDocument = static_cast<COKitDocumentImpl*>(pThis);
    const int nId = KitHelper::createView(pDocument->mnDocumentId);

    if (!aLanguage.isEmpty())
    {
        // Store the language and locale on this view, so that switching back to it
        // later restores its own language instead of the document's default one.
        KitHelper::setViewLanguage(nId, aLanguage);
        KitHelper::setViewLocale(nId, aLanguage);
    }

    vcl::kit::numberOfViewsChanged(KitHelper::getViewsCount(pDocument->mnDocumentId));

    forceSetClipboardForCurrentView(pThis);

    return nId;
}

int COKitDocumentImpl::createView()
{
    auto const scope = createRemoteDocumentScope();
    return doc_createViewWithOptions(this, nullptr); // No options.
}

void COKitDocumentImpl::destroyView(int nId)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::destroyView");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

#ifndef IOS
    KitClipboardFactory::releaseClipboardForView(nId);
#endif

    KitHelper::destroyView(nId);
    comphelper::COKit::setUserSettingsRole(nId, comphelper::COKit::UserSettingsRole::Guest);

    vcl::kit::numberOfViewsChanged(KitHelper::getViewsCount(mnDocumentId));
}

static void doc_setView(SAL_UNUSED_PARAMETER COKitDocument* /*pThis*/, int nId)
{
    comphelper::ProfileZone aZone("doc_setView");

    SolarMutexGuard aGuard;
    SetLastExceptionMsg();

    KitHelper::setView(nId);
}

static int doc_getView(SAL_UNUSED_PARAMETER COKitDocument* pThis)
{
    comphelper::ProfileZone aZone("doc_getView");

    SolarMutexGuard aGuard;
    SetLastExceptionMsg();

    COKitDocumentImpl* pDocument = static_cast<COKitDocumentImpl*>(pThis);
    return KitHelper::getViewId(pDocument->mnDocumentId);
}

static int doc_getViewsCount(SAL_UNUSED_PARAMETER COKitDocument* pThis)
{
    comphelper::ProfileZone aZone("doc_getViewsCount");

    SolarMutexGuard aGuard;
    SetLastExceptionMsg();

    COKitDocumentImpl* pDocument = static_cast<COKitDocumentImpl*>(pThis);
    return KitHelper::getViewsCount(pDocument->mnDocumentId);
}

static std::vector<int> doc_getViewIds(SAL_UNUSED_PARAMETER COKitDocument* pThis)
{
    comphelper::ProfileZone aZone("doc_getViewsIds");

    SolarMutexGuard aGuard;
    SetLastExceptionMsg();

    COKitDocumentImpl* pDocument = static_cast<COKitDocumentImpl*>(pThis);
    std::vector<int> aIds;
    // A false return leaves the list empty, which is what the caller sees anyway.
    KitHelper::getViewIds(pDocument->mnDocumentId, aIds);
    return aIds;
}

void COKitDocumentImpl::setViewLanguage(int nId, const char* language)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::setViewLanguage");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    OUString sLanguage = OStringToOUString(language, RTL_TEXTENCODING_UTF8);
    KitHelper::setViewLanguage(nId, sLanguage);
    KitHelper::setViewLocale(nId, sLanguage);
}

COKitBitmap doc_renderFontOrientation(SAL_UNUSED_PARAMETER COKitDocument* /*pThis*/,
                              const char* pFontName,
                              const char* pChar,
                              int nRequestedWidth,
                              int nRequestedHeight,
                              int nOrientation)
{
    comphelper::ProfileZone aZone("doc_renderFont");

    SolarMutexGuard aGuard;
    SetLastExceptionMsg();

    const int nDefaultFontSize = 25;

    auto aFont = FindFont_FallbackToDefault(OStringToOUString(pFontName, RTL_TEXTENCODING_UTF8));

    OUString aText(OStringToOUString(pChar, RTL_TEXTENCODING_UTF8));
    if (aText.isEmpty())
        aText = aFont.GetFamilyName();

    ScopedVclPtrInstance<VirtualDevice> aDevice(DeviceFormat::WITHOUT_ALPHA);
    ::tools::Rectangle aRect;
    aFont.SetFontSize(Size(0, nDefaultFontSize));
    aFont.SetOrientation(Degree10(nOrientation));
    aDevice->SetFont(aFont);
    aDevice->GetTextBoundRect(aRect, aText);
    if (aRect.IsEmpty())
        return {};

    int nFontWidth = aRect.Right() + 1;
    int nFontHeight = aRect.Bottom() + 1;

    if (nFontWidth <= 0 || nFontHeight <= 0)
        return {};

    if (nRequestedWidth > 0 && nRequestedHeight > 0)
    {
        double fScaleX = nRequestedWidth / static_cast<double>(nFontWidth) / 1.5;
        double fScaleY = nRequestedHeight / static_cast<double>(nFontHeight) / 1.5;

        double fScale = std::min(fScaleX, fScaleY);

        if (fScale >= 1.0)
        {
            int nFontSize = fScale * nDefaultFontSize;
            aFont.SetFontSize(Size(0, nFontSize));
            aDevice->SetFont(aFont);
        }

        aRect = tools::Rectangle(0, 0, nRequestedWidth, nRequestedHeight);

        nFontWidth = nRequestedWidth;
        nFontHeight = nRequestedHeight;

    }

    std::vector<unsigned char> aPixels(4 * nFontWidth * nFontHeight, 0);

    aDevice->SetBackground(Wallpaper(COL_TRANSPARENT));
    aDevice->SetOutputSizePixelScaleOffsetAndKitBuffer(
                Size(nFontWidth, nFontHeight), 1.0, Point(),
                aPixels.data());

    if (nRequestedWidth > 0 && nRequestedHeight > 0)
    {
        DrawTextFlags const nStyle =
                DrawTextFlags::Center
                | DrawTextFlags::VCenter
                | DrawTextFlags::MultiLine
                | DrawTextFlags::WordBreak;// | DrawTextFlags::WordBreakHyphenation ;

        aDevice->DrawText(aRect, aText, nStyle);
    }
    else
    {
        aDevice->DrawText(Point(0,0), aText);
    }

    return { std::move(aPixels), nFontWidth, nFontHeight };
}


void COKitDocumentImpl::paintWindow(unsigned nKitWindowId, std::span<unsigned char> aBuffer,
                                    const int nX, const int nY, const int nWidth, const int nHeight)
{
    auto const scope = createRemoteDocumentScope();
    doc_paintWindowDPI(this, nKitWindowId, aBuffer, nX, nY, nWidth, nHeight, 1.0);
}

static void doc_paintWindowDPI(COKitDocument* pThis, unsigned nKitWindowId,
                               std::span<unsigned char> aBuffer,
                               const int nX, const int nY,
                               const int nWidth, const int nHeight,
                               const double fDPIScale)
{
    doc_paintWindowForView(pThis, nKitWindowId, aBuffer, nX, nY, nWidth, nHeight, fDPIScale, -1);
}

static void doc_paintWindowForView(COKitDocument* pThis, unsigned nKitWindowId,
                                   std::span<unsigned char> aBuffer, const int nX, const int nY,
                                   const int nWidth, const int nHeight,
                                   const double fDPIScale, int viewId)
{
    comphelper::ProfileZone aZone("doc_paintWindowDPI");

    SolarMutexGuard aGuard;
    SetLastExceptionMsg();

    VclPtr<Window> pWindow = vcl::Window::FindKitWindow(nKitWindowId);
    if (!pWindow)
    {
        SetLastExceptionMsg(u"Document doesn't support dialog rendering, or window not found."_ustr);
        return;
    }

    // Used to avoid work in setView if set.
    comphelper::COKit::setDialogPainting(true);

    if (viewId >= 0)
        doc_setView(pThis, viewId);

    if (!lcl_isKitWindowOfView(*pWindow, SfxViewShell::Current()))
    {
        comphelper::COKit::setDialogPainting(false);
        SetLastExceptionMsg(u"Document doesn't support dialog rendering, or window not found."_ustr);
        return;
    }

    // Setup cairo (or CoreGraphics, in the iOS case) to draw with the changed DPI scale (and return
    // back to 1.0 when the painting finishes)
    comphelper::ScopeGuard dpiScaleGuard([]() { comphelper::COKit::setDPIScale(1.0); });
    comphelper::COKit::setDPIScale(fDPIScale);

#if defined(IOS)
    // Online uses COKitTileMode::RGBA by default so flip the normal flags
    // to kCGImageAlphaNoneSkipLast | kCGImageByteOrder32Big
    CGContextRef cgc = CGBitmapContextCreate(aBuffer.data(), nWidth, nHeight, 8, nWidth*4, CGColorSpaceCreateDeviceRGB(), uint32_t(kCGImageAlphaNoneSkipLast) | uint32_t(kCGImageByteOrder32Big));

    CGContextTranslateCTM(cgc, 0, nHeight);
    CGContextScaleCTM(cgc, fDPIScale, -fDPIScale);

    SystemGraphicsData aData;
    aData.rCGContext = cgc;

    ScopedVclPtrInstance<VirtualDevice> pDevice(aData, Size(1, 1), DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetBackground(Wallpaper(COL_TRANSPARENT));

    pDevice->SetOutputSizePixel(Size(nWidth, nHeight));

    MapMode aMapMode(pDevice->GetMapMode());
    aMapMode.SetOrigin(Point(-(nX / fDPIScale), -(nY / fDPIScale)));
    pDevice->SetMapMode(aMapMode);

    pWindow->PaintToDevice(pDevice.get(), Point(0, 0));

    CGContextRelease(cgc);

#else

    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetBackground(Wallpaper(COL_TRANSPARENT));

    pDevice->SetOutputSizePixelScaleOffsetAndKitBuffer(Size(nWidth, nHeight), 1.0, Point(),
                                                       aBuffer.data());

    MapMode aMapMode(pDevice->GetMapMode());
    aMapMode.SetOrigin(Point(-(nX / fDPIScale), -(nY / fDPIScale)));
    pDevice->SetMapMode(aMapMode);

    pWindow->PaintToDevice(pDevice.get(), Point(0, 0));
#endif

    comphelper::COKit::setDialogPainting(false);
}

static void doc_postWindow(COKitDocument* /*pThis*/, unsigned nKitWindowId,
                           COKitWindowAction eAction, const char* pData)
{
    comphelper::ProfileZone aZone("doc_postWindow");

    SolarMutexGuard aGuard;
    SetLastExceptionMsg();

    VclPtr<Window> pWindow = lcl_findKitWindowOfCurrentView(nKitWindowId);
    if (!pWindow)
    {
        SetLastExceptionMsg(u"Document doesn't support dialog rendering, or window not found."_ustr);
        return;
    }

    if (vcl::IsBlockedBySyncDialog(pWindow))
        return;

    if (eAction == COKitWindowAction::CLOSE)
    {
        vcl::CloseTopLevel(pWindow);
    }
    else if (eAction == COKitWindowAction::PASTE)
    {
#ifndef IOS
        OUString aMimeType;
        cpo::uno::Sequence<sal_Int8> aData;
        std::vector<beans::PropertyValue> aArgs(jsonToPropertyValuesVector(pData));
        {
            aArgs.size() == 2 &&
            aArgs[0].Name == "MimeType" && (aArgs[0].Value >>= aMimeType) &&
            aArgs[1].Name == "Data" && (aArgs[1].Value >>= aData);
        }

        if (!aMimeType.isEmpty() && aData.hasElements())
        {
            uno::Reference<datatransfer::XTransferable> xTransferable(new KitTransferable(aMimeType, aData));
            uno::Reference<datatransfer::clipboard::XClipboard> xClipboard(new KitClipboard);
            xClipboard->setContents(xTransferable, uno::Reference<datatransfer::clipboard::XClipboardOwner>());
            pWindow->SetClipboard(xClipboard);

            KeyEvent aEvent(0, KEY_PASTE, 0);
            Application::PostKeyEvent(VclEventId::WindowKeyInput, pWindow, &aEvent);
        }
        else
            SetLastExceptionMsg(u"Window command 'paste': wrong parameters."_ustr);
#else
        (void) pData;
        assert(!"doc_postWindow() with COKitWindowAction::PASTE should not be called on iOS");
#endif
    }
}

// CERTIFICATE AND DOCUMENT SIGNING
bool COKitDocumentImpl::insertCertificate(std::span<const unsigned char> aCertificateBinary,
                                          std::span<const unsigned char> aPrivateKeyBinary)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::insertCertificate");

    if (!xContext.is())
        return false;


    if (!mxComponent.is())
        return false;

    SfxBaseModel* pBaseModel = dynamic_cast<SfxBaseModel*>(mxComponent.get());
    if (!pBaseModel)
        return false;

    SfxObjectShell* pObjectShell = pBaseModel->GetObjectShell();

    if (!pObjectShell)
        return false;

    if (pObjectShell->IsSigningRefused())
        return false;

    uno::Reference<security::XCertificate> xCertificate = KitHelper::getSigningCertificate(
        asStringView(aCertificateBinary), asStringView(aPrivateKeyBinary));
    if (!xCertificate.is())
        return false;

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();

    svl::crypto::SigningContext aSigningContext;
    aSigningContext.m_xCertificate = std::move(xCertificate);
    return pObjectShell->SignDocumentContentUsingCertificate(aSigningContext);
}

bool COKitDocumentImpl::addCertificate(std::span<const unsigned char> aCertificateBinary)
{
    auto const scope = createRemoteDocumentScope();
    comphelper::ProfileZone aZone("COKitDocumentImpl::addCertificate");

    if (!xContext.is())
        return false;


    if (!mxComponent.is())
        return false;

    SfxBaseModel* pBaseModel = dynamic_cast<SfxBaseModel*>(mxComponent.get());
    if (!pBaseModel)
        return false;

    SfxObjectShell* pObjectShell = pBaseModel->GetObjectShell();

    if (!pObjectShell)
        return false;

    if (pObjectShell->IsSigningRefused())
        return false;

    uno::Reference<xml::crypto::XSEInitializer> xSEInitializer = xml::crypto::SEInitializer::create(xContext);
    uno::Reference<xml::crypto::XXMLSecurityContext> xSecurityContext = xSEInitializer->createSecurityContext(OUString());
    if (!xSecurityContext.is())
        return false;

    uno::Reference<xml::crypto::XSecurityEnvironment> xSecurityEnvironment = xSecurityContext->getSecurityEnvironment();
    uno::Reference<xml::crypto::XCertificateCreator> xCertificateCreator(xSecurityEnvironment, uno::UNO_QUERY);

    if (!xCertificateCreator.is())
        return false;

    cpo::uno::Sequence<sal_Int8> aCertificateSequence;

    std::string_view aCertificateBase64String
        = KitHelper::extractCertificate(asStringView(aCertificateBinary));
    if (!aCertificateBase64String.empty())
    {
        comphelper::Base64::decode(aCertificateSequence, aCertificateBase64String);
    }
    else
    {
        aCertificateSequence.realloc(aCertificateBinary.size());
        std::copy(aCertificateBinary.begin(), aCertificateBinary.end(),
                  aCertificateSequence.getArray());
    }

    uno::Reference<security::XCertificate> xCertificate = KitHelper::addCertificate(xCertificateCreator, aCertificateSequence);

    if (!xCertificate.is())
        return false;

    SAL_INFO("kit", "Certificate Added = IssuerName: " << xCertificate->getIssuerName() << " SubjectName: " << xCertificate->getSubjectName());

    return true;
}

static int doc_getSignatureState(COKitDocument* pThis)
{
    comphelper::ProfileZone aZone("doc_getSignatureState");

    COKitDocumentImpl* pDocument = static_cast<COKitDocumentImpl*>(pThis);

    if (!pDocument->mxComponent.is())
        return int(SignatureState::UNKNOWN);

    SfxBaseModel* pBaseModel = dynamic_cast<SfxBaseModel*>(pDocument->mxComponent.get());
    if (!pBaseModel)
        return int(SignatureState::UNKNOWN);

    SfxObjectShell* pObjectShell = pBaseModel->GetObjectShell();
    if (!pObjectShell)
        return int(SignatureState::UNKNOWN);

    SolarMutexGuard aGuard;

    pObjectShell->RecheckSignature(false);

    return int(pObjectShell->GetDocumentSignatureState());
}

void COKitDocumentImpl::resizeWindow(unsigned nKitWindowId, const int nWidth, const int nHeight)
{
    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    VclPtr<Window> pWindow = lcl_findKitWindowOfCurrentView(nKitWindowId);
    if (!pWindow)
    {
        SetLastExceptionMsg(u"Document doesn't support dialog resizing, or window not found."_ustr);
        return;
    }

    pWindow->SetSizePixel(Size(nWidth, nHeight));
}

void COKitDocumentImpl::completeFunction(const char* pFunctionName)
{
    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return;
    }

    pDoc->completeFunction(OUString::fromUtf8(pFunctionName));
}


void COKitDocumentImpl::sendFormFieldEvent(const char* pArguments)
{
    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();

    // Supported in Writer only
    if (doc_getDocumentType(this) != COKitDocumentType::TEXT)
            return;

    if (SfxViewShell::IsCurrentKitViewReadOnly())
        return;

    StringMap aMap(jsdialog::jsonToStringMap(pArguments));
    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering!"_ustr);
        return;
    }

    // Sanity check
    if (!aMap.contains(u"type"_ustr) || !aMap.contains(u"cmd"_ustr))
    {
        SetLastExceptionMsg(u"Wrong arguments for sendFormFieldEvent!"_ustr);
        return;
    }

    pDoc->executeFromFieldEvent(aMap);
}

COKitBitmap COKitDocumentImpl::renderSearchResult(const char* pSearchResult)
{
    auto const scope = createRemoteDocumentScope();
    if (doc_getDocumentType(this) != COKitDocumentType::TEXT)
        return {};

    if (!pSearchResult || pSearchResult[0] == '\0')
        return {};

    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return {};
    }

    auto aRectangleVector = pDoc->getSearchResultRectangles(pSearchResult);

    // combine into a rectangle union
    basegfx::B2DRange aRangeUnion;
    for (basegfx::B2DRange const & rRange : aRectangleVector)
    {
        aRangeUnion.expand(rRange);
    }

    int aPixelWidth = o3tl::convert(aRangeUnion.getWidth(), o3tl::Length::twip, o3tl::Length::px);
    int aPixelHeight = o3tl::convert(aRangeUnion.getHeight(), o3tl::Length::twip, o3tl::Length::px);

    const size_t nByteSize = aPixelWidth * aPixelHeight * 4;

    std::vector<unsigned char> aPixels(nByteSize);

    doc_paintTile(this, aPixels,
        aPixelWidth, aPixelHeight,
        aRangeUnion.getMinX(), aRangeUnion.getMinY(),
        aRangeUnion.getWidth(), aRangeUnion.getHeight());

    return { std::move(aPixels), aPixelWidth, aPixelHeight };
}

void COKitDocumentImpl::sendContentControlEvent(const char* pArguments)
{
    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();

    // Supported in Writer only
    if (doc_getDocumentType(this) != COKitDocumentType::TEXT)
    {
        return;
    }

    if (SfxViewShell::IsCurrentKitViewReadOnly())
        return;

    StringMap aMap(jsdialog::jsonToStringMap(pArguments));
    ITiledRenderable* pDoc = getTiledRenderable(this);
    if (!pDoc)
    {
        SetLastExceptionMsg(u"Document doesn't support tiled rendering"_ustr);
        return;
    }

    // Sanity check
    if (!aMap.contains(u"type"_ustr))
    {
        SetLastExceptionMsg(u"Missing 'type' argument for sendContentControlEvent"_ustr);
        return;
    }

    pDoc->executeContentControlEvent(aMap);
}

void COKitDocumentImpl::setViewTimezone(int nId, const char* pTimezone)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::setViewTimezone");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    // Leave the default if we get a null timezone.
    if (pTimezone)
    {
        OUString sTimezone = OStringToOUString(pTimezone, RTL_TEXTENCODING_UTF8);
        KitHelper::setViewTimezone(nId, true, sTimezone);
    }
}

void COKitDocumentImpl::setViewReadOnly(int nId, const bool readOnly)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::setViewReadOnly");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    KitHelper::setViewReadOnly(nId, readOnly);
}

void COKitDocumentImpl::setAllowChangeComments(int nId, const bool allow)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::setAllowChangeComments");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    KitHelper::setAllowChangeComments(nId, allow);
}

void COKitDocumentImpl::setAllowManageRedlines(int nId, bool allow)
{
    comphelper::ProfileZone aZone("COKitDocumentImpl::setAllowManageRedlines");

    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    SetLastExceptionMsg();

    KitHelper::setAllowManageRedlines(nId, allow);
}

void COKitDocumentImpl::setAccessibilityState(int nId, bool nEnabled)
{
    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();

    COKitDocumentType eDocType = lcl_getDocumentType(this);
    if (!(eDocType == COKitDocumentType::TEXT || eDocType == COKitDocumentType::PRESENTATION
          || eDocType == COKitDocumentType::SPREADSHEET))
        return;

    KitHelper::setAccessibilityState(nId, nEnabled);
}

void COKitDocumentImpl::viewGotFirstTile(int nId)
{
    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();

    if (SfxViewShell* pViewShell = KitHelper::getViewOfId(nId))
        sfx2::SfxNotebookBar::CreateForViewWhenIdle(*pViewShell);
}

void COKitDocumentImpl::setColorPreviewState(int nId, bool bEnabled)
{
    SolarMutexGuard aGuard;
    auto const scope = createRemoteDocumentScope();
    KitHelper::setColorPreviewState(nId, bEnabled);
}

#if HAVE_FEATURE_QUICKJS
namespace {

// Whether the proxy callbacks passed to executeScript with some data pointer are detached; the
// mutex is held while such a callback runs:
struct ProxyCallbackState {
    std::mutex mutex;
    bool detached = false;
};

// The states of the data pointers passed to executeScript that are not detached yet:
std::mutex g_proxyCallbackStatesMutex;
std::map<void *, std::shared_ptr<ProxyCallbackState>> g_proxyCallbackStates;

}
#endif

COKitScriptResult COKitImpl::executeScript(
    std::string const & script, std::string_view source, int line, std::string const & arguments,
    std::chrono::steady_clock::duration timeLimit, std::size_t memoryLimit,
    std::function<void(void * data, std::string_view level, std::string_view message)>
        consoleCallback,
    void * consoleCallbackData,
    void (*proxyCallback) (void * data, std::string_view payload), void * proxyCallbackData)
{
    comphelper::ProfileZone zone("lo_executeScript");
    SolarMutexGuard guard;
    // The script runs in the HostFilter scope of the document of the current view, if that is a
    // document from a remote server:
    auto const view = SfxViewShell::Current();
    auto const shell = view == nullptr ? nullptr : view->GetObjectShell();
    auto const scope = shell == nullptr
        ? std::optional<HostFilter::Scope>()
        : shell->CreateRemoteDocumentScope();

    SetLastExceptionMsg();
    COKitScriptResult aScriptResult;
#if HAVE_FEATURE_QUICKJS
    std::function<bool(std::string_view)> hook;
    if (proxyCallback != nullptr) {
        std::shared_ptr<ProxyCallbackState> state;
        {
            std::scoped_lock lock(g_proxyCallbackStatesMutex);
            auto & entry = g_proxyCallbackStates[proxyCallbackData];
            if (!entry) {
                entry = std::make_shared<ProxyCallbackState>();
            }
            state = entry;
        }
        hook = [proxyCallback, proxyCallbackData, state](std::string_view payload) {
            std::scoped_lock lock(state->mutex);
            if (state->detached) {
                return false;
            }
            proxyCallback(proxyCallbackData, payload);
            return true;
        };
    }
    try {
        auto const scriptWithNul = std::string_view(script.c_str(), script.size() + 1);
        auto [value, legacy, registrations] = jsuno::execute(
            prelude,
            scriptWithNul, source, line,
            std::string_view(arguments.c_str(), arguments.size() + 1),
            [consoleCallback, consoleCallbackData](std::string_view level, std::string_view message)
            { consoleCallback(consoleCallbackData, level, message); },
            std::move(hook), timeLimit, memoryLimit);
        aScriptResult.bUsedLegacyUnoApi = legacy;
        for (auto const & registration: registrations) {
            if (registration.kind == "proofreader") {
                desktop::proofreader::registerProofreader(
                    registration.extensionId, registration.options, scriptWithNul, source, line);
            } else {
                SAL_WARN("desktop.lib", "unknown registration kind " << registration.kind);
            }
        }
        if (!value.empty()) {
            aScriptResult.oResult = std::move(value);
        }
    } catch (jsuno::Exception const & exception) {
        // Ship as a JSON object; the receiver (ChildSession::executeScript) recognises the leading
        // '{' and splices it in as a JSON value rather than an escaped string.
        SetLastExceptionMsg(OUString::fromUtf8(exception.message));
        tools::JsonWriter w;
        w.put("message", exception.message);
        w.put("name", exception.name);
        {
            auto const frames = w.startArray("stack");
            for (auto const & f: exception.stack) {
                auto const obj = w.startStruct();
                w.put("source", f.source);
                w.put("line", f.line);
                w.put("column", f.column);
                w.put("functionName", f.functionName);
            }
        }
        aScriptResult.oError = convertOStringToStdString(w.finishAndGetAsOString());
    } catch (cpo::uno::Exception const & exception) {
        SetLastExceptionMsg(exception.Message);
        aScriptResult.oError = convertOUStringToStdString(exception.Message);
    }
#else
    (void) script;
    (void) source;
    (void) line;
    (void) arguments;
    (void) timeLimit;
    (void) memoryLimit;
    (void) consoleCallback;
    (void) consoleCallbackData;
    (void) proxyCallback;
    (void) proxyCallbackData;
    static constexpr auto msg = u"executeScript: QuickJS support is not enabled in this build"_ustr;
    SetLastExceptionMsg(msg);
    aScriptResult.oError = convertOUStringToStdString(msg);
#endif
    return aScriptResult;
}

void COKitImpl::deliverProxyResult(std::string_view callId, std::string_view jsonValue)
{
    comphelper::ProfileZone zone("lo_deliverProxyResult");
    SolarMutexGuard guard;
    SetLastExceptionMsg();
#if HAVE_FEATURE_QUICKJS
    jsuno::deliverProxyResult(callId, jsonValue);
#else
    (void) callId;
    (void) jsonValue;
#endif
}

void COKitImpl::cancelProxyCall(std::string_view callId)
{
    comphelper::ProfileZone zone("lo_cancelProxyCall");
    // jsuno owns its own locks for the call hook and pending-results map, so no SolarMutex:
#if HAVE_FEATURE_QUICKJS
    jsuno::cancelProxyCall(callId);
#else
    (void) callId;
#endif
}

void COKitImpl::detachProxyCallback(void * proxyCallbackData)
{
    comphelper::ProfileZone zone("lo_detachProxyCallback");
#if HAVE_FEATURE_QUICKJS
    std::shared_ptr<ProxyCallbackState> state;
    {
        std::scoped_lock lock(g_proxyCallbackStatesMutex);
        auto const it = g_proxyCallbackStates.find(proxyCallbackData);
        if (it == g_proxyCallbackStates.end()) {
            return;
        }
        state = std::move(it->second);
        g_proxyCallbackStates.erase(it);
    }
    std::scoped_lock lock(state->mutex);
    state->detached = true;
#else
    (void) proxyCallbackData;
#endif
}

bool COKitImpl::isExpectedReentry()
{
    return vcl::kit::isExpectedReentry();
}

bool COKitImpl::takeLegacyUnoApiUseFlag()
{
    return comphelper::takeLegacyUnoApiUseFlag();
}

std::string COKitImpl::getError()
{
    comphelper::ProfileZone aZone("COKitImpl::getError");

    SolarMutexGuard aGuard;

    return convertOUStringToStdString(maLastExceptionMsg);
}

void COKitImpl::setOptionalFeatures(COKitOptionalFeatures const features)
{
    comphelper::ProfileZone aZone("COKitImpl::setOptionalFeatures");

    SolarMutexGuard aGuard;
    SetLastExceptionMsg();

    mOptionalFeatures = features;
    if (features.bRangeHeaders)
        comphelper::COKit::setRangeHeaders(true);
}

void COKitImpl::setDocumentPassword(const char* pURL, const char* pPassword)
{
    comphelper::ProfileZone aZone("COKitImpl::setDocumentPassword");

    SolarMutexGuard aGuard;
    SetLastExceptionMsg();

    assert(pURL);
    std::map<OString, rtl::Reference<KitInteractionHandler>>::const_iterator const it
        = mInteractionMap.find(OString(pURL));
    assert(it != mInteractionMap.end());
    if (it != mInteractionMap.end())
        it->second->SetPassword(pPassword);
    else
        SetLastExceptionMsg(
            u"COKitImpl::setDocumentPassword: no interaction handler for the given URL"_ustr);
}

std::string COKitImpl::getVersionInfo()
{
    SetLastExceptionMsg();
    return convertOUStringToStdString(ReplaceStringHookProc(
        u"{ "
        "\"ProductName\": \"%PRODUCTNAME\", "
        "\"ProductVersion\": \"%PRODUCTVERSION\", "
        "\"ProductExtension\": \"%PRODUCTEXTENSION\", "
        "\"BuildId\": \"%BUILDID\""
#if BUILDCONFIG_RECORDED
        ", \"BuildConfig\": \"" BUILDCONFIG "\""
#endif
        " }"_ustr));
}

static void aBasicErrorFunc(const OUString& rError, const OUString& rAction)
{
    OString aBuffer = "Unexpected dialog: " +
        OUStringToOString(rAction, RTL_TEXTENCODING_ASCII_US) +
        " Error: " +
        OUStringToOString(rError, RTL_TEXTENCODING_ASCII_US);

    fprintf(stderr, "Unexpected basic error dialog '%s'\n", aBuffer.getStr());
}

static bool initialize_uno(const OUString& aAppProgramURL)
{
    // Honor explicit overrides so that embedders (e.g. LibreOfficeKit
    // consumers) can relocate fundamentalrc/unorc outside the install dir.
    // Check the process environment directly first because initialize_uno is
    // invoked before the rtl bootstrap has loaded any ini file.
    const char* pBootstrapEnv = getenv("URE_BOOTSTRAP");
    const bool bHasBootstrapOverride = pBootstrapEnv && *pBootstrapEnv;
#ifdef IOS
    const char* pUnoIniEnv = getenv("URE_UNO_INI_URI");
    const bool bHasUnoIniOverride = pUnoIniEnv && *pUnoIniEnv;
    if (!bHasBootstrapOverride)
    {
        rtl::Bootstrap::setIniFilename(aAppProgramURL + "/" SAL_CONFIGFILE("fundamental"));
    }
    if (bHasUnoIniOverride)
    {
        // Fall through to the no-arg overload so that getUnoIniUri() (and
        // thus the URE_UNO_INI_URI override) is honored.
        xContext = cppu::defaultBootstrap_InitialComponentContext();
    }
    else
    {
        xContext = cppu::defaultBootstrap_InitialComponentContext(aAppProgramURL + "/rc");
    }
#elif defined MACOSX
    if (!bHasBootstrapOverride)
        rtl::Bootstrap::setIniFilename(aAppProgramURL + "/../Resources/" SAL_CONFIGFILE("soffice"));
    xContext = cppu::defaultBootstrap_InitialComponentContext();
#else
    if (!bHasBootstrapOverride)
        rtl::Bootstrap::setIniFilename(aAppProgramURL + "/" SAL_CONFIGFILE("soffice"));
    xContext = cppu::defaultBootstrap_InitialComponentContext();
#endif

    if (!xContext.is())
    {
        SetLastExceptionMsg(u"XComponentContext could not be created"_ustr);
        SAL_INFO("kit", "XComponentContext could not be created");
        return false;
    }

    xFactory = xContext->getServiceManager();
    if (!xFactory.is())
    {
        SetLastExceptionMsg(u"XMultiComponentFactory could not be created"_ustr);
        SAL_INFO("kit", "XMultiComponentFactory could not be created");
        return false;
    }

    xSFactory.set(xFactory, uno::UNO_QUERY_THROW);
    comphelper::setProcessServiceFactory(xSFactory);

    SAL_INFO("kit", "Uno initialized  - " <<  xContext.is());

    // set UserInstallation to user profile dir in test/user-template
//    rtl::Bootstrap aDefaultVars;
//    aDefaultVars.set(OUString("UserInstallation"), aAppProgramURL + "../registry" );
    // configmgr setup ?

    return true;
}

// pre-unipoll version.
static void lo_startmain(void*)
{
    osl_setThreadName("lo_startmain");

    if (comphelper::SolarMutex::get())
        Application::GetSolarMutex().tryToAcquire();

    Application::UpdateMainThread();

    soffice_main();

    Application::ReleaseSolarMutex();
}

// unipoll version.
void COKitImpl::runLoop(COKitPollCallback pPollCallback, COKitWakeCallback pWakeCallback,
                        void* pData)
{
#if defined(IOS) || defined(ANDROID)
    Application::GetSolarMutex().acquire();
#endif

    {
        SolarMutexGuard aGuard;

        vcl::kit::registerPollCallbacks(pPollCallback, pWakeCallback, pData);
        KitHelper::registerViewCallbacks();
        Application::UpdateMainThread();
        soffice_main();
    }
#if defined(IOS) || defined(ANDROID)
    vcl::kit::unregisterPollCallbacks();
    Application::ReleaseSolarMutex();
#endif
}

void COKitImpl::registerAnyInputCallback(COKitAnyInputCallback pAnyInputCallback, void* pData)
{
    SolarMutexGuard aGuard;
    comphelper::COKit::setAnyInputCallback(pAnyInputCallback, pData, []() -> int {
        return Scheduler::GetMostUrgentTaskPriority();
    });
}

void COKitImpl::registerFileSaveDialogCallback(COKitFileSaveDialogCallback pFileSaveDialogCallback)
{
    SolarMutexGuard aGuard;
    comphelper::COKit::setFileSaveDialogCallback(pFileSaveDialogCallback);
}

void COKitImpl::registerRevealInFileManagerCallback(
    COKitRevealInFileManagerCallback pRevealInFileManagerCallback)
{
    SolarMutexGuard aGuard;
    comphelper::COKit::setRevealInFileManagerCallback(pRevealInFileManagerCallback);
}

int COKitImpl::getDocsCount()
{
    SolarMutexGuard aGuard;
    return KitHelper::getDocsCount();

}

static void lo_status_indicator_callback(void *data, comphelper::COKit::statusIndicatorCallbackType type, int percent, const char* pText)
{
    COKitImpl* pLib = static_cast<COKitImpl*>(data);

    if (!pLib->mpCallback)
        return;

    switch (type)
    {
    case comphelper::COKit::statusIndicatorCallbackType::Start:
        pLib->mpCallback(COKitCallbackType::STATUS_INDICATOR_START, pText, pLib->mpCallbackData);
        break;
    case comphelper::COKit::statusIndicatorCallbackType::SetValue:
        pLib->mpCallback(COKitCallbackType::STATUS_INDICATOR_SET_VALUE,
            OUString(OUString::number(percent)).toUtf8().getStr(), pLib->mpCallbackData);
        break;
    case comphelper::COKit::statusIndicatorCallbackType::Finish:
        pLib->mpCallback(COKitCallbackType::STATUS_INDICATOR_FINISH, nullptr, pLib->mpCallbackData);
        break;
    }
}

/// Used by preloadData (COKit) for providing different shortcuts for different languages.
static void preLoadShortCutAccelerators()
{
    std::unordered_map<OUString, cpo::uno::Reference<cpo::ui::XAcceleratorConfiguration>>& acceleratorConfs = KitHelper::getAcceleratorConfs();
    cpo::uno::Sequence<OUString> installedLocales(officecfg::Setup::Office::InstalledLocales::get()->getElementNames());
    OUString actualLang = officecfg::Setup::L10N::ooLocale::get();

    for (sal_Int32 i = 0; i < installedLocales.getLength(); i++)
    {
        // Set the UI language to current one, before creating the accelerator.
        std::shared_ptr<comphelper::ConfigurationChanges> batch(comphelper::ConfigurationChanges::create());
        officecfg::Setup::L10N::ooLocale::set(installedLocales[i], batch);
        batch->commit();

        // Supported module names: Writer, Calc, Draw, Impress
        static constexpr OUString supportedModuleNames[] = {
            u"com.sun.star.text.TextDocument"_ustr,
            u"com.sun.star.sheet.SpreadsheetDocument"_ustr,
            u"com.sun.star.drawing.DrawingDocument"_ustr,
            u"com.sun.star.presentation.PresentationDocument"_ustr,
        };
        // Create the accelerators.
        for (const OUString& supportedModuleName : supportedModuleNames)
        {
            OUString key = supportedModuleName + installedLocales[i];
            acceleratorConfs[key] = svt::AcceleratorExecute::kit_createNewAcceleratorConfiguration(::comphelper::getProcessComponentContext(), supportedModuleName);
        }
    }

    // Set the UI language back to default one.
    std::shared_ptr<comphelper::ConfigurationChanges> batch(comphelper::ConfigurationChanges::create());
    officecfg::Setup::L10N::ooLocale::set(actualLang, batch);
    batch->commit();
}

static void preLoadTypeDetection()
{
    uno::Reference<document::XTypeDetection> xTypeDetection(
        xFactory->createInstanceWithContext(u"com.sun.star.document.TypeDetection"_ustr, xContext),
        uno::UNO_QUERY);
    if (xTypeDetection)
    {
        SvMemoryStream aMemory;
        // just enough to check zip based type detection
        const sal_uInt8 aMinimalZip[30] = { 0x50, 0x4b, 0x03, 0x04,
                                            0x14, 0x00, 0x00, 0x08 };
        aMemory.WriteBytes(aMinimalZip, std::size(aMinimalZip));
        uno::Reference<io::XStream> xInputStream = new utl::OStreamWrapper(aMemory);

        cpo::uno::Sequence<beans::PropertyValue> aMediaDesc(2);
        auto pArgs = aMediaDesc.getArray();
        pArgs[0].Name = u"URL"_ustr;
        pArgs[0].Value <<= u"private:stream"_ustr;
        pArgs[1].Name = u"InputStream"_ustr;
        pArgs[1].Value <<= xInputStream;

        xTypeDetection->queryTypeByDescriptor(aMediaDesc, true);
    }
}

/// Used only by COKit when used by Online to pre-initialize
static void preloadData()
{
    comphelper::ProfileZone aZone("preload data");

    // Preload against a scratch profile, so whatever is warmed up here does
    // not leave anything behind in the one the kits will use.
    OUString sUserPath;
    rtl::Bootstrap::get(u"UserInstallation"_ustr, sUserPath);
    utl::TempFileNamed aTempDir(nullptr, true);
    aTempDir.EnableKillingFile();
    rtl::Bootstrap::set(u"UserInstallation"_ustr, aTempDir.GetURL());

    // Nothing ships as an extension, so nothing has to be registered as one.
    // Make sure nothing goes looking either: the walk is pure cost, and it
    // writes into the profile it walks.
    ::rtl::Bootstrap::set( u"DISABLE_EXTENSION_SYNCHRONIZATION"_ustr, u"true"_ustr);

    std::cerr << "Preload textencodings"; // sal_textenc
    // Use RTL_TEXTENCODING_MS_1250 to trigger Impl_getTextEncodingData
    // to dlopen sal_textenclo
    (void)OUStringToOString(u"arbitrary string", RTL_TEXTENCODING_MS_1250);
    std::cerr << "\n";

    // setup the remote checkers before spell checking init. Their servers
    // are asked here, within the probe's limit, so the kits are forked with
    // the languages already left to them; a kit asks again itself, as its
    // jail may not reach what this process reaches.
    desktop::remotechecker::setRemoteCheckerConfig();
    desktop::remotechecker::leaveLanguagesToRemoteCheckers();
    desktop::remotechecker::logRemoteCheckerLanguages();

    // preload all available dictionaries
    linguistic2::DictionaryList::create(comphelper::getProcessComponentContext());
    cpo::uno::Reference<css::linguistic2::XLinguServiceManager> xLngSvcMgr =
        css::linguistic2::LinguServiceManager::create(comphelper::getProcessComponentContext());
    cpo::uno::Reference<linguistic2::XSpellChecker> xSpellChecker(xLngSvcMgr->getSpellChecker());

    std::cerr << "Preloading local dictionaries: ";
    cpo::uno::Reference<linguistic2::XSupportedLocales> xSpellLocales(xSpellChecker, cpo::uno::UNO_QUERY_THROW);
    cpo::uno::Sequence< css::lang::Locale > aLocales = xSpellLocales->getLocales();
    for (const auto& it : aLocales)
    {
        std::cerr << LanguageTag::convertToBcp47(it) << " ";
        css::beans::PropertyValues aNone;
        xSpellChecker->isValid(u"forcefed"_ustr, it, aNone);
    }
    std::cerr << "\n";

    // Hack to load and cache the module liblocaledata_others.so which is not loaded normally
    // (when loading dictionaries of just non-Asian locales). Creating a XCalendar of one Asian locale
    // will cheaply load this missing "others" locale library. Appending an Asian locale in
    // KIT_ALLOWLIST_LANGUAGES env-var also works but at the cost of loading that dictionary.
    cpo::uno::Reference< css::i18n::XCalendar > xCal = css::i18n::LocaleCalendar::create(comphelper::getProcessComponentContext());
    css::lang::Locale aAsianLocale = { u"hi"_ustr, u"IN"_ustr, {} };
    xCal->loadDefaultCalendar(aAsianLocale);

    // preload all available thesauri
    cpo::uno::Reference<linguistic2::XThesaurus> xThesaurus(xLngSvcMgr->getThesaurus());
    cpo::uno::Reference<linguistic2::XSupportedLocales> xThesLocales(xThesaurus, cpo::uno::UNO_QUERY_THROW);
    aLocales = xThesLocales->getLocales();
    std::cerr << "Preloading local thesauri: ";
    for (const auto& it : aLocales)
    {
        std::cerr << LanguageTag::convertToBcp47(it) << " ";
        css::beans::PropertyValues aNone;
        xThesaurus->queryMeanings(u"forcefed"_ustr, it, aNone);
    }
    std::cerr << "\n";

    // preload all available hyphenators
    cpo::uno::Reference<linguistic2::XHyphenator> xHyphenator(xLngSvcMgr->getHyphenator());
    cpo::uno::Reference<linguistic2::XSupportedLocales> xHyphLocales(xHyphenator, cpo::uno::UNO_QUERY_THROW);
    aLocales = xHyphLocales->getLocales();
    std::cerr << "Preloading local hyphenators: ";
    for (auto &it : std::as_const(aLocales))
    {
        std::cerr << LanguageTag::convertToBcp47(it) << " ";
        css::beans::PropertyValues aNone;
        xHyphenator->createPossibleHyphens(u"forcefed"_ustr, it, aNone);
    }
    std::cerr << "\n";

    std::cerr << "Preload Lightproof rules\n";
    try
    {
        uno::Reference<lang::XInitialization> xLightproof(
            comphelper::getProcessServiceFactory()->createInstance(u"cpo.lingu.Lightproof"_ustr),
            uno::UNO_QUERY);
        if (xLightproof.is())
            xLightproof->initialize({ uno::Any(u"preload"_ustr) });
    }
    catch (const cpo::uno::Exception&)
    {
        TOOLS_WARN_EXCEPTION("kit", "cannot preload the Lightproof rules");
    }

    std::cerr << "Preloading breakiterator\n";
    if (aLocales.getLength())
    {
        cpo::uno::Reference< css::i18n::XBreakIterator > xBreakIterator = css::i18n::BreakIterator::create(xContext);
        css::i18n::LineBreakUserOptions aUserOptions;
        css::i18n::LineBreakHyphenationOptions aHyphOptions( LinguMgr::GetHyphenator(), cpo::uno::Sequence<beans::PropertyValue>(), 1 );
        xBreakIterator->getLineBreak(u""_ustr, /*nMaxBreakPos*/0, aLocales[0], /*nMinBreakPos*/0, aHyphOptions, aUserOptions);
    }

    cpo::uno::Reference< cpo::ui::XAcceleratorConfiguration > xGlobalCfg = cpo::ui::GlobalAcceleratorConfiguration::create(
        comphelper::getProcessComponentContext());
    xGlobalCfg->getAllKeyEvents();

    std::cerr << "Preload icons\n";
    ImageTree &images = ImageTree::get();
    images.getImageUrl(u"forcefed.png"_ustr, u"style"_ustr, u"FO_oo"_ustr);

    std::cerr << "Preload short cut accelerators\n";
    preLoadShortCutAccelerators();

    // Each document sends the palettes of the color picker to its first view.
    std::cerr << "Preload color palettes\n";
    PaletteManager::preloadPalettes();

    std::cerr << "Preload languages\n";

    // force load language singleton
    SvtLanguageTable::HasLanguageType(LANGUAGE_SYSTEM);
    (void)LanguageTag::isValidBcp47(u"foo"_ustr, nullptr);

    std::cerr << "Preload fonts\n";

    // Initialize fonts.
    cpo::uno::Reference<css::linguistic2::XLinguServiceManager2> xLangSrv = css::linguistic2::LinguServiceManager::create(xContext);
    if (xLangSrv.is())
    {
        cpo::uno::Reference<css::linguistic2::XSpellChecker> xSpell = xLangSrv->getSpellChecker();
        if (xSpell.is())
            aLocales = xSpell->getLocales();
    }

    for (const auto& aLocale : aLocales)
    {
        //TODO: Add more types and cache more aggressively. For now this initializes the fontcache.
        using namespace ::com::sun::star::i18n::ScriptType;
        LanguageType nLang;
        nLang = MsLangId::resolveSystemLanguageByScriptType(LanguageTag::convertToLanguageType(aLocale, false), LATIN);
        OutputDevice::GetDefaultFont(DefaultFontType::LATIN_SPREADSHEET, nLang, GetDefaultFontFlags::OnlyOne);
        nLang = MsLangId::resolveSystemLanguageByScriptType(LanguageTag::convertToLanguageType(aLocale, false), ASIAN);
        OutputDevice::GetDefaultFont(DefaultFontType::CJK_SPREADSHEET, nLang, GetDefaultFontFlags::OnlyOne);
        nLang = MsLangId::resolveSystemLanguageByScriptType(LanguageTag::convertToLanguageType(aLocale, false), COMPLEX);
        OutputDevice::GetDefaultFont(DefaultFontType::CTL_SPREADSHEET, nLang, GetDefaultFontFlags::OnlyOne);
    }

    std::cerr << "Preload module UI configuration\n";
    try
    {
        uno::Reference<cpo::ui::XModuleUIConfigurationManagerSupplier> xUICfgSupplier =
            cpo::ui::theModuleUIConfigurationManagerSupplier::get(xContext);
        uno::Reference<container::XNameAccess> xModules(
            css::frame::ModuleManager::create(xContext), uno::UNO_QUERY_THROW);
        for (const OUString& rModule : xModules->getElementNames())
        {
            try
            {
                xUICfgSupplier->getUIConfigurationManager(rModule);
            }
            catch (const cpo::uno::Exception&)
            {
            }
        }
    }
    catch (const cpo::uno::Exception&)
    {
    }

    std::cerr << "Preload config\n";
#if defined __GNUC__ || defined __clang__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-variable"
#endif
    static SvtOptionsDialogOptions aDialogOptions;
    static SvtCTLOptions aSvtCTLOptions;
    static svtools::ColorConfig aColorConfig;
    static SvtMiscOptions aSvtMiscOptions;
    static SvtCommandOptions aSvtCommandOptions;
    static SvtLinguConfig aSvtLinguConfig;
    static SvtModuleOptions aSvtModuleOptions;
    static SvtPathOptions aSvtPathOptions;
    static SvtSearchOptions aSvtSearchOptions;
    static SvtSysLocaleOptions aSvtSysLocaleOptions;
    static SvtUserOptions aSvtUserOptions;
    //static SvtViewOptions aSvtViewOptions;
    static AllSettings aAllSettings;
#if defined __GNUC__ || defined __clang__
#pragma GCC diagnostic pop
#endif

    struct PreloadComponent
    {
        OUString factory;
        OUString sampleImage;
    };

    static constexpr PreloadComponent preloadComponents[] = {
        { u"private:factory/swriter"_ustr, u".uno:StyleApply"_ustr },
        { u"private:factory/scalc"_ustr, u".uno:NumberFormatCurrency"_ustr },
        { u"private:factory/simpress"_ustr, u".uno:MoveSlideLast"_ustr },
        { u"private:factory/sdraw"_ustr, u".uno:MovePageLast"_ustr }
    };
    // getting the remote LibreOffice service manager
    uno::Reference<frame::XDesktop> xCompLoader(frame::Desktop::create(xContext));

    // Preload and close each of the main components once to initialize global state
    cpo::uno::Sequence<css::beans::PropertyValue> szEmptyArgs(0);
    for (const auto& component : preloadComponents)
    {
        auto xComp = xCompLoader->loadComponentFromURL(component.factory, u"_blank"_ustr, 0, szEmptyArgs);

        if (component.factory == "private:factory/swriter")
        {
            // Query every style family to initialize writer's on-demand created table style
            // globals before the kits are forked
            getComponentStyles(xComp, COKitDocumentType::TEXT, ".uno:StyleApply",
                               /*bAllFamilies=*/true);
        }

        uno::Reference<frame::XModel> xModel(xComp, uno::UNO_QUERY);
        cpo::uno::Reference<css::frame::XController> xController(xModel ? xModel->getCurrentController() : nullptr);
        cpo::uno::Reference<css::frame::XFrame> xFrame(xController ? xController->getFrame() : nullptr);
        SAL_WARN_IF(!xFrame, "kit", "Unable to get ImageList for:" << component.factory);
        if (xFrame)
        {
            // Query for some image specific to this module to load all the modules command images.
            vcl::CommandInfoProvider::GetXGraphicForCommand(component.sampleImage, xFrame);
            // Query for some image that is in the global command list of commands to populate that
            // separate cache
            vcl::CommandInfoProvider::GetXGraphicForCommand(u".uno:CharFontName"_ustr, xFrame);
        }

        xComp->dispose();
    }

    // Preload typedetection
    preLoadTypeDetection();

    // Set user profile's path back to the original one
    rtl::Bootstrap::set(u"UserInstallation"_ustr, sUserPath);

    // Note that unotools::Bootstrap has initialized from the temp UserInstallation at this point
    // see Bootstrap::reloadData for when it gets resynced
}

namespace {

void activateNotebookbar(std::u16string_view rApp)
{
    OUString aPath = OUString::Concat("org.openoffice.Office.UI.ToolbarMode/Applications/") + rApp;

    const utl::OConfigurationTreeRoot aAppNode(xContext, aPath, true);

    if (aAppNode.isValid())
    {
        aAppNode.setNodeValue(u"Active"_ustr, Any(u"notebookbar_online.ui"_ustr));
        aAppNode.commit();
    }
}

void setHelpRootURL()
{
    const char* pHelpRootURL = ::getenv("KIT_HELP_URL");
    if (pHelpRootURL)
    {
        OUString aHelpRootURL = OStringToOUString(pHelpRootURL, RTL_TEXTENCODING_UTF8);
        try
        {
            std::shared_ptr<comphelper::ConfigurationChanges> batch(comphelper::ConfigurationChanges::create());
            officecfg::Office::Common::Help::HelpRootURL::set(aHelpRootURL, batch);
            batch->commit();
        }
        catch (cpo::uno::Exception const& rException)
        {
            SAL_WARN("kit", "Failed to set the help root URL: " << rException.Message);
        }
    }
}

void setCertificateDir()
{
    const char* pEnvVarString = ::getenv("LO_CERTIFICATE_DATABASE_PATH");
    if (pEnvVarString)
    {
        OUString aCertificateDatabasePath = OStringToOUString(pEnvVarString, RTL_TEXTENCODING_UTF8);
        try
        {
            std::shared_ptr<comphelper::ConfigurationChanges> pBatch(comphelper::ConfigurationChanges::create());
            officecfg::Office::Common::Security::Scripting::CertDir::set(aCertificateDatabasePath, pBatch);
            officecfg::Office::Common::Security::Scripting::ManualCertDir::set(aCertificateDatabasePath, pBatch);
            pBatch->commit();
        }
        catch (cpo::uno::Exception const& rException)
        {
            SAL_WARN("kit", "Failed to set the NSS certificate database directory: " << rException.Message);
        }
    }
}


}

static int lo_initialize(COKit* pThis, const char* pAppPath, const char* pUserProfileUrl)
{
    enum {
        PRE_INIT,     // setup shared data in master process
        SECOND_INIT,  // complete init. after fork
        FULL_INIT     // do a standard complete init.
    } eStage;

    // Did we do a pre-initialize
    static bool bPreInited = false;
    static bool bUnipoll = false;
    static bool bProfileZones = false;
    static bool bNotebookbar = false;

    { // cf. string lifetime for preinit
        std::vector<OUString> aOpts;

        // ':' delimited options - avoiding ABI change for new parameters
        const char *pOptions = getenv("SAL_KIT_OPTIONS");
        if (pOptions)
            aOpts = comphelper::string::split(OUString(pOptions, strlen(pOptions), RTL_TEXTENCODING_UTF8), ':');
        for (const auto &it : aOpts)
        {
            if (it == "unipoll")
                bUnipoll = true;
            if (it == "compact_fonts")
                gUseCompactFonts = true;
            else if (it == "profile_events")
                bProfileZones = true;
            else if (it == "sc_no_grid_bg")
                comphelper::COKit::setCompatFlag(
                    comphelper::COKit::Compat::scNoGridBackground);
            else if (it == "sc_print_twips_msgs")
                comphelper::COKit::setCompatFlag(
                    comphelper::COKit::Compat::scPrintTwipsMsgs);
            else if (it == "notebookbar")
                bNotebookbar = true;
            else if (it == "emergency_save")
            {
                // The soffice mode makes the signal handlers that are set up later catch SIGSEGV
                // too, so a segmentation fault also reaches the emergency save.
                sal_detail_initialize(sal::detail::InitializeSoffice, nullptr);
                desktop::Desktop::EnableEmergencySave();
            }
        }
    }

#ifdef LINUX
    // Enforce SAL_ALLOWED_PATHS:
    rtl_alloc_preInit(2);
#endif

    if (const char* pAllowlist = ::getenv("KIT_HOST_ALLOWLIST"))
        HostFilter::setAllowedHosts(pAllowlist);

    if (const char* pHostExemptVerifyHost = ::getenv("KIT_HOST_ALLOWLIST_EXEMPT_VERIFY_HOST"))
        HostFilter::setAllowedHostsExemptVerifyHost(strncmp(pHostExemptVerifyHost,"1", 1) == 0);

    if (const char* pExtRefPaths = ::getenv("KIT_ALLOWED_EXTREF_PATHS"))
        HostFilter::setAllowedExtRefPaths(pExtRefPaths);

    // What stage are we at ?
    if (pThis == nullptr)
    {
        eStage = PRE_INIT;
        if (cok_preinit_2_called)
        {
            SAL_INFO("kit", "Create libreoffice object");
            gImpl = new COKitImpl();
        }
    }
    else if (bPreInited)
        eStage = SECOND_INIT;
    else
        eStage = FULL_INIT;

    COKitImpl* pLib = static_cast<COKitImpl*>(pThis);

    if (bInitialized)
        return 1;

    // Turn profile zones on early
    if (bProfileZones && eStage == SECOND_INIT)
    {
        comphelper::TraceEvent::startRecording();
        traceEventDumper = new TraceEventDumper();
    }

    comphelper::ProfileZone aZone("kit-init");

    if (eStage == PRE_INIT)
    {
        rtl_alloc_preInit(1);

        // Set the default timezone to the TZ envar, if set.
        const char* tz = ::getenv("TZ");
        KitHelper::setDefaultTimezone(!!tz, tz ? OStringToOUString(tz, RTL_TEXTENCODING_UTF8)
                                                  : OUString());
#ifdef UNX
        if (urandom < 0)
            urandom = open("/dev/urandom", O_RDONLY);
#endif
    }

    if (eStage != SECOND_INIT)
        comphelper::COKit::setActive();

    if (eStage != PRE_INIT)
        comphelper::COKit::setStatusIndicatorCallback(lo_status_indicator_callback, pLib);

    OUString aAppPath;
    if (pAppPath)
    {
        aAppPath = OUString(pAppPath, strlen(pAppPath), RTL_TEXTENCODING_UTF8);
    }
    else
    {
#if defined ANDROID || defined __EMSCRIPTEN__
        if (const char* pAppDataDir = lo_get_app_data_dir())
        {
            aAppPath = OUString::fromUtf8(pAppDataDir) + "/program";
        }
        else
#endif
        {
            // Fun conversion dance back and forth between URLs and system paths...
            OUString aAppURL;
            (void)::osl::Module::getUrlFromAddress(reinterpret_cast<oslGenericFunction>(lo_initialize),
                                                   aAppURL);
            osl::FileBase::getSystemPathFromFileURL( aAppURL, aAppPath );
        }

#ifdef IOS
        // The above gives something like
        // "/private/var/containers/Bundle/Application/953AA851-CC15-4C60-A2CB-C2C6F24E6F71/Foo.app/Foo",
        // and we want to drop the final component (the binary name).
        sal_Int32 lastSlash = aAppPath.lastIndexOf('/');
        assert(lastSlash > 0);
        aAppPath = aAppPath.copy(0, lastSlash);
#endif
    }

    OUString aAppURL;
    if (osl::FileBase::getFileURLFromSystemPath(aAppPath, aAppURL) != osl::FileBase::E_None)
        return 0;

    if (pUserProfileUrl)
    {
        OUString url(
            pUserProfileUrl, strlen(pUserProfileUrl), RTL_TEXTENCODING_UTF8);
        OUString path;
        if (url.startsWithIgnoreAsciiCase("vnd.sun.star.pathname:", &path))
        {
            OUString url2;
            osl::FileBase::RC e = osl::FileBase::getFileURLFromSystemPath(
                path, url2);
            if (e == osl::FileBase::E_None)
                url = url2;
            else
                SAL_WARN("kit", "resolving <" << url << "> failed with " << +e);
        }

        rtl::Bootstrap::set(u"UserInstallation"_ustr, url);
        rtl::Bootstrap::set(u"BRAND_BASE_DIR"_ustr, aAppURL + "/..");
        if (eStage == SECOND_INIT)
        {
            comphelper::rng::reseed();

            utl::Bootstrap::reloadData();

            // Now that bootstrap User/Shared installation paths have been (re)set to the final
            // location, reinitialize the PathSubstitution rules and PathSettings so that
            // $(userurl)/$(instdir) path variables will be expanded using these newly set
            // paths and not the paths detected during preinit which used unorthodox throwaway
            // temp locations

            // First reinitialize the PathSubstitution rules
            uno::Reference<css::util::XStringSubstitution> xPathSubst(util::PathSubstitution::create(xContext));
            uno::Reference<lang::XInitialization> xReInitSubstitution(xPathSubst, uno::UNO_QUERY_THROW);
            xReInitSubstitution->initialize({});

            // PathSettings depend on PathSubstitution rules
            uno::Reference<css::util::XPathSettings> xPathSettings = util::thePathSettings::get(xContext);
            uno::Reference<lang::XInitialization> xReInitSettings(xPathSettings, uno::UNO_QUERY_THROW);
            xReInitSettings->initialize({});
            reInitDictionaryList();
            SvxAutoCorrCfg::Get().ReloadPaths();
        }
    }

#ifdef IOS
    // A LibreOffice-using iOS app should have the ICU data file in the app bundle. Initialize ICU
    // to use that.
    NSString *bundlePath = [[NSBundle mainBundle] bundlePath];

    // ...or use the path from LIBREOFFICE_ICU_DATA when the embedder wants ICU.dat to live
    // outside the app bundle (e.g. inside a framework's resource directory).
    const char *icuDataEnv = ::getenv("LIBREOFFICE_ICU_DATA");
    const char *icuDataPath = icuDataEnv
        ? icuDataEnv
        : [[bundlePath stringByAppendingPathComponent:@"ICU.dat"] UTF8String];

    int fd = open(icuDataPath, O_RDONLY);
    if (fd == -1)
        NSLog(@"Could not open ICU data file %s", icuDataPath);
    else
    {
        struct stat st;
        if (fstat(fd, &st) == -1)
            NSLog(@"fstat on ICU data file failed: %s", strerror(errno));
        else
        {
            void *icudata = mmap(0, (size_t) st.st_size, PROT_READ, MAP_FILE|MAP_PRIVATE, fd, 0);
            if (icudata == MAP_FAILED)
                NSLog(@"mmap failed: %s", strerror(errno));
            else
            {
                UErrorCode icuStatus = U_ZERO_ERROR;
                udata_setCommonData(icudata, &icuStatus);
                if (U_FAILURE(icuStatus))
                    NSLog(@"udata_setCommonData failed");
                else
                {
                    // Quick test that ICU works...
                    UConverter *cnv = ucnv_open("iso-8859-3", &icuStatus);
                    if (U_SUCCESS(icuStatus))
                        ucnv_close(cnv);
                    else
                        NSLog(@"ucnv_open() failed: %s", u_errorName(icuStatus));
                }
            }
        }
        close(fd);
    }
#endif

    try
    {
        if (eStage != SECOND_INIT)
        {
            SAL_INFO("kit", "Attempting to initialize UNO");

            if (!initialize_uno(aAppURL))
                return 0;

            // Force headless -- this is only for bitmap rendering.
            rtl::Bootstrap::set(u"SAL_USE_VCLPLUGIN"_ustr, u"svp"_ustr);

            // We specifically need to make sure we have the "headless"
            // command arg set (various code specifically checks via
            // CommandLineArgs):
            desktop::Desktop::GetCommandLineArgs().setHeadless();

#ifdef IOS
            if (InitVCL())
            {
                static bool bFirstTime = true;
                if (bFirstTime)
                {
                    Application::GetSolarMutex().release();
                    bFirstTime = false;
                }
            }
            SfxApplication::GetOrCreate();
#endif


            // Configure system language early, before InitVCL() and service
            // manager preload trigger locale-dependent code paths.
            MsLangId::setConfiguredSystemUILanguage(LANGUAGE_ENGLISH_US);
            LanguageTag::setConfiguredSystemLanguage(LANGUAGE_ENGLISH_US);

            if (eStage == PRE_INIT)
            {
                {
                    comphelper::ProfileZone aInit("Init vcl");
                    std::cerr << "Init vcl\n";
                    InitVCL();
                }

                // pre-load all component libraries.
                if (!xContext.is())
                    throw cpo::uno::DeploymentException(u"preInit: XComponentContext is not created"_ustr);

                cpo::uno::Reference< cpo::uno::XInterface > xService;
                xContext->getValueByName(u"/singletons/com.sun.star.lang.theServiceManager"_ustr) >>= xService;
                if (!xService.is())
                    throw cpo::uno::DeploymentException(u"preInit: XMultiComponentFactory is not created"_ustr);

                cpo::uno::Reference<css::lang::XInitialization> aService(
                    xService, cpo::uno::UNO_QUERY_THROW);

                // pre-requisites:
                // In order to load implementations and invoke
                // component factory it is required:
                // 1) defaultBootstrap_InitialComponentContext()
                // 2) comphelper::setProcessServiceFactory(xSFactory);
                // 3) InitVCL()
                {
                    comphelper::ProfileZone aInit("preload");
                    aService->initialize({cpo::uno::Any(u"preload"_ustr)});
                }
                { // Force load some modules
                    comphelper::ProfileZone aInit("preload modules");
                    VclBuilderPreload();
                    VclAbstractDialogFactory::Create();
                }

                setLanguageAndLocale(u"en-US"_ustr);

                // The caches of command labels and images are per UI language, which is the
                // COKit language tag, so fill them for the views in en-US
                const LanguageTag aPreviousLanguage(comphelper::COKit::getLanguageTag());
                comphelper::COKit::setLanguageTag(LanguageTag(u"en-US"_ustr));
                preloadData();
                comphelper::COKit::setLanguageTag(aPreviousLanguage);

                // Release Solar Mutex, lo_startmain thread should acquire it.
                Application::ReleaseSolarMutex();
            }
            else
                setLanguageAndLocale(u"en-US"_ustr);
        }

        if (eStage != PRE_INIT)
        {
            SAL_INFO("kit", "Re-initialize temp paths");
            SvtPathOptions aOptions;
            OUString aNewTemp;
            osl::FileBase::getTempDirURL(aNewTemp);
            aOptions.SetTempPath(aNewTemp);
            // The work path has to be somewhere that exists inside the jail
            aOptions.SetWorkPath(aNewTemp);
            desktop::Desktop::CreateTemporaryDirectory();

            // The RequestHandler is specifically set to be ready when all the other
            // init in Desktop::Main (run from soffice_main) is done. We can enable
            // the RequestHandler here (without starting any IPC thread;
            // shortcutting the invocation in Desktop::Main that would start the IPC
            // thread), and can then use it to wait until we're definitely ready to
            // continue.

            SAL_INFO("kit", "Enabling RequestHandler");
            RequestHandler::Enable(false);
            SAL_INFO("kit", "Starting soffice_main");
            RequestHandler::SetReady(false);
            if (!bUnipoll)
            {
                // Start the main thread only in non-unipoll mode (i.e. multithreaded).
                pLib->maThread = osl_createThread(lo_startmain, nullptr);
                SAL_INFO("kit", "Waiting for RequestHandler");
                RequestHandler::WaitForReady();
                SAL_INFO("kit", "RequestHandler ready -- continuing");
            }
            else
                InitVCL();

            // Without the pre-initialization the first SvtMiscOptions is constructed when the
            // first view builds its notebookbar. It writes the icon theme into the application
            // settings, and that settings change makes every document view repaint, which
            // throws away the first tiles of the document. Construct one here, before there is
            // any view, so that the later constructions find the settings unchanged.
            {
                SolarMutexGuard aGuard;
                [[maybe_unused]] SvtMiscOptions aMiscOptions;
            }
        }

        if (eStage != SECOND_INIT)
            ErrorRegistry::RegisterDisplay(aBasicErrorFunc);

        SAL_INFO("kit", "COKit Initialized");
        if (eStage == PRE_INIT)
            bPreInited = true;
        else
            bInitialized = true;
    }
    catch (cpo::uno::Exception& exception)
    {
        fprintf(stderr, "Bootstrapping exception '%s'\n",
                 OUStringToOString(exception.Message, RTL_TEXTENCODING_UTF8).getStr());
    }

    if (eStage == PRE_INIT)
    {
        comphelper::ThreadPool::getSharedOptimalPool().shutdown();
    }

// Turn off quick editing on iOS, Android and Emscripten
#if defined IOS || defined ANDROID || defined __EMSCRIPTEN__
    if (officecfg::Office::Impress::Misc::TextObject::QuickEditing::get())
    {
        std::shared_ptr<comphelper::ConfigurationChanges> batch(comphelper::ConfigurationChanges::create());
        officecfg::Office::Impress::Misc::TextObject::QuickEditing::set(false, batch);
        batch->commit();
    }
#endif


    setHelpRootURL();
    setCertificateDir();
    desktop::translation::setTranslationConfig();
    desktop::remotechecker::setRemoteCheckerConfig();

    if (bNotebookbar)
    {
        std::shared_ptr<comphelper::ConfigurationChanges> batch(comphelper::ConfigurationChanges::create());
        officecfg::Office::UI::ToolbarMode::ActiveWriter::set(u"notebookbar_online.ui"_ustr, batch);
        officecfg::Office::UI::ToolbarMode::ActiveCalc::set(u"notebookbar_online.ui"_ustr, batch);
        officecfg::Office::UI::ToolbarMode::ActiveImpress::set(u"notebookbar_online.ui"_ustr, batch);
        officecfg::Office::UI::ToolbarMode::ActiveDraw::set(u"notebookbar_online.ui"_ustr, batch);
        batch->commit();

        activateNotebookbar(u"Writer");
        activateNotebookbar(u"Calc");
        activateNotebookbar(u"Impress");
        activateNotebookbar(u"Draw");
    }

    // staticize all strings.
    if (eStage == PRE_INIT)
        rtl_alloc_preInit(0);

    return bInitialized ? 1 : 0;
}

extern "C" {

SAL_JNI_EXPORT
COKit *cokit_hook_2(const char* install_path, const char* user_profile_url)
{
    static bool alreadyCalled = false;

    if ((!cok_preinit_2_called && !gImpl) || (cok_preinit_2_called && !alreadyCalled))
    {
        alreadyCalled = true;

        if (!cok_preinit_2_called)
        {
            SAL_INFO("kit", "Create libreoffice object");
            gImpl = new COKitImpl();
        }

        if (!lo_initialize(gImpl, install_path, user_profile_url))
        {
            delete gImpl;
        }
    }
    return static_cast<COKit*>(gImpl);
}

SAL_JNI_EXPORT
COKit *cokit_hook(const char* install_path)
{
    return cokit_hook_2(install_path, nullptr);
}

SAL_JNI_EXPORT
int cok_preinit(const char* install_path, const char* user_profile_url)
{
    return lo_initialize(nullptr, install_path, user_profile_url);
}

SAL_JNI_EXPORT
int cok_preinit_2(const char* install_path, const char* user_profile_url, COKit** kit)
{
    cok_preinit_2_called = true;
    int result = lo_initialize(nullptr, install_path, user_profile_url);
    if (kit != nullptr)
        *kit = gImpl;
    return result;
}

} // extern "C"

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
