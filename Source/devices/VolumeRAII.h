// Copyright (c) 2023 Park Hyunwoo
//
// This software is released under the MIT License.
// https://opensource.org/licenses/MIT

#ifndef TRGKASIO_VOLUMERAII_H
#define TRGKASIO_VOLUMERAII_H

#include <endpointvolume.h>
#include <memory>
#include "AudioDevices.h"

class VolumeRAII {
public:
    VolumeRAII(std::shared_ptr<IMMDevice> device);

    ~VolumeRAII();

    bool get(bool *currentMute, float *currentVolume) const;

    bool setMute(bool mute);

    bool setVolume(float newVolume);

    /** Leaves the volume and mute as they are on destruction, instead of restoring them. */
    void keepChanges() { _restore = false; }

    /**
     * Sets `event` whenever the volume or mute changes, including through this object.
     * Call it at most once.
     */
    bool notifyChanges(const std::shared_ptr<void> &event);

private:
    std::shared_ptr<IAudioEndpointVolume> _endpointVolume = nullptr;
    std::shared_ptr<IAudioEndpointVolumeCallback> _callback = nullptr;
    float _oldVolume = 0.0f;
    bool _oldMute = false;
    bool _restore = true;
};

#endif // TRGKASIO_VOLUMERAII_H
