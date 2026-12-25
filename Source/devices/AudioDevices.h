// Copyright (C) 2023 Hyun Woo Park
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


#ifndef TRGKASIO_AUDIODEVICES_H
#define TRGKASIO_AUDIODEVICES_H

#include <string>
#include <vector>
#include <memory>
#include <functional>
#include <mmdeviceapi.h>

// Owned by the driver. A reset can replace the endpoint while the host queries sample rates.
class MainOutputDevice {
public:
    explicit MainOutputDevice(const std::wstring &defaultId) : _defaultId(defaultId) {}
    std::shared_ptr<IMMDevice> resolve(const std::vector<std::wstring> &targets);
    std::shared_ptr<IMMDevice> current() const { return std::atomic_load(&_current); }

private:
    // Capture before loopback can redirect Windows to a virtual output.
    const std::wstring _defaultId;
    std::shared_ptr<IMMDevice> _current;
};

/**
 * Iterate available output WASAPI audio endpoints.
 * @param cb callback. called with `shared_ptr<IMMDevice>`.
 *           if this returns false, loop ends.
 * @return if loop completed without without interruptions, return true.
 */
bool iterateAudioEndPoints(const std::function<bool(std::shared_ptr<IMMDevice> pMMDevice)> &cb);

/**
 * Get default output device
 * @return nullptr if none exists.
 */
std::shared_ptr<IMMDevice> getDefaultOutputDevice();

/**
 * Set default output device to
 * @param deviceId
 * @return Succeeded
 */
bool setDefaultOutputDeviceId(const std::wstring &deviceId);

/**
 * Get devices in vector form
 * @return
 */
std::vector<std::shared_ptr<IMMDevice>> getIMMDeviceList();

/**
 * Find the active output devices for the configured targets, in target order.
 * A target is a device ID, a friendly name, or "(default device)" (also an
 * empty string), which maps to `defaultDeviceId`. Targets that match no
 * device are skipped.
 */
std::vector<std::shared_ptr<IMMDevice>> resolveOutputDevices(const std::vector<std::wstring> &targets,
                                               const std::wstring &defaultDeviceId);

/**
 * Get _pDevice ID of IMMDevice
 * @param pDevice IMMDevice
 * @return _pDevice ID
 */
std::wstring getDeviceId(const std::shared_ptr<IMMDevice> &pDevice);

/**
 * Get friendly name of IMMDevice
 * @param pDevice IMMDevice
 * @return friendly name
 */
std::wstring getDeviceFriendlyName(const std::shared_ptr<IMMDevice> &pDevice);


#endif //TRGKASIO_AUDIODEVICES_H
