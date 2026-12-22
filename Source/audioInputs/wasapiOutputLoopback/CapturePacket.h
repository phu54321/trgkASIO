// Copyright (C) 2026 Hyunwoo Park
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <Audioclient.h>

// GetBuffer itself reports an empty queue. Only a nonempty packet needs
// releasing, and the caller must copy its samples before that release.
template<class Client, class Copy>
HRESULT readCapturePacket(Client &client, Copy copy) {
    BYTE *data = nullptr;
    UINT32 frames = 0;
    DWORD flags = 0;
    HRESULT hr = client.GetBuffer(&data, &frames, &flags, nullptr, nullptr);
    if (FAILED(hr)) return hr;
    if (hr == AUDCLNT_S_BUFFER_EMPTY || frames == 0) return AUDCLNT_S_BUFFER_EMPTY;
    if (!data && !(flags & AUDCLNT_BUFFERFLAGS_SILENT)) {
        hr = client.ReleaseBuffer(frames);
        return FAILED(hr) ? hr : E_UNEXPECTED;
    }

    copy(data, frames, flags);
    return client.ReleaseBuffer(frames);
}
