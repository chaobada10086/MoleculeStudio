#pragma once
#include "app_paths.hpp"
#include "chem_service.hpp"

namespace databaseworkspace {

inline std::wstring bridgeFile() {
    wchar_t temp[MAX_PATH] = {};
    if (!GetTempPathW(MAX_PATH, temp)) return L"";
    return std::wstring(temp) + L"MoleculeStudio_db_insert_" + std::to_wstring(GetCurrentProcessId()) + L".cdxml";
}

inline std::wstring inputTempFile() {
    wchar_t temp[MAX_PATH] = {};
    if (!GetTempPathW(MAX_PATH, temp)) return L"";
    return std::wstring(temp) + L"MoleculeStudio_db_query_" + std::to_wstring(GetCurrentProcessId()) + L".cdxml";
}

inline std::wstring previewTempFile() {
    wchar_t temp[MAX_PATH] = {};
    if (!GetTempPathW(MAX_PATH, temp)) return L"";
    return std::wstring(temp) + L"MoleculeStudio_db_preview_" + std::to_wstring(GetCurrentProcessId()) + L".png";
}

inline bool launch(HWND owner, const std::wstring& tab, const std::wstring& action, const std::string& cdxmlPayload = "", const std::wstring& previewPngPath = L"") {
    const std::wstring exe = apppaths::assetFile(L"DatabaseWorkspace.exe");
    if (GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES) {
        studio_i18n::messageBox(owner, L"未找到数据库工作区程序（DatabaseWorkspace.exe）。请重新编译或检查安装目录。", L"MoleculeStudio 数据库", MB_OK | MB_ICONERROR);
        return false;
    }
    std::wstring bridge = bridgeFile();
    std::wstring args = L"\"" + exe + L"\" --tab " + tab + L" --lang " + studio_i18n::code(studio_i18n::current()) + L" --action " + action;
    if (!bridge.empty()) {
        args += L" --insert-bridge \"" + bridge + L"\"";
    }
    if (!cdxmlPayload.empty()) {
        std::wstring inFile = inputTempFile();
        if (!inFile.empty()) {
            try {
                chemservice::write(inFile, cdxmlPayload);
                args += L" --input-cdxml \"" + inFile + L"\"";
            } catch (...) {}
        }
    }
    if (!previewPngPath.empty() && GetFileAttributesW(previewPngPath.c_str()) != INVALID_FILE_ATTRIBUTES) {
        args += L" --preview-png \"" + previewPngPath + L"\"";
    }
    STARTUPINFOW startup = {};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process = {};
    if (!CreateProcessW(exe.c_str(), &args[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process)) {
        studio_i18n::messageBox(owner, L"无法启动数据库工作区。", L"MoleculeStudio 数据库", MB_OK | MB_ICONERROR);
        return false;
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
}

inline std::string pollInsertPayload() {
    std::wstring bridge = bridgeFile();
    if (bridge.empty() || GetFileAttributesW(bridge.c_str()) == INVALID_FILE_ATTRIBUTES) return "";
    std::string xml;
    try {
        xml = chemservice::read(bridge, FILE_SHARE_READ | FILE_SHARE_DELETE);
    } catch (...) {
        return "";
    }
    DeleteFileW(bridge.c_str());
    return xml;
}

} // namespace databaseworkspace
