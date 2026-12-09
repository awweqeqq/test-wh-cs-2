#pragma once
#include <Windows.h>
#include <TlHelp32.h>
#include <string>
#include <cstdint>

// Обёртка над внешним процессом (только чтение памяти).
class Process {
public:
    ~Process() { Detach(); }

    bool Attach(const wchar_t* processName);
    void Detach();

    // Безопасное чтение памяти. Возвращает T{} при ошибке/невалидном адресе.
    template <typename T>
    T Read(std::uintptr_t address) const {
        T buffer{};
        if (!handle_ || !address) return buffer;
        SIZE_T read = 0;
        ReadProcessMemory(handle_, reinterpret_cast<LPCVOID>(address), &buffer, sizeof(T), &read);
        return buffer;
    }

    bool Valid() const { return handle_ != nullptr && base_ != 0; }
    std::uintptr_t Base() const { return base_; }

private:
    HANDLE handle_ = nullptr;
    std::uintptr_t base_ = 0;
    DWORD pid_ = 0;
};