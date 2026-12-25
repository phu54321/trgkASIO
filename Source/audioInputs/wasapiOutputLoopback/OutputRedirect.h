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

#pragma once

#include "../../wasapi/WASAPIUtils.h"
#include <atomic>
#include <functional>
#include <thread>

// Owns one temporary change to the Windows default output. The graph calls
// onMainOutputStarted from the poll thread and stops the worker off that thread.
class OutputRedirect {
public:
    OutputRedirect(const std::shared_ptr<IMMDevice> &loopback, const std::shared_ptr<IMMDevice> &mainDevice,
                   std::function<bool()> captureFailed);
    ~OutputRedirect();

    void onMainOutputStarted();

private:
    void run(std::shared_ptr<IMMDevice> loopback, std::shared_ptr<IMMDevice> mainDevice, std::function<bool()> captureFailed);

    std::shared_ptr<void> _volumeEvent;
    std::thread _worker;
    bool _pending = false;
    std::atomic<bool> _stopping = false;
};
