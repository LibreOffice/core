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

#include <sal/config.h>

#include <com/sun/star/lang/XServiceInfo.hpp>
#include <com/sun/star/rendering/XMtfRenderer.hpp>
#include <cpo/uno/XComponentContext.hpp>
#include <cppuhelper/implbase.hxx>
#include <cppuhelper/supportsservice.hxx>
#include <basegfx/matrix/b2dhommatrixtools.hxx>
#include <basegfx/numeric/ftools.hxx>
#include <drawinglayer/converters.hxx>
#include <drawinglayer/geometry/viewinformation2d.hxx>
#include <drawinglayer/primitive2d/metafileprimitive2d.hxx>
#include <rtl/ref.hxx>
#include <vcl/bitmap.hxx>
#include <vcl/gdimtf.hxx>
#include <vcl/svapp.hxx>

using namespace ::com::sun::star;
using namespace ::cpo;

namespace drawinglayer::unorenderer
{
        namespace {

        class MtfRenderer:
            public cppu::WeakImplHelper<
                css::rendering::XMtfRenderer, css::lang::XServiceInfo>
        {
        public:
            MtfRenderer();

            MtfRenderer(const MtfRenderer&) = delete;
            const MtfRenderer& operator=(const MtfRenderer&) = delete;

            // XMtfRenderer
            virtual sal_Int64 draw(
                sal_Int64 pOutputDevice,
                sal_Int64 pMetafile,
                double fScaleX,
                double fScaleY) override;

            // XServiceInfo
            virtual OUString getImplementationName() override;
            virtual bool supportsService(const OUString&) override;
            virtual cpo::uno::Sequence< OUString > getSupportedServiceNames() override;
        };

        }

        MtfRenderer::MtfRenderer()
        {
        }

        sal_Int64 MtfRenderer::draw(
            sal_Int64 /*pOutputDevice*/,
            sal_Int64 pMetafile,
            double fScaleX,
            double fScaleY)
        {
            SolarMutexGuard aGuard;

            const GDIMetaFile* pMtf(reinterpret_cast<GDIMetaFile*>(pMetafile));
            const sal_uInt32 nDiscreteWidth(basegfx::fround(fScaleX));
            const sal_uInt32 nDiscreteHeight(basegfx::fround(fScaleY));

            if(nullptr == pMtf || 0 == nDiscreteWidth || 0 == nDiscreteHeight)
            {
                return 0;
            }

            // The decomposition below normalizes the metafile's preferred size to the unit
            // range, so it needs both axes to be positive. A degenerate metafile is drawn by
            // the caller's plain action playback instead, which scales such a size up itself.
            if(pMtf->GetPrefSize().IsEmpty())
            {
                return 0;
            }

            // The MetafilePrimitive2D decomposition maps the metafile's PrefMapMode/PrefSize
            // range onto the unit range and interprets the metafile, including its EMF+ data,
            // as primitives. Scaling the unit range by the requested pixel size places the
            // content at (0,0) with the discrete size of the target bitmap.
            const basegfx::B2DHomMatrix aEmbedding(
                basegfx::utils::createScaleB2DHomMatrix(nDiscreteWidth, nDiscreteHeight));
            const primitive2d::Primitive2DReference xEmbedRef(
                new primitive2d::MetafilePrimitive2D(aEmbedding, *pMtf));
            primitive2d::Primitive2DContainer xEmbedSeq { xEmbedRef };

            const geometry::ViewInformation2D aViewInformation2D;
            Bitmap aBitmap(
                convertToBitmap(
                    std::move(xEmbedSeq),
                    aViewInformation2D,
                    nDiscreteWidth,
                    nDiscreteHeight,
                    nDiscreteWidth * nDiscreteHeight));

            if(aBitmap.IsEmpty())
            {
                return 0;
            }

            return reinterpret_cast<sal_Int64>(new Bitmap(aBitmap));
        }

        OUString MtfRenderer::getImplementationName()
        {
            return u"com.sun.star.comp.rendering.MtfRenderer"_ustr;
        }

        bool MtfRenderer::supportsService(const OUString& rServiceName)
        {
            return cppu::supportsService(this, rServiceName);
        }

        cpo::uno::Sequence< OUString > MtfRenderer::getSupportedServiceNames()
        {
            return { u"com.sun.star.rendering.MtfRenderer"_ustr };
        }

} // end of namespace

extern "C" SAL_DLLPUBLIC_EXPORT cpo::uno::XInterface*
com_sun_star_comp_rendering_MtfRenderer_get_implementation(
    cpo::uno::XComponentContext*, cpo::uno::Sequence<cpo::uno::Any> const&)
{
    return cppu::acquire(new drawinglayer::unorenderer::MtfRenderer());
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
