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


#include "DevicePickerDialog.h"
#include "../res/resource.h"
#include "../utils/LayoutDialog.h"
#include <windowsx.h>

namespace {
    class DevicePickerDialog : public LayoutDialog {
    public:
        DevicePickerDialog(HINSTANCE hInstance, const DeviceList &devices, std::wstring *value, bool *muted)
                : LayoutDialog(hInstance), _devices(devices), _value(value), _muted(muted) {}

    protected:
        void build() override {
            SetWindowTextW(hWnd(), str(IDS_DEVICE_TITLE).c_str());

            const auto root = DialogLayout::kRoot;
            DialogLayout::Options close, section;
            close.gap = 4;
            section.gap = 16;

            layout().label(root, str(IDS_DEVICE), {});
            _values = _devices.fillCombo(layout().combo(root, IDC_DEVICE, close), *_value, true);
            layout().checkbox(root, IDC_MUTE_ON_START, str(IDS_MUTE_ON_START), {});
            CheckDlgButton(hWnd(), IDC_MUTE_ON_START, *_muted ? BST_CHECKED : BST_UNCHECKED);

            section.alignRight = true;
            auto buttons = layout().row(root, section);
            layout().button(buttons, IDOK, str(IDS_OK), {}, true);
            layout().button(buttons, IDCANCEL, str(IDS_CANCEL), {});
        }

        void arrange() override {
            auto width = layout().scale(400);
            resizeClient(width, layout().arrange(width));
        }

        void onCommand(int id, int code) override {
            if (id == IDCANCEL) close(false);
            if (id == IDOK) {
                auto value = selectedValue(item(IDC_DEVICE), _values);
                if (value.empty()) {
                    showError(str(IDS_ERROR_SELECT_DEVICE));
                    return;
                }
                *_value = value;
                *_muted = IsDlgButtonChecked(hWnd(), IDC_MUTE_ON_START) == BST_CHECKED;
                close(true);
            }
        }

    private:
        const DeviceList &_devices;
        std::wstring *_value;
        bool *_muted;
        std::vector<std::wstring> _values;
    };
}

bool pickDevice(HINSTANCE hInstance, HWND hWndParent, const DeviceList &devices, std::wstring *value, bool *muted) {
    return DevicePickerDialog(hInstance, devices, value, muted).runModal(hWndParent);
}
