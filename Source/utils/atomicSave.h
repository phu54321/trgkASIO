// Copyright (C) 2026 Hyunwoo Park
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <Windows.h>
#include <algorithm>
#include <atomic>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>

// Write to a new sibling file. Only commit() replaces the destination.
// On failure discard the object and start a new save.
class AtomicSave {
public:
    explicit AtomicSave(const std::filesystem::path &path)
            : _destination(std::filesystem::absolute(path)) {
        static std::atomic<unsigned long> sequence{0};
        do {
            _temp = _destination;
            _temp += L"." + std::to_wstring(GetCurrentProcessId()) + L"." +
                     std::to_wstring(sequence++) + L".tmp";
            _file = CreateFileW(_temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
            if (_file != INVALID_HANDLE_VALUE) return;
            auto error = GetLastError();
            if (error != ERROR_FILE_EXISTS) throw std::system_error(error, std::system_category(), "CreateFileW");
        } while (true);
    }

    AtomicSave(const AtomicSave &) = delete;
    AtomicSave &operator=(const AtomicSave &) = delete;

    ~AtomicSave() {
        if (_file != INVALID_HANDLE_VALUE) CloseHandle(_file);
        if (!_temp.empty()) DeleteFileW(_temp.c_str());
    }

    void write(std::string_view bytes) {
        while (!bytes.empty()) {
            DWORD written = 0;
            DWORD size = static_cast<DWORD>((std::min)(bytes.size(), size_t{MAXDWORD}));
            if (!WriteFile(_file, bytes.data(), size, &written, nullptr))
                throw std::system_error(GetLastError(), std::system_category(), "WriteFile");
            if (!written) throw std::system_error(ERROR_WRITE_FAULT, std::system_category(), "WriteFile");
            bytes.remove_prefix(written);
        }
    }

    void commit() {
        if (!FlushFileBuffers(_file))
            throw std::system_error(GetLastError(), std::system_category(), "FlushFileBuffers");
        if (!CloseHandle(_file))
            throw std::system_error(GetLastError(), std::system_category(), "CloseHandle");
        _file = INVALID_HANDLE_VALUE;
        if (!MoveFileExW(_temp.c_str(), _destination.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::system_error(GetLastError(), std::system_category(), "MoveFileExW");
        _temp.clear();
    }

private:
    std::filesystem::path _destination;
    std::filesystem::path _temp;
    HANDLE _file = INVALID_HANDLE_VALUE;
};
