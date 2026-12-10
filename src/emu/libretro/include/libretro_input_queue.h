// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <atomic>
#include <mutex>
#include <vector>
#include <drivers/input/common.h>
#include <kernel/kernel.h>
#include <services/window/window.h>
#include <system/epoc.h>

namespace eka2l1::libretro::host_input {
    inline std::mutex guard;
    inline std::vector<drivers::input_event> pending;
    inline std::atomic<bool> ready{false};

    // The graphics thread must keep servicing synchronous requests while the
    // Symbian window server owns the kernel lock. Only enqueue on this thread.
    inline void post(const drivers::input_event &input, system &phone) {
        {
            std::lock_guard<std::mutex> hold(guard);
            pending.push_back(input);
            ready.store(true, std::memory_order_release);
        }
        if (auto *kernel = phone.get_kernel_system()) {
            kernel->stop_cores_idling();
        }
    }

    // Release our mutex before entering the window server. A null server is
    // used after the OS thread joins so a new game cannot inherit old events.
    inline void deliver(window_server *server) {
        if (!ready.load(std::memory_order_acquire)) {
            return;
        }
        std::vector<drivers::input_event> batch;
        {
            std::lock_guard<std::mutex> hold(guard);
            batch.swap(pending);
            ready.store(false, std::memory_order_release);
        }
        if (server) {
            for (auto &event : batch) {
                server->queue_input_from_driver(event);
            }
        }
    }
}
