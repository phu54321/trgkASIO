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


#include "VisualStyles.h"
#include "../res/resource.h"

VisualStylesRAII::VisualStylesRAII(HINSTANCE hInstance) {
    ACTCTXW info = {sizeof(info)};
    info.dwFlags = ACTCTX_FLAG_HMODULE_VALID | ACTCTX_FLAG_RESOURCE_NAME_VALID;
    info.hModule = hInstance;
    info.lpResourceName = MAKEINTRESOURCEW(IDR_VISUAL_STYLES);
    _context = CreateActCtxW(&info);
    if (_context != INVALID_HANDLE_VALUE) _active = ActivateActCtx(_context, &_cookie);
}

VisualStylesRAII::~VisualStylesRAII() {
    if (_active) DeactivateActCtx(0, _cookie);
    // Windows created in the scope hold their own reference.
    if (_context != INVALID_HANDLE_VALUE) ReleaseActCtx(_context);
}
