#ifndef STUDIO_NMR_2D_DIALOG_HPP
#define STUDIO_NMR_2D_DIALOG_HPP
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include "nmr_line_profile.hpp"

// Native 2D NMR correlation result view (COSY / HMQC / HMBC / NOESY / HSQC).
// Renders directly from the structured correlation_map payload with aligned
// modeled 1D marginal traces and exports the matching SVG on explicit request.
struct Nmr2dDialog {
    struct Point { double x, y; };
    struct TracePeak {
        double ppm = 0.0;
        double weight = 1.0;
        int splitN = -1;
        double partner = 0.0;
    };
    struct TraceLine {
        double ppm = 0.0;
        double area = 1.0;
        int peakIndex = -1;
    };
    struct ChartTool { int id; RectF rect; };
    struct PredictionJob {
        std::atomic<bool> cancelled{false}, finished{false};
        bool ok = false;
        std::string result;
        ULONGLONG start = GetTickCount64(), elapsed = 0;
        uint64_t token = 0;
    };

    std::string source, experiment = "COSY", solvent = "cdcl3", formula, compoundName, note, svg, errorMessage, exportNotice;
    std::string xAxis = "\xC2\xB9H", yAxis = "\xC2\xB9H";
    bool hetero = false;
    double protonMHz = 400.0;
    double baseXLo = 0, baseXHi = 10, baseYLo = 0, baseYHi = 10;
    std::vector<Point> points;
    std::vector<TracePeak> xPeaks, yPeaks;
    bool hasModelXPeaks = false, hasModelYPeaks = false;

    HWND owner = nullptr, window = nullptr, hotAction = nullptr;
    HFONT font = nullptr;
    UINT dpi = 96;
    bool embedded = false, loading = false, loaded = false;
    ULONGLONG elapsedMs = 0;

    double viewZoom = 1.0, viewCenterX = 5.0, viewCenterY = 5.0;
    bool panning = false;
    Vec2 panPress;
    double panStartX = 5.0, panStartY = 5.0;

    std::vector<ChartTool> chartTools;
    int hotChartTool = 0;
    int hoverPoint = -1;
    int hoverXPeak = -1, hoverYPeak = -1;
    bool hasHoverCursor = false;
    double hoverCursorX = 0.0, hoverCursorY = 0.0;

    std::shared_ptr<PredictionJob> predictionJob;
    std::function<bool(const std::string&, std::string*, const std::atomic<bool>*)> asyncPredictor;
    std::function<void()> closePage;

    HDC surfaceDC = nullptr;
    HBITMAP surfaceBitmap = nullptr;
    HGDIOBJ previousBitmap = nullptr;
    std::unique_ptr<Bitmap> paintBuffer;
    uint64_t paintFrames = 0;

    ~Nmr2dDialog() {
        cancelPrediction();
        releaseSurface();
        if (font) DeleteObject(font);
    }

    void cancelPrediction() {
        if (predictionJob) predictionJob->cancelled = true;
        predictionJob.reset();
    }

    bool pendingPrediction() const { return bool(predictionJob); }

    int px(int n) const { return MulDiv(n, int(dpi), 96); }

    static bool validExperiment(const std::string& exp) {
        return exp == "COSY" || exp == "HMQC" || exp == "HMBC" || exp == "NOESY" || exp == "HSQC";
    }

    static std::wstring solventDisplay(const std::string& key) {
        if (key == "cdcl3") return L"CDCl\u2083";
        if (key == "dmso-d6") return L"DMSO-d\u2086";
        if (key == "cd3od") return L"CD\u2083OD";
        if (key == "acetone-d6") return L"Acetone-d\u2086";
        if (key == "cd2cl2") return L"CD\u2082Cl\u2082";
        if (key == "c6d6") return L"C\u2086D\u2086";
        if (key == "cd3cn") return L"CD\u2083CN";
        if (key == "d2o") return L"D\u2082O";
        if (key == "thf-d8") return L"THF-d\u2088";
        if (key == "toluene-d8") return L"Toluene-d\u2088";
        if (key == "dmf-d7") return L"DMF-d\u2087";
        return key.empty() ? L"CDCl\u2083" : W(key);
    }

    static std::string cleanCompoundName(std::string raw) {
        size_t slash = raw.find_last_of("/\\");
        if (slash != std::string::npos) raw = raw.substr(slash + 1);
        for (const char* ext : {".cdxml", ".cdx", ".mol", ".sdf", ".rxn", ".smi"}) {
            size_t n = std::strlen(ext);
            if (raw.size() > n && raw.compare(raw.size() - n, n, ext) == 0) {
                raw.resize(raw.size() - n);
                break;
            }
        }
        if (raw == "\xE6\x9C\xAA\xE5\x91\xBD\xE5\x90\x8D\xE7\xBB\x93\xE6\x9E\x84" || raw == "Untitled") return {};
        return raw;
    }

    static std::wstring formatFormulaSubscript(const std::string& f) {
        static const wchar_t subs[] = {L'\u2080', L'\u2081', L'\u2082', L'\u2083', L'\u2084', L'\u2085', L'\u2086', L'\u2087', L'\u2088', L'\u2089'};
        std::wstring out;
        for (unsigned char ch : f) {
            if (ch >= '0' && ch <= '9') out.push_back(subs[ch - '0']);
            else out.push_back(wchar_t(ch));
        }
        return out;
    }

    static std::vector<std::string> splitTab(const std::string& line) {
        std::vector<std::string> cells;
        std::istringstream in(line);
        std::string cell;
        while (std::getline(in, cell, '\t')) cells.push_back(cell);
        return cells;
    }

    static void appendUniqueTracePeaks(const std::vector<double>& shifts, std::vector<TracePeak>& out) {
        std::vector<double> sorted = shifts;
        std::sort(sorted.begin(), sorted.end(), std::greater<double>());
        for (size_t i = 0; i < sorted.size(); ++i) {
            if (!out.empty() && std::abs(out.back().ppm - sorted[i]) <= 1e-4) continue;
            TracePeak tp;
            tp.ppm = sorted[i];
            tp.weight = 1.0;
            tp.splitN = -1;
            tp.partner = 0.0;
            out.push_back(tp);
        }
    }

    static bool parseTracePeak(const std::vector<std::string>& c, TracePeak& out) {
        if (c.size() < 2) return false;
        double ppm = std::atof(c[1].c_str());
        double weight = c.size() > 2 ? std::atof(c[2].c_str()) : 1.0;
        if (!std::isfinite(ppm) || !std::isfinite(weight)) return false;
        int splitN = -1;
        double partner = 0.0;
        if (c.size() > 3 && !c[3].empty()) splitN = std::atoi(c[3].c_str());
        if (c.size() > 4 && !c[4].empty()) {
            partner = std::atof(c[4].c_str());
            if (!std::isfinite(partner)) return false;
        }
        out.ppm = ppm;
        out.weight = std::max(0.1, weight);
        out.splitN = splitN;
        out.partner = partner;
        return true;
    }

    bool parse(const std::string& text) {
        std::istringstream in(text);
        std::string line;
        if (!std::getline(in, line)) return false;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line != "NMR2D\t1") return false;

        std::string parsedExp = experiment, parsedSolvent = solvent, parsedFormula, parsedXAxis = "\xC2\xB9H", parsedYAxis = "\xC2\xB9H", parsedNote, parsedSvg;
        bool parsedHetero = false, hasExp = false, hasX = false, hasY = false, hasYAxis = false;
        double xlo = 0, xhi = 0, ylo = 0, yhi = 0;
        std::vector<Point> parsedPoints;
        std::vector<TracePeak> parsedXPeaks, parsedYPeaks;

        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty()) continue;
            if (line.compare(0, 4, "svg\t") == 0) {
                parsedSvg = line.substr(4);
                continue;
            }
            auto c = splitTab(line);
            if (c.empty()) continue;
            if (c[0] == "experiment" && c.size() > 1) {
                parsedExp = c[1];
                hasExp = validExperiment(parsedExp);
            } else if (c[0] == "solvent" && c.size() > 1) {
                parsedSolvent = c[1];
            } else if (c[0] == "formula" && c.size() > 1) {
                parsedFormula = c[1];
            } else if (c[0] == "hetero" && c.size() > 1) {
                parsedHetero = (c[1] == "1");
            } else if (c[0] == "x_axis" && c.size() > 1) {
                parsedXAxis = c[1];
            } else if (c[0] == "y_axis" && c.size() > 1) {
                parsedYAxis = c[1];
                hasYAxis = true;
            } else if (c[0] == "x_range" && c.size() > 2) {
                xlo = std::atof(c[1].c_str());
                xhi = std::atof(c[2].c_str());
                hasX = std::isfinite(xlo) && std::isfinite(xhi) && xhi > xlo;
            } else if (c[0] == "y_range" && c.size() > 2) {
                ylo = std::atof(c[1].c_str());
                yhi = std::atof(c[2].c_str());
                hasY = std::isfinite(ylo) && std::isfinite(yhi) && yhi > ylo;
            } else if (c[0] == "note" && c.size() > 1) {
                parsedNote = c[1];
            } else if (c[0] == "x_peak") {
                TracePeak tp;
                if (!parseTracePeak(c, tp)) return false;
                parsedXPeaks.push_back(tp);
            } else if (c[0] == "y_peak") {
                TracePeak tp;
                if (!parseTracePeak(c, tp)) return false;
                parsedYPeaks.push_back(tp);
            } else if (c[0] == "point" && c.size() > 2) {
                double pxv = std::atof(c[1].c_str()), pyv = std::atof(c[2].c_str());
                if (!std::isfinite(pxv) || !std::isfinite(pyv)) return false;
                parsedPoints.push_back({pxv, pyv});
            }
        }
        if (!hasExp || !hasX || !hasY) return false;
        if (!hasYAxis) parsedYAxis = parsedHetero ? "\xC2\xB9\xC2\xB3""C" : "\xC2\xB9H";

        const bool modelX = !parsedXPeaks.empty();
        const bool modelY = !parsedYPeaks.empty();
        if (!modelX && !parsedPoints.empty()) {
            std::vector<double> xs;
            xs.reserve(parsedPoints.size());
            for (size_t i = 0; i < parsedPoints.size(); ++i) xs.push_back(parsedPoints[i].x);
            appendUniqueTracePeaks(xs, parsedXPeaks);
        }
        if (!modelY && !parsedPoints.empty()) {
            std::vector<double> ys;
            ys.reserve(parsedPoints.size());
            for (size_t i = 0; i < parsedPoints.size(); ++i) ys.push_back(parsedPoints[i].y);
            appendUniqueTracePeaks(ys, parsedYPeaks);
        }

        experiment = std::move(parsedExp);
        solvent = std::move(parsedSolvent);
        formula = std::move(parsedFormula);
        hetero = parsedHetero;
        xAxis = std::move(parsedXAxis);
        yAxis = std::move(parsedYAxis);
        baseXLo = xlo;
        baseXHi = xhi;
        baseYLo = ylo;
        baseYHi = yhi;
        note = std::move(parsedNote);
        points = std::move(parsedPoints);
        xPeaks = std::move(parsedXPeaks);
        yPeaks = std::move(parsedYPeaks);
        hasModelXPeaks = modelX;
        hasModelYPeaks = modelY;
        svg = std::move(parsedSvg);
        resetView();
        clearHover();
        return true;
    }

    double axisNucleusMHz(bool yAxisFlag) const {
        return (yAxisFlag && hetero) ? protonMHz * 0.25145 : protonMHz;
    }

    double axisHalfWidthPpm(bool yAxisFlag) const {
        return studio_nmr_profile::halfWidthPpm(axisNucleusMHz(yAxisFlag));
    }

    bool simulatedSplit(const TracePeak& p, bool isCarbon) const {
        return !isCarbon && p.splitN >= 0 && p.splitN <= 12 &&
               (p.splitN == 0 || std::abs(p.ppm - p.partner) * protonMHz >= 70.0);
    }

    std::vector<TraceLine> traceLines(bool yAxisFlag) const {
        const std::vector<TracePeak>& src = yAxisFlag ? yPeaks : xPeaks;
        const bool isCarbon = yAxisFlag && hetero;
        std::vector<TraceLine> lines;
        for (size_t i = 0; i < src.size(); ++i) {
            const TracePeak& p = src[i];
            int n = simulatedSplit(p, isCarbon) ? p.splitN : 0;
            double coeff = 1.0, denom = std::pow(2.0, n);
            for (int k = 0; k <= n; ++k) {
                TraceLine line;
                line.ppm = p.ppm + (k - n * 0.5) * 7.0 / protonMHz;
                line.area = std::max(0.1, p.weight) * coeff / denom;
                line.peakIndex = int(i);
                lines.push_back(line);
                if (k < n) coeff = coeff * (n - k) / (k + 1);
            }
        }
        return lines;
    }

    static double evaluateTrace(const std::vector<TraceLine>& lines, double ppm, double halfWidth, int onlyPeak = -1) {
        double value = 0.0;
        for (size_t i = 0; i < lines.size(); ++i) {
            if (onlyPeak >= 0 && lines[i].peakIndex != onlyPeak) continue;
            value += lines[i].area * studio_nmr_profile::lorentzian(ppm - lines[i].ppm, halfWidth);
        }
        return value;
    }

    static double traceMaximum(const std::vector<TraceLine>& lines, double halfWidth) {
        double maximum = 0.0;
        for (size_t i = 0; i < lines.size(); ++i) {
            maximum = std::max(maximum, evaluateTrace(lines, lines[i].ppm, halfWidth));
        }
        return maximum;
    }

    void resetView() {
        viewZoom = 1.0;
        viewCenterX = (baseXLo + baseXHi) * 0.5;
        viewCenterY = (baseYLo + baseYHi) * 0.5;
    }

    void clearHover() {
        hoverPoint = -1;
        hoverXPeak = -1;
        hoverYPeak = -1;
        hasHoverCursor = false;
    }

    void currentRange(double& xlo, double& xhi, double& ylo, double& yhi) const {
        if (viewZoom <= 1.0001) {
            xlo = baseXLo;
            xhi = baseXHi;
            ylo = baseYLo;
            yhi = baseYHi;
            return;
        }
        const double spanX = (baseXHi - baseXLo) / viewZoom;
        const double spanY = (baseYHi - baseYLo) / viewZoom;
        const double cx = std::max(baseXLo + spanX * 0.5, std::min(baseXHi - spanX * 0.5, viewCenterX));
        const double cy = std::max(baseYLo + spanY * 0.5, std::min(baseYHi - spanY * 0.5, viewCenterY));
        xlo = cx - spanX * 0.5;
        xhi = cx + spanX * 0.5;
        ylo = cy - spanY * 0.5;
        yhi = cy + spanY * 0.5;
    }

    RectF cardRect(float width, float height) const {
        return RectF(16.f, 94.f, std::max(120.f, width - 32.f), std::max(160.f, height - 94.f - 58.f));
    }

    static float topTraceHeight(RectF card) {
        return std::max(40.f, std::min(72.f, (card.Height - 100.f) * 0.16f));
    }

    static float leftTraceWidth(RectF card) {
        return std::max(44.f, std::min(84.f, (card.Width - 110.f) * 0.12f));
    }

    RectF plotArea(float width, float height) const {
        RectF card = cardRect(width, height);
        const float gap = 6.f;
        float left = card.X + 14.f + leftTraceWidth(card) + gap;
        float right = card.GetRight() - 64.f;
        float top = card.Y + 44.f + topTraceHeight(card) + gap;
        float bottom = card.GetBottom() - 48.f;
        return RectF(left, top, std::max(10.f, right - left), std::max(10.f, bottom - top));
    }

    RectF topTraceArea(float width, float height) const {
        RectF card = cardRect(width, height);
        RectF plot = plotArea(width, height);
        return RectF(plot.X, card.Y + 44.f, plot.Width, topTraceHeight(card));
    }

    RectF leftTraceArea(float width, float height) const {
        RectF card = cardRect(width, height);
        RectF plot = plotArea(width, height);
        return RectF(card.X + 14.f, plot.Y, leftTraceWidth(card), plot.Height);
    }

    float mapXToScreen(RectF area, double ppm) const {
        double xlo, xhi, ylo, yhi;
        currentRange(xlo, xhi, ylo, yhi);
        return area.X + float((xhi - ppm) / std::max(1e-9, xhi - xlo) * area.Width);
    }

    float mapYToScreen(RectF area, double ppm) const {
        double xlo, xhi, ylo, yhi;
        currentRange(xlo, xhi, ylo, yhi);
        return area.Y + float((ppm - ylo) / std::max(1e-9, yhi - ylo) * area.Height);
    }

    static int findClosestTracePeak(const std::vector<TracePeak>& list, double ppm, double tolerance) {
        int best = -1;
        double bestDist = tolerance;
        for (size_t i = 0; i < list.size(); ++i) {
            double d = std::abs(list[i].ppm - ppm);
            if (d <= bestDist) {
                bestDist = d;
                best = int(i);
            }
        }
        return best;
    }

    static std::wstring formatPpmValue(double ppm, bool isCarbon) {
        wchar_t buf[32] = {};
        swprintf(buf, 32, isCarbon ? L"%.2f" : L"%.3f", ppm);
        return buf;
    }

    std::wstring formatPointReadout(const Point& pt) const {
        return W(xAxis) + L" " + formatPpmValue(pt.x, false) + L" ppm \u00B7 " +
               W(yAxis) + L" " + formatPpmValue(pt.y, hetero) + L" ppm";
    }

    std::wstring hoveredReadoutText() const {
        if (hoverPoint >= 0 && size_t(hoverPoint) < points.size()) {
            return formatPointReadout(points[size_t(hoverPoint)]);
        }
        return std::wstring();
    }

    void zoomAt(RectF area, float logicalX, float logicalY, double amount) {
        if (area.Width <= 1.f || area.Height <= 1.f) return;
        double xlo, xhi, ylo, yhi;
        currentRange(xlo, xhi, ylo, yhi);
        const double fx = std::max(0.0, std::min(1.0, double(logicalX - area.X) / double(area.Width)));
        const double fy = std::max(0.0, std::min(1.0, double(logicalY - area.Y) / double(area.Height)));
        const double anchorX = xhi - fx * (xhi - xlo);
        const double anchorY = ylo + fy * (yhi - ylo);
        const double nextZoom = std::max(1.0, std::min(50.0, viewZoom * amount));
        const double nextSpanX = (baseXHi - baseXLo) / nextZoom;
        const double nextSpanY = (baseYHi - baseYLo) / nextZoom;
        viewZoom = nextZoom;
        viewCenterX = std::max(baseXLo + nextSpanX * 0.5, std::min(baseXHi - nextSpanX * 0.5, anchorX - (0.5 - fx) * nextSpanX));
        viewCenterY = std::max(baseYLo + nextSpanY * 0.5, std::min(baseYHi - nextSpanY * 0.5, anchorY - (fy - 0.5) * nextSpanY));
    }

    void updateHover(RectF area, float logicalX, float logicalY) {
        clearHover();
        if (!loaded || area.Width <= 1.f || area.Height <= 1.f) return;
        if (logicalX < area.X || logicalX > area.GetRight() || logicalY < area.Y || logicalY > area.GetBottom()) return;
        double xlo, xhi, ylo, yhi;
        currentRange(xlo, xhi, ylo, yhi);
        const double fx = double(logicalX - area.X) / double(area.Width);
        const double fy = double(logicalY - area.Y) / double(area.Height);
        hoverCursorX = xhi - fx * (xhi - xlo);
        hoverCursorY = ylo + fy * (yhi - ylo);
        hasHoverCursor = true;
        double bestDist = 13.0;
        for (size_t i = 0; i < points.size(); ++i) {
            const auto& pt = points[i];
            if (pt.x < xlo || pt.x > xhi || pt.y < ylo || pt.y > yhi) continue;
            float sx = area.X + float((xhi - pt.x) / std::max(1e-9, xhi - xlo) * area.Width);
            float sy = area.Y + float((pt.y - ylo) / std::max(1e-9, yhi - ylo) * area.Height);
            double d = std::hypot(double(sx - logicalX), double(sy - logicalY));
            if (d < bestDist) {
                bestDist = d;
                hoverPoint = int(i);
            }
        }
        if (hoverPoint >= 0 && size_t(hoverPoint) < points.size()) {
            const auto& pt = points[size_t(hoverPoint)];
            hoverXPeak = findClosestTracePeak(xPeaks, pt.x, 0.05);
            hoverYPeak = findClosestTracePeak(yPeaks, pt.y, hetero ? 0.5 : 0.05);
        }
    }

    static double niceStep(double range, int targetTicks) {
        double raw = std::max(1e-6, range / std::max(1, targetTicks));
        double mag = std::pow(10.0, std::floor(std::log10(raw)));
        double ratio = raw / mag;
        return (ratio <= 1.0 ? 1.0 : ratio <= 2.0 ? 2.0 : ratio <= 5.0 ? 5.0 : 10.0) * mag;
    }

    static void drawCard(Graphics& g, RectF r, float radius = 10.f) {
        GraphicsPath path;
        studio_ui::roundPath(path, r, radius);
        SolidBrush fill(Color(255, 255, 255, 255));
        g.FillPath(&fill, &path);
        Pen border(Color(255, 224, 230, 238), 1.f);
        g.DrawPath(&border, &path);
    }

    void drawHeader(Graphics& g, float width) {
        SolidBrush barBg(studio_ui::dialogPalette().panel);
        g.FillRectangle(&barBg, 0.f, 0.f, width, 45.f);
        Pen hairline(studio_ui::dialogPalette().border, 1.f);
        g.DrawLine(&hairline, 0.f, 45.f, width, 45.f);

        const Color acc = studio_ui::accent();
        Pen gridPen(acc, 1.5f);
        g.DrawRectangle(&gridPen, 16.f, 14.f, 16.f, 16.f);
        SolidBrush dot(acc);
        g.FillEllipse(&dot, 19.5f, 17.5f, 3.5f, 3.5f);
        g.FillEllipse(&dot, 25.5f, 23.5f, 3.5f, 3.5f);
        g.FillEllipse(&dot, 25.5f, 17.5f, 2.8f, 2.8f);

        std::wstring title = W(experiment) + L" \u00B7 \u4E8C\u7EF4\u76F8\u5173\u8C31";
        float titleRight = std::max(180.f, width - 250.f);
        studio_ui::label(g, title, RectF(40.f, 0.f, titleRight - 40.f, 45.f), 14.f, studio_ui::dialogInk(), true, false, true);
    }

    void drawStatusBar(Graphics& g, float width) {
        RectF bar(16.f, 50.f, std::max(100.f, width - 32.f), 34.f);
        drawCard(g, bar, 8.f);

        float rightEdge = bar.GetRight() - 10.f;
        if (loaded || loading) {
            wchar_t pillText[64] = {};
            if (loading) wcscpy(pillText, L"\u6B63\u5728\u8BA1\u7B97\u2026");
            else swprintf(pillText, 64, L"\u8BA1\u7B97\u7528\u65F6 %.2f s", elapsedMs / 1000.0);
            RectF mb;
            StringFormat sf;
            sf.SetFormatFlags(StringFormatFlagsNoWrap);
            g.MeasureString(pillText, -1, studio_ui::cachedFont(11.f, true), PointF(0, 0), &sf, &mb);
            float tw = std::max(84.f, mb.Width + 18.f);
            RectF pill(rightEdge - tw, bar.Y + 6.f, tw, 22.f);
            studio_ui::round(g, pill, 11.f, loading ? studio_ui::dialogPalette().hover : Color(255, 232, 248, 238));
            Pen pb(loading ? studio_ui::dialogPalette().accent : Color(255, 198, 236, 212), 1.f);
            GraphicsPath pp;
            studio_ui::roundPath(pp, pill, 11.f);
            g.DrawPath(&pb, &pp);
            studio_ui::label(g, pillText, pill, 12.f, loading ? studio_ui::dialogPalette().strong : Color(255, 21, 128, 61), true, true, true);
            rightEdge = pill.X - 10.f;
        }

        std::vector<std::wstring> chips;
        std::string cleanName = cleanCompoundName(compoundName);
        std::wstring formChip;
        if (!cleanName.empty() && !formula.empty()) formChip = W(cleanName) + L" \u00B7 " + formatFormulaSubscript(formula);
        else if (!formula.empty()) formChip = formatFormulaSubscript(formula);
        else if (!cleanName.empty()) formChip = W(cleanName);
        if (!formChip.empty()) chips.push_back(formChip);

        chips.push_back(W(experiment));
        chips.push_back(solventDisplay(solvent));
        if (loaded) {
            chips.push_back(W(xAxis) + L" \u00D7 " + W(yAxis));
            chips.push_back(std::to_wstring(points.size()) + L" \u4E2A\u76F8\u5173\u5CF0");
        }
        if (!exportNotice.empty()) chips.push_back(W(exportNotice));

        float cx = bar.X + 10.f;
        StringFormat sf;
        sf.SetFormatFlags(StringFormatFlagsNoWrap);
        for (size_t i = 0; i < chips.size(); ++i) {
            RectF mb;
            g.MeasureString(chips[i].c_str(), -1, studio_ui::cachedFont(11.f, i == 0), PointF(0, 0), &sf, &mb);
            float cw = mb.Width + 16.f;
            if (cx + cw > rightEdge) break;
            RectF chip(cx, bar.Y + 6.f, cw, 22.f);
            studio_ui::round(g, chip, 11.f, studio_ui::dialogPalette().soft);
            studio_ui::label(g, chips[i], chip, 11.f, i == 0 ? studio_ui::dialogInk() : studio_ui::dialogMuted(), i == 0, true, true);
            cx += cw + 8.f;
        }
    }

    void drawChartTools(Graphics& g, RectF card) {
        chartTools.clear();
        float rx = card.GetRight() - 12.f, y = card.Y + 6.f, h = 24.f;
        auto drawTool = [&](int id, float w, const wchar_t* text) {
            rx -= w;
            RectF r(rx, y, w, h);
            chartTools.push_back({id, r});
            bool hot = (hotChartTool == id);
            Color fill = hot ? studio_ui::dialogPalette().selected : studio_ui::dialogPalette().soft;
            Color border = Color(255, 216, 224, 234);
            GraphicsPath p;
            studio_ui::roundPath(p, r, 6.f);
            SolidBrush b(fill);
            g.FillPath(&b, &p);
            Pen pen(border, 1.f);
            g.DrawPath(&pen, &p);
            studio_ui::label(g, text, r, 13.f, studio_ui::dialogInk(), true, true, true);
            rx -= 6.f;
        };
        drawTool(3, 24.f, L"\u21BA");
        drawTool(2, 24.f, L"\u2212");
        drawTool(1, 24.f, L"+");
    }

    void drawTopTrace(Graphics& g, RectF topRect, double xlo, double xhi, double stepX) {
        if (topRect.Width <= 10.f || topRect.Height <= 10.f) return;
        SolidBrush traceBg(Color(255, 250, 252, 255));
        g.FillRectangle(&traceBg, topRect);
        Pen boxPen(Color(255, 224, 232, 240), 1.f);
        g.DrawRectangle(&boxPen, topRect);

        const float baseY = topRect.GetBottom() - 4.f;
        const float usableH = std::max(6.f, topRect.Height - 10.f);
        const double span = std::max(1e-9, xhi - xlo);
        auto sx = [&](double ppm) { return topRect.X + float((xhi - ppm) / span * topRect.Width); };

        auto saved = g.Save();
        g.SetClip(topRect, CombineModeIntersect);

        Pen gridPen(Color(255, 238, 242, 248), 1.f);
        for (double v = std::ceil((xlo - 1e-9) / stepX) * stepX; v <= xhi + stepX * 1e-7; v += stepX) {
            float gx = sx(v);
            if (gx >= topRect.X - 0.5f && gx <= topRect.GetRight() + 0.5f) {
                g.DrawLine(&gridPen, gx, topRect.Y, gx, topRect.GetBottom());
            }
        }
        Pen basePen(Color(255, 196, 208, 222), 1.f);
        g.DrawLine(&basePen, topRect.X, baseY, topRect.GetRight(), baseY);

        const std::vector<TraceLine> lines = traceLines(false);
        const double halfWidth = axisHalfWidthPpm(false);
        const double maximum = traceMaximum(lines, halfWidth);

        const bool hasSnapped = hoverPoint >= 0 && size_t(hoverPoint) < points.size();
        const Color acc = studio_ui::accent();
        if (hasSnapped) {
            const Point& pt = points[size_t(hoverPoint)];
            if (pt.x >= xlo && pt.x <= xhi) {
                float minX = sx(pt.x), maxX = minX;
                if (hoverXPeak >= 0) {
                    bool firstLine = true;
                    for (size_t i = 0; i < lines.size(); ++i) {
                        if (lines[i].peakIndex != hoverXPeak) continue;
                        float lx = sx(lines[i].ppm);
                        if (firstLine) { minX = maxX = lx; firstLine = false; }
                        else { minX = std::min(minX, lx); maxX = std::max(maxX, lx); }
                    }
                }
                const float halfBand = std::max(7.f, (maxX - minX) * 0.5f + 5.f);
                const float centerBand = (minX + maxX) * 0.5f;
                const float bx1 = std::max(topRect.X + 1.f, centerBand - halfBand);
                const float bx2 = std::min(topRect.GetRight() - 1.f, centerBand + halfBand);
                if (bx2 > bx1) {
                    RectF band(bx1, topRect.Y + 2.f, bx2 - bx1, std::max(4.f, topRect.Height - 4.f));
                    SolidBrush bandFill(Color(30, acc.GetR(), acc.GetG(), acc.GetB()));
                    g.FillRectangle(&bandFill, band);
                    Pen bandBorder(Color(150, acc.GetR(), acc.GetG(), acc.GetB()), 1.1f);
                    g.DrawRectangle(&bandBorder, band);
                }
            }
        } else if (hasHoverCursor && hoverCursorX >= xlo && hoverCursorX <= xhi) {
            float cx = sx(hoverCursorX);
            Pen cursorPen(Color(95, 100, 116, 139), 1.f);
            cursorPen.SetDashStyle(DashStyleDot);
            g.DrawLine(&cursorPen, cx, topRect.Y, cx, topRect.GetBottom());
        }

        if (maximum > 0.0 && !lines.empty()) {
            const int intervals = std::max(64, int(topRect.Width));
            const std::vector<double> fractions = studio_nmr_profile::sampleFractions(xlo, xhi, intervals, lines, halfWidth);
            std::vector<PointF> curve;
            curve.reserve(fractions.size());
            for (size_t i = 0; i < fractions.size(); ++i) {
                double f = fractions[i];
                double ppm = xhi - span * f;
                double val = evaluateTrace(lines, ppm, halfWidth);
                float pxPos = topRect.X + float(f * topRect.Width);
                float pyPos = baseY - float(std::min(1.0, val / maximum) * usableH);
                curve.push_back(PointF(pxPos, pyPos));
            }
            if (curve.size() > 1) {
                Pen tracePen(Color(255, 36, 98, 134), 1.35f);
                g.DrawLines(&tracePen, curve.data(), INT(curve.size()));
            }
        }

        if (hasSnapped) {
            const Point& pt = points[size_t(hoverPoint)];
            if (pt.x >= xlo && pt.x <= xhi) {
                float cx = sx(pt.x);
                double apexVal = maximum > 0.0 ? evaluateTrace(lines, pt.x, halfWidth) : 0.0;
                float apexY = baseY - float((maximum > 0.0 ? std::min(1.0, apexVal / maximum) : 0.0) * usableH);
                float apexX = cx;

                if (hoverXPeak >= 0 && maximum > 0.0) {
                    std::vector<TraceLine> sub;
                    double pLo = pt.x, pHi = pt.x;
                    bool first = true;
                    for (size_t i = 0; i < lines.size(); ++i) {
                        if (lines[i].peakIndex != hoverXPeak) continue;
                        sub.push_back(lines[i]);
                        if (first) { pLo = pHi = lines[i].ppm; first = false; }
                        else { pLo = std::min(pLo, lines[i].ppm); pHi = std::max(pHi, lines[i].ppm); }
                        double lv = evaluateTrace(lines, lines[i].ppm, halfWidth);
                        float ly = baseY - float(std::min(1.0, lv / maximum) * usableH);
                        if (ly < apexY) { apexY = ly; apexX = sx(lines[i].ppm); }
                    }
                    if (!sub.empty()) {
                        double segLo = std::max(xlo, pLo - halfWidth * 5.0);
                        double segHi = std::min(xhi, pHi + halfWidth * 5.0);
                        if (segHi > segLo) {
                            const std::vector<double> subFrac = studio_nmr_profile::sampleFractions(segLo, segHi, 24, sub, halfWidth);
                            std::vector<PointF> hotCurve;
                            hotCurve.reserve(subFrac.size());
                            for (size_t i = 0; i < subFrac.size(); ++i) {
                                double ppm = segHi - (segHi - segLo) * subFrac[i];
                                double val = evaluateTrace(lines, ppm, halfWidth);
                                hotCurve.push_back(PointF(sx(ppm), baseY - float(std::min(1.0, val / maximum) * usableH)));
                            }
                            if (hotCurve.size() > 1) {
                                Pen hotPen(acc, 2.2f);
                                g.DrawLines(&hotPen, hotCurve.data(), INT(hotCurve.size()));
                            }
                        }
                    }
                }

                Pen guidePen(Color(185, acc.GetR(), acc.GetG(), acc.GetB()), 1.2f);
                guidePen.SetDashStyle(DashStyleDash);
                g.DrawLine(&guidePen, cx, topRect.GetBottom(), cx, apexY);
                SolidBrush apexDot(acc);
                g.FillEllipse(&apexDot, apexX - 3.2f, apexY - 3.2f, 6.4f, 6.4f);
            }
        }

        g.Restore(saved);
    }

    void drawLeftTrace(Graphics& g, RectF leftRect, double ylo, double yhi, double stepY) {
        if (leftRect.Width <= 10.f || leftRect.Height <= 10.f) return;
        SolidBrush traceBg(Color(255, 250, 252, 255));
        g.FillRectangle(&traceBg, leftRect);
        Pen boxPen(Color(255, 224, 232, 240), 1.f);
        g.DrawRectangle(&boxPen, leftRect);

        const float baseX = leftRect.GetRight() - 4.f;
        const float usableW = std::max(6.f, leftRect.Width - 10.f);
        const double span = std::max(1e-9, yhi - ylo);
        auto sy = [&](double ppm) { return leftRect.Y + float((ppm - ylo) / span * leftRect.Height); };

        auto saved = g.Save();
        g.SetClip(leftRect, CombineModeIntersect);

        Pen gridPen(Color(255, 238, 242, 248), 1.f);
        for (double v = std::ceil((ylo - 1e-9) / stepY) * stepY; v <= yhi + stepY * 1e-7; v += stepY) {
            float gy = sy(v);
            if (gy >= leftRect.Y - 0.5f && gy <= leftRect.GetBottom() + 0.5f) {
                g.DrawLine(&gridPen, leftRect.X, gy, leftRect.GetRight(), gy);
            }
        }
        Pen basePen(Color(255, 196, 208, 222), 1.f);
        g.DrawLine(&basePen, baseX, leftRect.Y, baseX, leftRect.GetBottom());

        const std::vector<TraceLine> lines = traceLines(true);
        const double halfWidth = axisHalfWidthPpm(true);
        const double maximum = traceMaximum(lines, halfWidth);

        const bool hasSnapped = hoverPoint >= 0 && size_t(hoverPoint) < points.size();
        const Color acc = studio_ui::accent();
        if (hasSnapped) {
            const Point& pt = points[size_t(hoverPoint)];
            if (pt.y >= ylo && pt.y <= yhi) {
                float minY = sy(pt.y), maxY = minY;
                if (hoverYPeak >= 0) {
                    bool firstLine = true;
                    for (size_t i = 0; i < lines.size(); ++i) {
                        if (lines[i].peakIndex != hoverYPeak) continue;
                        float ly = sy(lines[i].ppm);
                        if (firstLine) { minY = maxY = ly; firstLine = false; }
                        else { minY = std::min(minY, ly); maxY = std::max(maxY, ly); }
                    }
                }
                const float halfBand = std::max(7.f, (maxY - minY) * 0.5f + 5.f);
                const float centerBand = (minY + maxY) * 0.5f;
                const float by1 = std::max(leftRect.Y + 1.f, centerBand - halfBand);
                const float by2 = std::min(leftRect.GetBottom() - 1.f, centerBand + halfBand);
                if (by2 > by1) {
                    RectF band(leftRect.X + 2.f, by1, std::max(4.f, leftRect.Width - 4.f), by2 - by1);
                    SolidBrush bandFill(Color(30, acc.GetR(), acc.GetG(), acc.GetB()));
                    g.FillRectangle(&bandFill, band);
                    Pen bandBorder(Color(150, acc.GetR(), acc.GetG(), acc.GetB()), 1.1f);
                    g.DrawRectangle(&bandBorder, band);
                }
            }
        } else if (hasHoverCursor && hoverCursorY >= ylo && hoverCursorY <= yhi) {
            float cy = sy(hoverCursorY);
            Pen cursorPen(Color(95, 100, 116, 139), 1.f);
            cursorPen.SetDashStyle(DashStyleDot);
            g.DrawLine(&cursorPen, leftRect.X, cy, leftRect.GetRight(), cy);
        }

        if (maximum > 0.0 && !lines.empty()) {
            const int intervals = std::max(64, int(leftRect.Height));
            const std::vector<double> fractions = studio_nmr_profile::sampleFractions(ylo, yhi, intervals, lines, halfWidth);
            std::vector<PointF> curve;
            curve.reserve(fractions.size());
            // Iterate in reverse so py moves monotonically from top (ylo) to bottom (yhi).
            for (size_t idx = fractions.size(); idx > 0; --idx) {
                double f = fractions[idx - 1];
                double ppm = yhi - span * f;
                double val = evaluateTrace(lines, ppm, halfWidth);
                float pyPos = sy(ppm);
                float pxPos = baseX - float(std::min(1.0, val / maximum) * usableW);
                curve.push_back(PointF(pxPos, pyPos));
            }
            if (curve.size() > 1) {
                Pen tracePen(Color(255, 36, 98, 134), 1.35f);
                g.DrawLines(&tracePen, curve.data(), INT(curve.size()));
            }
        }

        if (hasSnapped) {
            const Point& pt = points[size_t(hoverPoint)];
            if (pt.y >= ylo && pt.y <= yhi) {
                float cy = sy(pt.y);
                double apexVal = maximum > 0.0 ? evaluateTrace(lines, pt.y, halfWidth) : 0.0;
                float apexX = baseX - float((maximum > 0.0 ? std::min(1.0, apexVal / maximum) : 0.0) * usableW);
                float apexY = cy;

                if (hoverYPeak >= 0 && maximum > 0.0) {
                    std::vector<TraceLine> sub;
                    double pLo = pt.y, pHi = pt.y;
                    bool first = true;
                    for (size_t i = 0; i < lines.size(); ++i) {
                        if (lines[i].peakIndex != hoverYPeak) continue;
                        sub.push_back(lines[i]);
                        if (first) { pLo = pHi = lines[i].ppm; first = false; }
                        else { pLo = std::min(pLo, lines[i].ppm); pHi = std::max(pHi, lines[i].ppm); }
                        double lv = evaluateTrace(lines, lines[i].ppm, halfWidth);
                        float lx = baseX - float(std::min(1.0, lv / maximum) * usableW);
                        if (lx < apexX) { apexX = lx; apexY = sy(lines[i].ppm); }
                    }
                    if (!sub.empty()) {
                        double segLo = std::max(ylo, pLo - halfWidth * 5.0);
                        double segHi = std::min(yhi, pHi + halfWidth * 5.0);
                        if (segHi > segLo) {
                            const std::vector<double> subFrac = studio_nmr_profile::sampleFractions(segLo, segHi, 24, sub, halfWidth);
                            std::vector<PointF> hotCurve;
                            hotCurve.reserve(subFrac.size());
                            for (size_t idx = subFrac.size(); idx > 0; --idx) {
                                double ppm = segHi - (segHi - segLo) * subFrac[idx - 1];
                                double val = evaluateTrace(lines, ppm, halfWidth);
                                hotCurve.push_back(PointF(baseX - float(std::min(1.0, val / maximum) * usableW), sy(ppm)));
                            }
                            if (hotCurve.size() > 1) {
                                Pen hotPen(acc, 2.2f);
                                g.DrawLines(&hotPen, hotCurve.data(), INT(hotCurve.size()));
                            }
                        }
                    }
                }

                Pen guidePen(Color(185, acc.GetR(), acc.GetG(), acc.GetB()), 1.2f);
                guidePen.SetDashStyle(DashStyleDash);
                g.DrawLine(&guidePen, leftRect.GetRight(), cy, apexX, cy);
                SolidBrush apexDot(acc);
                g.FillEllipse(&apexDot, apexX - 3.2f, apexY - 3.2f, 6.4f, 6.4f);
            }
        }

        g.Restore(saved);
    }

    void drawPlotCard(Graphics& g, float width, float height) {
        RectF card = cardRect(width, height);
        drawCard(g, card, 10.f);
        Pen hline(Color(255, 236, 240, 246), 1.f);
        g.DrawLine(&hline, card.X + 1.f, card.Y + 36.f, card.GetRight() - 1.f, card.Y + 36.f);

        std::wstring cardTitle = W(experiment) + L" \u76F8\u5173\u8C31\u56FE";
        studio_ui::label(g, cardTitle, RectF(card.X + 14.f, card.Y, 150.f, 36.f), 13.f, studio_ui::ink(), true, false, true);

        if (loaded) {
            drawChartTools(g, card);
            float hintRight = chartTools.empty() ? card.GetRight() - 12.f : chartTools.back().rect.X - 10.f;
            if (hintRight > card.X + 180.f) {
                std::wstring info;
                if (hoverPoint >= 0 && size_t(hoverPoint) < points.size()) {
                    info = L"\u76F8\u5173\u5CF0\uFF1A" + formatPointReadout(points[size_t(hoverPoint)]);
                } else if (hasHoverCursor) {
                    wchar_t buf[128] = {};
                    swprintf(buf, 128, L"\u5149\u6807\uFF1A%ls %.2f ppm \u00B7 %ls %.2f ppm", W(xAxis).c_str(), hoverCursorX, W(yAxis).c_str(), hoverCursorY);
                    info = buf;
                } else {
                    info = L"\u6EDA\u8F6E\u7F29\u653E \u00B7 \u62D6\u52A8\u5E73\u79FB \u00B7 \u53CC\u51FB\u590D\u4F4D \u00B7 \u8FB9\u9645\u4E00\u7EF4\u8C31\u4E3A\u6A21\u578B\u793A\u610F";
                }
                studio_ui::label(g, info, RectF(card.X + 168.f, card.Y, hintRight - card.X - 168.f, 36.f), 11.f,
                                 hoverPoint >= 0 ? studio_ui::accent() : studio_ui::muted(), hoverPoint >= 0, false, true);
            }
        } else {
            chartTools.clear();
        }

        if (!loaded) {
            RectF body(card.X + 20.f, card.Y + 40.f, std::max(40.f, card.Width - 40.f), std::max(40.f, card.Height - 48.f));
            std::wstring msg;
            if (loading) msg = L"\u6B63\u5728\u8BA1\u7B97 " + W(experiment) + L" \u4E8C\u7EF4\u76F8\u5173\u8C31\uFF0C\u8BF7\u7A0D\u5019\u2026";
            else if (!errorMessage.empty()) msg = W(errorMessage);
            else msg = L"\u6682\u65E0\u4E8C\u7EF4\u8C31\u6570\u636E";
            Color color = (!loading && !errorMessage.empty()) ? Color(255, 185, 28, 28) : studio_ui::muted();
            studio_ui::label(g, msg, body, 13.5f, color, false, true, true);
            return;
        }

        RectF area = plotArea(width, height);
        RectF topRect = topTraceArea(width, height);
        RectF leftRect = leftTraceArea(width, height);
        if (area.Width <= 12.f || area.Height <= 12.f) return;

        double xlo, xhi, ylo, yhi;
        currentRange(xlo, xhi, ylo, yhi);
        auto sx = [&](double ppm) { return area.X + float((xhi - ppm) / std::max(1e-9, xhi - xlo) * area.Width); };
        auto sy = [&](double ppm) { return area.Y + float((ppm - ylo) / std::max(1e-9, yhi - ylo) * area.Height); };

        double stepX = niceStep(xhi - xlo, std::max(4, int(area.Width / 95.f)));
        double stepY = niceStep(yhi - ylo, std::max(4, int(area.Height / 65.f)));

        // Corner nucleus indicator box above left trace / left of top trace
        {
            RectF corner(leftRect.X, topRect.Y, leftRect.Width, topRect.Height);
            std::wstring topTag = W(xAxis) + L" \u2192";
            std::wstring leftTag = L"\u2193 " + W(yAxis);
            StringFormat rFmt;
            rFmt.SetAlignment(StringAlignmentFar);
            rFmt.SetLineAlignment(StringAlignmentCenter);
            rFmt.SetFormatFlags(StringFormatFlagsNoWrap);
            Font tagFont(L"Microsoft YaHei UI", 10.5f, FontStyleBold, UnitPixel);
            SolidBrush tagBrush(Color(255, 71, 85, 105));
            g.DrawString(topTag.c_str(), -1, &tagFont, RectF(corner.X, corner.Y + 4.f, corner.Width - 4.f, corner.Height * 0.48f), &rFmt, &tagBrush);
            g.DrawString(leftTag.c_str(), -1, &tagFont, RectF(corner.X, corner.Y + corner.Height * 0.50f, corner.Width - 4.f, corner.Height * 0.46f), &rFmt, &tagBrush);
        }

        // Aligned marginal 1D traces sharing the exact same ppm range & direction
        drawTopTrace(g, topRect, xlo, xhi, stepX);
        drawLeftTrace(g, leftRect, ylo, yhi, stepY);

        // Subtle plot surface tint
        SolidBrush plotBg(Color(255, 252, 253, 255));
        g.FillRectangle(&plotBg, area);

        Pen gridPen(Color(255, 236, 241, 247), 1.f);
        Pen axisPen(Color(255, 148, 163, 184), 1.2f);
        Font tickFont(L"Arial", 10.f, FontStyleRegular, UnitPixel);
        Font axisFont(L"Microsoft YaHei UI", 11.f, FontStyleBold, UnitPixel);
        SolidBrush tickBrush(Color(255, 74, 88, 104));

        // X grid & ticks (bottom edge, high ppm left -> low ppm right)
        StringFormat centerFmt;
        centerFmt.SetAlignment(StringAlignmentCenter);
        centerFmt.SetLineAlignment(StringAlignmentNear);
        centerFmt.SetFormatFlags(StringFormatFlagsNoWrap);
        for (double v = std::ceil((xlo - 1e-9) / stepX) * stepX; v <= xhi + stepX * 1e-7; v += stepX) {
            float x = sx(v);
            if (x < area.X - 0.5f || x > area.GetRight() + 0.5f) continue;
            g.DrawLine(&gridPen, x, area.Y, x, area.GetBottom());
            g.DrawLine(&axisPen, x, area.GetBottom(), x, area.GetBottom() + 4.f);
            wchar_t lbl[32] = {};
            double shown = std::abs(v) < 1e-9 ? 0.0 : v;
            swprintf(lbl, 32, stepX < 0.05 ? L"%.2f" : stepX < 1.0 ? L"%.1f" : L"%.0f", shown);
            g.DrawString(lbl, -1, &tickFont, RectF(x - 28.f, area.GetBottom() + 6.f, 56.f, 16.f), &centerFmt, &tickBrush);
        }

        // Y grid & ticks (right edge, low ppm top -> high ppm bottom, clear of left 1D trace)
        StringFormat leftFmt;
        leftFmt.SetAlignment(StringAlignmentNear);
        leftFmt.SetLineAlignment(StringAlignmentCenter);
        leftFmt.SetFormatFlags(StringFormatFlagsNoWrap);
        for (double v = std::ceil((ylo - 1e-9) / stepY) * stepY; v <= yhi + stepY * 1e-7; v += stepY) {
            float y = sy(v);
            if (y < area.Y - 0.5f || y > area.GetBottom() + 0.5f) continue;
            g.DrawLine(&gridPen, area.X, y, area.GetRight(), y);
            g.DrawLine(&axisPen, area.GetRight(), y, area.GetRight() + 4.f, y);
            wchar_t lbl[32] = {};
            double shown = std::abs(v) < 1e-9 ? 0.0 : v;
            swprintf(lbl, 32, stepY < 0.05 ? L"%.2f" : stepY < 1.0 ? L"%.1f" : L"%.0f", shown);
            g.DrawString(lbl, -1, &tickFont, RectF(area.GetRight() + 7.f, y - 8.f, 40.f, 16.f), &leftFmt, &tickBrush);
        }

        // Clipped plot interior: diagonal guide + correlation points + hover guides & readout
        {
            auto saved = g.Save();
            g.SetClip(area, CombineModeIntersect);

            if (!hetero) {
                double dLo = std::max(xlo, ylo), dHi = std::min(xhi, yhi);
                if (dHi > dLo) {
                    Pen diagPen(Color(110, 148, 163, 184), 1.f);
                    diagPen.SetDashStyle(DashStyleDash);
                    g.DrawLine(&diagPen, sx(dLo), sy(dLo), sx(dHi), sy(dHi));
                }
            }

            if (hasHoverCursor && hoverPoint < 0) {
                float cx = sx(hoverCursorX), cy = sy(hoverCursorY);
                Pen crossPen(Color(90, 100, 116, 139), 1.f);
                crossPen.SetDashStyle(DashStyleDot);
                g.DrawLine(&crossPen, cx, area.Y, cx, area.GetBottom());
                g.DrawLine(&crossPen, area.X, cy, area.GetRight(), cy);
            }

            SolidBrush haloBrush(Color(48, 24, 105, 132));
            SolidBrush pointBrush(Color(230, 24, 105, 132));
            Pen contourPen(Color(150, 24, 105, 132), 1.f);
            for (size_t i = 0; i < points.size(); ++i) {
                const auto& pt = points[i];
                if (pt.x < xlo - (xhi - xlo) * 0.05 || pt.x > xhi + (xhi - xlo) * 0.05 ||
                    pt.y < ylo - (yhi - ylo) * 0.05 || pt.y > yhi + (yhi - ylo) * 0.05) continue;
                float cx = sx(pt.x), cy = sy(pt.y);
                g.FillEllipse(&haloBrush, cx - 7.5f, cy - 5.8f, 15.f, 11.6f);
                g.DrawEllipse(&contourPen, cx - 5.5f, cy - 4.2f, 11.f, 8.4f);
                g.FillEllipse(&pointBrush, cx - 3.6f, cy - 2.8f, 7.2f, 5.6f);
            }

            if (hoverPoint >= 0 && size_t(hoverPoint) < points.size()) {
                const auto& pt = points[size_t(hoverPoint)];
                float cx = sx(pt.x), cy = sy(pt.y);
                const Color acc = studio_ui::accent();
                // Strong projection guides toward top & left 1D traces
                Pen guidePen(Color(190, acc.GetR(), acc.GetG(), acc.GetB()), 1.3f);
                guidePen.SetDashStyle(DashStyleDash);
                g.DrawLine(&guidePen, cx, cy, cx, area.Y);
                g.DrawLine(&guidePen, cx, cy, area.X, cy);
                // Subtle dotted extensions toward bottom X and right Y scales
                Pen scaleGuidePen(Color(110, acc.GetR(), acc.GetG(), acc.GetB()), 1.f);
                scaleGuidePen.SetDashStyle(DashStyleDot);
                g.DrawLine(&scaleGuidePen, cx, cy, cx, area.GetBottom());
                g.DrawLine(&scaleGuidePen, cx, cy, area.GetRight(), cy);

                SolidBrush hotHalo(Color(55, acc.GetR(), acc.GetG(), acc.GetB()));
                g.FillEllipse(&hotHalo, cx - 10.f, cy - 8.f, 20.f, 16.f);
                Pen ringPen(acc, 2.f);
                g.DrawEllipse(&ringPen, cx - 8.f, cy - 6.5f, 16.f, 13.f);
                SolidBrush hotDot(acc);
                g.FillEllipse(&hotDot, cx - 4.2f, cy - 3.4f, 8.4f, 6.8f);

                // Floating readout pill near hovered point showing both nucleus labels & ppm values
                std::wstring readout = formatPointReadout(pt);
                RectF mb;
                StringFormat sf;
                sf.SetFormatFlags(StringFormatFlagsNoWrap);
                g.MeasureString(readout.c_str(), -1, studio_ui::cachedFont(10.5f, true), PointF(0, 0), &sf, &mb);
                float pw = mb.Width + 16.f, ph = 22.f;
                float bx = cx + 12.f;
                if (bx + pw > area.GetRight() - 6.f) bx = cx - pw - 12.f;
                bx = std::max(area.X + 4.f, std::min(area.GetRight() - pw - 4.f, bx));
                float by = cy - ph - 8.f;
                if (by < area.Y + 4.f) by = cy + 10.f;
                by = std::max(area.Y + 4.f, std::min(area.GetBottom() - ph - 4.f, by));
                RectF pill(bx, by, pw, ph);
                GraphicsPath pp;
                studio_ui::roundPath(pp, pill, 10.f);
                SolidBrush pb(Color(248, 255, 255, 255));
                g.FillPath(&pb, &pp);
                Pen ppen(acc, 1.2f);
                g.DrawPath(&ppen, &pp);
                studio_ui::label(g, readout, pill, 10.5f, studio_ui::ink(), true, true, true);
            }

            if (points.empty()) {
                RectF notice(area.X + area.Width * 0.5f - 160.f, area.Y + area.Height * 0.5f - 22.f, 320.f, 44.f);
                GraphicsPath np;
                studio_ui::roundPath(np, notice, 10.f);
                SolidBrush nb(Color(242, 255, 255, 255));
                g.FillPath(&nb, &np);
                Pen npen(Color(255, 214, 222, 232), 1.f);
                g.DrawPath(&npen, &np);
                studio_ui::label(g, L"\u672A\u68C0\u6D4B\u5230\u7B26\u5408\u6761\u4EF6\u7684\u5019\u9009\u76F8\u5173\u5CF0", notice, 12.f, studio_ui::muted(), false, true, true);
            }

            g.Restore(saved);
        }

        // Frame border
        g.DrawRectangle(&axisPen, area);

        // Continuous projection bridges across the gap between plot and marginal traces + axis tick pills
        if (hoverPoint >= 0 && size_t(hoverPoint) < points.size()) {
            const Point& pt = points[size_t(hoverPoint)];
            const Color acc = studio_ui::accent();
            Pen bridgePen(Color(190, acc.GetR(), acc.GetG(), acc.GetB()), 1.3f);
            bridgePen.SetDashStyle(DashStyleDash);
            StringFormat pillSf;
            pillSf.SetFormatFlags(StringFormatFlagsNoWrap);
            Pen pillHalo(Color(255, 255, 255, 255), 1.5f);
            if (pt.x >= xlo && pt.x <= xhi) {
                float cx = sx(pt.x);
                g.DrawLine(&bridgePen, cx, area.Y, cx, topRect.GetBottom());
                std::wstring xBadge = formatPpmValue(pt.x, false);
                RectF mb;
                g.MeasureString(xBadge.c_str(), -1, studio_ui::cachedFont(9.5f, true), PointF(0, 0), &pillSf, &mb);
                float pw = std::max(38.f, mb.Width + 10.f);
                RectF xPill(std::max(area.X, std::min(area.GetRight() - pw, cx - pw * 0.5f)), area.GetBottom() + 4.f, pw, 17.f);
                GraphicsPath xp;
                studio_ui::roundPath(xp, xPill, 6.f);
                g.DrawPath(&pillHalo, &xp);
                studio_ui::round(g, xPill, 6.f, acc);
                studio_ui::label(g, xBadge, xPill, 9.5f, Color(255, 255, 255, 255), true, true, true);
            }
            if (pt.y >= ylo && pt.y <= yhi) {
                float cy = sy(pt.y);
                g.DrawLine(&bridgePen, area.X, cy, leftRect.GetRight(), cy);
                std::wstring yBadge = formatPpmValue(pt.y, hetero);
                RectF mb;
                g.MeasureString(yBadge.c_str(), -1, studio_ui::cachedFont(9.5f, true), PointF(0, 0), &pillSf, &mb);
                float maxW = std::max(36.f, card.GetRight() - 24.f - (area.GetRight() + 4.f));
                float pw = std::min(maxW, std::max(38.f, mb.Width + 10.f));
                RectF yPill(area.GetRight() + 4.f, std::max(area.Y, std::min(area.GetBottom() - 17.f, cy - 8.5f)), pw, 17.f);
                GraphicsPath yp;
                studio_ui::roundPath(yp, yPill, 6.f);
                g.DrawPath(&pillHalo, &yp);
                studio_ui::round(g, yPill, 6.f, acc);
                studio_ui::label(g, yBadge, yPill, 9.5f, Color(255, 255, 255, 255), true, true, true);
            }
        }

        // Axis titles with units
        std::wstring xTitle = W(xAxis) + L" / ppm";
        g.DrawString(xTitle.c_str(), -1, &axisFont, RectF(area.X, area.GetBottom() + 24.f, area.Width, 20.f), &centerFmt, &tickBrush);

        {
            auto saved = g.Save();
            float cy = area.Y + area.Height * 0.5f;
            float cx = card.GetRight() - 14.f;
            g.TranslateTransform(cx, cy);
            g.RotateTransform(-90.f);
            std::wstring yTitle = W(yAxis) + L" / ppm";
            StringFormat vf;
            vf.SetAlignment(StringAlignmentCenter);
            vf.SetLineAlignment(StringAlignmentCenter);
            vf.SetFormatFlags(StringFormatFlagsNoWrap);
            g.DrawString(yTitle.c_str(), -1, &axisFont, RectF(-100.f, -10.f, 200.f, 20.f), &vf, &tickBrush);
            g.Restore(saved);
        }
    }

    void drawFooter(Graphics& g, float width, float height) {
        float footTop = height - 50.f;
        Pen hline(Color(255, 226, 232, 240), 1.f);
        g.DrawLine(&hline, 0.f, footTop, width, footTop);
        float textWidth = std::max(40.f, width - 32.f - 76.f - 16.f);
        std::wstring footerText = !errorMessage.empty()
            ? W(errorMessage)
            : !note.empty()
                ? W(note)
                : L"\u4E8C\u7EF4\u76F8\u5173\u5CF0\u7531 CSP5 \u9884\u6D4B\u4F4D\u79FB\u4E0E\u5206\u5B50\u8FDE\u63A5/\u6784\u8C61\u63A8\u65AD\uFF0C\u8FB9\u9645\u4E00\u7EF4\u8C31\u4E3A\u6A21\u578B\u4F4D\u79FB\u793A\u610F\uFF0C\u5CF0\u9AD8\u4E0E\u70B9\u5927\u5C0F\u4E0D\u8868\u793A\u5B9E\u9A8C\u5CF0\u5F3A\u3002";
        studio_ui::label(g, footerText, RectF(16.f, footTop, textWidth, 50.f), 11.f, studio_ui::dialogMuted(), false, false, true);
    }

    void paintContent(Graphics& g, int pixelWidth, int pixelHeight) {
        SolidBrush background(studio_ui::dialogPalette().frame);
        g.FillRectangle(&background, 0, 0, pixelWidth, pixelHeight);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        auto saved = g.Save();
        g.ScaleTransform(float(dpi) / 96.f, float(dpi) / 96.f);
        float width = float(pixelWidth) * 96.f / dpi;
        float height = float(pixelHeight) * 96.f / dpi;
        drawHeader(g, width);
        drawStatusBar(g, width);
        drawPlotCard(g, width, height);
        drawFooter(g, width, height);
        g.Restore(saved);
    }

    void releaseSurface() {
        paintBuffer.reset();
        if (surfaceDC && previousBitmap) SelectObject(surfaceDC, previousBitmap);
        if (surfaceBitmap) DeleteObject(surfaceBitmap);
        if (surfaceDC) DeleteDC(surfaceDC);
        surfaceDC = nullptr;
        surfaceBitmap = nullptr;
        previousBitmap = nullptr;
    }

    void createSurface(HDC dc, int width, int height) {
        releaseSurface();
        BITMAPINFO info = {};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = width;
        info.bmiHeader.biHeight = -height;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        surfaceDC = CreateCompatibleDC(dc);
        void* data = nullptr;
        if (surfaceDC) surfaceBitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &data, nullptr, 0);
        if (data && surfaceBitmap) {
            previousBitmap = SelectObject(surfaceDC, surfaceBitmap);
            if (previousBitmap && previousBitmap != HGDI_ERROR) {
                paintBuffer.reset(new Bitmap(width, height, width * 4, PixelFormat32bppRGB, static_cast<unsigned char*>(data)));
                if (paintBuffer->GetLastStatus() == Ok) return;
            }
        }
        releaseSurface();
        paintBuffer.reset(new Bitmap(width, height, PixelFormat32bppRGB));
    }

    void paint(HWND h, HDC dc) {
        RECT client;
        GetClientRect(h, &client);
        int w = client.right, ht = client.bottom;
        if (w <= 0 || ht <= 0) return;
        if (!paintBuffer || paintBuffer->GetWidth() != UINT(w) || paintBuffer->GetHeight() != UINT(ht)) {
            createSurface(dc, w, ht);
        }
        ++paintFrames;
        {
            Graphics frame(paintBuffer.get());
            paintContent(frame, w, ht);
        }
        if (surfaceDC) {
            BitBlt(dc, 0, 0, w, ht, surfaceDC, 0, 0, SRCCOPY);
        } else {
            Graphics copy(dc);
            copy.DrawImage(paintBuffer.get(), 0, 0, w, ht);
        }
    }

    void updateButtons(HWND h) {
        if (!h) return;
        EnableWindow(GetDlgItem(h, 760), loaded && !loading);
        EnableWindow(GetDlgItem(h, 761), !svg.empty() && !loading);
    }

    void layout(HWND h) {
        RECT r;
        GetClientRect(h, &r);
        int w = r.right, ht = r.bottom;
        if (embedded) {
            UINT native = GetDpiForWindow(h);
            if (!native) native = 96;
            UINT fitted = UINT(std::max(72, std::min(MulDiv(w, 96, 760), MulDiv(ht, 96, 540))));
            UINT next = std::min(native, fitted);
            if (next != dpi) {
                dpi = next;
                HFONT previous = font;
                font = CreateFontW(-MulDiv(10, int(dpi), 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI");
                for (HWND child = GetWindow(h, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
                    studio_i18n::sendMessage(child, WM_SETFONT, WPARAM(font), TRUE);
                if (previous) DeleteObject(previous);
            }
        }
        int m = px(16), right = w - m;
        auto headerAction = [&](int id, int widthDip) {
            right -= px(widthDip);
            MoveWindow(GetDlgItem(h, id), right, px(9), px(widthDip), px(28), TRUE);
            right -= px(6);
        };
        headerAction(762, 28);
        headerAction(761, 92);
        headerAction(760, 76);
        MoveWindow(GetDlgItem(h, IDCANCEL), w - m - px(72), ht - px(40), px(72), px(28), TRUE);
        updateButtons(h);
        InvalidateRect(h, nullptr, FALSE);
    }

    void startPrediction(HWND h) {
        if (predictionJob || !asyncPredictor) return;
        loading = true;
        loaded = false;
        clearHover();
        errorMessage.clear();
        exportNotice.clear();
        auto job = std::make_shared<PredictionJob>();
        static std::atomic<uint64_t> next{1};
        job->token = next++;
        predictionJob = job;
        const std::string action = "correlation;" + experiment + ";" + (solvent.empty() ? "cdcl3" : solvent);
        auto calculate = asyncPredictor;
        updateButtons(h);
        InvalidateRect(h, nullptr, FALSE);
        try {
            std::thread([job, calculate, action, h]() {
                try {
                    if (!job->cancelled) job->ok = calculate(action, &job->result, &job->cancelled);
                } catch (const std::exception& e) {
                    job->result = e.what();
                    job->ok = false;
                } catch (...) {
                    job->result = "\xE4\xBA\x8C\xE7\xBB\xB4\xE8\xB0\xB1\xE8\xAE\xA1\xE7\xAE\x97\xE6\x9C\xAA\xE5\xAE\x8C\xE6\x88\x90";
                    job->ok = false;
                }
                job->elapsed = GetTickCount64() - job->start;
                job->finished = true;
                if (!job->cancelled) PostMessageW(h, WM_APP + 96, WPARAM(job->token), 0);
            }).detach();
        } catch (const std::exception& e) {
            loading = false;
            errorMessage = std::string("\xE6\x97\xA0\xE6\xB3\x95\xE5\x90\xAF\xE5\x8A\xA8\xE4\xBA\x8C\xE7\xBB\xB4\xE8\xB0\xB1\xE5\x90\x8E\xE5\x8F\xB0\xE4\xBB\xBB\xE5\x8A\xA1\xEF\xBC\x9A") + e.what();
            predictionJob.reset();
            updateButtons(h);
            InvalidateRect(h, nullptr, FALSE);
        }
    }

    void finishPrediction(HWND h, uint64_t token) {
        auto job = predictionJob;
        if (!job || job->token != token || !job->finished || job->cancelled) return;
        predictionJob.reset();
        loading = false;
        elapsedMs = job->elapsed;
        if (job->ok && parse(job->result)) {
            loaded = true;
            errorMessage.clear();
        } else {
            loaded = false;
            errorMessage = job->ok
                ? "\xE6\x97\xA0\xE6\xB3\x95\xE8\xA7\xA3\xE6\x9E\x90\xE4\xBA\x8C\xE7\xBB\xB4\xE8\xB0\xB1\xE9\xA2\x84\xE6\xB5\x8B\xE7\xBB\x93\xE6\x9E\x9C"
                : (job->result.empty() ? "\xE4\xBA\x8C\xE7\xBB\xB4\xE8\xB0\xB1\xE8\xAE\xA1\xE7\xAE\x97\xE6\x9C\xAA\xE5\xAE\x8C\xE6\x88\x90" : job->result);
        }
        updateButtons(h);
        InvalidateRect(h, nullptr, FALSE);
    }

    void exportSvg(HWND h) {
        if (svg.empty()) return;
        wchar_t file[32768] = {};
        std::wstring defName = W(experiment) + L".svg";
        wcsncpy(file, defName.c_str(), 32767);
        OPENFILENAMEW of = {};
        of.lStructSize = sizeof(of);
        of.hwndOwner = h;
        of.lpstrFilter = L"SVG (*.svg)\0*.svg\0\0";
        of.lpstrFile = file;
        of.nMaxFile = 32768;
        of.lpstrDefExt = L"svg";
        of.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
        if (!studio_i18n::saveFileName(&of)) return;
        try {
            chemservice::write(file, svg);
            std::wstring saved = file;
            size_t slash = saved.find_last_of(L"\\/");
            exportNotice = "\xE5\xB7\xB2\xE5\xAF\xBC\xE5\x87\xBA " + U(slash == std::wstring::npos ? saved : saved.substr(slash + 1));
            InvalidateRect(h, nullptr, FALSE);
        } catch (const std::exception& e) {
            studio_i18n::messageBox(h, W(e.what()).c_str(), L"\u5BFC\u51FA SVG", MB_OK | MB_ICONWARNING);
        }
    }

    static void trackLeave(HWND h) {
        TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, h, 0};
        TrackMouseEvent(&t);
    }

    static bool actionButton(int id) {
        return id == 760 || id == 761 || id == 762 || id == IDCANCEL;
    }

    static LRESULT CALLBACK actionHover(HWND h, UINT msg, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR data) {
        auto d = reinterpret_cast<Nmr2dDialog*>(data);
        if (msg == WM_MOUSEMOVE && d->hotAction != h) {
            HWND old = d->hotAction;
            d->hotAction = h;
            trackLeave(h);
            if (old) InvalidateRect(old, nullptr, FALSE);
            InvalidateRect(h, nullptr, FALSE);
        } else if (msg == WM_MOUSELEAVE && d->hotAction == h) {
            d->hotAction = nullptr;
            InvalidateRect(h, nullptr, FALSE);
        } else if (msg == WM_NCDESTROY) {
            if (d->hotAction == h) d->hotAction = nullptr;
            RemoveWindowSubclass(h, actionHover, id);
        }
        return DefSubclassProc(h, msg, w, l);
    }

    static LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
        auto d = reinterpret_cast<Nmr2dDialog*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            d = static_cast<Nmr2dDialog*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
            SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(d));
        }
        if (!d) return DefWindowProcW(h, msg, w, l);

        if (msg == WM_CREATE) {
            d->window = h;
            SetWindowLongPtrW(h, GWL_STYLE, GetWindowLongPtrW(h, GWL_STYLE) | WS_CLIPCHILDREN);
            d->dpi = GetDpiForWindow(h);
            if (!d->dpi) d->dpi = 96;
            d->font = CreateFontW(-MulDiv(10, int(d->dpi), 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI");
            auto makeBtn = [&](const wchar_t* text, DWORD style, int id) {
                style = (style & ~BS_TYPEMASK) | BS_OWNERDRAW;
                HWND c = studio_i18n::createWindowEx(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | style, 0, 0, 10, 10, h, HMENU(INT_PTR(id)), GetModuleHandleW(nullptr), nullptr);
                SetWindowSubclass(c, actionHover, 1, reinterpret_cast<DWORD_PTR>(d));
                studio_i18n::sendMessage(c, WM_SETFONT, WPARAM(d->font), TRUE);
                return c;
            };
            makeBtn(L"\u590D\u4F4D\u89C6\u56FE", 0, 760);
            makeBtn(L"\u5BFC\u51FA SVG\u2026", 0, 761);
            makeBtn(L"\u00D7", 0, 762);
            makeBtn(L"\u5B8C\u6210", BS_DEFPUSHBUTTON, IDCANCEL);
            d->layout(h);
            if (d->asyncPredictor && !d->loaded && d->errorMessage.empty()) PostMessageW(h, WM_APP + 95, 0, 0);
            return 0;
        }
        if (msg == WM_APP + 95) { d->startPrediction(h); return 0; }
        if (msg == WM_APP + 96) { d->finishPrediction(h, uint64_t(w)); return 0; }

        if (msg == WM_SETCURSOR && HWND(w) == h && LOWORD(l) == HTCLIENT) {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(h, &pt);
            PointF lp(pt.x * 96.f / d->dpi, pt.y * 96.f / d->dpi);
            for (const auto& tool : d->chartTools) {
                if (tool.rect.Contains(lp)) {
                    SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(32649)));
                    return TRUE;
                }
            }
        }

        if (msg == WM_MOUSEWHEEL && d->loaded) {
            POINT pt = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            ScreenToClient(h, &pt);
            RECT r;
            GetClientRect(h, &r);
            float lw = r.right * 96.f / d->dpi, lh = r.bottom * 96.f / d->dpi;
            RectF area = d->plotArea(lw, lh);
            RectF topArea = d->topTraceArea(lw, lh);
            RectF leftArea = d->leftTraceArea(lw, lh);
            float lx = pt.x * 96.f / d->dpi, ly = pt.y * 96.f / d->dpi;
            if (area.Contains(lx, ly) || topArea.Contains(lx, ly) || leftArea.Contains(lx, ly)) {
                double factor = std::pow(1.25, double(GET_WHEEL_DELTA_WPARAM(w)) / WHEEL_DELTA);
                float ax = std::max(area.X, std::min(area.GetRight(), lx));
                float ay = std::max(area.Y, std::min(area.GetBottom(), ly));
                d->zoomAt(area, ax, ay, factor);
                d->updateHover(area, lx, ly);
                InvalidateRect(h, nullptr, FALSE);
                return 0;
            }
        }

        if (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONDBLCLK) {
            float lx = GET_X_LPARAM(l) * 96.f / d->dpi;
            float ly = GET_Y_LPARAM(l) * 96.f / d->dpi;
            RECT r;
            GetClientRect(h, &r);
            float lw = r.right * 96.f / d->dpi, lh = r.bottom * 96.f / d->dpi;
            RectF area = d->plotArea(lw, lh);
            RectF topArea = d->topTraceArea(lw, lh);
            RectF leftArea = d->leftTraceArea(lw, lh);
            if (msg == WM_LBUTTONDOWN) {
                for (const auto& tool : d->chartTools) {
                    if (tool.rect.Contains(lx, ly)) {
                        if (tool.id == 1) d->zoomAt(area, area.X + area.Width * 0.5f, area.Y + area.Height * 0.5f, 1.4);
                        else if (tool.id == 2) d->zoomAt(area, area.X + area.Width * 0.5f, area.Y + area.Height * 0.5f, 1.0 / 1.4);
                        else if (tool.id == 3) { d->resetView(); d->clearHover(); }
                        InvalidateRect(h, nullptr, FALSE);
                        return 0;
                    }
                }
            }
            if (d->loaded && (area.Contains(lx, ly) || topArea.Contains(lx, ly) || leftArea.Contains(lx, ly))) {
                if (msg == WM_LBUTTONDBLCLK) {
                    d->resetView();
                    d->panning = false;
                    if (GetCapture() == h) ReleaseCapture();
                    d->updateHover(area, lx, ly);
                    InvalidateRect(h, nullptr, FALSE);
                    return 0;
                }
                if (d->viewZoom > 1.0001) {
                    d->panning = true;
                    d->panPress = Vec2(lx, ly);
                    double xlo, xhi, ylo, yhi;
                    d->currentRange(xlo, xhi, ylo, yhi);
                    d->panStartX = (xlo + xhi) * 0.5;
                    d->panStartY = (ylo + yhi) * 0.5;
                    SetCapture(h);
                    return 0;
                }
            }
        }

        if (msg == WM_MOUSEMOVE) {
            float lx = GET_X_LPARAM(l) * 96.f / d->dpi;
            float ly = GET_Y_LPARAM(l) * 96.f / d->dpi;
            RECT r;
            GetClientRect(h, &r);
            RectF area = d->plotArea(r.right * 96.f / d->dpi, r.bottom * 96.f / d->dpi);
            if (d->panning) {
                double xlo, xhi, ylo, yhi;
                d->currentRange(xlo, xhi, ylo, yhi);
                double spanX = xhi - xlo, spanY = yhi - ylo;
                double dx = double(lx) - d->panPress.x;
                double dy = double(ly) - d->panPress.y;
                d->viewCenterX = std::max(d->baseXLo + spanX * 0.5, std::min(d->baseXHi - spanX * 0.5, d->panStartX + dx * spanX / std::max(1.f, area.Width)));
                d->viewCenterY = std::max(d->baseYLo + spanY * 0.5, std::min(d->baseYHi - spanY * 0.5, d->panStartY - dy * spanY / std::max(1.f, area.Height)));
                InvalidateRect(h, nullptr, FALSE);
                return 0;
            }
            trackLeave(h);
            int nextTool = 0;
            for (const auto& tool : d->chartTools) {
                if (tool.rect.Contains(lx, ly)) { nextTool = tool.id; break; }
            }
            int oldHover = d->hoverPoint;
            int oldHoverX = d->hoverXPeak;
            int oldHoverY = d->hoverYPeak;
            bool oldCursor = d->hasHoverCursor;
            d->updateHover(area, lx, ly);
            if (nextTool != d->hotChartTool || oldHover != d->hoverPoint || oldHoverX != d->hoverXPeak ||
                oldHoverY != d->hoverYPeak || oldCursor != d->hasHoverCursor || d->hasHoverCursor) {
                d->hotChartTool = nextTool;
                InvalidateRect(h, nullptr, FALSE);
            }
            return 0;
        }

        if ((msg == WM_LBUTTONUP || msg == WM_CAPTURECHANGED) && d->panning) {
            d->panning = false;
            if (GetCapture() == h) ReleaseCapture();
            return 0;
        }

        if (msg == WM_MOUSELEAVE) {
            bool changed = d->hotChartTool != 0 || d->hoverPoint >= 0 || d->hoverXPeak >= 0 || d->hoverYPeak >= 0 || d->hasHoverCursor;
            d->hotChartTool = 0;
            d->clearHover();
            if (changed) InvalidateRect(h, nullptr, FALSE);
            return 0;
        }

        if (msg == WM_DRAWITEM) {
            auto item = reinterpret_cast<DRAWITEMSTRUCT*>(l);
            if (item && item->CtlType == ODT_BUTTON && actionButton(item->CtlID)) {
                HIGHCONTRASTW contrast = {sizeof(HIGHCONTRASTW)};
                SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0);
                if (contrast.dwFlags & HCF_HIGHCONTRASTON) {
                    RECT rc = item->rcItem;
                    HDC dc = item->hDC;
                    int saved = SaveDC(dc);
                    DrawFrameControl(dc, &rc, DFC_BUTTON, DFCS_BUTTONPUSH | ((item->itemState & ODS_SELECTED) ? DFCS_PUSHED : 0));
                    wchar_t caption[128] = {};
                    GetWindowTextW(item->hwndItem, caption, 128);
                    SelectObject(dc, d->font);
                    SetBkMode(dc, TRANSPARENT);
                    SetTextColor(dc, GetSysColor(item->itemState & ODS_DISABLED ? COLOR_GRAYTEXT : COLOR_BTNTEXT));
                    DrawTextW(dc, caption, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                    if (item->itemState & ODS_FOCUS) { InflateRect(&rc, -3, -3); DrawFocusRect(dc, &rc); }
                    RestoreDC(dc, saved);
                } else if (item->CtlID == 762) {
                    Graphics g(item->hDC);
                    g.SetSmoothingMode(SmoothingModeAntiAlias);
                    float s = d->dpi / 96.f;
                    RectF rc(0, 0, float(item->rcItem.right), float(item->rcItem.bottom));
                    SolidBrush bg(studio_ui::dialogPalette().panel);
                    g.FillRectangle(&bg, rc);
                    bool hot = item->hwndItem == d->hotAction, pressed = (item->itemState & ODS_SELECTED) != 0;
                    if (hot || pressed)
                        studio_ui::round(g, RectF(1, 1, rc.Width - 2, rc.Height - 2), 6 * s, pressed ? studio_ui::dialogPalette().border : Color(255, 241, 245, 249));
                    Pen xp(hot ? studio_ui::dialogInk() : studio_ui::dialogMuted(), 1.5f * s);
                    xp.SetStartCap(LineCapRound);
                    xp.SetEndCap(LineCapRound);
                    float cx = rc.Width * 0.5f, cy = rc.Height * 0.5f, dxy = 4.5f * s;
                    g.DrawLine(&xp, cx - dxy, cy - dxy, cx + dxy, cy + dxy);
                    g.DrawLine(&xp, cx + dxy, cy - dxy, cx - dxy, cy + dxy);
                } else {
                    bool primary = (item->CtlID == IDCANCEL);
                    bool headerBtn = (item->CtlID == 760 || item->CtlID == 761);
                    bool hot = item->hwndItem == d->hotAction && !(item->itemState & ODS_DISABLED);
                    studio_ui::button(item, primary, hot, d->dpi / 96.f, headerBtn);
                    if (headerBtn) {
                        Graphics g(item->hDC);
                        g.SetSmoothingMode(SmoothingModeAntiAlias);
                        float s = d->dpi / 96.f;
                        RectF rc(1, 1, float(item->rcItem.right) - 2, float(item->rcItem.bottom) - 2);
                        GraphicsPath shape;
                        studio_ui::roundPath(shape, rc, 6 * s);
                        Pen outline(studio_ui::skinColors().border, 1 * s);
                        g.DrawPath(&outline, &shape);
                    }
                }
                return TRUE;
            }
        }

        if (msg == WM_ERASEBKGND) return 1;
        if (msg == WM_SIZE) { d->layout(h); return 0; }
        if (msg == WM_PAINT) {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(h, &ps);
            d->paint(h, dc);
            EndPaint(h, &ps);
            return 0;
        }
        if (msg == WM_GETMINMAXINFO) {
            auto m = reinterpret_cast<MINMAXINFO*>(l);
            m->ptMinTrackSize = {d->px(720), d->px(520)};
            return 0;
        }
        if (msg == WM_COMMAND) {
            int id = LOWORD(w);
            if (id == 760) { d->resetView(); d->clearHover(); InvalidateRect(h, nullptr, FALSE); }
            else if (id == 761) { d->exportSvg(h); }
            else if (id == 762 || id == IDCANCEL) {
                if (d->closePage) d->closePage();
                else DestroyWindow(h);
            }
            return 0;
        }
        if (msg == WM_DESTROY) {
            d->cancelPrediction();
            d->window = nullptr;
            return 0;
        }
        if (msg == WM_CLOSE) {
            if (d->closePage) d->closePage();
            else DestroyWindow(h);
            return 0;
        }
        return DefWindowProcW(h, msg, w, l);
    }

    HWND createEmbedded(HWND parent) {
        embedded = true;
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = proc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        wc.lpszClassName = L"MoleculeStudioNmr2dPage";
        RegisterClassExW(&wc);
        RECT r;
        GetClientRect(parent, &r);
        return studio_i18n::createWindowEx(
            WS_EX_CONTROLPARENT, wc.lpszClassName, L"\u4E8C\u7EF4\u6838\u78C1\u9884\u6D4B",
            WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN,
            0, 40, std::max(1, int(r.right)), std::max(1, int(r.bottom) - 40),
            parent, nullptr, wc.hInstance, this);
    }

    static bool show(HWND owner, const std::string& snapshot, const std::string& exp, const std::string& sol, const std::string& name = "") {
        Nmr2dDialog d;
        d.owner = owner;
        d.source = snapshot;
        d.experiment = exp;
        d.solvent = sol.empty() ? "cdcl3" : sol;
        d.compoundName = name;
        d.asyncPredictor = [snapshot](const std::string& action, std::string* result, const std::atomic<bool>* cancel) {
            return chemservice::run(nullptr, snapshot, "text/xml", "text/x-moleculestudio-nmr2d", action, result, cancel);
        };
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = proc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        wc.lpszClassName = L"MoleculeStudioNmr2dWindow";
        RegisterClassExW(&wc);

        UINT dpi = owner ? GetDpiForWindow(owner) : 96;
        if (!dpi) dpi = 96;
        int width = MulDiv(960, int(dpi), 96), height = MulDiv(680, int(dpi), 96);
        MONITORINFO mi = {};
        mi.cbSize = sizeof(mi);
        if (GetMonitorInfoW(MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST), &mi)) {
            width = std::min(width, int(mi.rcWork.right - mi.rcWork.left));
            height = std::min(height, int(mi.rcWork.bottom - mi.rcWork.top));
        }
        std::wstring title = W(exp) + L" \u4E8C\u7EF4\u6838\u78C1 \u2014 Molecule Studio";
        HWND h = studio_i18n::createWindowEx(
            WS_EX_DLGMODALFRAME, wc.lpszClassName, title.c_str(),
            WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
            (mi.rcWork.left + mi.rcWork.right - width) / 2,
            (mi.rcWork.top + mi.rcWork.bottom - height) / 2,
            width, height, owner, nullptr, wc.hInstance, &d);
        if (!h) return false;
        if (owner) EnableWindow(owner, FALSE);
        ShowWindow(h, SW_SHOW);
        MSG msg;
        while (IsWindow(h) && GetMessageW(&msg, nullptr, 0, 0) > 0) {
            if (!IsDialogMessageW(h, &msg)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
        if (owner) {
            EnableWindow(owner, TRUE);
            SetForegroundWindow(owner);
        }
        return true;
    }
};
#endif
