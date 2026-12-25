// Copyright (c) 2023 Park Hyunwoo
//
// This software is released under the MIT License.
// https://opensource.org/licenses/MIT

#include "volumeRAII.h"
#include "WASAPIUtils.h"
#include "../utils/raiiUtils.h"
#include "../logging/logger.h"
#include <atomic>

namespace {
    class EventSetter : public IAudioEndpointVolumeCallback {
    public:
        explicit EventSetter(std::shared_ptr<void> event) : _event(std::move(event)) {}

        ULONG STDMETHODCALLTYPE AddRef() override { return ++_refCount; }

        ULONG STDMETHODCALLTYPE Release() override {
            auto refCount = --_refCount;
            if (refCount == 0) delete this;
            return refCount;
        }

        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void **object) override {
            if (iid != __uuidof(IUnknown) && iid != __uuidof(IAudioEndpointVolumeCallback)) {
                *object = nullptr;
                return E_NOINTERFACE;
            }
            *object = static_cast<IAudioEndpointVolumeCallback *>(this);
            AddRef();
            return S_OK;
        }

        // Must not block.
        HRESULT STDMETHODCALLTYPE OnNotify(AUDIO_VOLUME_NOTIFICATION_DATA *) override {
            SetEvent(_event.get());
            return S_OK;
        }

    private:
        virtual ~EventSetter() = default;

        std::atomic<ULONG> _refCount = 1;
        std::shared_ptr<void> _event;
    };
}

VolumeRAII::VolumeRAII(std::shared_ptr<IMMDevice> device) {
    HRESULT hr;

    IAudioEndpointVolume *raw_endpointVolume;
    hr = device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_INPROC_SERVER, NULL,
                          reinterpret_cast<void **>(&raw_endpointVolume));
    if (FAILED(hr)) {
        mainlog->warn("Cannot init IAudioEndpointVolume: {:08X}", hr);
        return;
    }
    auto endpointVolume = make_autorelease(raw_endpointVolume);
    _endpointVolume = endpointVolume;

    if (!get(&_oldMute, &_oldVolume)) {
        mainlog->warn("Cannot get previous mute/volume status. Stall any activity happening in this device.");
        _endpointVolume = nullptr;
    }
}

bool VolumeRAII::get(bool *currentMute, float *currentVolume) const {
    if (!_endpointVolume) return false;

    HRESULT hr;
    bool allSucceeded = true;

    if (currentMute) {
        BOOL mute;
        hr = _endpointVolume->GetMute(&mute);
        if (FAILED(hr)) {
            mainlog->warn("GetMute failed: {:08X}", hr);
            allSucceeded = false;
        } else {
            *currentMute = !!mute;
        }
    }

    if (currentVolume) {
        float vol;
        hr = _endpointVolume->GetMasterVolumeLevelScalar(&vol);
        if (FAILED(hr)) {
            mainlog->warn("GetMasterVolumeLevelScalar failed: {:08X}", hr);
            allSucceeded = false;
        } else {
            *currentVolume = vol;
        }
    }

    return allSucceeded;
}

bool VolumeRAII::setVolume(float newVolume) {
    if (!_endpointVolume) return false;

    HRESULT hr;

    mainlog->debug("SetMasterVolumeLevelScalar: {}", newVolume);
    hr = _endpointVolume->SetMasterVolumeLevelScalar(newVolume, nullptr);
    if (FAILED(hr)) {
        mainlog->warn("SetMasterVolumeLevelScalar failed: {:08X}", hr);
    }
    return SUCCEEDED(hr);
}

bool VolumeRAII::setMute(bool mute) {
    if (!_endpointVolume) return false;

    HRESULT hr;

    mainlog->debug("SetMute: {}", mute);
    hr = _endpointVolume->SetMute(mute, nullptr);
    if (FAILED(hr)) {
        mainlog->warn("SetMute failed: {:08X}", hr);
    }
    return SUCCEEDED(hr);
}

bool VolumeRAII::notifyChanges(const std::shared_ptr<void> &event) {
    if (!_endpointVolume) return false;

    auto callback = make_autorelease<IAudioEndpointVolumeCallback>(new EventSetter(event));
    HRESULT hr = _endpointVolume->RegisterControlChangeNotify(callback.get());
    if (FAILED(hr)) {
        mainlog->warn("RegisterControlChangeNotify failed: {:08X}", hr);
        return false;
    }
    _callback = callback;
    return true;
}

VolumeRAII::~VolumeRAII() {
    if (_endpointVolume) {
        if (_callback) _endpointVolume->UnregisterControlChangeNotify(_callback.get());
        if (!_restore) return;
        setMute(_oldMute);
        setVolume(_oldVolume);
    }
}
