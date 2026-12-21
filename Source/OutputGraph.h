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

#ifndef TRGKASIO_OUTPUTGRAPH_H
#define TRGKASIO_OUTPUTGRAPH_H

#include <Windows.h>
#include <cstdint>
#include <memory>
#include <vector>
#include "pref/UserPref.h"
#include "utils/WASAPIUtils.h"
#include "audioOutputs/AudioOutput.h"

class AudioSource;
class MessageWindow;
class SynchronizedClock;
class WASAPIOutputLoopbackSource;

struct StreamConfig {
    int sampleRate;
    int bufferSize;
    // Fixed for the driver's lifetime; the host sized its buffers for it.
    int channelCount;
    // Hard reset keeps it, by device ID. The other outputs come from the settings.
    IMMDevicePtr mainDevice;
};

/**
 * The outputs and additional sources opened from one version of the settings.
 * Index 0 of outputs() is the main output, opened in exclusive mode (or
 * through WDM-KS); the rest are shared. Outputs that fail to open are null.
 *
 * Not thread-safe: one thread at a time uses it.
 */
class OutputGraph {
public:
    /**
     * Opens the outputs in `pref`, then the sources.
     *
     * `previous` is the graph this one replaces, or null on start-up. Its
     * outputs close before the new ones open, so exclusive devices are free,
     * and its sources close after them: its loopback source tells which device
     * "(default device)" means, and restores the Windows default that the new
     * one records.
     *
     * Outputs hold `clock`, so the graph must be destroyed before it.
     * @throws AppException on start-up, if the main output cannot be opened.
     */
    OutputGraph(const StreamConfig &config, const UserPrefPtr &pref, SynchronizedClock &clock,
                MessageWindow &msgWindow, std::unique_ptr<OutputGraph> previous);

    ~OutputGraph();

    OutputGraph(const OutputGraph &) = delete;
    OutputGraph &operator=(const OutputGraph &) = delete;

    /** Null if it failed to open. */
    const AudioOutputPtr &mainOutput() const { return _mainOutput; }

    const std::vector<AudioOutputPtr> &outputs() const { return _outputs; }

    /** Mixes the additional sources into `buffer`. */
    void renderSources(int64_t currentFrame, std::vector<std::vector<int32_t>> *buffer);

    /** Pushes `buffer` to the outputs that have started. */
    void pushSamples(const std::vector<std::vector<int32_t>> &buffer, double hostTime);

    struct MainOutputBackend {
        OutputBackend backend;
        // Requested WDM-KS buffer size, from durationOverride or the default.
        size_t wdmKsBufferFrames;
    };

    /** The backend the device uses as the main output, from its per-device settings. */
    static MainOutputBackend mainOutputBackend(const UserPref &pref, const IMMDevicePtr &device,
                                               long bufferSize, int sampleRate);

private:
    /**
     * @return null if the main output fails to open through WDM-KS, after notifying the user
     * @throws AppException if the device cannot be opened otherwise.
     */
    AudioOutputPtr openOutput(int index, const IMMDevicePtr &device);

    /** Looks the main device up again by ID, as it may have been removed. */
    void reopenMainOutput();

    /**
     * Resolves the targets after the first in _pref and appends them to _outputs,
     * null for those that fail to open. `loopbackSource` is the one still running, if any.
     */
    void openOtherOutputs(const WASAPIOutputLoopbackSource *loopbackSource);

    /**
     * Creates the additional sources in _pref (keyboard clap, loopback input).
     * Sources that fail to start are skipped.
     */
    void openSources();

    void closeOutputs();

    const StreamConfig &_config;
    UserPrefPtr _pref;
    SynchronizedClock &_clock;
    MessageWindow &_msgWindow;

    std::vector<AudioOutputPtr> _outputs;
    // Always _outputs[0].
    AudioOutputPtr _mainOutput;
    std::vector<std::shared_ptr<AudioSource>> _sources;
    // Also in _sources.
    std::shared_ptr<WASAPIOutputLoopbackSource> _loopbackSource;
};

#endif //TRGKASIO_OUTPUTGRAPH_H
