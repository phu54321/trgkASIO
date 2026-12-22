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


#ifndef TRGKASIO_VISUALSTYLES_H
#define TRGKASIO_VISUALSTYLES_H

#include <Windows.h>

/**
 * Controls created in the scope use Common Controls 6, the themed ones, even if
 * the host process doesn't.
 */
class VisualStylesRAII {
public:
    /** @param hInstance the module with the IDR_VISUAL_STYLES manifest */
    explicit VisualStylesRAII(HINSTANCE hInstance);

    ~VisualStylesRAII();

    VisualStylesRAII(const VisualStylesRAII &) = delete;

    VisualStylesRAII &operator=(const VisualStylesRAII &) = delete;

private:
    HANDLE _context;
    ULONG_PTR _cookie = 0;
    bool _active = false;
};

#endif //TRGKASIO_VISUALSTYLES_H
