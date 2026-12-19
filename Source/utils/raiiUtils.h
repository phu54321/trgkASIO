// Copyright (C) 2023 Hyun Woo Park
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


#ifndef TRGKASIO_RAIIUTILS_H
#define TRGKASIO_RAIIUTILS_H

#include <memory>
#include <Windows.h>
#include <objbase.h>

template<typename T>
auto make_autorelease(T *ptr) {
    return std::shared_ptr<T>(ptr, [](T *p) {
        if (p) p->Release();
    });
}

template<typename T>
auto make_autoclose(T *h) {
    return std::shared_ptr<T>(h, [](T *h) {
        if (h) CloseHandle(h);
    });
}

/**
 * Calls CoUninitialize on destruction only if CoInitialize succeeded
 * (including S_FALSE). Declare before any COM object it should outlive.
 */
class ComInitializer {
public:
    ComInitializer() : _initialized(SUCCEEDED(CoInitialize(nullptr))) {}

    ~ComInitializer() {
        if (_initialized) CoUninitialize();
    }

    ComInitializer(const ComInitializer &) = delete;

    ComInitializer &operator=(const ComInitializer &) = delete;

    [[nodiscard]] bool initialized() const { return _initialized; }

private:
    bool _initialized;
};


#endif //TRGKASIO_RAIIUTILS_H

