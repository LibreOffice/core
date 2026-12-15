/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <test/bootstrapfixture.hxx>

#include <com/sun/star/container/XNameAccess.hpp>
#include <osl/file.hxx>
#include <rtl/bootstrap.hxx>
#include <vcl/ImageTree.hxx>
#include <vcl/bitmap.hxx>
#include <vcl/graph.hxx>
#include <vcl/image.hxx>
#include <vcl/settings.hxx>
#include <vcl/svapp.hxx>

#include <config_folders.h>

#include <set>

namespace
{
/// The files of the icons that testSizeWithoutDrawing and testGraphicWithoutDrawing ask for,
/// which the other tests leave alone.
constexpr OUString aUndrawnIconFile = u"sd/cmd/transition-vortex.svg"_ustr;
constexpr OUString aUndrawnGraphicIconFile = u"sd/cmd/transition-wheel.svg"_ustr;

class IconSizeTest : public test::BootstrapFixture
{
public:
    IconSizeTest()
        : BootstrapFixture(true, false)
    {
    }
};

/// Where the theme keeps a drawn icon on disk, at the unity scale.
OUString diskCacheUrl(std::u16string_view rTheme, std::u16string_view rIcon)
{
    OUString sUrl(u"${$BRAND_BASE_DIR/" LIBO_ETC_FOLDER
                  "/" SAL_CONFIGFILE("bootstrap") ":UserInstallation}/cache/"_ustr);
    rtl::Bootstrap::expandMacros(sUrl);
    return sUrl + rTheme + "/100/" + rIcon;
}

bool fileExists(const OUString& rUrl)
{
    osl::DirectoryItem aItem;
    return osl::DirectoryItem::get(rUrl, aItem) == osl::FileBase::E_None;
}

CPPUNIT_TEST_FIXTURE(IconSizeTest, testSizeOfEveryIcon)
{
    // Given every icon of the theme:
    const OUString aTheme = Application::GetSettings().GetStyleSettings().DetermineIconTheme();
    ImageTree& rTree = ImageTree::get();
    // A question about an icon opens the theme.
    Size aPlusSize;
    CPPUNIT_ASSERT(rTree.getImageSize(u"res/plus.png"_ustr, aTheme, aPlusSize, true));
    CPPUNIT_ASSERT(rTree.getNameAccess().is());
    const cpo::uno::Sequence<OUString> aNames = rTree.getNameAccess()->getElementNames();
    sal_Int32 nIcons = 0;
    std::set<OUString> aUnknown;
    for (const OUString& rName : aNames)
    {
        if (!rName.endsWith(".svg") || rName == aUndrawnIconFile
            || rName == aUndrawnGraphicIconFile)
            continue;
        ++nIcons;

        // When its size is asked for before it is drawn, at the scales of the common screens,
        // the size of a smaller sample at the larger ones:
        for (sal_Int32 nScale : { 100, 150, 200 })
        {
            if (nScale != 100 && nIcons % 9 != 0)
                continue;
            Size aSize;
            const bool bKnown = rTree.getImageSize(rName, aTheme, aSize, true, nScale,
                                                   ImageLoadFlags::IgnoreScalingFactor);
            Bitmap aBitmap;
            CPPUNIT_ASSERT(rTree.loadImage(rName, aTheme, aBitmap, true, nScale,
                                           ImageLoadFlags::IgnoreScalingFactor));

            // Then the file of the icon tells it, and it is the size of the drawn bitmap. An icon
            // whose elements draw nothing keeps the size of its file.
            if (!bKnown)
            {
                if (nScale == 100) {
                    aUnknown.insert(rName);
                }
                continue;
            }
            if (aBitmap.IsEmpty())
                continue;
            const OString aMessage = rName.toUtf8() + " at " + OString::number(nScale) + "%";
            CPPUNIT_ASSERT_EQUAL_MESSAGE(aMessage.getStr(), aBitmap.GetSizePixel(), aSize);
        }
    }
    CPPUNIT_ASSERT_GREATER(sal_Int32(1000), nIcons);
    // An icon whose file does not tell its size at the unity scale, like the blank
    // vcl/res/null.svg without elements, is drawn to know it, which is rare.
    CPPUNIT_ASSERT_LESS(size_t(5), aUnknown.size());
}

CPPUNIT_TEST_FIXTURE(IconSizeTest, testSizeWithoutDrawing)
{
    // Given an image of the icon theme that was never drawn, and a theme that keeps a drawn icon
    // on disk:
    static constexpr OUString aUndrawnIcon = u"sd/cmd/transition-vortex.png"_ustr;
    const OUString aTheme = Application::GetSettings().GetStyleSettings().DetermineIconTheme();
    const OUString aCacheUrl = diskCacheUrl(aTheme, aUndrawnIcon);
    osl::File::remove(aCacheUrl);
    Image aImage(StockImage::Yes, aUndrawnIcon);

    // When its size is asked for:
    const Size aSize = aImage.GetSizePixel();

    // Then the size is known, and the icon is not drawn, so it is not on disk. Without the fix in
    // place, the size was the one of the bitmap that it drew.
    CPPUNIT_ASSERT(!aSize.IsEmpty());
    CPPUNIT_ASSERT(!fileExists(aCacheUrl));

    // And its bitmap is drawn when it is asked for, at that size.
    CPPUNIT_ASSERT_EQUAL(aSize, aImage.GetBitmap().GetSizePixel());
    CPPUNIT_ASSERT(fileExists(aCacheUrl));
}

CPPUNIT_TEST_FIXTURE(IconSizeTest, testGraphicWithoutDrawing)
{
    // Given a graphic of an image of the icon theme that was never drawn, as the image manager
    // gives one for a command to a toolbar:
    static constexpr OUString aUndrawnGraphicIcon = u"sd/cmd/transition-wheel.png"_ustr;
    const OUString aTheme = Application::GetSettings().GetStyleSettings().DetermineIconTheme();
    const OUString aCacheUrl = diskCacheUrl(aTheme, aUndrawnGraphicIcon);
    osl::File::remove(aCacheUrl);
    const Graphic aGraphic{ Image(StockImage::Yes, aUndrawnGraphicIcon) };

    // When the toolbar makes an image of it again, and asks for its size:
    const Image aToolbarImage(aGraphic.GetXGraphic());
    const Size aSize = aGraphic.GetSizePixel();

    // Then the image is the one of the theme, and the icon is not drawn. Without the fix in place,
    // the graphic drew the icon at once.
    CPPUNIT_ASSERT_EQUAL(aUndrawnGraphicIcon, aToolbarImage.GetStock());
    CPPUNIT_ASSERT(!aSize.IsEmpty());
    CPPUNIT_ASSERT(!fileExists(aCacheUrl));

    // And the icon is drawn when the bitmap of the graphic is asked for, at that size.
    CPPUNIT_ASSERT_EQUAL(aSize, aGraphic.GetBitmap().GetSizePixel());
    CPPUNIT_ASSERT(fileExists(aCacheUrl));

    // And a graphic of an icon that the theme does not have is empty.
    const Graphic aMissing{ Image(StockImage::Yes, u"cmd/sc_nosuchicon.png"_ustr) };
    CPPUNIT_ASSERT_EQUAL(int(GraphicType::NONE), int(aMissing.GetType()));
    CPPUNIT_ASSERT(!aMissing.GetXGraphic().is());
}
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
