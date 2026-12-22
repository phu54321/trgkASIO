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

#include <Windows.h>
#include <map>
#include <queue>
#include <set>
#include <shellapi.h>
#include <tuple>
#include "MessageWindow.h"
#include "../utils/logger.h"
#include "../utils/AppException.h"
#include "../res/resource.h"
#include "TrayHandler.h"
#include <tracy/Tracy.hpp>
#include "../version.h"
#include "../utils/ResourceLoad.h"
#include "../pref/UserPrefGUI.h"
#include "../utils/w32StringGetter.h"
#include "../utils/dpiRaii.h"
#include "../utils/HotkeyBox.h"
#include "../utils/raiiUtils.h"

extern HINSTANCE g_hInstDLL;

class MessageWindowImpl {
public:
    MessageWindowImpl();

    ~MessageWindowImpl();

    void setTrayTooltip(const tstring &str);

    void showTrayNotification(const tstring &title, const tstring &message);

    void setResetHandler(std::function<void()> onReset);

    void setResetHotkey(const Hotkey &hotkey, std::function<void()> onPressed);

    void setMainOutput(const std::wstring &deviceId);

    void openSettings();

private:
    static bool RegisterWindowClass(HINSTANCE hInstDLL, HICON hIcon);

    void callHandler(std::function<void()> MessageWindowImpl::*handler);

    std::exception_ptr _threadException = nullptr;
    TracyLockable(std::mutex, _mutex);
    std::thread _thread;
    HWND _hWnd = nullptr;
    std::set<HWND> _hDlgSet;
    std::function<void()> _onReset;
    std::function<void()> _onResetHotkey;
    tstring _tooltip;
    std::wstring _mainOutputId;
    // Title and message, waiting for the message window thread.
    std::queue<std::pair<tstring, tstring>> _notifications;
    // GetTickCount64() at which each title was last shown.
    std::map<tstring, ULONGLONG> _notificationShownAt;

private:
    static void threadProc(HINSTANCE hInstDLL, HICON hIcon, MessageWindowImpl *p);

    static LRESULT __stdcall MessageWindowProc(
            HWND hWnd,
            UINT uMsg,
            WPARAM wParam,
            LPARAM lParam
    );

    static INT_PTR __stdcall AboutDialogProc(
            HWND hWnd,
            UINT uMsg,
            WPARAM wParam,
            LPARAM lParam
    );


};

MessageWindow::MessageWindow()
        : _pImpl(std::make_unique<MessageWindowImpl>()) {}

MessageWindow::~MessageWindow() = default;

void MessageWindow::setTrayTooltip(const tstring &msg) {
    _pImpl->setTrayTooltip(msg);
}

void MessageWindow::showTrayNotification(const tstring &title, const tstring &message) {
    _pImpl->showTrayNotification(title, message);
}

void MessageWindow::setResetHandler(std::function<void()> onReset) {
    _pImpl->setResetHandler(std::move(onReset));
}

void MessageWindow::setResetHotkey(const Hotkey &hotkey, std::function<void()> onPressed) {
    _pImpl->setResetHotkey(hotkey, std::move(onPressed));
}

void MessageWindow::setMainOutput(const std::wstring &deviceId) {
    _pImpl->setMainOutput(deviceId);
}

void MessageWindow::openSettings() {
    _pImpl->openSettings();
}

/////////////////

static const TCHAR *szWndClassName = TEXT("TrgkASIOMessageWindow");

bool MessageWindowImpl::RegisterWindowClass(HINSTANCE hInstDLL, HICON hIcon) {
    static std::recursive_mutex _staticMutex;
    std::lock_guard<std::recursive_mutex> lock(_staticMutex);

    static bool registered = false;
    static bool initialized = false;

    if (!registered) {
        registered = true;
        WNDCLASS wc = {0};
        wc.lpfnWndProc = (WNDPROC) MessageWindowProc;
        wc.cbClsExtra = 0;
        wc.cbWndExtra = sizeof(MessageWindowImpl *);
        wc.hInstance = hInstDLL;
        wc.hIcon = hIcon;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = (HBRUSH) (COLOR_WINDOW + 1);
        wc.lpszMenuName = nullptr;
        wc.lpszClassName = szWndClassName;

        if (!RegisterClass(&wc)) {
            mainlog->error("Cannot register TrgkASIOMessageWindow class");
        } else {
        }
        initialized = true;
        return initialized;
    }
    return initialized;
}

MessageWindowImpl::MessageWindowImpl() {
    HINSTANCE hInstDLL = g_hInstDLL;
    HICON hIcon = LoadIcon(g_hInstDLL, MAKEINTRESOURCE(IDI_MAINICON));

    if (!RegisterWindowClass(hInstDLL, hIcon)) {
        throw AppException("Cannot register trgkASIO Message window");
    }

    // Create main thread
    _thread = std::thread(threadProc, hInstDLL, hIcon, this);

    // HWND should be created on the thread GetMessage is called, so
    // we should wait until threadProc fills in HWND
    const DWORD timeout = 3000;
    DWORD timeStart = GetTickCount();
    // Since GetTickCount() wraps around (2<<32), we cannot write conditional like
    // GetTickCount() < timeStart + timeout
    while (!_hWnd && (GetTickCount() - timeStart) < timeout) {
        // Just wait...
        Sleep(1);
        if (_threadException) {
            _thread.join();
            std::rethrow_exception(_threadException);
        }
    }
    if (!_hWnd) {
        throw AppException("Cannot create trgkASIO Message window");
    }
}


MessageWindowImpl::~MessageWindowImpl() {
    SendMessage(_hWnd, WM_CLOSE, 0, 0);
    _thread.join();
}

////////////////////////////////////////////////////////

void MessageWindowImpl::threadProc(HINSTANCE hInstDLL, HICON hIcon, MessageWindowImpl *p) {
    ZoneScoped;

    // The settings window, which runs on this thread, lists the devices through COM.
    ComInitializer comInitializer;

    HWND hWnd = CreateWindow(
            szWndClassName,
            TEXT("trgkASIO Message Handler Window"),
            0,
            0, 0, 0, 0,
            HWND_MESSAGE,
            nullptr,
            hInstDLL,
            nullptr
    );

    if (!hWnd) {
        mainlog->error("Cannot create message handler window");
        p->_threadException = std::make_exception_ptr(AppException("Cannot create trgkASIO Message window"));
        return;
    }
    SetWindowLongPtr(hWnd, 0, reinterpret_cast<LONG_PTR>(p));
    p->_hWnd = hWnd;

    createTrayIcon(hWnd, hIcon, TEXT("trgkASIO"));

    MSG msg;
    BOOL bret;
    while ((bret = GetMessage(&msg, nullptr, 0, 0)) != 0) {
        if (bret == -1) {
            mainlog->error("GetMessage returned 0x{:08X}", bret);
            break;
        }
        bool dlgMsgProcessed = false;
        for (auto &dlg: p->_hDlgSet) {
            if (IsDialogMessage(dlg, &msg)) {
                dlgMsgProcessed = true;
                break;
            }
        }
        if (dlgMsgProcessed) continue;

        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
}

// Shell_NotifyIcon talks to Explorer and may block, so the tooltip is set on
// the message window thread rather than on the caller's, which may be the poll thread.
const UINT WM_USER_SET_TOOLTIP = WM_USER + 15;

void MessageWindowImpl::setTrayTooltip(const tstring &str) {
    {
        std::lock_guard lock(_mutex);
        _tooltip = str;
    }
    PostMessage(_hWnd, WM_USER_SET_TOOLTIP, 0, 0);
}

// Set on the message window thread, like the tooltip.
const UINT WM_USER_SHOW_NOTIFICATION = WM_USER + 16;

void MessageWindowImpl::showTrayNotification(const tstring &title, const tstring &message) {
    const ULONGLONG kThrottleMs = 30'000;
    {
        std::lock_guard lock(_mutex);
        auto now = GetTickCount64();
        auto shown = _notificationShownAt.find(title);
        if (shown != _notificationShownAt.end() && now - shown->second < kThrottleMs) {
            mainlog->info(L"Notification throttled: {}", message);
            return;
        }
        _notificationShownAt[title] = now;
        _notifications.emplace(title, message);
    }
    PostMessage(_hWnd, WM_USER_SHOW_NOTIFICATION, 0, 0);
}

void MessageWindowImpl::setResetHandler(std::function<void()> onReset) {
    std::lock_guard lock(_mutex);
    _onReset = std::move(onReset);
}

// RegisterHotKey only works for windows of the calling thread, so registration
// is forwarded to the message window thread. wParam: modifiers, lParam: vk.
const UINT WM_USER_SET_RESET_HOTKEY = WM_USER + 13;
const int RESET_HOTKEY_ID = 1;

void MessageWindowImpl::setResetHotkey(const Hotkey &hotkey, std::function<void()> onPressed) {
    {
        std::lock_guard lock(_mutex);
        _onResetHotkey = std::move(onPressed);
    }
    PostMessage(_hWnd, WM_USER_SET_RESET_HOTKEY, hotkey.modifiers, hotkey.vk);
}

void MessageWindowImpl::setMainOutput(const std::wstring &deviceId) {
    std::lock_guard lock(_mutex);
    _mainOutputId = deviceId;
}

void MessageWindowImpl::openSettings() {
    PostMessage(_hWnd, WM_COMMAND, MENU_PREFERENCE, 0);
}

void MessageWindowImpl::callHandler(std::function<void()> MessageWindowImpl::*handler) {
    std::function<void()> fn;
    {
        std::lock_guard lock(_mutex);
        fn = this->*handler;
    }
    if (fn) fn();
}

static void registerResetHotkey(HWND hWnd, const Hotkey &hotkey) {
    UnregisterHotKey(hWnd, RESET_HOTKEY_ID);
    if (hotkey.empty()) return;

    if (RegisterHotKey(hWnd, RESET_HOTKEY_ID, hotkey.modifiers | MOD_NOREPEAT, hotkey.vk)) {
        mainlog->debug(L"Registered reset hotkey {}", hotkeyToString(hotkey));
    } else {
        mainlog->error(L"Failed to register reset hotkey {} (error {}). "
                       L"Another application may be using it.",
                       hotkeyToString(hotkey), GetLastError());
    }
}

const int MENU_ABOUT = 0x103;
const int MENU_RESET = 0x104;
const int MENU_VIEW_LOG = 0x105;

static void viewLog() {
    mainlog->flush();
    auto path = logFilePath();
    auto result = (INT_PTR) ShellExecuteW(nullptr, nullptr, path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    if (result == SE_ERR_NOASSOC) {
        // No program is set to open .log files.
        auto quoted = L"\"" + path.wstring() + L"\"";
        result = (INT_PTR) ShellExecuteW(nullptr, nullptr, L"notepad.exe", quoted.c_str(), nullptr, SW_SHOWNORMAL);
    }
    if (result <= 32) mainlog->error("Cannot open the log file (error {})", result);
}


LRESULT MessageWindowImpl::MessageWindowProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_DESTROY:
            UnregisterHotKey(hWnd, RESET_HOTKEY_ID);
            removeTrayIcon(hWnd);
            PostQuitMessage(0);
            return 0;

        case WM_USER_SET_RESET_HOTKEY: {
            registerResetHotkey(hWnd, Hotkey{(UINT) wParam, (UINT) lParam});
            return 0;
        }

        case WM_USER_SET_TOOLTIP: {
            auto p = reinterpret_cast<MessageWindowImpl *>(GetWindowLongPtr(hWnd, 0));
            tstring tooltip;
            {
                std::lock_guard lock(p->_mutex);
                tooltip = p->_tooltip;
            }
            setTooltip(hWnd, tooltip.c_str());
            return 0;
        }

        case WM_USER_SHOW_NOTIFICATION: {
            auto p = reinterpret_cast<MessageWindowImpl *>(GetWindowLongPtr(hWnd, 0));
            tstring title, message;
            {
                std::lock_guard lock(p->_mutex);
                if (p->_notifications.empty()) return 0;
                std::tie(title, message) = std::move(p->_notifications.front());
                p->_notifications.pop();
            }
            ::showTrayNotification(hWnd, title.c_str(), message.c_str());
            return 0;
        }

        case WM_USER_PREF_SAVED: {
            auto p = reinterpret_cast<MessageWindowImpl *>(GetWindowLongPtr(hWnd, 0));
            p->callHandler(&MessageWindowImpl::_onReset);
            return 0;
        }

        case WM_HOTKEY: {
            if (wParam == RESET_HOTKEY_ID) {
                // Pressed to be entered in the settings window, not to reset.
                if (enterHotkey(GetFocus(), Hotkey{LOWORD(lParam), HIWORD(lParam)})) return 0;
                auto p = reinterpret_cast<MessageWindowImpl *>(GetWindowLongPtr(hWnd, 0));
                p->callHandler(&MessageWindowImpl::_onResetHotkey);
                return 0;
            }
            break;
        }

        case WM_TRAYICON_MSG: {
            if (wParam == trayIconID) {
                if (lParam == WM_LBUTTONUP || lParam == WM_RBUTTONUP) {
                    auto hInstance = (HINSTANCE) GetWindowLongPtr(hWnd, GWLP_HINSTANCE);
                    auto hMenu = CreateMenu();

                    AppendMenuW(hMenu, MF_STRING, MENU_ABOUT, getResourceString(hInstance, IDS_ABOUT).c_str());
                    AppendMenuW(hMenu, MF_STRING, MENU_PREFERENCE,
                                getResourceString(hInstance, IDS_PREFERENCE).c_str());
                    AppendMenuW(hMenu, MF_STRING, MENU_VIEW_LOG,
                                getResourceString(hInstance, IDS_VIEW_LOG).c_str());
                    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
                    AppendMenuW(hMenu, MF_STRING, MENU_RESET,
                                getResourceString(hInstance, IDS_RESET_OUTPUT).c_str());

                    auto hMenubar = CreateMenu();
                    AppendMenu(hMenubar, MF_POPUP, (UINT_PTR) hMenu, getResourceString(hInstance, IDS_MENU).c_str());

                    auto hPopupMenu = GetSubMenu(hMenubar, 0);
                    POINT pt;
                    GetCursorPos(&pt);
                    SetForegroundWindow(hWnd);
                    TrackPopupMenu(hPopupMenu, TPM_LEFTALIGN | TPM_LEFTBUTTON | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hWnd,
                                   NULL);
                    SetForegroundWindow(hWnd);
                    PostMessage(hWnd, WM_NULL, 0, 0);

                    DestroyMenu(hMenu);
                    DestroyMenu(hMenubar);
                    return 0;
                }
            }
            break;
        }

        case WM_COMMAND: {
            auto p = reinterpret_cast<MessageWindowImpl *>(GetWindowLongPtr(hWnd, 0));
            auto wmId = LOWORD(wParam);
            if (wmId == MENU_ABOUT) {
                HWND hDlg;
                {
                    DpiRAII dpiRaii;
                    hDlg = CreateDialog(g_hInstDLL, MAKEINTRESOURCE(IDD_ABOUT), hWnd, AboutDialogProc);
                }
                ShowWindow(hDlg, SW_SHOW);
                p->_hDlgSet.insert(hDlg);
                return 0;
            } else if (wmId == MENU_PREFERENCE) {
                std::wstring mainOutputId;
                {
                    std::lock_guard lock(p->_mutex);
                    mainOutputId = p->_mainOutputId;
                }
                auto hDlg = createUserPrefEditDialog(g_hInstDLL, hWnd, mainOutputId);
                if (!hDlg) return 0;
                ShowWindow(hDlg, SW_SHOW);
                p->_hDlgSet.insert(hDlg);
                return 0;
            } else if (wmId == MENU_VIEW_LOG) {
                viewLog();
                return 0;
            } else if (wmId == MENU_RESET) {
                p->callHandler(&MessageWindowImpl::_onReset);
                return 0;
            }
            break;
        }

        case WM_USER_REMOVEDLG: {
            auto p = reinterpret_cast<MessageWindowImpl *>(GetWindowLongPtr(hWnd, 0));
            auto &dlgSet = p->_hDlgSet;
            auto it = dlgSet.find((HWND) lParam);
            if (it != dlgSet.end()) {
                dlgSet.erase(it);
            }
            return 0;
        }

        default:;
    }

    return DefWindowProc(hWnd, uMsg, wParam, lParam);
}

INT_PTR MessageWindowImpl::AboutDialogProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_INITDIALOG: {
            auto licenseTextBuffer = loadUserdataResource(g_hInstDLL, MAKEINTRESOURCE(IDR_LICENSE_TEXT));
            std::string licenseTextString{licenseTextBuffer.begin(), licenseTextBuffer.end()};
            SetDlgItemText(hWnd, IDC_VERSION_TEXT, TEXT("trgkASIO ") SPRODUCT_VERSION);
            SetDlgItemTextA(hWnd, IDC_LICENSE_TEXT, licenseTextString.c_str());
            return TRUE;
        }

        case WM_CLOSE: {
            auto parentWindow = (HWND) GetWindowLongPtr(hWnd, GWLP_HWNDPARENT);
            if (parentWindow) {
                SendMessage(parentWindow, WM_USER_REMOVEDLG, 0, (LPARAM) hWnd);
            }
            DestroyWindow(hWnd);
            return TRUE;
        }

        case WM_COMMAND: {
            WORD id = LOWORD(wParam);
            if (id == IDB_GITHUB) {
                ShellExecute(
                        nullptr, nullptr,
                        L"https://github.com/phu54321/trgkASIO",
                        nullptr, nullptr, SW_SHOW);
            }
            return TRUE;
        }

        default:
            return FALSE;
    }
    return TRUE;
}
