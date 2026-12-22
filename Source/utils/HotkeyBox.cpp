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


#include "HotkeyBox.h"
#include <CommCtrl.h>
#include <imm.h>
#include <memory>

namespace {
    struct HotkeyBox {
        Hotkey *hotkey;
        std::wstring noneText;
    };

    UINT heldModifiers() {
        auto held = [](int vk) { return GetKeyState(vk) < 0; };
        UINT modifiers = 0;
        if (held(VK_CONTROL)) modifiers |= MOD_CONTROL;
        if (held(VK_MENU)) modifiers |= MOD_ALT;
        if (held(VK_SHIFT)) modifiers |= MOD_SHIFT;
        if (held(VK_LWIN) || held(VK_RWIN)) modifiers |= MOD_WIN;
        return modifiers;
    }

    // Keys that can't be the main key of a hotkey.
    bool isIgnoredKey(UINT vk) {
        switch (vk) {
            case VK_CONTROL:
            case VK_MENU:
            case VK_SHIFT:
            case VK_LWIN:
            case VK_RWIN:
            case VK_CAPITAL:
            case VK_HANGUL:
            case VK_HANJA:
            case VK_PROCESSKEY:
            case VK_PACKET:
            case 0xFF:
                return true;
            default:
                return false;
        }
    }

    // The dialog moves the focus or presses a button with these.
    bool isDialogKey(UINT vk) {
        return vk == VK_TAB || vk == VK_RETURN || vk == VK_ESCAPE;
    }

    void show(HWND hWnd, const HotkeyBox &box) {
        auto text = box.hotkey->empty() ? box.noneText : hotkeyDisplayName(*box.hotkey);
        SetWindowTextW(hWnd, text.c_str());
    }

    void showHeldModifiers(HWND hWnd, const HotkeyBox &box) {
        auto modifiers = heldModifiers();
        if (modifiers) SetWindowTextW(hWnd, modifiersToString(modifiers).c_str());
        else show(hWnd, box);
    }

    LRESULT CALLBACK hotkeyBoxProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam, UINT_PTR id,
                                   DWORD_PTR refData) {
        auto box = reinterpret_cast<HotkeyBox *>(refData);
        switch (uMsg) {
            case WM_GETDLGCODE: {
                auto msg = reinterpret_cast<const MSG *>(lParam);
                if (msg && isDialogKey((UINT) msg->wParam)) return 0;
                return DLGC_WANTALLKEYS;
            }

            case WM_KEYDOWN:
            case WM_SYSKEYDOWN: {
                auto vk = (UINT) wParam;
                // Alt+F4 still closes the window.
                if (isDialogKey(vk) || (vk == VK_F4 && heldModifiers() == MOD_ALT)) break;
                if (vk == VK_BACK || vk == VK_DELETE) {
                    *box->hotkey = {};
                } else if (!isIgnoredKey(vk)) {
                    *box->hotkey = {heldModifiers(), vk};
                } else {
                    showHeldModifiers(hWnd, *box);
                    return 0;
                }
                show(hWnd, *box);
                return 0;
            }

            // Not passing on WM_SYSKEYUP keeps Alt from activating the window menu.
            case WM_KEYUP:
            case WM_SYSKEYUP:
                if (isDialogKey((UINT) wParam)) break;
                // The combination stays visible while its modifiers are released.
                if (isIgnoredKey((UINT) wParam) && !heldModifiers()) show(hWnd, *box);
                return 0;

            // Nothing but the keys above changes the text.
            case WM_CHAR:
            case WM_SYSCHAR:
            case WM_DEADCHAR:
            case WM_SYSDEADCHAR:
            case WM_PASTE:
            case WM_CUT:
            case WM_CLEAR:
            case WM_UNDO:
            case EM_UNDO:
            case WM_CONTEXTMENU:
                return 0;

            case WM_SETFOCUS: {
                auto result = DefSubclassProc(hWnd, uMsg, wParam, lParam);
                HideCaret(hWnd);
                return result;
            }

            case WM_KILLFOCUS:
                show(hWnd, *box);
                break;

            case WM_NCDESTROY:
                RemoveWindowSubclass(hWnd, hotkeyBoxProc, id);
                delete box;
                break;

            default:;
        }
        return DefSubclassProc(hWnd, uMsg, wParam, lParam);
    }
}

void makeHotkeyBox(HWND hEdit, Hotkey *hotkey, std::wstring noneText) {
    auto box = std::make_unique<HotkeyBox>(HotkeyBox{hotkey, std::move(noneText)});
    // An IME would take the letter keys.
    ImmAssociateContext(hEdit, nullptr);
    show(hEdit, *box);
    if (SetWindowSubclass(hEdit, hotkeyBoxProc, 0, (DWORD_PTR) box.get())) box.release();
}

bool enterHotkey(HWND hWnd, const Hotkey &hotkey) {
    DWORD_PTR refData;
    if (!hWnd || !GetWindowSubclass(hWnd, hotkeyBoxProc, 0, &refData)) return false;
    auto box = reinterpret_cast<HotkeyBox *>(refData);
    *box->hotkey = hotkey;
    show(hWnd, *box);
    return true;
}
