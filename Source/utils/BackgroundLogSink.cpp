// Copyright (C) 2023 Hyun Woo Park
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

#include "BackgroundLogSink.h"

#include <spdlog/fmt/fmt.h>

#include <utility>

BackgroundLogSink::BackgroundLogSink(std::vector<spdlog::sink_ptr> sinks, size_t capacity,
                                     std::chrono::seconds flushInterval)
        : _sinks(std::move(sinks)), _capacity(capacity), _flushInterval(flushInterval) {}

BackgroundLogSink::~BackgroundLogSink() {
    // A worker still running here means a missing stop(); joining it now could
    // deadlock on the loader lock, so let it go instead.
    if (_worker.joinable()) _worker.detach();
}

void BackgroundLogSink::log(const spdlog::details::log_msg &msg) {
    {
        std::lock_guard lock(_queueMutex);
        if (_startCount > 0) {
            if (_queue.size() >= _capacity) {
                _queue.pop_front();
                _dropped++;
            }
            _queue.emplace_back(msg);
            _queueCv.notify_one();
            return;
        }
    }
    writeDirect(msg);
}

void BackgroundLogSink::flush() {
    {
        std::lock_guard lock(_queueMutex);
        if (_startCount > 0) {
            _flushRequested = true;
            _queueCv.notify_one();
            return;
        }
    }
    std::lock_guard lock(_sinkMutex);
    for (auto &sink: _sinks) sink->flush();
}

void BackgroundLogSink::set_pattern(const std::string &pattern) {
    std::lock_guard lock(_sinkMutex);
    for (auto &sink: _sinks) sink->set_pattern(pattern);
}

void BackgroundLogSink::set_formatter(std::unique_ptr<spdlog::formatter> sink_formatter) {
    std::lock_guard lock(_sinkMutex);
    for (auto &sink: _sinks) sink->set_formatter(sink_formatter->clone());
}

void BackgroundLogSink::start() {
    std::lock_guard lock(_queueMutex);
    if (_startCount++ > 0) return;
    _stopRequested = false;
    _worker = std::thread([this] { workerProc(); });
}

void BackgroundLogSink::stop() {
    std::thread worker;
    {
        std::lock_guard lock(_queueMutex);
        if (_startCount == 0 || --_startCount > 0) return;
        _stopRequested = true;
        _queueCv.notify_one();
        worker = std::move(_worker);
    }
    worker.join();
}

void BackgroundLogSink::writeDirect(const spdlog::details::log_msg &msg) {
    std::lock_guard lock(_sinkMutex);
    for (auto &sink: _sinks) {
        if (sink->should_log(msg.level)) sink->log(msg);
    }
}

void BackgroundLogSink::workerProc() {
    std::deque<spdlog::details::log_msg_buffer> batch;
    auto nextFlush = std::chrono::steady_clock::now() + _flushInterval;

    while (true) {
        size_t dropped;
        bool flush, stopping;
        {
            std::unique_lock lock(_queueMutex);
            _queueCv.wait_until(lock, nextFlush, [this] {
                return !_queue.empty() || _flushRequested || _stopRequested;
            });
            batch.swap(_queue);
            dropped = std::exchange(_dropped, 0);
            stopping = _stopRequested;
            flush = std::exchange(_flushRequested, false) || stopping ||
                    std::chrono::steady_clock::now() >= nextFlush;
        }

        if (dropped > 0) {
            auto text = fmt::format("[BackgroundLogSink] Dropped {} log messages", dropped);
            writeDirect(spdlog::details::log_msg("", spdlog::level::warn, text));
        }
        for (auto &msg: batch) writeDirect(msg);
        batch.clear();

        if (flush) {
            std::lock_guard lock(_sinkMutex);
            for (auto &sink: _sinks) sink->flush();
            nextFlush = std::chrono::steady_clock::now() + _flushInterval;
        }
        if (stopping) return;
    }
}
