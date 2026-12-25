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


#include "DialogLayout.h"
#include "../utils/w32StringGetter.h"
#include <algorithm>
#include <windowsx.h>
#include <CommCtrl.h>

#define LAY_IMPLEMENTATION
#include "../lib/layout/layout.h"

// The per-DPI functions need Windows 10 1607, so they are resolved at runtime.
template<typename Fn>
static Fn user32Function(const char *name) {
    return reinterpret_cast<Fn>(GetProcAddress(GetModuleHandle(TEXT("user32.dll")), name));
}

static UINT systemDpi() {
    auto hdc = GetDC(nullptr);
    auto dpi = (UINT) GetDeviceCaps(hdc, LOGPIXELSX);
    ReleaseDC(nullptr, hdc);
    return dpi;
}

static UINT windowDpi(HWND hWnd) {
    static auto getDpiForWindow = user32Function<UINT (WINAPI *)(HWND)>("GetDpiForWindow");
    auto dpi = getDpiForWindow ? getDpiForWindow(hWnd) : 0;
    return dpi ? dpi : systemDpi();
}

static HFONT createMessageFont(UINT dpi) {
    static auto systemParametersInfoForDpi =
            user32Function<BOOL (WINAPI *)(UINT, UINT, PVOID, UINT, UINT)>("SystemParametersInfoForDpi");
    NONCLIENTMETRICSW metrics = {sizeof(metrics)};
    if (!systemParametersInfoForDpi ||
        !systemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0, dpi)) {
        SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0);
        metrics.lfMessageFont.lfHeight = MulDiv(metrics.lfMessageFont.lfHeight, (int) dpi, (int) systemDpi());
    }
    return CreateFontIndirectW(&metrics.lfMessageFont);
}

DialogLayout::DialogLayout(HWND hWnd, int margin)
        : _hWnd(hWnd), _margin(margin), _dpi(windowDpi(hWnd)), _font(createMessageFont(_dpi)) {
    _items.push_back({Kind::Column, kRoot, {}});
}

DialogLayout::~DialogLayout() {
    DeleteObject(_font);
}

DialogLayout::Node DialogLayout::row(Node parent, const Options &options) {
    _items.push_back({Kind::Row, parent, options});
    return _items.size() - 1;
}

DialogLayout::Node DialogLayout::column(Node parent, const Options &options) {
    _items.push_back({Kind::Column, parent, options});
    return _items.size() - 1;
}

HWND DialogLayout::label(Node parent, const std::wstring &text, const Options &options) {
    return add(Kind::Label, parent, -1, WC_STATICW, text, SS_LEFT | SS_NOPREFIX, options);
}

HWND DialogLayout::note(Node parent, const std::wstring &text, const Options &options, int id) {
    return add(Kind::Note, parent, id, WC_STATICW, text, SS_LEFT | SS_NOPREFIX, options);
}

HWND DialogLayout::checkbox(Node parent, int id, const std::wstring &text, const Options &options) {
    return add(Kind::Checkbox, parent, id, WC_BUTTONW, text, BS_AUTOCHECKBOX | WS_TABSTOP, options);
}

HWND DialogLayout::button(Node parent, int id, const std::wstring &text, const Options &options, bool isDefault) {
    return add(Kind::Button, parent, id, WC_BUTTONW, text,
               (isDefault ? BS_DEFPUSHBUTTON : BS_PUSHBUTTON) | WS_TABSTOP, options);
}

HWND DialogLayout::combo(Node parent, int id, const Options &options) {
    return add(Kind::Combo, parent, id, WC_COMBOBOXW, L"",
               CBS_DROPDOWNLIST | CBS_HASSTRINGS | WS_VSCROLL | WS_TABSTOP, options);
}

HWND DialogLayout::field(Node parent, int id, LPCWSTR className, DWORD style, const Options &options) {
    return add(Kind::Field, parent, id, className, L"", style | WS_TABSTOP, options, WS_EX_CLIENTEDGE);
}

HWND DialogLayout::listBox(Node parent, int id, const Options &options) {
    return add(Kind::Fixed, parent, id, WC_LISTBOXW, L"",
               LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | WS_VSCROLL | WS_TABSTOP, options, WS_EX_CLIENTEDGE);
}

HWND DialogLayout::control(Node parent, int id, LPCWSTR className, DWORD style, const Options &options) {
    return add(Kind::Fixed, parent, id, className, L"", style, options);
}

HWND DialogLayout::add(Kind kind, Node parent, int id, LPCWSTR className, const std::wstring &text, DWORD style,
                       const Options &options, DWORD exStyle) {
    auto hInstance = (HINSTANCE) GetWindowLongPtr(_hWnd, GWLP_HINSTANCE);
    auto hControl = CreateWindowExW(exStyle, className, text.c_str(), style | WS_CHILD | WS_VISIBLE,
                                    0, 0, 0, 0, _hWnd, (HMENU) (INT_PTR) id, hInstance, nullptr);
    SetWindowFont(hControl, _font, FALSE);
    _items.push_back({kind, parent, options, hControl});
    return hControl;
}

void DialogLayout::setPixelSize(HWND hControl, SIZE size) {
    for (auto &item: _items) {
        if (item.hWnd == hControl) item.pixelSize = size;
    }
}

void DialogLayout::setDpi(UINT dpi) {
    auto oldFont = _font;
    _dpi = dpi;
    _font = createMessageFont(dpi);
    for (auto &item: _items) {
        if (item.hWnd) SetWindowFont(item.hWnd, _font, TRUE);
    }
    DeleteObject(oldFont);
}

SIZE DialogLayout::measure(HDC hdc, const Item &item, int width) const {
    auto textSize = [&](UINT format, int wrapWidth) -> SIZE {
        auto text = getWndText(item.hWnd);
        if (text.empty()) text = L" ";
        RECT rect = {0, 0, wrapWidth, 0};
        DrawTextW(hdc, text.c_str(), -1, &rect, DT_CALCRECT | format);
        return {rect.right, rect.bottom};
    };

    SIZE size = {0, 0};
    switch (item.kind) {
        case Kind::Row:
        case Kind::Column:
            break;

        case Kind::Label:
            size = textSize(DT_NOPREFIX, 0);
            break;

        case Kind::Note:
            // Its width comes from the parent.
            if (width > 0) size.cy = textSize(DT_NOPREFIX | DT_WORDBREAK | DT_EDITCONTROL, width).cy;
            break;

        case Kind::Checkbox:
            size = textSize(DT_SINGLELINE, 0);
            size.cx += scale(22);
            size.cy = std::max(size.cy, (LONG) scale(16));
            break;

        case Kind::Button:
            size = textSize(DT_SINGLELINE, 0);
            size.cx = std::max(size.cx + scale(24), (LONG) scale(76));
            size.cy += scale(9);
            break;

        case Kind::Combo: {
            // A combo box sets its own closed height.
            RECT rect;
            GetWindowRect(item.hWnd, &rect);
            size.cy = rect.bottom - rect.top;
            break;
        }

        case Kind::Field:
            size.cy = textSize(DT_SINGLELINE, 0).cy + scale(8);
            break;

        case Kind::Fixed:
            size = item.pixelSize;
            break;
    }
    if (item.options.width) size.cx = scale(item.options.width);
    if (item.options.height) size.cy = scale(item.options.height);
    return size;
}

int DialogLayout::arrange(int width) {
    auto hdc = GetDC(_hWnd);
    auto oldFont = SelectFont(hdc, _font);

    lay_context ctx;
    lay_init_context(&ctx);
    lay_reserve_items_capacity(&ctx, (lay_id) _items.size());

    std::vector<int> childCount(_items.size());
    for (size_t i = 0; i < _items.size(); i++) {
        const auto &item = _items[i];
        const auto &options = item.options;
        // Item IDs count up from 0, so they equal the indices.
        auto id = lay_item(&ctx);

        if (item.kind == Kind::Row) lay_set_contain(&ctx, id, LAY_ROW | LAY_START);
        if (item.kind == Kind::Column) lay_set_contain(&ctx, id, LAY_COLUMN | LAY_START);
        if (i == kRoot) {
            lay_set_size_xy(&ctx, id, (lay_scalar) (width - 2 * scale(_margin)), 0);
            continue;
        }

        if (item.kind == Kind::Combo) {
            // The height given here is that of the open list.
            SetWindowPos(item.hWnd, nullptr, 0, 0, scale(100), scale(300),
                         SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
        auto size = measure(hdc, item, 0);
        bool inRow = _items[item.parent].kind == Kind::Row;
        uint32_t behave;
        if (inRow) {
            behave = (options.fill ? LAY_HFILL : 0) | (options.alignTop ? LAY_TOP : LAY_VCENTER);
        } else if (options.alignRight) {
            behave = LAY_RIGHT;
        } else {
            behave = options.width ? LAY_LEFT : LAY_HFILL;
        }
        // In a row, an item with its own width would not stretch.
        if (inRow && options.fill) size.cx = 0;
        lay_set_behave(&ctx, id, behave);
        lay_set_size_xy(&ctx, id, (lay_scalar) size.cx, (lay_scalar) size.cy);

        auto gap = childCount[item.parent]++ ? scale(options.gap) : 0;
        auto left = scale(options.indent) + (inRow ? gap : 0);
        lay_set_margins_ltrb(&ctx, id, (lay_scalar) left, (lay_scalar) (inRow ? 0 : gap), 0, 0);
        lay_insert(&ctx, (lay_id) item.parent, id);
    }

    // The first pass finds the width of each note, which its height depends on.
    lay_run_context(&ctx);
    for (size_t i = 0; i < _items.size(); i++) {
        if (_items[i].kind != Kind::Note) continue;
        auto size = measure(hdc, _items[i], lay_get_rect(&ctx, (lay_id) i)[2]);
        lay_set_size_xy(&ctx, (lay_id) i, 0, (lay_scalar) size.cy);
    }
    lay_run_context(&ctx);

    auto margin = scale(_margin);
    for (size_t i = 0; i < _items.size(); i++) {
        const auto &item = _items[i];
        if (!item.hWnd) continue;
        auto rect = lay_get_rect(&ctx, (lay_id) i);
        auto height = item.kind == Kind::Combo ? scale(300) : rect[3];
        SetWindowPos(item.hWnd, nullptr, margin + rect[0], margin + rect[1], rect[2], height,
                     SWP_NOZORDER | SWP_NOACTIVATE);
    }
    auto height = lay_get_rect(&ctx, (lay_id) kRoot)[3] + 2 * margin;

    lay_destroy_context(&ctx);
    SelectFont(hdc, oldFont);
    ReleaseDC(_hWnd, hdc);
    InvalidateRect(_hWnd, nullptr, TRUE);
    return height;
}
