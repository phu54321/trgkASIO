// Copyright (C) 2023 Hyunwoo Park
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

#include <thread>

#include "UserPref.h"

#include "../utils/AppException.h"
#include "../utils/dpiRaii.h"
#include "../utils/homeDirFilePath.h"
#include "../utils/logger.h"
#include "../utils/utf8convert.h"
#include "../utils/w32StringGetter.h"

#include "DlgOutputDevice.h"
#include "DlgBackendOverrideEditor.h"

#include "../res/resource.h"
#include "../MessageWindow/MessageWindow.h"
#include "../utils/WASAPIUtils.h"

#include <windowsx.h>
#include <CommCtrl.h>

static std::vector<std::pair<spdlog::level::level_enum, LPCTSTR >> g_errorLevels = {
        {spdlog::level::err,   TEXT("error")},
        {spdlog::level::warn,  TEXT("warning")},
        {spdlog::level::info,  TEXT("info")},
        {spdlog::level::debug, TEXT("debug (VERBOSE)")},
        {spdlog::level::trace, TEXT("trace (VERY VERBOSE)")},
};


INT_PTR CALLBACK DlgUserPrefEditWndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    auto hInstance = (HINSTANCE) GetWindowLongPtr(hWnd, GWLP_HINSTANCE);

    switch (uMsg) {
        case WM_INITDIALOG: {
            const auto &pref = *reinterpret_cast<const UserPrefPtr *>(lParam);
            // Convert to raw pointer to be stored on GWLP_USERDATA
            auto prefPtr = new UserPrefPtr(pref);
            SetWindowLongPtr(hWnd, GWLP_USERDATA, (LONG_PTR) prefPtr);

            SetDlgItemInt(hWnd, IDC_CHANNEL_COUNT, pref->channelCount, FALSE);
            auto hLogLevel = GetDlgItem(hWnd, IDC_LOGLEVEL);
            for (int i = 0; i < g_errorLevels.size(); i++) {
                const auto &p = g_errorLevels[i];
                ComboBox_AddString(hLogLevel, p.second);
                if (pref->logLevel == p.first) {
                    ComboBox_SetCurSel(hLogLevel, i);
                }
            }

            /// Additional audio inputs
            SetDlgItemInt(hWnd, IDC_CLAP_GAIN, (int) round(pref->clapGain * 100), FALSE);

            auto hLoopbackInputDeviceList = GetDlgItem(hWnd, IDC_LOOPBACK_INPUT_DEVICE);
            for (auto &pDevice: getIMMDeviceList()) {
                auto friendlyName = getDeviceFriendlyName(pDevice);
                SendMessageW(hLoopbackInputDeviceList, CB_ADDSTRING, 0, (LPARAM) friendlyName.c_str());
            }
            if (pref->loopbackInputDevice.empty()) {
                auto hLoopbackInputToggle = GetDlgItem(hWnd, IDC_LOOPBACK_INPUT_TOGGLE);
                Button_SetCheck(hLoopbackInputToggle, BST_UNCHECKED);
                auto hRedirectAudio = GetDlgItem(hWnd, IDC_REDIRECT_AUDIO);
                EnableWindow(hRedirectAudio, FALSE);
                ComboBox_SetCurSel(hLoopbackInputDeviceList, 0);
            } else {
                auto hLoopbackInputToggle = GetDlgItem(hWnd, IDC_LOOPBACK_INPUT_TOGGLE);
                Button_SetCheck(hLoopbackInputToggle, BST_CHECKED);
                auto hRedirectAudio = GetDlgItem(hWnd, IDC_REDIRECT_AUDIO);
                EnableWindow(hRedirectAudio, TRUE);
                Button_SetCheck(hRedirectAudio, pref->autoChangeOutputToLoopback ? BST_CHECKED : BST_UNCHECKED);
                selectComboText(hLoopbackInputDeviceList, pref->loopbackInputDevice);
                EnableWindow(hLoopbackInputDeviceList, TRUE);
            }

            /// Audio outputs
            auto hOutputDeviceList = GetDlgItem(hWnd, IDC_OUTPUT_DEVICE_LIST);
            for (const auto &s: pref->deviceIdList) {
                SendMessageW(hOutputDeviceList, LB_ADDSTRING, 0, (LPARAM) s.c_str());
            }

            /// Reset hotkey
            SendDlgItemMessage(hWnd, IDC_RESET_HOTKEY, HKM_SETHOTKEY, hotkeyToControlValue(pref->resetHotkey), 0);
            CheckDlgButton(hWnd, IDC_RESET_HOTKEY_WIN,
                           (pref->resetHotkey.modifiers & MOD_WIN) ? BST_CHECKED : BST_UNCHECKED);
            return TRUE;
        }

        case WM_CLOSE: {
            DestroyWindow(hWnd);
            return TRUE;
        }

        case WM_DESTROY: {
            auto prefPtr = reinterpret_cast<UserPrefPtr *>(GetWindowLongPtr(hWnd, GWLP_USERDATA));
            delete prefPtr;
            SetWindowLongPtr(hWnd, GWLP_USERDATA, 0);

            auto parentWindow = (HWND) GetWindowLongPtr(hWnd, GWLP_HWNDPARENT);
            if (parentWindow) {
                SendMessage(parentWindow, WM_USER_REMOVEDLG, 0, (LPARAM) hWnd);
            }
            return TRUE;
        }

        case WM_COMMAND: {
            WORD id = LOWORD(wParam);
            switch (id) {
                case IDOK: {
                    bool ok = false;
                    std::wstring errorMessage = TEXT("Error parsing preference");
                    auto pref = *reinterpret_cast<UserPrefPtr *>(GetWindowLongPtr(hWnd, GWLP_USERDATA));
                    do {
                        BOOL success;
                        auto channelCount = GetDlgItemInt(hWnd, IDC_CHANNEL_COUNT, &success, FALSE);
                        if (!success || !isValidChannelCount((int) channelCount)) {
                            errorMessage = fmt::format(L"Channel count must be between {} and {}.",
                                                       kMinChannelCount, kMaxChannelCount);
                            break;
                        }
                        pref->channelCount = (int) channelCount;

                        auto hLogLevel = GetDlgItem(hWnd, IDC_LOGLEVEL);
                        auto errorLevelSel = ComboBox_GetCurSel(hLogLevel);
                        if (errorLevelSel != CB_ERR) {
                            pref->logLevel = g_errorLevels[errorLevelSel].first;
                        }

                        ///
                        // An empty box reads as 0.
                        pref->clapGain = GetDlgItemInt(hWnd, IDC_CLAP_GAIN, nullptr, FALSE) / 100.0;

                        if (IsDlgButtonChecked(hWnd, IDC_LOOPBACK_INPUT_TOGGLE) == BST_CHECKED) {
                            auto hLoopbackInputDeviceList = GetDlgItem(hWnd, IDC_LOOPBACK_INPUT_DEVICE);
                            pref->loopbackInputDevice = getWndText(hLoopbackInputDeviceList);
                            if (pref->loopbackInputDevice.empty()) {
                                errorMessage = TEXT("Select a loopback input device.");
                                break;
                            }
                            pref->autoChangeOutputToLoopback = (IsDlgButtonChecked(hWnd, IDC_REDIRECT_AUDIO) == BST_CHECKED);
                        } else {
                            pref->loopbackInputDevice = L"";
                            pref->autoChangeOutputToLoopback = false;
                        }

                        ///

                        pref->deviceIdList.clear();
                        auto hOutputDeviceList = GetDlgItem(hWnd, IDC_OUTPUT_DEVICE_LIST);
                        int lbCount = SendMessage(hOutputDeviceList, LB_GETCOUNT, 0, 0);
                        if (lbCount <= 0) {
                            errorMessage = TEXT("Add at least one output device.");
                            break;
                        }
                        for (int i = 0; i < lbCount; i++) {
                            pref->deviceIdList.push_back(ListBox_GetWString(hOutputDeviceList, i));
                        }

                        auto hotkeyValue = (WORD) SendDlgItemMessage(hWnd, IDC_RESET_HOTKEY, HKM_GETHOTKEY, 0, 0);
                        pref->resetHotkey = hotkeyFromControlValue(hotkeyValue);
                        if (!pref->resetHotkey.empty() &&
                            IsDlgButtonChecked(hWnd, IDC_RESET_HOTKEY_WIN) == BST_CHECKED) {
                            pref->resetHotkey.modifiers |= MOD_WIN;
                        }

                        ok = true;
                    } while (false);

                    if (ok) {
                        saveUserPref(pref);
                        auto parentWindow = (HWND) GetWindowLongPtr(hWnd, GWLP_HWNDPARENT);
                        if (parentWindow) {
                            SendMessage(parentWindow, WM_USER_PREF_SAVED, 0, 0);
                        }
                        DestroyWindow(hWnd);
                    } else {
                        MessageBox(hWnd, errorMessage.c_str(), TEXT("ERROR"), MB_OK);
                    }

                    break;
                }

                case IDCANCEL:
                    DestroyWindow(hWnd);
                    break;

                case IDC_CLAP_GAIN: {
                    if (HIWORD(wParam) == EN_CHANGE) {
                        BOOL valid;
                        auto percent = GetDlgItemInt(hWnd, IDC_CLAP_GAIN, &valid, FALSE);
                        // A number too large to parse is not valid either.
                        bool tooLarge = !valid && GetWindowTextLength(GetDlgItem(hWnd, IDC_CLAP_GAIN)) > 0;
                        if (percent > 100 || tooLarge) {
                            SetDlgItemInt(hWnd, IDC_CLAP_GAIN, 100, FALSE);
                            SendDlgItemMessage(hWnd, IDC_CLAP_GAIN, EM_SETSEL, 3, 3);
                        }
                    }
                    break;
                }

                case IDC_RESET_HOTKEY: {
                    // Show Backspace and Delete as "None" right away.
                    if (HIWORD(wParam) == EN_CHANGE) {
                        auto value = (WORD) SendDlgItemMessage(hWnd, IDC_RESET_HOTKEY, HKM_GETHOTKEY, 0, 0);
                        if (value != 0 && hotkeyFromControlValue(value).empty()) {
                            SendDlgItemMessage(hWnd, IDC_RESET_HOTKEY, HKM_SETHOTKEY, 0, 0);
                        }
                    }
                    break;
                }

                case IDC_LOOPBACK_INPUT_TOGGLE: {
                    if (HIWORD(wParam) == BN_CLICKED) {
                        auto hLoopbackInputToggle = GetDlgItem(hWnd, IDC_LOOPBACK_INPUT_TOGGLE);
                        auto hRedirectAudio = GetDlgItem(hWnd, IDC_REDIRECT_AUDIO);
                        auto hLoopbackInputDeviceList = GetDlgItem(hWnd, IDC_LOOPBACK_INPUT_DEVICE);
                        auto newCheck = Button_GetCheck(hLoopbackInputToggle);
                        if (newCheck) {
                            EnableWindow(hRedirectAudio, TRUE);
                            EnableWindow(hLoopbackInputDeviceList, TRUE);
                        } else {
                            EnableWindow(hRedirectAudio, FALSE);
                            EnableWindow(hLoopbackInputDeviceList, FALSE);
                        }
                    }
                    break;
                }


                case IDB_OUTPUT_DEVICE_ADD: {
                    std::wstring deviceName;
                    if (PromptDeviceName(hInstance, hWnd, &deviceName)) {
                        auto hOutputDeviceList = GetDlgItem(hWnd, IDC_OUTPUT_DEVICE_LIST);
                        SendMessageW(hOutputDeviceList, LB_ADDSTRING, 0, (LPARAM) deviceName.c_str());
                    }
                    break;
                }

                case IDB_OUTPUT_DEVICE_REMOVE: {
                    auto hOutputDeviceList = GetDlgItem(hWnd, IDC_OUTPUT_DEVICE_LIST);
                    auto curSel = ListBox_GetCurSel(hOutputDeviceList);
                    if (curSel != LB_ERR) {
                        SendMessageW(hOutputDeviceList, LB_DELETESTRING, curSel, 0);
                    }
                    break;
                }

                case IDB_OUTPUT_DEVICE_MOVE_UP: {
                    auto hOutputDeviceList = GetDlgItem(hWnd, IDC_OUTPUT_DEVICE_LIST);
                    auto curSel = ListBox_GetCurSel(hOutputDeviceList);
                    if (curSel != LB_ERR && curSel != 0) {
                        auto content = ListBox_GetWString(hOutputDeviceList, curSel);
                        SendMessageW(hOutputDeviceList, LB_DELETESTRING, curSel, 0);
                        SendMessageW(hOutputDeviceList, LB_INSERTSTRING, curSel - 1, (LPARAM) content.c_str());
                        ListBox_SetCurSel(hOutputDeviceList, curSel - 1);
                    }
                    break;
                }

                case IDB_OUTPUT_DEVICE_MOVE_DOWN: {
                    auto hOutputDeviceList = GetDlgItem(hWnd, IDC_OUTPUT_DEVICE_LIST);
                    auto curSel = ListBox_GetCurSel(hOutputDeviceList);
                    auto listLen = ListBox_GetCount(hOutputDeviceList);
                    if (curSel != LB_ERR && curSel != listLen - 1) {
                        auto content = ListBox_GetWString(hOutputDeviceList, curSel);
                        SendMessageW(hOutputDeviceList, LB_DELETESTRING, curSel, 0);
                        SendMessageW(hOutputDeviceList, LB_INSERTSTRING, curSel + 1, (LPARAM) content.c_str());
                        ListBox_SetCurSel(hOutputDeviceList, curSel + 1);
                    }
                    break;
                }

                case IDC_OUTPUT_DEVICE_LIST: {
                    auto hOutputDeviceList = GetDlgItem(hWnd, IDC_OUTPUT_DEVICE_LIST);
                    switch (HIWORD(wParam)) {
                        case LBN_DBLCLK: {
                            auto curSel = ListBox_GetCurSel(hOutputDeviceList);
                            if (curSel != LB_ERR) {
                                auto deviceName = ListBox_GetWString(hOutputDeviceList, curSel);
                                if (PromptDeviceName(hInstance, hWnd, &deviceName)) {
                                    SendMessageW(hOutputDeviceList, LB_DELETESTRING, curSel, 0);
                                    SendMessageW(hOutputDeviceList, LB_INSERTSTRING, curSel,
                                                 (LPARAM) deviceName.c_str());
                                }
                            }
                        }
                    }
                    break;
                }

                case IDB_BACKEND_OVERRIDE: {
                    auto prefPtr = reinterpret_cast<UserPrefPtr *>(GetWindowLongPtr(hWnd, GWLP_USERDATA));
                    DialogBackendOverrideEditor(hInstance, hWnd, *prefPtr);
                }
            }
            return TRUE;
        }

        default:
            return FALSE;
    }
}


HWND createUserPrefEditDialog(HINSTANCE hInstance, HWND hwndParent = nullptr) {
    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_HOTKEY_CLASS};
    InitCommonControlsEx(&icc);

    DpiRAII dpiRaii;

    UserPrefPtr pref;
    try {
        pref = loadUserPref();
    } catch (AppException &e) {
        auto message = fmt::format(L"Cannot read {}: {}.\n\nFix or delete the file, then try again.",
                                   homeDirFilePath(TEXT("trgkASIO.json")), utf8_to_wstring(e.what()));
        MessageBox(hwndParent, message.c_str(), TEXT("trgkASIO"), MB_OK | MB_ICONERROR);
        return nullptr;
    }

    return CreateDialogParam(hInstance, MAKEINTRESOURCE(IDD_USERPREF_EDIT), hwndParent, DlgUserPrefEditWndProc,
                             (LPARAM) &pref);
}

#ifdef TRGKASIO_PREFGUI_MAIN

#include <objbase.h>

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance,
                   PSTR lpCmdLine, int nCmdShow) {
    CoInitialize(nullptr);
    initMainLog();

    auto hDlg = createUserPrefEditDialog(hInstance, nullptr);
    if (!hDlg) return 1;

    MSG msg;
    BOOL bret;
    while ((bret = GetMessage(&msg, nullptr, 0, 0)) != 0) {
        if (bret == -1) {
            mainlog->error("GetMessage returned 0x{:08X}", bret);
            break;
        }
        if (!IsDialogMessage(hDlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        if (hDlg && !IsWindow(hDlg)) {
            PostQuitMessage(0);
            hDlg = nullptr;
        }
    }

    return 0;
}

#endif
