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

#include <algorithm>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <vector>

#include <com/sun/star/animations/XAnimationNode.hpp>
#include <com/sun/star/animations/XAnimationNodeSupplier.hpp>
#include <com/sun/star/beans/PropertyAttribute.hpp>
#include <com/sun/star/beans/PropertyConcept.hpp>
#include <com/sun/star/beans/XIntrospection.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/beans/theIntrospection.hpp>
#include <com/sun/star/container/XEnumerationAccess.hpp>
#include <com/sun/star/container/XIndexAccess.hpp>
#include <com/sun/star/container/XNameAccess.hpp>
#include <com/sun/star/drawing/XDrawPage.hpp>
#include <com/sun/star/drawing/XDrawPages.hpp>
#include <com/sun/star/drawing/XGluePointsSupplier.hpp>
#include <com/sun/star/drawing/XMasterPageTarget.hpp>
#include <com/sun/star/drawing/XShape.hpp>
#include <com/sun/star/drawing/XShapes.hpp>
#include <com/sun/star/graphic/XGraphic.hpp>
#include <com/sun/star/lang/XServiceInfo.hpp>
#include <com/sun/star/presentation/XPresentationPage.hpp>
#include <com/sun/star/table/XMergeableCell.hpp>
#include <com/sun/star/table/XTable.hpp>
#include <com/sun/star/text/XTextField.hpp>
#include <comphelper/diagnose_ex.hxx>
#include <comphelper/hash.hxx>
#include <comphelper/processfactory.hxx>
#include <comphelper/sequence.hxx>
#include <comphelper/servicehelper.hxx>
#include <editeng/editdata.hxx>
#include <editeng/editobj.hxx>
#include <editeng/eeitem.hxx>
#include <editeng/flditem.hxx>
#include <editeng/outlobj.hxx>
#include <editeng/unofield.hxx>
#include <editeng/unoipset.hxx>
#include <editeng/unotext.hxx>
#include <rtl/character.hxx>
#include <svl/itemiter.hxx>
#include <svl/itempool.hxx>
#include <svl/itemprop.hxx>
#include <svl/itemset.hxx>
#include <svl/style.hxx>
#include <svx/svddef.hxx>
#include <svx/svdglue.hxx>
#include <svx/svdmodel.hxx>
#include <svx/svdobj.hxx>
#include <svx/svdotable.hxx>
#include <svx/svdotext.hxx>
#include <svx/svdtext.hxx>
#include <svx/unoshape.hxx>
#include <typelib/typedescription.hxx>
#include <vcl/graph.hxx>

#include <SlideLink.hxx>
#include <drawdoc.hxx>
#include <glob.hxx>
#include <sdpage.hxx>
#include <stlpool.hxx>
#include <stlsheet.hxx>
#include <unomodel.hxx>

using namespace css;
using namespace ::cpo;

namespace sd
{
namespace
{
/// The digits of each of the two parts of a content hash.
constexpr size_t gPartDigits = 32;

/// Takes the values that make up one hash. A text goes in with its length in front, so that two
/// texts never run together.
class Digest
{
public:
    Digest()
        : maHash(comphelper::HashType::SHA256)
    {
    }

    void add(std::string_view aValue)
    {
        addNumber(aValue.size());
        maHash.update(aValue.data(), aValue.size());
    }

    void add(std::u16string_view aValue)
    {
        addNumber(aValue.size());
        maHash.update(aValue.data(), aValue.size() * sizeof(char16_t));
    }

    void addNumber(sal_Int64 nValue) { maHash.update(&nValue, sizeof(nValue)); }

    void addBytes(const void* pBytes, size_t nSize) { maHash.update(pBytes, nSize); }

    /// The hash of everything that went in, as hexadecimal digits.
    std::string finish() { return comphelper::hashToString(maHash.finalize()); }

private:
    comphelper::Hash maHash;
};

/// Whether the property rName says which slide or which file a value belongs to, is worked out
/// from other properties at some cost, or names a place that holds only as long as the document
/// is open. Such a property is no part of what a slide holds.
bool isLeftOut(std::u16string_view aName)
{
    static constexpr std::u16string_view aLeftOut[] = {
        // The identifier of a page, and the hash itself.
        u"Guid",
        u"ContentHash",
        // The layout a slide was last arranged by. The arrangement itself shows in the shapes.
        u"Layout",
        // The position of the slide a notes page shows.
        u"PageNumber",
        // The prompt a placeholder shows while it is empty, which is worded in the language and
        // for the device of the view that asks. A prompt the layout gives counts through the
        // master page.
        u"PlaceholderText",
        // An image that is drawn from the image of the shape.
        u"ReplacementGraphic",
        // The area an embedded object shows, which only the loaded object knows.
        u"VisibleArea",
        // The temporary file a video or a sound is played from.
        u"PrivateTempFileURL",
    };
    return std::find(std::begin(aLeftOut), std::end(aLeftOut), aName) != std::end(aLeftOut);
}

/// Whether a property of the object type rType is read. An object is hashed when it is an image,
/// a shape or a list of values, and an object of any other type says nothing that the hash can
/// take.
bool isHashedObjectType(const uno::Type& rType)
{
    const OUString aName = rType.getTypeName();
    return aName == "com.sun.star.graphic.XGraphic" || aName == "com.sun.star.awt.XBitmap"
           || aName == "com.sun.star.drawing.XShape"
           || aName.startsWith("com.sun.star.container.XIndex")
           || aName.startsWith("com.sun.star.container.XName");
}

/// Whether an object keeps the item nWhich for a property. It does when the item is one that its
/// item set rRanges takes, and is none of the items that stand for a value the object keeps
/// elsewhere, such as its name or its layer.
bool isStoredItem(sal_uInt16 nWhich, const WhichRangesContainer& rRanges)
{
    return rRanges.doesContainWhich(nWhich)
           && (nWhich < SDRATTR_NOTPERSIST_FIRST || nWhich > SDRATTR_NOTPERSIST_LAST);
}

/// Whether xShape is the mark a view puts on a slide for one of its comments. A copy of a slide
/// takes no comment along, and the mark is there only once a view has shown the slide, so it is
/// no part of what the slide holds.
bool isCommentMark(const uno::Reference<uno::XInterface>& xShape)
{
    const SdrObject* pObject = SdrObject::getSdrObjectFromXShape(xShape);
    return pObject && pObject->isAnnotationObject();
}

/// Hashes the slides of one document from what the UNO API reports for them.
class SlideHasher
{
public:
    /// The content hash of the slide xSlide: 64 hexadecimal digits.
    OUString hashSlide(const uno::Reference<drawing::XDrawPage>& xSlide);

private:
    /// How deep a list of values may hold another list.
    static constexpr int gMaxObjectDepth = 8;

    /// The properties of the property sets of one kind. Every property set of a kind has the
    /// same properties, so they are worked out once for each kind.
    struct PropertyKind
    {
        /// The properties that are asked for by name, in alphabetical order.
        uno::Sequence<OUString> maNames;
        /// The properties that are the value of an item, by the item. An object holds an item
        /// only for a value that was set on the object itself, so these properties are read
        /// from the items instead of being asked for one by one.
        std::map<sal_uInt16, std::vector<const SfxItemPropertyMapEntry*>> maItemProperties;
        /// The items an object keeps that no property is the value of, in rising order. They
        /// count by their identifier and the value they report themselves.
        std::vector<sal_uInt16> maOtherItems;
    };

    /// The kind rKind, which xProperties is one of. The entries of aEntries that read an item
    /// the item set rRanges takes become item properties.
    const PropertyKind& getKind(const uno::Reference<beans::XPropertySet>& xProperties,
                                const OUString& rKind,
                                std::span<const SfxItemPropertyMapEntry> aEntries = {},
                                const WhichRangesContainer* pRanges = nullptr);
    /// The kind of the text of a shape, whose properties are all the value of an item.
    const PropertyKind& getTextKind();
    /// The kind of a style of a master page. Such a style gives a value to the items of a text
    /// and to the other items rRanges takes.
    const PropertyKind& getLayoutStyleKind(const WhichRangesContainer& rRanges);
    /// Adds to rKind, in rising order, the items rRanges takes that an object keeps and that no
    /// property of rKind is the value of.
    static void addOtherItems(PropertyKind& rKind, const WhichRangesContainer& rRanges);

    /// Adds every property of xProperties that is asked for by name, but the one named aSkip.
    void addProperties(Digest& rDigest, const uno::Reference<beans::XPropertySet>& xProperties,
                       std::u16string_view aKind, const PropertyKind& rProperties,
                       std::u16string_view aSkip = {});
    void addProperties(Digest& rDigest, const uno::Reference<beans::XPropertySet>& xProperties,
                       const OUString& rKind)
    {
        if (xProperties.is())
            addProperties(rDigest, xProperties, rKind, getKind(xProperties, rKind));
    }
    /// Adds the properties rEntries that are the value of the item rItem.
    void addItem(Digest& rDigest, const SfxPoolItem& rItem,
                 const std::vector<const SfxItemPropertyMapEntry*>& rEntries);
    /// Adds the item nWhich of rKind as rItem holds it: through the properties that are its
    /// value, or by its identifier when no property is.
    void addItem(Digest& rDigest, sal_uInt16 nWhich, const SfxPoolItem& rItem,
                 const PropertyKind& rKind);
    /// Adds the item properties of rKind for each item that rItems holds itself, where the
    /// item is another value than the one pInherited gives. No inherited set stands for the
    /// defaults of the document.
    void addItems(Digest& rDigest, const SfxItemSet& rItems, const SfxItemSet* pInherited,
                  const PropertyKind& rKind);
    /// The hash of the value that the style pStyle gives each item property of rKind. A value
    /// the style does not hold comes from its parent or from the defaults of the document, and
    /// no style stands for those defaults alone. It is worked out once for each style and kind.
    const std::string& getStyleHash(SfxStyleSheetBase* pStyle, const SfxItemPool& rPool,
                                    const PropertyKind& rKind);
    /// Adds the style pStyle of an object or a paragraph. A style of the master page the page uses
    /// counts by its name in that master page, and its values count in the hash of the master
    /// page. Any other style counts by the value it gives each item property of rKind.
    void addStyle(Digest& rDigest, SfxStyleSheetBase* pStyle, const SfxItemPool& rPool,
                  const PropertyKind& rKind);
    /// Adds every attribute that the interfaces of xObject declare.
    void addAttributes(Digest& rDigest, const uno::Reference<uno::XInterface>& xObject);
    void addAny(Digest& rDigest, const uno::Any& rValue)
    {
        addValue(rDigest, rValue.getValue(), rValue.getValueTypeRef());
    }
    void addValue(Digest& rDigest, const void* pValue, typelib_TypeDescriptionReference* pType);
    void addMembers(Digest& rDigest, const void* pValue,
                    typelib_CompoundTypeDescription* pDescription);
    void addObject(Digest& rDigest, const uno::Reference<uno::XInterface>& xObject);

    /// Adds the shapes and the animations of xPage. When rKind is not empty, the properties of
    /// the page are added too, under that kind.
    void addPage(Digest& rDigest, const uno::Reference<drawing::XDrawPage>& xPage,
                 const OUString& rKind);
    void collectShapes(const uno::Reference<drawing::XShapes>& xShapes);
    void addShapes(Digest& rDigest, const uno::Reference<drawing::XShapes>& xShapes);
    void addShape(Digest& rDigest, const uno::Reference<drawing::XShape>& xShape);
    void addTable(Digest& rDigest, const sdr::table::SdrTableObj& rTable);
    /// Adds the text pText of rObject, which is the text of a shape or of one cell of a table.
    void addStoredText(Digest& rDigest, const SdrTextObj& rObject, const SdrText* pText);
    /// Adds the text rText as the object keeps it: each paragraph with its style, its
    /// attributes and the attributes of each run in it.
    void addParagraphs(Digest& rDigest, const OutlinerParaObject& rText, SdrModel& rModel);
    void addField(Digest& rDigest, const uno::Reference<text::XTextField>& xField);
    void addAnimation(Digest& rDigest, const uno::Reference<animations::XAnimationNode>& xNode);
    /// Adds every style that belongs to the master page xMaster, such as the style of each
    /// outline level, with the values of its parents and the defaults of the document.
    void addLayoutStyles(Digest& rDigest, const uno::Reference<drawing::XDrawPage>& xMaster);

    /// The hash of the master page xMaster, which is worked out once for all the slides that use
    /// it.
    const std::string& getDesignHash(const uno::Reference<drawing::XDrawPage>& xMaster);

    std::unordered_map<OUString, PropertyKind> maKinds;
    std::map<std::pair<const SfxStyleSheetBase*, const PropertyKind*>, std::string> maStyleHashes;
    /// The shapes of the page that is being hashed, each with its place among them. A value that
    /// points at a shape counts by that place.
    std::map<uno::Reference<uno::XInterface>, sal_Int32> maShapeOrder;
    /// The start of the name of every style of the master page the page that is being hashed
    /// uses: the name of that master page and the separator. Empty for a page with no layout.
    OUString maLayoutPrefix;
    std::map<uno::Reference<uno::XInterface>, std::string> maDesignHashes;
    uno::Reference<beans::XIntrospection> mxIntrospection;
    int mnObjectDepth = 0;
};

const SlideHasher::PropertyKind&
SlideHasher::getKind(const uno::Reference<beans::XPropertySet>& xProperties, const OUString& rKind,
                     std::span<const SfxItemPropertyMapEntry> aEntries,
                     const WhichRangesContainer* pRanges)
{
    const auto [aKnown, bNew] = maKinds.try_emplace(rKind);
    PropertyKind& rProperties = aKnown->second;
    if (!bNew)
        return rProperties;

    // A property that is the value of an item the object keeps is read from that item. Every
    // other property is asked for by name.
    std::set<OUString> aItemNames;
    for (const SfxItemPropertyMapEntry& rEntry : aEntries)
    {
        if (!pRanges || !isStoredItem(rEntry.nWID, *pRanges)
            || (rEntry.nFlags & beans::PropertyAttribute::READONLY) || isLeftOut(rEntry.aName))
            continue;
        rProperties.maItemProperties[rEntry.nWID].push_back(&rEntry);
        aItemNames.insert(rEntry.aName);
    }
    if (pRanges)
        addOtherItems(rProperties, *pRanges);

    std::vector<OUString> aNames;
    for (const beans::Property& rProperty : xProperties->getPropertySetInfo()->getProperties())
    {
        // A property that cannot be set is worked out from the ones that can.
        if (rProperty.Attributes & beans::PropertyAttribute::READONLY)
            continue;
        if (isLeftOut(rProperty.Name) || aItemNames.contains(rProperty.Name))
            continue;
        if (rProperty.Type.getTypeClass() == uno::TypeClass_INTERFACE
            && !isHashedObjectType(rProperty.Type))
            continue;
        aNames.push_back(rProperty.Name);
    }
    std::sort(aNames.begin(), aNames.end());
    rProperties.maNames = comphelper::containerToSequence(aNames);
    return rProperties;
}

void SlideHasher::addOtherItems(PropertyKind& rKind, const WhichRangesContainer& rRanges)
{
    for (const WhichPair& rRange : rRanges)
        for (sal_uInt32 nWhich = rRange.first; nWhich <= rRange.second; ++nWhich)
        {
            const sal_uInt16 nItem = static_cast<sal_uInt16>(nWhich);
            if (isStoredItem(nItem, rRanges) && !rKind.maItemProperties.contains(nItem))
                rKind.maOtherItems.push_back(nItem);
        }
    std::sort(rKind.maOtherItems.begin(), rKind.maOtherItems.end());
}

const SlideHasher::PropertyKind&
SlideHasher::getLayoutStyleKind(const WhichRangesContainer& rRanges)
{
    // The items of a text count through the properties that are their value, as they do in the
    // text of a shape.
    const PropertyKind& rTextKind = getTextKind();
    const auto [aKnown, bNew] = maKinds.try_emplace(u"layout style"_ustr);
    PropertyKind& rProperties = aKnown->second;
    if (bNew)
    {
        rProperties.maItemProperties = rTextKind.maItemProperties;
        addOtherItems(rProperties, rRanges);
    }
    return rProperties;
}

const SlideHasher::PropertyKind& SlideHasher::getTextKind()
{
    const auto [aKnown, bNew] = maKinds.try_emplace(u"text"_ustr);
    PropertyKind& rProperties = aKnown->second;
    if (bNew)
    {
        for (const SfxItemPropertyMapEntry* pEntry : ImplGetSvxUnoOutlinerTextCursorSvxPropertySet()
                                                         ->getPropertyMap()
                                                         .getPropertyEntries())
        {
            if (pEntry->nWID >= EE_ITEMS_START && pEntry->nWID <= EE_ITEMS_END)
                rProperties.maItemProperties[pEntry->nWID].push_back(pEntry);
        }
        for (sal_uInt16 nWhich = EE_ITEMS_START; nWhich <= EE_ITEMS_END; ++nWhich)
            if (!rProperties.maItemProperties.contains(nWhich))
                rProperties.maOtherItems.push_back(nWhich);
    }
    return rProperties;
}

void SlideHasher::addProperties(Digest& rDigest,
                                const uno::Reference<beans::XPropertySet>& xProperties,
                                std::u16string_view aKind, const PropertyKind& rProperties,
                                std::u16string_view aSkip)
{
    rDigest.add(aKind);
    for (const OUString& rName : rProperties.maNames)
    {
        if (rName == aSkip)
            continue;

        // A property that this one object does not have, or cannot report, counts as empty.
        rDigest.add(rName);
        try
        {
            addAny(rDigest, xProperties->getPropertyValue(rName));
        }
        catch (const uno::Exception&)
        {
            addAny(rDigest, uno::Any());
        }
    }
}

void SlideHasher::addItem(Digest& rDigest, const SfxPoolItem& rItem,
                          const std::vector<const SfxItemPropertyMapEntry*>& rEntries)
{
    for (const SfxItemPropertyMapEntry* pEntry : rEntries)
    {
        rDigest.add(pEntry->aName);
        uno::Any aValue;
        rItem.QueryValue(aValue, pEntry->nMemberId);
        addAny(rDigest, aValue);
    }
}

void SlideHasher::addItem(Digest& rDigest, sal_uInt16 nWhich, const SfxPoolItem& rItem,
                          const PropertyKind& rKind)
{
    const auto aEntries = rKind.maItemProperties.find(nWhich);
    if (aEntries != rKind.maItemProperties.end())
    {
        addItem(rDigest, rItem, aEntries->second);
        return;
    }

    rDigest.add("item");
    rDigest.addNumber(nWhich);
    uno::Any aValue;
    rItem.QueryValue(aValue);
    addAny(rDigest, aValue);
}

/// The item nWhich as the set pInherited gives it, with the values of its parents, or as the
/// defaults of rPool give it when there is no such set or it takes no such item.
const SfxPoolItem& getInheritedItem(const SfxItemSet* pInherited, const SfxItemPool& rPool,
                                    sal_uInt16 nWhich)
{
    return pInherited && pInherited->GetRanges().doesContainWhich(nWhich)
               ? pInherited->Get(nWhich)
               : rPool.GetUserOrPoolDefaultItem(nWhich);
}

void SlideHasher::addItems(Digest& rDigest, const SfxItemSet& rItems, const SfxItemSet* pInherited,
                           const PropertyKind& rKind)
{
    // The set keeps its items in no order, so they are taken in the order of their identifiers.
    std::vector<std::pair<sal_uInt16, const SfxPoolItem*>> aItems;
    for (SfxItemIter aIterator(rItems); !aIterator.IsAtEnd(); aIterator.Next())
    {
        const SfxPoolItem* pItem = aIterator.GetCurItem();
        if (!IsInvalidItem(pItem) && !IsDisabledItem(pItem))
            aItems.emplace_back(aIterator.GetCurWhich(), pItem);
    }
    std::sort(aItems.begin(), aItems.end());

    rDigest.add("items");
    for (const auto& [nWhich, pItem] : aItems)
    {
        // An item that holds the inherited value changes nothing, so a set that holds it and
        // a set that does not count the same.
        if (SfxPoolItem::areSame(*pItem, getInheritedItem(pInherited, *rItems.GetPool(), nWhich)))
            continue;
        addItem(rDigest, nWhich, *pItem, rKind);
    }
    rDigest.add("end of items");
}

const std::string& SlideHasher::getStyleHash(SfxStyleSheetBase* pStyle, const SfxItemPool& rPool,
                                             const PropertyKind& rKind)
{
    const auto [aKnown, bNew] = maStyleHashes.try_emplace({ pStyle, &rKind });
    if (bNew)
    {
        Digest aStyle;
        aStyle.add("style");
        const SfxItemSet* pItems = pStyle ? &pStyle->GetItemSet() : nullptr;
        for (const auto& [nWhich, rEntries] : rKind.maItemProperties)
            addItem(aStyle, getInheritedItem(pItems, rPool, nWhich), rEntries);
        for (const sal_uInt16 nWhich : rKind.maOtherItems)
            addItem(aStyle, nWhich, getInheritedItem(pItems, rPool, nWhich), rKind);
        aKnown->second = aStyle.finish();
    }
    return aKnown->second;
}

void SlideHasher::addStyle(Digest& rDigest, SfxStyleSheetBase* pStyle, const SfxItemPool& rPool,
                           const PropertyKind& rKind)
{
    // The name of a style of the master page the page uses starts with the name of the master
    // page, which is no part of the hash. A style of another master page counts by its values,
    // as a style of the document does.
    if (pStyle && pStyle->GetFamily() == SfxStyleFamily::Page && !maLayoutPrefix.isEmpty()
        && pStyle->GetName().startsWith(maLayoutPrefix))
    {
        rDigest.add("master page style");
        rDigest.add(pStyle->GetName().subView(maLayoutPrefix.getLength()));
        return;
    }
    rDigest.add(getStyleHash(pStyle, rPool, rKind));
}

void SlideHasher::addAttributes(Digest& rDigest, const uno::Reference<uno::XInterface>& xObject)
{
    if (!mxIntrospection.is())
        mxIntrospection = beans::theIntrospection::get(comphelper::getProcessComponentContext());

    const uno::Reference<beans::XIntrospectionAccess> xAccess
        = mxIntrospection->inspect(uno::Any(xObject));
    if (!xAccess.is())
        return;

    const uno::Reference<beans::XPropertySet> xAttributes(
        xAccess->queryAdapter(cppu::UnoType<beans::XPropertySet>::get()), uno::UNO_QUERY);
    if (!xAttributes.is())
        return;

    for (const beans::Property& rAttribute :
         xAccess->getProperties(beans::PropertyConcept::ATTRIBUTES))
    {
        rDigest.add(rAttribute.Name);
        try
        {
            addAny(rDigest, xAttributes->getPropertyValue(rAttribute.Name));
        }
        catch (const uno::Exception&)
        {
            addAny(rDigest, uno::Any());
        }
    }
}

void SlideHasher::addValue(Digest& rDigest, const void* pValue,
                           typelib_TypeDescriptionReference* pType)
{
    rDigest.addNumber(pType->eTypeClass);
    switch (pType->eTypeClass)
    {
        case typelib_TypeClass_BOOLEAN:
            rDigest.addNumber(*static_cast<const bool*>(pValue) ? 1 : 0);
            break;
        case typelib_TypeClass_BYTE:
            rDigest.addNumber(*static_cast<const sal_Int8*>(pValue));
            break;
        case typelib_TypeClass_SHORT:
            rDigest.addNumber(*static_cast<const sal_Int16*>(pValue));
            break;
        case typelib_TypeClass_UNSIGNED_SHORT:
            rDigest.addNumber(*static_cast<const sal_uInt16*>(pValue));
            break;
        case typelib_TypeClass_CHAR:
            rDigest.addNumber(*static_cast<const sal_Unicode*>(pValue));
            break;
        case typelib_TypeClass_LONG:
        case typelib_TypeClass_ENUM:
            rDigest.addNumber(*static_cast<const sal_Int32*>(pValue));
            break;
        case typelib_TypeClass_UNSIGNED_LONG:
            rDigest.addNumber(*static_cast<const sal_uInt32*>(pValue));
            break;
        case typelib_TypeClass_HYPER:
        case typelib_TypeClass_UNSIGNED_HYPER:
            rDigest.addNumber(*static_cast<const sal_Int64*>(pValue));
            break;
        case typelib_TypeClass_FLOAT:
            rDigest.addBytes(pValue, sizeof(float));
            break;
        case typelib_TypeClass_DOUBLE:
            rDigest.addBytes(pValue, sizeof(double));
            break;
        case typelib_TypeClass_STRING:
            rDigest.add(OUString::unacquired(static_cast<rtl_uString* const*>(pValue)));
            break;
        case typelib_TypeClass_TYPE:
            rDigest.add(OUString::unacquired(
                &(*static_cast<typelib_TypeDescriptionReference* const*>(pValue))->pTypeName));
            break;
        case typelib_TypeClass_ANY:
        {
            const uno_Any* pAny = static_cast<const uno_Any*>(pValue);
            addValue(rDigest, pAny->pData, pAny->pType);
            break;
        }
        case typelib_TypeClass_SEQUENCE:
        {
            uno::TypeDescription aDescription(pType);
            if (!aDescription.is())
                break;
            typelib_TypeDescriptionReference* pElementType
                = reinterpret_cast<typelib_IndirectTypeDescription*>(aDescription.get())->pType;
            const uno_Sequence* pSequence = *static_cast<uno_Sequence* const*>(pValue);
            rDigest.addNumber(pSequence->nElements);
            if (pElementType->eTypeClass == typelib_TypeClass_BYTE)
            {
                rDigest.addBytes(pSequence->elements, pSequence->nElements);
                break;
            }
            uno::TypeDescription aElement(pElementType);
            if (!aElement.is())
                break;
            const sal_Int32 nElementSize = aElement.get()->nSize;
            for (sal_Int32 nElement = 0; nElement < pSequence->nElements; ++nElement)
                addValue(rDigest, pSequence->elements + nElement * nElementSize, pElementType);
            break;
        }
        case typelib_TypeClass_STRUCT:
        case typelib_TypeClass_EXCEPTION:
        {
            uno::TypeDescription aDescription(pType);
            aDescription.makeComplete();
            if (aDescription.is())
                addMembers(rDigest, pValue,
                           reinterpret_cast<typelib_CompoundTypeDescription*>(aDescription.get()));
            break;
        }
        case typelib_TypeClass_INTERFACE:
            addObject(rDigest, uno::Reference<uno::XInterface>(
                                   *static_cast<uno::XInterface* const*>(pValue)));
            break;
        default:
            break;
    }
}

void SlideHasher::addMembers(Digest& rDigest, const void* pValue,
                             typelib_CompoundTypeDescription* pDescription)
{
    if (pDescription->pBaseTypeDescription)
        addMembers(rDigest, pValue, pDescription->pBaseTypeDescription);

    for (sal_Int32 nMember = 0; nMember < pDescription->nMembers; ++nMember)
        addValue(rDigest, static_cast<const char*>(pValue) + pDescription->pMemberOffsets[nMember],
                 pDescription->ppTypeRefs[nMember]);
}

void SlideHasher::addObject(Digest& rDigest, const uno::Reference<uno::XInterface>& xObject)
{
    // Two references to one object are the same only once both are asked for the same interface.
    const uno::Reference<uno::XInterface> xIdentity(xObject, uno::UNO_QUERY);
    if (!xIdentity.is())
        return;

    if (const auto aShape = maShapeOrder.find(xIdentity); aShape != maShapeOrder.end())
    {
        rDigest.add("shape");
        rDigest.addNumber(aShape->second);
        return;
    }

    // An image counts by the checksum it holds, which is made from the bytes of its file where
    // the image came from one.
    if (const uno::Reference<graphic::XGraphic> xGraphic{ xIdentity, uno::UNO_QUERY })
    {
        rDigest.add("image");
        rDigest.addNumber(static_cast<sal_Int64>(Graphic(xGraphic).GetChecksum()));
        return;
    }

    if (mnObjectDepth >= gMaxObjectDepth)
        return;
    ++mnObjectDepth;
    try
    {
        if (const uno::Reference<container::XIndexAccess> xValues{ xIdentity, uno::UNO_QUERY })
        {
            // A list of shapes holds the marks of the comments too, which do not count.
            const sal_Int32 nCount = xValues->getCount();
            rDigest.add("values");
            for (sal_Int32 nValue = 0; nValue < nCount; ++nValue)
            {
                const uno::Any aValue = xValues->getByIndex(nValue);
                uno::Reference<uno::XInterface> xValue;
                if ((aValue >>= xValue) && isCommentMark(xValue))
                    continue;
                addAny(rDigest, aValue);
            }
            rDigest.add("end of values");
        }
        else if (const uno::Reference<container::XNameAccess> xNamed{ xIdentity, uno::UNO_QUERY })
        {
            uno::Sequence<OUString> aNames = xNamed->getElementNames();
            std::sort(aNames.getArray(), aNames.getArray() + aNames.getLength());
            rDigest.add("named values");
            for (const OUString& rName : aNames)
            {
                rDigest.add(rName);
                addAny(rDigest, xNamed->getByName(rName));
            }
        }
    }
    catch (const uno::Exception&)
    {
        TOOLS_WARN_EXCEPTION("sd", "a list of values could not be read for a slide hash");
    }
    --mnObjectDepth;
}

void SlideHasher::collectShapes(const uno::Reference<drawing::XShapes>& xShapes)
{
    const sal_Int32 nCount = xShapes->getCount();
    for (sal_Int32 nShape = 0; nShape < nCount; ++nShape)
    {
        const uno::Reference<uno::XInterface> xShape(xShapes->getByIndex(nShape), uno::UNO_QUERY);
        if (!xShape.is() || isCommentMark(xShape))
            continue;
        maShapeOrder.emplace(xShape, static_cast<sal_Int32>(maShapeOrder.size()));
        if (const uno::Reference<drawing::XShapes> xGroup{ xShape, uno::UNO_QUERY })
            collectShapes(xGroup);
    }
}

void SlideHasher::addPage(Digest& rDigest, const uno::Reference<drawing::XDrawPage>& xPage,
                          const OUString& rKind)
{
    if (!xPage.is())
        return;

    // The shapes are held for as long as the page is hashed, so that each one stays the object
    // that a value pointing at it names.
    maShapeOrder.clear();
    collectShapes(xPage);

    // A slide, its notes page and a master page carry the layout name of the master page.
    const SdPage* pPage = SdPage::getImplementation(xPage);
    const OUString aLayout
        = pPage ? SdDrawDocument::GetBaseLayoutName(pPage->GetLayoutName()) : OUString();
    maLayoutPrefix = aLayout.isEmpty() ? OUString() : aLayout + SD_LT_SEPARATOR;

    const uno::Reference<beans::XPropertySet> xProperties(xPage, uno::UNO_QUERY);
    if (!rKind.isEmpty() && xProperties.is())
    {
        addProperties(rDigest, xProperties, rKind);
        try
        {
            uno::Reference<beans::XPropertySet> xBackground;
            if (xProperties->getPropertySetInfo()->hasPropertyByName(u"Background"_ustr))
                xProperties->getPropertyValue(u"Background"_ustr) >>= xBackground;
            addProperties(rDigest, xBackground, u"background"_ustr);
        }
        catch (const uno::Exception&)
        {
            TOOLS_WARN_EXCEPTION("sd",
                                 "the background of a page could not be read for a slide hash");
        }
    }

    addShapes(rDigest, xPage);

    if (const uno::Reference<animations::XAnimationNodeSupplier> xAnimations{ xPage,
                                                                               uno::UNO_QUERY })
        addAnimation(rDigest, xAnimations->getAnimationNode());

    maShapeOrder.clear();
    maLayoutPrefix.clear();
}

void SlideHasher::addShapes(Digest& rDigest, const uno::Reference<drawing::XShapes>& xShapes)
{
    const sal_Int32 nCount = xShapes->getCount();
    rDigest.add("shapes");
    for (sal_Int32 nShape = 0; nShape < nCount; ++nShape)
    {
        const uno::Reference<drawing::XShape> xShape(xShapes->getByIndex(nShape), uno::UNO_QUERY);
        if (!isCommentMark(xShape))
            addShape(rDigest, xShape);
    }
    rDigest.add("end of shapes");
}

void SlideHasher::addShape(Digest& rDigest, const uno::Reference<drawing::XShape>& xShape)
{
    if (!xShape.is())
        return;

    const OUString aType = xShape->getShapeType();
    const uno::Reference<beans::XPropertySet> xProperties = xShape;
    const uno::Reference<drawing::XShapes> xGroup(xShape, uno::UNO_QUERY);
    const SvxShape* pShape = comphelper::getFromUnoTunnel<SvxShape>(xShape);
    SdrObject* pObject = pShape ? pShape->GetSdrObject() : nullptr;

    if (pObject && !xGroup.is() && xProperties.is())
    {
        // A property that is the value of an item counts by the item the object holds for it.
        // The values the object holds no item for come from its style, which is hashed once
        // for all the objects that use it.
        const SfxItemSet& rItems = pObject->GetMergedItemSet();
        const PropertyKind& rKind
            = getKind(xProperties, aType, pShape->getPropertyMapEntries(), &rItems.GetRanges());
        addProperties(rDigest, xProperties, aType, rKind);
        addItems(rDigest, rItems, rItems.GetParent(), rKind);
        addStyle(rDigest, pObject->GetStyleSheet(), pObject->GetObjectItemPool(), rKind);
    }
    else
        addProperties(rDigest, xProperties, aType);

    // The glue points a shape was given are no property of it.
    if (pObject && pObject->GetGluePointList() && pObject->GetGluePointList()->GetCount() > 0)
    {
        if (const uno::Reference<drawing::XGluePointsSupplier> xSupplier{ xShape, uno::UNO_QUERY })
            addObject(rDigest, xSupplier->getGluePoints());
    }

    if (xGroup.is())
    {
        addShapes(rDigest, xGroup);
        return;
    }

    // A table counts by its cells.
    if (const auto* pTable = dynamic_cast<const sdr::table::SdrTableObj*>(pObject))
    {
        try
        {
            addTable(rDigest, *pTable);
        }
        catch (const uno::Exception&)
        {
            TOOLS_WARN_EXCEPTION("sd", "a table could not be read for a slide hash");
        }
        return;
    }

    // The prompt of an empty placeholder is no text that counts.
    const SdrTextObj* pTextObject = DynCastSdrTextObj(pObject);
    if (pTextObject && !pObject->IsEmptyPresObj())
        addStoredText(rDigest, *pTextObject, pTextObject->getActiveText());
}

void SlideHasher::addStoredText(Digest& rDigest, const SdrTextObj& rObject, const SdrText* pText)
{
    if (!pText)
        return;

    // A text that is being edited is kept by its editor until the edit ends, so it is taken
    // from the editor in the same form. The hash of a slide is then the same while a text of it
    // is edited and after the edit ended.
    const OutlinerParaObject* pParagraphs = pText->GetOutlinerParaObject();
    std::optional<OutlinerParaObject> oEditedText;
    if (rObject.IsInEditMode() && pText == rObject.getActiveText())
    {
        oEditedText = rObject.CreateEditOutlinerParaObject();
        pParagraphs = oEditedText ? &*oEditedText : nullptr;
    }

    if (pParagraphs)
        addParagraphs(rDigest, *pParagraphs, rObject.getSdrModelFromSdrObject());
}

void SlideHasher::addTable(Digest& rDigest, const sdr::table::SdrTableObj& rTable)
{
    const uno::Reference<table::XTable> xTable = rTable.getTable();
    if (!xTable.is())
        return;

    const sal_Int32 nRows = xTable->getRowCount();
    const sal_Int32 nColumns = xTable->getColumnCount();
    rDigest.add("table");
    rDigest.addNumber(nRows);
    rDigest.addNumber(nColumns);

    const uno::Reference<container::XIndexAccess> xRows = xTable->getRows();
    for (sal_Int32 nRow = 0; xRows.is() && nRow < nRows; ++nRow)
        addProperties(rDigest,
                      uno::Reference<beans::XPropertySet>(xRows->getByIndex(nRow), uno::UNO_QUERY),
                      u"table row"_ustr);
    const uno::Reference<container::XIndexAccess> xColumns = xTable->getColumns();
    for (sal_Int32 nColumn = 0; xColumns.is() && nColumn < nColumns; ++nColumn)
        addProperties(rDigest, uno::Reference<beans::XPropertySet>(xColumns->getByIndex(nColumn),
                                                                   uno::UNO_QUERY),
                      u"table column"_ustr);

    for (sal_Int32 nRow = 0; nRow < nRows; ++nRow)
    {
        for (sal_Int32 nColumn = 0; nColumn < nColumns; ++nColumn)
        {
            const uno::Reference<table::XCell> xCell = xTable->getCellByPosition(nColumn, nRow);
            if (const uno::Reference<table::XMergeableCell> xMergeable{ xCell, uno::UNO_QUERY })
            {
                rDigest.addNumber(xMergeable->getRowSpan());
                rDigest.addNumber(xMergeable->getColumnSpan());
                rDigest.addNumber(xMergeable->isMerged() ? 1 : 0);
            }
            addProperties(rDigest, uno::Reference<beans::XPropertySet>(xCell, uno::UNO_QUERY),
                          u"table cell"_ustr);
            // The table keeps the texts of its cells row by row.
            addStoredText(rDigest, rTable, rTable.getText(nRow * nColumns + nColumn));
        }
    }
}

void SlideHasher::addParagraphs(Digest& rDigest, const OutlinerParaObject& rText, SdrModel& rModel)
{
    const PropertyKind& rKind = getTextKind();
    const EditTextObject& rParagraphs = rText.GetTextObject();
    SfxStyleSheetBasePool* pStyles = rModel.GetStyleSheetPool();
    const sal_Int32 nCount = rParagraphs.GetParagraphCount();

    rDigest.add("paragraphs");
    rDigest.addNumber(nCount);
    for (sal_Int32 nParagraph = 0; nParagraph < nCount; ++nParagraph)
    {
        // A field stands in the text as one character, so the text holds nothing that a field
        // shows.
        rDigest.add(rParagraphs.GetText(nParagraph));
        if (nParagraph < rText.Count())
        {
            rDigest.addNumber(rText.GetNumberingDepth(nParagraph));
            rDigest.addNumber(rText.GetNumberingStartValue(nParagraph));
            rDigest.addNumber(rText.IsNumberingRestart(nParagraph) ? 1 : 0);
        }

        OUString aStyleName;
        SfxStyleFamily eFamily = SfxStyleFamily::Para;
        rParagraphs.GetStyleSheet(nParagraph, aStyleName, eFamily);
        SfxStyleSheetBase* pStyle
            = pStyles && !aStyleName.isEmpty() ? pStyles->Find(aStyleName, eFamily) : nullptr;
        addStyle(rDigest, pStyle, rModel.GetItemPool(), rKind);
        const SfxItemSet* pStyleItems = pStyle ? &pStyle->GetItemSet() : nullptr;
        const SfxItemSet& rParagraphItems = rParagraphs.GetParaAttribs(nParagraph);
        addItems(rDigest, rParagraphItems, pStyleItems, rKind);

        // The paragraph keeps the attributes that start at one place in the order they were set
        // in, so they are taken by their place and their identifier.
        std::vector<EECharAttrib> aAttributes;
        rParagraphs.GetCharAttribs(nParagraph, aAttributes);
        std::erase_if(aAttributes,
                      [](const EECharAttrib& rAttribute) { return !rAttribute.pAttr; });
        std::sort(aAttributes.begin(), aAttributes.end(),
                  [](const EECharAttrib& rLeft, const EECharAttrib& rRight)
                  {
                      const sal_uInt16 nLeft = rLeft.pAttr->Which();
                      const sal_uInt16 nRight = rRight.pAttr->Which();
                      return std::tie(rLeft.nStart, rLeft.nEnd, nLeft)
                             < std::tie(rRight.nStart, rRight.nEnd, nRight);
                  });
        for (const EECharAttrib& rAttribute : aAttributes)
        {
            if (const auto* pField = dynamic_cast<const SvxFieldItem*>(rAttribute.pAttr))
            {
                rDigest.addNumber(rAttribute.nStart);
                rDigest.addNumber(rAttribute.nEnd);
                if (pField->GetField())
                {
                    const rtl::Reference<SvxUnoTextField> xField(
                        new SvxUnoTextField(nullptr, OUString(), pField->GetField()));
                    addField(rDigest, xField);
                }
                continue;
            }

            // A tab and a line break each stand in the text as the one character that a field
            // stands as, so each counts by its identifier. Any other attribute of a run that
            // holds the value its paragraph has anyway changes nothing.
            const sal_uInt16 nWhich = rAttribute.pAttr->Which();
            const bool bFeature = nWhich >= EE_FEATURE_START && nWhich <= EE_FEATURE_END;
            const SfxPoolItem* pParagraphItem = nullptr;
            if (rParagraphItems.GetItemState(nWhich, false, &pParagraphItem) != SfxItemState::SET)
                pParagraphItem = nullptr;
            if (!bFeature
                && SfxPoolItem::areSame(*rAttribute.pAttr,
                                        pParagraphItem ? *pParagraphItem
                                                       : getInheritedItem(pStyleItems,
                                                                          rModel.GetItemPool(),
                                                                          nWhich)))
                continue;
            rDigest.addNumber(rAttribute.nStart);
            rDigest.addNumber(rAttribute.nEnd);
            addItem(rDigest, nWhich, *rAttribute.pAttr, rKind);
        }
        rDigest.add("end of paragraph");
    }
}

void SlideHasher::addField(Digest& rDigest, const uno::Reference<text::XTextField>& xField)
{
    // A field counts by what it is and how it is set up. The text it shows is left out, since a
    // slide number or a date says where and when the slide is shown.
    OUString aKind = u"text field"_ustr;
    if (const uno::Reference<lang::XServiceInfo> xInfo{ xField, uno::UNO_QUERY })
        for (const OUString& rService : xInfo->getSupportedServiceNames())
            aKind += " " + rService;

    const uno::Reference<beans::XPropertySet> xProperties(xField, uno::UNO_QUERY);
    if (!xProperties.is())
    {
        rDigest.add(aKind);
        return;
    }

    // A date that is not fixed holds the day the document was last written.
    bool bFixed = true;
    try
    {
        if (xProperties->getPropertySetInfo()->hasPropertyByName(u"IsFixed"_ustr))
            xProperties->getPropertyValue(u"IsFixed"_ustr) >>= bFixed;
    }
    catch (const uno::Exception&)
    {
    }
    addProperties(rDigest, xProperties, aKind, getKind(xProperties, aKind),
                  bFixed ? std::u16string_view() : u"DateTime");
}

void SlideHasher::addAnimation(Digest& rDigest,
                               const uno::Reference<animations::XAnimationNode>& xNode)
{
    if (!xNode.is())
        return;

    rDigest.add("animation");
    addAttributes(rDigest, xNode);
    if (const uno::Reference<container::XEnumerationAccess> xChildren{ xNode, uno::UNO_QUERY })
    {
        const uno::Reference<container::XEnumeration> xChild = xChildren->createEnumeration();
        while (xChild.is() && xChild->hasMoreElements())
            addAnimation(rDigest, uno::Reference<animations::XAnimationNode>(
                                      xChild->nextElement(), uno::UNO_QUERY));
    }
    rDigest.add("end of animation");
}

/// Adds the size, the borders and the header and footer settings of the notes page rPage.
void addNotesPageSettings(Digest& rDigest, const SdPage& rPage)
{
    rDigest.addNumber(rPage.GetWidth());
    rDigest.addNumber(rPage.GetHeight());
    rDigest.addNumber(rPage.GetLeftBorder());
    rDigest.addNumber(rPage.GetUpperBorder());
    rDigest.addNumber(rPage.GetRightBorder());
    rDigest.addNumber(rPage.GetLowerBorder());
    rDigest.addNumber(static_cast<sal_Int64>(rPage.GetOrientation()));

    const HeaderFooterSettings& rSettings = rPage.getHeaderFooterSettings();
    rDigest.addNumber(rSettings.mbHeaderVisible ? 1 : 0);
    rDigest.add(rSettings.maHeaderText);
    rDigest.addNumber(rSettings.mbFooterVisible ? 1 : 0);
    rDigest.add(rSettings.maFooterText);
    rDigest.addNumber(rSettings.mbSlideNumberVisible ? 1 : 0);
    rDigest.addNumber(rSettings.mbDateTimeVisible ? 1 : 0);
    rDigest.addNumber(rSettings.mbDateTimeIsFixed ? 1 : 0);
    rDigest.add(rSettings.maDateTimeText);
    rDigest.addNumber(static_cast<sal_Int64>(rSettings.meDateFormat));
    rDigest.addNumber(static_cast<sal_Int64>(rSettings.meTimeFormat));
}

void SlideHasher::addLayoutStyles(Digest& rDigest,
                                  const uno::Reference<drawing::XDrawPage>& xMaster)
{
    const SdPage* pMaster = SdPage::getImplementation(xMaster);
    if (!pMaster)
        return;

    SdrModel& rModel = pMaster->getSdrModelFromSdrPage();
    SdStyleSheetPool* pStyles = dynamic_cast<SdStyleSheetPool*>(rModel.GetStyleSheetPool());
    if (!pStyles)
        return;

    // The name of a style starts with the name of its master page, which is no part of the
    // hash. The styles are taken by the rest of their names, in alphabetical order.
    const OUString aLayoutName = SdDrawDocument::GetBaseLayoutName(pMaster->GetLayoutName());
    const sal_Int32 nOwnNameStart = aLayoutName.getLength() + SD_LT_SEPARATOR.getLength();
    SdStyleSheetVector aStyles;
    pStyles->CreateLayoutSheetList(aLayoutName, aStyles);
    std::map<OUString, SdStyleSheet*> aStylesByName;
    for (const rtl::Reference<SdStyleSheet>& xStyle : aStyles)
        aStylesByName.emplace(xStyle->GetName().copy(nOwnNameStart), xStyle.get());

    rDigest.add("layout styles");
    for (const auto& [rName, pStyle] : aStylesByName)
    {
        rDigest.add(rName);
        rDigest.add(getStyleHash(pStyle, rModel.GetItemPool(),
                                 getLayoutStyleKind(pStyle->GetItemSet().GetRanges())));
    }
    rDigest.add("end of layout styles");
}

const std::string& SlideHasher::getDesignHash(const uno::Reference<drawing::XDrawPage>& xMaster)
{
    const uno::Reference<uno::XInterface> xIdentity(xMaster, uno::UNO_QUERY);
    const auto [aKnown, bNew] = maDesignHashes.try_emplace(xIdentity);
    if (bNew)
    {
        // The styles of the master page are part of the design. A slide takes some of them, such
        // as the style of an outline level, that no shape of the master page itself uses.
        Digest aDesign;
        aDesign.add("slide-design-3");
        addPage(aDesign, xMaster, u"master page"_ustr);
        addLayoutStyles(aDesign, xMaster);
        aKnown->second = aDesign.finish();
    }
    return aKnown->second;
}

OUString SlideHasher::hashSlide(const uno::Reference<drawing::XDrawPage>& xSlide)
{
    Digest aContent;
    aContent.add("slide-content-3");
    addPage(aContent, xSlide, u"slide"_ustr);
    // The properties a notes page reports depend on when the page was first asked for them, so
    // its settings are read from the page itself and its properties are not asked for.
    if (const uno::Reference<presentation::XPresentationPage> xPresentationPage{ xSlide,
                                                                                 uno::UNO_QUERY })
    {
        const uno::Reference<drawing::XDrawPage> xNotes = xPresentationPage->getNotesPage();
        aContent.add("notes page");
        if (const SdPage* pNotes = SdPage::getImplementation(xNotes))
            addNotesPageSettings(aContent, *pNotes);
        addPage(aContent, xNotes, OUString());
    }

    // The master page the slide uses is hashed on its own and makes up the second half, so the
    // first half holds the slide alone.
    std::string aDesign(2 * gPartDigits, '0');
    if (const uno::Reference<drawing::XMasterPageTarget> xTarget{ xSlide, uno::UNO_QUERY })
        aDesign = getDesignHash(xTarget->getMasterPage());

    // Half of each digest is plenty to tell the slides of a presentation apart.
    return OUString::fromUtf8(aContent.finish().substr(0, gPartDigits)
                              + aDesign.substr(0, gPartDigits));
}

/// The content hash of each slide of rDoc that rWanted accepts, in slide order, with an empty
/// text for every other slide. Nothing when the slides could not be read.
std::vector<OUString> hashSlides(SdDrawDocument& rDoc,
                                 const std::function<bool(const SdPage&)>& rWanted)
{
    SdXImpressDocument* pModel = rDoc.getUnoModel();
    if (!pModel)
        return {};

    std::vector<OUString> aHashes;
    try
    {
        const uno::Reference<drawing::XDrawPages> xSlides = pModel->getDrawPages();
        const sal_uInt16 nCount = rDoc.GetSdPageCount(PageKind::Standard);
        if (!xSlides.is() || xSlides->getCount() != nCount)
            return {};

        SlideHasher aHasher;
        for (sal_uInt16 nSlide = 0; nSlide < nCount; ++nSlide)
        {
            if (!rWanted(*rDoc.GetSdPage(nSlide, PageKind::Standard)))
            {
                aHashes.emplace_back();
                continue;
            }
            aHashes.push_back(aHasher.hashSlide(
                uno::Reference<drawing::XDrawPage>(xSlides->getByIndex(nSlide), uno::UNO_QUERY)));
        }
    }
    catch (const uno::Exception&)
    {
        TOOLS_WARN_EXCEPTION("sd", "the slides could not be read for their content hashes");
        return {};
    }
    return aHashes;
}
}

std::vector<SlideContentHash> ComputeSlideContentHashes(SdDrawDocument& rDoc)
{
    const std::vector<OUString> aHashes = hashSlides(rDoc, [](const SdPage&) { return true; });

    std::vector<SlideContentHash> aSlides;
    for (size_t nSlide = 0; nSlide < aHashes.size(); ++nSlide)
    {
        const SdPage* pPage = rDoc.GetSdPage(static_cast<sal_uInt16>(nSlide), PageKind::Standard);
        aSlides.push_back({ pPage->GetGuid().getOUString(), aHashes[nSlide] });
    }
    return aSlides;
}

bool IsSlideContentHash(std::u16string_view rHash)
{
    return (rHash.size() == 2 * gPartDigits || rHash.size() == gPartDigits)
           && std::all_of(rHash.begin(), rHash.end(),
                          [](sal_Unicode c) { return rtl::isAsciiHexDigit(c); });
}

void ClearSlideContentHashes(SdDrawDocument& rDoc)
{
    const sal_uInt16 nCount = rDoc.GetSdPageCount(PageKind::Standard);
    for (sal_uInt16 nSlide = 0; nSlide < nCount; ++nSlide)
        rDoc.GetSdPage(nSlide, PageKind::Standard)->SetContentHash(OUString());
}

void UpdateSlideContentHashes(SdDrawDocument& rDoc, bool bOnlyMissing)
{
    // A slide that was written out of another document is a copy, and the hash it holds is
    // the one of the slide it was copied from. It keeps that hash, and gets one only when it
    // holds none.
    const auto isWanted = [bOnlyMissing](const SdPage& rPage)
    {
        return rPage.GetContentHash().isEmpty()
               || (!bOnlyMissing && SlideLink::GetOriginPage(rPage).isEmpty());
    };

    const sal_uInt16 nCount = rDoc.GetSdPageCount(PageKind::Standard);
    bool bAnyWanted = false;
    for (sal_uInt16 nSlide = 0; nSlide < nCount && !bAnyWanted; ++nSlide)
        bAnyWanted = isWanted(*rDoc.GetSdPage(nSlide, PageKind::Standard));
    if (!bAnyWanted)
        return;

    // A slide that could not be hashed holds no hash, since the one it held describes it no more.
    const std::vector<OUString> aHashes = hashSlides(rDoc, isWanted);
    for (sal_uInt16 nSlide = 0; nSlide < nCount; ++nSlide)
    {
        SdPage* pPage = rDoc.GetSdPage(nSlide, PageKind::Standard);
        if (isWanted(*pPage))
            pPage->SetContentHash(nSlide < aHashes.size() ? aHashes[nSlide] : OUString());
    }
}

std::vector<SlideContentHash> GetSlideContentHashes(SdDrawDocument& rDoc)
{
    UpdateSlideContentHashes(rDoc, /*bOnlyMissing=*/true);

    std::vector<SlideContentHash> aSlides;
    const sal_uInt16 nCount = rDoc.GetSdPageCount(PageKind::Standard);
    for (sal_uInt16 nSlide = 0; nSlide < nCount; ++nSlide)
    {
        const SdPage* pPage = rDoc.GetSdPage(nSlide, PageKind::Standard);
        if (pPage->GetContentHash().isEmpty())
            return {};
        aSlides.push_back({ pPage->GetGuid().getOUString(), pPage->GetContentHash() });
    }
    return aSlides;
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
