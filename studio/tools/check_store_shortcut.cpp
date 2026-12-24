#define _WIN32_WINNT 0x0A00
#define WINVER 0x0A00
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <string>

namespace apppaths {
inline bool packaged() { return false; }
inline std::wstring localAppDataDir() { return L""; }
inline std::wstring dataDir() { return L""; }
} // namespace apppaths

#include "store_shortcut.hpp"

namespace {

int g_failures = 0;

void expectBool(const char* name, bool actual, bool expected) {
    if (actual != expected) {
        std::fprintf(stderr, "FAIL %s: expected %s, got %s\n",
                     name, expected ? "true" : "false", actual ? "true" : "false");
        ++g_failures;
    }
}

void testShortcutDecisions() {
    using namespace store_shortcut;
    const std::wstring devExe = L"C:\\repo\\out\\refactor-check\\MoleculeStudio.exe";
    const std::wstring dailyExe = L"C:\\repo\\out\\Studio-1.1.15.0\\MoleculeStudio.exe";
    const std::wstring storeExe = L"C:\\Users\\u\\AppData\\Local\\Microsoft\\WindowsApps\\MoleculeStudio.Store.exe";

    // 1. Launching a dev build must NOT overwrite an existing valid daily shortcut.
    ShortcutInspect daily;
    daily.targetPath = dailyExe;
    daily.iconPath = dailyExe;
    daily.iconIndex = 0;
    daily.targetExists = true;
    expectBool("dev_preserves_daily", shouldRepairShortcut(daily, devExe, L"", false), false);

    // 2. If the old daily target was deleted/uninstalled, repoint to the running exe.
    daily.targetExists = false;
    expectBool("repoints_dead_target", shouldRepairShortcut(daily, devExe, L"", false), true);

    // 3. Same exe with clean icon/args needs no rewrite.
    ShortcutInspect cleanSame;
    cleanSame.targetPath = devExe;
    cleanSame.iconPath = devExe;
    cleanSame.iconIndex = 0;
    cleanSame.targetExists = true;
    expectBool("same_clean", shouldRepairShortcut(cleanSame, devExe, L"", false), false);

    // 4. Same exe with stale icon path DOES refresh.
    ShortcutInspect staleIcon = cleanSame;
    staleIcon.iconPath = L"C:\\old\\icon.ico";
    expectBool("same_stale_icon", shouldRepairShortcut(staleIcon, devExe, L"", false), true);

    // 5. Store legacy explorer.exe shell:AppsFolder shortcut is repaired when packaged.
    ShortcutInspect legacyStore;
    legacyStore.targetPath = L"C:\\Windows\\explorer.exe";
    legacyStore.arguments = L"shell:AppsFolder\\MoleculeStudio_abc!App";
    legacyStore.targetExists = true;
    expectBool("store_legacy_repaired", shouldRepairShortcut(legacyStore, storeExe, L"MoleculeStudio_abc!App", true), true);
    expectBool("dev_ignores_store_legacy_when_valid", shouldRepairShortcut(legacyStore, devExe, L"", false), false);

    // 6. Start-Menu dragged empty-IDList Store shortcut is repaired.
    ShortcutInspect emptyId;
    emptyId.targetPath = L"";
    emptyId.targetExists = false;
    expectBool("empty_idlist_repaired", shouldRepairShortcut(emptyId, storeExe, L"", true), true);
}

} // namespace

int main() {
    testShortcutDecisions();
    if (g_failures) {
        std::fprintf(stderr, "store_shortcut: %d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("store_shortcut: all checks passed\n");
    return 0;
}
