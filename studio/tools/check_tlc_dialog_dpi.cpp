// Focused real-window regression for TlcDialog high-DPI opacity, alignment, and multi-DPI layout.
// Mirrors studio.cpp startup order (GdiplusStartup BEFORE SetProcessDpiAwarenessContext(PER_MONITOR_AWARE_V2))
// and verifies real WM_PAINT window-DC pixels (not just PrintWindow memory-DC output) across 100/125/150/175/200% DPI.
#define _WIN32_WINNT 0x0A00
#define WINVER 0x0A00
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include <commctrl.h>
#include <objidl.h>
#include <shellapi.h>
#include <gdiplus.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>
#include <algorithm>

#include "app_paths.hpp"
#include "ui_language.hpp"
#include "ui_native_language.hpp"
using namespace Gdiplus;
#include "ui_theme.hpp"

// Minimal stub for contextmenu::show referenced by tlc_dialog.hpp right-click menu.
namespace contextmenu {
enum Kind { TlcEditor = 0 };
inline int show(Kind, HMENU, UINT, int, int, int, HWND, const TPMPARAMS*) { return 0; }
}

#include "tlc_dialog.hpp"

namespace {

constexpr COLORREF kSentinelRgb = RGB(255, 0, 255);

struct Capture {
    int width = 0;
    int height = 0;
    std::vector<uint32_t> pixels; // 0xAARRGGBB (top-down)

    uint32_t at(int x, int y) const {
        if (x < 0 || y < 0 || x >= width || y >= height) return 0;
        return pixels[size_t(y) * size_t(width) + size_t(x)];
    }
    static bool isMagenta(uint32_t px) {
        int r = int((px >> 16) & 0xFFu);
        int g = int((px >> 8) & 0xFFu);
        int b = int(px & 0xFFu);
        return r > 235 && g < 20 && b > 235;
    }
    static bool isFooterGreen(uint32_t px) {
        int r = int((px >> 16) & 0xFFu);
        int g = int((px >> 8) & 0xFFu);
        int b = int(px & 0xFFu);
        return g > 135 && r < 70 && b < 105;
    }
};

// Pre-fill a real window's DC with sentinel magenta, trigger a real WM_PAINT (NOT PrintWindow),
// and capture the resulting window-DC pixels via BitBlt from GetDC(h).
// If the window paints via DPI-shrunk DrawImage(&buf, 0, 0) or fails to cover its client area opaquely,
// sentinel magenta pixels survive in the unpainted region.
Capture paintAndCaptureRealWindowDC(HWND h, bool includeChildren) {
    Capture cap;
    RECT rc = {};
    if (!h || !GetClientRect(h, &rc) || rc.right <= 0 || rc.bottom <= 0) return cap;
    cap.width = int(rc.right);
    cap.height = int(rc.bottom);

    HDC wdc = GetDC(h);
    if (!wdc) return cap;

    // Paint bright magenta sentinel directly into the real window DC (behind any children if clipped).
    HBRUSH sentinel = CreateSolidBrush(kSentinelRgb);
    FillRect(wdc, &rc, sentinel);
    DeleteObject(sentinel);
    ReleaseDC(h, wdc);

    // Force a real WM_PAINT cycle on the shown window (and optionally its children).
    RedrawWindow(h, nullptr, nullptr,
                 RDW_INVALIDATE | RDW_UPDATENOW | (includeChildren ? RDW_ALLCHILDREN : 0));

    // Read back the actual composited pixels from the real window DC.
    wdc = GetDC(h);
    if (!wdc) return cap;
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = cap.width;
    bi.bmiHeader.biHeight = -cap.height;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    HDC mem = CreateCompatibleDC(wdc);
    void* bits = nullptr;
    HBITMAP dib = CreateDIBSection(wdc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (mem && dib && bits) {
        HGDIOBJ old = SelectObject(mem, dib);
        BitBlt(mem, 0, 0, cap.width, cap.height, wdc, 0, 0, SRCCOPY);
        GdiFlush();
        cap.pixels.resize(size_t(cap.width) * size_t(cap.height));
        std::memcpy(cap.pixels.data(), bits, cap.pixels.size() * sizeof(uint32_t));
        SelectObject(mem, old);
    }
    if (dib) DeleteObject(dib);
    if (mem) DeleteDC(mem);
    ReleaseDC(h, wdc);
    return cap;
}

bool saveCapturePng(const Capture& cap, const std::wstring& path) {
    if (cap.width <= 0 || cap.height <= 0 || cap.pixels.empty()) return false;
    Bitmap bmp(cap.width, cap.height, cap.width * 4, PixelFormat32bppRGB,
               reinterpret_cast<BYTE*>(const_cast<uint32_t*>(cap.pixels.data())));
    UINT count = 0, bytes = 0;
    GetImageEncodersSize(&count, &bytes);
    if (!bytes) return false;
    std::vector<uint8_t> storage(bytes);
    auto* encoders = reinterpret_cast<ImageCodecInfo*>(storage.data());
    GetImageEncoders(count, bytes, encoders);
    for (UINT i = 0; i < count; ++i) {
        if (wcscmp(encoders[i].MimeType, L"image/png") == 0) {
            return bmp.Save(path.c_str(), &encoders[i].Clsid, nullptr) == Ok;
        }
    }
    return false;
}

int countMagenta(const Capture& cap, int x0, int y0, int x1, int y1) {
    x0 = std::max(0, x0); y0 = std::max(0, y0);
    x1 = std::min(cap.width, x1); y1 = std::min(cap.height, y1);
    int n = 0;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x)
            if (Capture::isMagenta(cap.at(x, y))) ++n;
    return n;
}

RECT childRectInDialog(HWND dlg, HWND child) {
    RECT r = {};
    GetWindowRect(child, &r);
    MapWindowPoints(nullptr, dlg, reinterpret_cast<POINT*>(&r), 2);
    return r;
}

struct AuditContext {
    std::wstring dumpPng;
    bool passed = false;
    std::string error;
};

bool checkSingleDpiState(HWND popup, TlcDialog* d, UINT expectedDpi, std::string& err) {
    RECT cr = {};
    GetClientRect(popup, &cr);
    int cw = int(cr.right), ch = int(cr.bottom);
    if (cw < 300 || ch < 220) {
        err = "dialog client area collapsed at DPI " + std::to_string(expectedDpi);
        return false;
    }
    if (std::abs(d->dpi - double(expectedDpi) / 96.0) > 0.02) {
        err = "dialog dpi mismatch: got " + std::to_string(d->dpi) + " expected " + std::to_string(double(expectedDpi) / 96.0);
        return false;
    }

    // 1. Real window-DC opacity & non-shrinking check on dialog + all custom painted children.
    auto checkOpaqueWindow = [&](HWND target, const char* name, bool children) -> bool {
        Capture cap = paintAndCaptureRealWindowDC(target, children);
        if (cap.width <= 0 || cap.height <= 0 || cap.pixels.empty()) {
            err = std::string("failed to capture real window DC for ") + name;
            return false;
        }
        int totalLeaked = countMagenta(cap, 0, 0, cap.width, cap.height);
        int brLeaked = countMagenta(cap, cap.width / 2, cap.height / 2, cap.width, cap.height);
        if (totalLeaked > 0 || brLeaked > 0) {
            err = std::string("sentinel magenta leaked in ") + name + " at DPI " + std::to_string(expectedDpi) +
                  " (total=" + std::to_string(totalLeaked) + ", bottomRight=" + std::to_string(brLeaked) +
                  ", size=" + std::to_string(cap.width) + "x" + std::to_string(cap.height) + ")";
            return false;
        }
        return true;
    };

    if (!checkOpaqueWindow(popup, "dialog", true)) return false;
    if (!checkOpaqueWindow(d->preview, "preview", false)) return false;
    if (!checkOpaqueWindow(d->laneStrip, "laneStrip", false)) return false;
    if (!checkOpaqueWindow(d->rfSlider, "rfSlider", false)) return false;
    if (!checkOpaqueWindow(GetDlgItem(popup, IDOK), "IDOK", false)) return false;
    if (!checkOpaqueWindow(GetDlgItem(popup, IDCANCEL), "IDCANCEL", false)) return false;
    if (!checkOpaqueWindow(GetDlgItem(popup, 204), "pill204", false)) return false;

    // 2. Real parent-vs-child pixel offset check on full dialog capture.
    Capture dlgCap = paintAndCaptureRealWindowDC(popup, true);
    int greenInFooter = 0, greenAboveFooter = 0;
    for (int y = 0; y < dlgCap.height; ++y) {
        for (int x = 0; x < std::min(dlgCap.width, d->px(80)); ++x) {
            if (Capture::isFooterGreen(dlgCap.at(x, y))) {
                if (y >= d->footerTopPx) ++greenInFooter;
                else ++greenAboveFooter;
            }
        }
    }
    if (greenInFooter < 6 || greenAboveFooter > 0) {
        err = "footer green dot misplaced at DPI " + std::to_string(expectedDpi) +
              " (inFooter=" + std::to_string(greenInFooter) + ", aboveFooter=" + std::to_string(greenAboveFooter) +
              ", footerTop=" + std::to_string(d->footerTopPx) + ", ch=" + std::to_string(ch) + ")";
        return false;
    }

    // 3. Preview checkerboard must cover BOTH top-left and bottom-right quadrants of d->preview.
    Capture prevCap = paintAndCaptureRealWindowDC(d->preview, false);
    auto hasCheckerIn = [&](int x0, int y0, int x1, int y1) {
        int light = 0, shade = 0;
        for (int y = std::max(1, y0); y < std::min(prevCap.height - 1, y1); ++y) {
            for (int x = std::max(1, x0); x < std::min(prevCap.width - 1, x1); ++x) {
                uint32_t px = prevCap.at(x, y) & 0xFFFFFFu;
                if (px == 0xFAFBFDu) ++light;
                else if (px == 0xF1F3F8u) ++shade;
            }
        }
        return light > 10 && shade > 10;
    };
    if (!hasCheckerIn(2, 2, prevCap.width / 3, prevCap.height / 3) ||
        !hasCheckerIn(prevCap.width * 2 / 3, prevCap.height * 2 / 3, prevCap.width - 2, prevCap.height - 2)) {
        err = "preview checkerboard does not cover full bottom-right area at DPI " + std::to_string(expectedDpi);
        return false;
    }

    // 4. Primary IDOK button must have accent pixels in its center and lower-right half.
    Capture okCap = paintAndCaptureRealWindowDC(GetDlgItem(popup, IDOK), false);
    int okCenterAccent = 0, okLowerRightAccent = 0;
    for (int y = okCap.height / 4; y < okCap.height * 3 / 4; ++y) {
        for (int x = okCap.width / 4; x < okCap.width * 3 / 4; ++x) {
            uint32_t px = okCap.at(x, y);
            int r = int((px >> 16) & 0xFFu), g = int((px >> 8) & 0xFFu), b = int(px & 0xFFu);
            if (b > r + 25 || g > r + 15) {
                ++okCenterAccent;
                if (x >= okCap.width / 2 && y >= okCap.height / 2) ++okLowerRightAccent;
            }
        }
    }
    if (okCenterAccent < 20 || okLowerRightAccent < 8) {
        err = "IDOK primary button fill shrunk/missing in lower-right at DPI " + std::to_string(expectedDpi);
        return false;
    }

    // 5. Verify every EDIT sits strictly inside its cached parent frame, and rfSlider doesn't overlap rfMinRect.
    struct EditFramePair { int id; RECT frame; const char* name; };
    EditFramePair pairs[] = {
        {212, d->laneEditFrame, "laneEdit"},
        {223, d->rfEditFrame, "rfEdit"},
        {203, d->diamEditFrame, "diamEdit"},
        {232, d->tailLenFrame, "tailLenEdit"},
        {233, d->tailOpFrame, "tailOpEdit"},
    };
    for (const auto& p : pairs) {
        HWND c = GetDlgItem(popup, p.id);
        if (!c || !IsWindowVisible(c)) continue;
        RECT r = childRectInDialog(popup, c);
        if (r.left < p.frame.left || r.right > p.frame.right || r.top < p.frame.top || r.bottom > p.frame.bottom) {
            err = std::string(p.name) + " outside parent frame at DPI " + std::to_string(expectedDpi);
            return false;
        }
    }
    if (d->rfSlider && IsWindowVisible(d->rfSlider)) {
        RECT sr = childRectInDialog(popup, d->rfSlider);
        if (sr.bottom > d->rfMinRect.top) {
            err = "rfSlider overlaps rfMinRect at DPI " + std::to_string(expectedDpi);
            return false;
        }
    }

    // 6. Verify all visible direct children stay within dialog client bounds and do not overlap siblings.
    const int visibleIds[] = {240, 212, 211, 222, 220, 221, 231, 230, 225, 223, 226, 241, 242, 203, 234, 243, 232, 244, 233, 204, 205, 206, 207, 208, IDCANCEL, IDOK};
    std::vector<std::pair<int, RECT>> placed;
    for (int id : visibleIds) {
        HWND c = GetDlgItem(popup, id);
        if (!c || !IsWindowVisible(c)) continue;
        RECT r = childRectInDialog(popup, c);
        if (r.left < 0 || r.top < 0 || r.right > cw || r.bottom > ch) {
            err = "child " + std::to_string(id) + " outside dialog client bounds at DPI " + std::to_string(expectedDpi);
            return false;
        }
        if (id != IDCANCEL && id != IDOK && r.bottom > d->footerTopPx) {
            err = "body child " + std::to_string(id) + " bleeds into footer at DPI " + std::to_string(expectedDpi);
            return false;
        }
        placed.push_back({id, r});
    }
    for (size_t i = 0; i < placed.size(); ++i) {
        for (size_t j = i + 1; j < placed.size(); ++j) {
            RECT inter = {};
            if (IntersectRect(&inter, &placed[i].second, &placed[j].second)) {
                err = "children " + std::to_string(placed[i].first) + " and " +
                      std::to_string(placed[j].first) + " overlap at DPI " + std::to_string(expectedDpi);
                return false;
            }
        }
    }

    // 7. Verify compact window fits strictly inside monitor work area.
    RECT wr = {};
    GetWindowRect(popup, &wr);
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(MonitorFromWindow(popup, MONITOR_DEFAULTTONEAREST), &mi)) {
        int ww = wr.right - wr.left, wh = wr.bottom - wr.top;
        int workW = mi.rcWork.right - mi.rcWork.left, workH = mi.rcWork.bottom - mi.rcWork.top;
        if (ww > workW || wh > workH) {
            err = "dialog window (" + std::to_string(ww) + "x" + std::to_string(wh) +
                  ") exceeds monitor work area (" + std::to_string(workW) + "x" + std::to_string(workH) + ")";
            return false;
        }
    }
    return true;
}

LRESULT CALLBACK ownerProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT rc; GetClientRect(h, &rc);
        HBRUSH br = CreateSolidBrush(kSentinelRgb);
        FillRect(dc, &rc, br);
        DeleteObject(br);
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProcW(h, msg, w, l);
}

} // namespace

int main(int argc, char** argv) {
    std::wstring dumpPng;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::string(argv[i]) == "--dump") {
            int n = MultiByteToWideChar(CP_UTF8, 0, argv[i + 1], -1, nullptr, 0);
            dumpPng.resize(size_t(std::max(0, n - 1)));
            if (n > 1) MultiByteToWideChar(CP_UTF8, 0, argv[i + 1], -1, &dumpPng[0], n);
        }
    }

    // EXACT real-app startup order from studio/studio.cpp:5119-5122!
    studio_i18n::buttonStyler() = studio_ui::styleNativeButton;
    ULONG_PTR token = 0;
    GdiplusStartupInput gi;
    GdiplusStartup(&token, &gi, nullptr);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    studio_i18n::DialogHook dialogHook;

    int exitCode = 1;
    {
        WNDCLASSW wc = {};
        wc.lpfnWndProc = ownerProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"TlcDpiRegressionOwner";
        RegisterClassW(&wc);

        // Show a bright magenta owner window behind the modal dialog to catch any see-through.
        HWND owner = CreateWindowExW(0, L"TlcDpiRegressionOwner", L"Owner",
                                     WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                                     60, 40, 1200, 820, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        UpdateWindow(owner);

        AuditContext ctx;
        ctx.dumpPng = dumpPng;
        SetPropW(owner, L"tlc.dpi.ctx", &ctx);

        UINT_PTR timer = SetTimer(owner, 9901, 60, [](HWND ownerWnd, UINT, UINT_PTR tid, DWORD) {
            HWND popup = GetWindow(ownerWnd, GW_ENABLEDPOPUP);
            if (!popup || popup == ownerWnd || !GetDlgItem(popup, 220)) return;
            KillTimer(ownerWnd, tid);

            auto* ctx = reinterpret_cast<AuditContext*>(GetPropW(ownerWnd, L"tlc.dpi.ctx"));
            auto* d = reinterpret_cast<TlcDialog*>(GetWindowLongPtrW(popup, DWLP_USER));
            if (!ctx || !d) {
                PostMessageW(popup, WM_COMMAND, IDCANCEL, 0);
                return;
            }

            // Wait for initial show + paint at actual native monitor DPI.
            UpdateWindow(popup);
            UINT nativeDpi = GetDpiForWindow(popup);
            if (!nativeDpi) nativeDpi = 96;

            bool ok = checkSingleDpiState(popup, d, nativeDpi, ctx->error);
            if (ok && !ctx->dumpPng.empty()) {
                Capture cap = paintAndCaptureRealWindowDC(popup, true);
                saveCapturePng(cap, ctx->dumpPng);
            }

            // Sweep all realistic DPIs: 100%, 125%, 150%, 175%, 200% via real WM_DPICHANGED!
            const UINT testDpis[] = {96, 120, 144, 168, 192};
            MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
            GetMonitorInfoW(MonitorFromWindow(popup, MONITOR_DEFAULTTONEAREST), &mi);
            int workW = mi.rcWork.right - mi.rcWork.left;
            int workH = mi.rcWork.bottom - mi.rcWork.top;

            for (UINT dpi : testDpis) {
                if (!ok) break;
                RECT desired = {0, 0, int(std::lround(860.0 * dpi / 96.0)), int(std::lround(588.0 * dpi / 96.0))};
                AdjustWindowRectExForDpi(&desired, DWORD(GetWindowLongPtrW(popup, GWL_STYLE)), FALSE,
                                         DWORD(GetWindowLongPtrW(popup, GWL_EXSTYLE)), dpi);
                int w = std::min(int(desired.right - desired.left), std::max(400, workW - 48));
                int h = std::min(int(desired.bottom - desired.top), std::max(320, workH - 48));
                RECT suggested = {mi.rcWork.left + 20, mi.rcWork.top + 20,
                                  mi.rcWork.left + 20 + w, mi.rcWork.top + 20 + h};
                SendMessageW(popup, WM_DPICHANGED, MAKEWPARAM(dpi, dpi), reinterpret_cast<LPARAM>(&suggested));
                ok = checkSingleDpiState(popup, d, dpi, ctx->error);
            }

            // Also verify narrow/short resize (triggers left-panel scroll without footer bleed).
            if (ok) {
                RECT smallDesired = {0, 0, int(std::lround(660.0 * nativeDpi / 96.0)), int(std::lround(470.0 * nativeDpi / 96.0))};
                AdjustWindowRectExForDpi(&smallDesired, DWORD(GetWindowLongPtrW(popup, GWL_STYLE)), FALSE,
                                         DWORD(GetWindowLongPtrW(popup, GWL_EXSTYLE)), nativeDpi);
                int w = std::min(int(smallDesired.right - smallDesired.left), std::max(400, workW - 48));
                int h = std::min(int(smallDesired.bottom - smallDesired.top), std::max(320, workH - 48));
                RECT suggested = {mi.rcWork.left + 20, mi.rcWork.top + 20,
                                  mi.rcWork.left + 20 + w, mi.rcWork.top + 20 + h};
                SendMessageW(popup, WM_DPICHANGED, MAKEWPARAM(nativeDpi, nativeDpi), reinterpret_cast<LPARAM>(&suggested));
                ok = checkSingleDpiState(popup, d, nativeDpi, ctx->error);
            }

            ctx->passed = ok;
            PostMessageW(popup, WM_COMMAND, IDCANCEL, 0);
        });

        TlcDialog dialog;
        dialog.editing = true;
        dialog.value.showRf = true;
        dialog.show(owner);
        KillTimer(owner, timer);
        RemovePropW(owner, L"tlc.dpi.ctx");
        DestroyWindow(owner);

        if (ctx.passed) {
            printf("PASS: real-window TlcDialog opacity, alignment, and 100/125/150/175/200%% DPI checks passed.\n");
            exitCode = 0;
        } else {
            fprintf(stderr, "FAIL: %s\n", ctx.error.empty() ? "unknown failure" : ctx.error.c_str());
            exitCode = 2;
        }
    }

    studio_ui::clearFonts();
    GdiplusShutdown(token);
    return exitCode;
}
