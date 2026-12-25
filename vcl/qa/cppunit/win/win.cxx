/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <sal/config.h>

#include <thread>

#include <prewin.h>
#include <postwin.h>

#include <basegfx/polygon/b2dpolypolygon.hxx>
#include <test/bootstrapfixture.hxx>
#include <vcl/sysdata.hxx>
#include <vcl/virdev.hxx>
#include <vcl/wrkwin.hxx>

namespace
{
/// This test uses the win backend (i.e. intentionally not the svp one, which is the default.)
class WinTest : public test::BootstrapFixture
{
public:
    WinTest()
        : BootstrapFixture(true, false)
    {
    }
};
}

CPPUNIT_TEST_FIXTURE(WinTest, testGlyphOutlinesOfCachedFont)
{
    const vcl::Font aFont(u"Liberation Sans"_ustr, Size(0, 1234));
    const sal_uInt32 nGlyph = 36; // "A"
    ScopedVclPtrInstance<VirtualDevice> pDevice2; // its graphics can't reuse pDevice1's memory
    {
        ScopedVclPtrInstance<VirtualDevice> pDevice1;
        pDevice1->SetFont(aFont);
        basegfx::B2DPolyPolygonVector aOutlines;
        CPPUNIT_ASSERT(pDevice1->GetGlyphOutlines(&nGlyph, 1, aOutlines));
    }

    // The font instance created for pDevice1 is taken from the font cache
    pDevice2->SetFont(aFont);
    basegfx::B2DPolyPolygonVector aOutlines;
    // Without the fix, this failed: the outline was read using pDevice1's deleted graphics
    CPPUNIT_ASSERT(pDevice2->GetGlyphOutlines(&nGlyph, 1, aOutlines));
    CPPUNIT_ASSERT_EQUAL(size_t(1), aOutlines.size());
    CPPUNIT_ASSERT_GREATER(sal_uInt32(0), aOutlines[0].count());
}

CPPUNIT_TEST_FIXTURE(WinTest, testFrameDestroyedInSentMessage)
{
    ScopedVclPtrInstance<WorkWindow> pWindow(nullptr, WB_STDWORK);
    static vcl::Window* s_pWindow;
    s_pWindow = pWindow.get();
    static WNDPROC s_pFrameWndProc;
    static LONG_PTR s_nFrameOfDestroyedWindow;
    WNDPROC pTestWndProc = [](HWND hWnd, UINT nMsg, WPARAM wParam, LPARAM lParam) -> LRESULT {
        if (nMsg == WM_SETTINGCHANGE && !s_pWindow->isDisposed())
        {
            s_pWindow->disposeOnce(); // destroys the frame and its window
            s_nFrameOfDestroyedWindow = GetWindowLongPtrW(hWnd, GWLP_USERDATA); // the WinSalFrame
        }
        return CallWindowProcW(s_pFrameWndProc, hWnd, nMsg, wParam, lParam);
    };

    const HWND hWnd = pWindow->GetSystemData()->hWnd;
    s_pFrameWndProc = reinterpret_cast<WNDPROC>(
        SetWindowLongPtrW(hWnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(pTestWndProc)));

    // From another thread, like the system's notification when the workstation is locked
    std::thread aSender([hWnd] { SendMessageW(hWnd, WM_SETTINGCHANGE, 0, 0); });
    HANDLE hSender = aSender.native_handle();
    while (MsgWaitForMultipleObjects(1, &hSender, FALSE, INFINITE, QS_SENDMESSAGE)
           == WAIT_OBJECT_0 + 1)
    {
        MSG aMsg;
        PeekMessageW(&aMsg, nullptr, 0, 0, PM_NOREMOVE); // handles the sent message
    }
    aSender.join();

    CPPUNIT_ASSERT(pWindow->isDisposed());
    // Without the fix, this failed: the destroyed window still gave the deleted frame, which the
    // WM_SETTINGCHANGE handler then used
    CPPUNIT_ASSERT_EQUAL(LONG_PTR(0), s_nFrameOfDestroyedWindow);
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
