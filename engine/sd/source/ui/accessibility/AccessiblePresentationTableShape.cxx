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

#include <AccessiblePresentationTableShape.hxx>

namespace accessibility
{
AccessiblePresentationTableShape::AccessiblePresentationTableShape(
    const AccessibleShapeInfo& rShapeInfo, const AccessibleShapeTreeInfo& rShapeTreeInfo)
    : AccessibleTableShape(rShapeInfo, rShapeTreeInfo)
{
}

OUString AccessiblePresentationTableShape::getImplementationName()
{
    return u"AccessiblePresentationTableShape"_ustr;
}

OUString AccessiblePresentationTableShape::CreateAccessibleBaseName()
{
    return u"ImpressTable"_ustr;
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */