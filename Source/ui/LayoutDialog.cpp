// Copyright (C) 2026 Hyunwoo Park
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


#include "LayoutDialog.h"
#include "VisualStyles.h"
#include "../utils/dpiRaii.h"
#include "../utils/w32StringGetter.h"
#include "../res/resource.h"
#include <algorithm>
#include <uxtheme.h>

#ifndef WM_DPICHANGED_BEFOREPARENT
#define WM_DPICHANGED_BEFOREPARENT 0x02E2
#define WM_DPICHANGED_AFTERPARENT 0x02E3
#endif

static constexpr int kMargin = 12;

static void centerWindow(HWND hWnd, HWND hWndOver) {
    MONITORINFO monitor = {sizeof(monitor)};
    GetMonitorInfo(MonitorFromWindow(hWnd, MONITOR_DEFAULTTONEAREST), &monitor);
    const auto &work = monitor.rcWork;

    RECT rect, over = work;
    GetWindowRect(hWnd, &rect);
    if (hWndOver && IsWindowVisible(hWndOver)) GetWindowRect(hWndOver, &over);

    LONG width = rect.right - rect.left, height = rect.bottom - rect.top;
    auto x = std::clamp((over.left + over.right - width) / 2, work.left, std::max(work.left, work.right - width));
    auto y = std::clamp((over.top + over.bottom - height) / 2, work.top, std::max(work.top, work.bottom - height));
    SetWindowPos(hWnd, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

bool LayoutDialog::runModal(HWND hWndParent) {
    DpiRAII dpiRaii;
    VisualStylesRAII visualStyles(_hInstance);
    _mode = Mode::Modal;
    return DialogBoxParam(_hInstance, MAKEINTRESOURCE(IDD_LAYOUT_DIALOG), hWndParent, dialogProc,
                          (LPARAM) this) == TRUE;
}

HWND LayoutDialog::createPage(HWND hWndParent) {
    _mode = Mode::Page;
    return create(IDD_LAYOUT_PAGE, hWndParent);
}

HWND LayoutDialog::createModeless(std::unique_ptr<LayoutDialog> dialog, HWND hWndParent) {
    dialog->_mode = Mode::Modeless;
    auto hWnd = dialog->create(IDD_LAYOUT_DIALOG, hWndParent);
    if (hWnd) {
        dialog.release();
        ShowWindow(hWnd, SW_SHOW);
    }
    return hWnd;
}

HWND LayoutDialog::create(int templateId, HWND hWndParent) {
    DpiRAII dpiRaii;
    VisualStylesRAII visualStyles(_hInstance);
    return CreateDialogParam(_hInstance, MAKEINTRESOURCE(templateId), hWndParent, dialogProc, (LPARAM) this);
}

void LayoutDialog::close(bool result) {
    if (_mode == Mode::Modal) EndDialog(_hWnd, result ? TRUE : FALSE);
    else DestroyWindow(_hWnd);
}

void LayoutDialog::resizeClient(int width, int height) {
    RECT window, client;
    GetWindowRect(_hWnd, &window);
    GetClientRect(_hWnd, &client);
    SetWindowPos(_hWnd, nullptr, 0, 0,
                 (window.right - window.left) - client.right + width,
                 (window.bottom - window.top) - client.bottom + height,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

std::wstring LayoutDialog::str(UINT stringID) const {
    return getResourceString(_hInstance, stringID);
}

void LayoutDialog::showError(const std::wstring &message) {
    MessageBoxW(_hWnd, message.c_str(), L"trgkASIO", MB_OK | MB_ICONWARNING);
}

INT_PTR CALLBACK LayoutDialog::dialogProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (uMsg == WM_INITDIALOG) {
        auto self = reinterpret_cast<LayoutDialog *>(lParam);
        SetWindowLongPtr(hWnd, GWLP_USERDATA, (LONG_PTR) self);
        self->_hWnd = hWnd;
        self->_layout = std::make_unique<DialogLayout>(hWnd, kMargin);
        self->build();
        self->arrange();
        if (self->_mode == Mode::Page) {
            EnableThemeDialogTexture(hWnd, ETDT_ENABLETAB);
        } else {
            centerWindow(hWnd, GetParent(hWnd));
            SetFocus(GetNextDlgTabItem(hWnd, nullptr, FALSE));
        }
        return FALSE;
    }

    auto self = reinterpret_cast<LayoutDialog *>(GetWindowLongPtr(hWnd, GWLP_USERDATA));
    if (!self) return FALSE;

    switch (uMsg) {
        case WM_COMMAND:
            self->onCommand(LOWORD(wParam), HIWORD(wParam));
            return TRUE;

        case WM_NOTIFY:
            self->onNotify(*reinterpret_cast<const NMHDR *>(lParam));
            return FALSE;

        case WM_CLOSE:
            self->close(false);
            return TRUE;

        // Returning TRUE keeps the dialog manager from scaling the controls too.
        case WM_DPICHANGED: {
            self->onDpiChanged(LOWORD(wParam));
            auto rect = reinterpret_cast<const RECT *>(lParam);
            SetWindowPos(hWnd, nullptr, rect->left, rect->top, rect->right - rect->left, rect->bottom - rect->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            self->arrange();
            return TRUE;
        }

        case WM_DPICHANGED_BEFOREPARENT:
        case WM_DPICHANGED_AFTERPARENT:
            return TRUE;

        case WM_DESTROY:
            self->onDestroy();
            return TRUE;

        case WM_NCDESTROY:
            SetWindowLongPtr(hWnd, GWLP_USERDATA, 0);
            if (self->_mode == Mode::Modeless) delete self;
            return TRUE;

        default:
            return FALSE;
    }
}
