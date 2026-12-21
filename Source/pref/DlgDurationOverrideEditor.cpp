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

//
// Created by whyask37 on 2023-12-24.
//

#include "DlgDurationOverrideEditor.h"
#include "../res/resource.h"
#include <algorithm>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <spdlog/fmt/fmt.h>
#include <windowsx.h>
#include <Audioclient.h>
#include "../utils/w32StringGetter.h"
#include "../utils/WASAPIUtils.h"
#include "../utils/logger.h"
#include "../utils/dpiRaii.h"
#include "../utils/utf8convert.h"

// One device's entries in UserPref::durationOverride and UserPref::outputBackend.
struct DeviceOutputSetting {
    std::wstring deviceId;
    std::optional<int> duration;
    OutputBackend backend = OutputBackend::WASAPI;
};

// Table lines look like "device: 30000", "device: 40000 [wavert]" or "device: [wavert-direct]".
static std::wstring formatSettingLine(const std::wstring &deviceName, const DeviceOutputSetting &setting) {
    auto line = deviceName + L":";
    if (setting.duration) line += fmt::format(L" {}", *setting.duration);
    if (setting.backend != OutputBackend::WASAPI) {
        line += fmt::format(L" [{}]", utf8_to_wstring(outputBackendName(setting.backend)));
    }
    return line;
}

////////////////////

struct OutputLatencyEntry {
    DeviceOutputSetting setting;
    int minimumBufferDuration = 0;
    int defaultBufferDuration = 0;
    std::string durationText;
    std::vector<IMMDevicePtr> deviceList;
    std::vector<std::wstring> deviceIdList;
    std::vector<std::wstring> friendlyNameList;
};

// Shows the controls and the hint that apply to the selected backend.
static void updateBackendControls(HWND hWnd) {
    auto entryPtr = (OutputLatencyEntry *) GetWindowLongPtr(hWnd, GWLP_USERDATA);
    auto backend = (OutputBackend) ComboBox_GetCurSel(GetDlgItem(hWnd, IDC_OUTPUT_BACKEND));
    bool wasapi = backend == OutputBackend::WASAPI;
    EnableWindow(GetDlgItem(hWnd, IDC_EDIT_DURATION), backend != OutputBackend::WaveRTDirect);
    EnableWindow(GetDlgItem(hWnd, IDB_USE_MINIMUM_DURATION), wasapi);
    EnableWindow(GetDlgItem(hWnd, IDB_USE_DEFAULT_DURATION), wasapi);
    if (backend == OutputBackend::WaveRT) {
        SetDlgItemTextW(hWnd, IDC_DEVICE_DURATION, L"WaveRT buffer. 0 for the default, 60000");
    } else if (backend == OutputBackend::WaveRTDirect) {
        SetDlgItemTextW(hWnd, IDC_DEVICE_DURATION, L"Buffer is twice the ASIO buffer");
    } else {
        SetDlgItemTextA(hWnd, IDC_DEVICE_DURATION, entryPtr->durationText.c_str());
    }
}

static LPCWSTR listSeparator = L"----------------";

// Settings are saved by device ID, as two devices can share a name and a name
// can change. Text that matches no connected device is kept as typed.
static std::wstring resolveDeviceKey(const OutputLatencyEntry *entry, HWND hDeviceList) {
    auto text = getWndText(hDeviceList);
    auto curSel = ComboBox_GetCurSel(hDeviceList);
    if (curSel != CB_ERR && (size_t) curSel < entry->deviceIdList.size() &&
        entry->friendlyNameList[curSel] == text) {
        return entry->deviceIdList[curSel];
    }
    for (size_t i = 0; i < entry->deviceIdList.size(); i++) {
        if (entry->deviceIdList[i] == text || entry->friendlyNameList[i] == text) return entry->deviceIdList[i];
    }
    return text;
}

static INT_PTR CALLBACK DlgPromptOutputOverrideEntry(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_INITDIALOG: {
            auto entryPtr = reinterpret_cast<OutputLatencyEntry *>(lParam);
            SetWindowLongPtr(hWnd, GWLP_USERDATA, (LONG_PTR) entryPtr);

            auto hDeviceList = GetDlgItem(hWnd, IDC_DEVICE);

            entryPtr->deviceList.clear();
            entryPtr->deviceIdList.clear();
            entryPtr->friendlyNameList.clear();

            entryPtr->deviceList = getIMMDeviceList();
            for (size_t i = 0; i < entryPtr->deviceList.size(); i++) {
                auto &d = entryPtr->deviceList[i];
                entryPtr->deviceIdList.push_back(getDeviceId(d));
                entryPtr->friendlyNameList.push_back(getDeviceFriendlyName(d));
            }

            for (size_t i = 0; i < entryPtr->deviceList.size(); i++) {
                const auto &deviceFriendlyName = entryPtr->friendlyNameList[i];
                SendMessageW(hDeviceList, CB_ADDSTRING, 0, (LPARAM) deviceFriendlyName.c_str());
            }

            // In OutputBackend order.
            auto hBackend = GetDlgItem(hWnd, IDC_OUTPUT_BACKEND);
            for (auto name: {L"WASAPI exclusive", L"WaveRT (experimental)", L"WaveRT direct (experimental)"}) {
                SendMessageW(hBackend, CB_ADDSTRING, 0, (LPARAM) name);
            }
            ComboBox_SetCurSel(hBackend, (int) entryPtr->setting.backend);

            // A connected device shows by its name.
            const auto &ids = entryPtr->deviceIdList;
            auto known = std::find(ids.begin(), ids.end(), entryPtr->setting.deviceId);
            if (known != ids.end()) {
                ComboBox_SetCurSel(hDeviceList, known - ids.begin());
            } else {
                SetDlgItemTextW(hWnd, IDC_DEVICE, entryPtr->setting.deviceId.c_str());
            }
            SetDlgItemInt(hWnd, IDC_EDIT_DURATION, entryPtr->setting.duration.value_or(0), TRUE);

            SendMessageW(hWnd, WM_COMMAND, MAKEWPARAM(IDC_DEVICE, CBN_EDITUPDATE), (LPARAM) hDeviceList);

            return TRUE;
        }

        case WM_CLOSE:
            EndDialog(hWnd, FALSE);
            return TRUE;

        case WM_COMMAND: {
            WORD id = LOWORD(wParam);
            switch (id) {
                case IDC_DEVICE: {
                    auto hDeviceList = (HWND) lParam;
                    std::wstring selectedDeviceIdentifier;

                    switch (HIWORD(wParam)) {
                        case CBN_SELCHANGE: {
                            auto curSel = ComboBox_GetCurSel(hDeviceList);
                            if (curSel != CB_ERR) {
                                selectedDeviceIdentifier = ComboBox_GetWString(hDeviceList, curSel);
                            } else {
                                selectedDeviceIdentifier = getWndText(hDeviceList);
                            }
                            break;
                        }

                        case CBN_EDITUPDATE:
                        case CBN_EDITCHANGE:
                            selectedDeviceIdentifier = getWndText(hDeviceList);
                            break;

                        default:
                            return FALSE;
                    }

                    auto entryPtr = (OutputLatencyEntry *) GetWindowLongPtr(hWnd, GWLP_USERDATA);
                    auto &deviceList = entryPtr->deviceList;

                    IMMDevicePtr selectedDevice;
                    for (size_t i = 0; i < deviceList.size(); i++) {
                        const auto &deviceId = entryPtr->deviceIdList[i];
                        const auto &friendlyName = entryPtr->friendlyNameList[i];
                        if (deviceId == selectedDeviceIdentifier || friendlyName == selectedDeviceIdentifier) {
                            mainlog->debug(L"Selected device {} ({})", friendlyName, deviceId);
                            SetDlgItemTextW(hWnd, IDC_DEVICE_FRIENDLY_NAME, friendlyName.c_str());
                            selectedDevice = deviceList[i];
                            break;
                        }
                    }

                    std::string durationText;
                    if (selectedDevice) {
                        IAudioClient *pAudioClient = nullptr;
                        auto hr = selectedDevice->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                                                           (void **) &pAudioClient);
                        if (FAILED(hr) || !pAudioClient) {
                            mainlog->error(L" - pAudioClient->Activate failed: 0x{:08X}", (uint32_t) hr);
                            durationText = "no latency information provided";
                        } else {
                            REFERENCE_TIME defaultBufferDuration, minBufferDuration;
                            pAudioClient->GetDevicePeriod(&defaultBufferDuration, &minBufferDuration);
                            pAudioClient->Release();
                            durationText = fmt::format("minimum {}, default {}", minBufferDuration,
                                                       defaultBufferDuration);
                            entryPtr->minimumBufferDuration = minBufferDuration;
                            entryPtr->defaultBufferDuration = defaultBufferDuration;
                        }
                    } else {
                        durationText = "no latency information provided";
                        SetDlgItemTextW(hWnd, IDC_DEVICE_FRIENDLY_NAME, L"(not connected)");
                        entryPtr->minimumBufferDuration = 0;
                        entryPtr->defaultBufferDuration = 0;
                    }

                    entryPtr->durationText = durationText;
                    updateBackendControls(hWnd);
                    return TRUE;
                }

                case IDC_OUTPUT_BACKEND:
                    if (HIWORD(wParam) == CBN_SELCHANGE) updateBackendControls(hWnd);
                    return TRUE;

                case IDB_USE_MINIMUM_DURATION: {
                    auto entryPtr = (OutputLatencyEntry *) GetWindowLongPtr(hWnd, GWLP_USERDATA);
                    SetDlgItemInt(hWnd, IDC_EDIT_DURATION, entryPtr->minimumBufferDuration, TRUE);
                    break;
                }

                case IDB_USE_DEFAULT_DURATION: {
                    auto entryPtr = (OutputLatencyEntry *) GetWindowLongPtr(hWnd, GWLP_USERDATA);
                    auto duration = (int) GetDlgItemInt(hWnd, IDC_EDIT_DURATION, nullptr, TRUE);
                    SetDlgItemInt(hWnd, IDC_EDIT_DURATION, entryPtr->defaultBufferDuration, TRUE);
                    break;
                }

                case IDC_EDIT_DURATION: {
                    auto duration = (int) GetDlgItemInt(hWnd, IDC_EDIT_DURATION, nullptr, TRUE);
                    auto message = fmt::format("= {:.1f}ms", duration / 10000.0f);
                    SetDlgItemTextA(hWnd, IDC_DURATION_IN_MS, message.c_str());
                    return TRUE;
                }

                case IDOK: {
                    auto entryPtr = (OutputLatencyEntry *) GetWindowLongPtr(hWnd, GWLP_USERDATA);

                    auto &setting = entryPtr->setting;
                    setting.deviceId = resolveDeviceKey(entryPtr, GetDlgItem(hWnd, IDC_DEVICE));
                    setting.backend = (OutputBackend) ComboBox_GetCurSel(GetDlgItem(hWnd, IDC_OUTPUT_BACKEND));
                    auto duration = (int) GetDlgItemInt(hWnd, IDC_EDIT_DURATION, nullptr, TRUE);
                    // WASAPI entries always carry a duration, as before. WaveRT uses its
                    // default for 0, and direct mode has none.
                    if (setting.backend == OutputBackend::WASAPI ||
                        (setting.backend == OutputBackend::WaveRT && duration > 0)) {
                        setting.duration = duration;
                    } else {
                        setting.duration = std::nullopt;
                    }
                    entryPtr->deviceList.clear();

                    EndDialog(hWnd, TRUE);
                    return TRUE;
                }

                case IDCANCEL: {
                    auto entryPtr = (OutputLatencyEntry *) GetWindowLongPtr(hWnd, GWLP_USERDATA);
                    entryPtr->deviceList.clear();
                    EndDialog(hWnd, FALSE);
                    return TRUE;
                }

                default:
                    return FALSE;
            }
        }

        default:
            return FALSE;
    }
}


static BOOL PromptOutputOverrideEntry(HINSTANCE hInstance, HWND hWndParent, DeviceOutputSetting *setting) {
    OutputLatencyEntry entry{*setting};
    DpiRAII dpiRaii;
    auto ret = DialogBoxParam(
            hInstance,
            MAKEINTRESOURCE(IDD_OUTPUT_LATENCY_OVERRIDE_ENTRY_EDIT),
            hWndParent,
            DlgPromptOutputOverrideEntry,
            (LPARAM) &entry);

    if (ret) {
        *setting = entry.setting;
    }

    return ret;
}

////////////////////

namespace {
    struct OverrideTable {
        UserPrefPtr pref;
        // Each list item's data indexes this, as the list sorts its items.
        std::vector<DeviceOutputSetting> rows;
        std::map<std::wstring, std::wstring> connectedIdToName;
        std::set<std::wstring> connectedNames;

        std::wstring rowText(const DeviceOutputSetting &row) const {
            auto it = connectedIdToName.find(row.deviceId);
            if (it != connectedIdToName.end()) return formatSettingLine(it->second, row);
            if (connectedNames.count(row.deviceId)) return formatSettingLine(row.deviceId, row);
            return formatSettingLine(L"(not connected) " + row.deviceId, row);
        }

        void addRow(HWND hTable, DeviceOutputSetting row) {
            auto text = rowText(row);
            auto index = SendMessageW(hTable, LB_ADDSTRING, 0, (LPARAM) text.c_str());
            if (index < 0) return;
            SendMessageW(hTable, LB_SETITEMDATA, index, (LPARAM) rows.size());
            rows.push_back(std::move(row));
        }

        DeviceOutputSetting &rowAt(HWND hTable, int index) {
            return rows[(size_t) SendMessageW(hTable, LB_GETITEMDATA, index, 0)];
        }
    };
}

static INT_PTR CALLBACK DlgUserPrefDurationOverrideEditProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_INITDIALOG: {
            auto table = reinterpret_cast<OverrideTable *>(lParam);
            SetWindowLongPtr(hWnd, GWLP_USERDATA, (LONG_PTR) table);

            for (const auto &device: getIMMDeviceList()) {
                auto name = getDeviceFriendlyName(device);
                table->connectedIdToName[getDeviceId(device)] = name;
                table->connectedNames.insert(name);
            }

            const auto &pref = table->pref;
            std::map<std::wstring, DeviceOutputSetting> settings;
            for (const auto &it: pref->durationOverride) {
                settings[it.first].deviceId = it.first;
                settings[it.first].duration = it.second;
            }
            for (const auto &it: pref->outputBackend) {
                settings[it.first].deviceId = it.first;
                settings[it.first].backend = it.second;
            }
            auto hTable = GetDlgItem(hWnd, IDC_OUTPUT_LATENCY_TABLE);
            for (const auto &it: settings) {
                table->addRow(hTable, it.second);
            }

            return TRUE;
        }

        case WM_CLOSE:
            EndDialog(hWnd, FALSE);
            return TRUE;

        case WM_COMMAND: {
            WORD id = LOWORD(wParam);
            auto table = reinterpret_cast<OverrideTable *>(GetWindowLongPtr(hWnd, GWLP_USERDATA));
            auto hTable = GetDlgItem(hWnd, IDC_OUTPUT_LATENCY_TABLE);
            switch (id) {
                case IDCANCEL:
                    EndDialog(hWnd, FALSE);
                    return TRUE;

                case IDOK: {
                    std::map<std::wstring, int> durations;
                    std::map<std::wstring, OutputBackend> backends;
                    auto count = ListBox_GetCount(hTable);
                    for (int i = 0; i < count; i++) {
                        const auto &row = table->rowAt(hTable, i);
                        if (row.duration) durations[row.deviceId] = *row.duration;
                        if (row.backend != OutputBackend::WASAPI) backends[row.deviceId] = row.backend;
                    }

                    table->pref->durationOverride = durations;
                    table->pref->outputBackend = backends;
                    EndDialog(hWnd, TRUE);
                    return TRUE;
                }

                case IDB_ADD: {
                    auto hInstance = (HINSTANCE) GetWindowLongPtr(hWnd, GWLP_HINSTANCE);
                    DeviceOutputSetting row;
                    if (PromptOutputOverrideEntry(hInstance, hWnd, &row)) {
                        table->addRow(hTable, row);
                    }
                    break;
                }

                case IDB_REMOVE: {
                    auto curSel = ListBox_GetCurSel(hTable);
                    if (curSel != LB_ERR) {
                        SendMessageW(hTable, LB_DELETESTRING, curSel, 0);
                    }
                    break;
                }

                case IDC_OUTPUT_LATENCY_TABLE: {
                    if (HIWORD(wParam) == LBN_DBLCLK) {
                        auto curSel = ListBox_GetCurSel(hTable);
                        if (curSel != LB_ERR) {
                            auto hInstance = (HINSTANCE) GetWindowLongPtr(hWnd, GWLP_HINSTANCE);
                            auto row = table->rowAt(hTable, curSel);
                            if (PromptOutputOverrideEntry(hInstance, hWnd, &row)) {
                                SendMessageW(hTable, LB_DELETESTRING, curSel, 0);
                                table->addRow(hTable, row);
                            }
                        }
                    }
                    break;
                }

                default:
                    return FALSE;
            }
        }

        default:
            return FALSE;
    }
}

BOOL DialogDurationOverrideEditor(HINSTANCE hInstance, HWND hWndParent, UserPrefPtr pref) {
    DpiRAII dpiRaii;
    OverrideTable table{pref};
    return DialogBoxParam(hInstance, MAKEINTRESOURCE(IDD_OUTPUT_LATENCY_OVERRIDE_EDIT), hWndParent,
                          DlgUserPrefDurationOverrideEditProc, (LPARAM) &table);
}
