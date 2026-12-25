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

#include "OutputRedirect.h"
#include <chrono>
#include "../../logging/logger.h"
#include "../../utils/raiiUtils.h"
#include "../../wasapi/volumeRAII.h"

OutputRedirect::OutputRedirect(const std::shared_ptr<IMMDevice> &loopback, const std::shared_ptr<IMMDevice> &mainDevice,
                               std::function<bool()> captureFailed)
        : _volumeEvent(make_autoclose(CreateEventW(nullptr, FALSE, FALSE, nullptr))) {
    if (!_volumeEvent) {
        mainlog->warn("Cannot create the volume event. Skipping redirect.");
        return;
    }
    try {
        _worker = std::thread(&OutputRedirect::run, this, loopback, mainDevice, std::move(captureFailed));
        _pending = true;
    } catch (const std::system_error &e) {
        mainlog->warn("Cannot start the redirect worker: {}", e.what());
    }
}

OutputRedirect::~OutputRedirect() {
    if (!_worker.joinable()) return;
    _stopping = true;
    SetEvent(_volumeEvent.get());
    _worker.join();
}

void OutputRedirect::onMainOutputStarted() {
    if (!_pending) return;
    _pending = false;
    SetEvent(_volumeEvent.get());
}

void OutputRedirect::run(std::shared_ptr<IMMDevice> loopback, std::shared_ptr<IMMDevice> mainDevice, std::function<bool()> captureFailed) {
    // Keep endpoint activation and policy changes off the audio thread.
    if (WaitForSingleObject(_volumeEvent.get(), INFINITE) != WAIT_OBJECT_0 || _stopping) return;
    if (captureFailed()) return;
    ComInitializer com;
    if (!com.initialized()) {
        mainlog->warn("Cannot initialize COM. Skipping redirect.");
        return;
    }
    auto loopbackId = getDeviceId(loopback);
    auto previousId = getDeviceId(getDefaultOutputDevice());
    if (previousId.empty() || loopbackId.empty()) {
        mainlog->warn("Cannot identify the Windows default or loopback output. Skipping redirect.");
        return;
    }
    VolumeRAII main(mainDevice);
    // The user sets it through the loopback device, and a hard reset must not undo that.
    main.keepChanges();
    VolumeRAII source(loopback);
    bool mainMuted;
    float mainVolume;
    if (!main.get(&mainMuted, &mainVolume) || !source.setMute(true)) {
        mainlog->warn("Cannot prepare loopback volume. Skipping redirect.");
        return;
    }
    if (!source.setVolume(mainMuted ? 0.0f : mainVolume)) return;
    if (_stopping || captureFailed()) return;
    if (!setDefaultOutputDeviceId(loopbackId)) {
        mainlog->warn("Cannot redirect the Windows default output.");
        return;
    }
    source.notifyChanges(_volumeEvent);
    // The volume just set, as the device rounds it. The main output gets only the user's
    // changes, so one that is muted keeps its volume.
    float prevVolume = mainVolume;
    source.get(nullptr, &prevVolume);

    while (!_stopping && !captureFailed()) {
        bool muted;
        float volume;
        if (source.get(&muted, &volume)) {
            // The mute and volume keys unmute it, which would play the sound twice.
            if (!muted) source.setMute(true);
            if (volume != prevVolume) {
                main.setVolume(volume);
                prevVolume = volume;
            }
        }
        // Also check every 10ms, in case a notification doesn't come.
        WaitForSingleObject(_volumeEvent.get(), 10);
    }
    if (!setDefaultOutputDeviceId(previousId)) {
        mainlog->warn("Cannot restore the Windows default output.");
        return;
    }
    // A hard reset resolves extra outputs as soon as this worker exits.
    // Windows can still report the loopback device just after the change.
    using namespace std::chrono_literals;
    const auto deadline = std::chrono::steady_clock::now() + 2s;
    while (getDeviceId(getDefaultOutputDevice()) != previousId) {
        if (std::chrono::steady_clock::now() >= deadline) {
            mainlog->warn("Timed out waiting for the Windows default output to be restored.");
            break;
        }
        std::this_thread::sleep_for(5ms);
    }
}
