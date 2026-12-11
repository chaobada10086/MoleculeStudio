#pragma once
#include <algorithm>
#include <cmath>
#include <cwctype>
#include <map>
#include <string>
#include <tuple>
#include <vector>

namespace structure_store {

static constexpr size_t kMaxSearchHistory = 12;
static constexpr size_t kMaxFavorites = 256;

inline std::wstring& pathOverride() {
    static std::wstring overrideFile;
    return overrideFile;
}

inline std::wstring storePath() {
    if (!pathOverride().empty()) return pathOverride();
    return apppaths::dataFile(L"interface.ini");
}

inline std::wstring trimWide(const std::wstring& raw) {
    const auto first = raw.find_first_not_of(L" \t\r\n");
    if (first == std::wstring::npos) return std::wstring();
    const auto last = raw.find_last_not_of(L" \t\r\n");
    return raw.substr(first, last - first + 1);
}

inline std::wstring foldWide(std::wstring text) {
    for (auto& ch : text) ch = std::towlower(ch);
    return text;
}

inline std::string ringKey(const char* parentKey) {
    if (!parentKey || !parentKey[0]) return std::string();
    return std::string("ring:") + parentKey;
}

inline std::string bioKeyFromFile(const std::string& file) {
    if (file.empty()) return std::string();
    const auto dash = file.find('-');
    return "bio:" + (dash == std::string::npos ? file : file.substr(0, dash));
}

inline std::string reagentKey(const char* file) {
    if (!file || !file[0]) return std::string();
    return std::string("reagent:") + file;
}

inline std::string drugKey(const std::string& id) {
    if (id.empty()) return std::string();
    return "drug:" + id;
}

inline std::string customKeyFromPath(const std::wstring& path) {
    if (path.empty()) return std::string();
    const auto slash = path.find_last_of(L"\\/");
    std::wstring name = (slash == std::wstring::npos) ? path : path.substr(slash + 1);
    if (name.empty()) return std::string();
    return "custom:" + U(foldWide(name));
}

struct State {
    bool loaded = false;
    std::vector<std::string> favorites;
    std::vector<std::wstring> history;
};

inline State& state() {
    static State instance;
    return instance;
}

// Keep arbitrary Unicode and quoted search queries intact in ANSI profile files.
inline std::wstring encodeProfileValue(const std::string& utf8) {
    constexpr wchar_t digits[] = L"0123456789abcdef";
    std::wstring encoded = L"u8:";
    encoded.reserve(3 + 2 * utf8.size());
    for (unsigned char byte : utf8) {
        encoded += digits[byte >> 4];
        encoded += digits[byte & 15];
    }
    return encoded;
}

inline std::string decodeProfileValue(const std::wstring& value) {
    if (value.compare(0, 3, L"u8:") != 0) return U(value);
    if ((value.size() - 3) % 2 != 0) return {};
    const std::wstring digits = L"0123456789abcdef";
    std::string utf8;
    utf8.reserve((value.size() - 3) / 2);
    for (size_t i = 3; i < value.size(); i += 2) {
        const auto high = digits.find(value[i]);
        const auto low = digits.find(value[i + 1]);
        if (high == std::wstring::npos || low == std::wstring::npos) return {};
        utf8 += static_cast<char>(high * 16 + low);
    }
    return utf8;
}

inline void loadFrom(const std::wstring& file, State& st) {
    st.favorites.clear();
    st.history.clear();
    st.loaded = true;
    if (file.empty()) return;

    const int favCount = std::max(0, std::min(int(kMaxFavorites),
        int(GetPrivateProfileIntW(L"StructureLibraryFavorites", L"Count", 0, file.c_str()))));
    wchar_t buf[4096] = {};
    for (int i = 0; i < favCount; ++i) {
        auto keyName = L"Item" + std::to_wstring(i);
        buf[0] = 0;
        GetPrivateProfileStringW(L"StructureLibraryFavorites", keyName.c_str(), L"", buf, 4096, file.c_str());
        std::string utf8 = decodeProfileValue(buf);
        if (utf8.empty()) continue;
        if (std::find(st.favorites.begin(), st.favorites.end(), utf8) == st.favorites.end()) {
            st.favorites.push_back(std::move(utf8));
        }
    }

    const int histCount = std::max(0, std::min(int(kMaxSearchHistory),
        int(GetPrivateProfileIntW(L"WorkspaceSearchHistory", L"Count", 0, file.c_str()))));
    for (int i = 0; i < histCount; ++i) {
        auto keyName = L"Item" + std::to_wstring(i);
        buf[0] = 0;
        GetPrivateProfileStringW(L"WorkspaceSearchHistory", keyName.c_str(), L"", buf, 4096, file.c_str());
        std::wstring trimmed = trimWide(W(decodeProfileValue(buf)));
        if (trimmed.empty()) continue;
        const std::wstring folded = foldWide(trimmed);
        const bool dup = std::any_of(st.history.begin(), st.history.end(),
            [&](const std::wstring& existing) { return foldWide(existing) == folded; });
        if (!dup) st.history.push_back(std::move(trimmed));
    }
}

inline void ensureLoaded() {
    auto& st = state();
    if (!st.loaded) loadFrom(storePath(), st);
}

inline void reload() {
    loadFrom(storePath(), state());
}

inline bool saveFavorites() {
    const auto file = storePath();
    if (file.empty()) return false;
    const auto& favs = state().favorites;
    WritePrivateProfileStringW(L"StructureLibraryFavorites", nullptr, nullptr, file.c_str());
    bool ok = WritePrivateProfileStringW(L"StructureLibraryFavorites", L"Count",
        std::to_wstring(favs.size()).c_str(), file.c_str()) != FALSE;
    for (size_t i = 0; i < favs.size(); ++i) {
        auto keyName = L"Item" + std::to_wstring(i);
        ok &= WritePrivateProfileStringW(L"StructureLibraryFavorites", keyName.c_str(),
            encodeProfileValue(favs[i]).c_str(), file.c_str()) != FALSE;
    }
    return ok;
}

inline bool saveHistory() {
    const auto file = storePath();
    if (file.empty()) return false;
    const auto& hist = state().history;
    WritePrivateProfileStringW(L"WorkspaceSearchHistory", nullptr, nullptr, file.c_str());
    bool ok = WritePrivateProfileStringW(L"WorkspaceSearchHistory", L"Count",
        std::to_wstring(hist.size()).c_str(), file.c_str()) != FALSE;
    for (size_t i = 0; i < hist.size(); ++i) {
        auto keyName = L"Item" + std::to_wstring(i);
        ok &= WritePrivateProfileStringW(L"WorkspaceSearchHistory", keyName.c_str(),
            encodeProfileValue(U(hist[i])).c_str(), file.c_str()) != FALSE;
    }
    return ok;
}

inline const std::vector<std::string>& favorites() {
    ensureLoaded();
    return state().favorites;
}

inline bool isFavorite(const std::string& key) {
    if (key.empty()) return false;
    ensureLoaded();
    const auto& favs = state().favorites;
    return std::find(favs.begin(), favs.end(), key) != favs.end();
}

inline bool setFavorite(const std::string& key, bool on) {
    if (key.empty()) return false;
    ensureLoaded();
    auto& favs = state().favorites;
    auto it = std::find(favs.begin(), favs.end(), key);
    if (on) {
        if (it != favs.end()) favs.erase(it);
        favs.insert(favs.begin(), key);
        if (favs.size() > kMaxFavorites) favs.resize(kMaxFavorites);
    } else {
        if (it == favs.end()) return false;
        favs.erase(it);
    }
    saveFavorites();
    return on;
}

inline bool toggleFavorite(const std::string& key) {
    if (key.empty()) return false;
    return setFavorite(key, !isFavorite(key));
}

inline const std::vector<std::wstring>& searchHistory() {
    ensureLoaded();
    return state().history;
}

inline bool recordSearchQuery(const std::wstring& raw) {
    const std::wstring trimmed = trimWide(raw);
    if (trimmed.empty()) return false;
    ensureLoaded();
    auto& hist = state().history;
    const std::wstring folded = foldWide(trimmed);
    hist.erase(std::remove_if(hist.begin(), hist.end(),
        [&](const std::wstring& existing) { return foldWide(existing) == folded; }), hist.end());
    hist.insert(hist.begin(), trimmed);
    if (hist.size() > kMaxSearchHistory) hist.resize(kMaxSearchHistory);
    saveHistory();
    return true;
}

inline void clearSearchHistory() {
    ensureLoaded();
    state().history.clear();
    saveHistory();
}

struct PathGuard {
    std::wstring previous;
    explicit PathGuard(const std::wstring& tempPath) : previous(pathOverride()) {
        pathOverride() = tempPath;
        reload();
    }
    ~PathGuard() {
        pathOverride() = previous;
        reload();
    }
};

} // namespace structure_store

namespace studio_ui_icons {

inline void drawStar(Graphics& g, float cx, float cy, float outerR, bool filled,
                     Color fillCol, Color strokeCol, float strokeW = 1.35f) {
    if (outerR <= 0.5f) return;
    const float innerR = outerR * 0.44f;
    PointF pts[10];
    constexpr double kPi = 3.14159265358979323846;
    for (int i = 0; i < 10; ++i) {
        const double angle = -kPi * 0.5 + i * (kPi / 5.0);
        const float r = (i % 2 == 0) ? outerR : innerR;
        pts[i] = PointF(cx + float(std::cos(angle)) * r, cy + float(std::sin(angle)) * r);
    }
    if (filled) {
        SolidBrush brush(fillCol);
        g.FillPolygon(&brush, pts, 10);
    }
    Pen pen(strokeCol, strokeW);
    pen.SetLineJoin(LineJoinRound);
    g.DrawPolygon(&pen, pts, 10);
}

inline void drawClock(Graphics& g, float cx, float cy, float r, Color strokeCol, float strokeW = 1.35f) {
    if (r <= 0.5f) return;
    Pen pen(strokeCol, strokeW);
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    g.DrawEllipse(&pen, cx - r, cy - r, r * 2.f, r * 2.f);
    g.DrawLine(&pen, cx, cy - r * 0.52f, cx, cy);
    g.DrawLine(&pen, cx, cy, cx + r * 0.42f, cy + r * 0.28f);
}

inline void drawMagnifier(Graphics& g, float cx, float cy, float r, Color strokeCol, float strokeW = 1.4f) {
    if (r <= 0.5f) return;
    Pen pen(strokeCol, strokeW);
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    g.DrawEllipse(&pen, cx - r, cy - r, r * 2.f, r * 2.f);
    g.DrawLine(&pen, cx + r * 0.72f, cy + r * 0.72f, cx + r * 1.55f, cy + r * 1.55f);
}

inline void drawClearX(Graphics& g, float cx, float cy, float halfSize, Color strokeCol, float strokeW = 1.4f) {
    if (halfSize <= 0.5f) return;
    Pen pen(strokeCol, strokeW);
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    g.DrawLine(&pen, cx - halfSize, cy - halfSize, cx + halfSize, cy + halfSize);
    g.DrawLine(&pen, cx + halfSize, cy - halfSize, cx - halfSize, cy + halfSize);
}

} // namespace studio_ui_icons

namespace studio_segmented {

struct Layout {
    RectF trackRect;
    std::vector<RectF> itemRects;
};

inline float measureLabelWidth(const std::wstring& text, float fontSize, bool bold) {
    if (text.empty()) return 0.f;
    static std::map<std::tuple<std::wstring, int, bool>, float> cache;
    const int sizeKey = int(std::lround(fontSize * 10.f));
    auto key = std::make_tuple(text, sizeKey, bold);
    auto it = cache.find(key);
    if (it != cache.end()) return it->second;
    Bitmap surface(1, 1, PixelFormat32bppARGB);
    Graphics g(&surface);
    Font* f = studio_ui::cachedFont(fontSize, bold);
    StringFormat fmt;
    fmt.SetFormatFlags(StringFormatFlagsNoWrap);
    RectF bounds;
    g.MeasureString(text.c_str(), int(text.size()), f, PointF(0, 0), &fmt, &bounds);
    if (cache.size() > 2048) cache.clear();
    return cache[key] = bounds.Width;
}

inline Layout compute(const std::vector<std::wstring>& labels, float x, float y, float maxW, float s) {
    Layout out;
    const size_t n = labels.size();
    if (n <= 1 || maxW <= 16.f * s) return out;

    const float pad = 3.f * s;
    const float gap = 3.f * s;
    const float rowH = 26.f * s;
    const float innerW = std::max(24.f * s, maxW - pad * 2.f);
    const float fontSize = 11.f * s;

    std::vector<float> nat(n, 0.f);
    float totalNat = 0.f;
    for (size_t i = 0; i < n; ++i) {
        nat[i] = std::max(42.f * s, measureLabelWidth(labels[i], fontSize, true) + 14.f * s);
        totalNat += nat[i];
    }

    std::vector<std::vector<size_t>> rows;
    if (totalNat + gap * float(n - 1) <= innerW + 0.5f) {
        std::vector<size_t> single(n);
        for (size_t i = 0; i < n; ++i) single[i] = i;
        rows.push_back(std::move(single));
    } else if (n == 4 &&
               nat[0] + nat[1] + gap <= innerW + 18.f * s &&
               nat[2] + nat[3] + gap <= innerW + 18.f * s) {
        // Balanced 2x2 grid for 4 conformers (e.g. 4C1, 1C4, Haworth, Fischer).
        rows.push_back({0, 1});
        rows.push_back({2, 3});
    } else {
        std::vector<size_t> cur;
        float curW = 0.f;
        for (size_t i = 0; i < n; ++i) {
            const float need = cur.empty() ? nat[i] : (curW + gap + nat[i]);
            if (!cur.empty() && need > innerW + 0.5f) {
                rows.push_back(std::move(cur));
                cur.clear();
                curW = 0.f;
            }
            curW = cur.empty() ? nat[i] : (curW + gap + nat[i]);
            cur.push_back(i);
        }
        if (!cur.empty()) rows.push_back(std::move(cur));
    }

    out.itemRects.resize(n);
    const bool rtl = studio_i18n::rtl();
    for (size_t r = 0; r < rows.size(); ++r) {
        const auto& row = rows[r];
        const size_t k = row.size();
        const float ry = y + pad + float(r) * (rowH + gap);
        const float avail = std::max(12.f * s, innerW - gap * float(k > 0 ? k - 1 : 0));
        float rowSum = 0.f, rowMax = 0.f;
        for (size_t idx : row) {
            rowSum += nat[idx];
            rowMax = std::max(rowMax, nat[idx]);
        }
        const float equalW = avail / float(std::max<size_t>(1, k));
        std::vector<float> widths(k, equalW);
        if (rowMax > equalW + 0.5f && rowSum > 0.f) {
            for (size_t j = 0; j < k; ++j) widths[j] = avail * (nat[row[j]] / rowSum);
        }
        float cx = rtl ? (x + maxW - pad) : (x + pad);
        for (size_t j = 0; j < k; ++j) {
            const float bw = widths[j];
            const float bx = rtl ? (cx - bw) : cx;
            out.itemRects[row[j]] = RectF(bx, ry, bw, rowH);
            cx = rtl ? (bx - gap) : (bx + bw + gap);
        }
    }

    const float totalH = pad * 2.f + float(rows.size()) * rowH +
                         float(rows.size() > 1 ? rows.size() - 1 : 0) * gap;
    out.trackRect = RectF(x, y, maxW, totalH);
    return out;
}

inline void paint(Graphics& g, const Layout& layout, const std::vector<std::wstring>& labels,
                  int selectedIdx, int hoverIdx, float s,
                  Color accentCol, Color strongCol, Color inkCol, Color mutedCol, Color borderCol) {
    if (layout.itemRects.empty() || layout.itemRects.size() != labels.size()) return;
    const auto fillRound = [&](RectF r, float rad, Color c) {
        if (r.Width <= 0.f || r.Height <= 0.f) return;
        const float rr = std::max(0.f, std::min(rad, std::min(r.Width, r.Height) * 0.5f));
        GraphicsPath p;
        if (rr < 0.5f) p.AddRectangle(r);
        else studio_ui::roundPath(p, r, rr);
        SolidBrush b(c);
        g.FillPath(&b, &p);
    };
    const auto strokeRound = [&](RectF r, float rad, Color c, float w) {
        if (r.Width <= 0.f || r.Height <= 0.f) return;
        const float rr = std::max(0.f, std::min(rad, std::min(r.Width, r.Height) * 0.5f));
        GraphicsPath p;
        if (rr < 0.5f) p.AddRectangle(r);
        else studio_ui::roundPath(p, r, rr);
        Pen pen(c, w);
        pen.SetAlignment(PenAlignmentInset);
        g.DrawPath(&pen, &p);
    };

    const Color trackFill(255, 238, 241, 246);
    const Color trackBorder = studio_ui::mix(Color::White, borderCol, 0.65);
    fillRound(layout.trackRect, 8.f * s, trackFill);
    strokeRound(layout.trackRect, 8.f * s, trackBorder, 1.f);

    for (size_t i = 0; i < labels.size(); ++i) {
        const RectF& r = layout.itemRects[i];
        const bool sel = (int(i) == selectedIdx);
        const bool hot = (!sel && int(i) == hoverIdx);
        if (sel) {
            // Soft drop shadow + crisp white pill
            fillRound(RectF(r.X, r.Y + 1.f * s, r.Width, r.Height), 6.f * s, Color(22, 18, 28, 45));
            fillRound(r, 6.f * s, Color::White);
            strokeRound(r, 6.f * s, studio_ui::mix(Color::White, accentCol, 0.28), 1.f);
        } else if (hot) {
            fillRound(r, 6.f * s, Color(255, 246, 248, 252));
        }
        const float baseFont = 11.f * s;
        float fontSize = baseFont;
        const float measured = measureLabelWidth(labels[i], baseFont, sel);
        const float availText = std::max(12.f * s, r.Width - 8.f * s);
        if (measured > availText) fontSize = std::max(8.5f * s, baseFont * (availText / measured));
        studio_ui::label(g, labels[i], RectF(r.X + 4.f * s, r.Y, availText, r.Height),
                         fontSize, sel ? strongCol : (hot ? inkCol : mutedCol), sel, true, true);
    }
}

} // namespace studio_segmented
