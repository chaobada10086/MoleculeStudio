#pragma once
#include <functional>
#include <string>

namespace tab_title {

struct TabTitleInput {
    std::wstring fileName;
    std::wstring sourcePath;
    std::wstring numberSuffix; // Display-only suffix such as L" 2"
    bool dirty = false;
    bool isNmrPage = false;
};

using TabTranslator = std::function<std::wstring(const std::wstring&)>;

inline std::wstring defaultTabTranslate(const std::wstring& s) {
    return s;
}

inline bool isUntitledFileName(const std::wstring& fileName) {
    return fileName.empty() || fileName == L"\u672a\u547d\u540d\u7ed3\u6784";
}

inline bool isRecoveredDraftName(const std::wstring& fileName, const std::wstring& sourcePath) {
    return sourcePath.empty() && fileName.find(L"\u672a\u4fdd\u5b58\u7684\u8349\u7a3f(") == 0;
}

inline std::wstring resolveTabTitle(
    const TabTitleInput& in,
    const TabTranslator& tr = defaultTabTranslate) {
    std::wstring text = in.fileName;
    if (text.empty()) text = L"\u672a\u547d\u540d\u7ed3\u6784";
    if (text == L"\u672a\u547d\u540d\u7ed3\u6784" && in.sourcePath.empty()) {
        text = tr(text) + in.numberSuffix;
    }
    return text;
}

// Tab labels drop the document extension; tooltips and window captions keep the full name.
inline std::wstring stripDocumentExtension(const std::wstring& text) {
    const size_t dot = text.find_last_of(L'.');
    if (dot != std::wstring::npos && dot > 0 && text.size() - dot <= 6) {
        return text.substr(0, dot);
    }
    return text;
}

inline std::wstring resolveTabDisplayName(
    const TabTitleInput& in,
    const TabTranslator& tr = defaultTabTranslate) {
    return stripDocumentExtension(resolveTabTitle(in, tr));
}

inline std::wstring resolveTabTooltip(
    const TabTitleInput& in,
    const TabTranslator& tr = defaultTabTranslate) {
    std::wstring text = resolveTabTitle(in, tr);
    if (in.isNmrPage) {
        return text + tr(L"\n\u57fa\u4e8e\u6253\u5f00\u65f6\u7684\u7ed3\u6784\u5feb\u7167\uff1b\u53ef\u4ee5\u5207\u56de\u7ed3\u6784\u6807\u7b7e\u9875\u7ee7\u7eed\u7f16\u8f91");
    }
    if (in.dirty) {
        text += tr(L"  \u2022  \u672a\u4fdd\u5b58");
    }
    if (!in.sourcePath.empty()) {
        text += L"\n" + in.sourcePath;
    } else {
        text += tr(L"\n\u5c1a\u672a\u4fdd\u5b58\u5230\u6587\u4ef6");
    }
    return text;
}

inline std::wstring resolveWindowCaption(
    const TabTitleInput& in,
    const TabTranslator& tr = defaultTabTranslate) {
    const bool untitled = isUntitledFileName(in.fileName) ||
        isRecoveredDraftName(in.fileName, in.sourcePath);
    if (untitled) {
        return tr(L"\u672a\u4fdd\u5b58\u6587\u4ef6") + in.numberSuffix;
    }
    return in.fileName;
}

} // namespace tab_title
