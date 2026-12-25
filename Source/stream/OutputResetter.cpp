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

#include "OutputResetter.h"
#include "logging/logger.h"
#include "ui/tray/MessageWindow.h"
#include "utils/AppException.h"
#include "utils/AutoResetEvent.h"
#include "utils/accurateTime.h"
#include "utils/raiiUtils.h"
#include "utils/w32StringGetter.h"

#include <spdlog/spdlog.h>
#include <tracy/Tracy.hpp>
#include <algorithm>
#include <utility>

namespace {
    /**
     * Loads the settings file, keeping `channelCount` whatever the file says.
     * The host sized its buffers for the channel count the driver started with.
     * @throws AppException if the file can't be parsed.
     */
    UserPrefSnapshot loadUserPrefWithChannelCount(int channelCount) {
        auto pref = loadUserPref();
        if (pref->channelCount != channelCount) {
            mainlog->warn("[OutputResetter] Channel count changed to {}. "
                          "Restart the ASIO application to apply it.", pref->channelCount);
            pref->channelCount = channelCount;
        }
        return pref;
    }
}

OutputResetter::OutputResetter(const StreamConfig &config, AutoResetEvent &wakeEvent, MessageWindow &msgWindow)
        : _config(config), _wakeEvent(wakeEvent), _msgWindow(msgWindow),
          _pref(loadUserPrefWithChannelCount(config.channelCount)) {}

std::unique_ptr<OutputGraph> OutputResetter::openInitial() {
    // Opening the outputs may notify the user.
    setUiLanguage(_pref->language);
    auto graph = std::make_unique<OutputGraph>(_config, _pref, _wakeEvent, _msgWindow, nullptr);
    _msgWindow.setResetHotkey(_pref->resetHotkey, [this] { request(); });
    return graph;
}

void OutputResetter::request() {
    _requested = true;
    _wakeEvent.signal();
}

void OutputResetter::startIfRequested(std::unique_ptr<OutputGraph> &graph) {
    if (_thread.joinable() || !_requested.exchange(false)) return;
    _done = false;
    _thread = std::thread([this, previous = std::move(graph)]() mutable {
        ComInitializer comInitializer;
        _newGraph = reset(std::move(previous));
        _done = true;
    });
}

bool OutputResetter::applyIfDone(std::unique_ptr<OutputGraph> &graph) {
    if (!_thread.joinable() || !_done) return false;
    waitAndApply(graph);
    return true;
}

void OutputResetter::waitAndApply(std::unique_ptr<OutputGraph> &graph) {
    if (!_thread.joinable()) return;
    _thread.join();
    graph = std::move(_newGraph);
}

std::unique_ptr<OutputGraph> OutputResetter::reset(std::unique_ptr<OutputGraph> previous) {
    ZoneScoped;
    mainlog->info("[OutputResetter::reset] Reopening outputs");
    const auto &outputs = previous->outputs();
    for (size_t i = 0; i < outputs.size(); i++) {
        if (outputs[i]) {
            mainlog->info("  - output #{} started: {}", i, outputs[i]->started());
        } else {
            mainlog->info("  - output #{} not open", i);
        }
    }

    double startTime = accurateTime();

    try {
        _pref = loadUserPrefWithChannelCount(_config.channelCount);
    } catch (AppException &e) {
        mainlog->error("[OutputResetter::reset] Cannot reload settings: {}. Using the current ones.", e.what());
    }
    mainlog->set_level(_pref->logLevel);
    _msgWindow.setResetHotkey(_pref->resetHotkey, [this] { request(); });
    setUiLanguage(_pref->language);

    auto graph = std::make_unique<OutputGraph>(_config, _pref, _wakeEvent, _msgWindow, std::move(previous));

    const auto &opened = graph->outputs();
    mainlog->info("[OutputResetter::reset] Done in {:.1f}ms, {} of {} output(s) open",
                  (accurateTime() - startTime) * 1000,
                  std::count_if(opened.begin(), opened.end(), [](auto &o) { return o != nullptr; }),
                  opened.size());
    return graph;
}
