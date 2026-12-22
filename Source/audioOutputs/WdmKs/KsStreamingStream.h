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

#ifndef TRGKASIO_KSSTREAMINGSTREAM_H
#define TRGKASIO_KSSTREAMINGSTREAM_H

#include "KsHalfStream.h"

/**
 * Standard kernel streaming: the halves are two packets written with
 * IOCTL_KS_WRITE_STREAM, each signaling its own event once the driver is done
 * with it. For drivers without WaveRT, such as the USB Audio 1.0 class driver.
 */
class KsStreamingStream : public KsHalfStream {
public:
    KsStreamingStream() = default;
    KsStreamingStream(const KsStreamingStream &) = delete;
    KsStreamingStream &operator=(const KsStreamingStream &) = delete;
    ~KsStreamingStream() override;

    DWORD open(const std::wstring &filterPath, ULONG pinId, const WAVEFORMATEXTENSIBLE &format,
               size_t halfFrames) override;
    DWORD start() override;
    void close() override;
    const WAVEFORMATEXTENSIBLE &format() const override { return _format; }
    size_t halfFrames() const override { return _halfFrames; }
    uint8_t *half(int index) override { return _packets[index].data; }
    HANDLE playedEvent(int index) const override { return _packets[index].overlapped.hEvent; }
    DWORD submit(int index) override;
    bool sharesOneEvent() const override { return false; }
    const wchar_t *name() const override { return L"KS streaming"; }
    const char *failedStep() const override { return _failedStep; }

private:
    DWORD fail(const char *step, DWORD error);

    struct Packet {
        KSSTREAM_HEADER header{};
        OVERLAPPED overlapped{};
        uint8_t *data = nullptr;
        // The driver owns the packet until its write completes.
        bool pending = false;
    };

    HANDLE _filter = INVALID_HANDLE_VALUE;
    HANDLE _pin = nullptr;
    KSSTATE _state = KSSTATE_STOP;
    WAVEFORMATEXTENSIBLE _format{};
    Packet _packets[2];
    size_t _halfFrames = 0;
    size_t _halfBytes = 0;
    const char *_failedStep = "";
};

#endif //TRGKASIO_KSSTREAMINGSTREAM_H
