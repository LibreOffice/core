/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <COKit/COKitTypes.hxx>

#include <sal/log.hxx>
#include <vcl/DocWindow.hxx>
#include <vcl/ITiledRenderable.hxx>

namespace vcl
{
void DocWindow::SetPointer(PointerStyle nPointer)
{
    Window::SetPointer(nPointer);

    VclPtr<vcl::Window> pWin = GetParentWithKitNotifier();
    if (!pWin)
        return;

    const vcl::ICOKitNotifier* pNotifier = pWin->GetKitNotifier();
    if (!pNotifier || !pNotifier->acceptsViewCallback(COKitCallbackType::MOUSE_POINTER))
        return;

    PointerStyle aPointer = GetPointer();
    // We don't map all possible pointers hence we need a default
    OString aPointerString = "default"_ostr;
    auto aIt = vcl::gaKitPointerMap.find(aPointer);
    if (aIt != vcl::gaKitPointerMap.end())
    {
        aPointerString = aIt->second;
    }

    pNotifier->viewCallback(COKitCallbackType::MOUSE_POINTER, aPointerString);
}
} // namespace vcl

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
