/*
 * Copyright (c) 2022-2024 Qualcomm Innovation Center, Inc. All Rights Reserved.
 * Author: GreenSocs 2022
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef REALTIMLIMITER_H
#define REALTIMLIMITER_H

#include <algorithm>
#include <atomic>
#include <thread>
#include <mutex>
#include <queue>
#include <future>

#include <systemc>
#include <cci_configuration>
#include <scp/report.h>

#include <async_event.h>
#include <module_factory_registery.h>

namespace gs {
/**
 * @brief realtimelimiter: sc_module which suspends SystemC if SystemC time drifts ahead of realtime
 * @param @RTquantum_ms : realtime tick rate between checks.
 * @param @SCTimeout_ms : If SystemC time is behind by more than this value, then generate a fatal abort (0 disables)
 *
 */
SC_MODULE (realtimelimiter) {
    SCP_LOGGER();
    cci::cci_param<double> p_RTquantum_ms;
    cci::cci_param<double> p_SCTimeout_ms;
    cci::cci_param<double> p_MaxTime_ms;

    std::chrono::high_resolution_clock::time_point startRT;
    sc_core::sc_time startSC;
    sc_core::sc_time runto;
    std::thread m_tick_thread;
    std::mutex m_mutex;
    std::atomic<bool> running{ false };
    bool suspended = false;
    sc_core::sc_time suspend_at = sc_core::SC_ZERO_TIME;
    async_event tick;

    void SCticker()
    {
        if (!running) {
            tick.async_detach_suspending();
            sc_core::sc_unsuspend_all();
            std::lock_guard<std::mutex> lock(m_mutex);
            suspended = false;
            return;
        }
        sc_core::sc_time cur_runto;
        sc_core::sc_time cur_startSC;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (suspended == true && (sc_core::sc_time_stamp() > suspend_at)) {
                /* If we were suspended, and time has drifted, then account for it here. */
                sc_core::sc_time drift = sc_core::sc_time_stamp() - suspend_at;
                startSC += drift;
                SCP_WARN(())("Time drift of {}s", drift.to_seconds());
            }
            cur_runto = runto;
            cur_startSC = startSC;
        }
        if (p_MaxTime_ms && sc_core::sc_time_stamp() > (sc_core::sc_time(p_MaxTime_ms, sc_core::SC_MS) + cur_startSC)) {
            SCP_FATAL(())("Max timeout expired");
        }

        if (sc_core::sc_time_stamp() >= cur_runto) {
            SCP_TRACE(())("Suspending");
            tick.async_attach_suspending();
            sc_core::sc_suspend_all(); // Dont starve while we're waiting
                                       // for realtime.
            std::lock_guard<std::mutex> lock(m_mutex);
            suspend_at = sc_core::sc_time_stamp();
            suspended = true;
        } else {
            SCP_TRACE(())("Resuming");
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                suspended = false;
            }
            double q_ms = std::max(0.1, p_RTquantum_ms.get_value());
            // lets go with +=1/2 a RTquantum
            tick.notify((cur_runto + sc_core::sc_time(q_ms, sc_core::SC_MS) / 2) - sc_core::sc_time_stamp());
            tick.async_detach_suspending(); // We could even starve !
            sc_core::sc_unsuspend_all();
        }
    }

    void RTticker()
    {
        sc_core::sc_time last = sc_core::SC_ZERO_TIME;
        while (running) {
            double q_ms = p_RTquantum_ms.get_value();
            int64_t sleep_us = std::max<int64_t>(100, static_cast<int64_t>(q_ms * 1000.0));
            std::this_thread::sleep_for(std::chrono::microseconds(sleep_us));
            if (!running) break;

            sc_core::sc_time cur_runto;
            bool is_suspended = false;
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                runto = sc_core::sc_time(std::chrono::duration_cast<std::chrono::microseconds>(
                                             std::chrono::high_resolution_clock::now() - startRT)
                                             .count(),
                                         sc_core::SC_US) +
                        startSC;
                cur_runto = runto;
                is_suspended = suspended;
            }
            sc_core::sc_time sc_now = sc_core::sc_time_stamp();
            if (!is_suspended && last > sc_core::SC_ZERO_TIME && sc_now == last && cur_runto > sc_now) {
                p_RTquantum_ms.set_value(p_RTquantum_ms.get_value() + 100);
                if (p_SCTimeout_ms) {
                    SCP_WARN(())
                    ("Stalled ? (runto is {}s ahead, systemc time has not changed, new limit {}ms {}s)",
                     (cur_runto - sc_now).to_seconds(), p_RTquantum_ms.get_value(), cur_runto.to_seconds());
                }
                /* Only check for exsessive runto's if we're stalled */
                if (p_SCTimeout_ms &&
                    (cur_runto > sc_now + sc_core::sc_time(p_SCTimeout_ms, sc_core::SC_MS))) {
                    SCP_FATAL(())
                    ("Requested runto is {}s ahead (SCTimeout_ms set to {}s)",
                     (cur_runto - sc_now).to_seconds(), p_SCTimeout_ms / 1000);
                }
            } else {
                last = sc_now;
            }

            tick.notify();
        }
    }

public:
    /* NB all these functions should be called from the SystemC thread of course*/
    void enable()
    {
        if (running) {
            return;
        }

        double q_ms = std::max(0.1, p_RTquantum_ms.get_value());
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            startRT = std::chrono::high_resolution_clock::now();
            startSC = sc_core::sc_time_stamp();
            runto = sc_core::sc_time(q_ms, sc_core::SC_MS) + startSC;
        }
        running = true;
        tick.notify(sc_core::sc_time(q_ms, sc_core::SC_MS));

        m_tick_thread = std::thread(&realtimelimiter::RTticker, this);
    }

    void disable()
    {
        running = false;
        if (m_tick_thread.joinable()) {
            m_tick_thread.join();
        }
        tick.cancel();
        tick.async_detach_suspending();
        bool was_suspended = false;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            was_suspended = suspended;
            suspended = false;
        }
        if (was_suspended) {
            sc_core::sc_unsuspend_all();
        }
    }
    ~realtimelimiter() { disable(); }
    realtimelimiter(const sc_core::sc_module_name& name): realtimelimiter(name, true) {}
    realtimelimiter(const sc_core::sc_module_name& name, bool autostart)
        : sc_module(name)
        , p_RTquantum_ms("RTquantum_ms", 100, "Real time quantum in milliseconds")
        , p_SCTimeout_ms("SCTimeout_ms", 0, "Timeout for SystemC in milliseconds")
        , p_MaxTime_ms("MaxTime_ms", 0, "Maximum run time in ms (0=no limit)")
        , tick(false) // handle attach manually
    {
        SCP_TRACE(())("realtimelimiter constructor");
        SC_METHOD(SCticker);
        dont_initialize();
        sensitive << tick;
        if (autostart) {
            SC_THREAD(enable);
        }
    }

    void end_of_simulation() { disable(); }
};
} // namespace gs

extern "C" void module_register();

#endif // REALTIMLIMITER_H
