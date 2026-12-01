/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include <sal/config.h>
#include <vcl/dllapi.h>
#include <rtl/strbuf.hxx>
#include <rtl/ustring.hxx>
#include <COKit/COKitTypes.hxx>

#include <string_view>

class Image;
class MouseEvent;
enum class VclEventId;
namespace tools
{
class JsonWriter;
}
namespace vcl
{
class Window;
}

namespace vcl::kit
{
/// Runs the kit drag that a mouse event drives, for a window that gets its mouse events directly.
/// The event position is relative to pWindow. Returns true when the drag took the event, which
/// then does not go to the window.
bool VCL_DLLPUBLIC handleDragForMouseEvent(VclEventId nEvent, vcl::Window* pWindow,
                                           const MouseEvent& rEvent);

/// Ends the kit drag that runs in the frame of pWindow, without a drop. Returns true when a drag
/// was running.
bool VCL_DLLPUBLIC cancelDrag(vcl::Window* pWindow);

bool VCL_DLLPUBLIC isUnipoll();
void VCL_DLLPUBLIC registerPollCallbacks(COKitPollCallback pPollCallback,
                                         COKitWakeCallback pWakeCallback, void* pData);
void VCL_DLLPUBLIC unregisterPollCallbacks();

// Called to tell VCL that the number of document views has changed, so that VCL
// can adjust e.g. sizes of bitmap caches to scale well with larger number of users.
void VCL_DLLPUBLIC numberOfViewsChanged(int count);

// Trim memory use by wiping various internal caches
void VCL_DLLPUBLIC trimMemory(int nTarget);

// Dump internal state of VCL windows etc. for debugging
void VCL_DLLPUBLIC dumpState(rtl::OStringBuffer& rState);

// Bracket a deliberate kitPoll re-entry (e.g. spinning Application::Yield to wait for a
// synchronous proxy listener return value) so the host poll loop's non-async-dialog guard
// does not flag it; counter rather than flag so nested waits compose:
void VCL_DLLPUBLIC pushExpectedReentry();
void VCL_DLLPUBLIC popExpectedReentry();
bool VCL_DLLPUBLIC isExpectedReentry();

/* Turns an icon theme path, e.g. "cmd/sc_paste.png" or "res/showpass.png",
   into the canonical "lc_paste.svg" / "lc_showpass.svg" name that the COKit
   client resolves against its own icon set. Sending the name rather than the
   bitmap lets the client pick its light or dark variant and stay crisp at any
   DPI. Returns an empty string if there is no name to send. */
OUString VCL_DLLPUBLIC svgIconName(std::u16string_view rIconPath);

/* Puts what the client needs to show the image of a widget into its JSON, besides the name and
   the path of its icon. An image of the icon theme goes by its size, "iconwidth" and
   "iconheight": the client shows an icon of its own in its place, or the icon of the theme, which
   it asks for by the path. Another image, drawn by code, goes as a PNG data URI, "image". */
void VCL_DLLPUBLIC dumpImageContent(tools::JsonWriter& rJsonWriter, const Image& rImage);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
