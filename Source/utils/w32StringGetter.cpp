// Copyright (C) 2023 Hyunwoo Park
//
// This file is part of trgkASIO.
//
// trgkASIO is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// trgkASIO is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with trgkASIO.  If not, see <http://www.gnu.org/licenses/>.
//

#include "w32StringGetter.h"
#include <atomic>
#include <vector>

std::wstring getWndText(HWND hWnd) {
    std::vector<wchar_t> v;
    auto len = GetWindowTextLengthW(hWnd) + 1;
    v.resize(len);
    GetWindowTextW(hWnd, v.data(), len);
    return v.data();
}

std::wstring getDlgText(HWND hDlgItem, int id, UINT getLengthMsg, UINT getTextMsg) {
    std::vector<wchar_t> v;
    v.resize(SendMessageW(hDlgItem, getLengthMsg, id, 0) + 1);
    SendMessageW(hDlgItem, getTextMsg, id, (LPARAM) v.data());
    return v.data();
}

static std::atomic<UiLanguage> g_uiLanguage = UiLanguage::Auto;

void setUiLanguage(UiLanguage language) {
    g_uiLanguage = language;
}

// LoadString would follow the thread's language, which the host can change, and
// its fallback for other languages isn't always English.
std::wstring getResourceString(HINSTANCE hInstance, UINT stringID) {
    UiLanguage setting = g_uiLanguage;
    if (setting == UiLanguage::Auto) {
        auto primary = PRIMARYLANGID(GetUserDefaultUILanguage());
        if (primary == LANG_KOREAN) setting = UiLanguage::Korean;
        if (primary == LANG_JAPANESE) setting = UiLanguage::Japanese;
    }
    LANGID language = MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US);
    if (setting == UiLanguage::Korean) language = MAKELANGID(LANG_KOREAN, SUBLANG_KOREAN);
    if (setting == UiLanguage::Japanese) language = MAKELANGID(LANG_JAPANESE, SUBLANG_JAPANESE_JAPAN);

    // Strings are stored in blocks of 16, each a length and its characters.
    auto hResource = FindResourceExW(hInstance, (LPCWSTR) RT_STRING, MAKEINTRESOURCEW(stringID / 16 + 1), language);
    if (!hResource) return {};
    auto str = (const wchar_t *) LockResource(LoadResource(hInstance, hResource));
    if (!str) return {};
    for (UINT i = 0; i < stringID % 16; i++) str += 1 + *str;
    return {str + 1, str + 1 + *str};
}
