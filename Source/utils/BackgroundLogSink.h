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

#ifndef TRGKASIO_BACKGROUNDLOGSINK_H
#define TRGKASIO_BACKGROUNDLOGSINK_H

#include <spdlog/sinks/sink.h>
#include <spdlog/details/log_msg_buffer.h>

#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

/**
 * Forwards messages to the wrapped sinks.
 *
 * While started, log() only queues the message and a worker thread writes it,
 * so audio threads never wait on file I/O or OutputDebugString. When the queue
 * is full the oldest message is dropped. While stopped, log() writes directly.
 *
 * The worker is started and stopped explicitly instead of by a global object,
 * because joining a thread from a global destructor at DLL unload deadlocks on
 * the loader lock. start()/stop() nest: the worker runs while any start() is
 * unmatched.
 */
class BackgroundLogSink : public spdlog::sinks::sink {
public:
    BackgroundLogSink(std::vector<spdlog::sink_ptr> sinks, size_t capacity,
                      std::chrono::seconds flushInterval);

    ~BackgroundLogSink() override;

    void log(const spdlog::details::log_msg &msg) override;

    void flush() override;

    void set_pattern(const std::string &pattern) override;

    void set_formatter(std::unique_ptr<spdlog::formatter> sink_formatter) override;

    void start();

    void stop();

private:
    void workerProc();

    void writeDirect(const spdlog::details::log_msg &msg);

    const std::vector<spdlog::sink_ptr> _sinks;
    const size_t _capacity;
    const std::chrono::seconds _flushInterval;

    std::mutex _sinkMutex;  // Serializes writes to _sinks.

    std::mutex _queueMutex;
    std::condition_variable _queueCv;
    // Guarded by _queueMutex.
    std::deque<spdlog::details::log_msg_buffer> _queue;
    size_t _dropped = 0;
    int _startCount = 0;
    bool _flushRequested = false;
    bool _stopRequested = false;
    std::thread _worker;
};

#endif //TRGKASIO_BACKGROUNDLOGSINK_H
