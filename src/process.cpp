#include "process.hpp"
#include <Psapi.h>

#pragma comment(lib, "psapi.lib")

bool Process::Attach(const wchar_t* processName) {
    Detach();

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return false;

    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);

    if (Process32FirstW(snap, &entry)) {
        do {
            if (!_wcsicmp(entry.szExeFile, processName)) {
                pid_ = entry.th32ProcessID;
                break;
            }
        } while (Process32NextW(snap, &entry));
    }
    CloseHandle(snap);
    if (!pid_) return false;

    handle_ = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, FALSE, pid_);
    if (!handle_) return false;

    // База client.dll через список модулей процесса
    HMODULE modules[1024];
    DWORD needed = 0;
    if (EnumProcessModules(handle_, modules, sizeof(modules), &needed)) {
        const DWORD count = needed / sizeof(HMODULE);
        for (DWORD i = 0; i < count; ++i) {
            wchar_t name[MAX_PATH]{};
            if (GetModuleBaseNameW(handle_, modules[i], name, MAX_PATH) &&
                !_wcsicmp(name, L"client.dll")) {
                base_ = reinterpret_cast<std::uintptr_t>(modules[i]);
                break;
            }
        }
    }

    if (!base_) { Detach(); return false; }
    return true;
}

void Process::Detach() {
    if (handle_) { CloseHandle(handle_); handle_ = nullptr; }
    base_ = 0;
    pid_ = 0;
}