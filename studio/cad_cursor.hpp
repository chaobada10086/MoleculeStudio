#pragma once
#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <map>
#include <tuple>
#include <vector>

// Cached native Windows HCURSOR for CAD crosshair modes (1 = crosshair + pickbox, 2 = crosshair).
// Hardware/DWM composited directly at the exact pointer hotspot with zero frame lag, jitter,
// afterimages, or snap-position pull.
static HCURSOR cadPointer(int mode, UINT dpi, bool darkCanvas) {
    if (mode != 1 && mode != 2) return LoadCursorW(0, MAKEINTRESOURCEW(32512));
    struct Cache {
        std::map<std::tuple<int, UINT, bool>, HCURSOR> values;
        ~Cache() {
            for (auto& item : values) {
                if (item.second) DestroyCursor(item.second);
            }
        }
    };
    static Cache cache;
    const UINT d = dpi ? dpi : 96;
    const auto key = std::make_tuple(mode, d, darkCanvas);
    auto found = cache.values.find(key);
    if (found != cache.values.end()) {
        return found->second ? found->second : LoadCursorW(0, MAKEINTRESOURCEW(32515));
    }

    const int stroke = (d >= 168) ? 2 : 1;
    // Reduced by ~1/3 from previous 97-dip halfArm (195px span -> 129px span at 96 DPI),
    // clamped so the full bitmap (with 1px contrast fringe) never exceeds 256x256.
    const int halfArm = std::max(32, std::min(126, MulDiv(64, int(d), 96)));
    const int halfBox = std::max(3, MulDiv(4, int(d), 96));
    const int size = halfArm * 2 + stroke + 2;
    const int x0 = 1 + halfArm, x1 = x0 + stroke;
    const int y0 = 1 + halfArm, y1 = y0 + stroke;
    const int hotX = x0 + stroke / 2;
    const int hotY = y0 + stroke / 2;

    std::vector<uint8_t> core(size_t(size) * size_t(size), 0);
    auto mark = [&](int l, int t, int r, int b) {
        l = std::max(1, l); t = std::max(1, t);
        r = std::min(size - 1, r); b = std::min(size - 1, b);
        for (int y = t; y < b; ++y) {
            uint8_t* row = &core[size_t(y) * size_t(size)];
            for (int x = l; x < r; ++x) row[x] = 1;
        }
    };

    if (mode == 1) {
        const int bx0 = x0 - halfBox, bx1 = x1 + halfBox;
        const int by0 = y0 - halfBox, by1 = y1 + halfBox;
        mark(bx0, by0, bx1, by0 + stroke);
        mark(bx0, by1 - stroke, bx1, by1);
        mark(bx0, by0 + stroke, bx0 + stroke, by1 - stroke);
        mark(bx1 - stroke, by0 + stroke, bx1, by1 - stroke);
        mark(1, y0, bx0, y1);
        mark(bx1, y0, size - 1, y1);
        mark(x0, 1, x1, by0);
        mark(x0, by1, x1, size - 1);
    } else {
        mark(1, y0, size - 1, y1);
        mark(x0, 1, x1, size - 1);
    }

    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = size;
    bmi.bmiHeader.biHeight = -size; // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HDC screen = GetDC(nullptr);
    HBITMAP colorBmp = CreateDIBSection(screen, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, screen);
    if (!colorBmp || !bits) {
        if (colorBmp) DeleteObject(colorBmp);
        cache.values[key] = nullptr;
        return LoadCursorW(0, MAKEINTRESOURCEW(32515));
    }

    auto packPremul = [](uint8_t r, uint8_t g, uint8_t b, uint8_t a) -> uint32_t {
        const uint32_t pr = (uint32_t(r) * a + 127) / 255;
        const uint32_t pg = (uint32_t(g) * a + 127) / 255;
        const uint32_t pb = (uint32_t(b) * a + 127) / 255;
        return (uint32_t(a) << 24) | (pr << 16) | (pg << 8) | pb;
    };
    const uint32_t corePx = darkCanvas ? packPremul(242, 246, 250, 255) : packPremul(24, 28, 34, 255);
    const uint32_t fringePx = darkCanvas ? packPremul(14, 18, 24, 110) : packPremul(255, 255, 255, 132);

    uint32_t* dst = static_cast<uint32_t*>(bits);
    const size_t maskStride = size_t(((size + 15) / 16) * 2);
    std::vector<uint8_t> maskBits(maskStride * size_t(size), 0xFF);

    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const size_t idx = size_t(y) * size_t(size) + size_t(x);
            uint32_t px = 0;
            if (core[idx]) {
                px = corePx;
            } else {
                const bool adj =
                    (x > 0 && core[idx - 1]) ||
                    (x + 1 < size && core[idx + 1]) ||
                    (y > 0 && core[idx - size_t(size)]) ||
                    (y + 1 < size && core[idx + size_t(size)]);
                if (adj) px = fringePx;
            }
            dst[idx] = px;
            if (px != 0) {
                maskBits[size_t(y) * maskStride + size_t(x / 8)] &= uint8_t(~(0x80u >> (x & 7)));
            }
        }
    }

    HBITMAP maskBmp = CreateBitmap(size, size, 1, 1, maskBits.data());
    HCURSOR cursor = nullptr;
    if (maskBmp) {
        ICONINFO info = {};
        info.fIcon = FALSE;
        info.xHotspot = DWORD(hotX);
        info.yHotspot = DWORD(hotY);
        info.hbmMask = maskBmp;
        info.hbmColor = colorBmp;
        cursor = HCURSOR(CreateIconIndirect(&info));
        DeleteObject(maskBmp);
    }
    DeleteObject(colorBmp);
    cache.values[key] = cursor;
    return cursor ? cursor : LoadCursorW(0, MAKEINTRESOURCEW(32515));
}
