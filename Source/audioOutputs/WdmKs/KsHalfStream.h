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

#ifndef TRGKASIO_KSHALFSTREAM_H
#define TRGKASIO_KSHALFSTREAM_H

#include "KsHeaders.h"
#include <cstdint>
#include <string>

/**
 * A kernel streaming render pin buffered as two halves that play in turn. Each
 * half signals its event once it has played, and is then refilled and
 * submitted. Methods returning DWORD return a Win32 error code, and
 * failedStep() names the KS request that failed.
 */
class KsHalfStream {
public:
    virtual ~KsHalfStream() = default;

    /** Opens the pin with halves of about halfFrames frames; see halfFrames(). */
    virtual DWORD open(const std::wstring &filterPath, ULONG pinId, const WAVEFORMATEXTENSIBLE &format,
                       size_t halfFrames) = 0;

    /** Starts playing, half 0 first. Both halves must be filled. */
    virtual DWORD start() = 0;

    virtual void close() = 0;

    virtual size_t halfFrames() const = 0;

    /** Where half `index` (0 or 1) is written. */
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

#endif //TRGKASIO_KSHALFSTREAM_H
