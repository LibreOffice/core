/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <SlideContentHash.hxx>

#include <map>
#include <memory>
#include <set>
#include <string_view>
#include <unordered_map>
#include <utility>

#include <com/sun/star/beans/PropertyAttribute.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/document/XEmbeddedObjectResolver.hpp>
#include <com/sun/star/document/XExporter.hpp>
#include <com/sun/star/document/XFilter.hpp>
#include <com/sun/star/document/XGraphicStorageHandler.hpp>
#include <com/sun/star/lang/XMultiComponentFactory.hpp>
#include <com/sun/star/xml/sax/XDocumentHandler.hpp>
#include <comphelper/diagnose_ex.hxx>
#include <comphelper/genericpropertyset.hxx>
#include <comphelper/hash.hxx>
#include <comphelper/processfactory.hxx>
#include <comphelper/propertysetinfo.hxx>
#include <comphelper/scopeguard.hxx>
#include <cppuhelper/implbase.hxx>
#include <o3tl/string_view.hxx>
#include <sal/log.hxx>
#include <svx/svditer.hxx>
#include <svx/svdoole2.hxx>
#include <vcl/graph.hxx>

#include <drawdoc.hxx>
#include <sdpage.hxx>
#include <unomodel.hxx>

using namespace css;
using namespace ::cpo;

namespace sd
{
namespace
{
/// One element of the written document, or a run of text when it has no name.
struct Node
{
    OUString maName;
    std::vector<std::pair<OUString, OUString>> maAttributes;
    std::vector<std::unique_ptr<Node>> maChildren;
    OUString maText;
};

/// Which part of the written document an element stands in.
enum class Scope
{
    /// styles.xml, which holds the named styles and the master pages.
    Styles,
    /// content.xml, which holds the slides.
    Content
};

/// One element that stands directly in a list of the written document: a style, a master page,
/// a font, a declaration of a header or footer text, or a slide.
struct Unit
{
    Node maRoot;
    /// The name of the list element the unit stands in, such as office:automatic-styles.
    OUString maContainer;
    Scope meScope = Scope::Styles;
    /// The name other elements know the unit by, empty for a unit they do not name.
    OUString maKey;
    /// Whether the name is one the file format generated, which stands for nothing by itself.
    bool mbGeneratedName = false;
};

std::u16string_view getLocalName(std::u16string_view aName)
{
    const size_t nColon = aName.find(':');
    return nColon == std::u16string_view::npos ? aName : aName.substr(nColon + 1);
}

/// Whether an element named rName lists units.
bool isContainer(std::u16string_view aName)
{
    return aName == u"office:styles" || aName == u"office:automatic-styles"
           || aName == u"office:master-styles" || aName == u"office:font-face-decls"
           || aName == u"office:presentation" || aName == u"office:drawing";
}

/// Whether the text of the element rNode shows something other than the content of its slide:
/// the number of the slide, the count of the slides, or a date or time that is not fixed.
bool isVolatileField(const Node& rNode)
{
    if (rNode.maName == "text:page-number" || rNode.maName == "text:page-count")
        return true;
    if (rNode.maName != "text:date" && rNode.maName != "text:time")
        return false;
    for (const auto& [rName, rValue] : rNode.maAttributes)
        if (rName == "text:fixed" && rValue == "true")
            return false;
    return true;
}

/// Takes the written document from the exporter and keeps every unit of it as a tree.
class UnitCollector : public cppu::WeakImplHelper<xml::sax::XDocumentHandler>
{
public:
    explicit UnitCollector(std::vector<std::unique_ptr<Unit>>& rUnits)
        : mrUnits(rUnits)
    {
    }

    void setScope(Scope eScope) { meScope = eScope; }

    void startDocument() override {}
    void endDocument() override {}
    void ignorableWhitespace(const OUString&) override {}
    void processingInstruction(const OUString&, const OUString&) override {}
    void setDocumentLocator(const uno::Reference<xml::sax::XLocator>&) override {}

    void startElement(const OUString& rName,
                      const uno::Reference<xml::sax::XAttributeList>& xAttributes) override
    {
        Node* pNode = nullptr;
        if (!maOpen.empty())
        {
            // An element inside a unit.
            maOpen.back()->maChildren.push_back(std::make_unique<Node>());
            pNode = maOpen.back()->maChildren.back().get();
        }
        else if (!maPath.empty() && isContainer(maPath.back()))
        {
            mrUnits.push_back(std::make_unique<Unit>());
            Unit& rUnit = *mrUnits.back();
            rUnit.maContainer = maPath.back();
            rUnit.meScope = meScope;
            pNode = &rUnit.maRoot;
        }
        maPath.push_back(rName);
        if (!pNode)
            return;

        pNode->maName = rName;
        const sal_Int16 nCount = xAttributes.is() ? xAttributes->getLength() : 0;
        for (sal_Int16 nAttribute = 0; nAttribute < nCount; ++nAttribute)
            pNode->maAttributes.emplace_back(xAttributes->getNameByIndex(nAttribute),
                                             xAttributes->getValueByIndex(nAttribute));
        maOpen.push_back(pNode);
    }

    void endElement(const OUString&) override
    {
        if (!maPath.empty())
            maPath.pop_back();
        if (!maOpen.empty())
            maOpen.pop_back();
    }

    void characters(const OUString& rChars) override
    {
        if (maOpen.empty())
            return;
        maOpen.back()->maChildren.push_back(std::make_unique<Node>());
        maOpen.back()->maChildren.back()->maText = rChars;
    }

private:
    std::vector<std::unique_ptr<Unit>>& mrUnits;
    Scope meScope = Scope::Styles;
    /// The names of the elements that are open now, outermost first.
    std::vector<OUString> maPath;
    /// The elements of the unit being read that are open now. Empty outside a unit.
    std::vector<Node*> maOpen;
};

/// Names each image by the checksum it holds, and keeps no image.
class ChecksumGraphicHandler : public cppu::WeakImplHelper<document::XGraphicStorageHandler>
{
public:
    uno::Reference<graphic::XGraphic> loadGraphic(const OUString&) override { return nullptr; }

    uno::Reference<graphic::XGraphic>
    loadGraphicFromOutputStream(const uno::Reference<io::XOutputStream>&) override
    {
        return nullptr;
    }

    OUString saveGraphic(const uno::Reference<graphic::XGraphic>& xGraphic) override
    {
        return "checksum:" + OUString::number(sal_uInt64(Graphic(xGraphic).GetChecksum()), 16);
    }

    OUString saveGraphicByName(const uno::Reference<graphic::XGraphic>& xGraphic,
                               OUString& /*rOutSavedMimeType*/,
                               const OUString& /*rRequestName*/) override
    {
        return saveGraphic(xGraphic);
    }

    uno::Reference<io::XInputStream>
    createInputStream(const uno::Reference<graphic::XGraphic>&) override
    {
        return nullptr;
    }
};

/// Names each embedded object by the name it is kept under and the checksum of the image that
/// stands for it, and keeps no object.
class ChecksumObjectResolver : public cppu::WeakImplHelper<document::XEmbeddedObjectResolver>
{
public:
    explicit ChecksumObjectResolver(SdDrawDocument& rDoc)
        : mrDoc(rDoc)
    {
    }

    OUString resolveEmbeddedObjectURL(const OUString& rUrl) override
    {
        if (!mbCollected)
            collect();

        // The reference holds the name the object is kept under after its scheme, and may carry
        // a query after the name. The whole name is looked up, so that "Object 1" does not stand
        // in for "Object 10".
        const std::u16string_view aName
            = o3tl::getToken(rUrl.subView(rUrl.indexOf(':') + 1), 0, '?');
        const auto aChecksum = maChecksums.find(OUString(aName));
        if (aChecksum != maChecksums.end())
            return rUrl + "#checksum:" + aChecksum->second;
        return rUrl;
    }

private:
    void collect()
    {
        mbCollected = true;
        for (sal_uInt16 nPage = 0; nPage < mrDoc.GetPageCount() + mrDoc.GetMasterPageCount();
             ++nPage)
        {
            const SdrPage* pPage = nPage < mrDoc.GetPageCount()
                                       ? mrDoc.GetPage(nPage)
                                       : mrDoc.GetMasterPage(nPage - mrDoc.GetPageCount());
            if (!pPage)
                continue;

            SdrObjListIter aIterator(pPage, SdrIterMode::DeepWithGroups);
            while (aIterator.IsMore())
            {
                auto* pObject = dynamic_cast<SdrOle2Obj*>(aIterator.Next());
                if (!pObject || pObject->GetPersistName().isEmpty())
                    continue;
                const Graphic* pGraphic = pObject->GetGraphic();
                maChecksums[pObject->GetPersistName()]
                    = pGraphic ? OUString::number(sal_uInt64(pGraphic->GetChecksum()), 16)
                               : OUString();
            }
        }
    }

    SdDrawDocument& mrDoc;
    bool mbCollected = false;
    std::map<OUString, OUString> maChecksums;
};

/// Hashes the units of a written document, each with the units it names.
class UnitHasher
{
public:
    explicit UnitHasher(const std::vector<std::unique_ptr<Unit>>& rUnits)
    {
        for (const std::unique_ptr<Unit>& pUnit : rUnits)
        {
            Unit& rUnit = *pUnit;
            const bool bSlide = rUnit.maRoot.maName == "draw:page"
                                && (rUnit.maContainer == "office:presentation"
                                    || rUnit.maContainer == "office:drawing");
            if (bSlide)
            {
                maSlides.push_back(&rUnit);
                continue;
            }

            for (const auto& [rName, rValue] : rUnit.maRoot.maAttributes)
            {
                if (getLocalName(rName) == u"name")
                {
                    rUnit.maKey = rValue;
                    break;
                }
            }

            if (rUnit.maKey.isEmpty())
            {
                // The styles every shape starts from carry no name. They are part of every slide.
                if (rUnit.maContainer == "office:styles")
                    maUnnamed.push_back(&rUnit);
                continue;
            }

            // The automatic styles, the declarations of header and footer texts and the fonts
            // are numbered as they are written, in an order that changes from one writing to
            // the next.
            if (rUnit.maContainer == "office:automatic-styles"
                || rUnit.maContainer == "office:font-face-decls"
                || rUnit.maContainer == "office:presentation"
                || rUnit.maContainer == "office:drawing")
            {
                rUnit.mbGeneratedName = true;
                (rUnit.meScope == Scope::Content ? maGeneratedInContent
                                                 : maGeneratedInStyles)[rUnit.maKey]
                    .push_back(&rUnit);
            }
            else
                maNamed[rUnit.maKey].push_back(&rUnit);
        }
    }

    std::vector<OUString> hashSlides()
    {
        OString aUnnamed;
        for (const Unit* pUnit : maUnnamed)
            aUnnamed += hashUnit(*pUnit);

        std::vector<OUString> aHashes;
        for (const Unit* pSlide : maSlides)
        {
            comphelper::Hash aHash(comphelper::HashType::SHA256);
            add(aHash, "slide-content-1");
            add(aHash, aUnnamed);
            add(aHash, hashUnit(*pSlide));

            // The master page the slide uses is hashed once more on its own, with what it names.
            comphelper::Hash aDesignHash(comphelper::HashType::SHA256);
            add(aDesignHash, "slide-design-1");
            for (const auto& [rName, rValue] : pSlide->maRoot.maAttributes)
            {
                const auto aMaster = rName == "draw:master-page-name" ? maNamed.find(rValue)
                                                                      : maNamed.end();
                if (aMaster != maNamed.end())
                    add(aDesignHash, hashUnits(aMaster->second));
            }

            // Half of each digest is plenty to tell the slides of a presentation apart.
            aHashes.push_back(
                OUString::fromUtf8(comphelper::hashToString(aHash.finalize()).substr(0, 32)
                                   + comphelper::hashToString(aDesignHash.finalize()).substr(0, 32)));
        }
        return aHashes;
    }

private:
    using UnitMap = std::unordered_map<OUString, std::vector<const Unit*>>;

    /// Adds one value to a hash, with its length in front so that two values never run together.
    static void add(comphelper::Hash& rHash, std::string_view aValue)
    {
        const sal_uInt64 nLength = aValue.size();
        rHash.update(&nLength, sizeof(nLength));
        rHash.update(aValue.data(), aValue.size());
    }

    static void add(comphelper::Hash& rHash, std::u16string_view aValue)
    {
        add(rHash, std::string_view(OUStringToOString(aValue, RTL_TEXTENCODING_UTF8)));
    }

    /// The hash of every unit of rUnits, one after the other.
    OString hashUnits(const std::vector<const Unit*>& rUnits)
    {
        OString aHashes;
        for (const Unit* pUnit : rUnits)
            aHashes += hashUnit(*pUnit);
        return aHashes;
    }

    OString hashUnit(const Unit& rUnit)
    {
        const auto aDone = maDone.find(&rUnit);
        if (aDone != maDone.end())
            return aDone->second;

        // A unit that names itself, straight or through another one, counts once.
        if (!maInProgress.insert(&rUnit).second)
            return "in-progress"_ostr;

        // The identifiers the file format generated for the shapes of the unit count by the
        // order they come in, which stays when a shape of another slide takes a number.
        std::map<OUString, sal_Int32> aIdentifiers;
        collectIdentifiers(rUnit.maRoot, aIdentifiers);

        comphelper::Hash aHash(comphelper::HashType::SHA256);
        hashNode(aHash, rUnit, rUnit.maRoot, aIdentifiers);
        const std::vector<unsigned char> aDigest = aHash.finalize();
        OString aResult(reinterpret_cast<const char*>(aDigest.data()), aDigest.size());

        maInProgress.erase(&rUnit);
        maDone[&rUnit] = aResult;
        return aResult;
    }

    static void collectIdentifiers(const Node& rNode, std::map<OUString, sal_Int32>& rIdentifiers)
    {
        for (const auto& [rName, rValue] : rNode.maAttributes)
            if (getLocalName(rName) == u"id")
                rIdentifiers.emplace(rValue, rIdentifiers.size());
        for (const std::unique_ptr<Node>& pChild : rNode.maChildren)
            collectIdentifiers(*pChild, rIdentifiers);
    }

    /// Adds one name an attribute holds: the units it names when it names any, and the name
    /// itself unless the file format generated it.
    void hashReference(comphelper::Hash& rHash, const Unit& rUnit, const OUString& rValue,
                       bool bStyleReference)
    {
        if (bStyleReference)
        {
            const UnitMap& rGenerated
                = rUnit.meScope == Scope::Content ? maGeneratedInContent : maGeneratedInStyles;
            const auto aGenerated = rGenerated.find(rValue);
            if (aGenerated != rGenerated.end())
            {
                add(rHash, "generated");
                add(rHash, hashUnits(aGenerated->second));
                return;
            }
        }

        add(rHash, rValue);
        const auto aNamed = maNamed.find(rValue);
        if (aNamed != maNamed.end())
        {
            add(rHash, "named");
            add(rHash, hashUnits(aNamed->second));
        }
    }

    void hashNode(comphelper::Hash& rHash, const Unit& rUnit, const Node& rNode,
                  const std::map<OUString, sal_Int32>& rIdentifiers)
    {
        if (rNode.maName.isEmpty())
        {
            add(rHash, "text");
            add(rHash, rNode.maText);
            return;
        }

        const bool bUnitRoot = &rNode == &rUnit.maRoot;
        const bool bSlideRoot = bUnitRoot && rNode.maName == "draw:page";
        const bool bVolatile = isVolatileField(rNode);

        add(rHash, "element");
        add(rHash, rNode.maName);
        for (const auto& [rName, rValue] : rNode.maAttributes)
        {
            const std::u16string_view aLocalName = getLocalName(rName);

            // A slide is the same slide under another name and at another position.
            if (bSlideRoot && (rName == "draw:name" || rName == "draw:id"))
                continue;
            // The identifier of a page says which page it is, and nothing about what it holds. A
            // format that keeps no identifiers gives every page a new one each time it is read.
            if (rName == "coext:guid")
                continue;
            if (rNode.maName == "draw:page-thumbnail" && rName == "draw:page-number")
                continue;
            if (bVolatile && aLocalName.ends_with(u"-value"))
                continue;
            // A generated name stands for nothing by itself.
            if (bUnitRoot && rUnit.mbGeneratedName && aLocalName == u"name")
                continue;

            add(rHash, rName);
            const auto aIdentifier = rIdentifiers.find(rValue);
            if (aLocalName.ends_with(u"-names"))
            {
                // A list of style names, with a space between them.
                for (sal_Int32 nIndex = 0; nIndex >= 0;)
                    hashReference(rHash, rUnit, rValue.getToken(0, ' ', nIndex),
                                  /*bStyleReference=*/true);
            }
            else if (aLocalName.ends_with(u"-name")
                     || aLocalName.find(u"-name-") != std::u16string_view::npos)
            {
                // The name of a style, a master page, a layout or a font. A font is named for
                // each script, as in font-name-asian.
                hashReference(rHash, rUnit, rValue, /*bStyleReference=*/true);
            }
            else if (aIdentifier != rIdentifiers.end())
            {
                // The generated identifier of a shape, where the shape holds it and where
                // another element points at the shape by it.
                add(rHash, "identifier");
                add(rHash, OString::number(aIdentifier->second));
            }
            else
                hashReference(rHash, rUnit, rValue, /*bStyleReference=*/false);
        }

        for (const std::unique_ptr<Node>& pChild : rNode.maChildren)
        {
            if (bVolatile && pChild->maName.isEmpty())
                continue;
            hashNode(rHash, rUnit, *pChild, rIdentifiers);
        }
        add(rHash, "end");
    }

    std::vector<const Unit*> maSlides;
    std::vector<const Unit*> maUnnamed;
    /// The styles, master pages and layouts that hold a name of their own.
    UnitMap maNamed;
    /// The units of each part under a name the file format generated. The two parts number their
    /// names apart, so the same name stands for another unit in each.
    UnitMap maGeneratedInStyles;
    UnitMap maGeneratedInContent;
    std::unordered_map<const Unit*, OString> maDone;
    std::set<const Unit*> maInProgress;
};

/// Has the exporter component rService write its part of rDoc into rCollector.
bool exportPart(SdDrawDocument& rDoc, const OUString& rService, const OUString& rStreamName,
                const rtl::Reference<UnitCollector>& xCollector)
{
    static comphelper::PropertyMapEntry const aExportInfoMap[] = {
        { u"UsePrettyPrinting"_ustr, 0, cppu::UnoType<bool>::get(),
          beans::PropertyAttribute::MAYBEVOID, 0 },
        { u"StreamName"_ustr, 0, cppu::UnoType<OUString>::get(),
          beans::PropertyAttribute::MAYBEVOID, 0 },
    };
    uno::Reference<beans::XPropertySet> xInfoSet(comphelper::GenericPropertySet_CreateInstance(
        new comphelper::PropertySetInfo(aExportInfoMap)));
    xInfoSet->setPropertyValue(u"UsePrettyPrinting"_ustr, uno::Any(false));
    xInfoSet->setPropertyValue(u"StreamName"_ustr, uno::Any(rStreamName));

    const uno::Sequence<uno::Any> aArguments{
        uno::Any(xInfoSet),
        uno::Any(uno::Reference<document::XGraphicStorageHandler>(new ChecksumGraphicHandler)),
        uno::Any(
            uno::Reference<document::XEmbeddedObjectResolver>(new ChecksumObjectResolver(rDoc))),
        uno::Any(uno::Reference<xml::sax::XDocumentHandler>(xCollector))
    };

    const uno::Reference<uno::XComponentContext>& xContext
        = comphelper::getProcessComponentContext();
    uno::Reference<document::XFilter> xFilter(
        xContext->getServiceManager()->createInstanceWithArgumentsAndContext(rService, aArguments,
                                                                             xContext),
        uno::UNO_QUERY);
    uno::Reference<document::XExporter> xExporter(xFilter, uno::UNO_QUERY);
    if (!xExporter.is())
        return false;

    xExporter->setSourceDocument(uno::Reference<lang::XComponent>(rDoc.getUnoModel()));
    return xFilter->filter({});
}
}

std::vector<SlideContentHash> ComputeSlideContentHashes(SdDrawDocument& rDoc)
{
    SdXImpressDocument* pModel = rDoc.getUnoModel();
    if (!pModel)
        return {};

    const bool bDraw = rDoc.GetDocumentType() == DocumentType::Draw;
    std::vector<std::unique_ptr<Unit>> aUnits;
    try
    {
        // The document is written the way a save writes it, with its views held still.
        const bool bLocked = pModel->hasControllersLocked();
        rDoc.incImportExport();
        pModel->lockControllers();
        comphelper::ScopeGuard aRelease(
            [&rDoc, pModel, bLocked]
            {
                if (!bLocked)
                    pModel->unlockControllers();
                rDoc.decImportExport();
            });

        rtl::Reference<UnitCollector> xCollector(new UnitCollector(aUnits));
        xCollector->setScope(Scope::Styles);
        if (!exportPart(rDoc,
                        bDraw ? u"com.sun.star.comp.Draw.XMLOasisStylesExporter"_ustr
                              : u"com.sun.star.comp.Impress.XMLOasisStylesExporter"_ustr,
                        u"styles.xml"_ustr, xCollector))
            return {};

        xCollector->setScope(Scope::Content);
        if (!exportPart(rDoc,
                        bDraw ? u"com.sun.star.comp.Draw.XMLOasisContentExporter"_ustr
                              : u"com.sun.star.comp.Impress.XMLOasisContentExporter"_ustr,
                        u"content.xml"_ustr, xCollector))
            return {};
    }
    catch (const uno::Exception&)
    {
        TOOLS_WARN_EXCEPTION("sd", "the document could not be written for its slide hashes");
        return {};
    }

    const std::vector<OUString> aHashes = UnitHasher(aUnits).hashSlides();
    if (aHashes.size() != rDoc.GetSdPageCount(PageKind::Standard))
    {
        SAL_WARN("sd", "the written document holds " << aHashes.size() << " slides, the document "
                                                     << rDoc.GetSdPageCount(PageKind::Standard));
        return {};
    }

    std::vector<SlideContentHash> aSlides;
    for (size_t nSlide = 0; nSlide < aHashes.size(); ++nSlide)
    {
        const SdPage* pPage = rDoc.GetSdPage(static_cast<sal_uInt16>(nSlide), PageKind::Standard);
        aSlides.push_back({ pPage->GetGuid().getOUString(), aHashes[nSlide] });
    }
    return aSlides;
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
