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

#ifndef TRGKASIO_HALFSTREAM_H
#define TRGKASIO_HALFSTREAM_H

#include <Windows.h>
#include <mmreg.h>
#include <cstdint>

/**
 * An exclusive render stream buffered as two halves that play in turn. Each
 * half signals its event once it has played, and is then refilled and
 * submitted. Opening is up to each implementation. Methods returning DWORD
 * return a Win32 error code, and failedStep() names the request that failed.
 */
class HalfStream {
public:
    virtual ~HalfStream() = default;

    /** Starts playing, half 0 first, both halves silent. */
    virtual DWORD start() = 0;

    virtual void close() = 0;

    virtual const WAVEFORMATEXTENSIBLE &format() const = 0;

    virtual size_t halfFrames() const = 0;

    /** Where half `index` (0 or 1) is written, until it is submitted. */
    virtual uint8_t *half(int index) = 0;

    /** Signaled once half `index` has played and can be refilled. */
    virtual HANDLE playedEvent(int index) const = 0;

    /** Hands a refilled half back to the device. */
    virtual DWORD submit(int index) = 0;

    /**
     * Whether one signal can stand for both halves, so that a missed one goes
     * unnoticed and puts the halves out of step. The caller detects it from
     * the time between signals.
     */
    virtual bool sharesOneEvent() const = 0;

    /** For logs and the tray tooltip. */
    virtual const wchar_t *name() const = 0;

    virtual const char *failedStep() const = 0;
};

#endif //TRGKASIO_HALFSTREAM_H
