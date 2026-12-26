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

#include <config_wasm_strip.h>

#include "docxexport.hxx"
#include "docxexportfilter.hxx"
#include "docxattributeoutput.hxx"
#include "docxsdrexport.hxx"
#include "docxhelper.hxx"
#include "NamespaceAdjustmentHandler.hxx"

#include <com/sun/star/document/XDocumentPropertiesSupplier.hpp>
#include <com/sun/star/document/XDocumentProperties.hpp>
#include <com/sun/star/document/XStorageBasedDocument.hpp>
#include <com/sun/star/drawing/XShape.hpp>
#include <com/sun/star/i18n/ScriptType.hpp>
#include <com/sun/star/frame/XModel.hpp>
#include <cpo/xml/dom/XDocument.hpp>
#include <com/sun/star/xml/sax/XSAXSerializable.hpp>
#include <com/sun/star/xml/sax/Writer.hpp>
#include <com/sun/star/awt/XControlModel.hpp>
#include <com/sun/star/io/XSeekable.hpp>
#include <com/sun/star/io/XStreamListener.hpp>
#include <com/sun/star/sdb/CommandType.hpp>
#include <com/sun/star/text/XTextFieldsSupplier.hpp>
#include <com/sun/star/util/XModifiable.hpp>
#include <cpo/xml/xpath/XPathAPI.hpp>
#include <cpo/xml/dom/XNode.hpp>
#include <cpo/xml/dom/XNodeList.hpp>
#include <cpo/xml/xpath/XXPathObject.hpp>
#include <databindingnamespaces.hxx>

#include <oox/token/namespaces.hxx>
#include <oox/token/tokens.hxx>
#include <oox/export/drawingml.hxx>
#include <oox/export/vmlexport.hxx>
#include <oox/export/chartexport.hxx>
#include <oox/export/shapes.hxx>
#include <oox/export/ThemeExport.hxx>
#include <oox/helper/propertyset.hxx>
#include <oox/token/relationship.hxx>
#include <oox/ole/olestorage.hxx>
#include <oox/ole/olehelper.hxx>

#include <svx/svdpage.hxx>
#include <svx/xfillit0.hxx>
#include <svx/xflbmtit.hxx>

#include <map>
#include <algorithm>
#include <condition_variable>
#include <mutex>

#include <IMark.hxx>
#include <IDocumentSettingAccess.hxx>
#include <IDocumentLayoutAccess.hxx>
#include <IDocumentStylePoolAccess.hxx>
#include <IDocumentDrawModelAccess.hxx>
#include <docsh.hxx>
#include <ndtxt.hxx>
#include "wrtww8.hxx"
#include <fmtline.hxx>
#include <fmtpdsc.hxx>
#include <frmfmt.hxx>
#include <frameformats.hxx>
#include <section.hxx>
#include <ftninfo.hxx>
#include <pagedesc.hxx>
#include <poolfmt.hxx>
#include <redline.hxx>
#include <swdbdata.hxx>
#include <drawdoc.hxx>

#include <editeng/unoprnms.hxx>
#include <editeng/editobj.hxx>
#include <editeng/outlobj.hxx>
#include <editeng/brushitem.hxx>
#include <editeng/hyphenzoneitem.hxx>

#include <viewsh.hxx>
#include <viewopt.hxx>

#include "ww8scan.hxx"
#include <oox/token/properties.hxx>
#include <comphelper/memorystream.hxx>
#include <comphelper/processfactory.hxx>
#include <comphelper/sequence.hxx>
#include <comphelper/storagehelper.hxx>
#include <comphelper/sequenceashashmap.hxx>
#include <o3tl/any.hxx>
#include <sal/log.hxx>
#include <unotools/ucbstreamhelper.hxx>
#include <comphelper/diagnose_ex.hxx>
#include <unotxdoc.hxx>
#include <formatflysplit.hxx>
#include <fmtanchr.hxx>

using namespace sax_fastparser;
using namespace ::comphelper;
using namespace ::com::sun::star;
using namespace ::cpo;
using namespace ::oox;

using oox::vml::VMLExport;

using sw::mark::MarkBase;

namespace
{

cpo::uno::Sequence<beans::PropertyValue>
lcl_getEmbeddingsList(const rtl::Reference<SwXTextDocument>& xTextDoc)
{
    cpo::uno::Sequence<beans::PropertyValue> aRet;

    if (!xTextDoc->getPropertySetInfo()->hasPropertyByName(UNO_NAME_MISC_OBJ_INTEROPGRABBAG))
        return aRet;

    cpo::uno::Sequence<beans::PropertyValue> xPropertyList;
    xTextDoc->getPropertyValue(UNO_NAME_MISC_OBJ_INTEROPGRABBAG) >>= xPropertyList;
    auto pProp = std::find_if(
        std::cbegin(xPropertyList), std::cend(xPropertyList),
        [](const beans::PropertyValue& rProp) { return rProp.Name == "OOXEmbeddings"; });

    if (pProp != std::cend(xPropertyList))
        pProp->Value >>= aRet;

    return aRet;
}

} // end anonymous namespace

AttributeOutputBase& DocxExport::AttrOutput() const
{
    return *m_pAttrOutput;
}

DocxAttributeOutput& DocxExport::DocxAttrOutput() const
{
    return *m_pAttrOutput;
}

MSWordSections& DocxExport::Sections() const
{
    return *m_pSections;
}

bool DocxExport::CollapseScriptsforWordOk( sal_uInt16 nScript, sal_uInt16 nWhich )
{
    // TODO FIXME is this actually true for docx? - this is ~copied from WW8
    if ( nScript == i18n::ScriptType::ASIAN )
    {
        // for asian in ww8, there is only one fontsize
        // and one fontstyle (posture/weight)
        switch ( nWhich )
        {
            case RES_CHRATR_FONTSIZE:
            case RES_CHRATR_POSTURE:
            case RES_CHRATR_WEIGHT:
                return false;
            default:
                break;
        }
    }
    else if ( nScript != i18n::ScriptType::COMPLEX )
    {
        // for western in ww8, there is only one fontsize
        // and one fontstyle (posture/weight)
        switch ( nWhich )
        {
            case RES_CHRATR_CJK_FONTSIZE:
            case RES_CHRATR_CJK_POSTURE:
            case RES_CHRATR_CJK_WEIGHT:
                return false;
            default:
                break;
        }
    }
    return true;
}

void DocxExport::AppendBookmarks( const SwTextNode& rNode, sal_Int32 nCurrentPos, sal_Int32 nLen, const SwRedlineData* pRedlineData )
{
    std::vector< OUString > aStarts;
    std::vector< OUString > aEnds;

    IMarkVector aMarks;
    if ( GetBookmarks( rNode, nCurrentPos, nCurrentPos + nLen, aMarks ) )
    {
        const bool bSdtGetsBookmarkEnd = m_pAttrOutput->DoesParaSdtPreventBookmarkEnd(nCurrentPos);
        for ( MarkBase* pMark : aMarks )
        {
            const sal_Int32 nStart = pMark->GetMarkStart().GetContentIndex();
            const sal_Int32 nEnd = pMark->GetMarkEnd().GetContentIndex();

            if (nStart == nCurrentPos && rNode == pMark->GetMarkStart().GetNode())
                aStarts.push_back( pMark->GetName().toString() );

            if (nEnd == nCurrentPos && rNode == pMark->GetMarkEnd().GetNode())
            {
                if (bSdtGetsBookmarkEnd)
                    m_pAttrOutput->WriteBookmarkEndWithParaSdt(pMark->GetName().toString());
                else
                    aEnds.push_back(pMark->GetName().toString());
            }
        }
    }

    const OUString& aStr( rNode.GetText() );
    const sal_Int32 nEnd = aStr.getLength();

    if ( nCurrentPos == nEnd )
        m_pAttrOutput->WriteFinalBookmarks_Impl( aStarts, aEnds );
    else
        m_pAttrOutput->WriteBookmarks_Impl( aStarts, aEnds, pRedlineData );
}

void DocxExport::AppendBookmark( const OUString& rName )
{
    std::vector< OUString > aStarts { rName };
    std::vector< OUString > aEnds { rName };

    m_pAttrOutput->WriteBookmarks_Impl( aStarts, aEnds );
}

void DocxExport::AppendBookmarkStart(const OUString& rName)
{
    std::vector<OUString> aStarts{ rName };
    std::vector<OUString> aEnds{};

    m_pAttrOutput->WriteBookmarks_Impl(aStarts, aEnds);
}

void DocxExport::AppendBookmarkEnd(const OUString& rName, bool bIsFinal)
{
    std::vector<OUString> aStarts{};
    std::vector<OUString> aEnds{ rName };

    if (bIsFinal)
        m_pAttrOutput->WriteFinalBookmarks_Impl(aStarts, aEnds);
    else
        m_pAttrOutput->WriteBookmarks_Impl(aStarts, aEnds);
}

void DocxExport::AppendAnnotationMarks( const SwWW8AttrIter& rAttrs, sal_Int32 nCurrentPos, sal_Int32 nLen )
{
    std::vector< SwMarkName > aStarts;
    std::vector< SwMarkName > aEnds;

    IMarkVector aMarks;
    if (GetAnnotationMarks(rAttrs, nCurrentPos, nCurrentPos + nLen, aMarks))
    {
        for ( MarkBase* pMark : aMarks )
        {
            const sal_Int32 nStart = pMark->GetMarkStart().GetContentIndex();
            const sal_Int32 nEnd = pMark->GetMarkEnd().GetContentIndex();

            if (nStart == nCurrentPos && rAttrs.GetNode() == pMark->GetMarkStart().GetNode())
                aStarts.push_back( pMark->GetName() );

            if (nEnd == nCurrentPos && rAttrs.GetNode() == pMark->GetMarkEnd().GetNode())
                aEnds.push_back( pMark->GetName() );
        }
    }

    m_pAttrOutput->WriteAnnotationMarks_Impl( aStarts, aEnds );
}

void DocxExport::ExportGrfBullet(const SwTextNode&)
{
    // Just collect the bullets for now, numbering.xml is not yet started.
    CollectGrfsOfBullets();
}

OString DocxExport::AddRelation( const OUString& rType, std::u16string_view rTarget )
{
    OUString sId = m_rFilter.addRelation( m_pDocumentFS->getOutputStream(),
           rType, rTarget, true );

    return sId.toUtf8();
}

bool DocxExport::DisallowInheritingOutlineNumbering( const SwFormat& rFormat )
{
    bool bRet( false );

    if (SfxItemState::SET != rFormat.GetItemState(RES_PARATR_NUMRULE, false))
    {
        if (const SwFormat *pParent = rFormat.DerivedFrom())
        {
            if (static_cast<const SwTextFormatColl*>(pParent)->IsAssignedToListLevelOfOutlineStyle())
            {
                ::sax_fastparser::FSHelperPtr pSerializer = m_pAttrOutput->GetSerializer( );
                // Level 9 disables the outline
                pSerializer->singleElementNS(XML_w, XML_outlineLvl, FSNS(XML_w, XML_val), "9");

                bRet = true;
            }
        }
    }

    return bRet;
}

void DocxExport::WriteHeadersFooters( sal_uInt8 nHeadFootFlags,
        const SwFrameFormat& rFormat, const SwFrameFormat& rLeftHeaderFormat, const SwFrameFormat& rLeftFooterFormat, const SwFrameFormat& rFirstPageFormat,
        sal_uInt8 nBreakCode, bool bEvenAndOddHeaders )
{
    m_nHeadersFootersInSection = 1;

    // document setting indicating the requirement of EVEN and ODD for both headers and footers
    if ( nHeadFootFlags & ( nsHdFtFlags::WW8_FOOTER_EVEN | nsHdFtFlags::WW8_HEADER_EVEN ) && bEvenAndOddHeaders )
        m_aSettings.evenAndOddHeaders = true;

    // Turn ON flag for 'Writing Headers \ Footers'
    m_pAttrOutput->SetWritingHeaderFooter( true );

    const bool bPrevSectionHadHeader = m_bHasHdr;
    const bool bPrevSectionHadFooter = m_bHasFtr;
    m_bHasHdr = m_bHasFtr = false;

    // headers
    if ( nHeadFootFlags & nsHdFtFlags::WW8_HEADER_EVEN )
        WriteHeaderFooter( &rLeftHeaderFormat, true, "even" );
    else if ( m_aSettings.evenAndOddHeaders )
    {
        if ( nHeadFootFlags & nsHdFtFlags::WW8_HEADER_ODD )
            WriteHeaderFooter( &rFormat, true, "even" );
        else if (bPrevSectionHadHeader && nBreakCode == 2)
            WriteHeaderFooter( nullptr, true, "even" );
    }

    if ( nHeadFootFlags & nsHdFtFlags::WW8_HEADER_ODD )
        WriteHeaderFooter( &rFormat, true, "default" );
    else if (bPrevSectionHadHeader && nBreakCode == 2) // 2: nextPage
        WriteHeaderFooter(nullptr, true, "default");

    if ( nHeadFootFlags & nsHdFtFlags::WW8_HEADER_FIRST )
        WriteHeaderFooter( &rFirstPageFormat, true, "first" );
    else if (bPrevSectionHadHeader && nBreakCode == 2)
        WriteHeaderFooter(nullptr, true, "first");

    // footers
    if ( nHeadFootFlags & nsHdFtFlags::WW8_FOOTER_EVEN )
        WriteHeaderFooter( &rLeftFooterFormat, false, "even" );
    else if ( m_aSettings.evenAndOddHeaders )
    {
        if ( nHeadFootFlags & nsHdFtFlags::WW8_FOOTER_ODD )
           WriteHeaderFooter( &rFormat, false, "even" );
        else if (bPrevSectionHadFooter && nBreakCode == 2)
            WriteHeaderFooter( nullptr, false, "even");
    }

    if ( nHeadFootFlags & nsHdFtFlags::WW8_FOOTER_ODD )
        WriteHeaderFooter( &rFormat, false, "default" );
    else if (bPrevSectionHadFooter && nBreakCode == 2)
        WriteHeaderFooter(nullptr, false, "default");

    if ( nHeadFootFlags & nsHdFtFlags::WW8_FOOTER_FIRST )
        WriteHeaderFooter( &rFirstPageFormat, false, "first" );
    else if (bPrevSectionHadFooter && nBreakCode == 2)
        WriteHeaderFooter(nullptr, false, "first");

    // Turn OFF flag for 'Writing Headers \ Footers'
    m_pAttrOutput->SetWritingHeaderFooter( false );
}

void DocxExport::OutputField( const SwField* pField, ww::eField eFieldType, const OUString& rFieldCmd, FieldFlags nMode )
{
    m_pAttrOutput->WriteField_Impl( pField, eFieldType, rFieldCmd, nMode );
}

void DocxExport::WriteFormData( const ::sw::mark::Fieldmark& rFieldmark )
{
    m_pAttrOutput->WriteFormData_Impl( rFieldmark );
}

void DocxExport::WriteHyperlinkData( const ::sw::mark::Fieldmark& /*rFieldmark*/ )
{
    SAL_INFO("sw.ww8", "TODO DocxExport::WriteHyperlinkData().");
}

void DocxExport::DoComboBox(const OUString& rName,
                             const OUString& rHelp,
                             const OUString& rToolTip,
                             const OUString& rSelected,
                             const cpo::uno::Sequence<OUString>& rListItems)
{
    m_pDocumentFS->startElementNS(XML_w, XML_ffData);

    m_pDocumentFS->singleElementNS(XML_w, XML_name, FSNS(XML_w, XML_val), rName);

    m_pDocumentFS->singleElementNS(XML_w, XML_enabled);

    if ( !rHelp.isEmpty() )
        m_pDocumentFS->singleElementNS(XML_w, XML_helpText, FSNS(XML_w, XML_val), rHelp);

    if ( !rToolTip.isEmpty() )
        m_pDocumentFS->singleElementNS(XML_w, XML_statusText, FSNS(XML_w, XML_val), rToolTip);

    m_pDocumentFS->startElementNS(XML_w, XML_ddList);

    // Output the 0-based index of the selected value
    sal_Int32 nId = comphelper::findValue(rListItems, rSelected);
    if (nId == -1)
        nId = 0;

    m_pDocumentFS->singleElementNS(XML_w, XML_result, FSNS(XML_w, XML_val), OString::number(nId));

    // unfortunately Word 2013 refuses to load DOCX with more than 25 listEntry
    SAL_WARN_IF(25 < rListItems.getLength(), "sw.ww8", "DocxExport::DoComboBox data loss with more than 25 entries");
    auto const nSize(std::min(sal_Int32(25), rListItems.getLength()));
    for (auto i = 0; i < nSize; ++i)
    {
        m_pDocumentFS->singleElementNS(XML_w, XML_listEntry, FSNS(XML_w, XML_val), rListItems[i]);
    }

    m_pDocumentFS->endElementNS( XML_w, XML_ddList );

    m_pDocumentFS->endElementNS( XML_w, XML_ffData );
}

void DocxExport::DoFormText(const SwInputField* pField)
{
    assert(pField);
    const OUString sStr = FieldString(ww::eFILLIN) + "\"" + pField->GetPar2() + "\"";
    OutputField(pField, ww::eFILLIN, sStr);
}

OString DocxExport::OutputChart( uno::Reference< frame::XModel > const & xModel, sal_Int32 nCount, ::sax_fastparser::FSHelperPtr const & m_pSerializer )
{
    OUString aFileName = "charts/chart" + OUString::number(nCount) + ".xml";
    OUString sId = m_rFilter.addRelation( m_pSerializer->getOutputStream(),
                    oox::getRelationship(Relationship::CHART),
                    aFileName );
    aFileName = "word/charts/chart" + OUString::number(nCount) + ".xml";
    ::sax_fastparser::FSHelperPtr pChartFS =
        m_rFilter.openFragmentStreamWithSerializer( aFileName,
            u"application/vnd.openxmlformats-officedocument.drawingml.chart+xml"_ustr );

#if !ENABLE_WASM_STRIP_CHART
    // WASM_CHART change
    // TODO: With Chart extracted this cannot really happen since
    // no Chart could've been added at all
    oox::drawingml::ChartExport aChartExport(XML_w, pChartFS, xModel, &m_rFilter, oox::drawingml::DOCUMENT_DOCX);
    cpo::uno::Reference<css::util::XModifiable> xModifiable(xModel, cpo::uno::UNO_QUERY);
    const bool bOldModified = xModifiable && xModifiable->isModified();

    // Currently, content in ../embeddings is simply grab-bagged as OOEmbeddings
    // and must only be referred to once or else MS Word considers the document corrupt,
    // so if a chart is duplicated (common in headers/footers) then only exportExternalData once.
    for (const auto& xExport : m_aExportedCharts)
    {
        if (xExport != xModel)
            continue;

        aChartExport.mbLinkToExternalData = false;
        break;
    }

    // verify that the to-be-embedded-file being linked to is available and valid.
    if (aChartExport.mbLinkToExternalData)
    {
        // missing or zero-sized embedded files are reported as corrupt by MS Word
        aChartExport.mbLinkToExternalData = false; // assume something wrong until proven valid
        const OUString sExternalDataPath = aChartExport.GetExternalDataPath();
        if (!sExternalDataPath.isEmpty())
        {
            for (const auto& rEmbedding : lcl_getEmbeddingsList(m_xTextDoc))
            {
                if (rEmbedding.Name == sExternalDataPath)
                {
                    uno::Reference<io::XInputStream> embeddingsStream;
                    rEmbedding.Value >>= embeddingsStream;
                    if (embeddingsStream)
                    {
                        uno::Reference<io::XSeekable> xSeekable(embeddingsStream, uno::UNO_QUERY);
                        if (xSeekable && xSeekable->getLength())
                        {
                            aChartExport.mbLinkToExternalData = true;
                            break;
                        }
                    }
                }
            }
        }
    }

    aChartExport.ExportContent();
    m_aExportedCharts.push_back(xModel);
    if (!bOldModified && xModifiable && xModifiable->isModified())
        // tdf#134973: the model could get modified: e.g., calling XChartDocument::getSubTitle(),
        // which creates the object if absent, and sets the modified state.
        xModifiable->setModified(bOldModified);
#else
    (void)xModel;
#endif
    pChartFS->endDocument();
    return OUStringToOString( sId, RTL_TEXTENCODING_UTF8 );
}

OString DocxExport::WriteOLEObject(SwOLEObj& rObject, OUString & io_rProgID)
{
    // If the OLE was already exported, reuse the relationship ID for the same file,
    // or create a new relationship ID pointing to the existing OLE for new files.
    const OUString& sPersistName = rObject.GetCurrentPersistName();
    auto it = m_aOLECache.find(sPersistName);
    if (it != m_aOLECache.end())
    {
        OLECacheEntry& rEntry = it->second;
        if (rEntry.xOutputStream == GetFS()->getOutputStream())
            return OUStringToOString(rEntry.sRelId, RTL_TEXTENCODING_UTF8);

        // Create new relID and update the cache
        OUString const sId = m_rFilter.addRelation(GetFS()->getOutputStream(), rEntry.sRelationType,
                                                   rEntry.sFileName);
        rEntry.sRelId = sId;
        rEntry.xOutputStream = GetFS()->getOutputStream();
        return OUStringToOString(sId, RTL_TEXTENCODING_UTF8);
    }

    uno::Reference <embed::XEmbeddedObject> xObj( rObject.GetOleRef() );
    uno::Reference<cpo::uno::XComponentContext> const xContext(
        GetFilter().getComponentContext());

    OUString sMediaType;
    OUString sRelationType;
    OUString sSuffix;
    const char * pProgID(nullptr);

    uno::Reference<io::XInputStream> const xInStream =
        oox::GetOLEObjectStream(xObj, io_rProgID,
            sMediaType, sRelationType, sSuffix, pProgID);

    if (!xInStream.is())
    {
        return OString();
    }

    assert(!sMediaType.isEmpty());
    assert(!sRelationType.isEmpty());
    assert(!sSuffix.isEmpty());
    OUString sFileName = "embeddings/oleObject" + OUString::number( ++m_nOLEObjects ) + "." + sSuffix;
    uno::Reference<io::XOutputStream> const xOutStream =
        GetFilter().openFragmentStream("word/" + sFileName, sMediaType);
    assert(xOutStream.is()); // no reason why that could fail

    try
    {
        comphelper::OStorageHelper::CopyInputToOutput(xInStream, xOutStream);
    }
    catch (cpo::uno::Exception const&)
    {
        TOOLS_WARN_EXCEPTION("sw.ww8", "DocxExport::WriteOLEObject");
        return OString();
    }

    OUString const sId = m_rFilter.addRelation( GetFS()->getOutputStream(),
                sRelationType, sFileName );
    if (pProgID)
    {
        io_rProgID = OUString::createFromAscii(pProgID);
    }

    m_aOLECache[sPersistName]
        = OLECacheEntry{ sFileName, sRelationType, sId, GetFS()->getOutputStream() };

    return OUStringToOString( sId, RTL_TEXTENCODING_UTF8 );
}

std::pair<OString, OString> DocxExport::WriteActiveXObject(const uno::Reference<drawing::XShape>& rxShape,
                                                           const uno::Reference<awt::XControlModel>& rxControlModel)
{
    ++m_nActiveXControls;

    // Write out ActiveX binary
    const OUString sBinaryFileName = "word/activeX/activeX" + OUString::number(m_nActiveXControls) + ".bin";

    OString sGUID;
    OString sName;
    uno::Reference<io::XStream> xOutStorage(m_rFilter.openFragmentStream(sBinaryFileName, u"application/vnd.ms-office.activeX"_ustr), uno::UNO_QUERY);
    if(xOutStorage.is())
    {
        oox::ole::OleStorage aOleStorage(m_rFilter.getComponentContext(), xOutStorage, false);
        uno::Reference<io::XOutputStream> xOutputStream(aOleStorage.openOutputStream(u"contents"_ustr), uno::UNO_SET_THROW);
        SwDocShell* pShell = m_rDoc.GetDocShell();
        uno::Reference< css::frame::XModel > xModel( pShell ? pShell->GetModel() : nullptr );
        oox::ole::OleFormCtrlExportHelper exportHelper(comphelper::getProcessComponentContext(), xModel, rxControlModel);
        if ( !exportHelper.isValid() )
            return std::make_pair<OString, OString>(OString(), OString());
        sGUID = OUStringToOString(exportHelper.getGUID(), RTL_TEXTENCODING_UTF8);
        sName = OUStringToOString(exportHelper.getName(), RTL_TEXTENCODING_UTF8);
        exportHelper.exportControl(xOutputStream, rxShape->getSize(), true);
        aOleStorage.commit();
    }

    // Write out ActiveX fragment
    const OUString sXMLFileName = "word/activeX/activeX" + OUString::number( m_nActiveXControls ) + ".xml";
    ::sax_fastparser::FSHelperPtr pActiveXFS = m_rFilter.openFragmentStreamWithSerializer(sXMLFileName, u"application/vnd.ms-office.activeX+xml"_ustr );

    const OUString sBinaryId = m_rFilter.addRelation( pActiveXFS->getOutputStream(),
                                                       oox::getRelationship(Relationship::ACTIVEXCONTROLBINARY),
                                                       sBinaryFileName.subView(sBinaryFileName.lastIndexOf("/") + 1) );

    pActiveXFS->singleElementNS(XML_ax, XML_ocx,
                                FSNS(XML_xmlns, XML_ax), m_rFilter.getNamespaceURL(OOX_NS(ax)),
                                FSNS(XML_xmlns, XML_r), m_rFilter.getNamespaceURL(OOX_NS(officeRel)),
                                FSNS(XML_ax, XML_classid), "{" + sGUID + "}",
                                FSNS(XML_ax, XML_persistence), "persistStorage",
                                FSNS(XML_r, XML_id), sBinaryId);

    OString sXMLId = OUStringToOString(m_rFilter.addRelation(m_pDocumentFS->getOutputStream(),
                                                              oox::getRelationship(Relationship::CONTROL),
                                                              sXMLFileName.subView(sBinaryFileName.indexOf("/") + 1)),
                                       RTL_TEXTENCODING_UTF8);

    pActiveXFS->endDocument();

    return std::pair<OString, OString>(sXMLId, sName);
}

void DocxExport::OutputDML(uno::Reference<drawing::XShape> const & xShape)
{
    uno::Reference<lang::XServiceInfo> xServiceInfo(xShape, uno::UNO_QUERY_THROW);
    sal_Int32 nNamespace = XML_wps;
    if (xServiceInfo->supportsService(u"com.sun.star.drawing.GroupShape"_ustr))
        nNamespace = XML_wpg;
    else if (xServiceInfo->supportsService(u"com.sun.star.drawing.GraphicObjectShape"_ustr))
        nNamespace = XML_pic;
    oox::drawingml::ShapeExport aExport(nNamespace, m_pAttrOutput->GetSerializer(), nullptr, &m_rFilter, oox::drawingml::DOCUMENT_DOCX, m_pAttrOutput.get());
    aExport.WriteShape(xShape);
}

void DocxExport::CollectFloatingTables()
{
    if (!m_rDoc.GetSpzFrameFormats())
    {
        return;
    }

    sw::FrameFormats<sw::SpzFrameFormat*>& rSpzFormats = *m_rDoc.GetSpzFrameFormats();
    for (sw::SpzFrameFormat* pFormat : rSpzFormats)
    {
        const SwFormatFlySplit& rFlySplit = pFormat->GetFlySplit();
        if (!rFlySplit.GetValue())
        {
            continue;
        }

        const SwFormatAnchor& rAnchor = pFormat->GetAnchor();
        const SwPosition* pContentAnchor = rAnchor.GetContentAnchor();
        if (!pContentAnchor)
        {
            continue;
        }

        SwNode& rNode = pContentAnchor->GetNode();
        SwTextNode* pTextNode = rNode.GetTextNode();
        if (!pTextNode)
        {
            continue;
        }

        if (!pTextNode->HasSwAttrSet())
        {
            continue;
        }

        const SwAttrSet& rAttrSet = pTextNode->GetSwAttrSet();
        const SvxLineSpacingItem& rLineSpacing = rAttrSet.GetLineSpacing();
        if (rLineSpacing.GetLineSpaceRule() != SvxLineSpaceRule::Fix)
        {
            continue;
        }

        if (rLineSpacing.GetLineHeight() != 0)
        {
            continue;
        }

        // This is text node which is effectively invisible in Writer and has a floating table
        // anchored to it; omit such nodes from the DOCX output.
        m_aDummyFloatingTableAnchors.insert(&pContentAnchor->GetNode());
    }
}

ErrCode DocxExport::ExportDocument_Impl()
{
    // Set the 'Reviewing' flags in the settings structure
    m_aSettings.revisionView = m_bOrigShowChanges;
    m_aSettings.trackRevisions = bool( RedlineFlags::On & m_nOrigRedlineFlags );

    InitStyles();

    // init sections
    m_pSections.reset(new MSWordSections( *this ));

    auto& rGraphicExportCache = oox::drawingml::GraphicExportCache::get();

    // Make sure images are counted from one, even when exporting multiple documents.
    rGraphicExportCache.push();

    CollectFloatingTables();

    WriteMainText();

    WriteFootnotesEndnotes();

    WritePostitFields();

    WriteNumbering();

    WriteFonts();

    WriteSettings();

    WriteTheme();

    WriteGlossary();

    WriteCustomXml();

    WriteWebSettings();

    WriteEmbeddings();

    if (m_bDocm)
        WriteVBA();

    m_aLinkedTextboxesHelper.clear();   //final cleanup
    m_pStyles.reset();
    m_pSections.reset();

    rGraphicExportCache.pop();

    return ERRCODE_NONE;
}

void DocxExport::AppendSection( const SwPageDesc *pPageDesc, const SwSectionFormat* pFormat, sal_uLong nLnNum )
{
    AttrOutput().SectionBreak( msword::PageBreak, false, m_pSections->CurrentSectionInfo() );
    m_pSections->AppendSection( pPageDesc, pFormat, nLnNum, m_pAttrOutput->IsFirstParagraph() );
}

void DocxExport::OutputEndNode( const SwEndNode& rEndNode )
{
    MSWordExportBase::OutputEndNode( rEndNode );

    if ( TXT_MAINTEXT == m_nTextTyp && rEndNode.StartOfSectionNode()->IsSectionNode() )
    {
        // this originally comes from WW8Export::WriteText(), and looks like it
        // could have some code common with SectionNode()...

        const SwSection& rSect = rEndNode.StartOfSectionNode()->GetSectionNode()->GetSection();
        if ( m_bStartTOX && SectionType::ToxContent == rSect.GetType() )
            m_bStartTOX = false;

        SwNodeIndex aIdx( rEndNode, 1 );
        const SwNode& rNd = aIdx.GetNode();
        if ( rNd.IsEndNode() && rNd.StartOfSectionNode()->IsSectionNode() )
            return;

        bool isInTable = IsInTable();
        if ( !rNd.IsSectionNode() && isInTable ) // No sections in table
        {
            const SwSectionFormat* pParentFormat = rSect.GetFormat()->GetParent();
            if( !pParentFormat )
                pParentFormat = reinterpret_cast<SwSectionFormat*>(sal_IntPtr(-1));

            sal_uLong nRstLnNum;
            if( rNd.IsContentNode() )
                nRstLnNum = rNd.GetContentNode()->GetSwAttrSet().GetLineNumber().GetStartValue();
            else
                nRstLnNum = 0;

            AppendSection( m_pCurrentPageDesc, pParentFormat, nRstLnNum );
        }
        else
        {
            AttrOutput().SectionBreaks( rEndNode );
        }
    }
    else if (TXT_MAINTEXT == m_nTextTyp && rEndNode.StartOfSectionNode()->IsTableNode())
        // End node of a table: see if a section break should be written after the table.
        AttrOutput().SectionBreaks(rEndNode);
}

void DocxExport::OutputGrfNode( const SwGrfNode& )
{
    SAL_INFO("sw.ww8", "TODO DocxExport::OutputGrfNode( const SwGrfNode& )" );
}

void DocxExport::OutputOLENode( const SwOLENode& )
{
    SAL_INFO("sw.ww8", "TODO DocxExport::OutputOLENode( const SwOLENode& )" );
}

void DocxExport::OutputLinkedOLE( const OUString& )
{
    // Nothing to implement here: WW8 only
}

sal_uInt64 DocxExport::ReplaceCr( sal_uInt8 )
{
    // Completely unused for Docx export... only here for code sharing
    // purpose with binary export
    return 0;
}

void DocxExport::PrepareNewPageDesc( const SfxItemSet* pSet,
        const SwNode& rNd, const SwFormatPageDesc* pNewPgDescFormat,
        const SwPageDesc* pNewPgDesc, bool bExtraPageBreak )
{
    // tell the attribute output that we are ready to write the section
    // break [has to be output inside paragraph properties]
    AttrOutput().SectionBreak( msword::PageBreak, false, m_pSections->CurrentSectionInfo(), bExtraPageBreak );

    const SwSectionFormat* pFormat = GetSectionFormat( rNd );
    const sal_uLong nLnNm = GetSectionLineNo( pSet, rNd );

    OSL_ENSURE( pNewPgDescFormat || pNewPgDesc, "Neither page desc format nor page desc provided." );

    if ( pNewPgDescFormat )
    {
        m_pSections->AppendSection( *pNewPgDescFormat, rNd, pFormat, nLnNm );
    }
    else if ( pNewPgDesc )
    {
        m_pSections->AppendSection( SwFormatPageDesc(pNewPgDesc), rNd, pFormat, nLnNm );
    }

}

void DocxExport::ClearFlyAttrList()
{
    SdrExporter().getFlyAttrList().clear();
}

void DocxExport::InitStyles()
{
    m_pStyles.reset(new MSWordStyles( *this, /*bListStyles =*/ true ));

    // setup word/styles.xml and the relations + content type
    m_rFilter.addRelation( m_pDocumentFS->getOutputStream(),
            oox::getRelationship(Relationship::STYLES),
            u"styles.xml" );

    ::sax_fastparser::FSHelperPtr pStylesFS =
        m_rFilter.openFragmentStreamWithSerializer( u"word/styles.xml"_ustr,
            u"application/vnd.openxmlformats-officedocument.wordprocessingml.styles+xml"_ustr );

    // switch the serializer to redirect the output to word/styles.xml
    m_pAttrOutput->SetSerializer( pStylesFS );

    // do the work
    m_pStyles->OutputStylesTable();

    // switch the serializer back
    m_pAttrOutput->SetSerializer( m_pDocumentFS );

    pStylesFS->endDocument();
}

void DocxExport::WriteFootnotesEndnotes()
{
    if ( m_pAttrOutput->HasFootnotes() )
    {
        // setup word/styles.xml and the relations + content type
        m_rFilter.addRelation( m_pDocumentFS->getOutputStream(),
                oox::getRelationship(Relationship::FOOTNOTES),
                u"footnotes.xml" );

        ::sax_fastparser::FSHelperPtr pFootnotesFS =
            m_rFilter.openFragmentStreamWithSerializer( u"word/footnotes.xml"_ustr,
                    u"application/vnd.openxmlformats-officedocument.wordprocessingml.footnotes+xml"_ustr );

        // switch the serializer to redirect the output to word/footnotes.xml
        m_pAttrOutput->SetSerializer( pFootnotesFS );
        // tdf#99227
        m_pSdrExport->setSerializer( pFootnotesFS );
        // tdf#107969
        m_pVMLExport->SetFS(pFootnotesFS);

        // do the work
        m_pAttrOutput->FootnotesEndnotes( true );

        // switch the serializer back
        m_pVMLExport->SetFS(m_pDocumentFS);
        m_pSdrExport->setSerializer( m_pDocumentFS );
        m_pAttrOutput->SetSerializer( m_pDocumentFS );

        pFootnotesFS->endDocument();
    }

    if ( !m_pAttrOutput->HasEndnotes() )
        return;

    // setup word/styles.xml and the relations + content type
    m_rFilter.addRelation( m_pDocumentFS->getOutputStream(),
            oox::getRelationship(Relationship::ENDNOTES),
            u"endnotes.xml" );

    ::sax_fastparser::FSHelperPtr pEndnotesFS =
        m_rFilter.openFragmentStreamWithSerializer( u"word/endnotes.xml"_ustr,
                u"application/vnd.openxmlformats-officedocument.wordprocessingml.endnotes+xml"_ustr );

    // switch the serializer to redirect the output to word/endnotes.xml
    m_pAttrOutput->SetSerializer( pEndnotesFS );
    // tdf#99227
    m_pSdrExport->setSerializer( pEndnotesFS );
    // tdf#107969
    m_pVMLExport->SetFS(pEndnotesFS);

    // do the work
    m_pAttrOutput->FootnotesEndnotes( false );

    // switch the serializer back
    m_pVMLExport->SetFS(m_pDocumentFS);
    m_pSdrExport->setSerializer( m_pDocumentFS );
    m_pAttrOutput->SetSerializer( m_pDocumentFS );

    pEndnotesFS->endDocument();
}

void DocxExport::WritePostitFields()
{
    if ( !m_pAttrOutput->HasPostitFields() )
        return;

    m_rFilter.addRelation( m_pDocumentFS->getOutputStream(),
            oox::getRelationship(Relationship::COMMENTS),
            u"comments.xml" );

    ::sax_fastparser::FSHelperPtr pPostitFS =
        m_rFilter.openFragmentStreamWithSerializer( u"word/comments.xml"_ustr,
                u"application/vnd.openxmlformats-officedocument.wordprocessingml.comments+xml"_ustr );

    pPostitFS->startElementNS( XML_w, XML_comments, MainXmlNamespaces());
    m_pAttrOutput->SetSerializer( pPostitFS );
    const auto eHasProperties = m_pAttrOutput->WritePostitFields();
    m_pAttrOutput->SetSerializer( m_pDocumentFS );
    pPostitFS->endElementNS( XML_w, XML_comments );
    pPostitFS->endDocument();

    if (eHasProperties == DocxAttributeOutput::hasProperties::yes)
    {
        m_rFilter.addRelation(m_pDocumentFS->getOutputStream(),
                              oox::getRelationship(Relationship::COMMENTSEXTENDED),
                              u"commentsExtended.xml");

        pPostitFS = m_rFilter.openFragmentStreamWithSerializer(
            u"word/commentsExtended.xml"_ustr,
            u"application/vnd.openxmlformats-officedocument.wordprocessingml.commentsExtended+xml"_ustr);

        pPostitFS->startElementNS(XML_w15, XML_commentsEx, // Add namespaces manually now
                                  FSNS(XML_xmlns, XML_mc), m_rFilter.getNamespaceURL(OOX_NS(mce)),
                                  FSNS(XML_xmlns, XML_w15), m_rFilter.getNamespaceURL(OOX_NS(w15)),
                                  FSNS(XML_mc, XML_Ignorable), "w15");
        m_pAttrOutput->SetSerializer(pPostitFS);
        m_pAttrOutput->WritePostItFieldsResolved();
        m_pAttrOutput->SetSerializer(m_pDocumentFS);
        pPostitFS->endElementNS(XML_w15, XML_commentsEx);
        pPostitFS->endDocument();
    }

    // The moment each comment was written goes in its own part, tied to the comment by a durable
    // id that a second part maps to the comment's paragraph id. The w:date in comments.xml is the
    // author's wall clock, which cannot say which moment it was. A comment has a moment whether or
    // not it is resolved or a reply, so this does not depend on the part above.
    if (!m_pAttrOutput->HasPostitFieldsWithDateUTC())
        return;

    m_rFilter.addRelation(m_pDocumentFS->getOutputStream(),
                          oox::getRelationship(Relationship::COMMENTSIDS),
                          u"commentsIds.xml");

    pPostitFS = m_rFilter.openFragmentStreamWithSerializer(
        u"word/commentsIds.xml"_ustr,
        u"application/vnd.openxmlformats-officedocument.wordprocessingml.commentsIds+xml"_ustr);

    pPostitFS->startElementNS(XML_w16cid, XML_commentsIds,
                              FSNS(XML_xmlns, XML_mc), m_rFilter.getNamespaceURL(OOX_NS(mce)),
                              FSNS(XML_xmlns, XML_w16cid), m_rFilter.getNamespaceURL(OOX_NS(w16cid)),
                              FSNS(XML_mc, XML_Ignorable), "w16cid");
    m_pAttrOutput->SetSerializer(pPostitFS);
    m_pAttrOutput->WritePostItFieldsIds();
    m_pAttrOutput->SetSerializer(m_pDocumentFS);
    pPostitFS->endElementNS(XML_w16cid, XML_commentsIds);
    pPostitFS->endDocument();

    m_rFilter.addRelation(m_pDocumentFS->getOutputStream(),
                          oox::getRelationship(Relationship::COMMENTSEXTENSIBLE),
                          u"commentsExtensible.xml");

    pPostitFS = m_rFilter.openFragmentStreamWithSerializer(
        u"word/commentsExtensible.xml"_ustr,
        u"application/vnd.openxmlformats-officedocument.wordprocessingml.commentsExtensible+xml"_ustr);

    pPostitFS->startElementNS(XML_w16cex, XML_commentsExtensible,
                              FSNS(XML_xmlns, XML_mc), m_rFilter.getNamespaceURL(OOX_NS(mce)),
                              FSNS(XML_xmlns, XML_w16cex), m_rFilter.getNamespaceURL(OOX_NS(w16cex)),
                              FSNS(XML_mc, XML_Ignorable), "w16cex");
    m_pAttrOutput->SetSerializer(pPostitFS);
    m_pAttrOutput->WritePostItFieldsExtensible();
    m_pAttrOutput->SetSerializer(m_pDocumentFS);
    pPostitFS->endElementNS(XML_w16cex, XML_commentsExtensible);
    pPostitFS->endDocument();
}

void DocxExport::WriteNumbering()
{
    if ( !m_pUsedNumTable )
        return; // no numbering is used

    m_rFilter.addRelation( m_pDocumentFS->getOutputStream(),
        oox::getRelationship(Relationship::NUMBERING),
        u"numbering.xml" );

    ::sax_fastparser::FSHelperPtr pNumberingFS = m_rFilter.openFragmentStreamWithSerializer( u"word/numbering.xml"_ustr,
        u"application/vnd.openxmlformats-officedocument.wordprocessingml.numbering+xml"_ustr );

    // switch the serializer to redirect the output to word/numbering.xml
    m_pAttrOutput->SetSerializer( pNumberingFS );
    m_pDrawingML->SetFS( pNumberingFS );

    pNumberingFS->startElementNS( XML_w, XML_numbering,
            FSNS( XML_xmlns, XML_w ), m_rFilter.getNamespaceURL(OOX_NS(doc)),
            FSNS( XML_xmlns, XML_o ), m_rFilter.getNamespaceURL(OOX_NS(vmlOffice)),
            FSNS( XML_xmlns, XML_r ), m_rFilter.getNamespaceURL(OOX_NS(officeRel)),
            FSNS( XML_xmlns, XML_v ), m_rFilter.getNamespaceURL(OOX_NS(vml)),
            FSNS( XML_xmlns, XML_mc ), m_rFilter.getNamespaceURL(OOX_NS(mce)),
            FSNS( XML_xmlns, XML_w14 ), m_rFilter.getNamespaceURL(OOX_NS(w14)),
            FSNS( XML_mc, XML_Ignorable ), "w14" );

    BulletDefinitions();

    AbstractNumberingDefinitions();

    NumberingDefinitions();

    pNumberingFS->endElementNS( XML_w, XML_numbering );

    // switch the serializer back
    m_pDrawingML->SetFS( m_pDocumentFS );
    m_pAttrOutput->SetSerializer( m_pDocumentFS );

    pNumberingFS->endDocument();
}

void DocxExport::WriteHeaderFooter( const SwFormat* pFormat, bool bHeader, const char* pType )
{
    // setup the xml stream
    OUString aRelId;
    ::sax_fastparser::FSHelperPtr pFS;
    if ( bHeader )
    {
        OUString aName( "header" + OUString::number( ++m_nHeaders ) + ".xml" );

        aRelId = m_rFilter.addRelation( m_pDocumentFS->getOutputStream(),
                oox::getRelationship(Relationship::HEADER),
                aName );

        pFS = m_rFilter.openFragmentStreamWithSerializer( "word/" + aName,
                    u"application/vnd.openxmlformats-officedocument.wordprocessingml.header+xml"_ustr );

        pFS->startElementNS( XML_w, XML_hdr, MainXmlNamespaces());
    }
    else
    {
        OUString aName( "footer" + OUString::number( ++m_nFooters ) + ".xml" );

        aRelId = m_rFilter.addRelation( m_pDocumentFS->getOutputStream(),
                oox::getRelationship(Relationship::FOOTER),
                aName );

        pFS = m_rFilter.openFragmentStreamWithSerializer( "word/" + aName,
                    u"application/vnd.openxmlformats-officedocument.wordprocessingml.footer+xml"_ustr );

        pFS->startElementNS( XML_w, XML_ftr, MainXmlNamespaces());
    }

    // switch the serializer to redirect the output to word/styles.xml
    m_pAttrOutput->SetSerializer( pFS );
    m_pVMLExport->SetFS( pFS );
    m_pSdrExport->setSerializer(pFS);
    SetFS( pFS );
    {
        DocxTableExportContext aTableExportContext(*m_pAttrOutput);
        // do the work
        if (pFormat == nullptr)
            AttrOutput().EmptyParagraph();
        else
            WriteHeaderFooterText(*pFormat, bHeader);
        m_pAttrOutput->EndParaSdtBlock();
    }

    // switch the serializer back
    m_pAttrOutput->SetSerializer( m_pDocumentFS );
    m_pVMLExport->SetFS( m_pDocumentFS );
    m_pSdrExport->setSerializer(m_pDocumentFS);
    SetFS( m_pDocumentFS );

    // close the tag
    sal_Int32 nReference;
    if ( bHeader )
    {
        pFS->endElementNS( XML_w, XML_hdr );
        nReference = XML_headerReference;
    }
    else
    {
        pFS->endElementNS( XML_w, XML_ftr );
        nReference = XML_footerReference;
    }

    // and write the reference
    m_pDocumentFS->singleElementNS( XML_w, nReference,
            FSNS( XML_w, XML_type ), pType,
            FSNS( XML_r, XML_id ), aRelId );

    pFS->endDocument();
}

void DocxExport::WriteFonts()
{
    m_rFilter.addRelation( m_pDocumentFS->getOutputStream(),
            oox::getRelationship(Relationship::FONTTABLE),
            u"fontTable.xml" );

    ::sax_fastparser::FSHelperPtr pFS = m_rFilter.openFragmentStreamWithSerializer(
            u"word/fontTable.xml"_ustr,
            u"application/vnd.openxmlformats-officedocument.wordprocessingml.fontTable+xml"_ustr );

    pFS->startElementNS( XML_w, XML_fonts,
            FSNS( XML_xmlns, XML_w ), m_rFilter.getNamespaceURL(OOX_NS(doc)),
            FSNS( XML_xmlns, XML_r ), m_rFilter.getNamespaceURL(OOX_NS(officeRel)) );

    // switch the serializer to redirect the output to word/styles.xml
    m_pAttrOutput->SetSerializer( pFS );

    // do the work
    m_aFontHelper.WriteFontTable( *m_pAttrOutput );

    // switch the serializer back
    m_pAttrOutput->SetSerializer( m_pDocumentFS );

    pFS->endElementNS( XML_w, XML_fonts );

    pFS->endDocument();
}

void DocxExport::WriteProperties( )
{
    // Write the core properties
    SwDocShell* pDocShell( m_rDoc.GetDocShell( ) );
    uno::Reference<document::XDocumentProperties> xDocProps;
    bool bSecurityOptOpenReadOnly = false;
    if ( pDocShell )
    {
        uno::Reference<document::XDocumentPropertiesSupplier> xDPS(
               pDocShell->GetModel( ), uno::UNO_QUERY );
        xDocProps = xDPS->getDocumentProperties();
        bSecurityOptOpenReadOnly = pDocShell->IsSecurityOptOpenReadOnly();
    }

    m_rFilter.exportDocumentProperties( xDocProps, bSecurityOptOpenReadOnly );
}

void DocxExport::WriteDocVars(const sax_fastparser::FSHelperPtr& pFS)
{
    SwDocShell* pDocShell = m_rDoc.GetDocShell();
    if (!pDocShell)
    {
        return;
    }

    uno::Reference<text::XTextFieldsSupplier> xModel(pDocShell->GetModel(), uno::UNO_QUERY);
    uno::Reference<container::XNameAccess> xTextFieldMasters = xModel->getTextFieldMasters();
    cpo::uno::Sequence<rtl::OUString> aMasterNames = xTextFieldMasters->getElementNames();
    if (!aMasterNames.hasElements())
    {
        return;
    }

    // Only write docVars if there will be at least a single docVar.
    bool bStarted = false;
    static constexpr OUString aPrefix(u"com.sun.star.text.fieldmaster.User."_ustr);
    for (const auto& rMasterName : aMasterNames)
    {
        if (!rMasterName.startsWith(aPrefix) || rMasterName.getLength() == aPrefix.getLength())
        {
            // Not a user field or user field has empty name.
            continue;
        }

        uno::Reference<beans::XPropertySet> xField;
        xTextFieldMasters->getByName(rMasterName) >>= xField;
        if (!xField.is())
        {
            continue;
        }

        OUString aKey = rMasterName.copy(aPrefix.getLength());
        OUString aValue;
        xField->getPropertyValue(u"Content"_ustr) >>= aValue;
        if (!bStarted)
        {
            bStarted = true;
            pFS->startElementNS(XML_w, XML_docVars);
        }
        pFS->singleElementNS(XML_w, XML_docVar, FSNS(XML_w, XML_name), aKey,
                             FSNS(XML_w, XML_val), aValue);
    }

    if (bStarted)
    {
        pFS->endElementNS(XML_w, XML_docVars);
    }
}

/*  States where a hyphenated word may sit at the bottom of a page. Neither element says that
    hyphenation is allowed there, so a document that keeps a hyphenated word off the bottom of a
    page states neither of them. */
static auto
WriteHyphenationCompatSettings(::sax_fastparser::FSHelperPtr const& rpFS, bool const bKeep,
                               bool const bKeepLine) -> void
{
    if (!bKeepLine)
    {
        rpFS->singleElementNS(XML_w, XML_compatSetting, FSNS(XML_w, XML_name),
                              "useWord2013TrackBottomHyphenation", FSNS(XML_w, XML_uri),
                              "http://schemas.microsoft.com/office/word", FSNS(XML_w, XML_val),
                              "1");
    }
    if (!bKeep)
    {
        rpFS->singleElementNS(XML_w, XML_compatSetting, FSNS(XML_w, XML_name),
                              "allowHyphenationAtTrackBottom", FSNS(XML_w, XML_uri),
                              "http://schemas.microsoft.com/office/word", FSNS(XML_w, XML_val),
                              "1");
    }
}

static auto
WriteCompat(SwDoc const& rDoc, ::sax_fastparser::FSHelperPtr const& rpFS) -> void
{
    // NOTE: officeotron complains if these are placed in the 'wrong order'

    const IDocumentSettingAccess& rIDSA = rDoc.getIDocumentSettingAccess();
    if (!rIDSA.get(DocumentSettingId::ADD_EXT_LEADING))
    {
        rpFS->singleElementNS(XML_w, XML_noLeading);
    }
    // tdf#88908 adjust CJK-context normal spaces to half of an ideographic space
    if (rIDSA.get(DocumentSettingId::BALANCE_SPACES_AND_IDEOGRAPHIC_SPACES))
    {
        rpFS->singleElementNS(XML_w, XML_balanceSingleByteDoubleByteWidth);
    }
    if (rIDSA.get(DocumentSettingId::MS_WORD_UL_TRAIL_SPACE))
        rpFS->singleElementNS(XML_w, XML_ulTrailSpace);
    // Do not justify lines with manual break
    if (rIDSA.get(DocumentSettingId::DO_NOT_JUSTIFY_LINES_WITH_MANUAL_BREAK))
    {
        rpFS->singleElementNS(XML_w, XML_doNotExpandShiftReturn);
    }
    // tdf#146515 export "Use printer metrics for document formatting"
    if (!rIDSA.get(DocumentSettingId::USE_VIRTUAL_DEVICE))
        rpFS->singleElementNS(XML_w, XML_usePrinterMetrics);
    if (rIDSA.get(DocumentSettingId::ADJUST_TABLE_LINE_HEIGHTS_TO_GRID_HEIGHT))
    {
        rpFS->singleElementNS(XML_w, XML_adjustLineHeightInTable);
    }
    if (rIDSA.get(DocumentSettingId::PARA_SPACE_MAX))
        rpFS->singleElementNS(XML_w, XML_doNotUseHTMLParagraphAutoSpacing);
    if (rIDSA.get(DocumentSettingId::DO_NOT_BREAK_WRAPPED_TABLES))
    {
        // Map the DoNotBreakWrappedTables compat flag to <w:doNotBreakWrappedTables>.
        rpFS->singleElementNS(XML_w, XML_doNotBreakWrappedTables);
    }

}

namespace
{
/// True when the document, one of its styles or one of its paragraphs asks for hyphenated text.
bool lcl_hasAnyHyphenation(const SwDoc& rDoc)
{
    if (rDoc.GetDefault(RES_PARATR_HYPHENZONE).IsHyphen())
        return true;

    for (const SwTextFormatColl* pColl : *rDoc.GetTextFormatColls())
    {
        if (const SvxHyphenZoneItem* pItem = pColl->GetItemIfSet(RES_PARATR_HYPHENZONE, false);
            pItem && pItem->IsHyphen())
            return true;
    }

    const SwNodes& rNodes = rDoc.GetNodes();
    for (SwNodeOffset nNode(0); nNode < rNodes.Count(); ++nNode)
    {
        const SwTextNode* pTextNode = rNodes[nNode]->GetTextNode();
        if (!pTextNode)
            continue;
        const SwAttrSet* pSet = pTextNode->GetpSwAttrSet();
        if (!pSet)
            continue;
        if (const SvxHyphenZoneItem* pItem = pSet->GetItemIfSet(RES_PARATR_HYPHENZONE, false);
            pItem && pItem->IsHyphen())
            return true;
    }
    return false;
}
}

bool DocxExport::HasAnyHyphenation()
{
    // Walking every paragraph is a lot of work for an answer that stays the same, so it is kept.
    if (!m_oHasAnyHyphenation.has_value())
        m_oHasAnyHyphenation = lcl_hasAnyHyphenation(m_rDoc);
    return *m_oHasAnyHyphenation;
}

void DocxExport::WriteSettings()
{
    SwViewShell *pViewShell(m_rDoc.getIDocumentLayoutAccess().GetCurrentViewShell());
    if( !pViewShell && !m_aSettings.hasData() && !m_pAttrOutput->HasFootnotes() && !m_pAttrOutput->HasEndnotes())
        return;

    SwDocShell* pDocShell = m_rDoc.GetDocShell();

    m_rFilter.addRelation( m_pDocumentFS->getOutputStream(),
            oox::getRelationship(Relationship::SETTINGS),
            u"settings.xml" );

    ::sax_fastparser::FSHelperPtr pFS = m_rFilter.openFragmentStreamWithSerializer(
            u"word/settings.xml"_ustr,
            u"application/vnd.openxmlformats-officedocument.wordprocessingml.settings+xml"_ustr );

    pFS->startElementNS( XML_w, XML_settings,
            FSNS( XML_xmlns, XML_w ), m_rFilter.getNamespaceURL(OOX_NS(doc)) );

    // Write protection
    const cpo::uno::Sequence<beans::PropertyValue> aInfo = pDocShell->GetModifyPasswordInfo();
    if (aInfo.hasElements())
    {
        OUString sAlgorithm, sSalt, sHash;
        sal_Int32 nCount = 0;
        for (const auto& prop : aInfo)
        {
            if (prop.Name == "algorithm-name")
                prop.Value >>= sAlgorithm;
            else if (prop.Name == "salt")
                prop.Value >>= sSalt;
            else if (prop.Name == "iteration-count")
                prop.Value >>= nCount;
            else if (prop.Name == "hash")
                prop.Value >>= sHash;
        }
        if (!sAlgorithm.isEmpty() && !sSalt.isEmpty() && !sHash.isEmpty())
        {
            sal_Int32 nAlgorithmSid = 0;
            if (sAlgorithm == "MD2")
                nAlgorithmSid = 1;
            else if (sAlgorithm == "MD4")
                nAlgorithmSid = 2;
            else if (sAlgorithm == "MD5")
                nAlgorithmSid = 3;
            else if (sAlgorithm == "SHA-1")
                nAlgorithmSid = 4;
            else if (sAlgorithm == "MAC")
                nAlgorithmSid = 5;
            else if (sAlgorithm == "RIPEMD")
                nAlgorithmSid = 6;
            else if (sAlgorithm == "RIPEMD-160")
                nAlgorithmSid = 7;
            else if (sAlgorithm == "HMAC")
                nAlgorithmSid = 9;
            else if (sAlgorithm == "SHA-256")
                nAlgorithmSid = 12;
            else if (sAlgorithm == "SHA-384")
                nAlgorithmSid = 13;
            else if (sAlgorithm == "SHA-512")
                nAlgorithmSid = 14;

            if (nAlgorithmSid != 0)
                pFS->singleElementNS(XML_w, XML_writeProtection,
                    FSNS(XML_w, XML_cryptProviderType), "rsaAES",
                    FSNS(XML_w, XML_cryptAlgorithmClass), "hash",
                    FSNS(XML_w, XML_cryptAlgorithmType), "typeAny",
                    FSNS(XML_w, XML_cryptAlgorithmSid), OString::number(nAlgorithmSid),
                    FSNS(XML_w, XML_cryptSpinCount), OString::number(nCount),
                    FSNS(XML_w, XML_hash), sHash,
                    FSNS(XML_w, XML_salt), sSalt);
        }
    }

    // View
    if (pViewShell && pViewShell->GetViewOptions()->getBrowseMode())
    {
        pFS->singleElementNS(XML_w, XML_view, FSNS(XML_w, XML_val), "web");
    }

    // Zoom
    if (pViewShell)
    {
        rtl::Reference<sax_fastparser::FastAttributeList> pAttributeList(
            sax_fastparser::FastSerializerHelper::createAttrList());

        switch (pViewShell->GetViewOptions()->GetZoomType())
        {
            case SvxZoomType::WHOLEPAGE:
                pAttributeList->add(FSNS(XML_w, XML_val), "fullPage");
                break;
            case SvxZoomType::PAGEWIDTH:
                pAttributeList->add(FSNS(XML_w, XML_val), "bestFit");
                break;
            case SvxZoomType::OPTIMAL:
                pAttributeList->add(FSNS(XML_w, XML_val), "textFit");
                break;
            default:
                break;
        }

        OString aZoom(OString::number(pViewShell->GetViewOptions()->GetZoom()));
        pAttributeList->add(FSNS(XML_w, XML_percent), aZoom);
        pFS->singleElementNS(XML_w, XML_zoom, pAttributeList);
    }

    // Display Background Shape
    if (std::unique_ptr<SvxBrushItem> oBrush = getBackground(); oBrush)
    {
        // Turn on the 'displayBackgroundShape'
        pFS->singleElementNS(XML_w, XML_displayBackgroundShape);
    }

    // Embed Fonts
    if( m_rDoc.getIDocumentSettingAccess().get( DocumentSettingId::EMBED_FONTS ))
        pFS->singleElementNS(XML_w, XML_embedTrueTypeFonts);

    // Embed System Fonts
    if( m_rDoc.getIDocumentSettingAccess().get( DocumentSettingId::EMBED_SYSTEM_FONTS ))
        pFS->singleElementNS(XML_w, XML_embedSystemFonts);

    // Mirror Margins
    if(isMirroredMargin())
        pFS->singleElementNS(XML_w, XML_mirrorMargins);

    if (m_rDoc.getIDocumentSettingAccess().get(DocumentSettingId::GUTTER_AT_TOP))
    {
        pFS->singleElementNS(XML_w, XML_gutterAtTop);
    }

    uno::Reference< beans::XPropertySetInfo > xPropSetInfo = m_xTextDoc->getPropertySetInfo();

    comphelper::SequenceAsHashMap aGrabBagPropMap;
    {
        const OUString aGrabBagName = UNO_NAME_MISC_OBJ_INTEROPGRABBAG;
        if ( xPropSetInfo->hasPropertyByName( aGrabBagName ) )
        {
            cpo::uno::Sequence< beans::PropertyValue > propList;
            m_xTextDoc->getPropertyValue( aGrabBagName ) >>= propList;
            aGrabBagPropMap = comphelper::SequenceAsHashMap(propList);
        }
    }

    // write w:stylePaneFormatFilter
    if (cpo::uno::Sequence< beans::PropertyValue > stylePaneFormatFilterProps;
        aGrabBagPropMap.getValue(u"StylePaneFormatFilterProps"_ustr) >>= stylePaneFormatFilterProps)
    {
        OUString aVal;
        std::map<OUString, OUString> aAttrs;
        for (const auto& rProp : stylePaneFormatFilterProps)
        {
            if (rProp.Name.isEmpty())
                continue;
            if (rProp.Name == "val")
                rProp.Value >>= aVal;
            else
            {
                bool bVal = false;
                rProp.Value >>= bVal;
                aAttrs[rProp.Name] = bVal ? u"1"_ustr : u"0"_ustr;
            }
        }

        if (!aVal.isEmpty())
        {
            rtl::Reference<sax_fastparser::FastAttributeList> pAttrList(
                sax_fastparser::FastSerializerHelper::createAttrList());

            pAttrList->add(FSNS(XML_w, XML_val), aVal);

            static const std::pair<sal_Int32, const char*> aTokenMap[] = {
                { XML_allStyles, "allStyles" },
                { XML_customStyles, "customStyles" },
                { XML_latentStyles, "latentStyles" },
                { XML_stylesInUse, "stylesInUse" },
                { XML_headingStyles, "headingStyles" },
                { XML_numberingStyles, "numberingStyles" },
                { XML_tableStyles, "tableStyles" },
                { XML_visibleStyles, "visibleStyles" },
            };

            for (const auto& [nToken, sName] : aTokenMap)
            {
                auto i = aAttrs.find(OUString::createFromAscii(sName));
                if (i != aAttrs.end())
                    pAttrList->add(FSNS(XML_w, nToken), i->second);
            }

            pFS->singleElementNS(XML_w, XML_stylePaneFormatFilter, pAttrList);
        }
    }

    // export current mail merge database and table names
    SwDBData aData = m_rDoc.GetDBData();
    if ( !aData.sDataSource.isEmpty() && aData.nCommandType == css::sdb::CommandType::TABLE && !aData.sCommand.isEmpty() )
    {
        OUString sDataSource =
            "SELECT * FROM " +
            aData.sDataSource + // current database
            ".dbo." + // default database owner
            aData.sCommand + // sheet name
            "$"; // sheet identifier
        pFS->startElementNS( XML_w, XML_mailMerge );
        pFS->singleElementNS(XML_w, XML_mainDocumentType,
            FSNS( XML_w, XML_val ), "formLetters" );
        pFS->singleElementNS(XML_w, XML_dataType,
            FSNS( XML_w, XML_val ), "textFile" );
        pFS->singleElementNS( XML_w, XML_query,
            FSNS( XML_w, XML_val ), sDataSource );
        pFS->endElementNS( XML_w, XML_mailMerge );
    }

    // Track Changes
    if ( !m_aSettings.revisionView )
        pFS->singleElementNS( XML_w, XML_revisionView,
            FSNS( XML_w, XML_insDel ), "0",
            FSNS( XML_w, XML_formatting ), "0" );

    if ( m_aSettings.trackRevisions )
        pFS->singleElementNS(XML_w, XML_trackRevisions);

    bool bReadOnlyStatusUnchanged = true;
    bool bUseGrabBagProtection = false;
    bool bWriterWantsToProtect = false;
    bool bWriterWantsToProtectForm = false;
    bool bWriterWantsToProtectRedline = false;
    bool bHasDummyRedlineProtectionKey = false;
    if ( m_rDoc.getIDocumentSettingAccess().get(DocumentSettingId::PROTECT_FORM) ||
         m_pSections->DocumentIsProtected() )
    {
        bWriterWantsToProtect = bWriterWantsToProtectForm = true;
    }
    if ( xPropSetInfo->hasPropertyByName( u"RedlineProtectionKey"_ustr ) )
    {
        cpo::uno::Sequence<sal_Int8> aKey;
        m_xTextDoc->getPropertyValue( u"RedlineProtectionKey"_ustr ) >>= aKey;
        bool bHasRedlineProtectionKey = aKey.hasElements();
        bHasDummyRedlineProtectionKey = aKey.getLength() == 1 && aKey[0] == 1;
        if ( bHasRedlineProtectionKey && !bHasDummyRedlineProtectionKey )
            bWriterWantsToProtect = bWriterWantsToProtectRedline = true;
    }

    // write w:documentProtection
    if (cpo::uno::Sequence< beans::PropertyValue > rAttributeList;
        aGrabBagPropMap.getValue(u"DocumentProtection"_ustr) >>= rAttributeList)
    {
        if (rAttributeList.hasElements())
        {
            rtl::Reference<sax_fastparser::FastAttributeList> xAttributeList = sax_fastparser::FastSerializerHelper::createAttrList();
            bool bIsProtectionTrackChanges = false;
            // if grabbag protection is not enforced, allow Writer protection to override
            bool bEnforced = false;
            for (const auto& rAttribute : rAttributeList)
            {
                static DocxStringTokenMap const aTokens[] =
                {
                    { "edit",                XML_edit },
                    { "enforcement",         XML_enforcement },
                    { "formatting",          XML_formatting },
                    { "cryptProviderType",   XML_cryptProviderType },
                    { "cryptAlgorithmClass", XML_cryptAlgorithmClass },
                    { "cryptAlgorithmType",  XML_cryptAlgorithmType },
                    { "cryptAlgorithmSid",   XML_cryptAlgorithmSid },
                    { "cryptSpinCount",      XML_cryptSpinCount },
                    { "hash",                XML_hash },
                    { "salt",                XML_salt },
                    { nullptr, 0 }
                };

                if (sal_Int32 nToken = DocxStringGetToken(aTokens, rAttribute.Name))
                {
                    OUString sValue = rAttribute.Value.get<OUString>();
                    if (nToken == XML_cryptAlgorithmSid && sValue.isEmpty())
                        ; // ignore, empty is not valid OOXML
                    else
                        xAttributeList->add(FSNS(XML_w, nToken), sValue.toUtf8());
                    if ( nToken == XML_edit && sValue == "trackedChanges" )
                        bIsProtectionTrackChanges = true;
                    else if ( nToken == XML_edit && sValue == "readOnly" )
                    {
                        // Ignore the case where read-only was not enforced, but now is. That is handled by _MarkAsFinal
                        bReadOnlyStatusUnchanged = pDocShell->IsSecurityOptOpenReadOnly();
                    }
                    else if ( nToken == XML_enforcement )
                        bEnforced = sValue.toBoolean();
                }
            }

            // we have document protection from input DOCX file
            if ( !bEnforced )
            {
                // Leave as an un-enforced suggestion if Writer doesn't want to set any enforcement
                bUseGrabBagProtection = !bWriterWantsToProtect;
            }
            else
            {
                // Check if the grabbag protection is still valid
                // In the case of change tracking protection, we didn't modify it
                // and in the case of read-only, we didn't modify it.
                bUseGrabBagProtection = (!bIsProtectionTrackChanges || bHasDummyRedlineProtectionKey)
                                        && bReadOnlyStatusUnchanged;
            }

            if ( bUseGrabBagProtection )
            {
                pFS->singleElementNS(XML_w, XML_documentProtection, xAttributeList);
            }

        }
    }
    if ( !bUseGrabBagProtection )
    {
        // Protect form - highest priority
        // Section-specific write protection
        if ( bWriterWantsToProtectForm )
        {
            // we have form protection from Writer or from input ODT file

            pFS->singleElementNS(XML_w, XML_documentProtection,
                FSNS(XML_w, XML_edit), "forms",
                FSNS(XML_w, XML_enforcement), "true");
        }
        // Protect Change Tracking - next priority
        else if ( bWriterWantsToProtectRedline )
        {
            // we have change tracking protection from Writer or from input ODT file

            pFS->singleElementNS(XML_w, XML_documentProtection,
                FSNS(XML_w, XML_edit), "trackedChanges",
                FSNS(XML_w, XML_enforcement), "1");
        }
    }

    // Default Tab Stop
    if( m_aSettings.defaultTabStop != 0 )
        pFS->singleElementNS( XML_w, XML_defaultTabStop, FSNS( XML_w, XML_val ),
            OString::number(m_aSettings.defaultTabStop) );

    /*  Automatic hyphenation is a setting of the whole document in OOXML and a setting of each
        paragraph in Writer, so it goes out as true and is turned off again on the paragraphs
        that do not hyphenate. A document where nothing hyphenates says nothing at all, because
        reading w:autoHyphenation puts the hyphenation properties on the default paragraph
        style, so a round trip would add properties the document never had. */
    if (HasAnyHyphenation())
        pFS->singleElementNS(XML_w, XML_autoHyphenation, FSNS(XML_w, XML_val), "true");

    // Hyphenation details set depending on default style, otherwise on body style
    SwTextFormatColl* pColl = m_rDoc.getIDocumentStylePoolAccess().GetTextCollFromPool(SwPoolFormatId::COLL_STANDARD, /*bRegardLanguage=*/false);
    if (!pColl || !pColl->GetItemIfSet(RES_PARATR_HYPHENZONE, false))
        pColl = m_rDoc.getIDocumentStylePoolAccess().GetTextCollFromPool(SwPoolFormatId::COLL_TEXT, /*bRegardLanguage=*/false);
    const SvxHyphenZoneItem* pZoneItem = nullptr;
    bool bHyphenationKeep = false;
    bool bHyphenationKeepLine = false;
    bool bHyphenationZone = false;
    if (pColl)
        pZoneItem = pColl->GetItemIfSet(RES_PARATR_HYPHENZONE, false);
    if (pZoneItem)
    {
        if ( sal_Int16 nMaxHyphens = pZoneItem->GetMaxHyphens() )
            pFS->singleElementNS(XML_w, XML_consecutiveHyphenLimit, FSNS(XML_w, XML_val),
                                         OString::number(nMaxHyphens));
        if ( sal_Int16 nHyphenZone = pZoneItem->GetTextHyphenZone() )
        {
            pFS->singleElementNS(XML_w, XML_hyphenationZone, FSNS(XML_w, XML_val),
                                         OString::number(nHyphenZone));
            bHyphenationZone = true;
        }
    }
    if (!bHyphenationZone)
    {
        sal_Int16 nHyphenationZone;
        if (aGrabBagPropMap.getValue(u"HyphenationZone"_ustr) >>= nHyphenationZone)
        {
            if (nHyphenationZone > 0)
            {
                pFS->singleElementNS(XML_w, XML_hyphenationZone, FSNS(XML_w, XML_val),
                                     OString::number(nHyphenationZone));
                bHyphenationZone = true;
            }
        }
    }
    // export 0, if hyphenation zone is not defined (otherwise it would be the default 360 twips)
    if ( !bHyphenationZone )
        pFS->singleElementNS(XML_w, XML_hyphenationZone, FSNS(XML_w, XML_val), "0");
    if (pZoneItem && pZoneItem->IsNoCapsHyphenation())
        pFS->singleElementNS(XML_w, XML_doNotHyphenateCaps);
    if (pZoneItem && pZoneItem->IsKeep() && pZoneItem->GetKeepType() )
    {
        bHyphenationKeep = true;
        bHyphenationKeepLine = pZoneItem->IsKeepLine();
    }

    // Even and Odd Headers
    if( m_aSettings.evenAndOddHeaders )
        pFS->singleElementNS(XML_w, XML_evenAndOddHeaders);

    // Has Footnotes
    if( m_pAttrOutput->HasFootnotes())
        m_pAttrOutput->WriteFootnoteEndnotePr( pFS, XML_footnotePr, m_rDoc.GetFootnoteInfo(), XML_footnote );

    // Has Endnotes
    if( m_pAttrOutput->HasEndnotes())
        m_pAttrOutput->WriteFootnoteEndnotePr( pFS, XML_endnotePr, m_rDoc.GetEndNoteInfo(), XML_endnote );

    bool bHasCompatibilityMode = false;

    // write w:compat
    if (cpo::uno::Sequence< beans::PropertyValue > aCompatSettingsSequence;
        aGrabBagPropMap.getValue(u"CompatSettings"_ustr) >>= aCompatSettingsSequence)
    {
        pFS->startElementNS(XML_w, XML_compat);

        WriteCompat(m_rDoc, pFS);

        for (const auto& rCompatSetting : aCompatSettingsSequence)
        {
            cpo::uno::Sequence< beans::PropertyValue > aCompatSetting;
            rCompatSetting.Value >>= aCompatSetting;
            OUString aName;
            OUString aUri;
            OUString aValue;

            for (const auto& rPropVal : aCompatSetting)
            {
                if( rPropVal.Name == "name" )
                    rPropVal.Value >>= aName;
                else if( rPropVal.Name == "uri" )
                    rPropVal.Value >>= aUri;
                else if( rPropVal.Name == "val" )
                    rPropVal.Value >>= aValue;
            }
            if ( aName == "compatibilityMode" )
            {
                bHasCompatibilityMode = true;
                aValue = OUString::number(getWordCompatibilityMode());
            }
            else if ( aName == "useWord2013TrackBottomHyphenation"
                      || aName == "allowHyphenationAtTrackBottom" )
            {
                // Where these two are stated below out of what the document holds now, the ones
                // it was read with are left out. A document of an older mode states neither
                // below, so it carries on with the ones it came with.
                if (getWordCompatibilityMode() >= 12)
                    continue;
            }

            pFS->singleElementNS( XML_w, XML_compatSetting,
                FSNS( XML_w, XML_name ), aName,
                FSNS( XML_w, XML_uri ),  aUri,
                FSNS( XML_w, XML_val ),  aValue);
        }

        if ( !bHasCompatibilityMode )
        {
            pFS->singleElementNS( XML_w, XML_compatSetting,
                FSNS( XML_w, XML_name ), "compatibilityMode",
                FSNS( XML_w, XML_uri ),  "http://schemas.microsoft.com/office/word",
                FSNS( XML_w, XML_val ),  OString::number(getWordCompatibilityMode()));
            bHasCompatibilityMode = true;
        }

        if (getWordCompatibilityMode() >= 12)
            WriteHyphenationCompatSettings(pFS, bHyphenationKeep, bHyphenationKeepLine);

        pFS->endElementNS( XML_w, XML_compat );
    }
    if ( !bHasCompatibilityMode )
    {
        pFS->startElementNS(XML_w, XML_compat);

        WriteCompat(m_rDoc, pFS);

        const sal_Int32 nWordCompatibilityMode = getWordCompatibilityMode();
        pFS->singleElementNS( XML_w, XML_compatSetting,
            FSNS( XML_w, XML_name ), "compatibilityMode",
            FSNS( XML_w, XML_uri ),  "http://schemas.microsoft.com/office/word",
            FSNS( XML_w, XML_val ),  OString::number(nWordCompatibilityMode));

        const IDocumentSettingAccess& rIDSA = m_rDoc.getIDocumentSettingAccess();
        if (rIDSA.get(DocumentSettingId::ALLOW_TEXT_AFTER_FLOATING_TABLE_BREAK))
        {
            // AllowTextAfterFloatingTableBreak doesn't have its own XML element, it's a
            // <w:compatSetting> with a specific name.
            pFS->singleElementNS(XML_w, XML_compatSetting,
                    FSNS(XML_w, XML_name), "allowTextAfterFloatingTableBreak",
                    FSNS(XML_w, XML_uri), "http://schemas.microsoft.com/office/word",
                    FSNS(XML_w, XML_val), "1");
        }

        if (nWordCompatibilityMode >= 12)
            WriteHyphenationCompatSettings(pFS, bHyphenationKeep, bHyphenationKeepLine);

        pFS->endElementNS( XML_w, XML_compat );
    }

    // write w:docVars
    WriteDocVars(pFS);

    // write w:themeFontLang
    if (cpo::uno::Sequence< beans::PropertyValue > themeFontLangProps;
        aGrabBagPropMap.getValue(u"ThemeFontLangProps"_ustr) >>= themeFontLangProps)
    {
        OUString aValues[3];
        for (const auto& rThemeFontLangProp : themeFontLangProps)
        {
            if( rThemeFontLangProp.Name == "val" )
                rThemeFontLangProp.Value >>= aValues[0];
            else if( rThemeFontLangProp.Name == "eastAsia" )
                rThemeFontLangProp.Value >>= aValues[1];
            else if( rThemeFontLangProp.Name == "bidi" )
                rThemeFontLangProp.Value >>= aValues[2];
        }
        pFS->singleElementNS( XML_w, XML_themeFontLang,
                              FSNS( XML_w, XML_val ), aValues[0],
                              FSNS( XML_w, XML_eastAsia ), aValues[1],
                              FSNS( XML_w, XML_bidi ), aValues[2] );
    }

    // finish settings.xml
    pFS->endElementNS( XML_w, XML_settings );

    pFS->endDocument();
}

void DocxExport::WriteTheme()
{
    SdrModel* pModel = m_rDoc.getIDocumentDrawModelAccess().GetDrawModel();
    if (!pModel)
        return;
    auto const& pTheme = pModel->getTheme();
    if (!pTheme)
        return;

    m_rFilter.addRelation(m_pDocumentFS->getOutputStream(), oox::getRelationship(Relationship::THEME), u"theme/theme1.xml" );

    oox::ThemeExport aThemeExport(&m_rFilter, oox::drawingml::DOCUMENT_DOCX);
    aThemeExport.write(u"word/theme/theme1.xml"_ustr, *pTheme);
}

// See OOXMLDocumentImpl::resolveGlossaryStream
void DocxExport::WriteGlossary()
{
    uno::Reference< beans::XPropertySetInfo > xPropSetInfo = m_xTextDoc->getPropertySetInfo();
    OUString aName = UNO_NAME_MISC_OBJ_INTEROPGRABBAG;
    if ( !xPropSetInfo->hasPropertyByName( aName ) )
        return;

    uno::Reference<cpo::xml::dom::XDocument> glossaryDocDom;
    cpo::uno::Sequence< cpo::uno::Sequence<beans::NamedValue> > glossaryDomList;
    cpo::uno::Sequence< beans::PropertyValue > propList;
    m_xTextDoc->getPropertyValue( aName ) >>= propList;
    sal_Int32 collectedProperties = 0;
    for (const auto& rProp : propList)
    {
        OUString propName = rProp.Name;
        if ( propName == "OOXGlossary" )
        {
             rProp.Value >>= glossaryDocDom;
             collectedProperties++;
        }
        if (propName == "OOXGlossaryDom")
        {
            rProp.Value >>= glossaryDomList;
            collectedProperties++;
        }
        if (collectedProperties == 2)
            break;
    }

    // no glossary dom to write
    if ( !glossaryDocDom.is() )
        return;

    m_rFilter.addRelation( m_pDocumentFS->getOutputStream(),
            oox::getRelationship(Relationship::GLOSSARYDOCUMENT),
            u"glossary/document.xml" );

    uno::Reference< io::XOutputStream > xOutputStream = GetFilter().openFragmentStream( u"word/glossary/document.xml"_ustr,
            u"application/vnd.openxmlformats-officedocument.wordprocessingml.document.glossary+xml"_ustr );

    uno::Reference< css::xml::sax::XSAXSerializable > serializer( glossaryDocDom, uno::UNO_QUERY );
    uno::Reference< css::xml::sax::XWriter > writer = css::xml::sax::Writer::create( comphelper::getProcessComponentContext() );
    writer->setOutputStream( xOutputStream );
    serializer->serialize(writer, cpo::uno::Sequence< beans::StringPair >());

    for (const cpo::uno::Sequence<beans::NamedValue>& glossaryElement : glossaryDomList)
    {
        OUString gTarget, gType, gId, contentType, targetMode;
        uno::Reference<cpo::xml::dom::XDocument> xDom;
        for (const auto& [name, value] : glossaryElement)
        {
            if (name == "Id")
                value >>= gId;
            else if (name == "Type")
                value >>= gType;
            else if (name == "Target")
                value >>= gTarget;
            else if (name == "TargetMode")
                value >>= targetMode;
            else if (name == "_contentType")
                value >>= contentType;
            else if (name == "_relDom")
                value >>= xDom;
        }
        if (gId.isEmpty() || gType.isEmpty() || gTarget.isEmpty())
            continue;
        const bool bExternal = targetMode == "External";
        if (!bExternal && !xDom)
        {
            // Some internal relation, but we didn't create a DOM for it
            // in OOXMLDocumentImpl::resolveGlossaryStream?
            SAL_WARN("sw.ww8", "Glossary internal relation without DOM: Id=\"" + gId
                                   + "\" Type=\"" + gType + "\" Target=\"" + gTarget + "\"");
            continue;
        }
        gId = gId.copy(3); //"rId" only save the numeric value

        PropertySet aProps(xOutputStream);
        aProps.setAnyProperty( PROP_RelId, cpo::uno::Any( gId.toInt32() ));
        m_rFilter.addRelation(xOutputStream, gType, gTarget, bExternal);
        if (!xDom)
            continue; // External relation, no stream to write
        uno::Reference< css::xml::sax::XSAXSerializable > gserializer( xDom, uno::UNO_QUERY );
        writer->setOutputStream(GetFilter().openFragmentStream( "word/glossary/" + gTarget, contentType ) );
        gserializer->serialize(writer, cpo::uno::Sequence< beans::StringPair >());
    }
}

static OUString lcl_GetStoreItemID(const uno::Reference<cpo::xml::dom::XDocument>& xDocumentProps)
{
    if (!xDocumentProps.is())
        return OUString();

    uno::Reference<cpo::xml::xpath::XXPathAPI> xXPathAPI
        = cpo::xml::xpath::XPathAPI::create(comphelper::getProcessComponentContext());
    xXPathAPI->registerNS(u"ds"_ustr,
                          u"http://schemas.openxmlformats.org/officeDocument/2006/customXml"_ustr);

    try
    {
        return xXPathAPI->eval(xDocumentProps, u"string(/ds:datastoreItem/@ds:itemID)"_ustr)
            ->getString();
    }
    catch (cpo::uno::Exception const&)
    {
        TOOLS_WARN_EXCEPTION("sw.ww8", "custom xml store id");
        return OUString();
    }
}

static void lcl_UpdateXmlValues(const SdtData& rSdtData,
                                const uno::Reference<cpo::xml::dom::XDocument>& xDocument)
{
    uno::Reference<cpo::xml::xpath::XXPathAPI> xXPathAPI
        = cpo::xml::xpath::XPathAPI::create(comphelper::getProcessComponentContext());
    sw::RegisterDataBindingNamespaces(rSdtData.namespaces, xXPathAPI);

    try
    {
        uno::Reference<cpo::xml::dom::XNodeList> xNodes
            = xXPathAPI->eval(xDocument, rSdtData.xpath)->getNodeList();
        for (sal_Int32 nNode = 0; nNode < xNodes->getLength(); ++nNode)
        {
            uno::Reference<cpo::xml::dom::XNode> xNode = xNodes->item(nNode);
            while (uno::Reference<cpo::xml::dom::XNode> xChild = xNode->getFirstChild())
                xNode->removeChild(xChild);
            xNode->appendChild(xDocument->createTextNode(rSdtData.data));
        }
    }
    catch (cpo::uno::Exception const&)
    {
        TOOLS_WARN_EXCEPTION("sw.ww8", "custom xml value at " << rSdtData.xpath);
    }
}

void DocxExport::WriteCustomXml()
{
    uno::Reference< beans::XPropertySetInfo > xPropSetInfo = m_xTextDoc->getPropertySetInfo();
    if ( !xPropSetInfo->hasPropertyByName( UNO_NAME_MISC_OBJ_INTEROPGRABBAG ) )
        return;

    cpo::uno::Sequence<uno::Reference<cpo::xml::dom::XDocument> > customXmlDomlist;
    cpo::uno::Sequence<uno::Reference<cpo::xml::dom::XDocument> > customXmlDomPropslist;
    cpo::uno::Sequence< beans::PropertyValue > propList;
    m_xTextDoc->getPropertyValue( UNO_NAME_MISC_OBJ_INTEROPGRABBAG ) >>= propList;
    auto pProp = std::find_if(std::cbegin(propList), std::cend(propList),
        [](const beans::PropertyValue& rProp) { return rProp.Name == "OOXCustomXml"; });
    if (pProp != std::cend(propList))
        pProp->Value >>= customXmlDomlist;

    pProp = std::find_if(std::cbegin(propList), std::cend(propList),
        [](const beans::PropertyValue& rProp) { return rProp.Name == "OOXCustomXmlProps"; });
    if (pProp != std::cend(propList))
        pProp->Value >>= customXmlDomPropslist;

    for (sal_Int32 j = 0; j < customXmlDomlist.getLength(); j++)
    {
        uno::Reference < css::io::XOutputStream > xCustomXmlItemOutStream;
        const uno::Reference<cpo::xml::dom::XDocument>& customXmlDom = customXmlDomlist[j];
        const uno::Reference<cpo::xml::dom::XDocument>& customXmlDomProps = customXmlDomPropslist[j];
        if (customXmlDom.is())
        {
            m_rFilter.addRelation( m_pDocumentFS->getOutputStream(),
                    oox::getRelationship(Relationship::CUSTOMXML),
                    Concat2View("../customXml/item"+OUString::number(j+1)+".xml" ));

            xCustomXmlItemOutStream = GetFilter().openFragmentStream(
                "customXml/item" + OUString::number(j + 1) + ".xml", u"application/xml"_ustr);

            uno::Reference<cpo::xml::dom::XDocument> xItemDom = customXmlDom;
            const OUString aStoreItemID = lcl_GetStoreItemID(customXmlDomProps);
            if (!aStoreItemID.isEmpty())
            {
                // A data-bound content control can hold a value the user has edited since the
                // document was loaded, so write the current values into the stored XML. Each
                // value goes to the item its own data binding names. The edit goes to a copy,
                // which leaves the document model as it is.
                uno::Reference<cpo::xml::dom::XDocument> xCopy;
                for (const SdtData& rSdtData : m_SdtData)
                {
                    if (rSdtData.storeItemID != aStoreItemID)
                        continue;

                    if (!xCopy.is())
                        xCopy.set(customXmlDom->cloneNode(true), uno::UNO_QUERY_THROW);

                    lcl_UpdateXmlValues(rSdtData, xCopy);
                }

                if (xCopy.is())
                    xItemDom = xCopy;
            }

            uno::Reference<css::xml::sax::XSAXSerializable> xSerializer(xItemDom, uno::UNO_QUERY_THROW);
            uno::Reference<css::xml::sax::XWriter> xWriter
                = css::xml::sax::Writer::create(comphelper::getProcessComponentContext());
            xWriter->setOutputStream(xCustomXmlItemOutStream);
            xSerializer->serialize(xWriter, cpo::uno::Sequence<beans::StringPair>());
        }

        if (customXmlDomProps.is())
        {
            uno::Reference< css::xml::sax::XSAXSerializable > serializer( customXmlDomProps, uno::UNO_QUERY );
            uno::Reference< css::xml::sax::XWriter > writer = css::xml::sax::Writer::create( comphelper::getProcessComponentContext() );
            writer->setOutputStream( GetFilter().openFragmentStream( "customXml/itemProps"+OUString::number(j+1)+".xml",
                u"application/vnd.openxmlformats-officedocument.customXmlProperties+xml"_ustr ) );
            serializer->serialize(writer, cpo::uno::Sequence< beans::StringPair >());

            // Adding itemprops's relationship entry to item.xml.rels file
            m_rFilter.addRelation(xCustomXmlItemOutStream,
                    oox::getRelationship(Relationship::CUSTOMXMLPROPS),
                    Concat2View("itemProps"+OUString::number(j+1)+".xml" ));
        }
    }
}

void DocxExport::WriteWebSettings()
{
    uno::Reference<beans::XPropertySetInfo> xPropSetInfo = m_xTextDoc->getPropertySetInfo();
    if (!xPropSetInfo->hasPropertyByName(UNO_NAME_MISC_OBJ_INTEROPGRABBAG))
        return;

    cpo::uno::Reference<cpo::xml::dom::XDocument> xWebSettingsDom;
    cpo::uno::Sequence<beans::PropertyValue> propList;
    m_xTextDoc->getPropertyValue(UNO_NAME_MISC_OBJ_INTEROPGRABBAG) >>= propList;
    auto pProp = std::find_if(std::cbegin(propList), std::cend(propList),
                              [](const beans::PropertyValue& rProp)
                              { return rProp.Name == "OOXWebSettings"; });
    if (pProp != std::cend(propList))
        pProp->Value >>= xWebSettingsDom;

    if (!xWebSettingsDom.is())
        return;

    m_rFilter.addRelation(m_pDocumentFS->getOutputStream(),
                          oox::getRelationship(oox::Relationship::WEBSETTINGS),
                          u"webSettings.xml");

    uno::Reference<css::xml::sax::XSAXSerializable> xSerializer(xWebSettingsDom,
                                                            uno::UNO_QUERY_THROW);
    uno::Reference<css::xml::sax::XWriter> xWriter
        = css::xml::sax::Writer::create(comphelper::getProcessComponentContext());
    xWriter->setOutputStream(GetFilter().openFragmentStream(
        u"word/webSettings.xml"_ustr,
        u"application/vnd.openxmlformats-officedocument.wordprocessingml.webSettings+xml"_ustr));
    xSerializer->serialize(
        uno::Reference<css::xml::sax::XDocumentHandler>(new NamespaceAdjustmentHandler(m_rFilter,
            xWriter)), cpo::uno::Sequence<beans::StringPair>());
}

void DocxExport::WriteVBA()
{
    if (!m_xTextDoc)
        return;

    uno::Reference<embed::XStorage> xDocumentStorage = m_xTextDoc->getDocumentStorage();
    OUString aMacrosName(u"_MS_VBA_Macros"_ustr);
    if (!xDocumentStorage.is() || !xDocumentStorage->hasByName(aMacrosName))
        return;

    const sal_Int32 nOpenMode = embed::ElementModes::READ;
    uno::Reference<io::XStream> xMacrosStream = xDocumentStorage->openStreamElement(aMacrosName, nOpenMode);
    uno::Reference<io::XOutputStream> xProjectStream;
    if (xMacrosStream.is())
    {
        // First handle the project stream, this sets xProjectStream.
        std::unique_ptr<SvStream> pIn(utl::UcbStreamHelper::CreateStream(xMacrosStream));

        xProjectStream = GetFilter().openFragmentStream(u"word/vbaProject.bin"_ustr, u"application/vnd.ms-office.vbaProject"_ustr);
        uno::Reference<io::XStream> xOutputStream(xProjectStream, uno::UNO_QUERY);
        if (!xOutputStream.is())
            return;
        std::unique_ptr<SvStream> pOut(utl::UcbStreamHelper::CreateStream(xOutputStream));

        // Write the stream.
        pOut->WriteStream(*pIn);

        // Write the relationship.
        m_rFilter.addRelation(m_pDocumentFS->getOutputStream(), oox::getRelationship(Relationship::VBAPROJECT), u"vbaProject.bin");
    }

    OUString aDataName(u"_MS_VBA_Macros_XML"_ustr);
    if (!xDocumentStorage.is() || !xDocumentStorage->hasByName(aDataName))
        return;

    uno::Reference<io::XStream> xDataStream = xDocumentStorage->openStreamElement(aDataName, nOpenMode);
    if (!xDataStream.is())
        return;

    // Then the data stream, which wants to work with an already set
    // xProjectStream.
    std::unique_ptr<SvStream> pIn(utl::UcbStreamHelper::CreateStream(xDataStream));

    uno::Reference<io::XStream> xOutputStream(GetFilter().openFragmentStream(u"word/vbaData.xml"_ustr, u"application/vnd.ms-word.vbaData+xml"_ustr), uno::UNO_QUERY);
    if (!xOutputStream.is())
        return;
    std::unique_ptr<SvStream> pOut(utl::UcbStreamHelper::CreateStream(xOutputStream));

    // Write the stream.
    pOut->WriteStream(*pIn);

    // Write the relationship.
    if (!xProjectStream.is())
        return;

    m_rFilter.addRelation(xProjectStream, oox::getRelationship(Relationship::WORDVBADATA), u"vbaData.xml");
}

void DocxExport::WriteEmbeddings()
{
    SwDocShell* pShell = m_rDoc.GetDocShell();
    if (!pShell)
        return;

    cpo::uno::Sequence<beans::PropertyValue> embeddingsList = lcl_getEmbeddingsList(m_xTextDoc);
    for (const auto& rEmbedding : embeddingsList)
    {
        OUString embeddingPath = rEmbedding.Name;
        uno::Reference<io::XInputStream> embeddingsStream;
        rEmbedding.Value >>= embeddingsStream;
        if (!embeddingsStream)
            continue;

        OUString contentType;
        if (cpo::uno::Reference<css::beans::XPropertySet> xProps{ embeddingsStream,
                                                                  cpo::uno::UNO_QUERY })
        {
            try
            {
                const cpo::uno::Any val = xProps->getPropertyValue(u"MediaType"_ustr);
                val >>= contentType;
            }
            catch (const css::beans::UnknownPropertyException&)
            {
                TOOLS_WARN_EXCEPTION("sw.ww8", "WriteEmbeddings: Embedding without MediaType");
            }
        }

        if (contentType.isEmpty())
        {
            // FIXME: this .xlsm hack is silly - if anything the mime-type for an existing embedded object should be read from [Content_Types].xml
            if (embeddingPath.endsWith(".xlsm"))
                contentType = u"application/vnd.ms-excel.sheet.macroEnabled.12"_ustr;
            else if (embeddingPath.endsWith(".bin"))
                contentType = u"application/vnd.openxmlformats-officedocument.oleObject"_ustr;
            else
                contentType = u"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet"_ustr;
        }

        uno::Reference< io::XOutputStream > xOutStream = GetFilter().openFragmentStream(embeddingPath,
                                contentType);
        try
        {
            // tdf#131288: the stream must be seekable for direct access
            uno::Reference<io::XSeekable> xSeekable(embeddingsStream, uno::UNO_QUERY);
            if (xSeekable)
                xSeekable->seek(0); // tdf#131288: a previous save could position it elsewhere
            comphelper::OStorageHelper::CopyInputToOutput(embeddingsStream, xOutStream);
        }
        catch(const cpo::uno::Exception&)
        {
            TOOLS_WARN_EXCEPTION("sw.ww8", "WriteEmbeddings() ::Failed to copy Inputstream to outputstream exception caught");
        }
        xOutStream->closeOutput();
    }
}

bool DocxExport::isMirroredMargin()
{
    bool bMirroredMargins = false;
    if ( UseOnPage::Mirror == (UseOnPage::Mirror & m_rDoc.GetPageDesc(0).ReadUseOn()) )
    {
        bMirroredMargins = true;
    }
    return bMirroredMargins;
}

bool DocxExport::IsDummyFloattableAnchor(SwNode& rNode) const
{
    return GetDummyFloatingTableAnchors().contains(&rNode);
}

void DocxExport::WriteDocumentBackgroundFill()
{
    const std::unique_ptr<SvxBrushItem> pBrush = getBackground();
    if (!pBrush)
        return;

    m_pDocumentFS->startElementNS(XML_w, XML_background, FSNS(XML_w, XML_color),
                                  msfilter::util::ConvertColor(pBrush->GetColor()));

    const SwAttrSet& rPageStyleAttrSet = m_rDoc.GetPageDesc(0).GetMaster().GetAttrSet();
    const drawing::FillStyle eFillType = rPageStyleAttrSet.Get(XATTR_FILLSTYLE).GetValue();
    const GraphicObject* pGraphicObj = pBrush->GetGraphicObject();
    if (pGraphicObj) // image/pattern/texture
    {
        const OUString aRelId = m_pDrawingML->writeGraphicToStorage(pGraphicObj->GetGraphic());
        if (!aRelId.isEmpty())
        {
            m_pDocumentFS->startElementNS(XML_v, XML_background);

            // Although MSO treats everything as tile, it is better for LO to not always tile
            OString sType = "frame"_ostr; // single image
            if (rPageStyleAttrSet.Get(XATTR_FILLBMP_TILE).GetValue())
                sType = "tile"_ostr; // primarily for patterns / textures
            m_pDocumentFS->singleElementNS(XML_v, XML_fill, FSNS(XML_r, XML_id), aRelId, XML_type,
                                           sType);

            m_pDocumentFS->endElementNS(XML_v, XML_background);
        }
    }
    else if (eFillType == drawing::FillStyle_GRADIENT)
    {
        SfxItemSet aSet(SfxItemSet::makeFixedSfxItemSet<XATTR_FILL_FIRST, XATTR_FILL_LAST>(m_rDoc.GetAttrPool()));
        aSet.Set(rPageStyleAttrSet);

        // Collect all of the gradient attributes into SdrExporter() AttrLists
        m_pAttrOutput->OutputStyleItemSet(aSet, /*TestForDefault=*/true);
        assert(SdrExporter().getFlyAttrList().is() && "type and fillcolor are always provided");
        assert(SdrExporter().getFlyFillAttrList().is() && "color2 is always provided");

        rtl::Reference<FastAttributeList> xFlyAttrList(SdrExporter().getFlyAttrList());
        rtl::Reference<FastAttributeList> xFillAttrList(SdrExporter().getFlyFillAttrList());
        m_pDocumentFS->startElementNS(XML_v, XML_background, xFlyAttrList);
        m_pDocumentFS->singleElementNS(XML_v, XML_fill, xFillAttrList);
        m_pDocumentFS->endElementNS(XML_v, XML_background);

        SdrExporter().getFlyAttrList().clear();
        SdrExporter().getFlyFillAttrList().clear();
    }

    m_pDocumentFS->endElementNS(XML_w, XML_background);
}

void DocxExport::WriteMainText()
{
    // setup the namespaces
    m_pDocumentFS->startElementNS( XML_w, XML_document, MainXmlNamespaces());

    // reset the incrementing linked-textboxes chain ID before re-saving.
    m_nLinkedTextboxesChainId=0;
    m_aLinkedTextboxesHelper.clear();

    // Write background page color
    WriteDocumentBackgroundFill();

    // body
    m_pDocumentFS->startElementNS(XML_w, XML_body);

    m_pCurPam->GetPoint()->Assign(*m_rDoc.GetNodes().GetEndOfContent().StartOfSectionNode());

    // the text
    WriteText();

    // clear linked textboxes since old ones can't be linked to frames in a different section (correct?)
    m_aLinkedTextboxesHelper.clear();

    // the last section info
    m_pAttrOutput->EndParaSdtBlock();
    const WW8_SepInfo *pSectionInfo = m_pSections? m_pSections->CurrentSectionInfo(): nullptr;
    if ( pSectionInfo )
        SectionProperties( *pSectionInfo );

    // finish body and document
    m_pDocumentFS->endElementNS( XML_w, XML_body );
    m_pDocumentFS->endElementNS( XML_w, XML_document );
}

rtl::Reference<FastAttributeList> DocxExport::MainXmlNamespaces()
{
    rtl::Reference<FastAttributeList> pAttr = FastSerializerHelper::createAttrList();
    pAttr->add( FSNS( XML_xmlns, XML_o ), OUStringToOString(m_rFilter.getNamespaceURL(OOX_NS(vmlOffice)), RTL_TEXTENCODING_UTF8) );
    pAttr->add( FSNS( XML_xmlns, XML_r ), OUStringToOString(m_rFilter.getNamespaceURL(OOX_NS(officeRel)), RTL_TEXTENCODING_UTF8) );
    pAttr->add( FSNS( XML_xmlns, XML_v ), OUStringToOString(m_rFilter.getNamespaceURL(OOX_NS(vml)), RTL_TEXTENCODING_UTF8) );
    pAttr->add( FSNS( XML_xmlns, XML_w ), OUStringToOString(m_rFilter.getNamespaceURL(OOX_NS(doc)), RTL_TEXTENCODING_UTF8) );
    pAttr->add( FSNS( XML_xmlns, XML_w10 ), OUStringToOString(m_rFilter.getNamespaceURL(OOX_NS(vmlWord)), RTL_TEXTENCODING_UTF8) );
    pAttr->add( FSNS( XML_xmlns, XML_wp ), OUStringToOString(m_rFilter.getNamespaceURL(OOX_NS(dmlWordDr)), RTL_TEXTENCODING_UTF8) );
    pAttr->add( FSNS( XML_xmlns, XML_pic ), OUStringToOString(m_rFilter.getNamespaceURL(OOX_NS(dmlPicture)), RTL_TEXTENCODING_UTF8) );
    pAttr->add( FSNS( XML_xmlns, XML_wps ), OUStringToOString(m_rFilter.getNamespaceURL(OOX_NS(wps)), RTL_TEXTENCODING_UTF8) );
    pAttr->add( FSNS( XML_xmlns, XML_wpg ), OUStringToOString(m_rFilter.getNamespaceURL(OOX_NS(wpg)), RTL_TEXTENCODING_UTF8) );
    pAttr->add( FSNS( XML_xmlns, XML_mc ), OUStringToOString(m_rFilter.getNamespaceURL(OOX_NS(mce)), RTL_TEXTENCODING_UTF8) );
    pAttr->add( FSNS( XML_xmlns, XML_wp14 ), OUStringToOString(m_rFilter.getNamespaceURL(OOX_NS(wp14)), RTL_TEXTENCODING_UTF8) );
    pAttr->add( FSNS( XML_xmlns, XML_w14 ), OUStringToOString(m_rFilter.getNamespaceURL(OOX_NS(w14)), RTL_TEXTENCODING_UTF8) );
    pAttr->add( FSNS( XML_xmlns, XML_w15 ), OUStringToOString(m_rFilter.getNamespaceURL(OOX_NS(w15)), RTL_TEXTENCODING_UTF8));
    pAttr->add( FSNS( XML_mc, XML_Ignorable ), "w14 wp14 w15" );
    return pAttr;
}

bool DocxExport::ignoreAttributeForStyleDefaults( sal_uInt16 nWhich ) const
{
    if( nWhich == RES_TEXTGRID )
        return true; // w:docGrid is written only to document.xml, not to styles.xml
    if (nWhich == RES_PARATR_HYPHENZONE)
        return true; // w:suppressAutoHyphens is only a formatting exception, not a default
    return MSWordExportBase::ignoreAttributeForStyleDefaults( nWhich );
}

sal_Int32 DocxExport::WriteOutliner(const OutlinerParaObject& rParaObj, sal_uInt8 nTyp,
                                    bool bNeedsLastParaId)
{
    const EditTextObject& rEditObj = rParaObj.GetTextObject();
    MSWord_SdrAttrIter aAttrIter( *this, rEditObj, nTyp );

    sal_Int32 nPara = rEditObj.GetParagraphCount();
    sal_Int32 nParaId = 0;
    for( sal_Int32 n = 0; n < nPara; ++n )
    {
        if( n )
            aAttrIter.NextPara( n );

        nParaId = AttrOutput().StartParagraph(ww8::WW8TableNodeInfo::Pointer_t(),
                                              bNeedsLastParaId && n == nPara - 1);
        rtl_TextEncoding eChrSet = aAttrIter.GetNodeCharSet();
        OUString aStr( rEditObj.GetText( n ));
        sal_Int32 nCurrentPos = 0;
        const sal_Int32 nEnd = aStr.getLength();

        // Write paragraph properties.
        AttrOutput().StartParagraphProperties();
        aAttrIter.OutParaAttr(/*bCharAttr=*/false);
        SfxItemSet aParagraphMarkerProperties(m_rDoc.GetAttrPool());
        AttrOutput().EndParagraphProperties(aParagraphMarkerProperties, nullptr, nullptr, nullptr);

        if (n == 0)
        {
            m_pAttrOutput->GetSerializer()->startElementNS(XML_w, XML_r);
            m_pAttrOutput->GetSerializer()->singleElementNS(XML_w, XML_annotationRef);
            m_pAttrOutput->GetSerializer()->endElementNS(XML_w, XML_r);
        }

        do {
            AttrOutput().StartRun( nullptr, 0 );
            const sal_Int32 nNextAttr = std::min(aAttrIter.WhereNext(), nEnd);
            rtl_TextEncoding eNextChrSet = aAttrIter.GetNextCharSet();

            bool bTextAtr = aAttrIter.IsTextAttr( nCurrentPos );
            if( !bTextAtr )
            {
                if( nCurrentPos == 0 && nNextAttr - nCurrentPos == aStr.getLength())
                    AttrOutput().RunText( aStr, eChrSet );
                else
                {
                    OUString tmp( aStr.copy( nCurrentPos, nNextAttr - nCurrentPos ));
                    AttrOutput().RunText( tmp, eChrSet );
                }
            }
            AttrOutput().StartRunProperties();
            aAttrIter.OutAttr( nCurrentPos );
            AttrOutput().EndRunProperties( nullptr );

            nCurrentPos = nNextAttr;
            eChrSet = eNextChrSet;
            aAttrIter.NextPos();

            AttrOutput().EndRun( nullptr, 0, -1 );

        } while( nCurrentPos < nEnd );

        AttrOutput().EndParagraph( ww8::WW8TableNodeInfoInner::Pointer_t());
    }
    return nParaId;
}

//Keep this function in-sync with the one in writerfilter/.../SettingsTable.cxx
//Since this is not import code, "-1" needs to be handled as the mode that LO will save as.
sal_Int32 DocxExport::getWordCompatibilityMode()
{
    if (m_nWordCompatibilityMode > 0)
        return m_nWordCompatibilityMode; // cached result

    /* Compatibility Mode (tdf#131304)
     * 11:  .doc level    [Word 97-2003]
     * 12:  .docx default [Word 2007]  [LO < 7.0] [ECMA 376 1st ed.]
     * 14:                [Word 2010]
     * 15:                [Word 2013/2016/2019/2021/2024]  [LO >= 7.0]
     *
     * The PRIMARY purpose of compatibility mode does not seem to be related to layout etc.
     * Its focus is on sharing files between multiple users, tracking the LOWEST supported mode in the group.
     * It is to BENEFIT older programs by not using certain new features that they don't understand.
     *
     * The next time the compat mode needs to be changed, I foresee the following steps:
     * 1.) Accept the new mode: Start round-tripping the new value, indicating we understand that format.
     * 2.) Many years later, change the initial m_nWordCompatibilityMode for new documents,
     *     when we no longer care about working with perfect compatibility with older versions of MS Word.
     */
    m_nWordCompatibilityMode = 15; //older versions might not open our files well
    uno::Reference< beans::XPropertySetInfo > xPropSetInfo = m_xTextDoc->getPropertySetInfo();
    // Round-trip the existing compatibilityMode
    if (xPropSetInfo->hasPropertyByName(UNO_NAME_MISC_OBJ_INTEROPGRABBAG))
    {
        cpo::uno::Sequence< beans::PropertyValue > propList;
        m_xTextDoc->getPropertyValue( UNO_NAME_MISC_OBJ_INTEROPGRABBAG ) >>= propList;

        sal_Int32 nImportedWordCompatbilityMode = -1;
        for (const auto& rProp : propList)
        {
            if (rProp.Name == "CompatSettings")
            {
                cpo::uno::Sequence< css::beans::PropertyValue > aCurrentCompatSettings;
                rProp.Value >>= aCurrentCompatSettings;

                for (const auto& rCurrentCompatSetting : aCurrentCompatSettings)
                {
                    cpo::uno::Sequence< beans::PropertyValue > aCompatSetting;
                    rCurrentCompatSetting.Value >>= aCompatSetting;

                    OUString sName;
                    OUString sUri;
                    OUString sVal;

                    for (const auto& rPropVal : aCompatSetting)
                    {
                        if ( rPropVal.Name == "name" ) rPropVal.Value >>= sName;
                        if ( rPropVal.Name == "uri" )  rPropVal.Value >>= sUri;
                        if ( rPropVal.Name == "val" )  rPropVal.Value >>= sVal;
                    }

                    if (sName == "compatibilityMode" && sUri == "http://schemas.microsoft.com/office/word")
                    {
                        const sal_Int32 nValidMode = sVal.toInt32();
                        // if repeated, highest mode wins in MS Word. 11 is the first valid mode.
                        if (nValidMode > 10 && nValidMode > nImportedWordCompatbilityMode)
                            nImportedWordCompatbilityMode = nValidMode;
                    }
                }
            }
        }
        // Keep the imported compatibility mode (unless it is unknown / unsupported)
        const bool bPreventRoundTrippingUnknownMode
            = nImportedWordCompatbilityMode > m_nWordCompatibilityMode;
        if (nImportedWordCompatbilityMode > 0 && !bPreventRoundTrippingUnknownMode)
            m_nWordCompatibilityMode = nImportedWordCompatbilityMode;
    }

    // Note: up to this point, WordCompatibilityMode is allowed to be increased.
    // Place any maximum compatibility mode restrictions after this comment.
    if (m_nWordCompatibilityMode > 12)
    {
        // If this is a Word 2007-only format, don't allow a compatibility mode greater than that
        if (GetFilter().getVersion() == oox::core::ECMA_376_1ST_EDITION)
            m_nWordCompatibilityMode = 12;
    }
    if (m_nWordCompatibilityMode > 14)
    {
        // Word ignores noLeading in compatibilityMode 15
        if (!m_rDoc.getIDocumentSettingAccess().get(DocumentSettingId::ADD_EXT_LEADING))
            m_nWordCompatibilityMode = 14;
    }
    return m_nWordCompatibilityMode;
}

void DocxExport::SetFS( ::sax_fastparser::FSHelperPtr const & pFS )
{
    mpFS = pFS;
}

DocxExport::DocxExport(DocxExportFilter& rFilter, SwDoc& rDocument,
        std::shared_ptr<SwUnoCursor> & pCurrentPam,
                       SwPaM& rOriginalPam, bool bDocm, bool bTemplate)
    : MSWordExportBase(rDocument, pCurrentPam, &rOriginalPam),
      m_rFilter( rFilter ),
      m_nHeaders( 0 ),
      m_nFooters( 0 ),
      m_nOLEObjects( 0 ),
      m_nActiveXControls( 0 ),
      m_nHeadersFootersInSection(0),
      m_bDocm(bDocm),
      m_bTemplate(bTemplate),
      m_nWordCompatibilityMode(-1),
      m_pAuthorIDs(new SvtSecurityMapPersonalInfo)
{
    m_xStatusIndicator = m_rFilter.getStatusIndicator();

    // Write the document properties
    WriteProperties( );

    // relations for the document
    m_rFilter.addRelation( oox::getRelationship(Relationship::OFFICEDOCUMENT),
            u"word/document.xml" );

    // Set media type depending of document type
    OUString aMediaType;
    if (m_bDocm)
    {
        if (m_bTemplate)
        {
            aMediaType = u"application/vnd.ms-word.template.macroEnabledTemplate.main+xml"_ustr;
        }
        else
        {
            aMediaType = u"application/vnd.ms-word.document.macroEnabled.main+xml"_ustr;
        }
    }
    else
    {
        if (m_bTemplate)
        {
            aMediaType = u"application/vnd.openxmlformats-officedocument.wordprocessingml.template.main+xml"_ustr;
        }
        else
        {
            aMediaType = u"application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml"_ustr;
        }
    }


    // the actual document
    m_pDocumentFS = m_rFilter.openFragmentStreamWithSerializer( u"word/document.xml"_ustr, aMediaType );

    SetFS(m_pDocumentFS);

    // the DrawingML access
    m_pDrawingML.reset(new oox::drawingml::DrawingML(m_pDocumentFS, &m_rFilter, oox::drawingml::DOCUMENT_DOCX));

    // the attribute output for the document
    m_pAttrOutput.reset(new DocxAttributeOutput( *this, m_pDocumentFS, m_pDrawingML.get() ));

    // the related VMLExport
    m_pVMLExport.reset(new VMLExport( m_pDocumentFS, m_pAttrOutput.get() ));

    // the related drawing export
    m_pSdrExport.reset(new DocxSdrExport( *this, m_pDocumentFS, m_pDrawingML.get() ));
}

DocxExport::~DocxExport()
{
    m_pDocumentFS->endDocument();
}

DocxSettingsData::DocxSettingsData()
: evenAndOddHeaders( false )
, defaultTabStop( 0 )
, revisionView( true )
, trackRevisions( false )
{
}

bool DocxSettingsData::hasData() const
{
    if( evenAndOddHeaders )
        return true;
    if( defaultTabStop != 0 )
        return true;
    if ( !revisionView )
        return true;
    if ( trackRevisions )
        return true;

    return false;
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
