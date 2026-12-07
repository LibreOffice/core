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

#pragma once

#include <svx/AccessibleTableShape.hxx>

namespace accessibility
{
/// A table that fills a layout placeholder of a slide, a presentation object.
class AccessiblePresentationTableShape final : public AccessibleTableShape
{
public:
    AccessiblePresentationTableShape(const AccessibleShapeInfo& rShapeInfo,
                                     const AccessibleShapeTreeInfo& rShapeTreeInfo);

    // XServiceInfo
    virtual OUString getImplementationName() override;

private:
    virtual OUString CreateAccessibleBaseName() override;
};
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */