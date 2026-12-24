#pragma once
#include <cstring>
#include <cwctype>
#include <string>
#ifdef _WIN32
#include <shlobj.h>
#endif

namespace store_shortcut {

struct ShortcutInspect {
    std::wstring targetPath;
    std::wstring arguments;
    std::wstring iconPath;
    int iconIndex = 0;
    bool targetExists = false;
};

inline bool equalsIgnoreCase(const std::wstring& a, const std::wstring& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::towlower(a[i]) != std::towlower(b[i])) return false;
    }
    return true;
}

inline std::wstring pathLeaf(const std::wstring& p) {
    const auto slash = p.find_last_of(L"/\\");
    return (slash == std::wstring::npos) ? p : p.substr(slash + 1);
}

// Pure decision rule for whether an existing desktop shortcut should be rewritten.
// Preserves valid side-by-side installs and user desktop shortcuts when launching a
// dev/test build, while still repairing broken Store/legacy shortcuts and dead targets.
inline bool shouldRepairShortcut(
    const ShortcutInspect& existing,
    const std::wstring& currentExePath,
    const std::wstring& applicationId,
    bool isPackaged,
    const std::wstring& desiredIconPath = L"") {
    const std::wstring leaf = pathLeaf(existing.targetPath);
    const std::wstring expectedIcon = desiredIconPath.empty() ? currentExePath : desiredIconPath;

    // 1. Start-Menu dragged Store shortcut (IDList-only -> GetPath() is empty -> blocks drag-and-drop).
    const bool isEmptyIdList = existing.targetPath.empty();
    // 2. Legacy explorer.exe shell:AppsFolder\... shortcut (blocks drag-and-drop).
    const bool isExplorerApps = equalsIgnoreCase(leaf, L"explorer.exe") &&
        ((!applicationId.empty() && existing.arguments.find(applicationId) != std::wstring::npos) ||
         existing.arguments.find(L"MoleculeStudio") != std::wstring::npos);
    if (isEmptyIdList || isExplorerApps) {
        return isPackaged || !existing.targetExists;
    }

    // 3. MoleculeStudio executable shortcut:
    const bool isOwnExe = equalsIgnoreCase(leaf, L"MoleculeStudio.exe") ||
                          equalsIgnoreCase(leaf, L"MoleculeStudio.Store.exe");
    if (!isOwnExe) return false;

    const bool sameTarget = equalsIgnoreCase(existing.targetPath, currentExePath);
    if (sameTarget) {
        // Refresh only if arguments or icon metadata drifted on this exact executable.
        return !existing.arguments.empty() ||
               !equalsIgnoreCase(existing.iconPath, expectedIcon) ||
               existing.iconIndex != 0;
    }

    // Different MoleculeStudio.exe: keep the user's shortcut untouched if that target
    // still exists on disk (parallel install or daily build while testing a dev build).
    // Only repoint when the old target was removed/uninstalled.
    return !existing.targetExists;
}

#ifdef _WIN32
// Extract the first RT_GROUP_ICON from the running module into a stable .ico file
// outside WindowsApps so Explorer can always render the Store shortcut icon even
// though the WindowsApps\MoleculeStudio.Store.exe execution alias is a 0-byte reparse point.
inline bool extractSelfIconToFile(const std::wstring& icoPath) {
#pragma pack(push, 2)
    struct GrpIconDir { WORD reserved, type, count; };
    struct GrpIconDirEntry { BYTE w, h, colors, reserved; WORD planes, bitCount; DWORD bytesInRes; WORD id; };
    struct FileIconDirEntry { BYTE w, h, colors, reserved; WORD planes, bitCount; DWORD bytesInRes, imageOffset; };
#pragma pack(pop)
    HMODULE mod = GetModuleHandleW(nullptr);
    HRSRC found = nullptr;
    struct Finder { HRSRC* out; };
    Finder ctx{&found};
    EnumResourceNamesW(mod, MAKEINTRESOURCEW(14),
        [](HMODULE h, LPCWSTR t, LPWSTR name, LONG_PTR lp) -> BOOL {
            auto* f = reinterpret_cast<Finder*>(lp);
            *f->out = FindResourceW(h, name, t);
            return FALSE;
        },
        reinterpret_cast<LONG_PTR>(&ctx));
    if (!found) return false;
    HGLOBAL grpMem = LoadResource(mod, found);
    if (!grpMem) return false;
    const auto* grp = reinterpret_cast<const GrpIconDir*>(LockResource(grpMem));
    const DWORD grpSize = SizeofResource(mod, found);
    if (!grp || grpSize < sizeof(GrpIconDir) || grp->count == 0) return false;
    const auto* entries = reinterpret_cast<const GrpIconDirEntry*>(grp + 1);
    if (grpSize < sizeof(GrpIconDir) + grp->count * sizeof(GrpIconDirEntry)) return false;

    std::string out;
    const DWORD headerSize = DWORD(sizeof(GrpIconDir) + grp->count * sizeof(FileIconDirEntry));
    out.resize(headerSize);
    std::memcpy(&out[0], grp, sizeof(GrpIconDir));
    DWORD offset = headerSize;
    for (WORD i = 0; i < grp->count; ++i) {
        HRSRC iconRes = FindResourceW(mod, MAKEINTRESOURCEW(entries[i].id), MAKEINTRESOURCEW(3));
        if (!iconRes) return false;
        HGLOBAL iconMem = LoadResource(mod, iconRes);
        const void* iconData = iconMem ? LockResource(iconMem) : nullptr;
        const DWORD iconSize = SizeofResource(mod, iconRes);
        if (!iconData || iconSize == 0) return false;
        FileIconDirEntry fe = {};
        fe.w = entries[i].w; fe.h = entries[i].h; fe.colors = entries[i].colors; fe.reserved = 0;
        fe.planes = entries[i].planes; fe.bitCount = entries[i].bitCount;
        fe.bytesInRes = iconSize; fe.imageOffset = offset;
        std::memcpy(&out[sizeof(GrpIconDir) + i * sizeof(FileIconDirEntry)], &fe, sizeof(FileIconDirEntry));
        out.append(reinterpret_cast<const char*>(iconData), iconSize);
        offset += iconSize;
    }
    const auto slash = icoPath.find_last_of(L"/\\");
    if (slash != std::wstring::npos) CreateDirectoryW(icoPath.substr(0, slash).c_str(), nullptr);
    const std::wstring tmp = icoPath + L".tmp";
    HANDLE hf = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hf == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    const BOOL ok = WriteFile(hf, out.data(), DWORD(out.size()), &written, nullptr) && written == out.size();
    CloseHandle(hf);
    if (!ok) { DeleteFileW(tmp.c_str()); return false; }
    if (!MoveFileExW(tmp.c_str(), icoPath.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(tmp.c_str());
        return false;
    }
    return true;
}

inline bool writeDirectShortcut(const std::wstring& linkPath, const std::wstring& exePath, const std::wstring& workDir, const std::wstring& iconPath = L"") {
    const std::wstring resolvedIcon = iconPath.empty() ? exePath : iconPath;
    IShellLinkW* link = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, reinterpret_cast<void**>(&link))))
        return false;
    IPersistFile* file = nullptr;
    bool saved = false;
    if (SUCCEEDED(link->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&file)))) {
        if (SUCCEEDED(link->SetPath(exePath.c_str())) &&
            SUCCEEDED(link->SetArguments(L"")) &&
            SUCCEEDED(link->SetWorkingDirectory(workDir.c_str()))) {
            link->SetIconLocation(resolvedIcon.c_str(), 0);
            link->SetDescription(L"MoleculeStudio");
            saved = SUCCEEDED(file->Save(linkPath.c_str(), TRUE));
            if (saved) SHChangeNotify(SHCNE_UPDATEITEM, SHCNF_PATHW, linkPath.c_str(), nullptr);
        }
        file->Release();
    }
    link->Release();
    return saved;
}

inline bool repairLink(
    const std::wstring& linkPath,
    const std::wstring& exePath,
    const std::wstring& workDir,
    const std::wstring& applicationId,
    bool isPackaged,
    const std::wstring& iconPath = L"") {
    IShellLinkW* link = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, reinterpret_cast<void**>(&link))))
        return false;
    IPersistFile* file = nullptr;
    bool needsRewrite = false;
    if (SUCCEEDED(link->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&file)))) {
        if (SUCCEEDED(file->Load(linkPath.c_str(), STGM_READ))) {
            wchar_t target[32768] = {}, arguments[32768] = {}, iconBuf[32768] = {};
            int iconIndex = 0;
            link->GetPath(target, 32768, nullptr, SLGP_RAWPATH);
            link->GetArguments(arguments, 32768);
            link->GetIconLocation(iconBuf, 32768, &iconIndex);
            ShortcutInspect info;
            info.targetPath = target;
            info.arguments = arguments;
            info.iconPath = iconBuf;
            info.iconIndex = iconIndex;
            info.targetExists = !info.targetPath.empty() &&
                GetFileAttributesW(info.targetPath.c_str()) != INVALID_FILE_ATTRIBUTES;
            needsRewrite = shouldRepairShortcut(info, exePath, applicationId, isPackaged, iconPath);
        }
        file->Release();
    }
    link->Release();
    if (!needsRewrite) return false;
    return writeDirectShortcut(linkPath, exePath, workDir, iconPath);
}

inline void repairLegacyLinks() {
    if (GetEnvironmentVariableW(L"MOLECULE_STUDIO_NO_SHORTCUT_REPAIR", nullptr, 0) > 0) return;

    wchar_t self[32768] = {};
    if (!GetModuleFileNameW(nullptr, self, 32768)) return;
    const std::wstring selfExe(self);

    std::wstring exePath;
    std::wstring iconPath;
    std::wstring applicationId;
    const bool isPackaged = apppaths::packaged();
    if (isPackaged) {
        const auto alias = apppaths::localAppDataDir() + L"\\Microsoft\\WindowsApps\\MoleculeStudio.Store.exe";
        if (GetFileAttributesW(alias.c_str()) == INVALID_FILE_ATTRIBUTES) return;
        exePath = alias;
        // App Execution Alias is a 0-byte reparse point with no PE icon resource.
        // Extract our real icon to %LOCALAPPDATA%\MoleculeStudio\app.ico (readable by Explorer across Store updates).
        const auto stableIco = apppaths::dataDir() + L"\\app.ico";
        iconPath = extractSelfIconToFile(stableIco) ? stableIco : selfExe;
        using Query = LONG (WINAPI*)(UINT32*, PWSTR);
        const auto query = reinterpret_cast<Query>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetCurrentApplicationUserModelId")));
        wchar_t id[256] = {};
        UINT32 length = 256;
        if (query && query(&length, id) == ERROR_SUCCESS) applicationId = id;
    } else {
        exePath = selfExe;
        iconPath = selfExe;
    }

    auto slash = exePath.find_last_of(L"/\\");
    if (slash == std::wstring::npos) return;
    const std::wstring workDir = exePath.substr(0, slash);

    PWSTR folder = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_Desktop, 0, nullptr, &folder))) return;
    const std::wstring desktop(folder);
    CoTaskMemFree(folder);

    // 1. Repair broken Store/legacy links or dead targets; keep valid side-by-side links intact.
    bool foundAny = false;
    WIN32_FIND_DATAW item = {};
    HANDLE matches = FindFirstFileW((desktop + L"\\MoleculeStudio*.lnk").c_str(), &item);
    if (matches != INVALID_HANDLE_VALUE) {
        do {
            if (!(item.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                foundAny = true;
                repairLink(desktop + L"\\" + item.cFileName, exePath, workDir, applicationId, isPackaged, iconPath);
            }
        } while (FindNextFileW(matches, &item));
        FindClose(matches);
    }

    // 2. On first install (or first run of a new packaged install), auto-create MoleculeStudio.lnk
    //    pointing directly to the executable so dragging files onto it works immediately.
    const std::wstring markerDir = apppaths::dataDir();
    const std::wstring markerFile = markerDir + L"\\desktop_shortcut_ver.txt";
    bool alreadyProvisioned = (GetFileAttributesW(markerFile.c_str()) != INVALID_FILE_ATTRIBUTES);
    if (!foundAny && !alreadyProvisioned) {
        if (writeDirectShortcut(desktop + L"\\MoleculeStudio.lnk", exePath, workDir, iconPath)) {
            CreateDirectoryW(markerDir.c_str(), nullptr);
            HANDLE f = CreateFileW(markerFile.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (f != INVALID_HANDLE_VALUE) {
                DWORD written = 0;
                const char* tag = "1";
                WriteFile(f, tag, 1, &written, nullptr);
                CloseHandle(f);
            }
        }
    }
}
#endif

} // namespace store_shortcut
