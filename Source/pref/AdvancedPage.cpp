// Copyright (C) 2026 Hyunwoo Park
//
// This file is part of trgkASIO.
//
// trgkASIO is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 2 of the License, or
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


#include "AdvancedPage.h"
#include "../utils/logger.h"
#include <shellapi.h>
#include <spdlog/fmt/fmt.h>
#include <spdlog/fmt/xchar.h>
#include <windowsx.h>

// Not translated, as the settings file and the log use these names.
static const struct {
    spdlog::level::level_enum level;
    const wchar_t *name;
} kLogLevels[] = {
        {spdlog::level::err,   L"error"},
        {spdlog::level::warn,  L"warning"},
        {spdlog::level::info,  L"info"},
        {spdlog::level::debug, L"debug (verbose)"},
        {spdlog::level::trace, L"trace (very verbose)"},
};

void AdvancedPage::build() {
    const auto root = DialogLayout::kRoot;
    const auto &pref = _state.saved;
    DialogLayout::Options close, section, number;
    close.gap = 4;
    section.gap = 14;
    number.width = 48;

    /// Language
    layout().label(root, str(IDS_LANGUAGE), {});
    auto hLanguage = layout().combo(root, IDC_LANGUAGE, close);
    // In UiLanguage order. Each language is named in itself.
    for (const auto &name: {str(IDS_LANGUAGE_AUTO), std::wstring(L"\uD55C\uAD6D\uC5B4"), std::wstring(L"English")}) {
        SendMessageW(hLanguage, CB_ADDSTRING, 0, (LPARAM) name.c_str());
    }
    ComboBox_SetCurSel(hLanguage, (int) pref.language);
    layout().note(root, str(IDS_LANGUAGE_NOTE), close);

    /// Channel count
    layout().label(root, str(IDS_CHANNEL_COUNT), section);
    auto channelRow = layout().row(root, close);
    auto hChannels = layout().field(channelRow, IDC_CHANNEL_COUNT, WC_EDITW, ES_NUMBER | ES_AUTOHSCROLL, number);
    layout().label(channelRow, str(IDS_CHANNEL_COUNT_HINT), {});
    layout().note(root, str(IDS_CHANNEL_COUNT_NOTE), close);
    Edit_LimitText(hChannels, 2);
    SetDlgItemInt(hWnd(), IDC_CHANNEL_COUNT, pref.channelCount, FALSE);

    /// Log level
    layout().label(root, str(IDS_LOG_LEVEL), section);
    auto hLogLevel = layout().combo(root, IDC_LOGLEVEL, close);
    layout().note(root, str(IDS_LOG_LEVEL_NOTE), close);
    for (const auto &entry: kLogLevels) {
        auto index = SendMessageW(hLogLevel, CB_ADDSTRING, 0, (LPARAM) entry.name);
        if (entry.level == pref.logLevel) ComboBox_SetCurSel(hLogLevel, (int) index);
    }

    /// Old logs
    layout().label(root, str(IDS_OLD_LOG_COUNT), section);
    auto oldLogRow = layout().row(root, close);
    auto hOldLogs = layout().field(oldLogRow, IDC_OLD_LOG_COUNT, WC_EDITW, ES_NUMBER | ES_AUTOHSCROLL, number);
    layout().button(oldLogRow, IDB_OPEN_LOG_FOLDER, str(IDS_OPEN_LOG_FOLDER), {});
    layout().note(root, str(IDS_OLD_LOG_COUNT_NOTE), close);
    Edit_LimitText(hOldLogs, 2);
    SetDlgItemInt(hWnd(), IDC_OLD_LOG_COUNT, pref.oldLogCount, FALSE);
}

void AdvancedPage::onCommand(int id, int code) {
    if (id != IDB_OPEN_LOG_FOLDER || code != BN_CLICKED) return;
    auto folder = logFilePath().parent_path();
    auto result = (INT_PTR) ShellExecuteW(hWnd(), nullptr, folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    if (result <= 32) mainlog->error("Cannot open the log folder (error {})", result);
}

std::wstring AdvancedPage::apply(UserPref *pref, HWND *hInvalid) {
    pref->language = (UiLanguage) ComboBox_GetCurSel(item(IDC_LANGUAGE));

    BOOL success;
    auto channelCount = (int) GetDlgItemInt(hWnd(), IDC_CHANNEL_COUNT, &success, FALSE);
    if (!success || !isValidChannelCount(channelCount)) {
        *hInvalid = item(IDC_CHANNEL_COUNT);
        return fmt::format(fmt::runtime(str(IDS_ERROR_CHANNEL_COUNT)), kMinChannelCount, kMaxChannelCount);
    }
    pref->channelCount = channelCount;

    auto logLevel = ComboBox_GetCurSel(item(IDC_LOGLEVEL));
    if (logLevel != CB_ERR) pref->logLevel = kLogLevels[logLevel].level;

    auto oldLogCount = (int) GetDlgItemInt(hWnd(), IDC_OLD_LOG_COUNT, &success, FALSE);
    if (!success || !isValidOldLogCount(oldLogCount)) {
        *hInvalid = item(IDC_OLD_LOG_COUNT);
        return fmt::format(fmt::runtime(str(IDS_ERROR_OLD_LOG_COUNT)), 0, kMaxOldLogCount);
    }
    pref->oldLogCount = oldLogCount;

    return {};
}
