#define _WIN32_WINNT 0x0A00
#define WINVER 0x0A00
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>
#include <commctrl.h>
#include <richedit.h>
#include <objidl.h>
#include <gdiplus.h>
#include "app_paths.hpp"
#include "ui_language.hpp"
#include "ui_native_language.hpp"
using namespace Gdiplus;
#include "ui_theme.hpp"
#include "canvas_scroll.hpp"
#include "canvas_scroll_geometry.hpp"

namespace studio_ui {
namespace {

constexpr wchar_t kCanvasScrollAnchorProp[] = L"MS.Canvas.Scroll.Anchor";

LRESULT CALLBACK canvasScrollProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR) {
    if (m == WM_NCDESTROY) RemoveWindowSubclass(h, canvasScrollProc, id);
    if (m == WM_ERASEBKGND) return 1;
    if (m != WM_PAINT && m != WM_PRINTCLIENT && m != WM_LBUTTONDOWN && m != WM_LBUTTONDBLCLK &&
        m != WM_LBUTTONUP && m != WM_MOUSEMOVE && m != WM_MOUSELEAVE && m != WM_CAPTURECHANGED &&
        m != WM_CANCELMODE)
        return DefSubclassProc(h, m, w, l);

    RECT rc = {};
    GetClientRect(h, &rc);
    const bool vert = (GetWindowLongW(h, GWL_STYLE) & SBS_VERT) != 0;
    const int size = vert ? rc.right : rc.bottom;
    const int length = vert ? rc.bottom : rc.right;
    SCROLLINFO si = {};
    si.cbSize = sizeof(si);
    si.fMask = SIF_ALL;
    GetScrollInfo(h, SB_CTL, &si);

    const auto layout = computeCanvasScrollLayout(size, length, si.nMin, si.nMax, int(si.nPage), si.nPos);
    const int at = short(vert ? HIWORD(l) : LOWORD(l));
    const bool held = GetCapture() == h && GetPropW(h, kCanvasScrollAnchorProp);
    auto send = [&](int pos) {
        SendMessageW(
            GetParent(h),
            canvasScrollMessage,
            vert ? SB_VERT : SB_HORZ,
            canvasScrollClampPosition(layout, pos));
    };

    if (m == WM_PAINT || m == WM_PRINTCLIENT) {
        PAINTSTRUCT ps = {};
        HDC dc = m == WM_PAINT ? BeginPaint(h, &ps) : (HDC)w;
        {
            HDC mem = CreateCompatibleDC(dc);
            HBITMAP surface = mem ? CreateCompatibleBitmap(dc, rc.right, rc.bottom) : nullptr;
            HGDIOBJ prev = surface ? SelectObject(mem, surface) : nullptr;
            {
                Graphics g(surface ? mem : dc);
                g.SetSmoothingMode(SmoothingModeAntiAlias);
                auto palette = dialogPalette();
                auto track = night() ? palette.rail : palette.frame;
                SolidBrush bg(track);
                g.FillRectangle(&bg, 0, 0, int(rc.right), int(rc.bottom));
                if (layout.visible()) {
                    const bool hot = held || pointerOver(h);
                    // Keep the full control hittable even when the thumb is narrow.
                    float width = 0.f, pad = 0.f;
                    canvasScrollThumbCrossAxis(size, held, hot, width, pad);
                    RectF bar = vert
                        ? RectF(pad, float(layout.begin), width, float(layout.span))
                        : RectF(float(layout.begin), pad, float(layout.span), width);
                    const auto ink = night() ? Color(200, 207, 216) : Color(82, 92, 105);
                    round(g, bar, width * .48f, mix(track, ink, held ? .92 : hot ? .68 : .38));
                }
            }
            if (surface) {
                BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
                SelectObject(mem, prev);
                DeleteObject(surface);
            }
            if (mem) DeleteDC(mem);
        }
        if (m == WM_PAINT) EndPaint(h, &ps);
        return 0;
    }

    if (m == WM_LBUTTONDOWN || m == WM_LBUTTONDBLCLK) {
        if (!layout.draggable()) return 0;
        const int grab = canvasScrollGrabOffset(layout, at);
        SetPropW(h, kCanvasScrollAnchorProp, (HANDLE)(INT_PTR)(1 + grab));
        SetCapture(h);
        if (!layout.hitsThumb(at)) send(canvasScrollPositionAt(layout, at, grab));
    } else if (m == WM_MOUSEMOVE || m == WM_LBUTTONUP) {
        if (!held) {
            TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, h, 0};
            TrackMouseEvent(&t);
        }
        // Capture changes can post a hover packet with stale coordinates.
        if (held && m == WM_MOUSEMOVE && !(w & MK_LBUTTON)) return 0;
        if (held && layout.travel > 0) {
            const int offset = int((INT_PTR)GetPropW(h, kCanvasScrollAnchorProp)) - 1;
            send(canvasScrollPositionAt(layout, at, offset));
        }
        if (m == WM_LBUTTONUP && held) {
            RemovePropW(h, kCanvasScrollAnchorProp);
            ReleaseCapture();
        } else if (held) {
            return 0;
        }
    } else if (m != WM_MOUSELEAVE) {
        RemovePropW(h, kCanvasScrollAnchorProp);
        if (held) ReleaseCapture();
    }
    InvalidateRect(h, nullptr, FALSE);
    return 0;
}

} // namespace

void styleCanvasScroll(HWND h) {
    if (h) SetWindowSubclass(h, canvasScrollProc, 0x66b, 0);
}

} // namespace studio_ui
