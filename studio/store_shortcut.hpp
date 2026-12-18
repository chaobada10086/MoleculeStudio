#pragma once
#include <shlobj.h>

namespace store_shortcut {

inline bool writeDirectShortcut(const std::wstring& linkPath, const std::wstring& exePath, const std::wstring& workDir) {
    IShellLinkW* link = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, reinterpret_cast<void**>(&link))))
        return false;
    IPersistFile* file = nullptr;
    bool saved = false;
    if (SUCCEEDED(link->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&file)))) {
        if (SUCCEEDED(link->SetPath(exePath.c_str())) &&
            SUCCEEDED(link->SetArguments(L"")) &&
            SUCCEEDED(link->SetWorkingDirectory(workDir.c_str()))) {
            link->SetIconLocation(exePath.c_str(), 0);
            link->SetDescription(L"MoleculeStudio");
            saved = SUCCEEDED(file->Save(linkPath.c_str(), TRUE));
            if (saved) SHChangeNotify(SHCNE_UPDATEITEM, SHCNF_PATHW, linkPath.c_str(), nullptr);
        }
        file->Release();
    }
    link->Release();
    return saved;
}

inline bool repairLink(const std::wstring& linkPath, const std::wstring& exePath, const std::wstring& workDir, const std::wstring& applicationId) {
    IShellLinkW* link = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, reinterpret_cast<void**>(&link))))
        return false;
    IPersistFile* file = nullptr;
    bool needsRewrite = false;
    if (SUCCEEDED(link->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&file)))) {
        if (SUCCEEDED(file->Load(linkPath.c_str(), STGM_READ))) {
            wchar_t target[32768] = {}, arguments[32768] = {}, iconPath[32768] = {};
            int iconIndex = 0;
            link->GetPath(target, 32768, nullptr, SLGP_RAWPATH);
            link->GetArguments(arguments, 32768);
            link->GetIconLocation(iconPath, 32768, &iconIndex);
            std::wstring path(target), args(arguments), icon(iconPath);
            auto slash = path.find_last_of(L"/\\");
            auto leaf = (slash == std::wstring::npos) ? path : path.substr(slash + 1);

            // 1. Start-Menu dragged Store shortcut (IDList-only -> GetPath() is empty -> blocks drag-and-drop!)
            const bool isEmptyIdList = path.empty();
            // 2. Legacy explorer.exe shell:AppsFolder\... shortcut (blocks drag-and-drop!)
            const bool isExplorerApps = (_wcsicmp(leaf.c_str(), L"explorer.exe") == 0) &&
                (!applicationId.empty() && args.find(applicationId) != std::wstring::npos ||
                 args.find(L"MoleculeStudio") != std::wstring::npos);
            // 3. Stale MoleculeStudio exe or stale icon path/arguments after update
            const bool isOwnExe = (_wcsicmp(leaf.c_str(), L"MoleculeStudio.exe") == 0 ||
                                   _wcsicmp(leaf.c_str(), L"MoleculeStudio.Store.exe") == 0);
            const bool staleTargetOrIcon = isOwnExe &&
                (_wcsicmp(path.c_str(), exePath.c_str()) != 0 ||
                 !args.empty() ||
                 _wcsicmp(icon.c_str(), exePath.c_str()) != 0 ||
                 iconIndex != 0);

            if (isEmptyIdList || isExplorerApps || staleTargetOrIcon) {
                needsRewrite = true;
            }
        }
        file->Release();
    }
    link->Release();
    if (!needsRewrite) return false;
    return writeDirectShortcut(linkPath, exePath, workDir);
}

inline void repairLegacyLinks() {
    std::wstring exePath;
    std::wstring applicationId;
    if (apppaths::packaged()) {
        const auto alias = apppaths::localAppDataDir() + L"\\Microsoft\\WindowsApps\\MoleculeStudio.Store.exe";
        if (GetFileAttributesW(alias.c_str()) == INVALID_FILE_ATTRIBUTES) return;
        exePath = alias;
        using Query = LONG (WINAPI*)(UINT32*, PWSTR);
        const auto query = reinterpret_cast<Query>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetCurrentApplicationUserModelId"));
        wchar_t id[256] = {};
        UINT32 length = 256;
        if (query && query(&length, id) == ERROR_SUCCESS) applicationId = id;
    } else {
        wchar_t self[32768] = {};
        if (!GetModuleFileNameW(nullptr, self, 32768)) return;
        exePath = self;
    }

    auto slash = exePath.find_last_of(L"/\\");
    if (slash == std::wstring::npos) return;
    const std::wstring workDir = exePath.substr(0, slash);

    PWSTR folder = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_Desktop, 0, nullptr, &folder))) return;
    const std::wstring desktop(folder);
    CoTaskMemFree(folder);

    // 1. Repair & refresh icons on all existing MoleculeStudio*.lnk desktop shortcuts
    bool foundAny = false;
    WIN32_FIND_DATAW item = {};
    HANDLE matches = FindFirstFileW((desktop + L"\\MoleculeStudio*.lnk").c_str(), &item);
    if (matches != INVALID_HANDLE_VALUE) {
        do {
            if (!(item.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                foundAny = true;
                repairLink(desktop + L"\\" + item.cFileName, exePath, workDir, applicationId);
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
        if (writeDirectShortcut(desktop + L"\\MoleculeStudio.lnk", exePath, workDir)) {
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

} // namespace store_shortcut
