// Copyright (c) 2023 Park Hyunwoo
//
// This software is released under the MIT License.
// https://opensource.org/licenses/MIT

#ifndef XANTHINE_VOLUMERAII_H
#define XANTHINE_VOLUMERAII_H

#include <endpointvolume.h>
#include <memory>
#include "WASAPIUtils.h"

class VolumeRAII {
public:
    VolumeRAII(IMMDevicePtr device);

    ~VolumeRAII();

    bool get(bool *currentMute, float *currentVolume) const;

    void setMute(bool mute);

    void setVolume(float newVolume);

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
    bool _active = true;
};

#endif // XANTHINE_VOLUMERAII_H
