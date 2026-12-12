/*
 *    business grade graphic engine (bg2 engine)
 *    Copyright (C) 2026  Fernando Serrano Carpena
 *
 *    This program is free software: you can redistribute it and/or modify
 *    it under the terms of the GNU General Public License as published by
 *    the Free Software Foundation, either version 3 of the License, or
 *    (at your option) any later version.
 *
 *    This program is distributed in the hope that it will be useful,
 *    but WITHOUT ANY WARRANTY; without even the implied warranty of
 *    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *    GNU General Public License for more details.
 *
 *    You should have received a copy of the GNU General Public License
 *    along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#pragma once

#include <bg2e/physics/all.hpp>
#include <algorithm>
#include <condition_variable>
#include <exception>
#include <mutex>
#include <thread>
#include <vector>

namespace bg2e_composer {

// A world owns its single-threaded Jolt job system and scratch allocator.
// Parallelize across worlds only. The submitting thread also drains work and
// no job waits for another job on this pool.
class SimulationJobs final {
public:
    explicit SimulationJobs(size_t domains)
    {
        const auto budget = std::clamp(std::thread::hardware_concurrency(), 1u, 4u);
        try
        {
            for (size_t i = 1; i < std::min<size_t>(domains, budget); ++i)
            {
                _workers.emplace_back([this]
                {
                    std::unique_lock lock(_mutex);
                    while (true)
                    {
                        _ready.wait(lock, [this] { return _stop || _next < _batch.size(); });
                        if (_stop)
                        {
                            return;
                        }
                        drain(lock);
                    }
                });
            }
        }
        catch (...)
        {
            stop();
            throw;
        }
    }

    ~SimulationJobs()
    {
        stop();
    }

    void solve(const std::vector<bg2e::physics::World*>& worlds)
    {
        if (worlds.size() < 2 || _workers.empty())
        {
            for (auto* world : worlds)
            {
                world->step();
            }
            return;
        }
        std::unique_lock lock(_mutex);
        _batch = worlds;
        _next = 0;
        _remaining = worlds.size();
        _error = nullptr;
        _ready.notify_all();
        drain(lock);
        _done.wait(lock, [this] { return _remaining == 0; });
        if (_error)
        {
            std::rethrow_exception(_error);
        }
    }

private:
    void drain(std::unique_lock<std::mutex>& lock)
    {
        while (_next < _batch.size())
        {
            auto* world = _batch[_next++];
            lock.unlock();
            std::exception_ptr error;
            try
            {
                world->step();
            }
            catch (...)
            {
                error = std::current_exception();
            }
            lock.lock();
            if (error && !_error)
            {
                _error = error;
            }
            if (--_remaining == 0)
            {
                _done.notify_one();
            }
        }
    }

    void stop()
    {
        {
            std::lock_guard lock(_mutex);
            _stop = true;
        }
        _ready.notify_all();
        for (auto& worker : _workers)
        {
            worker.join();
        }
    }

    std::mutex _mutex;
    std::condition_variable _ready, _done;
    std::vector<std::thread> _workers;
    std::vector<bg2e::physics::World*> _batch;
    std::exception_ptr _error;
    size_t _next = 0;
    size_t _remaining = 0;
    bool _stop = false;
};

}
