#ifndef STUDIO_TLC_DIALOG_HPP
#define STUDIO_TLC_DIALOG_HPP
#include "tlc_preferences.hpp"
#include <cwctype>
#include <iomanip>

struct TlcDialog {
    studio_tlc::Preferences value;
    r62::experimental::PlateFigure figure;
    r62::experimental::PlateFrame frame = r62::experimental::PlateFrame(
        r62::core::Vec2(), r62::core::Vec2(70, 0), r62::core::Vec2(0, 100));
    bool editing = false, updating = false, dragging = false, prepared = false, initialized = false;
    ULONGLONG lastPreviewDragFrame = 0;
    bool rfDirty = false, diameterDirty = false, tailDirty = false;
    bool diameterSelectedOnly = false;
    bool renamingLane = false;
    uint32_t laneId = 0, spotId = 0, renameLaneId = 0;
    std::string renameLaneBackup;
    HFONT font = 0, fontBold = 0, fontSmall = 0, fontMono = 0;
    HBRUSH whiteBrush = 0, cardBrush = 0, panelBrush = 0, disabledBrush = 0;
    double dpi = 1.0;
    HWND hwnd = 0, preview = 0, laneStrip = 0;
    HWND rfSlider = 0, diamSlider = 0, tailLenSlider = 0, tailOpSlider = 0;

    // Responsive layout & scroll state (all controls remain direct children of hwnd).
    int leftScrollY = 0;
    int leftMaxScroll = 0;
    int leftWidthPx = 0;
    int footerTopPx = 0;
    int bodyBottomPx = 0;

    // Visual rectangles cached in dialog client pixels for painting cards/headers/edit frames.
    RECT laneHeaderRect = {}, spotHeaderRect = {}, propsCardRect = {};
    RECT laneEditFrame = {}, rfEditFrame = {}, diamEditFrame = {}, tailLenFrame = {}, tailOpFrame = {};
    RECT previewHeaderRect = {}, previewHintRect = {}, footerRect = {};
    RECT segTrackRect = {};
    RECT rfLabelRect = {}, rfMinRect = {}, rfMaxRect = {};
    RECT diamLabelRect = {}, diamUnitRect = {};
    RECT tailDividerRect = {}, tailToggleLabelRect = {}, tailLenLabelRect = {}, tailOpLabelRect = {};

    // Lane strip layout cache (in laneStrip client coordinates).
    struct ChipLayout {
        uint32_t laneId = 0;
        size_t index = 0;
        bool isAdd = false;
        Gdiplus::RectF rect;
    };
    std::vector<ChipLayout> chips;
    int chipScrollY = 0;
    int chipContentH = 0;
    int chipHoverIndex = -1;
    bool chipTracking = false;

    // Preview hover state.
    uint32_t hoverSpotId = 0;
    int hoverLaneLabelIndex = -1;
    bool previewTracking = false;

    static std::wstring wide(const std::string& text) {
        int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), 0, 0);
        std::wstring result(size_t(n), L' ');
        if (n) MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), &result[0], n);
        return result;
    }
    static std::string utf8(const std::wstring& text) {
        int n = WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), 0, 0, 0, 0);
        std::string result(size_t(n), ' ');
        if (n) WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), &result[0], n, 0, 0);
        return result;
    }
    int px(double v) const { return int(std::lround(v * dpi)); }
    float pf(double v) const { return float(v * dpi); }

    static void safeRoundPath(Gdiplus::GraphicsPath& path, Gdiplus::RectF r, float radius) {
        if (r.Width <= 0.5f || r.Height <= 0.5f) return;
        float rad = std::max(0.f, std::min(radius, std::min(r.Width, r.Height) * 0.49f));
        if (rad < 0.5f) {
            path.AddRectangle(r);
            return;
        }
        studio_ui::roundPath(path, r, rad);
    }

    static void safeRoundFill(Gdiplus::Graphics& g, Gdiplus::RectF r, float radius, Gdiplus::Color fill) {
        if (r.Width <= 0.5f || r.Height <= 0.5f) return;
        Gdiplus::GraphicsPath path;
        safeRoundPath(path, r, radius);
        Gdiplus::SolidBrush br(fill);
        g.FillPath(&br, &path);
    }

    // Opaque 1:1 device-pixel offscreen paint helper.
    // Renders into a 32bpp top-down DIBSection wrapped as PixelFormat32bppRGB with UnitPixel,
    // then blits with BitBlt(SRCCOPY). Completely immune to GDI+ Graphics(windowDC) vs Bitmap DPI mismatch.
    template <typename DrawFn>
    static void paintOpaqueSurface(HDC targetDC, int dstX, int dstY, int width, int height,
                                   Gdiplus::Color clearColor, DrawFn&& drawFn) {
        if (!targetDC || width <= 0 || height <= 0) return;
        using namespace Gdiplus;
        BITMAPINFO info = {};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = width;
        info.bmiHeader.biHeight = -height;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;

        HDC memDC = CreateCompatibleDC(targetDC);
        void* bits = nullptr;
        HBITMAP dib = memDC ? CreateDIBSection(targetDC, &info, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
        if (memDC && dib && bits) {
            HGDIOBJ oldBmp = SelectObject(memDC, dib);
            if (oldBmp && oldBmp != HGDI_ERROR) {
                {
                    Bitmap bmp(width, height, width * 4, PixelFormat32bppRGB, static_cast<BYTE*>(bits));
                    bmp.SetResolution(96.f, 96.f);
                    Graphics g(&bmp);
                    g.SetPageUnit(UnitPixel);
                    g.SetSmoothingMode(SmoothingModeAntiAlias);
                    g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
                    g.Clear(clearColor);
                    drawFn(g);
                }
                GdiFlush();
                BitBlt(targetDC, dstX, dstY, width, height, memDC, 0, 0, SRCCOPY);
                SelectObject(memDC, oldBmp);
            }
            DeleteObject(dib);
            DeleteDC(memDC);
            return;
        }
        if (dib) DeleteObject(dib);
        if (memDC) DeleteDC(memDC);

        // Fallback with explicit 1:1 UnitPixel DrawImage (never 3-arg DPI-scaled).
        Bitmap fallback(width, height, PixelFormat32bppRGB);
        fallback.SetResolution(96.f, 96.f);
        {
            Graphics g(&fallback);
            g.SetPageUnit(UnitPixel);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
            g.Clear(clearColor);
            drawFn(g);
        }
        Graphics screen(targetDC);
        screen.SetPageUnit(UnitPixel);
        screen.DrawImage(&fallback, Rect(dstX, dstY, width, height), 0, 0, width, height, UnitPixel);
    }

    std::wstring defaultLaneTitle(size_t index) const {
        return studio_i18n::tr(L"样品") + L" " + std::to_wstring(index + 1);
    }
    std::wstring laneDisplayText(size_t index) const {
        if (index >= figure.lanes.size()) return L"";
        if (!figure.lanes[index].label.empty()) return wide(figure.lanes[index].label);
        return defaultLaneTitle(index);
    }
    int laneIndexById(uint32_t id) const {
        for (size_t i = 0; i < figure.lanes.size(); ++i)
            if (figure.lanes[i].id == id) return int(i);
        return -1;
    }

    std::wstring text(int id) const {
        HWND c = GetDlgItem(hwnd, id);
        if (!c) return L"";
        int length = studio_i18n::getWindowTextLength(c);
        std::vector<wchar_t> buffer(size_t(length) + 1);
        studio_i18n::getDlgItemText(hwnd, id, buffer.data(), int(buffer.size()));
        return buffer.data();
    }

    void prepare() {
        if (!prepared) {
            figure = studio_tlc::create(frame);
            prepared = true;
        }
        studio_tlc::assignUnowned(figure);
        if (!laneId && !figure.lanes.empty()) laneId = figure.lanes.front().id;
        if (auto spot = r62::experimental::findSpot(figure, spotId)) laneId = spot->laneId;
    }

    void number(int id, double val, int decimals = 2) {
        wchar_t buffer[48];
        swprintf(buffer, 48, L"%.*f", decimals, val);
        studio_i18n::setDlgItemText(hwnd, id, buffer);
    }

    bool readNumber(int id, double min, double max, double* result, bool report) {
        auto input = text(id);
        wchar_t* end = 0;
        double val = wcstod(input.c_str(), &end);
        while (end && iswspace(*end)) ++end;
        if (input.empty() || end == input.c_str() || !end || *end || !std::isfinite(val) || val < min || val > max) {
            if (report) {
                studio_i18n::messageBox(
                    hwnd,
                    id == 223 ? L"Rf 请输入 0–1 之间的数值，例如 0.35。" :
                    id == 202 ? L"当前样品的斑点数请输入 0–30 的整数。" :
                    id == 232 ? L"拖尾长度请输入 0–80% 的数值。" :
                    id == 233 ? L"拖尾不透明度请输入 0–100% 的数值。" :
                                L"斑点直径请输入 1–16 磅。",
                    L"薄层板", MB_OK | MB_ICONINFORMATION);
                SetFocus(GetDlgItem(hwnd, id));
                studio_i18n::sendDlgItemMessage(hwnd, id, EM_SETSEL, 0, -1);
            }
            return false;
        }
        *result = val;
        return true;
    }

    double activeSpotDiameter() const {
        if (diameterSelectedOnly) {
            if (auto spot = r62::experimental::findSpot(figure, spotId)) {
                return std::max(1.0, std::min(16.0, 2.0 * spot->radiusU * frame.halfWidth()));
            }
        }
        return std::max(1.0, std::min(16.0, value.diameter));
    }

    bool commitRf(bool report) {
        if (!rfDirty) return true;
        auto spot = r62::experimental::mutableSpot(&figure, spotId);
        if (!spot) {
            rfDirty = false;
            return true;
        }
        double rf = 0;
        if (!readNumber(223, 0, 1, &rf, report)) return false;
        studio_tlc::setRf(figure, *spot, rf);
        rfDirty = false;
        return true;
    }

    void updateLaneName() {
        auto lane = r62::experimental::mutableLane(&figure, laneId);
        if (lane) lane->label = utf8(text(212));
    }

    void syncHiddenCombo() {
        HWND combo = GetDlgItem(hwnd, 201);
        if (!combo) return;
        bool prev = updating;
        updating = true;
        studio_i18n::sendMessage(combo, CB_RESETCONTENT, 0, 0);
        int selected = 0;
        for (size_t i = 0; i < figure.lanes.size(); ++i) {
            const auto& lane = figure.lanes[i];
            auto count = studio_tlc::spotsIn(figure, lane.id).size();
            auto label = L"样品 " + std::to_wstring(i + 1);
            if (!lane.label.empty()) label += L" · " + wide(lane.label);
            label += L"（" + std::to_wstring(count) + L" 点）";
            studio_i18n::sendMessage(combo, CB_ADDSTRING, 0, (LPARAM)label.c_str());
            if (lane.id == laneId) selected = int(i);
        }
        studio_i18n::sendMessage(combo, CB_SETCURSEL, selected, 0);
        updating = prev;
    }

    bool applyDiameter(double diameter) {
        if (diameter < 1.0 || diameter > 16.0) return false;
        for (auto& spot : figure.spots) {
            if (!diameterSelectedOnly || spot.id == spotId)
                studio_tlc::resizeSpots(spot, frame, diameter);
        }
        value.diameter = diameter;
        diameterDirty = false;
        return true;
    }

    bool applyTail(bool report) {
        if (!spotId) {
            tailDirty = false;
            return true;
        }
        double length = 0, opacity = 0;
        if (!readNumber(232, 0, 80, &length, report) || !readNumber(233, 0, 100, &opacity, report))
            return false;
        const bool enabled = IsDlgButtonChecked(hwnd, 234) == BST_CHECKED;
        const double lenV = enabled ? length * 0.02 : 0.0;
        const double op = opacity * 0.01;
        if (tailDirty && !diameterSelectedOnly) {
            for (auto& s : figure.spots) {
                s.tailLengthV = lenV;
                s.tailOpacity = op;
            }
        } else if (auto spot = r62::experimental::mutableSpot(&figure, spotId)) {
            spot->tailLengthV = lenV;
            spot->tailOpacity = op;
        }
        tailDirty = false;
        return true;
    }

    bool commit(bool report = true) {
        if (!commitRf(report)) return false;
        double count = 0, diameter = 0;
        if (!readNumber(202, 0, 30, &count, report) || count != std::floor(count) ||
            !readNumber(203, 1, 16, &diameter, report))
            return false;
        updateLaneName();
        studio_tlc::setSpotCount(figure, frame, laneId, int(count), diameter);
        if (diameterDirty || std::abs(value.diameter - diameter) > 1e-8) {
            applyDiameter(diameter);
        }
        if (!applyTail(report)) return false;
        figure.showLaneBorders = IsDlgButtonChecked(hwnd, 204) == BST_CHECKED;
        figure.originDefined = IsDlgButtonChecked(hwnd, 205) == BST_CHECKED;
        figure.frontDefined = IsDlgButtonChecked(hwnd, 206) == BST_CHECKED;
        value.showRf = IsDlgButtonChecked(hwnd, 207) == BST_CHECKED;
        return true;
    }

    void beginLaneRename(uint32_t targetLaneId) {
        if (!targetLaneId) return;
        if (targetLaneId != laneId) {
            if (!commit(false)) return;
            laneId = targetLaneId;
            spotId = 0;
            refresh(true);
        }
        auto lane = r62::experimental::findLane(figure, laneId);
        if (!lane) return;
        renamingLane = true;
        renameLaneId = laneId;
        renameLaneBackup = lane->label;
        if (leftScrollY > 0) {
            leftScrollY = 0;
            layout();
        }
        HWND edit = GetDlgItem(hwnd, 212);
        if (edit) {
            SetFocus(edit);
            SendMessageW(edit, EM_SETSEL, 0, -1);
        }
        InvalidateRect(hwnd, &laneEditFrame, FALSE);
        if (laneStrip) InvalidateRect(laneStrip, nullptr, FALSE);
        if (preview) InvalidateRect(preview, nullptr, FALSE);
    }

    void finishLaneRename(bool accept) {
        if (!renamingLane) return;
        auto lane = r62::experimental::mutableLane(&figure, renameLaneId ? renameLaneId : laneId);
        if (accept) {
            updateLaneName();
        } else if (lane) {
            lane->label = renameLaneBackup;
            bool prev = updating;
            updating = true;
            studio_i18n::setDlgItemText(hwnd, 212, wide(lane->label).c_str());
            updating = prev;
        }
        renamingLane = false;
        renameLaneId = 0;
        syncHiddenCombo();
        recomputeChips();
        if (laneStrip) InvalidateRect(laneStrip, nullptr, FALSE);
        if (preview) InvalidateRect(preview, nullptr, FALSE);
        InvalidateRect(hwnd, &laneEditFrame, FALSE);
        if (preview && GetFocus() == GetDlgItem(hwnd, 212)) SetFocus(preview);
    }

    // Slider helper messages (custom slider control).
    enum {
        WM_TLC_SLIDER_SET = WM_APP + 21,
        WM_TLC_SLIDER_GET = WM_APP + 22
    };
    struct SliderState {
        TlcDialog* dialog = nullptr;
        int id = 0;
        double minVal = 0.0;
        double maxVal = 1.0;
        double val = 0.5;
        bool dragging = false;
        bool hovered = false;
        bool tracking = false;
        bool muted = false;
        ULONGLONG lastDragFrame = 0;
    };

    void setSliderValue(HWND slider, double v, bool muted = false) {
        if (!slider) return;
        auto* st = reinterpret_cast<SliderState*>(GetWindowLongPtrW(slider, GWLP_USERDATA));
        if (!st) return;
        double clamped = std::max(st->minVal, std::min(st->maxVal, v));
        if (std::abs(st->val - clamped) > 1e-9 || st->muted != muted) {
            st->val = clamped;
            st->muted = muted;
            InvalidateRect(slider, nullptr, FALSE);
        }
    }

    void syncSlidersFromState() {
        auto spot = r62::experimental::findSpot(figure, spotId);
        if (spot) {
            setSliderValue(rfSlider, studio_tlc::rf(figure, *spot), false);
            bool tailOn = IsDlgButtonChecked(hwnd, 234) == BST_CHECKED;
            double lenPct = 0, opPct = 30;
            if (!readNumber(232, 0, 80, &lenPct, false)) lenPct = spot->tailLengthV * 50.0;
            if (!readNumber(233, 0, 100, &opPct, false)) opPct = spot->tailOpacity * 100.0;
            setSliderValue(tailLenSlider, lenPct, !tailOn);
            setSliderValue(tailOpSlider, opPct, !tailOn);
        } else {
            setSliderValue(rfSlider, 0.5, true);
            setSliderValue(tailLenSlider, 0.0, true);
            setSliderValue(tailOpSlider, 30.0, true);
        }
        double diam = activeSpotDiameter();
        readNumber(203, 1, 16, &diam, false);
        setSliderValue(diamSlider, diam, figure.spots.empty());
    }

    void refresh(bool properties = true) {
        updating = true;
        if (laneIndexById(laneId) < 0 && !figure.lanes.empty()) laneId = figure.lanes.front().id;
        syncHiddenCombo();

        auto owned = studio_tlc::spotsIn(figure, laneId);
        uint32_t oldSpot = spotId;
        if (std::find(owned.begin(), owned.end(), spotId) == owned.end())
            spotId = owned.empty() ? 0 : owned.front();

        HWND list = GetDlgItem(hwnd, 220);
        int topIndex = list ? int(SendMessageW(list, LB_GETTOPINDEX, 0, 0)) : 0;
        studio_i18n::sendDlgItemMessage(hwnd, 220, LB_RESETCONTENT, 0, 0);
        for (size_t i = 0; i < owned.size(); ++i) {
            wchar_t buffer[32];
            swprintf(buffer, 32, L"斑点 %u", unsigned(i + 1));
            LRESULT row = studio_i18n::sendDlgItemMessage(hwnd, 220, LB_ADDSTRING, 0, (LPARAM)buffer);
            if (row >= 0) SendMessageW(list, LB_SETITEMDATA, WPARAM(row), LPARAM(owned[i]));
            if (owned[i] == spotId) studio_i18n::sendDlgItemMessage(hwnd, 220, LB_SETCURSEL, i, 0);
        }
        if (list && topIndex > 0 && topIndex < int(owned.size()))
            SendMessageW(list, LB_SETTOPINDEX, topIndex, 0);

        if (properties) {
            auto lane = r62::experimental::findLane(figure, laneId);
            studio_i18n::setDlgItemText(hwnd, 212, lane ? wide(lane->label).c_str() : L"");
            int idx = laneIndexById(laneId);
            std::wstring cue = defaultLaneTitle(idx >= 0 ? size_t(idx) : 0);
            SendMessageW(GetDlgItem(hwnd, 212), EM_SETCUEBANNER, TRUE, (LPARAM)cue.c_str());
            SetDlgItemInt(hwnd, 202, UINT(owned.size()), FALSE);
            number(203, activeSpotDiameter(), 1);
            diameterDirty = false;
        } else {
            // Keep hidden count edit in sync even on partial refresh (e.g. preview click-add).
            SetDlgItemInt(hwnd, 202, UINT(owned.size()), FALSE);
        }

        if (properties || oldSpot != spotId) {
            if (auto spot = r62::experimental::findSpot(figure, spotId)) {
                number(223, studio_tlc::rf(figure, *spot), 3);
                number(232, spot->tailLengthV * 50.0, 0);
                number(233, spot->tailOpacity * 100.0, 0);
                CheckDlgButton(hwnd, 234, spot->tailLengthV > 0 ? BST_CHECKED : BST_UNCHECKED);
                if (diameterSelectedOnly) {
                    number(203, activeSpotDiameter(), 1);
                    diameterDirty = false;
                }
            } else {
                studio_i18n::setDlgItemText(hwnd, 223, L"");
                number(232, 0, 0);
                number(233, 30, 0);
                CheckDlgButton(hwnd, 234, BST_UNCHECKED);
            }
            rfDirty = false;
            tailDirty = false;
        }

        const bool hasSpot = spotId != 0;
        for (int id : {223, 225, 226, 222, 232, 233, 234}) {
            if (HWND c = GetDlgItem(hwnd, id)) EnableWindow(c, hasSpot);
        }
        if (rfSlider) EnableWindow(rfSlider, hasSpot);
        if (tailLenSlider) EnableWindow(tailLenSlider, hasSpot);
        if (tailOpSlider) EnableWindow(tailOpSlider, hasSpot);
        if (diamSlider) EnableWindow(diamSlider, !figure.spots.empty());
        if (HWND c = GetDlgItem(hwnd, 211)) EnableWindow(c, figure.lanes.size() > 1);
        if (HWND c = GetDlgItem(hwnd, 210)) EnableWindow(c, figure.lanes.size() < 12);
        if (HWND c = GetDlgItem(hwnd, 221)) EnableWindow(c, owned.size() < 30);

        updating = false;
        syncSlidersFromState();

        // Recompute chips & relayout if row count changed.
        int prevStripH = 0;
        if (laneStrip) {
            RECT r = {};
            GetClientRect(laneStrip, &r);
            prevStripH = r.bottom;
        }
        recomputeChips();
        ensureSelectedChipVisible();
        int desiredStripH = desiredLaneStripHeightPx();
        if (laneStrip && std::abs(desiredStripH - prevStripH) > 2) {
            layout();
        }

        if (laneStrip) InvalidateRect(laneStrip, nullptr, FALSE);
        if (preview) InvalidateRect(preview, nullptr, FALSE);
        for (int id : {204, 205, 206, 207, 211, 221, 222, 225, 226, 230, 231, 234}) {
            if (HWND c = GetDlgItem(hwnd, id)) InvalidateRect(c, nullptr, FALSE);
        }
        InvalidateRect(hwnd, &laneHeaderRect, FALSE);
        InvalidateRect(hwnd, &spotHeaderRect, FALSE);
    }

    void countChanged() {
        double count = 0;
        if (!readNumber(202, 0, 30, &count, false) || count != std::floor(count)) return;
        studio_tlc::setSpotCount(figure, frame, laneId, int(count), value.diameter);
        refresh(false);
    }

    // ---- Lane chip strip geometry & rendering ----
    int desiredLaneStripHeightPx() const {
        const int oneRow = px(32);
        const int twoRows = px(66);
        if (chipContentH <= oneRow + px(4)) return oneRow;
        return twoRows;
    }

    void recomputeChips(int availWidthOverride = -1) {
        chips.clear();
        if (!laneStrip && availWidthOverride <= 0) return;
        RECT rc = {};
        if (laneStrip) GetClientRect(laneStrip, &rc);
        int rawW = (availWidthOverride > 0) ? availWidthOverride : int(rc.right);
        float availW = float(std::max(px(140), rawW));
        float chipH = pf(28);
        float gapX = pf(6);
        float gapY = pf(6);
        float maxChipW = pf(134);
        float x = 0.f, y = 0.f;

        Gdiplus::Bitmap measureBmp(1, 1, PixelFormat32bppRGB);
        measureBmp.SetResolution(96.f, 96.f);
        Gdiplus::Graphics g(&measureBmp);
        g.SetPageUnit(Gdiplus::UnitPixel);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
        Gdiplus::Font* nameFont = studio_ui::cachedFont(pf(12), false);
        Gdiplus::Font* countFont = studio_ui::cachedFont(pf(11), false);
        Gdiplus::StringFormat fmt;
        fmt.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);

        for (size_t i = 0; i < figure.lanes.size(); ++i) {
            std::wstring label = laneDisplayText(i);
            std::wstring cnt = std::to_wstring(studio_tlc::spotsIn(figure, figure.lanes[i].id).size());
            Gdiplus::RectF lb, cb;
            g.MeasureString(label.c_str(), int(label.size()), nameFont, Gdiplus::PointF(0, 0), &fmt, &lb);
            g.MeasureString(cnt.c_str(), int(cnt.size()), countFont, Gdiplus::PointF(0, 0), &fmt, &cb);
            float w = std::min(maxChipW, std::max(pf(58), lb.Width + cb.Width + pf(26)));
            if (x > 0.f && x + w > availW - pf(2)) {
                x = 0.f;
                y += chipH + gapY;
            }
            ChipLayout cl;
            cl.laneId = figure.lanes[i].id;
            cl.index = i;
            cl.isAdd = false;
            cl.rect = Gdiplus::RectF(x, y, w, chipH);
            chips.push_back(cl);
            x += w + gapX;
        }
        // '+' add lane chip
        float addW = pf(30);
        if (x > 0.f && x + addW > availW - pf(2)) {
            x = 0.f;
            y += chipH + gapY;
        }
        ChipLayout addCl;
        addCl.isAdd = true;
        addCl.rect = Gdiplus::RectF(x, y, addW, chipH);
        chips.push_back(addCl);

        chipContentH = int(std::ceil(y + chipH + pf(2)));
        int viewH = int(rc.bottom);
        int maxScroll = (viewH > 0) ? std::max(0, chipContentH - viewH) : 0;
        chipScrollY = std::max(0, std::min(chipScrollY, maxScroll));
    }

    void ensureSelectedChipVisible() {
        if (!laneStrip) return;
        RECT rc = {};
        GetClientRect(laneStrip, &rc);
        int viewH = rc.bottom;
        if (viewH <= 0) return;
        for (const auto& c : chips) {
            if (!c.isAdd && c.laneId == laneId) {
                int top = int(c.rect.Y);
                int bottom = int(std::ceil(c.rect.GetBottom()));
                if (top < chipScrollY) chipScrollY = top;
                else if (bottom > chipScrollY + viewH) chipScrollY = bottom - viewH;
                int maxScroll = std::max(0, chipContentH - viewH);
                chipScrollY = std::max(0, std::min(chipScrollY, maxScroll));
                break;
            }
        }
    }

    int chipAt(int x, int y) const {
        float fx = float(x), fy = float(y + chipScrollY);
        for (size_t i = 0; i < chips.size(); ++i) {
            if (chips[i].rect.Contains(fx, fy)) return int(i);
        }
        return -1;
    }

    Gdiplus::RectF laneChipClientRect(size_t index) const {
        for (const auto& c : chips) {
            if (!c.isAdd && c.index == index) {
                return Gdiplus::RectF(c.rect.X, c.rect.Y - float(chipScrollY), c.rect.Width, c.rect.Height);
            }
        }
        return Gdiplus::RectF();
    }

    void paintLaneStrip(HDC dc) {
        using namespace Gdiplus;
        RECT rc = {};
        GetClientRect(laneStrip, &rc);
        int w = int(rc.right), h = int(rc.bottom);
        if (w <= 0 || h <= 0) return;
        paintOpaqueSurface(dc, 0, 0, w, h, studio_ui::dialogPalette().panel, [&](Graphics& g) {
            const auto& skin = studio_ui::dialogPalette();
            const Color accent = skin.strong;
            const Color ink = studio_ui::dialogInk();
            const Color muted = studio_ui::dialogMuted();
            Font* nameFont = studio_ui::cachedFont(pf(12), false);
            Font* nameFontBold = studio_ui::cachedFont(pf(12), true);
            Font* countFont = studio_ui::cachedFont(pf(11), false);
            StringFormat nameFmt;
            nameFmt.SetAlignment(StringAlignmentNear);
            nameFmt.SetLineAlignment(StringAlignmentCenter);
            nameFmt.SetFormatFlags(StringFormatFlagsNoWrap);
            nameFmt.SetTrimming(StringTrimmingEllipsisCharacter);
            StringFormat rightFmt;
            rightFmt.SetAlignment(StringAlignmentFar);
            rightFmt.SetLineAlignment(StringAlignmentCenter);
            rightFmt.SetFormatFlags(StringFormatFlagsNoWrap);
            StringFormat centerFmt;
            centerFmt.SetAlignment(StringAlignmentCenter);
            centerFmt.SetLineAlignment(StringAlignmentCenter);

            for (size_t i = 0; i < chips.size(); ++i) {
                const auto& c = chips[i];
                RectF r(c.rect.X + 0.5f, c.rect.Y - float(chipScrollY) + 0.5f,
                        c.rect.Width - 1.f, c.rect.Height - 1.f);
                if (r.GetBottom() < 0 || r.Y > float(h)) continue;
                bool hovered = (int(i) == chipHoverIndex);
                if (c.isAdd) {
                    bool enabled = figure.lanes.size() < 12;
                    GraphicsPath p;
                    safeRoundPath(p, r, pf(6));
                    Color fill = !enabled ? skin.soft
                               : hovered  ? skin.hover
                                          : studio_ui::dialogPalette().panel;
                    Color bd = !enabled ? Color(255, 228, 232, 238)
                             : hovered  ? accent
                                        : Color(255, 206, 213, 224);
                    SolidBrush br(fill);
                    Pen pen(bd, pf(1));
                    g.FillPath(&br, &p);
                    g.DrawPath(&pen, &p);
                    SolidBrush tb(!enabled ? Color(255, 180, 188, 198) : hovered ? accent : muted);
                    g.DrawString(L"+", 1, studio_ui::cachedFont(pf(15), false), r, &centerFmt, &tb);
                } else {
                    bool selected = (c.laneId == laneId);
                    GraphicsPath p;
                    safeRoundPath(p, r, pf(6));
                    Color fill = selected ? skin.selected
                               : hovered  ? skin.hover
                                          : studio_ui::dialogPalette().panel;
                    Color bd = selected ? accent
                             : hovered  ? studio_ui::mix(Color(255, 205, 212, 222), accent, 0.45)
                                        : Color(255, 214, 220, 230);
                    SolidBrush br(fill);
                    Pen pen(bd, selected ? pf(1.75) : pf(1.0));
                    g.FillPath(&br, &p);
                    g.DrawPath(&pen, &p);

                    std::wstring label = laneDisplayText(c.index);
                    std::wstring cnt = std::to_wstring(studio_tlc::spotsIn(figure, c.laneId).size());
                    RectF countBox(r.GetRight() - pf(22), r.Y, pf(15), r.Height);
                    RectF nameBox(r.X + pf(9), r.Y, std::max(pf(16), r.Width - pf(30)), r.Height);
                    bool unnamed = figure.lanes[c.index].label.empty();
                    SolidBrush nameBr(selected ? accent : unnamed ? muted : ink);
                    SolidBrush cntBr(selected ? studio_ui::mix(accent, muted, 0.25) : Color(255, 138, 148, 162));
                    g.DrawString(label.c_str(), int(label.size()), selected ? nameFontBold : nameFont,
                                 nameBox, &nameFmt, &nameBr);
                    g.DrawString(cnt.c_str(), int(cnt.size()), countFont, countBox, &rightFmt, &cntBr);
                }
            }

            // Subtle scroll indicator when overflowing.
            if (chipContentH > h + 2) {
                float trackH = float(h) - pf(4);
                float thumbH = std::max(pf(14), trackH * float(h) / float(chipContentH));
                float maxS = float(std::max(1, chipContentH - h));
                float thumbY = pf(2) + (trackH - thumbH) * (float(chipScrollY) / maxS);
                safeRoundFill(g, RectF(float(w) - pf(4), thumbY, pf(3), thumbH), pf(1.5),
                              Color(110, 120, 134, 150));
            }
        });
    }

    static LRESULT CALLBACK laneStripProc(HWND h, UINT message, WPARAM w, LPARAM l) {
        auto* d = reinterpret_cast<TlcDialog*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (message == WM_NCCREATE) {
            d = static_cast<TlcDialog*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
            SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)d);
        }
        if (!d) return DefWindowProcW(h, message, w, l);
        switch (message) {
            case WM_ERASEBKGND: return 1;
            case WM_SIZE:
                d->recomputeChips();
                d->ensureSelectedChipVisible();
                InvalidateRect(h, nullptr, FALSE);
                return 0;
            case WM_PAINT: {
                PAINTSTRUCT ps;
                HDC dc = BeginPaint(h, &ps);
                d->paintLaneStrip(dc);
                EndPaint(h, &ps);
                return 0;
            }
            case WM_PRINTCLIENT:
                d->paintLaneStrip(reinterpret_cast<HDC>(w));
                return 0;
            case WM_MOUSEMOVE: {
                if (!d->chipTracking) {
                    TRACKMOUSEEVENT tme = {sizeof(tme), TME_LEAVE, h, 0};
                    TrackMouseEvent(&tme);
                    d->chipTracking = true;
                }
                int idx = d->chipAt(GET_X_LPARAM(l), GET_Y_LPARAM(l));
                if (idx != d->chipHoverIndex) {
                    d->chipHoverIndex = idx;
                    InvalidateRect(h, nullptr, FALSE);
                }
                return 0;
            }
            case WM_MOUSELEAVE:
                d->chipTracking = false;
                if (d->chipHoverIndex != -1) {
                    d->chipHoverIndex = -1;
                    InvalidateRect(h, nullptr, FALSE);
                }
                return 0;
            case WM_MOUSEWHEEL: {
                RECT rc = {};
                GetClientRect(h, &rc);
                int maxS = std::max(0, d->chipContentH - int(rc.bottom));
                if (maxS > 0) {
                    int delta = GET_WHEEL_DELTA_WPARAM(w);
                    d->chipScrollY = std::max(0, std::min(maxS, d->chipScrollY - (delta > 0 ? d->px(24) : -d->px(24))));
                    InvalidateRect(h, nullptr, FALSE);
                    return 0;
                }
                break;
            }
            case WM_LBUTTONDOWN: {
                int idx = d->chipAt(GET_X_LPARAM(l), GET_Y_LPARAM(l));
                if (idx < 0 || size_t(idx) >= d->chips.size()) return 0;
                const auto chip = d->chips[size_t(idx)];
                if (chip.isAdd) {
                    if (d->figure.lanes.size() < 12) {
                        SendMessageW(d->hwnd, WM_COMMAND, MAKEWPARAM(210, BN_CLICKED), (LPARAM)GetDlgItem(d->hwnd, 210));
                    }
                    return 0;
                }
                if (d->renamingLane) d->finishLaneRename(true);
                if (!d->commit()) {
                    d->refresh();
                    return 0;
                }
                d->laneId = chip.laneId;
                d->spotId = 0;
                d->refresh(true);
                SetFocus(h);
                return 0;
            }
            case WM_LBUTTONDBLCLK: {
                int idx = d->chipAt(GET_X_LPARAM(l), GET_Y_LPARAM(l));
                if (idx >= 0 && size_t(idx) < d->chips.size() && !d->chips[size_t(idx)].isAdd) {
                    d->beginLaneRename(d->chips[size_t(idx)].laneId);
                }
                return 0;
            }
            case WM_GETDLGCODE: {
                auto* m = reinterpret_cast<MSG*>(l);
                if (m && m->message == WM_KEYDOWN &&
                    (m->wParam == VK_LEFT || m->wParam == VK_RIGHT || m->wParam == VK_F2))
                    return DLGC_WANTMESSAGE;
                return DLGC_WANTARROWS;
            }
            case WM_KEYDOWN: {
                if (w == VK_F2 && d->laneId) {
                    d->beginLaneRename(d->laneId);
                    return 0;
                }
                if ((w == VK_LEFT || w == VK_RIGHT) && !d->figure.lanes.empty()) {
                    int idx = d->laneIndexById(d->laneId);
                    int next = idx + (w == VK_RIGHT ? 1 : -1);
                    if (next >= 0 && next < int(d->figure.lanes.size())) {
                        if (d->commit()) {
                            d->laneId = d->figure.lanes[size_t(next)].id;
                            d->spotId = 0;
                            d->refresh(true);
                        }
                    }
                    return 0;
                }
                break;
            }
        }
        return DefWindowProcW(h, message, w, l);
    }

    // ---- Custom smooth slider control ----
    void invalidateSelectedSpotRow() {
        HWND list = GetDlgItem(hwnd, 220);
        if (!list) return;
        LRESULT row = SendMessageW(list, LB_GETCURSEL, 0, 0);
        RECT bounds = {};
        if (row != LB_ERR && SendMessageW(list, LB_GETITEMRECT, WPARAM(row), LPARAM(&bounds)) != LB_ERR)
            InvalidateRect(list, &bounds, FALSE);
    }

    void refreshSpotRf() {
        invalidateSelectedSpotRow();
        if (preview) InvalidateRect(preview, nullptr, FALSE);
    }

    static void paintDragFrame(ULONGLONG& lastFrame, HWND primary, HWND secondary) {
        // Mouse input can delay WM_PAINT until the drag pauses. Paint the
        // affected surfaces immediately, at most once per display frame.
        const auto now = GetTickCount64();
        if (now - lastFrame < 16) return;
        lastFrame = now;
        UpdateWindow(primary);
        if (secondary) UpdateWindow(secondary);
    }

    void onSliderChanged(int id, double val) {
        if (updating) return;
        if (id == 241) {
            auto spot = r62::experimental::mutableSpot(&figure, spotId);
            if (!spot) return;
            studio_tlc::setRf(figure, *spot, val);
            updating = true;
            number(223, studio_tlc::rf(figure, *spot), 3);
            rfDirty = false;
            updating = false;
            refreshSpotRf();
        } else if (id == 242) {
            double rounded = std::round(val * 2.0) * 0.5;
            diameterDirty = true;
            applyDiameter(rounded);
            updating = true;
            number(203, rounded, 1);
            updating = false;
            if (preview) InvalidateRect(preview, nullptr, FALSE);
        } else if (id == 243) {
            double rounded = std::round(val);
            if (!spotId) return;
            if (rounded > 0.0 && IsDlgButtonChecked(hwnd, 234) != BST_CHECKED) {
                CheckDlgButton(hwnd, 234, BST_CHECKED);
                if (HWND sw = GetDlgItem(hwnd, 234)) InvalidateRect(sw, nullptr, FALSE);
            }
            updating = true;
            number(232, rounded, 0);
            updating = false;
            tailDirty = true;
            applyTail(false);
            syncSlidersFromState();
            if (preview) InvalidateRect(preview, nullptr, FALSE);
        } else if (id == 244) {
            double rounded = std::round(val);
            if (!spotId) return;
            updating = true;
            number(233, rounded, 0);
            updating = false;
            tailDirty = true;
            applyTail(false);
            syncSlidersFromState();
            if (preview) InvalidateRect(preview, nullptr, FALSE);
        }
    }

    static LRESULT CALLBACK sliderProc(HWND h, UINT message, WPARAM w, LPARAM l) {
        auto* st = reinterpret_cast<SliderState*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (message == WM_NCCREATE) {
            st = static_cast<SliderState*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
            SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)st);
        }
        if (!st || !st->dialog) return DefWindowProcW(h, message, w, l);
        auto* d = st->dialog;
        auto valueFromX = [&](int x) {
            RECT rc = {};
            GetClientRect(h, &rc);
            float pad = d->pf(8);
            float span = std::max(1.f, float(rc.right) - pad * 2.f);
            double t = std::max(0.0, std::min(1.0, double(x - pad) / span));
            return st->minVal + t * (st->maxVal - st->minVal);
        };
        auto changeValue = [&](double value) {
            if (std::abs(st->val - value) < 1e-9) return;
            st->val = value;
            d->onSliderChanged(st->id, value);
            InvalidateRect(h, nullptr, FALSE);
        };
        auto paint = [&](HDC dc) {
            using namespace Gdiplus;
            RECT rc = {};
            GetClientRect(h, &rc);
            int width = int(rc.right), height = int(rc.bottom);
            if (width <= 0 || height <= 0) return;
            const auto skin=studio_ui::dialogPalette();
            const Color cardBg=skin.soft;
            paintOpaqueSurface(dc, 0, 0, width, height, cardBg, [&](Graphics& g) {
                bool enabled = IsWindowEnabled(h) != FALSE;
                float pad = d->pf(8);
                float trackH = d->pf(4.5);
                float cy = float(height) * 0.5f;
                float trackW = std::max(2.f, float(width) - pad * 2.f);
                double t = (st->maxVal > st->minVal) ? (st->val - st->minVal) / (st->maxVal - st->minVal) : 0.0;
                t = std::max(0.0, std::min(1.0, t));
                float thumbX = pad + float(t * trackW);

                Color trackCol = skin.border;
                Color fillCol = (!enabled || st->muted) ? Color(255, 184, 192, 206) : skin.accent;
                safeRoundFill(g, RectF(pad, cy - trackH * 0.5f, trackW, trackH), trackH * 0.5f, trackCol);
                if (thumbX > pad + 1.f) {
                    safeRoundFill(g, RectF(pad, cy - trackH * 0.5f, thumbX - pad, trackH), trackH * 0.5f, fillCol);
                }

                float radius = d->pf(st->dragging || st->hovered ? 6.8 : 6.0);
                if (enabled && (st->dragging || st->hovered)) {
                    SolidBrush halo(Color(38, fillCol.GetR(), fillCol.GetG(), fillCol.GetB()));
                    g.FillEllipse(&halo, thumbX - radius - d->pf(3), cy - radius - d->pf(3),
                                  (radius + d->pf(3)) * 2.f, (radius + d->pf(3)) * 2.f);
                }
                SolidBrush thumbBr(fillCol);
                g.FillEllipse(&thumbBr, thumbX - radius, cy - radius, radius * 2.f, radius * 2.f);
                Pen ring(Color(255, 255, 255, 255), d->pf(1.4));
                g.DrawEllipse(&ring, thumbX - radius, cy - radius, radius * 2.f, radius * 2.f);
            });
        };
        switch (message) {
            case WM_ERASEBKGND: return 1;
            case WM_PAINT: {
                PAINTSTRUCT ps;
                HDC dc = BeginPaint(h, &ps);
                paint(dc);
                EndPaint(h, &ps);
                return 0;
            }
            case WM_PRINTCLIENT:
                paint(reinterpret_cast<HDC>(w));
                return 0;
            case WM_MOUSEMOVE:
                if (!st->tracking) {
                    TRACKMOUSEEVENT tme = {sizeof(tme), TME_LEAVE, h, 0};
                    TrackMouseEvent(&tme);
                    st->tracking = true;
                }
                if (!st->hovered) {
                    st->hovered = true;
                    InvalidateRect(h, nullptr, FALSE);
                }
                if (st->dragging && IsWindowEnabled(h)) {
                    changeValue(valueFromX(GET_X_LPARAM(l)));
                    paintDragFrame(st->lastDragFrame, h, d->preview);
                }
                return 0;
            case WM_MOUSELEAVE:
                st->tracking = false;
                if (st->hovered) {
                    st->hovered = false;
                    InvalidateRect(h, nullptr, FALSE);
                }
                return 0;
            case WM_LBUTTONDOWN:
                if (!IsWindowEnabled(h)) return 0;
                SetFocus(h);
                SetCapture(h);
                st->dragging = true;
                st->lastDragFrame = 0;
                changeValue(valueFromX(GET_X_LPARAM(l)));
                InvalidateRect(h, nullptr, FALSE);
                paintDragFrame(st->lastDragFrame, h, d->preview);
                return 0;
            case WM_LBUTTONUP:
                if (st->dragging) {
                    changeValue(valueFromX(GET_X_LPARAM(l)));
                    st->dragging = false;
                    ReleaseCapture();
                    InvalidateRect(h, nullptr, FALSE);
                }
                return 0;
            case WM_CAPTURECHANGED:
                st->dragging = false;
                InvalidateRect(h, nullptr, FALSE);
                return 0;
            case WM_GETDLGCODE:
                return DLGC_WANTARROWS;
            case WM_KEYDOWN:
                if (IsWindowEnabled(h) && (w == VK_LEFT || w == VK_RIGHT)) {
                    double step = (st->maxVal - st->minVal) * (st->id == 241 ? 0.01 : 0.05);
                    if (st->id == 242) step = 0.5;
                    if (st->id == 243 || st->id == 244) step = 2.0;
                    changeValue(std::max(st->minVal, std::min(st->maxVal, st->val + (w == VK_RIGHT ? step : -step))));
                    return 0;
                }
                break;
            case WM_NCDESTROY:
                delete st;
                SetWindowLongPtrW(h, GWLP_USERDATA, 0);
                return 0;
        }
        return DefWindowProcW(h, message, w, l);
    }

    // ---- Subclassed modern buttons, pills, segmented buttons & switch ----
    enum ButtonKind {
        BtnSecondary = 0,
        BtnPrimary = 1,
        BtnDashed = 2,
        BtnPillCheck = 3,
        BtnSegmentLeft = 4,
        BtnSegmentRight = 5,
        BtnSwitch = 6,
        BtnStepper = 7,
        BtnGhostDanger = 8
    };

    static LRESULT CALLBACK styledButtonProc(HWND h, UINT msg, WPARAM w, LPARAM l, UINT_PTR subId, DWORD_PTR data) {
        auto* d = reinterpret_cast<TlcDialog*>(data);
        int kind = int(subId & 0xFF);
        if (msg == WM_ERASEBKGND) return 1;
        if (msg == WM_MOUSEMOVE) {
            if (!GetPropW(h, L"tlc.hot")) {
                SetPropW(h, L"tlc.hot", (HANDLE)1);
                TRACKMOUSEEVENT tme = {sizeof(tme), TME_LEAVE, h, 0};
                TrackMouseEvent(&tme);
                InvalidateRect(h, nullptr, FALSE);
            }
        } else if (msg == WM_MOUSELEAVE) {
            RemovePropW(h, L"tlc.hot");
            InvalidateRect(h, nullptr, FALSE);
        } else if (msg == WM_ENABLE || msg == BM_SETCHECK || msg == BM_SETSTATE ||
                   msg == WM_SETFOCUS || msg == WM_KILLFOCUS || msg == WM_CAPTURECHANGED) {
            LRESULT r = DefSubclassProc(h, msg, w, l);
            InvalidateRect(h, nullptr, FALSE);
            return r;
        } else if (msg == WM_PAINT || msg == WM_PRINTCLIENT) {
            if (!d) return DefSubclassProc(h, msg, w, l);
            PAINTSTRUCT ps = {};
            HDC dc = (msg == WM_PAINT) ? BeginPaint(h, &ps) : reinterpret_cast<HDC>(w);
            if (dc) {
                using namespace Gdiplus;
                RECT rc = {};
                GetClientRect(h, &rc);
                int width = int(rc.right), height = int(rc.bottom);
                if (width > 0 && height > 0) {
                    // Parent background behind rounded corners.
                    Color bg = studio_ui::dialogPalette().panel;
                    if (kind == BtnPrimary || kind == BtnSecondary) {
                        int cid = GetDlgCtrlID(h);
                        if (cid == IDOK || cid == IDCANCEL) bg = studio_ui::dialogPalette().frame;
                    } else if (kind == BtnPillCheck) {
                        bg = studio_ui::dialogPalette().frame;
                    } else if (kind == BtnSegmentLeft || kind == BtnSegmentRight) {
                        bg = studio_ui::dialogPalette().soft;
                    } else if (kind == BtnSwitch || kind == BtnStepper) {
                        bg = studio_ui::dialogPalette().soft;
                    }

                    paintOpaqueSurface(dc, 0, 0, width, height, bg, [&](Graphics& g) {
                        const auto& skin = studio_ui::dialogPalette();
                        const Color accent = skin.accent;
                        const Color ink = studio_ui::dialogInk();
                        const Color muted = studio_ui::dialogMuted();
                        const bool enabled = IsWindowEnabled(h) != FALSE;
                        const bool hovered = GetPropW(h, L"tlc.hot") != nullptr && enabled;
                        const LRESULT st = SendMessageW(h, BM_GETSTATE, 0, 0);
                        const bool pressed = (st & BST_PUSHED) != 0 && enabled;
                        const bool checked = (SendMessageW(h, BM_GETCHECK, 0, 0) == BST_CHECKED);

                        int len = studio_i18n::getWindowTextLength(h);
                        std::wstring text(size_t(len) + 1, 0);
                        studio_i18n::getWindowText(h, &text[0], len + 1);
                        text.resize(size_t(len));
                        std::wstring localized = studio_i18n::tr(text);

                        RectF r(0.5f, 0.5f, float(width) - 1.f, float(height) - 1.f);
                        StringFormat centerFmt;
                        centerFmt.SetAlignment(StringAlignmentCenter);
                        centerFmt.SetLineAlignment(StringAlignmentCenter);
                        centerFmt.SetFormatFlags(StringFormatFlagsNoWrap);

                        if (kind == BtnSwitch) {
                            float trackW = std::min(float(width) - 2.f, d->pf(38));
                            float trackH = std::min(float(height) - 2.f, d->pf(22));
                            float tx = float(width) - trackW - 1.f;
                            float ty = (float(height) - trackH) * 0.5f;
                            Color trackCol = !enabled ? Color(255, 224, 228, 235)
                                           : checked  ? accent
                                           : hovered  ? Color(255, 194, 202, 214)
                                                      : Color(255, 208, 214, 224);
                            safeRoundFill(g, RectF(tx, ty, trackW, trackH), trackH * 0.5f, trackCol);
                            float knobD = std::max(2.f, trackH - d->pf(4));
                            float knobX = checked ? (tx + trackW - knobD - d->pf(2)) : (tx + d->pf(2));
                            float knobY = ty + d->pf(2);
                            SolidBrush knob(Color(255, 255, 255, 255));
                            g.FillEllipse(&knob, knobX, knobY, knobD, knobD);
                        } else if (kind == BtnPillCheck) {
                            float rad = r.Height * 0.5f;
                            GraphicsPath path;
                            safeRoundPath(path, r, rad);
                            Color fill = checked ? studio_ui::mix(studio_ui::dialogPalette().panel, accent, 0.11)
                                       : hovered ? skin.hover
                                                 : studio_ui::dialogPalette().panel;
                            Color bd = checked ? accent
                                     : hovered ? studio_ui::mix(Color(255, 204, 211, 222), accent, 0.45)
                                               : Color(255, 212, 218, 228);
                            SolidBrush fb(fill);
                            Pen bp(bd, checked ? d->pf(1.2) : d->pf(1.0));
                            g.FillPath(&fb, &path);
                            g.DrawPath(&bp, &path);
                            SolidBrush tb(checked ? skin.strong : ink);
                            g.DrawString(localized.c_str(), int(localized.size()),
                                         studio_ui::cachedFont(d->pf(11.5), checked), r, &centerFmt, &tb);
                        } else if (kind == BtnSegmentLeft || kind == BtnSegmentRight) {
                            RectF inner(r.X + d->pf(1.5), r.Y + d->pf(1.5),
                                        std::max(1.f, r.Width - d->pf(3)), std::max(1.f, r.Height - d->pf(3)));
                            if (checked) {
                                GraphicsPath path;
                                safeRoundPath(path, inner, d->pf(5));
                                SolidBrush fb(studio_ui::dialogPalette().panel);
                                Pen bp(Color(255, 218, 223, 232), d->pf(0.8));
                                g.FillPath(&fb, &path);
                                g.DrawPath(&bp, &path);
                            } else if (hovered) {
                                safeRoundFill(g, inner, d->pf(5), Color(120, 255, 255, 255));
                            }
                            SolidBrush tb(checked ? ink : muted);
                            g.DrawString(localized.c_str(), int(localized.size()),
                                         studio_ui::cachedFont(d->pf(11), checked), inner, &centerFmt, &tb);
                        } else if (kind == BtnDashed) {
                            GraphicsPath path;
                            safeRoundPath(path, r, d->pf(7));
                            Color fill = !enabled ? studio_ui::dialogPalette().soft
                                       : pressed  ? skin.selected
                                       : hovered  ? skin.hover
                                                  : studio_ui::dialogPalette().panel;
                            Color bd = !enabled ? Color(255, 224, 228, 235)
                                     : hovered  ? accent
                                                : Color(255, 198, 206, 218);
                            SolidBrush fb(fill);
                            g.FillPath(&fb, &path);
                            Pen bp(bd, d->pf(1.1));
                            bp.SetDashStyle(DashStyleDash);
                            g.DrawPath(&bp, &path);
                            SolidBrush tb(!enabled ? Color(255, 170, 178, 190) : hovered ? accent : ink);
                            g.DrawString(localized.c_str(), int(localized.size()),
                                         studio_ui::cachedFont(d->pf(12), false), r, &centerFmt, &tb);
                        } else if (kind == BtnStepper) {
                            GraphicsPath path;
                            safeRoundPath(path, r, d->pf(6));
                            Color fill = !enabled ? Color(255, 244, 246, 250)
                                       : pressed  ? skin.selected
                                       : hovered  ? skin.hover
                                                  : studio_ui::dialogPalette().panel;
                            Color bd = !enabled ? Color(255, 226, 230, 236)
                                     : hovered  ? accent
                                                : Color(255, 214, 220, 230);
                            SolidBrush fb(fill);
                            Pen bp(bd, d->pf(1.0));
                            g.FillPath(&fb, &path);
                            g.DrawPath(&bp, &path);
                            SolidBrush tb(!enabled ? Color(255, 176, 184, 194) : ink);
                            g.DrawString(localized.c_str(), int(localized.size()),
                                         studio_ui::cachedFont(d->pf(14), false), r, &centerFmt, &tb);
                        } else if (kind == BtnGhostDanger) {
                            GraphicsPath path;
                            safeRoundPath(path, r, d->pf(5));
                            Color fill = !enabled ? Color(0, 0, 0, 0)
                                       : pressed  ? Color(255, 254, 226, 226)
                                       : hovered  ? Color(255, 254, 242, 242)
                                                  : Color(0, 0, 0, 0);
                            if (fill.GetA() > 0) {
                                SolidBrush fb(fill);
                                g.FillPath(&fb, &path);
                            }
                            SolidBrush tb(!enabled ? Color(255, 192, 198, 208)
                                        : hovered  ? Color(255, 198, 40, 40)
                                                   : muted);
                            g.DrawString(localized.c_str(), int(localized.size()),
                                         studio_ui::cachedFont(d->pf(11), false), r, &centerFmt, &tb);
                        } else {
                            // Primary / Secondary standard button
                            bool primary = (kind == BtnPrimary);
                            GraphicsPath path;
                            safeRoundPath(path, r, d->pf(6.5));
                            Color fill = !enabled ? studio_ui::dialogPalette().soft
                                       : primary  ? (pressed ? studio_ui::mix(accent,Color(Color::Black),.18) : hovered ? studio_ui::mix(accent, Color(255, 0, 0, 0), 0.08) : accent)
                                                  : (pressed ? skin.selected : hovered ? skin.hover : studio_ui::dialogPalette().panel);
                            Color bd = !enabled ? Color(255, 222, 226, 234)
                                     : primary  ? skin.strong
                                     : hovered  ? studio_ui::mix(Color(255, 200, 208, 220), accent, 0.45)
                                                : Color(255, 210, 216, 226);
                            SolidBrush fb(fill);
                            Pen bp(bd, d->pf(1.0));
                            g.FillPath(&fb, &path);
                            g.DrawPath(&bp, &path);
                            SolidBrush tb(!enabled ? Color(255, 165, 174, 186)
                                        : primary  ? Color(255, 255, 255, 255)
                                                   : ink);
                            g.DrawString(localized.c_str(), int(localized.size()),
                                         studio_ui::cachedFont(d->pf(12.5), primary), r, &centerFmt, &tb);
                        }
                    });
                }
            }
            if (msg == WM_PAINT) EndPaint(h, &ps);
            return 0;
        } else if (msg == WM_NCDESTROY) {
            RemovePropW(h, L"tlc.hot");
            RemoveWindowSubclass(h, styledButtonProc, subId);
        }
        return DefSubclassProc(h, msg, w, l);
    }

    void styleButton(int id, ButtonKind kind) {
        HWND c = GetDlgItem(hwnd, id);
        if (c) SetWindowSubclass(c, styledButtonProc, UINT_PTR(0x7100 | kind), (DWORD_PTR)this);
    }

    // ---- Lane name edit subclass (Enter commits, Escape cancels without closing dialog) ----
    static LRESULT CALLBACK laneEditProc(HWND h, UINT msg, WPARAM w, LPARAM l, UINT_PTR subId, DWORD_PTR data) {
        auto* d = reinterpret_cast<TlcDialog*>(data);
        if (msg == WM_GETDLGCODE) {
            auto* m = reinterpret_cast<MSG*>(l);
            if (m && (m->message == WM_KEYDOWN || m->message == WM_CHAR) &&
                (m->wParam == VK_RETURN || m->wParam == VK_ESCAPE))
                return DLGC_WANTMESSAGE;
        }
        if (msg == WM_KEYDOWN && d) {
            if (w == VK_RETURN) {
                d->finishLaneRename(true);
                return 0;
            }
            if (w == VK_ESCAPE) {
                d->finishLaneRename(false);
                return 0;
            }
        }
        if (msg == WM_CHAR && (w == VK_RETURN || w == VK_ESCAPE)) {
            return 0; // Suppress bell
        }
        if (msg == WM_NCDESTROY) RemoveWindowSubclass(h, laneEditProc, subId);
        return DefSubclassProc(h, msg, w, l);
    }

    // ---- Spot listbox subclass (Delete key removes selected spot) ----
    static LRESULT CALLBACK spotListProc(HWND h, UINT msg, WPARAM w, LPARAM l, UINT_PTR subId, DWORD_PTR data) {
        auto* d = reinterpret_cast<TlcDialog*>(data);
        if (msg == WM_KEYDOWN && w == VK_DELETE && d && d->spotId) {
            SendMessageW(d->hwnd, WM_COMMAND, MAKEWPARAM(222, BN_CLICKED), (LPARAM)GetDlgItem(d->hwnd, 222));
            return 0;
        }
        if (msg == WM_NCDESTROY) RemoveWindowSubclass(h, spotListProc, subId);
        return DefSubclassProc(h, msg, w, l);
    }

    // ---- Preview geometry, hit-testing, and double-buffered rendering ----
    Gdiplus::RectF boardRect() const {
        RECT client = {};
        if (preview) GetClientRect(preview, &client);
        float width = float(client.right), height = float(client.bottom);
        float padL = pf(56), padR = pf(52), padT = pf(22), padB = pf(28);
        float availW = std::max(40.f, width - padL - padR);
        float availH = std::max(40.f, height - padT - padB);
        double ratio = frame.halfWidth() / std::max(1.0, frame.halfHeight());
        float h = availH;
        float w = float(h * ratio);
        if (w > availW) {
            w = availW;
            h = float(w / ratio);
        }
        return Gdiplus::RectF(padL + (availW - w) * 0.5f, padT + (availH - h) * 0.5f, w, h);
    }

    Gdiplus::PointF point(const Gdiplus::RectF& board, double u, double v) const {
        return Gdiplus::PointF(
            board.X + float((u + 1.0) * board.Width * 0.5),
            board.Y + float((v + 1.0) * board.Height * 0.5));
    }

    Gdiplus::RectF laneLabelRect(const Gdiplus::RectF& board, size_t index) const {
        if (index >= figure.lanes.size()) return Gdiplus::RectF();
        const auto& lane = figure.lanes[index];
        auto originP = point(board, lane.u, figure.originV);
        float pitch = figure.lanes.size() > 1
            ? float((figure.lanes[1].u - figure.lanes[0].u) * board.Width * 0.5)
            : board.Width * 0.65f;
        float boxW = std::max(pf(24), std::min(pf(84), pitch * 0.98f));
        float belowOrigin = board.GetBottom() - originP.Y;
        float boxH = pf(20);
        float y = (belowOrigin >= pf(22))
            ? (originP.Y + (belowOrigin - boxH) * 0.45f)
            : (board.GetBottom() + pf(4));
        return Gdiplus::RectF(originP.X - boxW * 0.5f, y, boxW, boxH);
    }

    int laneLabelAt(int x, int y) const {
        auto board = boardRect();
        float fx = float(x), fy = float(y);
        for (size_t i = 0; i < figure.lanes.size(); ++i) {
            auto r = laneLabelRect(board, i);
            r.Inflate(pf(2), pf(2));
            if (r.Contains(fx, fy)) return int(i);
        }
        return -1;
    }

    void paintPreview(HDC dc) {
        using namespace Gdiplus;
        RECT rc = {};
        GetClientRect(preview, &rc);
        int width = int(rc.right), height = int(rc.bottom);
        if (width <= 0 || height <= 0) return;
        paintOpaqueSurface(dc, 0, 0, width, height, Color(255, 250, 251, 253), [&](Graphics& g) {
            const auto& skin = studio_ui::skinColors();
            const Color accent = skin.accent;
            const Color ink = studio_ui::ink();
            const Color muted = studio_ui::muted();

            // Subtle checkerboard backdrop matching mockup.
            int cell = std::max(6, px(9));
            SolidBrush checker(Color(255, 241, 243, 248));
            for (int y = 0; y < height; y += cell) {
                for (int x = ((y / cell) % 2) * cell; x < width; x += cell * 2) {
                    g.FillRectangle(&checker, x, y, cell, cell);
                }
            }

            auto board = boardRect();

            // Soft drop shadow behind plate.
            safeRoundFill(g, RectF(board.X + pf(1), board.Y + pf(3), board.Width, board.Height), pf(3),
                          Color(16, 20, 30, 50));

            // Plate fill (respects figure.plateFillRGBA).
            uint32_t rgba = figure.plateFillRGBA;
            Color plateFill(BYTE(rgba & 0xFFu), BYTE((rgba >> 24) & 0xFFu),
                            BYTE((rgba >> 16) & 0xFFu), BYTE((rgba >> 8) & 0xFFu));
            if (plateFill.GetA() < 10) plateFill = Color(255, 255, 255, 255);
            SolidBrush plateBrush(plateFill);
            g.FillRectangle(&plateBrush, board);

            // Selected lane subtle highlight band.
            int activeLaneIdx = laneIndexById(laneId);
            if (activeLaneIdx >= 0 && activeLaneIdx < int(figure.lanes.size())) {
                const auto& lane = figure.lanes[size_t(activeLaneIdx)];
                float pitch = figure.lanes.size() > 1
                    ? float(std::abs(figure.lanes[1].u - figure.lanes[0].u) * board.Width * 0.5)
                    : board.Width * 0.45f;
                float bandW = std::max(pf(16), std::min(pf(48), pitch * 0.62f));
                auto pTop = point(board, lane.u, std::max(-0.96, figure.frontV - 0.08));
                float bandTop = std::max(board.Y + pf(2), pTop.Y);
                float bandH = std::max(pf(10), board.GetBottom() - pf(2) - bandTop);
                SolidBrush bandBrush(Color(22, accent.GetR(), accent.GetG(), accent.GetB()));
                g.FillRectangle(&bandBrush, pTop.X - bandW * 0.5f, bandTop, bandW, bandH);
            }

            // Lane vertical guide lines.
            if (figure.showLaneBorders) {
                Pen guide(Color(150, 148, 160, 176), pf(0.9));
                guide.SetDashStyle(DashStyleDot);
                for (const auto& lane : figure.lanes) {
                    auto a = point(board, lane.u, std::max(-0.94, figure.frontV));
                    auto b = point(board, lane.u, std::min(0.94, figure.originV));
                    g.DrawLine(&guide, a, b);
                }
            }

            // Left Rf ruler ticks & labels (0.0, 0.5, 1.0 + minor ticks).
            double spanV = figure.originV - figure.frontV;
            if (spanV > 1e-6) {
                Pen tickPen(Color(255, 152, 162, 176), pf(1.0));
                Font* scaleFont = studio_ui::cachedFont(pf(10.5), false);
                SolidBrush scaleBrush(muted);
                StringFormat rightFmt;
                rightFmt.SetAlignment(StringAlignmentFar);
                rightFmt.SetLineAlignment(StringAlignmentCenter);
                for (int step = 0; step <= 10; ++step) {
                    double rfVal = step * 0.1;
                    double v = figure.originV - rfVal * spanV;
                    auto pt = point(board, -1.0, v);
                    bool major = (step == 0 || step == 5 || step == 10);
                    float tickLen = major ? pf(5.5) : pf(3.0);
                    g.DrawLine(&tickPen, board.X - tickLen - pf(2), pt.Y, board.X - pf(2), pt.Y);
                    if (major) {
                        wchar_t bufTxt[16];
                        swprintf(bufTxt, 16, L"%.1f", rfVal);
                        RectF lr(board.X - pf(46), pt.Y - pf(8), pf(36), pf(16));
                        g.DrawString(bufTxt, -1, scaleFont, lr, &rightFmt, &scaleBrush);
                    }
                }
            }

            // Origin line + right annotation.
            Font* sideFont = studio_ui::cachedFont(pf(10.5), false);
            StringFormat leftFmt;
            leftFmt.SetAlignment(StringAlignmentNear);
            leftFmt.SetLineAlignment(StringAlignmentCenter);
            if (figure.originDefined) {
                Pen originPen(Color(255, 86, 98, 114), pf(1.1));
                auto a = point(board, -1.0, figure.originV);
                auto b = point(board, 1.0, figure.originV);
                g.DrawLine(&originPen, a, b);
                std::wstring originTxt = studio_i18n::tr(L"起点");
                SolidBrush ob(muted);
                g.DrawString(originTxt.c_str(), int(originTxt.size()), sideFont,
                             RectF(board.GetRight() + pf(6), a.Y - pf(9), pf(42), pf(18)), &leftFmt, &ob);
            }

            // Solvent front line + right annotation.
            if (figure.frontDefined) {
                Pen frontPen(studio_ui::mix(accent, Color(255, 130, 150, 185), 0.35), pf(1.1));
                frontPen.SetDashStyle(DashStyleDash);
                auto a = point(board, -1.0, figure.frontV);
                auto b = point(board, 1.0, figure.frontV);
                g.DrawLine(&frontPen, a, b);
                std::wstring frontTxt = studio_i18n::tr(L"前沿");
                SolidBrush fb(studio_ui::mix(accent, muted, 0.35));
                g.DrawString(frontTxt.c_str(), int(frontTxt.size()), sideFont,
                             RectF(board.GetRight() + pf(6), a.Y - pf(9), pf(42), pf(18)), &leftFmt, &fb);
            }

            // Plate border.
            Pen border(Color(255, 42, 52, 66), pf(1.25));
            g.DrawRectangle(&border, board);

            // Lane labels along the bottom (clickable & double-clickable to rename).
            float laneFontPx = figure.lanes.size() > 7 ? pf(8.5) : figure.lanes.size() > 4 ? pf(10.0) : pf(11.5);
            Font* laneFont = studio_ui::cachedFont(laneFontPx, false);
            Font* laneFontBold = studio_ui::cachedFont(laneFontPx, true);
            StringFormat centerFmt(StringFormat::GenericTypographic());
            centerFmt.SetAlignment(StringAlignmentCenter);
            centerFmt.SetLineAlignment(StringAlignmentCenter);
            centerFmt.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsMeasureTrailingSpaces);
            centerFmt.SetTrimming(StringTrimmingEllipsisCharacter);
            for (size_t i = 0; i < figure.lanes.size(); ++i) {
                auto lr = laneLabelRect(board, i);
                bool selected = (figure.lanes[i].id == laneId);
                bool hovered = (int(i) == hoverLaneLabelIndex);
                if (hovered) {
                    safeRoundFill(g, lr, pf(4), Color(28, accent.GetR(), accent.GetG(), accent.GetB()));
                }
                std::wstring label = laneDisplayText(i);
                bool unnamed = figure.lanes[i].label.empty();
                Color col = selected ? accent : unnamed ? Color(255, 148, 158, 172) : Color(255, 68, 79, 92);
                SolidBrush lb(col);
                g.DrawString(label.c_str(), int(label.size()), selected ? laneFontBold : laneFont, lr, &centerFmt, &lb);
            }

            // Spots & tails.
            for (const auto& spot : figure.spots) {
                auto p = point(board, spot.u, spot.v);
                float radius = float(std::max(3.4 * dpi, spot.radiusU * board.Width * 0.5));
                uint32_t srgba = spot.fillRGBA;
                Color spotColor(BYTE(srgba & 0xFFu), BYTE((srgba >> 24) & 0xFFu),
                                BYTE((srgba >> 16) & 0xFFu), BYTE((srgba >> 8) & 0xFFu));
                if (spotColor.GetA() < 20) spotColor = Color(255, 36, 44, 52);

                for (const auto& slice : studio_tlc::tailSlices(spot)) {
                    PointF vertices[4];
                    for (int i = 0; i < 4; ++i)
                        vertices[i] = point(board, slice.points[size_t(i)].x, slice.points[size_t(i)].y);
                    SolidBrush fade(Color(BYTE(std::round(slice.opacity * 255)),
                                          spotColor.GetR(), spotColor.GetG(), spotColor.GetB()));
                    auto mode = g.GetSmoothingMode();
                    g.SetSmoothingMode(SmoothingModeNone);
                    g.FillPolygon(&fade, vertices, 4);
                    g.SetSmoothingMode(mode);
                }

                if (spot.id == spotId) {
                    SolidBrush halo(Color(34, accent.GetR(), accent.GetG(), accent.GetB()));
                    float hr = radius + pf(6.2);
                    g.FillEllipse(&halo, p.X - hr, p.Y - hr, hr * 2.f, hr * 2.f);
                    SolidBrush whiteRing(Color(255, 255, 255, 255));
                    float wr = radius + pf(3.2);
                    g.FillEllipse(&whiteRing, p.X - wr, p.Y - wr, wr * 2.f, wr * 2.f);
                    Pen activePen(accent, pf(1.8));
                    g.DrawEllipse(&activePen, p.X - wr, p.Y - wr, wr * 2.f, wr * 2.f);
                } else if (spot.id == hoverSpotId) {
                    Pen hoverPen(Color(150, accent.GetR(), accent.GetG(), accent.GetB()), pf(1.3));
                    float hr = radius + pf(3.2);
                    g.DrawEllipse(&hoverPen, p.X - hr, p.Y - hr, hr * 2.f, hr * 2.f);
                }

                SolidBrush spotBrush(spotColor);
                g.FillEllipse(&spotBrush, p.X - radius, p.Y - radius, radius * 2.f, radius * 2.f);
            }

            // Rf labels on spots.
            if (value.showRf) {
                Font* rfFont = studio_ui::cachedFont(pf(10.5), false);
                Font* rfFontBold = studio_ui::cachedFont(pf(10.5), true);
                for (const auto& spot : figure.spots) {
                    if (figure.originV - figure.frontV <= 1e-8) continue;
                    auto p = point(board, spot.u, spot.v);
                    float radius = float(std::max(3.4 * dpi, spot.radiusU * board.Width * 0.5));
                    wchar_t rfTxt[24];
                    swprintf(rfTxt, 24, L"%.2f", studio_tlc::rf(figure, spot));
                    bool sel = (spot.id == spotId);
                    float gap = sel ? pf(6) : pf(4);
                    bool flipLeft = (p.X + radius + gap + pf(30) > board.GetRight() - pf(2));
                    RectF box = flipLeft
                        ? RectF(p.X - radius - gap - pf(34), p.Y - pf(8), pf(34), pf(16))
                        : RectF(p.X + radius + gap, p.Y - pf(8), pf(34), pf(16));
                    StringFormat rfFmt;
                    rfFmt.SetAlignment(flipLeft ? StringAlignmentFar : StringAlignmentNear);
                    rfFmt.SetLineAlignment(StringAlignmentCenter);
                    SolidBrush rfBrush(sel ? ink : muted);
                    g.DrawString(rfTxt, -1, sel ? rfFontBold : rfFont, box, &rfFmt, &rfBrush);
                }
            }

            // Crisp outer border of preview card.
            Pen cardBorder(Color(255, 224, 229, 238), pf(1.0));
            g.DrawRectangle(&cardBorder, 0.5f, 0.5f, float(width) - 1.f, float(height) - 1.f);
        });
    }

    void dragPoint(int x, int y) {
        auto board = boardRect();
        auto spot = r62::experimental::mutableSpot(&figure, spotId);
        if (!spot || board.Height <= 0 || board.Width <= 0) return;
        spot->u = std::max(-0.98, std::min(0.98, 2.0 * (x - board.X) / board.Width - 1.0));
        auto lane = std::min_element(figure.lanes.begin(), figure.lanes.end(),
            [&](const r62::experimental::Lane& a, const r62::experimental::Lane& b) {
                return std::abs(a.u - spot->u) < std::abs(b.u - spot->u);
            });
        bool laneChanged = false;
        if (lane != figure.lanes.end()) {
            laneChanged = (laneId != lane->id);
            spot->laneId = lane->id;
            spot->u = lane->u;
            laneId = lane->id;
        }
        double v = 2.0 * (y - board.Y) / board.Height - 1.0;
        studio_tlc::setRf(figure, *spot, (figure.originV - v) / (figure.originV - figure.frontV));
        if (laneChanged) {
            refresh();
            return;
        }
        const double rf = studio_tlc::rf(figure, *spot);
        updating = true;
        number(223, rf, 3);
        rfDirty = false;
        updating = false;
        setSliderValue(rfSlider, rf);
        refreshSpotRf();
    }

    uint32_t spotAt(int x, int y) const {
        auto board = boardRect();
        double best = 13.0 * dpi;
        uint32_t result = 0;
        for (const auto& spot : figure.spots) {
            auto p = point(board, spot.u, spot.v);
            double distance = std::hypot(p.X - x, p.Y - y);
            if (distance < best) {
                best = distance;
                result = spot.id;
            }
        }
        return result;
    }

    void copySpotTo(int direction) {
        auto original = r62::experimental::findSpot(figure, spotId);
        if (!original) return;
        auto source = *original;
        auto sourceLane = std::find_if(figure.lanes.begin(), figure.lanes.end(),
            [&](const r62::experimental::Lane& lane) { return lane.id == source.laneId; });
        if (sourceLane == figure.lanes.end()) return;
        int index = int(sourceLane - figure.lanes.begin());
        for (int i = 0; i < int(figure.lanes.size()); ++i) {
            if (direction == -1 && i != index - 1) continue;
            if (direction == 1 && i != index + 1) continue;
            if (direction == 0 && i == index) continue;
            auto lane = figure.lanes[size_t(i)];
            if (studio_tlc::spotsIn(figure, lane.id).size() >= 30) continue;
            auto copy = source;
            copy.id = r62::experimental::allocateElementId(&figure);
            copy.laneId = lane.id;
            copy.u = lane.u;
            figure.spots.push_back(copy);
            spotId = copy.id;
            laneId = copy.laneId;
        }
        refresh();
    }

    static LRESULT CALLBACK previewProc(HWND h, UINT message, WPARAM w, LPARAM l) {
        auto* d = reinterpret_cast<TlcDialog*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (message == WM_NCCREATE) {
            d = static_cast<TlcDialog*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
            SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)d);
        }
        if (!d) return DefWindowProcW(h, message, w, l);
        if (message == WM_ERASEBKGND) return 1;
        if (message == WM_PAINT) {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(h, &ps);
            d->paintPreview(dc);
            EndPaint(h, &ps);
            return 0;
        }
        if (message == WM_PRINTCLIENT) {
            d->paintPreview(reinterpret_cast<HDC>(w));
            return 0;
        }
        if (message == WM_LBUTTONDOWN) {
            if (d->renamingLane) d->finishLaneRename(true);
            if (!d->commit()) return 0;
            int x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l);
            int labelLaneIdx = d->laneLabelAt(x, y);
            uint32_t hitSpot = d->spotAt(x, y);
            if (!hitSpot && labelLaneIdx >= 0 && size_t(labelLaneIdx) < d->figure.lanes.size()) {
                d->laneId = d->figure.lanes[size_t(labelLaneIdx)].id;
                d->spotId = 0;
                d->refresh(true);
                SetFocus(h);
                return 0;
            }
            auto board = d->boardRect();
            bool added = false;
            if (hitSpot) {
                d->spotId = hitSpot;
                d->laneId = r62::experimental::findSpot(d->figure, hitSpot)->laneId;
                if ((w & MK_CONTROL) && studio_tlc::spotsIn(d->figure, d->laneId).size() < 30) {
                    auto copy = *r62::experimental::findSpot(d->figure, hitSpot);
                    copy.id = r62::experimental::allocateElementId(&d->figure);
                    d->figure.spots.push_back(copy);
                    d->spotId = copy.id;
                }
            } else if (board.Contains(float(x), float(y))) {
                double u = 2.0 * (x - board.X) / board.Width - 1.0;
                auto lane = std::min_element(d->figure.lanes.begin(), d->figure.lanes.end(),
                    [&](const r62::experimental::Lane& a, const r62::experimental::Lane& b) {
                        return std::abs(a.u - u) < std::abs(b.u - u);
                    });
                if (lane != d->figure.lanes.end()) {
                    d->laneId = lane->id;
                    if (studio_tlc::spotsIn(d->figure, d->laneId).size() < 30) {
                        d->spotId = studio_tlc::addSpot(d->figure, d->frame, d->laneId, d->value.diameter);
                        added = true;
                    } else {
                        return 0;
                    }
                }
            } else {
                return 0;
            }
            d->refresh();
            d->dragging = true;
            d->lastPreviewDragFrame = 0;
            SetFocus(h);
            SetCapture(h);
            if (added) d->dragPoint(x, y);
            paintDragFrame(d->lastPreviewDragFrame, h, d->rfSlider);
            return 0;
        }
        if (message == WM_LBUTTONDBLCLK) {
            int x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l);
            auto id = d->spotAt(x, y);
            if (id) {
                d->spotId = id;
                d->laneId = r62::experimental::findSpot(d->figure, id)->laneId;
                d->refresh();
                return 0;
            }
            int labelLaneIdx = d->laneLabelAt(x, y);
            if (labelLaneIdx >= 0 && size_t(labelLaneIdx) < d->figure.lanes.size()) {
                d->beginLaneRename(d->figure.lanes[size_t(labelLaneIdx)].id);
                return 0;
            }
            return 0;
        }
        if (message == WM_RBUTTONUP) {
            int x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l);
            auto id = d->spotAt(x, y);
            if (!id || !d->commit()) return 0;
            d->spotId = id;
            d->laneId = r62::experimental::findSpot(d->figure, id)->laneId;
            HMENU menu = CreatePopupMenu();
            studio_i18n::appendMenu(menu, MF_STRING, 1, L"复制到左侧");
            studio_i18n::appendMenu(menu, MF_STRING, 2, L"复制到右侧");
            studio_i18n::appendMenu(menu, MF_STRING, 3, L"复制到全部样品列");
            studio_i18n::appendMenu(menu, MF_STRING, 4, L"删除斑点");
            POINT screen = {x, y};
            ClientToScreen(h, &screen);
            int choice = contextmenu::show(contextmenu::TlcEditor, menu,
                                           TPM_RETURNCMD | TPM_RIGHTBUTTON, screen.x, screen.y, 0, h, nullptr);
            DestroyMenu(menu);
            if (choice >= 1 && choice <= 3) d->copySpotTo(choice == 1 ? -1 : choice == 2 ? 1 : 0);
            if (choice == 4) {
                d->figure.spots.erase(
                    std::remove_if(d->figure.spots.begin(), d->figure.spots.end(),
                                   [&](const r62::experimental::Spot& spot) { return spot.id == id; }),
                    d->figure.spots.end());
                d->spotId = 0;
                d->refresh();
            }
            return 0;
        }
        if (message == WM_GETDLGCODE) {
            return DLGC_WANTARROWS;
        }
        if (message == WM_KEYDOWN) {
            if (w == VK_DELETE && d->spotId) {
                auto id = d->spotId;
                d->figure.spots.erase(
                    std::remove_if(d->figure.spots.begin(), d->figure.spots.end(),
                                   [&](const r62::experimental::Spot& spot) { return spot.id == id; }),
                    d->figure.spots.end());
                d->spotId = 0;
                d->refresh();
                return 0;
            }
            if ((w == VK_UP || w == VK_DOWN) && d->spotId) {
                if (auto spot = r62::experimental::mutableSpot(&d->figure, d->spotId)) {
                    double step = (GetKeyState(VK_SHIFT) < 0) ? 0.05 : 0.01;
                    double nextRf = studio_tlc::rf(d->figure, *spot) + (w == VK_UP ? step : -step);
                    studio_tlc::setRf(d->figure, *spot, nextRf);
                    d->updating = true;
                    d->number(223, studio_tlc::rf(d->figure, *spot), 3);
                    d->rfDirty = false;
                    d->updating = false;
                    d->refresh(false);
                }
                return 0;
            }
        }
        if (message == WM_MOUSEMOVE) {
            int x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l);
            if (d->dragging) {
                d->dragPoint(x, y);
                paintDragFrame(d->lastPreviewDragFrame, h, d->rfSlider);
                return 0;
            }
            if (!d->previewTracking) {
                TRACKMOUSEEVENT tme = {sizeof(tme), TME_LEAVE, h, 0};
                TrackMouseEvent(&tme);
                d->previewTracking = true;
            }
            uint32_t hs = d->spotAt(x, y);
            int hl = hs ? -1 : d->laneLabelAt(x, y);
            if (hs != d->hoverSpotId || hl != d->hoverLaneLabelIndex) {
                d->hoverSpotId = hs;
                d->hoverLaneLabelIndex = hl;
                InvalidateRect(h, nullptr, FALSE);
            }
            return 0;
        }
        if (message == WM_MOUSELEAVE) {
            d->previewTracking = false;
            if (d->hoverSpotId || d->hoverLaneLabelIndex != -1) {
                d->hoverSpotId = 0;
                d->hoverLaneLabelIndex = -1;
                InvalidateRect(h, nullptr, FALSE);
            }
            return 0;
        }
        if (message == WM_LBUTTONUP && d->dragging) {
            d->dragPoint(GET_X_LPARAM(l), GET_Y_LPARAM(l));
            d->dragging = false;
            ReleaseCapture();
            UpdateWindow(h);
            if (d->rfSlider) UpdateWindow(d->rfSlider);
            return 0;
        }
        if (message == WM_CAPTURECHANGED) d->dragging = false;
        return DefWindowProcW(h, message, w, l);
    }

    // ---- Responsive layout ----
    void createFonts() {
        if (font) DeleteObject(font);
        if (fontBold) DeleteObject(fontBold);
        if (fontSmall) DeleteObject(fontSmall);
        if (fontMono) DeleteObject(fontMono);
        font = CreateFontW(-px(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI");
        fontBold = CreateFontW(-px(13), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI");
        fontSmall = CreateFontW(-px(11.5), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI");
        fontMono = CreateFontW(-px(12.5), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Consolas");
        for (int id : {212, 223, 203, 232, 233}) {
            if (HWND c = GetDlgItem(hwnd, id)) SendMessageW(c, WM_SETFONT, (WPARAM)(id == 212 ? font : fontMono), TRUE);
        }
        if (HWND list = GetDlgItem(hwnd, 220)) {
            SendMessageW(list, WM_SETFONT, (WPARAM)font, TRUE);
            SendMessageW(list, LB_SETITEMHEIGHT, 0, px(32));
        }
    }

    void placeEditInFrame(int id, const RECT& frameRc, int padX, bool visible) {
        HWND c = GetDlgItem(hwnd, id);
        if (!c) return;
        int frameH = std::max(8, int(frameRc.bottom - frameRc.top));
        int editH = std::min(px(18), std::max(8, frameH - std::max(4, px(4))));
        int y = frameRc.top + std::max(1, (frameH - editH) / 2);
        int w = std::max(8, int(frameRc.right - frameRc.left) - padX * 2);
        SetWindowPos(c, nullptr, frameRc.left + padX, y, w, editH, SWP_NOZORDER | SWP_NOACTIVATE);
        ShowWindow(c, visible ? SW_SHOW : SW_HIDE);
    }

    void placeChild(HWND c, int x, int y, int w, int h, bool visible) {
        if (!c) return;
        SetWindowPos(c, nullptr, x, y, std::max(0, w), std::max(0, h), SWP_NOZORDER | SWP_NOACTIVATE);
        ShowWindow(c, visible ? SW_SHOW : SW_HIDE);
    }

    void layout() {
        if (!hwnd) return;
        RECT rc = {};
        GetClientRect(hwnd, &rc);
        if (rc.right <= 0 || rc.bottom <= 0) return;
        int cw = int(rc.right);
        int ch = int(rc.bottom);

        const int footerH = px(48);
        footerTopPx = std::max(px(120), ch - footerH);
        bodyBottomPx = footerTopPx;
        footerRect = {0, footerTopPx, cw, ch};

        // Left column width scales cleanly and never starves the right preview column.
        int maxLeft = std::min(px(336), std::max(px(260), cw - px(250)));
        int minLeft = std::min(px(286), maxLeft);
        leftWidthPx = std::max(minLeft, std::min(maxLeft, int(std::lround(cw * 0.375))));
        const int padL = px(16);
        const int padR = px(16);
        const int colW = std::max(px(180), leftWidthPx - padL - padR);

        // Compute lane chip wrapping for the exact column width without jumping laneStrip.
        recomputeChips(colW);
        const int stripH = desiredLaneStripHeightPx();

        // Compute left-panel natural content height so default compact dialog needs zero vertical scroll,
        // while gracefully enabling vertical scroll on very short screens.
        const int propsCardH = px(224);
        const int fixedOverhead = px(10) + px(22) + stripH + px(6) + px(30) + px(10) +
                                  px(22) + px(6) + px(32) + px(10) + propsCardH + px(10);
        int availSpotH = bodyBottomPx - fixedOverhead;
        int spotListH = std::max(px(68), std::min(px(116), availSpotH));
        int totalLeftH = fixedOverhead + spotListH;

        leftMaxScroll = std::max(0, totalLeftH - bodyBottomPx);
        leftScrollY = std::max(0, std::min(leftScrollY, leftMaxScroll));

        // Strict clipping so scrolled left controls never bleed over the footer bar.
        auto visLeft = [&](int top, int bottom) {
            return top >= 0 && bottom <= bodyBottomPx - px(2);
        };

        int y = px(10) - leftScrollY;

        // Section 1: 样品列
        laneHeaderRect = {padL, y, padL + colW, y + px(18)};
        y += px(22);

        placeChild(laneStrip, padL, y, colW, stripH, visLeft(y, y + stripH));
        y += stripH + px(6);

        int delLaneW = px(56);
        int gap = px(8);
        laneEditFrame = {padL, y, padL + colW - delLaneW - gap, y + px(30)};
        placeEditInFrame(212, laneEditFrame, px(9), visLeft(y, y + px(30)));
        placeChild(GetDlgItem(hwnd, 211), laneEditFrame.right + gap, y, delLaneW, px(30), visLeft(y, y + px(30)));
        y += px(30) + px(10);

        // Section 2: 斑点
        spotHeaderRect = {padL, y, padL + colW, y + px(18)};
        int delSpotW = px(44);
        placeChild(GetDlgItem(hwnd, 222), padL + colW - delSpotW, y - px(2), delSpotW, px(22), visLeft(y, y + px(22)));
        y += px(22);

        placeChild(GetDlgItem(hwnd, 220), padL, y, colW, spotListH, visLeft(y, y + spotListH));
        y += spotListH + px(6);

        placeChild(GetDlgItem(hwnd, 221), padL, y, colW, px(32), visLeft(y, y + px(32)));
        y += px(32) + px(10);

        // Section 3: 斑点属性 card (exact internal height = 224 DIP)
        propsCardRect = {padL, y, padL + colW, y + propsCardH};
        int cx = padL + px(14);
        int cwIn = colW - px(28);
        int cy = y + px(9);

        // Segmented toggle [仅所选 | 全部斑点]
        int segW = px(132);
        int segH = px(24);
        segTrackRect = {cx + cwIn - segW, cy - px(1), cx + cwIn, cy - px(1) + segH};
        placeChild(GetDlgItem(hwnd, 231), segTrackRect.left + px(2), segTrackRect.top + px(2),
                   (segW - px(4)) / 2, segH - px(4), visLeft(segTrackRect.top, segTrackRect.bottom));
        placeChild(GetDlgItem(hwnd, 230), segTrackRect.left + px(2) + (segW - px(4)) / 2, segTrackRect.top + px(2),
                   segW - px(4) - (segW - px(4)) / 2, segH - px(4), visLeft(segTrackRect.top, segTrackRect.bottom));
        cy += px(28);

        // Rf row
        int stepW = px(26), rfEditW = px(70), rowH = px(24);
        rfLabelRect = {cx, cy, cx + px(48), cy + rowH};
        int rfRight = cx + cwIn;
        placeChild(GetDlgItem(hwnd, 226), rfRight - stepW, cy, stepW, rowH, visLeft(cy, cy + rowH));
        rfEditFrame = {rfRight - stepW - px(5) - rfEditW, cy, rfRight - stepW - px(5), cy + rowH};
        placeEditInFrame(223, rfEditFrame, px(6), visLeft(cy, cy + rowH));
        placeChild(GetDlgItem(hwnd, 225), rfEditFrame.left - px(5) - stepW, cy, stepW, rowH, visLeft(cy, cy + rowH));
        cy += rowH + px(2);

        placeChild(rfSlider, cx - px(4), cy, cwIn + px(8), px(18), visLeft(cy, cy + px(18)));
        cy += px(18);
        rfMinRect = {cx, cy, cx + cwIn / 2, cy + px(13)};
        rfMaxRect = {cx + cwIn / 2, cy, cx + cwIn, cy + px(13)};
        cy += px(16);

        // 斑点直径 row
        int numBoxW = px(56), unitW = px(18);
        diamLabelRect = {cx, cy, cx + px(66), cy + rowH};
        diamUnitRect = {cx + cwIn - unitW, cy, cx + cwIn, cy + rowH};
        diamEditFrame = {diamUnitRect.left - px(4) - numBoxW, cy, diamUnitRect.left - px(4), cy + rowH};
        placeEditInFrame(203, diamEditFrame, px(6), visLeft(cy, cy + rowH));
        int diamSliderX = diamLabelRect.right + px(4);
        int diamSliderW = std::max(px(40), int(diamEditFrame.left) - diamSliderX - px(8));
        placeChild(diamSlider, diamSliderX, cy + px(2), diamSliderW, px(20), visLeft(cy, cy + rowH));
        cy += rowH + px(7);

        // Divider inside card
        tailDividerRect = {cx, cy, cx + cwIn, cy + 1};
        cy += px(7);

        // 拖尾效果 row
        tailToggleLabelRect = {cx, cy, cx + px(120), cy + px(22)};
        placeChild(GetDlgItem(hwnd, 234), cx + cwIn - px(42), cy, px(42), px(22), visLeft(cy, cy + px(22)));
        cy += px(26);

        // 长度 (板高 %) row
        tailLenLabelRect = {cx, cy, cx + px(92), cy + px(24)};
        tailLenFrame = {cx + cwIn - numBoxW, cy, cx + cwIn, cy + px(24)};
        placeEditInFrame(232, tailLenFrame, px(6), visLeft(cy, cy + px(24)));
        int tlSliderX = tailLenLabelRect.right + px(4);
        int tlSliderW = std::max(px(36), int(tailLenFrame.left) - tlSliderX - px(8));
        placeChild(tailLenSlider, tlSliderX, cy + px(2), tlSliderW, px(20), visLeft(cy, cy + px(24)));
        cy += px(28);

        // 不透明度 (%) row
        tailOpLabelRect = {cx, cy, cx + px(92), cy + px(24)};
        tailOpFrame = {cx + cwIn - numBoxW, cy, cx + cwIn, cy + px(24)};
        placeEditInFrame(233, tailOpFrame, px(6), visLeft(cy, cy + px(24)));
        int toSliderX = tailOpLabelRect.right + px(4);
        int toSliderW = std::max(px(36), int(tailOpFrame.left) - toSliderX - px(8));
        placeChild(tailOpSlider, toSliderX, cy + px(2), toSliderW, px(20), visLeft(cy, cy + px(24)));

        // ---- Right panel: Preview header + pill toggles + wide live preview + hint ----
        int rx = leftWidthPx + px(18);
        int rw = std::max(px(200), cw - leftWidthPx - px(36));
        int ry = px(12);
        previewHeaderRect = {rx, ry, rx + px(42), ry + px(28)};

        // Measure & lay out the 4 toggle chips cleanly (wrap onto 2 rows only if very narrow).
        const int pillIds[4] = {204, 205, 206, 207};
        const int pillBaseW[4] = {74, 62, 74, 68};
        int pxCur = rx + px(44);
        int pyCur = ry;
        int pillH = px(28);
        int pillGap = px(7);
        for (int i = 0; i < 4; ++i) {
            int pw = px(pillBaseW[i]);
            if (pxCur > rx + px(44) && pxCur + pw > rx + rw) {
                pxCur = rx;
                pyCur += pillH + px(6);
            }
            placeChild(GetDlgItem(hwnd, pillIds[i]), pxCur, pyCur, pw, pillH, true);
            pxCur += pw + pillGap;
        }
        int previewTop = pyCur + pillH + px(10);
        int hintH = px(36);
        int previewH = std::max(px(140), bodyBottomPx - previewTop - hintH - px(12));
        placeChild(preview, rx, previewTop, rw, previewH, true);
        previewHintRect = {rx, previewTop + previewH + px(7), rx + rw, bodyBottomPx - px(5)};

        // ---- Footer buttons ----
        int btnH = px(32);
        int btnY = footerTopPx + (footerH - btnH) / 2;
        int applyW = editing ? px(80) : px(106);
        int cancelW = px(74);
        int rightEdge = cw - px(18);
        placeChild(GetDlgItem(hwnd, IDOK), rightEdge - applyW, btnY, applyW, btnH, true);
        placeChild(GetDlgItem(hwnd, IDCANCEL), rightEdge - applyW - px(10) - cancelW, btnY, cancelW, btnH, true);

        // Keep hidden compatibility controls parked safely out of sight.
        placeChild(GetDlgItem(hwnd, 201), 0, 0, 0, 0, false);
        placeChild(GetDlgItem(hwnd, 202), 0, 0, 0, 0, false);
        placeChild(GetDlgItem(hwnd, 210), 0, 0, 0, 0, false);

        InvalidateRect(hwnd, nullptr, FALSE);
    }

    // ---- Dialog background, section titles, cards, edit borders, footer ----
    void paintDialog(HDC dc) {
        using namespace Gdiplus;
        RECT rc = {};
        GetClientRect(hwnd, &rc);
        int width = int(rc.right), height = int(rc.bottom);
        if (width <= 0 || height <= 0) return;
        paintOpaqueSurface(dc, 0, 0, width, height, studio_ui::dialogPalette().frame, [&](Graphics& g) {
            const auto& skin = studio_ui::dialogPalette();
            const Color accent = skin.accent;
            const Color ink = studio_ui::dialogInk();
            const Color muted = studio_ui::dialogMuted();
            const Color divider=skin.border;

            const int leftW = std::max(0, std::min(width, leftWidthPx));
            const int bodyH = std::max(0, std::min(height, bodyBottomPx));
            const int footTop = std::max(0, std::min(height, footerTopPx));

            // Surfaces: Left white panel, Right soft surface, Bottom footer bar.
            SolidBrush leftBg(studio_ui::dialogPalette().panel);
            SolidBrush rightBg(studio_ui::dialogPalette().frame);
            SolidBrush footerBg(studio_ui::dialogPalette().frame);
            if (leftW > 0 && bodyH > 0) g.FillRectangle(&leftBg, 0, 0, leftW, bodyH);
            if (width > leftW && bodyH > 0) g.FillRectangle(&rightBg, leftW, 0, width - leftW, bodyH);
            if (height > footTop) g.FillRectangle(&footerBg, 0, footTop, width, height - footTop);

            // Clipped left panel content so narrow-height scroll never bleeds into footer.
            auto st = g.Save();
            g.SetClip(RectF(0, 0, float(leftW), float(bodyH)));

            auto drawTxt = [&](const std::wstring& s, const RECT& r, float sz, Color c, bool bold = false,
                               StringAlignment align = StringAlignmentNear, bool literal = false) {
                std::wstring out = literal ? s : studio_i18n::tr(s);
                Font* f = studio_ui::cachedFont(pf(sz), bold);
                SolidBrush br(c);
                StringFormat fmt;
                fmt.SetAlignment(align);
                fmt.SetLineAlignment(StringAlignmentCenter);
                fmt.SetFormatFlags(StringFormatFlagsNoWrap);
                fmt.SetTrimming(StringTrimmingEllipsisCharacter);
                g.DrawString(out.c_str(), int(out.size()), f,
                             RectF(float(r.left), float(r.top), float(r.right - r.left), float(r.bottom - r.top)),
                             &fmt, &br);
            };

            auto drawEditBox = [&](const RECT& r, int editId, bool enabled = true) {
                bool focused = (GetFocus() == GetDlgItem(hwnd, editId));
                RectF rf(float(r.left) + 0.5f, float(r.top) + 0.5f,
                         float(r.right - r.left) - 1.f, float(r.bottom - r.top) - 1.f);
                GraphicsPath p;
                safeRoundPath(p, rf, pf(6));
                SolidBrush fb(enabled ? studio_ui::dialogPalette().panel : studio_ui::dialogPalette().soft);
                Color bd = focused ? accent : Color(255, 212, 218, 228);
                Pen bp(bd, focused ? pf(1.4) : pf(1.0));
                g.FillPath(&fb, &p);
                g.DrawPath(&bp, &p);
            };

            // Section 1 header: 样品列 | N 列
            drawTxt(L"样品列", laneHeaderRect, 13.0f, ink, true);
            std::wstring laneCountTxt = std::to_wstring(figure.lanes.size()) + L" " + studio_i18n::tr(L"列");
            drawTxt(laneCountTxt, laneHeaderRect, 11.5f, muted, false, StringAlignmentFar, true);

            // Lane name edit frame
            drawEditBox(laneEditFrame, 212, true);

            // Section 2 header: 斑点 | N / 30  [删除]
            drawTxt(L"斑点", spotHeaderRect, 13.0f, ink, true);
            RECT spotCountRc = spotHeaderRect;
            spotCountRc.right -= px(50);
            auto owned = studio_tlc::spotsIn(figure, laneId);
            std::wstring spotCountTxt = std::to_wstring(owned.size()) + L" / 30";
            drawTxt(spotCountTxt, spotCountRc, 11.5f, muted, false, StringAlignmentFar, true);

            // Section 3: 斑点属性 card
            {
                RectF cr(float(propsCardRect.left) + 0.5f, float(propsCardRect.top) + 0.5f,
                         float(propsCardRect.right - propsCardRect.left) - 1.f,
                         float(propsCardRect.bottom - propsCardRect.top) - 1.f);
                GraphicsPath cp;
                safeRoundPath(cp, cr, pf(10));
                SolidBrush cb(studio_ui::dialogPalette().soft);
                Pen cpen(Color(255, 226, 231, 240), pf(1.0));
                g.FillPath(&cb, &cp);
                g.DrawPath(&cpen, &cp);

                // Card header title
                RECT titleRc = {propsCardRect.left + px(14), propsCardRect.top + px(10),
                                segTrackRect.left - px(6), propsCardRect.top + px(36)};
                drawTxt(L"斑点属性", titleRc, 12.5f, ink, true);

                // Segmented track pill behind [仅所选 | 全部斑点]
                safeRoundFill(g, RectF(float(segTrackRect.left), float(segTrackRect.top),
                                       float(segTrackRect.right - segTrackRect.left),
                                       float(segTrackRect.bottom - segTrackRect.top)),
                              pf(6.5), studio_ui::dialogPalette().soft);

                const bool hasSpot = spotId != 0;
                drawTxt(L"Rf", rfLabelRect, 12.5f, hasSpot ? ink : muted, false);
                drawEditBox(rfEditFrame, 223, hasSpot);
                drawTxt(L"0 起点", rfMinRect, 10.5f, muted, false);
                drawTxt(L"1 前沿", rfMaxRect, 10.5f, muted, false, StringAlignmentFar);

                drawTxt(L"斑点直径", diamLabelRect, 12.0f, ink, false);
                drawEditBox(diamEditFrame, 203, true);
                drawTxt(L"磅", diamUnitRect, 11.5f, muted, false, StringAlignmentFar);

                Pen divPen(Color(255, 228, 232, 240), 1.f);
                g.DrawLine(&divPen, float(tailDividerRect.left), float(tailDividerRect.top),
                           float(tailDividerRect.right), float(tailDividerRect.top));

                drawTxt(L"拖尾效果", tailToggleLabelRect, 12.0f, hasSpot ? ink : muted, false);
                drawTxt(L"长度 (板高 %)", tailLenLabelRect, 11.5f, hasSpot ? muted : Color(255, 170, 178, 190), false);
                drawEditBox(tailLenFrame, 232, hasSpot);
                drawTxt(L"不透明度 (%)", tailOpLabelRect, 11.5f, hasSpot ? muted : Color(255, 170, 178, 190), false);
                drawEditBox(tailOpFrame, 233, hasSpot);
            }

            // Subtle vertical scroll indicator on left panel if scrollable.
            if (leftMaxScroll > 0) {
                float trackH = float(bodyH) - pf(16);
                float totalH = float(bodyH + leftMaxScroll);
                float thumbH = std::max(pf(24), trackH * float(bodyH) / totalH);
                float thumbY = pf(8) + (trackH - thumbH) * (float(leftScrollY) / float(leftMaxScroll));
                safeRoundFill(g, RectF(float(leftW) - pf(6), thumbY, pf(3.5), thumbH), pf(2),
                              Color(95, 120, 134, 152));
            }
            g.Restore(st);

            // Vertical & horizontal structural dividers.
            Pen divLine(divider, 1.f);
            g.DrawLine(&divLine, float(leftW), 0.f, float(leftW), float(bodyH));
            g.DrawLine(&divLine, 0.f, float(footTop), float(width), float(footTop));

            // Right header: 预览
            drawTxt(L"预览", previewHeaderRect, 13.0f, ink, true);

            // Preview hint bar with subtle info circle icon.
            {
                float ix = float(previewHintRect.left) + pf(2);
                float iy = float(previewHintRect.top) + pf(4);
                float id = pf(13);
                Pen ip(muted, pf(1.1));
                g.DrawEllipse(&ip, ix, iy, id, id);
                Font* ifont = studio_ui::cachedFont(pf(9.5), true);
                SolidBrush ibr(muted);
                StringFormat cf;
                cf.SetAlignment(StringAlignmentCenter);
                cf.SetLineAlignment(StringAlignmentCenter);
                g.DrawString(L"i", 1, ifont, RectF(ix, iy, id, id), &cf, &ibr);

                std::wstring hint = studio_i18n::tr(
                    L"拖动斑点调整 Rf；在板上空白处单击添加斑点。Delete 删除，↑↓ 微调 Rf，双击样品名称重命名。");
                Font* hf = studio_ui::cachedFont(pf(11.0), false);
                StringFormat hfmt;
                hfmt.SetAlignment(StringAlignmentNear);
                hfmt.SetLineAlignment(StringAlignmentNear);
                hfmt.SetTrimming(StringTrimmingEllipsisWord);
                RectF hr(ix + id + pf(7), float(previewHintRect.top) + pf(1),
                         std::max(pf(60), float(previewHintRect.right - previewHintRect.left) - id - pf(10)),
                         float(previewHintRect.bottom - previewHintRect.top));
                g.DrawString(hint.c_str(), int(hint.size()), hf, hr, &hfmt, &ibr);
            }

            // Footer status indicator: green dot + sync text.
            {
                float dotD = pf(7);
                float dotX = float(px(18));
                float dotY = float(footTop) + (float(height - footTop) - dotD) * 0.5f;
                SolidBrush greenDot(Color(255, 22, 163, 74));
                g.FillEllipse(&greenDot, dotX, dotY, dotD, dotD);

                RECT statusRc = {px(32), footTop, std::max(px(80), width - px(196)), height};
                drawTxt(L"修改实时同步到预览", statusRc, 11.5f, muted, false);
            }
        });
    }

    // ---- Owner-drawn spot list item ----
    void drawSpotItem(DRAWITEMSTRUCT* dis) {
        if (!dis || dis->itemID == UINT(-1)) return;
        using namespace Gdiplus;
        int w = int(dis->rcItem.right - dis->rcItem.left);
        int h = int(dis->rcItem.bottom - dis->rcItem.top);
        if (w <= 0 || h <= 0) return;
        paintOpaqueSurface(dis->hDC, int(dis->rcItem.left), int(dis->rcItem.top), w, h,
                           studio_ui::dialogPalette().panel, [&](Graphics& g) {
            const auto& skin = studio_ui::dialogPalette();
            const Color accent = skin.accent;
            const Color ink = studio_ui::dialogInk();
            const Color muted = studio_ui::dialogMuted();
            const bool selected = (dis->itemState & ODS_SELECTED) != 0;

            RectF r(1.f, pf(2), float(w) - 2.f, float(h) - pf(4));
            if (selected) {
                GraphicsPath p;
                safeRoundPath(p, r, pf(7));
                SolidBrush fb(studio_ui::mix(studio_ui::dialogPalette().panel, accent, 0.11));
                Pen bp(accent, pf(1.15));
                g.FillPath(&fb, &p);
                g.DrawPath(&bp, &p);
            }

            // Bullet dot
            float dotD = pf(8.5);
            float dotX = r.X + pf(11);
            float dotY = r.Y + (r.Height - dotD) * 0.5f;
            SolidBrush dotBr(ink);
            g.FillEllipse(&dotBr, dotX, dotY, dotD, dotD);

            wchar_t leftTxt[32] = {}, rightTxt[32] = {};
            SendMessageW(dis->hwndItem, LB_GETTEXT, dis->itemID, (LPARAM)leftTxt);
            const LRESULT item = SendMessageW(dis->hwndItem, LB_GETITEMDATA, dis->itemID, 0);
            if (item != LB_ERR) {
                if (const auto* spot = r62::experimental::findSpot(figure, uint32_t(item)))
                    swprintf(rightTxt, 32, L"Rf %.3f", studio_tlc::rf(figure, *spot));
            }

            StringFormat leftFmt;
            leftFmt.SetAlignment(StringAlignmentNear);
            leftFmt.SetLineAlignment(StringAlignmentCenter);
            leftFmt.SetFormatFlags(StringFormatFlagsNoWrap);
            StringFormat rightFmt;
            rightFmt.SetAlignment(StringAlignmentFar);
            rightFmt.SetLineAlignment(StringAlignmentCenter);
            rightFmt.SetFormatFlags(StringFormatFlagsNoWrap);

            SolidBrush lb(ink);
            SolidBrush rb(selected ? skin.strong : muted);
            RectF lBox(dotX + dotD + pf(9), r.Y, std::max(pf(40), r.Width - pf(108)), r.Height);
            RectF rBox(r.GetRight() - pf(86), r.Y, pf(76), r.Height);
            g.DrawString(leftTxt, -1,
                         studio_ui::cachedFont(pf(12.5), selected), lBox, &leftFmt, &lb);
            if (rightTxt[0]) {
                Font mono(L"Consolas", pf(11.5), FontStyleRegular, UnitPixel);
                g.DrawString(rightTxt, -1, &mono, rBox, &rightFmt, &rb);
            }
        });
    }

    HWND createSlider(int id, double minVal, double maxVal, double initial) {
        auto* st = new SliderState();
        st->dialog = this;
        st->id = id;
        st->minVal = minVal;
        st->maxVal = maxVal;
        st->val = initial;
        return CreateWindowExW(0, L"MoleculeStudioTlcSlider", L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_TABSTOP,
                               0, 0, 10, 10, hwnd, (HMENU)(INT_PTR)id, GetModuleHandleW(0), st);
    }

    static INT_PTR CALLBACK proc(HWND h, UINT message, WPARAM w, LPARAM l) {
        auto* d = reinterpret_cast<TlcDialog*>(GetWindowLongPtrW(h, DWLP_USER));
        if (message == WM_INITDIALOG) {
            d = reinterpret_cast<TlcDialog*>(l);
            SetWindowLongPtrW(h, DWLP_USER, (LONG_PTR)d);
            d->hwnd = h;
            d->initialized = false;
            d->prepare();
            studio_i18n::setWindowText(h, d->editing ? L"薄层板 · 样品与斑点" : L"新建薄层板 · 样品与斑点");

            HWND ownerWnd = GetParent(h);
            UINT initDpi = ownerWnd ? GetDpiForWindow(ownerWnd) : 0;
            if (!initDpi) initDpi = GetDpiForWindow(h);
            if (!initDpi) initDpi = 96;
            d->dpi = double(initDpi) / 96.0;

            d->whiteBrush = CreateSolidBrush(RGB(255, 255, 255));
            d->cardBrush = CreateSolidBrush(RGB(248, 249, 252));
            d->panelBrush = CreateSolidBrush(RGB(249, 250, 252));
            d->disabledBrush = CreateSolidBrush(RGB(245, 247, 250));

            auto sizeAndCenterForDpi = [&](UINT targetDpi) {
                d->dpi = double(std::max(96u, targetDpi)) / 96.0;
                RECT work = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
                HMONITOR mon = MonitorFromWindow(ownerWnd ? ownerWnd : h, MONITOR_DEFAULTTONEAREST);
                MONITORINFO mi = {};
                mi.cbSize = sizeof(mi);
                if (mon && GetMonitorInfoW(mon, &mi)) work = mi.rcWork;
                int workW = std::max(320, int(work.right - work.left));
                int workH = std::max(240, int(work.bottom - work.top));

                // Compact fitted default client area (860x588 DIP): fits cleanly with zero vertical scroll
                // at default state and stays comfortably within monitor work areas at 100/125/150/175/200% DPI.
                RECT desired = {0, 0, d->px(860), d->px(588)};
                AdjustWindowRectExForDpi(&desired, DWORD(GetWindowLongPtrW(h, GWL_STYLE)), FALSE,
                                         DWORD(GetWindowLongPtrW(h, GWL_EXSTYLE)), std::max(96u, targetDpi));
                int maxW = std::max(320, workW - d->px(24));
                int maxH = std::max(240, workH - d->px(24));
                int winW = std::min(int(desired.right - desired.left), maxW);
                int winH = std::min(int(desired.bottom - desired.top), maxH);

                RECT owner = work;
                if (ownerWnd && IsWindow(ownerWnd)) GetWindowRect(ownerWnd, &owner);
                int ox = owner.left + ((owner.right - owner.left) - winW) / 2;
                int oy = owner.top + ((owner.bottom - owner.top) - winH) / 2;
                ox = std::max(int(work.left), std::min(ox, int(work.right) - winW));
                oy = std::max(int(work.top), std::min(oy, int(work.bottom) - winH));
                SetWindowPos(h, 0, ox, oy, winW, winH, SWP_NOZORDER | SWP_NOACTIVATE);
            };

            sizeAndCenterForDpi(initDpi);
            UINT actualDpi = GetDpiForWindow(h);
            if (actualDpi && actualDpi != initDpi) {
                sizeAndCenterForDpi(actualDpi);
            }

            // Register custom child window classes.
            WNDCLASSW prevCls = {};
            prevCls.style = CS_DBLCLKS;
            prevCls.lpfnWndProc = previewProc;
            prevCls.hInstance = GetModuleHandleW(0);
            prevCls.hCursor = LoadCursorW(0, MAKEINTRESOURCEW(32649));
            prevCls.lpszClassName = L"MoleculeStudioTlcPreview";
            RegisterClassW(&prevCls);

            WNDCLASSW stripCls = {};
            stripCls.style = CS_DBLCLKS;
            stripCls.lpfnWndProc = laneStripProc;
            stripCls.hInstance = GetModuleHandleW(0);
            stripCls.hCursor = LoadCursorW(0, MAKEINTRESOURCEW(32649));
            stripCls.lpszClassName = L"MoleculeStudioTlcLaneStrip";
            RegisterClassW(&stripCls);

            WNDCLASSW sliderCls = {};
            sliderCls.lpfnWndProc = sliderProc;
            sliderCls.hInstance = GetModuleHandleW(0);
            sliderCls.hCursor = LoadCursorW(0, MAKEINTRESOURCEW(32649));
            sliderCls.lpszClassName = L"MoleculeStudioTlcSlider";
            RegisterClassW(&sliderCls);

            auto mk = [&](const wchar_t* cls, const wchar_t* label, int id, DWORD style, DWORD exStyle = 0) {
                return studio_i18n::createWindowEx(exStyle, cls, label, WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | style,
                                                   0, 0, 10, 10, h, (HMENU)(INT_PTR)id, GetModuleHandleW(0), 0);
            };

            // Hidden compatibility controls (keep exact IDs 201, 202, 210 accessible via GetDlgItem).
            studio_i18n::createWindowEx(0, L"COMBOBOX", L"", WS_CHILD | CBS_DROPDOWNLIST | WS_VSCROLL,
                                        0, 0, 0, 0, h, (HMENU)201, GetModuleHandleW(0), 0);
            studio_i18n::createWindowEx(0, L"EDIT", L"", WS_CHILD | ES_NUMBER,
                                        0, 0, 0, 0, h, (HMENU)202, GetModuleHandleW(0), 0);
            studio_i18n::createWindowEx(0, L"BUTTON", L"+", WS_CHILD,
                                        0, 0, 0, 0, h, (HMENU)210, GetModuleHandleW(0), 0);

            // Lane chip strip & rename row
            d->laneStrip = CreateWindowExW(0, L"MoleculeStudioTlcLaneStrip", L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_TABSTOP,
                                           0, 0, 10, 10, h, (HMENU)240, GetModuleHandleW(0), d);
            HWND laneEdit = mk(L"EDIT", L"", 212, WS_TABSTOP | ES_AUTOHSCROLL);
            SetWindowSubclass(laneEdit, laneEditProc, 0x7120, (DWORD_PTR)d);
            mk(L"BUTTON", L"删除", 211, WS_TABSTOP);
            d->styleButton(211, BtnSecondary);

            // Spot list & actions
            HWND spotList = mk(L"LISTBOX", L"", 220,
                               WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS);
            SetWindowSubclass(spotList, spotListProc, 0x7121, (DWORD_PTR)d);
            mk(L"BUTTON", L"+ 添加斑点", 221, WS_TABSTOP);
            d->styleButton(221, BtnDashed);
            mk(L"BUTTON", L"删除", 222, WS_TABSTOP);
            d->styleButton(222, BtnGhostDanger);

            // Spot properties card controls
            mk(L"BUTTON", L"仅所选", 231, BS_AUTOCHECKBOX | WS_TABSTOP);
            d->styleButton(231, BtnSegmentLeft);
            mk(L"BUTTON", L"全部斑点", 230, BS_AUTOCHECKBOX | WS_TABSTOP);
            d->styleButton(230, BtnSegmentRight);

            mk(L"BUTTON", L"−", 225, WS_TABSTOP);
            d->styleButton(225, BtnStepper);
            mk(L"EDIT", L"", 223, WS_TABSTOP | ES_AUTOHSCROLL | ES_CENTER);
            mk(L"BUTTON", L"+", 226, WS_TABSTOP);
            d->styleButton(226, BtnStepper);
            d->rfSlider = d->createSlider(241, 0.0, 1.0, 0.5);

            d->diamSlider = d->createSlider(242, 1.0, 16.0, d->value.diameter);
            mk(L"EDIT", L"", 203, WS_TABSTOP | ES_AUTOHSCROLL | ES_RIGHT);

            mk(L"BUTTON", L"", 234, BS_AUTOCHECKBOX | WS_TABSTOP);
            d->styleButton(234, BtnSwitch);

            d->tailLenSlider = d->createSlider(243, 0.0, 80.0, 0.0);
            mk(L"EDIT", L"", 232, WS_TABSTOP | ES_AUTOHSCROLL | ES_RIGHT);

            d->tailOpSlider = d->createSlider(244, 0.0, 100.0, 30.0);
            mk(L"EDIT", L"", 233, WS_TABSTOP | ES_AUTOHSCROLL | ES_RIGHT);

            // Right preview toggle chips & preview canvas
            mk(L"BUTTON", L"列参考线", 204, BS_AUTOCHECKBOX | WS_TABSTOP);
            d->styleButton(204, BtnPillCheck);
            mk(L"BUTTON", L"起点线", 205, BS_AUTOCHECKBOX | WS_TABSTOP);
            d->styleButton(205, BtnPillCheck);
            mk(L"BUTTON", L"溶剂前沿", 206, BS_AUTOCHECKBOX | WS_TABSTOP);
            d->styleButton(206, BtnPillCheck);
            mk(L"BUTTON", L"显示 Rf", 207, BS_AUTOCHECKBOX | WS_TABSTOP);
            d->styleButton(207, BtnPillCheck);

            d->preview = studio_i18n::createWindowEx(0, L"MoleculeStudioTlcPreview", L"",
                                                     WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_TABSTOP,
                                                     0, 0, 10, 10, h, (HMENU)208, GetModuleHandleW(0), d);

            // Footer buttons
            mk(L"BUTTON", L"取消", IDCANCEL, WS_TABSTOP);
            d->styleButton(IDCANCEL, BtnSecondary);
            mk(L"BUTTON", d->editing ? L"应用" : L"保存为默认", IDOK, BS_DEFPUSHBUTTON | WS_TABSTOP);
            d->styleButton(IDOK, BtnPrimary);

            d->createFonts();

            CheckDlgButton(h, 204, d->figure.showLaneBorders ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(h, 205, d->figure.originDefined ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(h, 206, d->figure.frontDefined ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(h, 207, d->value.showRf ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(h, 230, d->diameterSelectedOnly ? BST_UNCHECKED : BST_CHECKED);
            CheckDlgButton(h, 231, d->diameterSelectedOnly ? BST_CHECKED : BST_UNCHECKED);

            d->initialized = true;
            d->layout();
            d->refresh(true);
            return TRUE;
        }
        if (!d) return FALSE;

        if (message == WM_ERASEBKGND) {
            SetWindowLongPtrW(h, DWLP_MSGRESULT, 1);
            return TRUE;
        }
        if (message == WM_PAINT) {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(h, &ps);
            d->paintDialog(dc);
            EndPaint(h, &ps);
            return TRUE;
        }
        if (message == WM_PRINTCLIENT) {
            d->paintDialog(reinterpret_cast<HDC>(w));
            return TRUE;
        }
        if (message == WM_SIZE) {
            if (w != SIZE_MINIMIZED && d->initialized) {
                d->layout();
                RedrawWindow(h, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
            }
            return TRUE;
        }
        if (message == WM_GETMINMAXINFO) {
            auto* mm = reinterpret_cast<MINMAXINFO*>(l);
            RECT work = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
            HMONITOR mon = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
            MONITORINFO mi = {};
            mi.cbSize = sizeof(mi);
            if (mon && GetMonitorInfoW(mon, &mi)) work = mi.rcWork;
            int maxW = std::max(320, int(work.right - work.left) - d->px(24));
            int maxH = std::max(240, int(work.bottom - work.top) - d->px(24));
            mm->ptMinTrackSize.x = std::min(d->px(620), maxW);
            mm->ptMinTrackSize.y = std::min(d->px(440), maxH);
            SetWindowLongPtrW(h, DWLP_MSGRESULT, 0);
            return TRUE;
        }
        if (message == WM_DPICHANGED) {
            UINT newDpi = HIWORD(w) ? HIWORD(w) : LOWORD(w);
            if (!newDpi) newDpi = GetDpiForWindow(h);
            d->dpi = double(std::max(96u, newDpi)) / 96.0;
            d->createFonts();
            if (const RECT* suggested = reinterpret_cast<const RECT*>(l)) {
                RECT work = *suggested;
                HMONITOR mon = MonitorFromRect(suggested, MONITOR_DEFAULTTONEAREST);
                MONITORINFO mi = {};
                mi.cbSize = sizeof(mi);
                if (mon && GetMonitorInfoW(mon, &mi)) work = mi.rcWork;
                int sw = std::min(int(suggested->right - suggested->left), std::max(320, int(work.right - work.left) - d->px(24)));
                int sh = std::min(int(suggested->bottom - suggested->top), std::max(240, int(work.bottom - work.top) - d->px(24)));
                int sx = std::max(int(work.left), std::min(int(suggested->left), int(work.right) - sw));
                int sy = std::max(int(work.top), std::min(int(suggested->top), int(work.bottom) - sh));
                SetWindowPos(h, nullptr, sx, sy, sw, sh, SWP_NOZORDER | SWP_NOACTIVATE);
            }
            if (d->initialized) {
                d->layout();
                d->refresh(false);
                RedrawWindow(h, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
            }
            SetWindowLongPtrW(h, DWLP_MSGRESULT, 0);
            return TRUE;
        }
        if (message == WM_MOUSEWHEEL && d->leftMaxScroll > 0) {
            POINT pt = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            ScreenToClient(h, &pt);
            if (pt.x < d->leftWidthPx && pt.y < d->bodyBottomPx) {
                int delta = GET_WHEEL_DELTA_WPARAM(w);
                int next = std::max(0, std::min(d->leftMaxScroll, d->leftScrollY - (delta > 0 ? d->px(32) : -d->px(32))));
                if (next != d->leftScrollY) {
                    d->leftScrollY = next;
                    d->layout();
                    return TRUE;
                }
            }
        }
        if (message == WM_LBUTTONDOWN && d->leftMaxScroll > 0) {
            int x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l);
            if (x >= d->leftWidthPx - d->px(12) && x < d->leftWidthPx && y >= 0 && y < d->bodyBottomPx) {
                double t = std::max(0.0, std::min(1.0, double(y - d->px(8)) / std::max(1, d->bodyBottomPx - d->px(16))));
                d->leftScrollY = int(std::lround(t * d->leftMaxScroll));
                d->layout();
                return TRUE;
            }
        }
        if (message == WM_MEASUREITEM && w == 220) {
            auto* mis = reinterpret_cast<MEASUREITEMSTRUCT*>(l);
            mis->itemHeight = UINT(d->px(32));
            return TRUE;
        }
        if (message == WM_DRAWITEM && w == 220) {
            d->drawSpotItem(reinterpret_cast<DRAWITEMSTRUCT*>(l));
            return TRUE;
        }
        if (message == WM_CTLCOLORDLG) {
            return (INT_PTR)d->panelBrush;
        }
        if (message == WM_CTLCOLOREDIT || message == WM_CTLCOLORSTATIC) {
            HDC dc = reinterpret_cast<HDC>(w);
            HWND ctrl = reinterpret_cast<HWND>(l);
            bool enabled = IsWindowEnabled(ctrl) != FALSE;
            SetTextColor(dc, enabled ? RGB(34, 48, 59) : RGB(150, 160, 174));
            SetBkColor(dc, enabled ? RGB(255, 255, 255) : RGB(245, 247, 250));
            return (INT_PTR)(enabled ? d->whiteBrush : d->disabledBrush);
        }
        if (message == WM_CTLCOLORLISTBOX) {
            HDC dc = reinterpret_cast<HDC>(w);
            SetBkColor(dc, RGB(255, 255, 255));
            return (INT_PTR)d->whiteBrush;
        }

        if (message == WM_COMMAND && !d->updating) {
            int id = LOWORD(w), notification = HIWORD(w);
            if (id == IDCANCEL) {
                EndDialog(h, 0);
                return TRUE;
            }
            // Focus ring updates for rounded edit frames.
            if ((id == 212 || id == 223 || id == 203 || id == 232 || id == 233) &&
                (notification == EN_SETFOCUS || notification == EN_KILLFOCUS)) {
                if (id == 212) {
                    if (notification == EN_SETFOCUS && !d->renamingLane) {
                        auto lane = r62::experimental::findLane(d->figure, d->laneId);
                        d->renamingLane = true;
                        d->renameLaneId = d->laneId;
                        d->renameLaneBackup = lane ? lane->label : std::string();
                    } else if (notification == EN_KILLFOCUS && d->renamingLane) {
                        d->updateLaneName();
                        d->renamingLane = false;
                        d->renameLaneId = 0;
                        d->syncHiddenCombo();
                        d->recomputeChips();
                        if (d->laneStrip) InvalidateRect(d->laneStrip, nullptr, FALSE);
                        if (d->preview) InvalidateRect(d->preview, nullptr, FALSE);
                    }
                    InvalidateRect(h, &d->laneEditFrame, FALSE);
                } else if (id == 223) InvalidateRect(h, &d->rfEditFrame, FALSE);
                else if (id == 203) InvalidateRect(h, &d->diamEditFrame, FALSE);
                else if (id == 232) InvalidateRect(h, &d->tailLenFrame, FALSE);
                else if (id == 233) InvalidateRect(h, &d->tailOpFrame, FALSE);
                return TRUE;
            }
            if (id == 223 && notification == EN_CHANGE) {
                d->rfDirty = true;
                if (d->commitRf(false)) {
                    if (const auto* spot = r62::experimental::findSpot(d->figure, d->spotId))
                        d->setSliderValue(d->rfSlider, studio_tlc::rf(d->figure, *spot), false);
                    d->refreshSpotRf();
                }
                return TRUE;
            }
            if (id == 202 && notification == EN_CHANGE) {
                d->countChanged();
                return TRUE;
            }
            if (id == 203 && notification == EN_CHANGE) {
                d->diameterDirty = true;
                double diam = 0;
                if (d->readNumber(203, 1, 16, &diam, false)) {
                    d->applyDiameter(diam);
                    d->syncSlidersFromState();
                    if (d->preview) InvalidateRect(d->preview, nullptr, FALSE);
                }
                return TRUE;
            }
            if (id == 212 && notification == EN_CHANGE) {
                d->updateLaneName();
                d->syncHiddenCombo();
                d->recomputeChips();
                if (d->laneStrip) InvalidateRect(d->laneStrip, nullptr, FALSE);
                if (d->preview) InvalidateRect(d->preview, nullptr, FALSE);
                return TRUE;
            }
            if ((id == 230 || id == 231) && notification == BN_CLICKED) {
                d->diameterSelectedOnly = (id == 231)
                    ? (IsDlgButtonChecked(h, 231) == BST_CHECKED)
                    : (IsDlgButtonChecked(h, 230) != BST_CHECKED);
                CheckDlgButton(h, 230, d->diameterSelectedOnly ? BST_UNCHECKED : BST_CHECKED);
                CheckDlgButton(h, 231, d->diameterSelectedOnly ? BST_CHECKED : BST_UNCHECKED);
                d->updating = true;
                d->number(203, d->activeSpotDiameter(), 1);
                d->diameterDirty = false;
                d->updating = false;
                d->syncSlidersFromState();
                InvalidateRect(GetDlgItem(h, 230), nullptr, FALSE);
                InvalidateRect(GetDlgItem(h, 231), nullptr, FALSE);
                return TRUE;
            }
            if (id == 234 && notification == BN_CLICKED) {
                d->tailDirty = true;
                if (IsDlgButtonChecked(h, 234) == BST_CHECKED) {
                    double lenVal = 0;
                    if (!d->readNumber(232, 0, 80, &lenVal, false) || lenVal <= 0.0) {
                        d->updating = true;
                        d->number(232, 8, 0);
                        d->updating = false;
                    }
                }
                if (d->applyTail(false)) {
                    d->syncSlidersFromState();
                    if (d->preview) InvalidateRect(d->preview, nullptr, FALSE);
                }
                return TRUE;
            }
            if ((id == 232 || id == 233) && notification == EN_CHANGE) {
                d->tailDirty = true;
                if (d->applyTail(false)) {
                    d->syncSlidersFromState();
                    if (d->preview) InvalidateRect(d->preview, nullptr, FALSE);
                }
                return TRUE;
            }
            if (id == 201 && notification == CBN_SELCHANGE) {
                int index = int(studio_i18n::sendDlgItemMessage(h, 201, CB_GETCURSEL, 0, 0));
                if (!d->commit()) {
                    d->refresh();
                    return TRUE;
                }
                if (index >= 0 && size_t(index) < d->figure.lanes.size()) {
                    d->laneId = d->figure.lanes[size_t(index)].id;
                    d->spotId = 0;
                }
                d->refresh(true);
                return TRUE;
            }
            if (id == 220 && notification == LBN_SELCHANGE) {
                int index = int(studio_i18n::sendDlgItemMessage(h, 220, LB_GETCURSEL, 0, 0));
                auto owned = studio_tlc::spotsIn(d->figure, d->laneId);
                if (!d->commit()) {
                    d->refresh();
                    return TRUE;
                }
                if (index >= 0 && size_t(index) < owned.size()) d->spotId = owned[size_t(index)];
                d->refresh(true);
                return TRUE;
            }
            if (id == 210 || id == 211 || id == 221 || id == 222 || id == 225 || id == 226 || id == IDOK ||
                ((id >= 204 && id <= 207) && notification == BN_CLICKED)) {
                if (d->renamingLane) d->finishLaneRename(true);
                if (!d->commit()) return TRUE;
                if (id == 210) {
                    auto lane = studio_tlc::addLane(d->figure);
                    if (lane) {
                        d->laneId = lane;
                        d->spotId = 0;
                    }
                }
                if (id == 211) {
                    studio_tlc::removeLane(d->figure, d->laneId);
                    d->laneId = d->figure.lanes.front().id;
                    d->spotId = 0;
                }
                if (id == 221) {
                    auto owned = studio_tlc::spotsIn(d->figure, d->laneId);
                    if (owned.size() < 30) {
                        studio_tlc::setSpotCount(d->figure, d->frame, d->laneId, int(owned.size() + 1), d->value.diameter);
                        d->spotId = d->figure.spots.back().id;
                    }
                }
                if (id == 222) {
                    d->figure.spots.erase(
                        std::remove_if(d->figure.spots.begin(), d->figure.spots.end(),
                                       [&](const r62::experimental::Spot& spot) { return spot.id == d->spotId; }),
                        d->figure.spots.end());
                    d->spotId = 0;
                }
                if (id == 225 || id == 226) {
                    if (auto spot = r62::experimental::mutableSpot(&d->figure, d->spotId)) {
                        studio_tlc::setRf(d->figure, *spot, studio_tlc::rf(d->figure, *spot) + (id == 225 ? -0.01 : 0.01));
                    }
                }
                if (id == IDOK) {
                    auto valid = r62::experimental::validateFigure(d->figure);
                    if (!valid.ok()) {
                        studio_i18n::messageBox(h, wide(valid.message).c_str(), L"薄层板", MB_OK | MB_ICONINFORMATION);
                        return TRUE;
                    }
                    d->value.lanes = int(d->figure.lanes.size());
                    d->value.guides = d->figure.showLaneBorders;
                    d->value.origin = d->figure.originDefined;
                    d->value.front = d->figure.frontDefined;
                    EndDialog(h, 1);
                    return TRUE;
                }
                d->refresh(true);
                return TRUE;
            }
        }
        if (message == WM_DESTROY) {
            d->initialized = false;
            if (d->font) DeleteObject(d->font);
            if (d->fontBold) DeleteObject(d->fontBold);
            if (d->fontSmall) DeleteObject(d->fontSmall);
            if (d->fontMono) DeleteObject(d->fontMono);
            if (d->whiteBrush) DeleteObject(d->whiteBrush);
            if (d->cardBrush) DeleteObject(d->cardBrush);
            if (d->panelBrush) DeleteObject(d->panelBrush);
            if (d->disabledBrush) DeleteObject(d->disabledBrush);
            d->font = d->fontBold = d->fontSmall = d->fontMono = 0;
            d->whiteBrush = d->cardBrush = d->panelBrush = d->disabledBrush = 0;
            return TRUE;
        }
        return FALSE;
    }

    bool show(HWND owner) {
        struct Template {
            DLGTEMPLATE dialog;
            WORD menu, cls, title;
        } t = {};
        t.dialog.style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_CLIPCHILDREN | DS_CENTER;
        t.dialog.cx = 560;
        t.dialog.cy = 400;
        return DialogBoxIndirectParamW(GetModuleHandleW(0), &t.dialog, owner, proc, (LPARAM)this) == 1;
    }
};
#endif
