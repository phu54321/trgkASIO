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


#ifndef TRGKASIO_LAYOUTDIALOG_H
#define TRGKASIO_LAYOUTDIALOG_H

#include <Windows.h>
#include <CommCtrl.h>
#include <memory>
#include <string>
#include "DialogLayout.h"

/**
 * A dialog whose controls are created by a DialogLayout rather than a template.
 * It sizes itself to them, and again when its DPI changes.
 */
class LayoutDialog {
public:
    explicit LayoutDialog(HINSTANCE hInstance) : _hInstance(hInstance) {}

    virtual ~LayoutDialog() = default;

    LayoutDialog(const LayoutDialog &) = delete;

    LayoutDialog &operator=(const LayoutDialog &) = delete;

    HWND hWnd() const { return _hWnd; }

    HWND item(int id) const { return GetDlgItem(_hWnd, id); }

    /**
     * Shows it as a modal dialog.
     * @return true if it was closed with close(true)
     */
    bool runModal(HWND hWndParent);

    /** Creates it as a child window, hidden, to be placed on a tab control. */
    HWND createPage(HWND hWndParent);

    /**
     * Shows it as a modeless dialog, which deletes the object when it closes.
     * @return nullptr on failure
     */
    static HWND createModeless(std::unique_ptr<LayoutDialog> dialog, HWND hWndParent);

    /** Switches a page to a new DPI. Top-level dialogs do it by themselves. */
    void setDpi(UINT dpi) { onDpiChanged(dpi); }

    DialogLayout &layout() { return *_layout; }

protected:
    /** Creates the controls in layout(). */
    virtual void build() = 0;

    /** Places the controls and sizes the window to them. */
    virtual void arrange() = 0;

    virtual void onDpiChanged(UINT dpi) { _layout->setDpi(dpi); }

    virtual void onCommand(int id, int code) {}

    virtual void onNotify(const NMHDR &header) {}

    virtual void onDestroy() {}

    /** Modeless dialogs ignore `result`. */
    void close(bool result);

    void resizeClient(int width, int height);

    std::wstring str(UINT stringID) const;

    void showError(const std::wstring &message);

    HINSTANCE _hInstance;

private:
    enum class Mode { Modal, Page, Modeless };

    static INT_PTR CALLBACK dialogProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    HWND create(int templateId, HWND hWndParent);

    HWND _hWnd = nullptr;
    Mode _mode = Mode::Modal;
    std::unique_ptr<DialogLayout> _layout;
};

#endif //TRGKASIO_LAYOUTDIALOG_H
