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

// Plays a sine on the default render endpoint through a WaveRT pin.
// Usage: test_wavert [buffer ms] [seconds] [guard ms] [pin id]
//        test_wavert list
//        test_wavert stream <endpoint name part> [half ms] [seconds]

// Only this file defines GUID storage (PKEY_*), so it comes first.
#include <initguid.h>
#include "audioOutputs/WdmKs/KsFilter.h"
#include "audioOutputs/WdmKs/WaveRTPin.h"
#include "audioOutputs/WdmKs/WaveRTStream.h"
#include "audioOutputs/WdmKs/KsStreamingStream.h"
#include <memory>
#include <Audioclient.h>
#include <functiondiscoverykeys_devpkey.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <io.h>

using Microsoft::WRL::ComPtr;

namespace {
    bool deviceFormat(IMMDevice *endpoint, WAVEFORMATEXTENSIBLE *out) {
        ComPtr<IPropertyStore> store;
        if (FAILED(endpoint->OpenPropertyStore(STGM_READ, &store))) return false;
        PROPVARIANT value;
        PropVariantInit(&value);
        bool ok = false;
        if (SUCCEEDED(store->GetValue(PKEY_AudioEngine_DeviceFormat, &value)) && value.vt == VT_BLOB) {
            auto format = reinterpret_cast<const WAVEFORMATEX *>(value.blob.pBlobData);
            *out = {};
            if (format->wFormatTag == WAVE_FORMAT_EXTENSIBLE) {
                *out = *reinterpret_cast<const WAVEFORMATEXTENSIBLE *>(format);
            } else {
                out->Format = *format;
                out->Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
                out->Format.cbSize = sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX);
                out->Samples.wValidBitsPerSample = format->wBitsPerSample;
                out->dwChannelMask = format->nChannels == 2 ? (SPEAKER_FRONT_LEFT | SPEAKER_FRONT_RIGHT) : 0;
                out->SubFormat = format->wFormatTag == WAVE_FORMAT_IEEE_FLOAT ? KSDATAFORMAT_SUBTYPE_IEEE_FLOAT : KSDATAFORMAT_SUBTYPE_PCM;
            }
            ok = true;
        }
        PropVariantClear(&value);
        return ok;
    }

    std::wstring friendlyName(IMMDevice *endpoint) {
        ComPtr<IPropertyStore> store;
        if (FAILED(endpoint->OpenPropertyStore(STGM_READ, &store))) return L"?";
        PROPVARIANT value;
        PropVariantInit(&value);
        std::wstring name = L"?";
        if (SUCCEEDED(store->GetValue(PKEY_Device_FriendlyName, &value)) && value.vt == VT_LPWSTR) name = value.pwszVal;
        PropVariantClear(&value);
        return name;
    }

    // Opening the endpoint in WASAPI exclusive mode makes the audio engine
    // close its pin; the pin is free once we release it again.
    void preemptSharedMode(IMMDevice *endpoint, const WAVEFORMATEXTENSIBLE &format) {
        ComPtr<IAudioClient> client;
        HRESULT hr = endpoint->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, &client);
        if (FAILED(hr)) {
            wprintf(L"IAudioClient activation failed: 0x%08lx\n", hr);
            return;
        }
        REFERENCE_TIME defaultPeriod, minimumPeriod;
        client->GetDevicePeriod(&defaultPeriod, &minimumPeriod);
        hr = client->Initialize(AUDCLNT_SHAREMODE_EXCLUSIVE, 0, defaultPeriod, defaultPeriod, &format.Format, nullptr);
        wprintf(L"WASAPI exclusive open for preemption: 0x%08lx\n", hr);
    }

    // Pins come in filter order, which puts the host pin before offload pins,
    // so a busy host pin is preempted rather than skipped.
    bool openPin(IMMDevice *endpoint, WaveRTPin &pin, const std::vector<KsRenderPin> &pins,
                 const WAVEFORMATEXTENSIBLE &format, long forcedPin) {
        for (auto &candidate: pins) {
            if (forcedPin >= 0 && candidate.pinId != (ULONG) forcedPin) continue;
            if (!candidate.loopedStreaming) continue;
            DWORD error = pin.create(candidate.filterPath, candidate.pinId, format);
            wprintf(L"Open pin %lu: %hs error %lu\n", candidate.pinId, error ? pin.failedStep() : "", error);
            if (error == ERROR_SUCCESS) return true;

            preemptSharedMode(endpoint, format);
            error = pin.create(candidate.filterPath, candidate.pinId, format);
            wprintf(L"Open pin %lu after preemption: %hs error %lu\n", candidate.pinId, error ? pin.failedStep() : "", error);
            if (error == ERROR_SUCCESS) return true;
        }
        return false;
    }

    class SineWriter {
    public:
        SineWriter(const WAVEFORMATEXTENSIBLE &format, double frequency, double amplitude)
                : _format(format), _step(2 * 3.14159265358979323846 * frequency / format.Format.nSamplesPerSec),
                  _amplitude(amplitude) {
            _isFloat = IsEqualGUID(format.SubFormat, KSDATAFORMAT_SUBTYPE_IEEE_FLOAT);
            _containerBytes = format.Format.wBitsPerSample / 8;
            _validBits = format.Samples.wValidBitsPerSample ? format.Samples.wValidBitsPerSample : format.Format.wBitsPerSample;
        }

        void writeFrame(uint8_t *frame) {
            double v = _amplitude * std::sin(_phase);
            _phase = std::fmod(_phase + _step, 2 * 3.14159265358979323846);
            for (int ch = 0; ch < _format.Format.nChannels; ch++) {
                uint8_t *p = frame + ch * _containerBytes;
                if (_isFloat) {
                    float f = static_cast<float>(v);
                    std::memcpy(p, &f, sizeof(f));
                } else {
                    int64_t s = std::llround(v * ((int64_t(1) << (_validBits - 1)) - 1));
                    s <<= (_containerBytes * 8 - _validBits);
                    for (int b = 0; b < _containerBytes; b++) p[b] = static_cast<uint8_t>(s >> (8 * b));
                }
            }
        }

    private:
        WAVEFORMATEXTENSIBLE _format;
        double _step;
        double _amplitude;
        double _phase = 0;
        bool _isFloat;
        int _containerBytes;
        int _validBits;
    };

    // Plays a sine through a KsHalfStream on the first endpoint whose name
    // contains `match`, preferring WaveRT, and reports the events' timing.
    int runHalfStream(IMMDeviceEnumerator *enumerator, const wchar_t *match, double halfMs, double seconds) {
        ComPtr<IMMDeviceCollection> endpoints;
        UINT count = 0;
        if (FAILED(enumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &endpoints))) return 1;
        endpoints->GetCount(&count);
        ComPtr<IMMDevice> endpoint;
        for (UINT i = 0; i < count && !endpoint; i++) {
            ComPtr<IMMDevice> candidate;
            if (SUCCEEDED(endpoints->Item(i, &candidate)) && friendlyName(candidate.Get()).find(match) != std::wstring::npos) {
                endpoint = candidate;
            }
        }
        if (!endpoint) {
            wprintf(L"No endpoint matches \"%ls\"\n", match);
            return 1;
        }
        wprintf(L"Endpoint: %ls\n", friendlyName(endpoint.Get()).c_str());

        WAVEFORMATEXTENSIBLE format;
        if (!deviceFormat(endpoint.Get(), &format)) return 1;
        wprintf(L"Format: %lu Hz, %u ch, %u bit (%u valid)\n", format.Format.nSamplesPerSec,
                format.Format.nChannels, format.Format.wBitsPerSample, format.Samples.wValidBitsPerSample);
        const ULONG sampleRate = format.Format.nSamplesPerSec;
        const size_t frameBytes = format.Format.nBlockAlign;
        const size_t requestedHalf = (size_t) std::lround(halfMs * sampleRate / 1000);

        auto pins = findRenderPins(endpoint.Get());
        std::unique_ptr<KsHalfStream> stream;
        for (bool looped: {true, false}) {
            for (auto &pin: pins) {
                if (stream || (looped ? !pin.loopedStreaming : !pin.standardStreaming)) continue;
                std::unique_ptr<KsHalfStream> candidate;
                if (looped) candidate = std::make_unique<WaveRTStream>();
                else candidate = std::make_unique<KsStreamingStream>();
                DWORD error = candidate->open(pin.filterPath, pin.pinId, format, requestedHalf);
                if (error != ERROR_SUCCESS) {
                    preemptSharedMode(endpoint.Get(), format);
                    error = candidate->open(pin.filterPath, pin.pinId, format, requestedHalf);
                }
                wprintf(L"Open pin %lu through %ls: error %lu %hs\n", pin.pinId, candidate->name(), error,
                        error ? candidate->failedStep() : "");
                if (error == ERROR_SUCCESS) stream = std::move(candidate);
            }
        }
        if (!stream) return 1;

        const size_t half = stream->halfFrames();
        wprintf(L"Halves of %zu frames (%.2f ms)\n", half, 1000.0 * half / sampleRate);
        SineWriter sine(format, 440, 0.1);
        auto fill = [&](int index) {
            for (size_t i = 0; i < half; i++) sine.writeFrame(stream->half(index) + i * frameBytes);
        };
        // Starts with both halves silent; the events fill them.
        if (DWORD error = stream->start()) {
            wprintf(L"Start: %hs failed (%lu)\n", stream->failedStep(), error);
            return 1;
        }

        LARGE_INTEGER frequency, start, now, last;
        QueryPerformanceFrequency(&frequency);
        QueryPerformanceCounter(&start);
        last = start;
        int next = 0, events = 0, timeouts = 0;
        double minInterval = 1e9, maxInterval = 0;
        while (true) {
            if (WaitForSingleObject(stream->playedEvent(next), 200) != WAIT_OBJECT_0) {
                timeouts++;
            } else {
                QueryPerformanceCounter(&now);
                double interval = 1000.0 * (now.QuadPart - last.QuadPart) / frequency.QuadPart;
                last = now;
                if (events++ > 0) {
                    minInterval = std::min(minInterval, interval);
                    maxInterval = std::max(maxInterval, interval);
                }
                fill(next);
                if (DWORD error = stream->submit(next)) {
                    wprintf(L"Submit: %hs failed (%lu)\n", stream->failedStep(), error);
                    break;
                }
                next ^= 1;
            }
            QueryPerformanceCounter(&now);
            if (now.QuadPart - start.QuadPart > seconds * frequency.QuadPart) break;
        }
        double elapsed = double(now.QuadPart - start.QuadPart) / frequency.QuadPart;
        wprintf(L"Events %d in %.2f s (expected %.0f), timeouts %d, interval %.2f-%.2f ms\n", events, elapsed,
                elapsed * sampleRate / half, timeouts, minInterval, maxInterval);
        stream->close();
        return 0;
    }
}

int wmain(int argc, wchar_t **argv) {
    // Device names can be non-ASCII, which the default C locale prints as "?".
    _setmode(_fileno(stdout), _O_U8TEXT);

    double bufferMs = argc > 1 ? _wtof(argv[1]) : 10;
    double seconds = argc > 2 ? _wtof(argv[2]) : 5;
    double guardMs = argc > 3 ? _wtof(argv[3]) : 0;
    long forcedPin = argc > 4 ? _wtol(argv[4]) : -1;

    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    {
        ComPtr<IMMDeviceEnumerator> enumerator;
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator)))) {
            wprintf(L"No device enumerator\n");
            return 1;
        }

        // test_wavert stream <endpoint name part> [half ms] [seconds]
        if (argc > 2 && wcscmp(argv[1], L"stream") == 0) {
            int result = runHalfStream(enumerator.Get(), argv[2], argc > 3 ? _wtof(argv[3]) : 2,
                                       argc > 4 ? _wtof(argv[4]) : 3);
            CoUninitialize();
            return result;
        }

        // test_wavert list: the streaming pins of every active render endpoint.
        if (argc > 1 && wcscmp(argv[1], L"list") == 0) {
            ComPtr<IMMDeviceCollection> endpoints;
            UINT count = 0;
            if (FAILED(enumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &endpoints))) return 1;
            endpoints->GetCount(&count);
            for (UINT i = 0; i < count; i++) {
                ComPtr<IMMDevice> endpoint;
                if (FAILED(endpoints->Item(i, &endpoint))) continue;
                wprintf(L"%ls\n", friendlyName(endpoint.Get()).c_str());
                auto pins = findRenderPins(endpoint.Get());
                if (pins.empty()) wprintf(L"  no streaming render pin\n");
                for (auto &pin: pins) {
                    wprintf(L"  pin %lu \"%ls\": looped streaming %ls, standard streaming %ls\n",
                            pin.pinId, pin.name.c_str(),
                            pin.loopedStreaming ? L"yes" : L"no", pin.standardStreaming ? L"yes" : L"no");
                }
            }
            CoUninitialize();
            return 0;
        }

        ComPtr<IMMDevice> endpoint;
        if (FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &endpoint))) {
            wprintf(L"No default render endpoint\n");
            return 1;
        }
        wprintf(L"Endpoint: %ls\n", friendlyName(endpoint.Get()).c_str());

        WAVEFORMATEXTENSIBLE format;
        if (!deviceFormat(endpoint.Get(), &format)) {
            wprintf(L"No device format\n");
            return 1;
        }
        wprintf(L"Format: %lu Hz, %u ch, %u bit (%u valid), %ls\n",
                format.Format.nSamplesPerSec, format.Format.nChannels, format.Format.wBitsPerSample,
                format.Samples.wValidBitsPerSample,
                IsEqualGUID(format.SubFormat, KSDATAFORMAT_SUBTYPE_IEEE_FLOAT) ? L"float" : L"PCM");

        std::vector<std::wstring> filters;
        auto pins = findRenderPins(endpoint.Get(), &filters);
        for (auto &filter: filters) wprintf(L"Filter %ls\n", filter.c_str());
        for (auto &pin: pins) {
            wprintf(L"Render pin %lu \"%ls\" on %ls (instances %lu/%lu, looped streaming %ls, standard streaming %ls)\n",
                    pin.pinId, pin.name.c_str(), pin.filterPath.c_str(),
                    pin.instances.CurrentCount, pin.instances.PossibleCount,
                    pin.loopedStreaming ? L"yes" : L"no", pin.standardStreaming ? L"yes" : L"no");
            for (auto &range: pin.ranges) {
                wprintf(L"  range: %lu ch, %lu-%lu bit, %lu-%lu Hz\n", range.maximumChannels,
                        range.minimumBitsPerSample, range.maximumBitsPerSample,
                        range.minimumSampleFrequency, range.maximumSampleFrequency);
            }
        }
        if (pins.empty()) {
            wprintf(L"No looped streaming render pin found\n");
            return 1;
        }

        WaveRTPin pin;
        if (!openPin(endpoint.Get(), pin, pins, format, forcedPin)) return 1;

        const ULONG frameBytes = format.Format.nBlockAlign;
        const ULONG sampleRate = format.Format.nSamplesPerSec;
        if (DWORD error = pin.allocateBuffer(static_cast<ULONG>(bufferMs * sampleRate / 1000) * frameBytes)) {
            wprintf(L"%hs failed: error %lu\n", pin.failedStep(), error);
            return 1;
        }
        if (!pin.hasPositionRegister()) {
            wprintf(L"No position register: error %lu\n", pin.positionRegisterError());
        }

        const uint64_t bufferFrames = pin.bufferBytes() / frameBytes;
        // Frames left unwritten right behind the reported play position. Only for
        // experiments: measured on Intel SST, it only shrinks the margin.
        const uint64_t guardFrames = std::min<uint64_t>(std::llround(guardMs * sampleRate / 1000), bufferFrames / 2);
        wprintf(L"Guard: %llu frames\n", guardFrames);
        wprintf(L"Buffer: %llu frames (%.2f ms), memory barrier %ls, position from %ls, FIFO %lu bytes\n",
                bufferFrames, 1000.0 * bufferFrames / sampleRate, pin.needsMemoryBarrier() ? L"yes" : L"no",
                pin.hasPositionRegister() ? L"position register" : L"KSPROPERTY_AUDIO_POSITION", pin.fifoBytes());

        SineWriter sine(format, 440, 0.1);
        uint64_t written = 0;
        uint64_t played = 0;
        auto fillTo = [&](uint64_t target) {
            for (; written < target; written++) sine.writeFrame(pin.buffer() + (written % bufferFrames) * frameBytes);
            if (pin.needsMemoryBarrier()) MemoryBarrier();
        };

        fillTo(bufferFrames - guardFrames);
        if (DWORD error = pin.run()) {
            wprintf(L"%hs failed: error %lu\n", pin.failedStep(), error);
            return 1;
        }

        LARGE_INTEGER frequency, start, now, last;
        QueryPerformanceFrequency(&frequency);
        QueryPerformanceCounter(&start);
        last = start;
        ULONG lastOffset = 0;
        int events = 0, timeouts = 0, underruns = 0;
        uint64_t minQueued = UINT64_MAX;
        uint64_t minAdvance = UINT64_MAX, maxAdvance = 0;
        double minInterval = 1e9, maxInterval = 0;

        while (true) {
            if (WaitForSingleObject(pin.notificationEvent(), 100) != WAIT_OBJECT_0) timeouts++;
            QueryPerformanceCounter(&now);
            double intervalMs = 1000.0 * (now.QuadPart - last.QuadPart) / frequency.QuadPart;
            last = now;
            if (events++ > 0) {
                minInterval = std::min(minInterval, intervalMs);
                maxInterval = std::max(maxInterval, intervalMs);
            }

            ULONG offset;
            if (!pin.position(&offset)) {
                wprintf(L"Position read failed\n");
                break;
            }
            ULONG offsetFrame = offset / frameBytes;
            uint64_t advance = (offsetFrame + bufferFrames - lastOffset) % bufferFrames;
            played += advance;
            if (events > 1) {
                minAdvance = std::min(minAdvance, advance);
                maxAdvance = std::max(maxAdvance, advance);
            }
            lastOffset = offsetFrame;

            if (played > written) {
                underruns++;
                written = played;
            }
            minQueued = std::min(minQueued, written - played);
            fillTo(played + bufferFrames - guardFrames);

            if (now.QuadPart - start.QuadPart > seconds * frequency.QuadPart) break;
        }

        wprintf(L"Events %d, timeouts %d, underruns %d\n", events, timeouts, underruns);
        wprintf(L"Event interval %.2f-%.2f ms, min queued at event %llu frames (%.2f ms)\n",
                minInterval, maxInterval, minQueued, 1000.0 * minQueued / sampleRate);
        wprintf(L"Position advance per event %llu-%llu frames\n", minAdvance, maxAdvance);
        wprintf(L"Played %llu frames in %.2f s\n", played,
                double(now.QuadPart - start.QuadPart) / frequency.QuadPart);
    }
    CoUninitialize();
    return 0;
}
