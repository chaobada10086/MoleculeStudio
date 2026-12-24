#include "tab_title.hpp"
#include <cstdio>
#include <string>

namespace {

int g_failures = 0;

void expectEq(const char* name, const std::wstring& actual, const std::wstring& expected) {
    if (actual != expected) {
        std::fprintf(stderr, "FAIL %s\n", name);
        ++g_failures;
    }
}

void testUntitledAndCrossWindowNumbers() {
    using namespace tab_title;
    TabTitleInput t1;
    t1.fileName = L"";
    t1.numberSuffix = L" 1";
    expectEq("untitled.title", resolveTabTitle(t1), L"\u672a\u547d\u540d\u7ed3\u6784 1");
    expectEq("untitled.display", resolveTabDisplayName(t1), L"\u672a\u547d\u540d\u7ed3\u6784 1");
    expectEq("untitled.caption", resolveWindowCaption(t1), L"\u672a\u4fdd\u5b58\u6587\u4ef6 1");
    expectEq("untitled.tooltip", resolveTabTooltip(t1),
             L"\u672a\u547d\u540d\u7ed3\u6784 1\n\u5c1a\u672a\u4fdd\u5b58\u5230\u6587\u4ef6");

    // Second tab / window keeps its own display number even if first is closed.
    TabTitleInput t2;
    t2.fileName = L"\u672a\u547d\u540d\u7ed3\u6784";
    t2.numberSuffix = L" 2";
    t2.dirty = true;
    expectEq("untitled2.caption", resolveWindowCaption(t2), L"\u672a\u4fdd\u5b58\u6587\u4ef6 2");
    expectEq("untitled2.tooltip", resolveTabTooltip(t2),
             L"\u672a\u547d\u540d\u7ed3\u6784 2  \u2022  \u672a\u4fdd\u5b58\n\u5c1a\u672a\u4fdd\u5b58\u5230\u6587\u4ef6");
}

void testSavedAndSameNameDifferentPaths() {
    using namespace tab_title;
    // Save-as transitions untitled tab to saved filename; numberSuffix is ignored for display.
    TabTitleInput a;
    a.fileName = L"aspirin.cdxml";
    a.sourcePath = L"C:\\work\\projectA\\aspirin.cdxml";
    a.numberSuffix = L" 1";
    expectEq("savedA.title", resolveTabTitle(a), L"aspirin.cdxml");
    expectEq("savedA.display", resolveTabDisplayName(a), L"aspirin");
    expectEq("savedA.caption", resolveWindowCaption(a), L"aspirin.cdxml");
    expectEq("savedA.tooltip", resolveTabTooltip(a), L"aspirin.cdxml\nC:\\work\\projectA\\aspirin.cdxml");

    // Same filename in a different folder has identical display name but distinct tooltip path.
    TabTitleInput b = a;
    b.sourcePath = L"D:\\archive\\projectB\\aspirin.cdxml";
    b.dirty = true;
    expectEq("savedB.display", resolveTabDisplayName(b), L"aspirin");
    expectEq("savedB.tooltip", resolveTabTooltip(b),
             L"aspirin.cdxml  \u2022  \u672a\u4fdd\u5b58\nD:\\archive\\projectB\\aspirin.cdxml");

    // Long dot-suffix (>6 chars including dot, e.g. .r62doc or .verylongext) is preserved.
    expectEq("ext.long", stripDocumentExtension(L"sample.verylongext"), L"sample.verylongext");
    expectEq("ext.leading_dot", stripDocumentExtension(L".hidden"), L".hidden");
    expectEq("ext.cdxml", stripDocumentExtension(L"ring.cdxml"), L"ring");
    expectEq("ext.mol", stripDocumentExtension(L"ring.mol"), L"ring");
    expectEq("ext.r62doc", stripDocumentExtension(L"ring.r62doc"), L"ring.r62doc");
}

void testRecoveredDraftAndNmrSnapshot() {
    using namespace tab_title;
    TabTitleInput draft;
    draft.fileName = L"\u672a\u4fdd\u5b58\u7684\u8349\u7a3f(1)";
    draft.sourcePath = L"";
    draft.numberSuffix = L" 3";
    draft.dirty = true;
    expectEq("draft.title", resolveTabTitle(draft), L"\u672a\u4fdd\u5b58\u7684\u8349\u7a3f(1)");
    expectEq("draft.display", resolveTabDisplayName(draft), L"\u672a\u4fdd\u5b58\u7684\u8349\u7a3f(1)");
    expectEq("draft.caption", resolveWindowCaption(draft), L"\u672a\u4fdd\u5b58\u6587\u4ef6 3");
    expectEq("draft.tooltip", resolveTabTooltip(draft),
             L"\u672a\u4fdd\u5b58\u7684\u8349\u7a3f(1)  \u2022  \u672a\u4fdd\u5b58\n\u5c1a\u672a\u4fdd\u5b58\u5230\u6587\u4ef6");

    TabTitleInput nmr;
    nmr.fileName = L"1H NMR \u00b7 aspirin";
    nmr.sourcePath = L"";
    nmr.isNmrPage = true;
    expectEq("nmr.title", resolveTabTitle(nmr), L"1H NMR \u00b7 aspirin");
    expectEq("nmr.caption", resolveWindowCaption(nmr), L"1H NMR \u00b7 aspirin");
    expectEq("nmr.tooltip", resolveTabTooltip(nmr),
             L"1H NMR \u00b7 aspirin\n\u57fa\u4e8e\u6253\u5f00\u65f6\u7684\u7ed3\u6784\u5feb\u7167\uff1b\u53ef\u4ee5\u5207\u56de\u7ed3\u6784\u6807\u7b7e\u9875\u7ee7\u7eed\u7f16\u8f91");
}

} // namespace

int main() {
    testUntitledAndCrossWindowNumbers();
    testSavedAndSameNameDifferentPaths();
    testRecoveredDraftAndNmrSnapshot();
    if (g_failures) {
        std::fprintf(stderr, "tab_title: %d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("tab_title: all checks passed\n");
    return 0;
}
