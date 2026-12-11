#pragma once
// Offline small-molecule drug library loader, search index, and native 2D Session builder.
// Reads the separate CC BY-SA 3.0 ChEMBL-derived data asset from drug_library/drugs_chembl.tsv.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cwctype>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace drug_library {

struct DrugEntry {
    std::string id;
    std::string title;
    std::string english;
    std::string zhAliases;
    std::string synonyms;
    std::string category;
    std::string formula;
    std::string smiles;
    std::string atomsSpec;
    std::string bondsSpec;

    std::wstring titleFold;
    std::wstring englishFold;
    std::vector<std::wstring> zhFold;
    std::vector<std::wstring> synFold;
    std::wstring formulaFold;
    std::wstring idFold;
};

struct State {
    bool loaded = false;
    std::vector<DrugEntry> items;
    std::vector<std::string> categories;
};

inline std::wstring& pathOverride() {
    static std::wstring overridePath;
    return overridePath;
}

inline std::wstring assetPath() {
    if (!pathOverride().empty()) return pathOverride();
    return apppaths::assetFile(L"drug_library\\drugs_chembl.tsv");
}

inline State& state() {
    static State instance;
    return instance;
}

inline std::wstring foldText(std::wstring text) {
    for (auto& ch : text) ch = std::towlower(ch);
    return text;
}

inline std::string readFileBytes(const std::wstring& path) {
    if (path.empty()) return std::string();
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return std::string();
    LARGE_INTEGER fileSize = {};
    if (!GetFileSizeEx(file, &fileSize) || fileSize.QuadPart <= 0 || fileSize.QuadPart > 64 * 1024 * 1024) {
        CloseHandle(file);
        return std::string();
    }
    std::string bytes(size_t(fileSize.QuadPart), '\0');
    size_t offset = 0;
    while (offset < bytes.size()) {
        DWORD chunk = DWORD(std::min<size_t>(bytes.size() - offset, 1 << 20));
        DWORD got = 0;
        if (!ReadFile(file, &bytes[offset], chunk, &got, nullptr) || got == 0) break;
        offset += got;
    }
    CloseHandle(file);
    bytes.resize(offset);
    return bytes;
}

inline void splitPipeFolded(const std::string& raw, std::vector<std::wstring>& out) {
    out.clear();
    size_t start = 0;
    while (start < raw.size()) {
        size_t pos = raw.find('|', start);
        size_t len = (pos == std::string::npos) ? (raw.size() - start) : (pos - start);
        if (len > 0) {
            std::wstring item = foldText(W(raw.substr(start, len)));
            if (!item.empty()) out.push_back(std::move(item));
        }
        if (pos == std::string::npos) break;
        start = pos + 1;
    }
}

inline std::string replacePipesWithSpaces(const std::string& raw) {
    std::string out = raw;
    for (size_t i = 0; i < out.size(); ++i) {
        if (out[i] == '|') out[i] = ' ';
    }
    return out;
}

inline void loadInto(const std::wstring& path, State& st) {
    st.items.clear();
    st.categories.clear();
    st.loaded = true;

    const std::string bytes = readFileBytes(path);
    if (bytes.empty()) return;

    // Canonical ATC therapeutic category order; any additional categories append after.
    static const char* kCategoryOrder[] = {
        "心血管系统", "神经系统", "抗感染药", "消化与代谢", "解热镇痛与骨骼肌",
        "抗肿瘤与免疫调节", "呼吸系统", "血液与造血", "激素与内分泌",
        "泌尿生殖与性激素", "皮肤用药", "感觉器官用药", "抗寄生虫药", "其他药物"
    };
    std::vector<std::string> presentCategories;

    size_t pos = 0;
    if (bytes.size() >= 3 &&
        static_cast<unsigned char>(bytes[0]) == 0xEF &&
        static_cast<unsigned char>(bytes[1]) == 0xBB &&
        static_cast<unsigned char>(bytes[2]) == 0xBF) {
        pos = 3;
    }

    st.items.reserve(2200);
    while (pos < bytes.size()) {
        size_t nl = bytes.find('\n', pos);
        size_t end = (nl == std::string::npos) ? bytes.size() : nl;
        if (end > pos && bytes[end - 1] == '\r') --end;
        if (end > pos && bytes[pos] != '#') {
            std::string cols[10];
            size_t fieldStart = pos;
            int col = 0;
            while (col < 10 && fieldStart <= end) {
                size_t tab = bytes.find('\t', fieldStart);
                if (tab == std::string::npos || tab > end) {
                    cols[col++] = bytes.substr(fieldStart, end - fieldStart);
                    break;
                }
                cols[col++] = bytes.substr(fieldStart, tab - fieldStart);
                fieldStart = tab + 1;
            }
            if (col == 10 && !cols[0].empty() && !cols[1].empty() && !cols[8].empty()) {
                DrugEntry entry;
                entry.id = std::move(cols[0]);
                entry.title = std::move(cols[1]);
                entry.english = std::move(cols[2]);
                entry.zhAliases = std::move(cols[3]);
                entry.synonyms = std::move(cols[4]);
                entry.category = cols[5].empty() ? std::string("其他药物") : std::move(cols[5]);
                entry.formula = std::move(cols[6]);
                entry.smiles = std::move(cols[7]);
                entry.atomsSpec = std::move(cols[8]);
                entry.bondsSpec = std::move(cols[9]);

                entry.titleFold = foldText(W(entry.title));
                entry.englishFold = foldText(W(entry.english));
                splitPipeFolded(entry.zhAliases, entry.zhFold);
                splitPipeFolded(entry.synonyms, entry.synFold);
                entry.formulaFold = foldText(W(entry.formula));
                entry.idFold = foldText(W(entry.id));

                if (std::find(presentCategories.begin(), presentCategories.end(), entry.category) ==
                    presentCategories.end()) {
                    presentCategories.push_back(entry.category);
                }
                st.items.push_back(std::move(entry));
            }
        }
        if (nl == std::string::npos) break;
        pos = nl + 1;
    }

    for (size_t i = 0; i < sizeof(kCategoryOrder) / sizeof(kCategoryOrder[0]); ++i) {
        const std::string cat(kCategoryOrder[i]);
        if (std::find(presentCategories.begin(), presentCategories.end(), cat) != presentCategories.end()) {
            st.categories.push_back(cat);
        }
    }
    for (const auto& cat : presentCategories) {
        if (std::find(st.categories.begin(), st.categories.end(), cat) == st.categories.end()) {
            st.categories.push_back(cat);
        }
    }
}

inline void ensureLoaded() {
    auto& st = state();
    if (!st.loaded) loadInto(assetPath(), st);
}

inline void reload() {
    loadInto(assetPath(), state());
}

inline const std::vector<DrugEntry>& entries() {
    ensureLoaded();
    return state().items;
}

inline const std::vector<std::string>& categories() {
    ensureLoaded();
    return state().categories;
}

inline int matchRank(const DrugEntry& e, const std::wstring& foldedQuery) {
    if (foldedQuery.empty()) return 0;
    if (e.titleFold == foldedQuery || e.englishFold == foldedQuery || e.idFold == foldedQuery) return 0;
    for (const auto& zh : e.zhFold) {
        if (zh == foldedQuery) return 0;
    }
    for (const auto& syn : e.synFold) {
        if (syn == foldedQuery) return 4;
    }
    if (e.titleFold.compare(0, foldedQuery.size(), foldedQuery) == 0 ||
        e.englishFold.compare(0, foldedQuery.size(), foldedQuery) == 0) {
        return 10;
    }
    for (const auto& zh : e.zhFold) {
        if (zh.compare(0, foldedQuery.size(), foldedQuery) == 0) return 10;
    }
    for (const auto& syn : e.synFold) {
        if (syn.compare(0, foldedQuery.size(), foldedQuery) == 0) return 14;
    }
    if (e.titleFold.find(foldedQuery) != std::wstring::npos ||
        e.englishFold.find(foldedQuery) != std::wstring::npos) {
        return 20;
    }
    for (const auto& zh : e.zhFold) {
        if (zh.find(foldedQuery) != std::wstring::npos) return 20;
    }
    for (const auto& syn : e.synFold) {
        if (syn.find(foldedQuery) != std::wstring::npos) return 26;
    }
    if (!e.formulaFold.empty() && e.formulaFold == foldedQuery) return 32;
    if ((!e.formulaFold.empty() && e.formulaFold.find(foldedQuery) != std::wstring::npos) ||
        e.idFold.find(foldedQuery) != std::wstring::npos) {
        return 36;
    }
    return -1;
}

inline std::vector<std::pair<int, size_t>> search(const std::wstring& rawQuery, size_t limit = 32) {
    const std::wstring folded = foldText(structure_store::trimWide(rawQuery));
    if (folded.empty()) return {};
    const auto& list = entries();
    std::vector<std::pair<int, size_t>> hits;
    hits.reserve(std::min<size_t>(64, list.size()));
    for (size_t i = 0; i < list.size(); ++i) {
        const int r = matchRank(list[i], folded);
        if (r >= 0) hits.emplace_back(r, i);
    }
    std::stable_sort(hits.begin(), hits.end(),
                     [](const std::pair<int, size_t>& a, const std::pair<int, size_t>& b) {
                         return a.first < b.first;
                     });
    if (limit > 0 && hits.size() > limit) hits.resize(limit);
    return hits;
}

// Locale-independent ASCII number parsers for compact 2D coordinate specs.
inline bool parseAsciiInt(const char* begin, const char* end, int& out) {
    if (begin >= end) return false;
    bool neg = false;
    const char* p = begin;
    if (*p == '-') { neg = true; ++p; }
    else if (*p == '+') { ++p; }
    if (p >= end) return false;
    long long v = 0;
    for (; p < end; ++p) {
        if (*p < '0' || *p > '9') return false;
        v = v * 10 + (*p - '0');
    }
    out = int(neg ? -v : v);
    return true;
}

inline bool parseAsciiDouble(const char* begin, const char* end, double& out) {
    if (begin >= end) return false;
    const char* p = begin;
    bool neg = false;
    if (*p == '-') { neg = true; ++p; }
    else if (*p == '+') { ++p; }
    if (p >= end) return false;
    double val = 0.0;
    bool anyDigit = false;
    while (p < end && *p >= '0' && *p <= '9') {
        val = val * 10.0 + double(*p - '0');
        anyDigit = true;
        ++p;
    }
    if (p < end && *p == '.') {
        ++p;
        double scale = 0.1;
        while (p < end && *p >= '0' && *p <= '9') {
            val += double(*p - '0') * scale;
            scale *= 0.1;
            anyDigit = true;
            ++p;
        }
    }
    if (!anyDigit) return false;
    if (p < end && (*p == 'e' || *p == 'E')) {
        ++p;
        int exp = 0;
        if (!parseAsciiInt(p, end, exp)) return false;
        val *= std::pow(10.0, double(exp));
        p = end;
    }
    if (p != end || !std::isfinite(val)) return false;
    out = neg ? -val : val;
    return true;
}

inline std::shared_ptr<Session> loadSession(size_t index) {
    const auto& entry = entries().at(index);
    auto source = std::make_shared<Session>();
    auto& doc = source->doc;
    const double bondLength = doc.defaultBondLength();
    std::vector<ObjectId> atomIds;
    atomIds.reserve(48);

    const char* aData = entry.atomsSpec.data();
    const size_t aLen = entry.atomsSpec.size();
    size_t pos = 0;
    while (pos < aLen) {
        size_t sep = entry.atomsSpec.find(';', pos);
        size_t end = (sep == std::string::npos) ? aLen : sep;
        if (end > pos) {
            const char* fBegin[6] = {};
            const char* fEnd[6] = {};
            int nf = 0;
            size_t fp = pos;
            while (nf < 6 && fp <= end) {
                size_t comma = entry.atomsSpec.find(',', fp);
                if (comma == std::string::npos || comma > end) {
                    fBegin[nf] = aData + fp;
                    fEnd[nf] = aData + end;
                    ++nf;
                    break;
                }
                fBegin[nf] = aData + fp;
                fEnd[nf] = aData + comma;
                ++nf;
                fp = comma + 1;
            }
            int z = 6, q = 0, h = -1, iso = 0;
            double x = 0.0, y = 0.0;
            if (nf < 3 ||
                !parseAsciiInt(fBegin[0], fEnd[0], z) ||
                !parseAsciiDouble(fBegin[1], fEnd[1], x) ||
                !parseAsciiDouble(fBegin[2], fEnd[2], y)) {
                throw std::runtime_error(entry.title + "：原子坐标数据无效");
            }
            if (nf >= 4) parseAsciiInt(fBegin[3], fEnd[3], q);
            if (nf >= 5) parseAsciiInt(fBegin[4], fEnd[4], h);
            if (nf >= 6) parseAsciiInt(fBegin[5], fEnd[5], iso);

            AtomRecord record;
            record.position = Vec2(x * bondLength, y * bondLength);
            record.element = int16_t(z);
            record.semantics.charge = int8_t(q);
            record.semantics.implicitHydrogens = int8_t(h);
            record.semantics.isotope = int16_t(iso);
            ObjectId id = kInvalidObjectId;
            auto err = doc.addAtomRecord(record, &id);
            if (!err.ok()) throw std::runtime_error(entry.title + "：" + err.message);
            atomIds.push_back(id);
        }
        if (sep == std::string::npos) break;
        pos = sep + 1;
    }

    const char* bData = entry.bondsSpec.data();
    const size_t bLen = entry.bondsSpec.size();
    pos = 0;
    while (pos < bLen) {
        size_t sep = entry.bondsSpec.find(';', pos);
        size_t end = (sep == std::string::npos) ? bLen : sep;
        if (end > pos) {
            const char* fBegin[4] = {};
            const char* fEnd[4] = {};
            int nf = 0;
            size_t fp = pos;
            while (nf < 4 && fp <= end) {
                size_t comma = entry.bondsSpec.find(',', fp);
                if (comma == std::string::npos || comma > end) {
                    fBegin[nf] = bData + fp;
                    fEnd[nf] = bData + end;
                    ++nf;
                    break;
                }
                fBegin[nf] = bData + fp;
                fEnd[nf] = bData + comma;
                ++nf;
                fp = comma + 1;
            }
            int aIdx = -1, bIdx = -1, order = 1, disp = 0;
            if (nf < 3 ||
                !parseAsciiInt(fBegin[0], fEnd[0], aIdx) ||
                !parseAsciiInt(fBegin[1], fEnd[1], bIdx) ||
                !parseAsciiInt(fBegin[2], fEnd[2], order) ||
                aIdx < 0 || bIdx < 0 ||
                size_t(aIdx) >= atomIds.size() || size_t(bIdx) >= atomIds.size()) {
                throw std::runtime_error(entry.title + "：化学键索引无效");
            }
            if (nf >= 4) parseAsciiInt(fBegin[3], fEnd[3], disp);

            BondRecord record;
            record.beginAtom = atomIds[size_t(aIdx)];
            record.endAtom = atomIds[size_t(bIdx)];
            record.order = (order == 2) ? BondOrder::Double : (order == 3) ? BondOrder::Triple : BondOrder::Single;
            if (disp == 1) {
                record.display = BondDisplay::Wedge;
                record.stereo = BondStereo::Up;
            } else if (disp == 2) {
                record.display = BondDisplay::WedgeHash;
                record.stereo = BondStereo::Down;
            } else if (disp == 3) {
                record.display = BondDisplay::Wavy;
                record.stereo = BondStereo::Either;
            } else {
                record.display = BondDisplay::Normal;
                record.stereo = BondStereo::None;
            }
            ObjectId bondId = kInvalidObjectId;
            auto err = doc.addBondRecord(record, &bondId);
            if (!err.ok()) throw std::runtime_error(entry.title + "：" + err.message);
            if (disp == 4 && record.order == BondOrder::Double) {
                doc.extensions(ObjectRef(ObjectKind::Bond, bondId)).set("studio.bond.unspecifiedEZ", "yes");
            }
        }
        if (sep == std::string::npos) break;
        pos = sep + 1;
    }

    if (atomIds.empty()) throw std::runtime_error(entry.title + "：结构为空");
    source->refresh();
    return source;
}

inline TemplateLibraryModel libraryModel() {
    TemplateLibraryModel model;
    model.title = "药物分子";
    model.noun = "药物";
    model.cue = "搜索中文通用名、英文名、同义词、分子式或 ChEMBL ID…";
    model.windowClass = L"MoleculeStudioDrugLibrary";
    model.cardHeight = 154;
    model.thumbnailHeight = 96;

    const auto& list = entries();
    model.categories = categories();
    model.parents.reserve(list.size());
    model.variants.reserve(list.size());
    for (size_t i = 0; i < list.size(); ++i) {
        const auto& e = list[i];
        std::string aliases;
        if (!e.zhAliases.empty()) aliases += replacePipesWithSpaces(e.zhAliases) + " ";
        if (!e.synonyms.empty()) aliases += replacePipesWithSpaces(e.synonyms) + " ";
        aliases += e.formula + " " + e.id;
        model.parents.emplace_back(e.title, e.english, std::move(aliases), e.category,
                                   int(i), 1, structure_store::drugKey(e.id));
        model.variants.emplace_back(int(i), "结构式", e.formula);
        model.variants.back().sourceIndex = int(i);
    }
    model.load = [](int index) { return loadSession(size_t(index)); };
    model.matchRank = [](int parent, const std::wstring& query) {
        const auto& items = entries();
        if (parent < 0 || size_t(parent) >= items.size()) return -1;
        return matchRank(items[size_t(parent)], foldText(structure_store::trimWide(query)));
    };
    return model;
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

} // namespace drug_library
